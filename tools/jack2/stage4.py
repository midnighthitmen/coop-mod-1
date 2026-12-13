"""Stage 4 (Blender, background): Jack's clothes on the new body + head, checked and rendered for the fold review.

blender -b --factory-startup --python tools/jack2/stage4.py -- <out folder> [--samples 64]

Saves jack_v###.blend (never overwriting), renders the full-body clay / silhouette views for sheet.py, coloured
full-body views (base colours only - textures are stage 6) and Cycles close-ups for the fold review (roll-neck,
cuffs, hem band, back, knees, shoes), and writes stage4.json.
"""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import stage1 as S1       # noqa: E402
import stage2 as S2       # noqa: E402
import head as HD         # noqa: E402
import clothes as CL      # noqa: E402

OUT = S1.OUT
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
SAMPLES = int(ARGS[ARGS.index("--samples") + 1]) if "--samples" in ARGS else 64
CLOSE_RES = (900, 900)


def next_blend():
    """the jack_v### numbering runs on across the stage folders (stage3 saved v001-v004)"""
    import glob
    used = [int(os.path.basename(f)[6:9]) for f in glob.glob(os.path.join(OUT, "..", "stage*", "jack_v[0-9][0-9][0-9].blend"))]
    return max(used + [0]) + 1


def keep_materials(objs):
    keep = {}
    for ob in objs:
        if ob.type != "MESH":
            continue
        idx = np.zeros(len(ob.data.polygons), dtype=np.int32)
        ob.data.polygons.foreach_get("material_index", idx)
        keep[ob.name] = ([m for m in ob.data.materials], idx)
    return keep


def restore_materials(keep):
    for name, (ms, idx) in keep.items():
        ob = bpy.data.objects[name]
        ob.data.materials.clear()
        for m in ms:
            ob.data.materials.append(m)
        ob.data.polygons.foreach_set("material_index", idx)
        ob.data.update()


