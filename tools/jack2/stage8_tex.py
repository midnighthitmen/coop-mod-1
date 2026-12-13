"""Stage 8a: the stage-6 texture maps -> block-compressed DDS files for the mod (our own encoder, dds.py).

    py -3.12 tools/jack2/stage8_tex.py <stage6 folder> <out folder>

Channel packing (all OpenGL-style normal maps, Y = +V):
  jack_skin_col   BC3 sRGB  rgb colour, a = translucency
  jack_skin_nrm   BC5       tangent normal XY
  jack_skin_m1    BC5       ambient occlusion, roughness
  jack_skin_m2    BC5       cavity, pore-detail strength
  jack_cloth_col  BC1 sRGB  rgb colour
  jack_cloth_nrm  BC5
  jack_cloth_m1   BC5       ambient occlusion, roughness
  jack_cloth_m2   BC5       region id / 100 (wool .1-.18, trousers .2, leather .3), sheen
  jack_hair       BC3 sRGB  strand atlas, alpha coverage kept in every mip
  detail_*        BC5       tiling detail normals (pores, knit, twill, leather)
"""
import json
import os
import sys
import time
import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dds  # noqa: E402

SRC, OUT = sys.argv[1], sys.argv[2]
TEX = os.path.join(SRC, "textures")
os.makedirs(OUT, exist_ok=True)


def load(name, folder=TEX):
    im = Image.open(os.path.join(folder, name))
    return np.asarray(im.convert("RGBA"), np.float32) / 255.0


def hair_mips(img):
    """mip chain that keeps the share of texels passing the alpha test (0.5) the same at every level"""
    chain = dds.mips(img, "srgb")
    want = (img[..., 3] > 0.5).mean()
    for m in chain[1:]:
        a = m[..., 3]
        lo, hi = 0.25, 4.0
        for _ in range(24):
            mid = (lo * hi) ** 0.5
            if (np.clip(a * mid, 0, 1) > 0.5).mean() < want:
                lo = mid
            else:
                hi = mid
        m[..., 3] = np.clip(a * hi, 0, 1)
    return chain


def write_hair(path, img):
    chain = hair_mips(img)
    dxgi, bs = dds.FMT["BC3_SRGB"]
    datas = [dds.encode(m, "BC3_SRGB") for m in chain]
    h, w = img.shape[:2]
    import struct
    hdr = struct.pack("<4sIIIIIII44x", b"DDS ", 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000, h, w,
                      ((h + 3) // 4) * ((w + 3) // 4) * bs, 0, len(chain))
    hdr += struct.pack("<II4s20x", 32, 0x4, b"DX10")
    hdr += struct.pack("<IIIII", 0x1000 | 0x400000 | 0x8, 0, 0, 0, 0)
    hdr += struct.pack("<IIIII", dxgi, 3, 0, 1, 0)
    with open(path, "wb") as f:
        f.write(hdr)
        for d in datas:
            f.write(d)
    dec = dds.decode(datas[0], "BC3_SRGB", h, w)
    return float(np.sqrt(((dec - img) ** 2).mean()))


t0 = time.time()
rep = {}
skin_col, skin_n, skin_m = load("jack_skin_col.png"), load("jack_skin_normal.png"), load("jack_skin_mask.png")
cloth_col, cloth_n, cloth_m = load("jack_cloth_col.png"), load("jack_cloth_normal.png"), load("jack_cloth_mask.png")
jobs = [
    ("jack_skin_col", skin_col, "BC3_SRGB", "srgb"),
    ("jack_skin_nrm", skin_n[..., :2], "BC5", "normal"),
    ("jack_skin_m1", skin_m[..., [0, 1]], "BC5", "data"),
    ("jack_skin_m2", skin_m[..., [2, 3]], "BC5", "data"),
    ("jack_cloth_col", cloth_col[..., :3], "BC1_SRGB", "srgb"),
    ("jack_cloth_nrm", cloth_n[..., :2], "BC5", "normal"),
    ("jack_cloth_m1", cloth_m[..., [0, 1]], "BC5", "data"),
    ("jack_cloth_m2", cloth_m[..., [2, 3]], "BC5", "data"),
]
for nm in ("pores", "knit", "twill", "leather"):
    jobs.append(("detail_" + nm, load("detail_%s_normal.png" % nm)[..., :2], "BC5", "normal"))
for name, img, fmt, kind in jobs:
    p = os.path.join(OUT, name + ".dds")
    rep[name] = {"fmt": fmt, "rms": round(dds.write(p, img, fmt, kind), 4), "bytes": os.path.getsize(p)}
    print("DDS %-16s %-8s rms %.4f  %.1f MB  %.0fs" % (name, fmt, rep[name]["rms"], rep[name]["bytes"] / 2 ** 20,
                                                        time.time() - t0), flush=True)
p = os.path.join(OUT, "jack_hair.dds")
rep["jack_hair"] = {"fmt": "BC3_SRGB", "rms": round(write_hair(p, load("hair_atlas.png", SRC)), 4),
                    "bytes": os.path.getsize(p)}
total = sum(r["bytes"] for r in rep.values())
rep["_total_MB"] = round(total / 2 ** 20, 1)
tiling = json.load(open(os.path.join(SRC, "stage6.json")))["detail_tiling"]
rep["_tiling"] = tiling
json.dump(rep, open(os.path.join(OUT, "textures.json"), "w"), indent=1)
bad = [k for k, r in rep.items() if not k.startswith("_") and r["rms"] > 0.03]
print("STAGE8_TEX %s total %.1f MB %.0fs" % ("OK" if not bad else "WARN " + ",".join(bad), total / 2 ** 20,
                                                time.time() - t0))
