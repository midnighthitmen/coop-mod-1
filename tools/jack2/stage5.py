"""Stage 5 (Blender, background): Jack's hair (paint + helmet + cards) and brows on the dressed figure.

blender -b --factory-startup --python tools/jack2/stage5.py -- <out folder> [--samples 64]

Saves jack_v### (numbering runs on across the stage folders), the clay / silhouette views for sheet.py (helmet
only - the alpha cards are left out of the clay), coloured full-body views and Cycles head close-ups (hair_*.png),
the strand atlas (hair_atlas.png), and writes stage5.json.
"""
import json
import os
import sys

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import stage1 as S1       # noqa: E402
import stage4 as S4       # noqa: E402
import clothes as CL      # noqa: E402
import hair as HR         # noqa: E402

OUT = S1.OUT


def cards_inside_head(cards, head):
    """share of card vertices inside (or within 0.3 mm of) the scalp"""
    bvh = CL.world_bvh([head])
    mw = cards.matrix_world
    bad = n = 0
    for v in list(cards.data.vertices)[::3]:
        p = mw @ v.co
        loc, nor, _, _ = bvh.find_nearest(p)
        if loc is None:
            continue
        n += 1
        if (p - loc).dot(nor) < 0.0003:
            bad += 1
    return bad / max(n, 1)


def main():
    B = S4.build_all()
    tc, tj, c, body, joints, hobs, cc, cl, lm = (B[k] for k in ("tc", "tj", "c", "body", "joints", "hobs", "cc", "cl", "lm"))
    hc = S1.collection("hair")
    hr = HR.build(hc, hobs["head"], [hobs["ear_L"], hobs["ear_R"]], lm, OUT)
    bpy.context.view_layer.update()
    checks = {
        "cards_inside_scalp": round(cards_inside_head(hr["cards"], hobs["head"]), 4),
        "helmet_inside_scalp": round(S4.gap_check(hr["helmet"], [hobs["head"]]), 4),
    }
    print("HAIR", hr["stats"], "CHECKS", checks)

    # ---- clay / silhouette: body + head + clothes + helmet (cards and paint are alpha: shown in colour only)
    keep = S4.keep_materials(list(c.objects) + list(cc.objects) + list(hc.objects))
    sc, cam, ko, fo, clay = S1.setup_scene()
    data = {"stature": S1.S, "heads": S1.P.HEADS,
            "camera": {"ortho_scale": S1.ORTHO, "cam_z": S1.CAM_Z, "res": [S1.RES_X, S1.RES_Y]},
            "guides": dict(S1.H), "head": S1.P.HEAD, "subjects": {}}
    tm = S1.measure(list(tc.objects), tj)
    files = S1.render_subject(sc, cam, ko, fo, clay, tc.name, [tc, c, cc, hc], "target")
    data["subjects"]["target"] = {"measure": tm, "checks": S1.compare(tm), "files": files}
    view = S1.collection("dressed")
    for ob in list(c.objects) + list(cc.objects) + [hr["helmet"]]:
        view.objects.link(ob)
        for col in (c, cc, hc):
            if ob.name in col.objects:
                col.objects.unlink(ob)
    files = S1.render_subject(sc, cam, ko, fo, clay, view.name, [tc, c, cc, hc, view], "current")
    data["subjects"]["current"] = {"measure": {}, "checks": [], "files": files}
    S4.restore_materials(keep)
    for ob in (hr["cards"], hr["paint"]):
        view.objects.link(ob)
        hc.objects.unlink(ob)

    # ---- coloured full-body views (Eevee; skin a plain warm tone until stage 6)
    skin = CL.mat("SkinFlat", (0.50, 0.33, 0.25), 0.5)
    for ob in (body, hobs["head"], hobs["ear_L"], hobs["ear_R"]):
        ob.data.materials.clear()
        ob.data.materials.append(skin)
    for cl_ in bpy.data.collections:
        cl_.hide_render = cl_.name != view.name
    sc.render.engine = "BLENDER_EEVEE"
    sc.view_settings.view_transform = "AgX"
    sc.render.film_transparent = False
    sc.eevee.taa_render_samples = 128
    ko.data.energy = 4.0
    fo.data.energy = 1.0
    for v, yaw in (("front", 0), ("q34", 35), ("back", 180), ("side", 90)):
        S1.place_camera(cam, ko, fo, yaw)
        f = os.path.join(OUT, "current_col_%s.png" % v)
        sc.render.filepath = f
        bpy.ops.render.render(write_still=True)
        data["subjects"]["current"]["files"]["col_" + v] = f

    # ---- head close-ups (Cycles)
    sc.cycles.transparent_max_bounces = 48
    sc.cycles.max_bounces = 16
    hcen = (0.0, -0.005, 1.775)
    centres = {      # name: (look-at point, camera yaw, elevation, distance); yaw + = toward his left
        "front": (hcen, 0, 3, 0.62),
        "q34_left": (hcen, 40, 8, 0.62),
        "q34_right": (hcen, -40, 8, 0.62),
        "side_left": (hcen, 90, 3, 0.62),
        "side_right": (hcen, -90, 3, 0.62),
        "back": ((0.0, 0.02, 1.765), 180, 6, 0.62),
        "back_q34": ((0.0, 0.02, 1.775), 140, 18, 0.62),
        "top": ((0.0, 0.0, 1.83), 25, 55, 0.55),
        "part": ((0.025, -0.03, 1.85), 25, 40, 0.36),
        "brows": ((0.0, -0.08, 1.775), 12, 2, 0.30),
    }
    data["subjects"]["current"]["files"].update(S4.closeups(sc, data, (view.name,), centres, prefix="hair_"))

    n = S4.next_blend()
    data["subjects"]["current"]["label"] = "NEW JACK v%03d" % n
    data["subjects"]["current"]["hair_stats"] = hr["stats"]
    data["subjects"]["current"]["hair_checks"] = checks
    with open(os.path.join(OUT, "stage5.json"), "w") as f:
        json.dump(data, f, indent=1, default=lambda o: list(o))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "jack_v%03d.blend" % n))
    print("STAGE5 OK v%03d" % n, hr["stats"], checks)


main()
