"""Comparison sheet for a stage folder written by stage1.py (plain Python 3 + Pillow + numpy, no Blender).

python tools/jack2/sheet.py <stage folder> [reference folder]

Writes into the stage folder (git-ignored: it contains official reference pictures, which are never published):
  sheet_v###.png   - target vs current in 4 views with head/landmark guide lines, silhouette overlays (+ IoU),
                     greyscale / flipped / squinted checks, and the measurement table
  refboard.png     - the official reference pictures used for Jack, side by side with the target mannequin
"""
import glob
import json
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageOps, ImageFilter

STAGE = os.path.abspath(sys.argv[1])
REFS = os.path.abspath(sys.argv[2]) if len(sys.argv) > 2 else os.path.join(STAGE, "..", "..", "jack_refs")
JS = [f for f in ("stage6.json", "stage5.json", "stage4.json", "stage3.json", "stage2.json", "stage1.json") if os.path.exists(os.path.join(STAGE, f))][0]
D = json.load(open(os.path.join(STAGE, JS)))
CUR = D["subjects"]["current"].get("label", "CURRENT")
CAM = D["camera"]
RX, RY = CAM["res"]
PPM = RY / CAM["ortho_scale"]          # pixels per metre (ortho scale spans the larger side = height)


def font(sz):
    for f in ("arial.ttf", "DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(f, sz)
        except OSError:
            pass
    return ImageFont.load_default()


F_S, F_M, F_L = font(16), font(22), font(32)


def zpix(z):
    return int(RY / 2 - (z - CAM["cam_z"]) * PPM)


def guides(img, color=(255, 210, 60)):
    """Head-stack lines (every head from the top) and named landmark lines."""
    d = ImageDraw.Draw(img, "RGBA")
    S, h = D["stature"], D["head"]
    n = 0
    z = S
    while z > -0.01:
        y = zpix(z)
        d.line([(0, y), (RX, y)], fill=color + (150,), width=1)
        d.text((4, y - 18), "%d" % n, fill=color + (230,), font=F_S)
        n += 1
        z = S - n * h
    y = zpix(0)
    d.line([(0, y), (RX, y)], fill=color + (200,), width=2)
    for name in ("eye", "chin", "acromion", "nipple", "navel", "trochanter", "crotch", "knee"):
        y = zpix(D["guides"][name])
        d.line([(RX - 170, y), (RX, y)], fill=(120, 200, 255, 200), width=1)
        d.text((RX - 168, y - 17), name, fill=(120, 200, 255, 255), font=F_S)
    return img


def load(path, mode="RGB"):
    return Image.open(path).convert(mode)


def sil_mask(path):
    a = np.asarray(Image.open(path).convert("RGBA"))[..., 3]
    return a > 127


def iou(a, b):
    u = np.logical_or(a, b).sum()
    return float(np.logical_and(a, b).sum() / u) if u else 0.0


def overlay(ma, mb):
    out = np.full(ma.shape + (3,), 245, np.uint8)
    out[ma & ~mb] = (220, 70, 60)       # target only: red
    out[mb & ~ma] = (60, 110, 230)      # current only: blue
    out[ma & mb] = (70, 70, 70)         # both: dark grey
    return Image.fromarray(out)


def label(img, text, color=(255, 255, 255)):
    d = ImageDraw.Draw(img)
    d.rectangle([0, 0, RX, 36], fill=(0, 0, 0))
    d.text((8, 4), text, fill=color, font=F_M)
    return img


def next_name(prefix):
    n = 1
    while os.path.exists(os.path.join(STAGE, "%s_v%03d.png" % (prefix, n))):
        n += 1
    return os.path.join(STAGE, "%s_v%03d.png" % (prefix, n))


def main():
    T, C = D["subjects"]["target"], D["subjects"]["current"]
    views = ["front", "side", "back", "q34"]
    tiles = []
    # row 1: clay renders with guides, target | current per view
    row = []
    for v in views:
        row.append(label(guides(load(T["files"]["clay_" + v])), "TARGET  %s" % v, (255, 220, 120)))
        row.append(label(guides(load(C["files"]["clay_" + v])), "%s  %s" % (CUR, v), (150, 190, 255)))
    tiles.append(row)
    # row 2: silhouette overlays per view, then greyscale/flip/squint of the current front
    row, ious = [], {}
    for v in views:
        ma, mb = sil_mask(T["files"]["sil_" + v]), sil_mask(C["files"]["sil_" + v])
        ious[v] = iou(ma, mb)
        row.append(label(guides(overlay(ma, mb), (200, 150, 0)), "%s shape match %.0f %%" % (v, ious[v] * 100), (255, 255, 255)))
    cf = load(C["files"]["clay_front"])
    row.append(label(ImageOps.grayscale(cf).convert("RGB"), CUR.lower() + ": greyscale"))
    row.append(label(ImageOps.mirror(cf), CUR.lower() + ": flipped"))
    row.append(label(cf.filter(ImageFilter.GaussianBlur(10)), CUR.lower() + ": squint"))
    tf = load(T["files"]["clay_front"])
    row.append(label(tf.filter(ImageFilter.GaussianBlur(10)), "target: squint"))
    tiles.append(row)
    W = RX * 8
    sheet = Image.new("RGB", (W, RY * 2 + 900), (18, 18, 20))
    for r, rr in enumerate(tiles):
        for i, im in enumerate(rr):
            sheet.paste(im, (i * RX, r * RY))
    # measurement table
    d = ImageDraw.Draw(sheet)
    y0 = RY * 2 + 20
    d.text((20, y0), "Measurements (metres; both at Jack's 1.88 m).  Shapes: red = target only, blue = %s only, grey = both" % CUR.lower(),
           fill=(230, 230, 230), font=F_L)
    tchk = {c["name"]: c for c in T["checks"]}
    cchk = {c["name"]: c for c in C["checks"]}
    names = [c["name"] for c in T["checks"]] + [c["name"] for c in C["checks"] if c["name"] not in tchk]
    tchk.update({c["name"]: c for c in C["checks"] if c["name"] not in tchk})
    cols = 3
    per = (len(names) + cols - 1) // cols
    for i, n in enumerate(names):
        x = 20 + (i // per) * (W // cols)
        y = y0 + 60 + (i % per) * 34
        t = tchk[n]
        d.text((x, y), "%-14s" % n, fill=(200, 200, 200), font=F_M)
        d.text((x + 230, y), "target %.3f" % t["target"], fill=(255, 220, 120), font=F_M)
        c = cchk.get(n)
        if c:
            col = (120, 230, 120) if c["ok"] else (255, 110, 100)
            d.text((x + 430, y), "current %.3f (%+.0f %%)" % (c["value"], c["err_pct"]), fill=col, font=F_M)
        else:
            d.text((x + 430, y), "current: not measurable", fill=(140, 140, 140), font=F_M)
    out = next_name("sheet")
    sheet.save(out)
    print("sheet:", out)
    print("shape match:", {k: round(v, 3) for k, v in ious.items()})

    # stage 4+: colour views beside the full-body reference, and the fold (stage 4) / hair (stage 5) close-ups
    if "col_front" in C["files"]:
        pre = next((p for p in ("tex_", "hair_") if any(k.startswith(p) for k in C["files"])), "fold_")
        cols = [label(load(C["files"]["col_" + v]), "%s  colour %s" % (CUR, v), (150, 190, 255))
                for v in ("front", "q34", "side", "back")]
        refs = [("located_via_wiki/Jack_1.jpg", "reference (BaS model render)")]
        if pre == "hair_":
            refs = [("located_via_wiki/Jack_2.jpg", "reference: BaS head"),
                    ("located_via_wiki/Jack_Ryan_Portrait.png", "reference: BS1 ID photo"),
                    ("located_via_wiki/Jackrescue.PNG", "reference: back of head")]
        if pre == "tex_":
            refs = [("located_via_wiki/Jack_1.jpg", "reference: BaS model"),
                    ("located_via_wiki/Jack_Hands.jpg", "reference: BS1 arms"),
                    ("located_via_wiki/Jack_2.jpg", "reference: BaS head")]
        for rp, rl in refs:
            fp = os.path.join(REFS, rp)
            if os.path.exists(fp):
                r = Image.open(fp).convert("RGB")
                r.thumbnail((RX, RY))
                cols.append(label(r, rl, (255, 220, 120)))
        folds = sorted(k for k in C["files"] if k.startswith(pre))
        TS = 450
        per_row = 8
        nrows = (len(folds) + per_row - 1) // per_row
        W = max(RX * len(cols), TS * per_row)
        page = Image.new("RGB", (W, RY + TS * nrows), (18, 18, 20))
        for i, im in enumerate(cols):
            page.paste(im, (i * RX, 0))
        for i, k in enumerate(folds):
            im = load(C["files"][k]).resize((TS, TS))
            page.paste(label(im, k[len(pre):].replace("_", " ")), ((i % per_row) * TS, RY + (i // per_row) * TS))
        out = next_name({"tex_": "tex", "hair_": "hair"}.get(pre, "folds"))
        page.save(out)
        print("folds:", out)

    # reference board: official pictures (never published) beside the target
    picks = ["located_via_wiki/Jack_1.jpg", "located_via_wiki/Jack_Ryan_Portrait.png", "located_via_wiki/Jack_Hands.jpg",
             "located_via_wiki/BioShock-R-hands-normal.jpg", "located_via_wiki/Jackrescue.PNG", "located_via_wiki/Jackhijack.PNG"]
    ims = []
    for p in picks:
        fp = os.path.join(REFS, p)
        if os.path.exists(fp):
            im = Image.open(fp).convert("RGB")
            im.thumbnail((900, 1100))
            ims.append((os.path.basename(p), im))
    ims.append(("target mannequin (ours)", guides(load(T["files"]["clay_q34"]))))
    bw = sum(im.width for _, im in ims) + 20 * len(ims)
    board = Image.new("RGB", (bw, 1160), (18, 18, 20))
    x = 10
    bd = ImageDraw.Draw(board)
    for name, im in ims:
        board.paste(im, (x, 50))
        bd.text((x, 10), name, fill=(230, 230, 230), font=F_M)
        x += im.width + 20
    board.save(os.path.join(STAGE, "refboard.png"))
    print("refboard:", os.path.join(STAGE, "refboard.png"))


main()
