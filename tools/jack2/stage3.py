"""Stage 3 (Blender, background): Jack's head on the new body, checked against the targets.

blender -b --factory-startup --python tools/jack2/stage3.py -- <out folder> [--samples 64]

Saves jack_v###.blend (never overwriting), renders the full-body clay / silhouette views for sheet.py, large head
close-ups (Cycles, grey clay: front, 3/4 both sides, profile, back 3/4, one-light, from below) and the head's
level-1 wireframe, and writes stage3.json.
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

OUT = S1.OUT
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
SAMPLES = int(ARGS[ARGS.index("--samples") + 1]) if "--samples" in ARGS else 64
HEAD_RES = (1000, 1250)


def next_blend():
    n = 1
    while os.path.exists(os.path.join(OUT, "jack_v%03d.blend" % n)):
        n += 1
    return n


def evaluated_copy(ob, name):
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg))
    tmp = bpy.data.objects.new(name, me)
    tmp.matrix_world = ob.matrix_world.copy()
    return tmp


def head_renders(sc, coll_names, lm, data):
    """large clay close-ups of the head with a perspective 85 mm camera"""
    files = {}
    sc.render.engine = "CYCLES"
    sc.cycles.samples = SAMPLES
    sc.cycles.use_denoising = True
    sc.render.film_transparent = False
    sc.view_settings.view_transform = "AgX"
    sc.render.resolution_x, sc.render.resolution_y = HEAD_RES
    for c in bpy.data.collections:
        c.hide_render = c.name not in coll_names
    cd = bpy.data.cameras.new("HeadCam")
    cd.lens = 85
    cam = bpy.data.objects.new("HeadCam", cd)
    sc.collection.objects.link(cam)
    sc.camera = cam
    for o in [o for o in sc.collection.objects if o.type == "LIGHT"]:
        o.hide_render = True
    lights = {}
    for nm, kind, e, size in (("HKey", "AREA", 22.0, 0.5), ("HFill", "AREA", 4.0, 1.2), ("HRim", "AREA", 14.0, 0.4)):
        ld = bpy.data.lights.new(nm, kind)
        ld.energy = e
        ld.size = size
        lo = bpy.data.objects.new(nm, ld)
        sc.collection.objects.link(lo)
        lights[nm] = lo
    centre = (lm["crown"] + lm["chin"]) * 0.5 + Vector((0, 0, -0.015))

    def aim(ob, pos):
        ob.location = pos
        ob.rotation_euler = (centre - pos).to_track_quat("-Z", "Y").to_euler()

    def around(yaw, elev, dist):
        a = math.radians(yaw - 90)
        e = math.radians(elev)
        return centre + Vector((dist * math.cos(e) * math.cos(a), dist * math.cos(e) * math.sin(a), dist * math.sin(e)))
    views = [  # name, camera yaw, camera elevation, key light yaw offset, key elevation, use fill/rim
        ("front", 0, 0, -40, 35, True), ("q34", 35, 0, -40, 35, True), ("rq34", -35, 0, 40, 35, True),
        ("side", 90, 0, -40, 35, True), ("back34", 150, 0, -40, 35, True),
        ("onelight", 20, 0, -50, 40, False), ("below", 15, -22, -40, 35, True),
    ]
    for name, yaw, elev, kyaw, kel, extra in views:
        aim(cam, around(yaw, elev, 0.78))
        aim(lights["HKey"], around(yaw + kyaw, kel, 1.6))
        aim(lights["HFill"], around(yaw - kyaw * 1.5, 5, 2.0))
        aim(lights["HRim"], around(yaw + 160, 30, 1.6))
        lights["HFill"].hide_render = not extra
        lights["HRim"].hide_render = not extra
        f = os.path.join(OUT, "head_%s.png" % name)
        sc.render.filepath = f
        bpy.ops.render.render(write_still=True)
        files["head_" + name] = f
    return files, cam, lights, around, aim


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    tc, tj = S1.build_target()
    c = S1.collection("body")
    cage, body, joints = S2.make_body(c)
    bv = np.array([tuple(v.co) for v in body.data.vertices])
    s = bv[np.abs(bv[:, 2] - 1.60) < 0.006]
    neck_y = 0.5 * (s[:, 1].min() + s[:, 1].max())
    root, hobs, lm, hcage = HD.build_head(c, neck_y)
    head = hobs["head"]
    bpy.context.view_layer.update()

    # ---- measurements (smoothed head surface, ears/eyes not included)
    meas_head = evaluated_copy(head, "head_eval")
    j = dict(joints)
    d = (joints["wrist"] - joints["elbow"]).normalized()
    best = max((v.co for v in body.data.vertices if v.co.x > 0.3), key=lambda p: (p - joints["wrist"]).dot(d))
    j["fingertip"] = joints["wrist"] + d * (best - joints["wrist"]).dot(d)
    j["chin"] = lm["chin"]
    meas = S1.measure([body, meas_head], j)
    face = HD.face_measure(head, lm)
    meas.update(face)
    checks = S1.compare(meas)
    for k, (tgt, tol, unit) in HD.face_targets().items():
        v = meas[k]
        checks.append({"name": k, "value": round(v, 4), "target": round(tgt, 4), "tol": round(tol, 4),
                       "err_pct": round((v - tgt) / tgt * 100, 1), "ok": abs(v - tgt) <= tol})

    # ---- full-body views for the sheet (render_subject puts clay on everything: keep the real materials)
    keep = {ob.name: [m for m in ob.data.materials] for ob in c.objects if ob.type in ("MESH", "CURVE")}
    keep_idx = {}
    for ob in c.objects:
        if ob.type == "MESH":
            a = np.zeros(len(ob.data.polygons), dtype=np.int32)
            ob.data.polygons.foreach_get("material_index", a)
            keep_idx[ob.name] = a
    sc, cam, ko, fo, clay = S1.setup_scene()
    data = {"stature": S1.S, "heads": S1.P.HEADS,
            "camera": {"ortho_scale": S1.ORTHO, "cam_z": S1.CAM_Z, "res": [S1.RES_X, S1.RES_Y]},
            "guides": dict(S1.H), "head": S1.P.HEAD, "subjects": {}}
    tm = S1.measure(list(tc.objects), tj)
    files = S1.render_subject(sc, cam, ko, fo, clay, tc.name, [tc, c], "target")
    data["subjects"]["target"] = {"measure": tm, "checks": S1.compare(tm), "files": files}
    files = S1.render_subject(sc, cam, ko, fo, clay, c.name, [tc, c], "current")
    data["subjects"]["current"] = {"measure": meas, "checks": checks, "files": files}
    for ob in c.objects:
        if ob.name in keep:
            ob.data.materials.clear()
            for m in keep[ob.name]:
                ob.data.materials.append(m)
            if ob.name in keep_idx:
                ob.data.polygons.foreach_set("material_index", keep_idx[ob.name])
                ob.data.update()

    # ---- head close-ups: lighter clay so the forms read at large size
    skin = bpy.data.materials["HeadClay"]
    skin.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.42, 0.41, 0.40, 1)
    skin.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.55
    for ob in (body,):
        ob.data.materials.clear()
        ob.data.materials.append(skin)
    hf, hcam, lights, around, aim = head_renders(sc, ("body",), lm, data)
    data["subjects"]["current"]["files"].update(hf)
    # ---- wireframe of the head (level 1 smoothing = roughly the game mesh) over the clay
    wc = S1.collection("headwire")
    m1 = head.modifiers["Smooth"]
    m1.levels = 1
    wob = evaluated_copy(head, "head_wire")
    m1.levels = 2
    wc.objects.link(wob)
    wm = wob.modifiers.new("Wire", "WIREFRAME")
    wm.thickness = 0.00045
    wm.use_replace = True
    dark = bpy.data.materials.new("Wire")
    dark.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.01, 0.01, 0.012, 1)
    wob.data.materials.append(dark)
    for cc in bpy.data.collections:
        cc.hide_render = cc.name not in ("body", "headwire")
    for name, yaw in (("front", 0), ("q34", 35), ("side", 90)):
        aim(hcam, around(yaw, 0, 0.78))
        aim(lights["HKey"], around(yaw - 40, 35, 1.6))
        aim(lights["HFill"], around(yaw + 60, 5, 2.0))
        lights["HFill"].hide_render = lights["HRim"].hide_render = False
        f = os.path.join(OUT, "head_wire_%s.png" % name)
        sc.render.filepath = f
        bpy.ops.render.render(write_still=True)
        data["subjects"]["current"]["files"]["head_wire_" + name] = f

    n = next_blend()
    data["subjects"]["current"]["label"] = "NEW JACK v%03d" % n
    data["subjects"]["current"]["landmarks"] = {k: list(v) for k, v in lm.items()}
    data["subjects"]["current"]["stats"] = {
        "head_cage_verts": len(hcage.V), "head_cage_faces": len(hcage.F),
        "head_level1_faces": len(wob.data.polygons) // 1}
    with open(os.path.join(OUT, "stage3.json"), "w") as f:
        json.dump(data, f, indent=1, default=lambda o: list(o))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "jack_v%03d.blend" % n))
    bad = [(r["name"], r["err_pct"]) for r in checks if not r["ok"]]
    print("STAGE3 OK v%03d; out of tolerance: %s" % (n, bad))
    for r in checks:
        if r["name"].startswith(("f_", "h_vertex", "h_chin", "r_", "l_head")):
            print("  %-20s %.4f target %.4f (%+.1f %%)" % (r["name"], r["value"], r["target"], r["err_pct"]))


main()
