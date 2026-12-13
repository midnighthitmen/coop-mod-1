"""Our rig's rest directions against the stand-in splicer's real resting skeleton (logged by the mod as numbers only:
<game>/Build/Final/coop/standin_rest.txt). The plan's target: within 3-5 degrees.

    py -3.12 tools/jack2/rest_compare.py <standin_rest.txt> research/jack_v2/stage7/stage7.json
"""
import json
import sys
import numpy as np

UU, FLOOR = 171.35 / 1.88, 85.0       # as tools/jack2/stage8.py


def to_game(p):
    p = np.asarray(p, np.float64)
    return np.array([-p[1] * UU, -p[0] * UU, p[2] * UU - FLOOR])


def read_rest(path):
    models, cur = {}, None
    for line in open(path, encoding="utf-8", errors="replace"):
        w = line.split()
        if not w:
            continue
        if w[0] == "model":
            cur = models.setdefault(w[1], {"feet": float(w[4]), "bones": {}})
            continue
        cur["bones"][w[0].lower()] = {"parent": w[1].lower(), "pos": np.array([float(x) for x in w[2:5]])}
    return models


def main():
    models = read_rest(sys.argv[1])
    ours = json.load(open(sys.argv[2]))["bones"]
    pos = {b["name"].lower(): to_game(b["head"]) for b in ours if b["kind"] == "mapped"}
    par = {b["name"].lower(): (b["parent"] or "").lower() for b in ours if b["kind"] == "mapped"}
    for name, m in models.items():
        tb = m["bones"]
        print("stand-in %s: %d bones" % (name, len(tb)))
        rows = []
        for n, p in par.items():
            if not p or n not in tb or p not in tb or p not in pos:
                continue
            a, b = pos[n] - pos[p], tb[n]["pos"] - tb[p]["pos"]
            if np.linalg.norm(a) < 0.5 or np.linalg.norm(b) < 0.5:
                continue
            ang = np.degrees(np.arccos(np.clip(a @ b / np.linalg.norm(a) / np.linalg.norm(b), -1, 1)))
            rows.append((ang, "%s>%s" % (p, n), np.linalg.norm(a), np.linalg.norm(b)))
        for ang, pair, la, lb in sorted(rows, reverse=True):
            print("  %-34s %5.1f deg  %s  length ours %.1f theirs %.1f" % (pair, ang, "OK " if ang <= 5 else "OFF", la, lb))
        sole = m["feet"] - 1.5
        for b in ("bip01_pelvis", "bip01_l_foot", "bip01_head"):
            if b in tb and b in pos:
                print("  height above sole %-14s ours %.1f theirs %.1f" % (b, pos[b][2] + FLOOR, tb[b]["pos"][2] - sole))
        ok = sum(1 for r in rows if r[0] <= 5)
        print("  %d of %d directions within 5 deg" % (ok, len(rows)))


main()
