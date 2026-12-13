"""Stage 2 (Blender, background): the new base body, checked against the target.

blender -b --factory-startup --python tools/jack2/stage2.py -- <out folder>

Saves body_v###.blend (cage + smoothed body, never overwriting), renders clay / silhouette / wireframe views and
writes stage2.json for sheet.py.
"""
import json
import os
import sys

import bmesh
import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import body as B          # noqa: E402
import stage1 as S1       # noqa: E402

OUT = S1.OUT
LEVELS = 2


def next_blend():
    n = 1
    while os.path.exists(os.path.join(OUT, "body_v%03d.blend" % n)):
        n += 1
    return n


def make_body(c):
    """cage + smoothed body in collection c; returns cage, body, joints"""
    bm = bmesh.new()
    joints = B.build(bm)
    cage_me = bpy.data.meshes.new("jack_body_cage")
    bm.to_mesh(cage_me)
    bm.free()
    for p in cage_me.polygons:
        p.use_smooth = True
    cage = bpy.data.objects.new("jack_body_cage", cage_me)
    c.objects.link(cage)
    sub = cage.modifiers.new("Smooth", "SUBSURF")
    sub.levels = sub.render_levels = LEVELS
    dg = bpy.context.evaluated_depsgraph_get()
    body_me = bpy.data.meshes.new_from_object(cage.evaluated_get(dg))
    body_me.name = "jack_body"
    body = bpy.data.objects.new("jack_body", body_me)
    c.objects.link(body)
    cage.modifiers.remove(sub)
    cage.hide_render = True
    return cage, body, joints


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    tc, tj = S1.build_target()
    c = S1.collection("body")
    cage, body, joints = make_body(c)
    cage_me, body_me = cage.data, body.data
    # wireframe of the level-1 mesh (what the game mesh will roughly be), for topology review
    wc = S1.collection("wire")
    sub = cage.modifiers.new("Smooth1", "SUBSURF")
    sub.levels = 1
    dg = bpy.context.evaluated_depsgraph_get()
    l1 = bpy.data.meshes.new_from_object(cage.evaluated_get(dg))
    cage.modifiers.remove(sub)
    wob = bpy.data.objects.new("wire", l1)
    wc.objects.link(wob)
    wm = wob.modifiers.new("Wire", "WIREFRAME")
    wm.thickness = 0.0016
    wm.use_replace = True

    n_cage, n_body = len(cage_me.polygons), len(body_me.polygons)
    nonman = sum(1 for e in body_me.edges if False)
    bmc = bmesh.new()
    bmc.from_mesh(body_me)
    open_edges = sum(1 for e in bmc.edges if not e.is_manifold)
    bmc.free()

    sc, cam, ko, fo, clay = S1.setup_scene()
    meas_j = {k: v for k, v in joints.items()}
    meas_j["fingertip"] = None
    # fingertip: farthest body vertex along the left arm beyond the wrist
    d = (joints["wrist"] - joints["elbow"]).normalized()
    best = max((v.co for v in body_me.vertices if v.co.x > 0.3), key=lambda p: (p - joints["wrist"]).dot(d))
    meas_j["fingertip"] = joints["wrist"] + d * (best - joints["wrist"]).dot(d)
    meas_j["vertex"] = tj["vertex"]
    data = {"stature": S1.S, "heads": S1.P.HEADS,
            "camera": {"ortho_scale": S1.ORTHO, "cam_z": S1.CAM_Z, "res": [S1.RES_X, S1.RES_Y]},
            "guides": dict(S1.H), "head": S1.P.HEAD, "subjects": {}}
    colls = [tc, c, wc]
    for name, coll, j, objs in (("target", tc, tj, list(tc.objects)), ("current", c, meas_j, [body])):
        meas = S1.measure(objs, j)
        files = S1.render_subject(sc, cam, ko, fo, clay, coll.name, colls, name)
        data["subjects"][name] = {"measure": meas, "checks": S1.compare(meas), "files": files}
    # wireframe on top of the clay body
    dark = bpy.data.materials.new("Wire")
    dark.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.01, 0.01, 0.012, 1)
    sc.render.engine = "BLENDER_EEVEE"
    sc.render.film_transparent = False
    for cc in colls:
        cc.hide_render = cc.name not in ("body", "wire")
    for ob in c.objects:
        ob.data.materials.clear(); ob.data.materials.append(clay)
    wob.data.materials.clear(); wob.data.materials.append(dark)
    for v, yaw in S1.VIEWS.items():
        S1.place_camera(cam, ko, fo, yaw)
        f = os.path.join(OUT, "current_wire_%s.png" % v)
        sc.render.filepath = f
        bpy.ops.render.render(write_still=True)
        data["subjects"]["current"]["files"]["wire_" + v] = f
    # close-ups: hand (from above and below) and shoulder
    cam.data.ortho_scale = 0.34
    import math
    from mathutils import Vector
    wr = joints["wrist"]
    for name, loc, rot in (("hand_top", wr + d * 0.11 + Vector((0, -0.03, 1.0)), (0, 0, 0)),
                           ("hand_bottom", wr + d * 0.11 + Vector((0, -0.03, -1.0)), (math.radians(180), 0, 0)),
                           ("shoulder", joints["shoulder"] + Vector((0.0, -1.0, -0.05)), (math.radians(90), 0, 0))):
        cam.location = loc
        cam.rotation_euler = rot
        f = os.path.join(OUT, "current_wire_%s.png" % name)
        sc.render.filepath = f
        bpy.ops.render.render(write_still=True)
        data["subjects"]["current"]["files"]["wire_" + name] = f
    n = next_blend()
    data["subjects"]["current"]["label"] = "NEW BODY v%03d" % n
    data["subjects"]["current"]["joints"] = {k: list(v) for k, v in joints.items()}
    data["subjects"]["current"]["stats"] = {"cage_faces": n_cage, "body_faces": n_body, "open_edges": open_edges}
    with open(os.path.join(OUT, "stage2.json"), "w") as f:
        json.dump(data, f, indent=1, default=lambda o: list(o))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "body_v%03d.blend" % n))
    print("STAGE2 OK v%03d cage %d faces, body %d faces, open edges %d" % (n, n_cage, n_body, open_edges))


if __name__ == "__main__" and os.path.basename(sys.argv[sys.argv.index("--python") + 1] if "--python" in sys.argv else "") == "stage2.py":
    main()
