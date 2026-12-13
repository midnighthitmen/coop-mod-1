"""Stage 7 contact sheets from stage7.json (py -3.12 tools/jack2/rom_sheet.py research/jack_v2/stage7):
  rig_v###.png  skeleton + weight colours + the check report
  rom_v###.png  every test pose: front / side / 3/4 textured + stretch heat (red = stretched, blue = squashed)
"""
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFont

STAGE = os.path.abspath(sys.argv[1])
D = json.load(open(os.path.join(STAGE, "stage7.json")))
F = D["files"]


def font(sz):
    for f in ("C:/Windows/Fonts/consola.ttf", "/usr/share/fonts/TTF/DejaVuSansMono.ttf"):
        if os.path.exists(f):
            return ImageFont.truetype(f, sz)
    return ImageFont.load_default()


F_S, F_M, F_L = font(18), font(22), font(30)


def load(k, size=None):
    im = Image.open(F[k]).convert("RGB")
    if size:
        im = im.resize(size)
    return im


def label(im, text, col=(255, 255, 255)):
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, im.width, 26), fill=(0, 0, 0))
    d.text((5, 2), text, fill=col, font=F_S)
    return im


def next_name(prefix):
    n = 1
    while os.path.exists(os.path.join(STAGE, "%s_v%03d.png" % (prefix, n))):
        n += 1
    return os.path.join(STAGE, "%s_v%03d.png" % (prefix, n))


def flag(ok):
    return (120, 230, 120) if ok else (255, 120, 100)


def main():
    # ---- rig page
    tiles = [label(load("skeleton_front"), "skeleton front (gold)"), label(load("skeleton_side"), "skeleton side"),
             label(load("skeleton_hand_top", (440, 560)), "hand bones"),
             label(load("weights_front"), "weights: colour = bone"), label(load("weights_back"), "weights back"),
             label(load("weights_side"), "weights side"), label(load("weights_q34"), "weights 3/4"),
             label(load("weights_hand_top", (440, 560)), "hand weights top"),
             label(load("weights_hand_front", (440, 560)), "hand weights front")]
    W = 440 * len(tiles)
    page = Image.new("RGB", (W, 560 + 900), (18, 18, 20))
    for i, im in enumerate(tiles):
        page.paste(im, (i * 440, 0))
    d = ImageDraw.Draw(page)
    y = 580
    d.text((20, y), "%s  rig: %d bones (%d virtual)" % (D["label"], len(D["bones"]),
                                                       sum(b["kind"] == "virtual" for b in D["bones"])),
           fill=(230, 230, 230), font=F_L)
    y += 50
    s = D["sanity"]
    checks = [("weights sum to 1 (max error)", "%.1e" % s["sum_err"], s["sum_err"] < 1e-4),
              ("influences per vertex (max)", s["max_influences"], s["max_influences"] <= 4),
              ("8-bit rounding error (max)", "%.4f" % s["quantise_err"], s["quantise_err"] < 0.006),
              ("left/right weight difference (max)", "%.3f (+%d centre-line points)" % (s["symmetry_err"], s.get("midline_points", 0)), s["symmetry_err"] < 0.02),
              ("mirror vertices found", "%.0f %%" % (s["mirror_verts_matched"] * 100), s["mirror_verts_matched"] > 0.95),
              ("weights on far-away bones", s["stray_far_weights"], s["stray_far_weights"] == 0),
              ("rest pose reproduces the mesh (max m)", "%.1e" % s["rest_identity_err"], s["rest_identity_err"] < 1e-5)]
    for name, val, ok in checks:
        d.text((20, y), "%-40s %s" % (name, val), fill=flag(ok), font=F_M)
        y += 32
    y += 10
    d.text((20, y), "rest direction vs our first Jack (built to the stand-in's A-pose), degrees; over 5 in red:",
           fill=(230, 230, 230), font=F_M)
    y += 34
    items = sorted(D["direction_vs_first_jack_deg"].items())
    per = (len(items) + 2) // 3
    for i, (k, v) in enumerate(items):
        x = 20 + (i // per) * (W // 3)
        d.text((x, y + (i % per) * 24), "%-42s %5.1f" % (k.replace("Bip01_", "").replace("bip01_", ""), v),
               fill=flag(v <= 5), font=F_S)
    out = next_name("rig")
    page.save(out)
    print("rig sheet:", out)

    # ---- ROM page
    poses = list(D["poses"].keys())
    TW, TH = 330, 420
    cols = 4
    rows = len(poses)
    page = Image.new("RGB", (TW * cols * 2 + 40, (TH + 120) * ((rows + 1) // 2)), (18, 18, 20))
    d = ImageDraw.Draw(page)
    for i, p in enumerate(poses):
        x0 = (i % 2) * (TW * cols + 40)
        y0 = (i // 2) * (TH + 120)
        ims = [load("rom_%s_front" % p, (TW, TH)), load("rom_%s_side" % p, (TW, TH)), load("rom_%s_q34" % p, (TW, TH)),
               load("heat_%s_front" % p, (TW, TH))]
        for j, im in enumerate(ims):
            page.paste(label(im, p if j == 0 else ("stretch heat" if j == 3 else "")), (x0 + j * TW, y0))
        m = D["poses"][p]
        b = m["jack_body"]
        line1 = "body: squashed %d  stretched %d  flipped %d   sweater flipped %d  trousers flipped %d" % (
            b["edges_squashed_0.6"], b["edges_stretched_1.5"], b["flipped_tris"],
            m["jack_sweater"]["flipped_tris"], m["jack_trousers"]["flipped_tris"])
        vr = m["volume_ratio"]
        line2 = "wrist ring %.2f   volume: elbow %.2f knee %.2f shoulder %.2f" % (
            m["wrist_ring_ratio"], vr["elbow_L"], vr["knee_L"], vr["shoulder_L"])
        line3 = ""
        if "sweater_inside_body" in m:
            a, n = m["sweater_inside_body"]
            c, n2 = m["trousers_inside_body"]
            line3 = "body through sweater %.1f %%   through trousers %.1f %%" % (100 * a / max(n, 1), 100 * c / max(n2, 1))
        ok1 = b["flipped_tris"] == 0
        d.text((x0 + 8, y0 + TH + 8), line1, fill=flag(ok1), font=F_S)
        d.text((x0 + 8, y0 + TH + 36), line2, fill=flag(m["wrist_ring_ratio"] > 0.85), font=F_S)
        d.text((x0 + 8, y0 + TH + 64), line3, fill=(200, 200, 200), font=F_S)
    out = next_name("rom")
    page.save(out)
    print("rom sheet:", out)
    # hands
    hk = [k for k in F if k.startswith("rom_") and ("hand_top" in k or "hand_front" in k)]
    if hk:
        hk.sort()
        page = Image.new("RGB", (400 * len(hk), 430), (18, 18, 20))
        for i, k in enumerate(hk):
            page.paste(label(load(k, (400, 400)), k[4:].replace("_", " ")), (i * 400, 30))
        out = next_name("hands")
        page.save(out)
        print("hands sheet:", out)


main()
