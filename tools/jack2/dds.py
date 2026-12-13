"""Our own block-compressed DDS writer (numpy only, no outside tools): BC1, BC3, BC4, BC5 with a full mip chain,
DX10 header. Plain least-squares encoders - good enough for 2048 maps at game distances, checked by decode().

    py -3.12 dds.py --selftest
"""
import struct
import sys
import numpy as np

FMT = {"BC1": (71, 8), "BC1_SRGB": (72, 8), "BC3": (77, 16), "BC3_SRGB": (78, 16),
       "BC4": (80, 8), "BC5": (83, 16)}          # dxgi format, bytes per 4x4 block


# ------------------------------------------------------------------------------------------- helpers
def srgb_to_linear(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def linear_to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)


def blocks(a):
    """H x W x C -> (H/4 * W/4) x 16 x C, row-major blocks, row-major texels inside"""
    h, w, c = a.shape
    if h % 4 or w % 4:
        a = np.pad(a, ((0, (-h) % 4), (0, (-w) % 4), (0, 0)), mode="edge")
        h, w = a.shape[:2]
    return a.reshape(h // 4, 4, w // 4, 4, c).transpose(0, 2, 1, 3, 4).reshape(-1, 16, c)


def unblocks(b, h, w):
    c = b.shape[-1]
    hh, ww = (h + 3) // 4 * 4, (w + 3) // 4 * 4
    a = b.reshape(hh // 4, ww // 4, 4, 4, c).transpose(0, 2, 1, 3, 4).reshape(hh, ww, c)
    return a[:h, :w]


# ------------------------------------------------------------------------------------------- BC4 (one channel)
def enc_bc4(v):
    """v: N x 16 floats 0..1 -> N x 8 bytes (8-value mode: a0 > a1)"""
    hi = np.round(v.max(1) * 255).astype(np.int32)
    lo = np.round(v.min(1) * 255).astype(np.int32)
    flat = hi == lo
    hi = np.where(flat & (hi < 255), hi + 1, hi)
    lo = np.where(flat & (hi == 255) & (lo == 255), 254, lo)
    a0, a1 = hi.astype(np.float64) / 255, lo.astype(np.float64) / 255
    # palette index order: 0 -> a0, 1 -> a1, 2..7 -> (8-k)/7 a0 + (k-1)/7 a1
    k = np.arange(8)
    t = np.where(k == 0, 0.0, np.where(k == 1, 1.0, (k - 1) / 7.0))        # fraction towards a1
    pal = a0[:, None] + (a1 - a0)[:, None] * t[None, :]                    # N x 8
    idx = np.abs(v[:, :, None] - pal[:, None, :]).argmin(2).astype(np.uint64)   # N x 16
    bits = np.zeros(len(v), np.uint64)
    for i in range(16):
        bits |= idx[:, i] << np.uint64(3 * i)
    out = np.zeros((len(v), 8), np.uint8)
    out[:, 0], out[:, 1] = hi, lo
    for i in range(6):
        out[:, 2 + i] = ((bits >> np.uint64(8 * i)) & np.uint64(255)).astype(np.uint8)
    return out


def dec_bc4(b):
    a0, a1 = b[:, 0].astype(np.float64) / 255, b[:, 1].astype(np.float64) / 255
    bits = np.zeros(len(b), np.uint64)
    for i in range(6):
        bits |= b[:, 2 + i].astype(np.uint64) << np.uint64(8 * i)
    idx = np.stack([((bits >> np.uint64(3 * i)) & np.uint64(7)).astype(np.int64) for i in range(16)], 1)
    k = np.arange(8)
    big = (a0 > a1)[:, None]
    t8 = np.where(k == 0, 0.0, np.where(k == 1, 1.0, (k - 1) / 7.0))
    t6 = np.where(k == 0, 0.0, np.where(k == 1, 1.0, (k - 1) / 5.0))
    pal = np.where(big, a0[:, None] + (a1 - a0)[:, None] * t8[None], a0[:, None] + (a1 - a0)[:, None] * t6[None])
    pal = np.where(~big & (k[None] == 6), 0.0, pal)
    pal = np.where(~big & (k[None] == 7), 1.0, pal)
    return np.take_along_axis(pal, idx, 1)


# ------------------------------------------------------------------------------------------- BC1 (colour)
def _565(c):
    c = np.clip(c, 0, 1)
    r = np.round(c[..., 0] * 31).astype(np.int32)
    g = np.round(c[..., 1] * 63).astype(np.int32)
    b = np.round(c[..., 2] * 31).astype(np.int32)
    return (r << 11) | (g << 5) | b


def _from565(v):
    return np.stack([((v >> 11) & 31) / 31.0, ((v >> 5) & 63) / 63.0, (v & 31) / 31.0], -1)


def enc_bc1(c):
    """c: N x 16 x 3 floats 0..1 (already in the stored space) -> N x 8 bytes, 4-colour mode"""
    mean = c.mean(1, keepdims=True)
    d = c - mean
    cov = np.einsum("nki,nkj->nij", d, d)
    ax = np.ones((len(c), 3)) / np.sqrt(3)
    for _ in range(8):                                 # power iteration: main direction of the block's colours
        ax = np.einsum("nij,nj->ni", cov, ax)
        ax /= np.linalg.norm(ax, axis=1, keepdims=True) + 1e-12
    t = np.einsum("nki,ni->nk", d, ax)
    e0 = mean[:, 0] + ax * t.max(1, keepdims=True)
    e1 = mean[:, 0] + ax * t.min(1, keepdims=True)
    for _ in range(2):                                 # least-squares refit of the two ends on the chosen weights
        p0, p1 = _from565(_565(e0)), _from565(_565(e1))
        pal = np.stack([p0, p1, (2 * p0 + p1) / 3, (p0 + 2 * p1) / 3], 1)
        idx = ((c[:, :, None, :] - pal[:, None, :, :]) ** 2).sum(-1).argmin(2)
        wt = np.array([1.0, 0.0, 2 / 3, 1 / 3])[idx]          # weight of e0
        a11 = (wt * wt).sum(1); a22 = ((1 - wt) ** 2).sum(1); a12 = (wt * (1 - wt)).sum(1)
        det = a11 * a22 - a12 * a12
        ok = np.abs(det) > 1e-8
        b1 = (wt[..., None] * c).sum(1); b2 = ((1 - wt)[..., None] * c).sum(1)
        n0 = (a22[:, None] * b1 - a12[:, None] * b2) / np.where(ok, det, 1)[:, None]
        n1 = (a11[:, None] * b2 - a12[:, None] * b1) / np.where(ok, det, 1)[:, None]
        e0 = np.where(ok[:, None], np.clip(n0, 0, 1), e0)
        e1 = np.where(ok[:, None], np.clip(n1, 0, 1), e1)
    c0, c1 = _565(e0), _565(e1)
    swap = c0 < c1
    c0, c1 = np.where(swap, c1, c0), np.where(swap, c0, c1)
    same = c0 == c1                                     # 4-colour mode needs c0 > c1
    c0 = np.where(same & (c0 < 65535), c0 + 1, c0)
    c1 = np.where(same & (c0 == 65535) & (c1 == 65535), 65534, c1)
    p0, p1 = _from565(c0), _from565(c1)
    pal = np.stack([p0, p1, (2 * p0 + p1) / 3, (p0 + 2 * p1) / 3], 1)
    idx = ((c[:, :, None, :] - pal[:, None, :, :]) ** 2).sum(-1).argmin(2).astype(np.uint32)
    bits = np.zeros(len(c), np.uint32)
    for i in range(16):
        bits |= idx[:, i] << np.uint32(2 * i)
    out = np.zeros((len(c), 8), np.uint8)
    out[:, 0], out[:, 1] = c0 & 255, c0 >> 8
    out[:, 2], out[:, 3] = c1 & 255, c1 >> 8
    for i in range(4):
        out[:, 4 + i] = (bits >> np.uint32(8 * i)) & np.uint32(255)
    return out


def dec_bc1(b):
    c0 = b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8)
    c1 = b[:, 2].astype(np.int32) | (b[:, 3].astype(np.int32) << 8)
    p0, p1 = _from565(c0), _from565(c1)
    pal = np.stack([p0, p1, (2 * p0 + p1) / 3, (p0 + 2 * p1) / 3], 1)
    bits = b[:, 4].astype(np.uint32) | (b[:, 5].astype(np.uint32) << 8) | (b[:, 6].astype(np.uint32) << 16) | \
        (b[:, 7].astype(np.uint32) << 24)
    idx = np.stack([((bits >> np.uint32(2 * i)) & np.uint32(3)).astype(np.int64) for i in range(16)], 1)
    return np.take_along_axis(pal, idx[..., None].repeat(3, -1), 1)


# ------------------------------------------------------------------------------------------- formats
def encode(img, fmt):
    """img: H x W x C floats 0..1 in the stored space -> bytes of one mip level"""
    B = blocks(img)
    if fmt.startswith("BC1"):
        return enc_bc1(B[..., :3]).tobytes()
    if fmt.startswith("BC3"):
        return np.concatenate([enc_bc4(B[..., 3]), enc_bc1(B[..., :3])], 1).tobytes()
    if fmt == "BC4":
        return enc_bc4(B[..., 0]).tobytes()
    if fmt == "BC5":
        return np.concatenate([enc_bc4(B[..., 0]), enc_bc4(B[..., 1])], 1).tobytes()
    raise ValueError(fmt)


def decode(data, fmt, h, w):
    nb = ((h + 3) // 4) * ((w + 3) // 4)
    bs = FMT[fmt][1]
    b = np.frombuffer(data[:nb * bs], np.uint8).reshape(nb, bs)
    if fmt.startswith("BC1"):
        out = dec_bc1(b)
    elif fmt.startswith("BC3"):
        out = np.concatenate([dec_bc1(b[:, 8:]), dec_bc4(b[:, :8])[..., None]], -1)
    elif fmt == "BC4":
        out = dec_bc4(b)[..., None]
    else:
        out = np.stack([dec_bc4(b[:, :8]), dec_bc4(b[:, 8:])], -1)
    return unblocks(out, h, w)


def mips(img, kind):
    """full chain down to 1x1. kind: 'srgb' (RGB averaged in linear light), 'normal' (XY of a unit normal,
    renormalised), 'data' (plain average)"""
    out = [img]
    cur = img
    while cur.shape[0] > 1 or cur.shape[1] > 1:
        h, w = cur.shape[:2]
        if h % 2 or w % 2:
            cur = np.pad(cur, ((0, h % 2), (0, w % 2), (0, 0)), mode="edge")
            h, w = cur.shape[:2]
        if kind == "srgb":
            lin = cur.copy()
            lin[..., :3] = srgb_to_linear(cur[..., :3])
            nxt = lin.reshape(h // 2, 2, w // 2, 2, -1).mean((1, 3))
            nxt[..., :3] = linear_to_srgb(nxt[..., :3])
        elif kind == "normal":
            xy = cur[..., :2] * 2 - 1
            z = np.sqrt(np.clip(1 - (xy ** 2).sum(-1, keepdims=True), 0, 1))
            n = np.concatenate([xy, z], -1).reshape(h // 2, 2, w // 2, 2, 3).mean((1, 3))
            n /= np.linalg.norm(n, axis=-1, keepdims=True) + 1e-9
            nxt = np.concatenate([n[..., :2] * 0.5 + 0.5, cur[::2, ::2, 2:]], -1) if cur.shape[2] > 2 else n[..., :2] * 0.5 + 0.5
        else:
            nxt = cur.reshape(h // 2, 2, w // 2, 2, -1).mean((1, 3))
        out.append(nxt.astype(np.float32))
        cur = nxt
    return out


def write(path, img, fmt, kind="data"):
    """img: H x W x C floats 0..1 (stored space; sRGB formats take sRGB-encoded colour). Returns per-mip RMS
    error of the top level for checking."""
    h, w = img.shape[:2]
    chain = mips(img.astype(np.float32), kind)
    dxgi, bs = FMT[fmt]
    datas = [encode(m, fmt) for m in chain]
    top = ((h + 3) // 4) * ((w + 3) // 4) * bs
    hdr = struct.pack("<4sIIIIIII44x", b"DDS ", 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000, h, w, top, 0,
                      len(chain))
    hdr += struct.pack("<II4s20x", 32, 0x4, b"DX10")                 # pixel format: FourCC DX10
    hdr += struct.pack("<IIIII", 0x1000 | 0x400000 | 0x8, 0, 0, 0, 0)  # caps: texture, mipmap, complex
    hdr += struct.pack("<IIIII", dxgi, 3, 0, 1, 0)                     # DX10: format, TEXTURE2D, -, array 1
    assert len(hdr) == 4 + 124 + 20
    with open(path, "wb") as f:
        f.write(hdr)
        for d in datas:
            f.write(d)
    dec = decode(datas[0], fmt, h, w)
    ch = dec.shape[-1]
    return float(np.sqrt(((dec - img[..., :ch]) ** 2).mean()))


def read(path):
    """-> (fmt name, list of decoded mip arrays) for checks"""
    raw = open(path, "rb").read()
    h, w, mipn = struct.unpack_from("<III", raw, 12)[0], struct.unpack_from("<I", raw, 16)[0], \
        struct.unpack_from("<I", raw, 28)[0]
    dxgi = struct.unpack_from("<I", raw, 128)[0]
    fmt = [k for k, v in FMT.items() if v[0] == dxgi][0]
    off, out = 148, []
    for _ in range(mipn):
        n = ((h + 3) // 4) * ((w + 3) // 4) * FMT[fmt][1]
        out.append(decode(raw[off:off + n], fmt, h, w))
        off += n
        h, w = max(1, h // 2), max(1, w // 2)
    assert off == len(raw), "size mismatch"
    return fmt, out


if __name__ == "__main__" and "--selftest" in sys.argv:
    import os
    import tempfile
    rng = np.random.default_rng(1)
    yy, xx = np.mgrid[0:64, 0:64] / 63.0
    img = np.dstack([xx, yy, 0.5 + 0.5 * np.sin(xx * 9), (xx * yy)]).astype(np.float32)
    img[:16, :16] += rng.normal(0, 0.05, (16, 16, 4))
    img = np.clip(img, 0, 1)
    d = tempfile.mkdtemp()
    for fmt, kind in (("BC1_SRGB", "srgb"), ("BC3_SRGB", "srgb"), ("BC4", "data"), ("BC5", "normal")):
        p = os.path.join(d, fmt + ".dds")
        e = write(p, img, fmt, kind)
        f2, ch = read(p)
        print("%-9s rms %.4f  mips %d  %d bytes" % (fmt, e, len(ch), os.path.getsize(p)))
        assert f2 == fmt and e < 0.03 and ch[-1].shape[:2] == (1, 1)
    print("DDS SELFTEST OK")