def gap_check(outer, inner_objs, samples=4000):
    """how much of a garment is closer than 1 mm to (or inside) what is under it: share of sampled vertices"""
    bvh = CL.world_bvh(inner_objs)
    dg = bpy.context.evaluated_depsgraph_get()
    ev = outer.evaluated_get(dg)
    me = ev.to_mesh()
    mw = outer.matrix_world
    vs = [mw @ v.co for v in me.vertices]
    ev.to_mesh_clear()
    step = max(1, len(vs) // samples)
    bad = 0
    n = 0
    for p in vs[::step]:
        loc, nor, _, d = bvh.find_nearest(p)
        if loc is None:
            continue
        n += 1
        if (p - loc).dot(nor) < 0.001:
            bad += 1
    return bad / max(n, 1)


def closeups(sc, data, coll_names, centres, prefix="fold_"):
    files = {}
    sc.render.engine = "CYCLES"
    sc.cycles.samples = SAMPLES
    sc.cycles.use_denoising = True
    sc.render.film_transparent = False
    sc.view_settings.view_transform = "AgX"
    sc.render.resolution_x, sc.render.resolution_y = CLOSE_RES
    for c in bpy.data.collections:
        c.hide_render = c.name not in coll_names
    cd = bpy.data.cameras.new("CloseCam")
    cd.lens = 70
    cam = bpy.data.objects.new("CloseCam", cd)
    sc.collection.objects.link(cam)
    sc.camera = cam
    for o in [o for o in sc.collection.objects if o.type == "LIGHT"]:
        o.hide_render = True
    lights = {}
    for nm, e, size in (("CKey", 60.0, 0.8), ("CFill", 12.0, 2.0), ("CRim", 40.0, 0.6)):
        ld = bpy.data.lights.new(nm, "AREA")
        ld.energy = e
        ld.size = size
        lo = bpy.data.objects.new(nm, ld)
        sc.collection.objects.link(lo)
        lights[nm] = lo

    def aim(ob, pos, at):
        ob.location = pos
        ob.rotation_euler = (at - pos).to_track_quat("-Z", "Y").to_euler()

    def around(c, yaw, elev, dist):
        a = math.radians(yaw - 90)
        e = math.radians(elev)
        return c + Vector((dist * math.cos(e) * math.cos(a), dist * math.cos(e) * math.sin(a), dist * math.sin(e)))
    for name, (c, yaw, elev, dist) in centres.items():
        c = Vector(c)
        aim(cam, around(c, yaw, elev, dist), c)
        aim(lights["CKey"], around(c, yaw - 45, 40, 2.2), c)
        aim(lights["CFill"], around(c, yaw + 70, 5, 2.6), c)
        aim(lights["CRim"], around(c, yaw + 165, 30, 2.0), c)
        f = os.path.join(OUT, "%s%s.png" % (prefix, name))
        sc.render.filepath = f
        bpy.ops.render.render(write_still=True)
        files[prefix + name] = f
    return files


def build_all():
    """target mannequin + body + head + clothes (shared by stage 4 and later stages)"""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    tc, tj = S1.build_target()
    c = S1.collection("body")
    cage, body, joints = S2.make_body(c)
    bv = np.array([tuple(v.co) for v in body.data.vertices])
    s = bv[np.abs(bv[:, 2] - 1.60) < 0.006]
    neck_y = 0.5 * (s[:, 1].min() + s[:, 1].max())
    root, hobs, lm, hcage = HD.build_head(c, neck_y)
    bpy.context.view_layer.update()
    cc = S1.collection("clothes")
    jj = dict(joints)
    jj["neck_y"] = neck_y
    cl = CL.build(cc, body, [hobs["head"]], jj)
    bpy.context.view_layer.update()
    return dict(tc=tc, tj=tj, c=c, cage=cage, body=body, joints=joints, root=root, hobs=hobs, lm=lm, hcage=hcage,
                cc=cc, cl=cl)


def main():
    B = build_all()
    tc, tj, c, body, joints, hobs, cc, cl = (B[k] for k in ("tc", "tj", "c", "body", "joints", "hobs", "cc", "cl"))

    # ---- checks: garments never inside what is under them
    checks = {
        "trousers_inside_body": gap_check(cl["trousers"], [body]),
        "sweater_inside_body_or_trousers": gap_check(cl["sweater"], [body, cl["trousers"]]),
    }
    print("GAP CHECK", checks)

    # ---- full-body clay / silhouette views (body + head + clothes) for the sheet
    keep = keep_materials(list(c.objects) + list(cc.objects))
    sc, cam, ko, fo, clay = S1.setup_scene()
    data = {"stature": S1.S, "heads": S1.P.HEADS,
            "camera": {"ortho_scale": S1.ORTHO, "cam_z": S1.CAM_Z, "res": [S1.RES_X, S1.RES_Y]},
            "guides": dict(S1.H), "head": S1.P.HEAD, "subjects": {}}
    tm = S1.measure(list(tc.objects), tj)
    files = S1.render_subject(sc, cam, ko, fo, clay, tc.name, [tc, c, cc], "target")
    data["subjects"]["target"] = {"measure": tm, "checks": S1.compare(tm), "files": files}
    # render_subject shows one collection: put body + clothes in one view collection for "current"
    view = S1.collection("dressed")
    for ob in list(c.objects) + list(cc.objects):
        view.objects.link(ob)
        for col in (c, cc):
            if ob.name in col.objects:
                col.objects.unlink(ob)
    files = S1.render_subject(sc, cam, ko, fo, clay, view.name, [tc, c, cc, view], "current")
    data["subjects"]["current"] = {"measure": {}, "checks": [], "files": files}
    restore_materials(keep)

    # ---- coloured full-body views (Eevee, base colours; skin a plain warm tone for now)
    skin = CL.mat("SkinFlat", (0.50, 0.33, 0.25), 0.5)
    for ob in (body, hobs["head"], hobs["ear_L"], hobs["ear_R"]):
        ob.data.materials.clear()
        ob.data.materials.append(skin)
    for cl_ in bpy.data.collections:
        cl_.hide_render = cl_.name != view.name
    sc.render.engine = "BLENDER_EEVEE"
    sc.view_settings.view_transform = "AgX"
    sc.render.film_transparent = False
    ko.data.energy = 4.0
    fo.data.energy = 1.0
    for v, yaw in (("front", 0), ("q34", 35), ("back", 180), ("side", 90)):
        S1.place_camera(cam, ko, fo, yaw)
        f = os.path.join(OUT, "current_col_%s.png" % v)
        sc.render.filepath = f
        bpy.ops.render.render(write_still=True)
        data["subjects"]["current"]["files"]["col_" + v] = f

    # ---- fold review close-ups (Cycles)
    sh, el, wr = joints["shoulder"], joints["elbow"], joints["wrist"]
    knee = joints["knee"]
    centres = {      # name: (look-at point, camera yaw, elevation, distance)
        "collar_q34": ((0, -0.01, 1.60), 30, 5, 0.75),
        "collar_back": ((0, 0.02, 1.60), 160, 10, 0.75),
        "torso_front": ((0, -0.05, 1.27), 15, 0, 1.6),
        "torso_back": ((0, 0.05, 1.27), 180, 5, 1.6),
        "sleeve_front": (((sh + el) * 0.5 + Vector((0, -0.02, 0))), 20, 15, 1.1),
        "sleeve_under": (((sh + el) * 0.5), 10, -40, 1.0),
        "cuff": (tuple(wr + Vector((-0.06, 0, 0))), 25, 10, 0.55),
        "hem": ((0, -0.05, 1.02), 25, 5, 0.9),
        "knees": ((0, -0.05, knee.z), 25, 5, 1.3),
        "knee_back": ((0, 0.05, knee.z), 170, 5, 1.2),
        "shoes": ((0, -0.10, 0.06), 30, 18, 0.75),
        "shoe_side": ((0.10, -0.10, 0.05), 90, 8, 0.6),
    }
    data["subjects"]["current"]["files"].update(closeups(sc, data, (view.name,), centres))

    n = next_blend()
    data["subjects"]["current"]["label"] = "NEW JACK v%03d" % n
    data["subjects"]["current"]["gap_checks"] = checks
    data["subjects"]["current"]["stats"] = {
        ob.name: len(ob.data.polygons) for ob in cc.objects if ob.type == "MESH"}
    with open(os.path.join(OUT, "stage4.json"), "w") as f:
        json.dump(data, f, indent=1, default=lambda o: list(o))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "jack_v%03d.blend" % n))
    print("STAGE4 OK v%03d" % n, data["subjects"]["current"]["stats"])


if __name__ == "__main__":
    main()
