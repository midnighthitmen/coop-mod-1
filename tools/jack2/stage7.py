"""Stage 7 (Blender, background): rig and weights for Jack v2, range-of-motion test and automated checks.

blender -b <latest stage6 jack_v###.blend> --python tools/jack2/stage7.py -- <out folder, e.g. research/jack_v2/stage7>

  7a  skeleton (rig.py): 52 stand-in bones placed by anatomy + 14 virtual twist / half-angle bones; rest
      directions compared with our first Jack's (built to the stand-in's A-pose)
  7b  weights: one smooth field of position for every part (skin, clothes, head, hair, shoes), 4 influences
  7c  range of motion: ~25 poses through rig.solve / rig.skin (the same maths the mod runs), metrics per pose:
      edge stretch, flipped triangles, joint volume, wrist twist ring, clothes inside the body
  7d  renders per pose (workbench: textured front / side / 3/4 + stretch heat), weight colours, skeleton views
  7e  the Blender rig: armature jack_rig, vertex groups + Armature modifier on every part; saves jack_v###.blend
      and stage7.json (rom_sheet.py makes the contact sheet)
"""
import json
import math
import os
import sys
import time

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import stage1 as S1       # noqa: E402
import stage4 as S4       # noqa: E402
import body as BD         # noqa: E402
import rig as RG          # noqa: E402

OUT = S1.OUT
REN = os.path.join(OUT, "rom")
os.makedirs(REN, exist_ok=True)


# ------------------------------------------------------------------------------------------- helpers
def world_co(ob):
    co = np.zeros(len(ob.data.vertices) * 3)
    ob.data.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    M = np.array(ob.matrix_world)
    return co @ M[:3, :3].T + M[:3, 3]


def set_world_co(ob, P):
    M = np.array(ob.matrix_world.inverted())
    loc = P @ M[:3, :3].T + M[:3, 3]
    ob.data.vertices.foreach_set("co", loc.ravel())
    ob.data.update()


def tris_of(me):
    t = []
    for p in me.polygons:
        v = list(p.vertices)
        for k in range(1, len(v) - 1):
            t.append((v[0], v[k], v[k + 1]))
    return np.array(t, np.int64)


def edges_of(me):
    e = np.zeros(len(me.edges) * 2, np.int64)
    me.edges.foreach_get("vertices", e)
    return e.reshape(-1, 2)


def unparent_keep(ob):
    mw = ob.matrix_world.copy()
    ob.parent = None
    ob.matrix_world = mw


# ------------------------------------------------------------------------------------------- poses
def make_poses(S):
    """{name: (pose dict, root offset)}; rotations are local, in the rest-world frame (rig.solve)"""
    Z, X, Y = np.array([0, 0, 1.0]), np.array([1.0, 0, 0]), np.array([0, 1.0, 0])
    q = RG.qaxis
    poses = {}
    arm = {s: tuple(np.array(v, np.float64) for v in BD.arm_joints(s)) for s in (1, -1)}
    hj = BD.HAND_JOINTS

    def N(s, n):
        return RG.sname(s, n)

    def d_of(s):
        return RG.unit(arm[s][3])

    def raise_arm(s, deg):            # + up, - down (about the axis that turns the arm toward +Z)
        return q(np.cross(d_of(s), Z), deg)

    def fwd_arm(s, deg, pre=23):      # raise to horizontal, then swing forward
        hd = np.array([s, 0, 0.0])
        return RG.qmul(q(np.cross(hd, -Y), deg), raise_arm(s, pre))

    def elbow(s, deg):
        return q(np.cross(d_of(s), -Y), deg)

    def curl(s, k, degs):
        out = {}
        u = np.array(hj[s]["u"], np.float64)
        pts = [np.array(p) for p in (hj[s]["thumb"] if k == 0 else hj[s]["finger%d" % (4 - k)])]
        names = ["Finger0", "Finger01", "Finger02"] if k == 0 else ["Finger%d" % k, "Finger%d1" % k, "Finger%d2" % k]
        for j, (n, dg) in enumerate(zip(names, degs)):
            dirn = RG.unit(pts[j + 1] - pts[j])
            out[N(s, n)] = q(np.cross(dirn, -u), dg)
        return out

    def fist(s, index=(80, 95, 60), others=(80, 95, 60), thumb=(25, 40, 50)):
        out = {}
        for k in (1, 2, 3, 4):
            out.update(curl(s, k, index if k == 1 else others))
        out.update(curl(s, 0, thumb))
        out[N(s, "Finger0")] = RG.qmul(q(d_of(s), 25 * s), out[N(s, "Finger0")])
        return out

    def both(fn):
        p = {}
        for s in (1, -1):
            p.update(fn(s))
        return p

    def leg(s, n, axis, deg):
        return {N(s, n): q(axis, deg)}

    clav_dir = {s: RG.unit(S.B(N(s, "UpperArm")) - S.B(N(s, "Clavicle"))) for s in (1, -1)}
    poses["rest"] = ({}, (0, 0, 0))
    poses["arms_down"] = (both(lambda s: {N(s, "UpperArm"): raise_arm(s, -60)}), (0, 0, 0))
    poses["t_pose"] = (both(lambda s: {N(s, "UpperArm"): raise_arm(s, 23)}), (0, 0, 0))
    poses["arms_up"] = (both(lambda s: {N(s, "UpperArm"): raise_arm(s, 130),
                                        N(s, "Clavicle"): q(np.cross(clav_dir[s], Z), 25)}), (0, 0, 0))
    poses["arms_forward"] = (both(lambda s: {N(s, "UpperArm"): fwd_arm(s, 90)}), (0, 0, 0))
    poses["hug"] = (both(lambda s: {N(s, "UpperArm"): fwd_arm(s, 120), N(s, "Forearm"): elbow(s, 70)}), (0, 0, 0))
    poses["shrug"] = (both(lambda s: {N(s, "Clavicle"): q(np.cross(clav_dir[s], Z), 20)}), (0, 0, 0))
    poses["elbow_90"] = (both(lambda s: {N(s, "Forearm"): elbow(s, 90)}), (0, 0, 0))
    poses["elbow_145"] = (both(lambda s: {N(s, "Forearm"): elbow(s, 145)}), (0, 0, 0))
    poses["twist_85"] = (both(lambda s: {N(s, "Hand"): q(d_of(s), 85)}), (0, 0, 0))
    poses["twist_-85"] = (both(lambda s: {N(s, "Hand"): q(d_of(s), -85)}), (0, 0, 0))
    poses["wrist_flex_ext"] = ({N(1, "Hand"): q(np.cross(d_of(1), -np.array(hj[1]["u"])), 60),
                                N(-1, "Hand"): q(np.cross(d_of(-1), -np.array(hj[-1]["u"])), -60)}, (0, 0, 0))
    poses["fist"] = (both(lambda s: fist(s)), (0, 0, 0))
    poses["gun_grip"] = (both(lambda s: fist(s, index=(15, 30, 15), thumb=(15, 20, 20))), (0, 0, 0))
    sp = ["Bip01_Spine", "Bip01_Spine1", "Bip01_Spine2"]
    poses["spine_forward"] = ({b: q(X, 13) for b in sp}, (0, 0, 0))
    poses["spine_twist"] = ({b: q(Z, 15) for b in sp}, (0, 0, 0))
    poses["spine_side"] = ({b: q(Y, 9) for b in sp}, (0, 0, 0))
    hold = lambda qn: {N(s, "Clavicle"): RG.qconj(qn) for s in (1, -1)}      # noqa: E731
    poses["look_left"] = (dict({"bip01_neck": q(Z, 25), "bip01_head": q(Z, 35)}, **hold(q(Z, 25))), (0, 0, 0))
    poses["look_down"] = (dict({"bip01_neck": q(X, 20), "bip01_head": q(X, 30)}, **hold(q(X, 20))), (0, 0, 0))
    cr = {}
    for s in (1, -1):
        cr.update(leg(s, "Thigh", -X, 100))
        cr.update(leg(s, "Calf", X, 125))
        cr.update(leg(s, "Foot", -X, 25))
    cr.update({b: q(X, 8) for b in sp})
    poses["crouch"] = (cr, (0, 0, -0.42))
    lu = {}
    lu.update(leg(1, "Thigh", -X, 90))
    lu.update(leg(1, "Calf", X, 90))
    lu.update(leg(-1, "Thigh", X, 30))
    lu.update(leg(-1, "Calf", X, 25))
    poses["lunge"] = (lu, (0, 0, 0))
    lo = {}
    lo.update(leg(1, "Thigh", -Y, 45))
    lo.update({N(1, "Thigh"): RG.qmul(q(-Y, 45), q(Z, 40))})
    lo.update({N(-1, "Thigh"): q(Z, 40)})
    poses["leg_out_turn"] = (lo, (0, 0, 0))
    poses["knee_140"] = (both(lambda s: leg(s, "Calf", X, 140)), (0, 0, 0))
    poses["ankles"] = ({N(1, "Foot"): q(-X, 25), N(-1, "Foot"): q(X, 30)}, (0, 0, 0))
    pa = {N(-1, "UpperArm"): fwd_arm(-1, 88), N(-1, "Forearm"): elbow(-1, 5),
          N(1, "UpperArm"): fwd_arm(1, 70), N(1, "Forearm"): elbow(1, 55)}
    pa.update(fist(-1, index=(15, 30, 15), thumb=(15, 20, 20)))
    pa.update(fist(1, index=(40, 50, 30), others=(40, 50, 30)))
    pa.update({b: q(Z, -5) for b in sp})
    poses["pistol_aim"] = (pa, (0, 0, 0))
    return poses


# ------------------------------------------------------------------------------------------- metrics
def stretch(P0, P1, E):
    l0 = np.linalg.norm(P0[E[:, 0]] - P0[E[:, 1]], axis=1)
    l1 = np.linalg.norm(P1[E[:, 0]] - P1[E[:, 1]], axis=1)
    ok = l0 > 1e-7
    return np.where(ok, l1 / np.maximum(l0, 1e-12), 1.0)


def flipped(P0, P1, T_, Rv):
    a0, b0, c0 = P0[T_[:, 0]], P0[T_[:, 1]], P0[T_[:, 2]]
    a1, b1, c1 = P1[T_[:, 0]], P1[T_[:, 1]], P1[T_[:, 2]]
    n0 = np.cross(b0 - a0, c0 - a0)
    n1 = np.cross(b1 - a1, c1 - a1)
    Rf = (Rv[T_[:, 0]] + Rv[T_[:, 1]] + Rv[T_[:, 2]]) / 3
    exp = np.einsum("fij,fj->fi", Rf, n0)
    big = np.linalg.norm(n0, axis=1) > 1e-10
    return (np.einsum("fi,fi->f", exp, n1) < 0) & big


def local_volume(P, T_, sel, c):
    a, b, d = P[T_[sel, 0]] - c, P[T_[sel, 1]] - c, P[T_[sel, 2]] - c
    return float(np.einsum("fi,fi->f", a, np.cross(b, d)).sum() / 6)


def inside_count(Pbody, polys_body, Pcloth, every=3, tol=0.002):
    bvh = BVHTree.FromPolygons([tuple(p) for p in Pbody], polys_body)
    n_in, n = 0, 0
    for p in Pcloth[::every]:
        loc, nrm, _, _ = bvh.find_nearest(Vector(p))
        if loc is None:
            continue
        n += 1
        if (Vector(p) - loc).dot(nrm) < -tol:
            n_in += 1
    return n_in, n


# ------------------------------------------------------------------------------------------- rendering
def setup_workbench():
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.display.shading.light = "STUDIO"
    sc.display.shading.color_type = "TEXTURE"
    sc.display.shading.show_cavity = False
    sc.render.film_transparent = False
    if sc.world is None:
        sc.world = bpy.data.worlds.new("w")
    sc.world.color = (0.03, 0.03, 0.035)
    sc.render.resolution_x, sc.render.resolution_y = 440, 560
    sc.render.resolution_percentage = 100
    sc.render.image_settings.file_format = "PNG"
    cams = {}
    for name, loc, rot in (("front", (0, -8, 1.0), (90, 0, 0)), ("side", (8, 0, 1.0), (90, 0, 90)),
                           ("q34", (5.66, -5.66, 1.0), (90, 0, 45))):
        cd = bpy.data.cameras.new("rom_" + name)
        cd.type = "ORTHO"
        cd.ortho_scale = 2.6
        co = bpy.data.objects.new("rom_" + name, cd)
        co.location = loc
        co.rotation_euler = tuple(math.radians(a) for a in rot)
        sc.collection.objects.link(co)
        cams[name] = co
    # hands close-up (left hand from above and from the front)
    sh, el, wr, d = BD.arm_joints(1)
    c = Vector(wr) + Vector(d) * 0.09
    for name, off, rot in (("hand_top", (0, 0, 3), (0, 0, 0)), ("hand_front", (0, -3, 0), (90, 0, 0))):
        cd = bpy.data.cameras.new("rom_" + name)
        cd.type = "ORTHO"
        cd.ortho_scale = 0.32
        co = bpy.data.objects.new("rom_" + name, cd)
        co.location = c + Vector(off)
        co.rotation_euler = tuple(math.radians(a) for a in rot)
        sc.collection.objects.link(co)
        cams[name] = co
    return sc, cams


def prep_textures(objs):
    """workbench TEXTURE mode shows each material's active image node: make it the colour map, opaque"""
    keep = []
    for ob in objs:
        for m in ob.data.materials:
            if not m or not m.use_nodes:
                continue
            imgs = [n for n in m.node_tree.nodes if n.type == "TEX_IMAGE" and n.image is not None]
            col = [n for n in imgs if "_col" in n.image.name] or imgs
            if col:
                m.node_tree.nodes.active = col[0]
                keep.append((col[0].image, col[0].image.alpha_mode))
                col[0].image.alpha_mode = "NONE"
    return keep


def render(sc, cam, path, mode="TEXTURE"):
    sc.camera = cam
    sc.display.shading.color_type = mode
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


def set_colors(ob, rgb):
    me = ob.data
    a = me.color_attributes.get("rom") or me.color_attributes.new("rom", "FLOAT_COLOR", "POINT")
    rgba = np.ones((len(me.vertices), 4), np.float32)
    rgba[:, :3] = rgb
    a.data.foreach_set("color", rgba.ravel())
    me.color_attributes.active_color = a
    try:
        me.color_attributes.render_color_index = list(me.color_attributes).index(a)
    except Exception:
        pass


def heat_colors(r_vert):
    """log stretch per vertex -> grey (ok), red (stretched, 1.5x = full), blue (squashed, 0.6x = full)"""
    lr = np.asarray(r_vert)
    s = np.clip(lr / math.log(1.5), 0, 1)[:, None]
    c = np.clip(-lr / -math.log(0.6), 0, 1)[:, None]
    base = np.array([0.55, 0.55, 0.55])
    col = base * (1 - s) + np.array([0.95, 0.12, 0.08]) * s
    col = col * (1 - c) + np.array([0.10, 0.25, 0.95]) * c
    return col


def bone_colors(NB):
    out = []
    for i in range(NB):
        h = (i * 0.618034) % 1.0
        import colorsys
        out.append(colorsys.hsv_to_rgb(h, 0.75, 0.95))
    return np.array(out)


# ------------------------------------------------------------------------------------------- Blender rig
def make_armature(S):
    ad = bpy.data.armatures.new("jack_rig")
    arm = bpy.data.objects.new("jack_rig", ad)
    bpy.context.scene.collection.objects.link(arm)
    for o in bpy.context.view_layer.objects:
        o.select_set(False)
    bpy.context.view_layer.objects.active = arm
    arm.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    eb = ad.edit_bones
    for i, n in enumerate(S.names):
        b = eb.new(n)
        b.head = Vector(S.head[i])
        t = S.tail[i]
        if np.linalg.norm(t - S.head[i]) < 0.005:
            t = S.head[i] + np.array([0, 0, 0.02])
        b.tail = Vector(t)
    for i, n in enumerate(S.names):
        b = eb[n]
        if S.parent[i]:
            b.parent = eb[S.parent[i]]
            b.use_connect = False
        hint = (0, -1, 0) if ("Thigh" in n or "Calf" in n or "Knee" in n or "Foot" in n or "Toe" in n
                              or n.startswith("Bip01_Spine") or n.startswith("bip01") or n == "Bip01_Pelvis") \
            else (0, 0, 1) if "Finger" in n else (0, 1, 0)
        b.align_roll(Vector(hint))
    bpy.ops.object.mode_set(mode="OBJECT")
    for i, n in enumerate(S.names):
        bone = ad.bones[n]
        bone.use_deform = True
        if S.kind[i] == "virtual":
            bone["jack_virtual_rule"] = json.dumps(S.rule[i])
    ad.display_type = "STICK"
    arm.show_in_front = True
    # preview in Blender only: constraints that follow the virtual bones' rules closely enough to pose by hand
    # (the mod computes them exactly, rig.solve)
    for i, n in enumerate(S.names):
        r = S.rule[i]
        if not r:
            continue
        pb = arm.pose.bones[n]
        if r["type"] == "counter":           # swing of the limb, (almost) none of its twist
            c = pb.constraints.new("DAMPED_TRACK")
            c.target, c.subtarget = arm, r["axis_to"]
            if r["f"] > 0.2:
                c2 = pb.constraints.new("COPY_ROTATION")
                c2.target, c2.subtarget = arm, r["bone"]
                c2.use_x = c2.use_z = False
                c2.mix_mode = "ADD"
                c2.target_space = c2.owner_space = "LOCAL"
                c2.influence = r["f"]
        elif r["type"] == "twist":           # a share of the hand's roll about the forearm
            c = pb.constraints.new("COPY_ROTATION")
            c.target, c.subtarget = arm, r["child"]
            c.use_x = c.use_z = False
            c.target_space = c.owner_space = "LOCAL"
            c.influence = r["f"]
        elif r["type"] == "half":            # half of the hinge
            c = pb.constraints.new("COPY_ROTATION")
            c.target, c.subtarget = arm, r["child"]
            c.target_space = c.owner_space = "LOCAL"
            c.influence = r["f"]
    return arm


def bind_part(ob, arm, S, idx, w):
    ob.vertex_groups.clear()
    groups = {}
    for b in np.unique(idx[w > 0]):
        groups[int(b)] = ob.vertex_groups.new(name=S.names[int(b)])
    for k in range(4):
        for b in np.unique(idx[:, k]):
            sel = np.nonzero((idx[:, k] == b) & (w[:, k] > 0))[0]
            if len(sel) == 0:
                continue
            g = groups[int(b)]
            ws = np.round(w[sel, k], 4)
            for val in np.unique(ws):
                g.add([int(v) for v in sel[ws == val]], float(val), "REPLACE")
    mod = ob.modifiers.new("Armature", "ARMATURE")
    mod.object = arm
    mod.use_deform_preserve_volume = False      # linear blend, like the mod's shader
    while ob.modifiers.find("Armature") > 0:
        ob.modifiers.move(ob.modifiers.find("Armature"), 0)


# ------------------------------------------------------------------------------------------- main
def main():
    t0 = time.time()
    # hand joints: the same generator the body came from (deterministic), on a scratch mesh
    bm = bmesh.new()
    J = BD.build(bm)
    bm.free()
    J = {k: np.array(v, np.float64) for k, v in J.items()}
    s6 = json.load(open(os.path.join(OUT, "..", "stage6", "stage6.json")))
    lm = s6["landmarks"]
    objs = {o.name: o for o in bpy.data.objects}
    body = objs["jack_body"]
    body_co = world_co(body)
    S = RG.build_skeleton(J, BD.HAND_JOINTS, lm, body_co, BD.arm_joints)
    dirs = RG.direction_check(S)
    print("BONES", len(S.names), "virtual", S.kind.count("virtual"))
    print("DIRS", {k: v for k, v in dirs.items() if v > 5})

    # ---- parts: every mesh of the dressed model; head parts come off their empty (keep where they are)
    parts = [o for o in bpy.data.objects if o.type == "MESH" and o.name != "jack_body_cage"
             and any(c.name == "dressed" for c in o.users_collection)]
    for o in parts:
        if o.parent is not None:
            unparent_keep(o)
    bpy.context.view_layer.update()
    rest = {o.name: world_co(o) for o in parts}
    infl = {}
    SMOOTH = {"jack_body": 2, "jack_sweater": 4, "jack_sweater_bands": 3, "jack_trousers": 4}
    for o in parts:
        E = edges_of(o.data)
        hint = RG.finger_components(rest[o.name], E, BD.HAND_JOINTS, BD.arm_joints) if o.name == "jack_body" else None
        W = RG.weight_field(rest[o.name], S, J, BD.arm_joints, BD.HAND_JOINTS, finger_hint=hint)
        if SMOOTH.get(o.name):
            W = RG.smooth_weights(W, E, SMOOTH[o.name])
        infl[o.name] = RG.limit4(W)
    print("WEIGHTS done %.0fs" % (time.time() - t0))

    # ---- weight sanity (skin of the body = the reference)
    NB = len(S.names)
    rep = {}
    idx, w = infl["jack_body"]
    sums = w.sum(1)
    rep["sum_err"] = float(np.abs(sums - 1).max())
    rep["max_influences"] = int((w > 0).sum(1).max())
    rep["quantise_err"], rep["zero_main"] = RG.quantise_check(w)
    Wd = np.zeros((len(w), NB))
    np.put_along_axis(Wd, idx, w, 1)
    kd = KDTree(len(body_co))
    for i, p in enumerate(body_co):
        kd.insert(Vector(p), i)
    kd.balance()
    mi = np.array([S.index[RG.mirror_name(n)] for n in S.names])
    mv = np.array([kd.find(Vector((-p[0], p[1], p[2])))[1] for p in body_co])
    md = np.array([kd.find(Vector((-p[0], p[1], p[2])))[2] for p in body_co])
    ok = md < 0.002
    rep["mirror_verts_matched"] = float(ok.mean())
    mid = np.abs(body_co[:, 0]) < 0.003       # on the centre line the 4-bone limit must drop one of two equal sides
    rep["midline_points"] = int((ok & mid & (np.abs(Wd - Wd[mv][:, mi]).max(1) > 0.02)).sum())
    diff = np.abs(Wd - Wd[mv][:, mi]) * (ok & ~mid)[:, None]
    rep["symmetry_err"] = float(diff.max())
    vw, bw = np.unravel_index(np.argmax(diff), diff.shape)
    rep["symmetry_worst"] = {"pos": body_co[vw].round(3).tolist(), "bone": S.names[int(bw)],
                             "w": round(float(Wd[vw, bw]), 3), "w_mirror": round(float(Wd[mv[vw], mi[bw]]), 3),
                             "n_over_0.02": int((diff.max(1) > 0.02).sum())}
    farv = []
    # stray weight: a vertex with > 5 % on a bone far from it
    far = 0
    for k in range(4):
        b = idx[:, k]
        a, t = S.bind[b], np.array(S.tail)[b]
        e = t - a
        u = np.clip(np.einsum("vi,vi->v", body_co - a, e) / np.maximum(np.einsum("vi,vi->v", e, e), 1e-12), 0, 1)
        dist = np.linalg.norm(body_co - (a + u[:, None] * e), axis=1)
        bad = (w[:, k] > 0.05) & (dist > 0.30)
        far += int(bad.sum())
        for v in np.nonzero(bad)[0][:3]:
            farv.append((body_co[v].round(3).tolist(), S.names[int(b[v])], round(float(w[v, k]), 3)))
    rep["stray_examples"] = farv[:8]
    rep["stray_far_weights"] = far
    D0, P0 = RG.solve(S, {})
    rep["rest_identity_err"] = max(float(np.abs(RG.skin(S, D0, P0, rest[n], *infl[n]) - rest[n]).max()) for n in rest)
    print("SANITY", rep)

    # ---- range of motion
    poses = make_poses(S)
    sc, cams = setup_workbench()
    for col in bpy.data.collections:
        if col.name != "dressed":
            col.hide_render = True
    for o in bpy.data.objects:
        if o.type == "CURVE":
            o.hide_render = True
    keep_alpha = prep_textures(parts)
    mesh_info = {n: (edges_of(objs[n].data), tris_of(objs[n].data)) for n in ("jack_body", "jack_sweater", "jack_trousers")}
    polys_body = [tuple(p.vertices) for p in body.data.polygons]
    arm_info = {s: tuple(np.array(v, np.float64) for v in BD.arm_joints(s)) for s in (1, -1)}
    sh, el, wr, d = arm_info[1]
    Lu, Lf = np.linalg.norm(el - sh), np.linalg.norm(wr - el)
    tb = (body_co - sh) @ d
    rb = np.linalg.norm(body_co - sh - tb[:, None] * d, axis=1)
    ring_sel = (tb > Lu + Lf - 0.045) & (tb < Lu + Lf - 0.015) & (rb < 0.06) & (body_co[:, 0] > 0)
    Tb = mesh_info["jack_body"][1]
    cent = body_co[Tb].mean(1)
    vol_sel = {"elbow_L": (np.linalg.norm(cent - S.B("Bip01_L_Forearm"), axis=1) < 0.07, "Bip01_L_Forearm"),
               "knee_L": (np.linalg.norm(cent - S.B("Bip01_L_Calf"), axis=1) < 0.08, "Bip01_L_Calf"),
               "shoulder_L": (np.linalg.norm(cent - S.B("Bip01_L_UpperArm"), axis=1) < 0.10, "Bip01_L_UpperArm")}
    vol0 = {k: local_volume(body_co, Tb, s_, S.B(b)) for k, (s_, b) in vol_sel.items()}
    results = {}
    files = {}
    for pname, (pose, root) in poses.items():
        D, POS = RG.solve(S, pose, root)
        posed = {n: RG.skin(S, D, POS, rest[n], *infl[n]) for n in rest}
        m = {}
        heat = {}
        for n, (E, T_) in mesh_info.items():
            r = stretch(rest[n], posed[n], E)
            Rv = RG.blended_rot(D, *infl[n])
            fl = flipped(rest[n], posed[n], T_, Rv)
            m[n] = {"edges_squashed_0.6": int((r < 0.6).sum()), "edges_stretched_1.5": int((r > 1.5).sum()),
                    "min_ratio": round(float(r.min()), 3), "max_ratio": round(float(r.max()), 3),
                    "flipped_tris": int(fl.sum())}
            i_, w_ = infl[n]
            dom = i_[:, 0]
            if fl.any():
                fb = dom[T_[fl, 0]]
                u, c = np.unique(fb, return_counts=True)
                m[n]["flips_by_bone"] = {S.names[int(a)]: int(b) for a, b in sorted(zip(u, c), key=lambda z: -z[1])[:6]}
            if r.max() > 4:
                e = E[int(np.argmax(r))]
                v = int(e[0])
                m[n]["worst_edge"] = {"rest": rest[n][v].round(3).tolist(), "ratio": round(float(r.max()), 2),
                                      "bones": {S.names[int(b)]: round(float(ww), 3) for b, ww in zip(i_[v], w_[v]) if ww > 0},
                                      "bones_other": {S.names[int(b)]: round(float(ww), 3)
                                                      for b, ww in zip(i_[int(e[1])], w_[int(e[1])]) if ww > 0}}
            lr = np.log(np.maximum(r, 1e-6))
            vh = np.zeros(len(rest[n]))
            for k in (0, 1):
                np.maximum.at(vh, E[:, k], np.abs(lr))
            sgn = np.zeros(len(rest[n]))
            np.add.at(sgn, E[:, 0], lr)
            np.add.at(sgn, E[:, 1], lr)
            heat[n] = np.where(sgn >= 0, vh, -vh)
        # wrist ring (candy wrapper): distance of the ring to the posed forearm axis vs rest
        I = S.index
        pa, pb = POS[I["Bip01_L_Forearm"]], POS[I["Bip01_L_Hand"]]
        ax = RG.unit(pb - pa)
        Pr = posed["jack_body"][ring_sel]
        q_ = Pr - pa - ((Pr - pa) @ ax)[:, None] * ax
        r1 = np.linalg.norm(q_, axis=1).mean()
        Pr0 = body_co[ring_sel]
        q0 = Pr0 - sh - ((Pr0 - sh) @ d)[:, None] * d
        m["wrist_ring_ratio"] = round(float(r1 / np.linalg.norm(q0, axis=1).mean()), 3)
        m["volume_ratio"] = {k: round(local_volume(posed["jack_body"], Tb, s_, POS[I[b]]) / vol0[k], 3)
                             for k, (s_, b) in vol_sel.items()}
        if pname in ("rest", "arms_down", "arms_up", "hug", "elbow_145", "spine_forward", "spine_twist", "crouch",
                     "lunge", "pistol_aim"):
            pb_ = posed["jack_body"]
            m["sweater_inside_body"] = inside_count(pb_, polys_body, posed["jack_sweater"])
            m["trousers_inside_body"] = inside_count(pb_, polys_body, posed["jack_trousers"])
        results[pname] = m
        # renders
        for o in parts:
            set_world_co(o, posed[o.name])
        for v in ("front", "side", "q34"):
            pth = os.path.join(REN, "rom_%s_%s.png" % (pname, v))
            render(sc, cams[v], pth)
            files["rom_%s_%s" % (pname, v)] = pth
        for o in parts:
            set_colors(o, heat_colors(heat[o.name]) if o.name in heat else np.full((len(rest[o.name]), 3), 0.55))
        pth = os.path.join(REN, "heat_%s_front.png" % pname)
        render(sc, cams["front"], pth, "VERTEX")
        files["heat_%s_front" % pname] = pth
        if pname in ("fist", "gun_grip", "twist_85", "wrist_flex_ext"):
            for v in ("hand_top", "hand_front"):
                pth = os.path.join(REN, "rom_%s_%s.png" % (pname, v))
                render(sc, cams[v], pth)
                files["rom_%s_%s" % (pname, v)] = pth
        print("POSE", pname, json.dumps(m))
    for o in parts:
        set_world_co(o, rest[o.name])

    # ---- weight colours (dominant bone) and skeleton views at rest
    bc = bone_colors(NB)
    for o in parts:
        i_, w_ = infl[o.name]
        set_colors(o, np.einsum("vk,vkc->vc", w_, bc[i_]))
    for v in ("front", "side", "q34", "hand_top", "hand_front"):
        pth = os.path.join(REN, "weights_%s.png" % v)
        render(sc, cams[v], pth, "VERTEX")
        files["weights_%s" % v] = pth
    back_cam = cams["front"].copy()
    back_cam.location = (0, 8, 1.0)
    back_cam.rotation_euler = (math.radians(90), 0, math.radians(180))
    sc.collection.objects.link(back_cam)
    pth = os.path.join(REN, "weights_back.png")
    render(sc, back_cam, pth, "VERTEX")
    files["weights_back"] = pth
    # skeleton: sticks + joint balls over a see-through body
    sk = bpy.data.collections.new("skeleton_view")
    sc.collection.children.link(sk)
    mat_m = bpy.data.materials.new("bone_real")
    mat_m.diffuse_color = (1.0, 0.75, 0.15, 1)
    mat_v = bpy.data.materials.new("bone_virtual")
    mat_v.diffuse_color = (0.2, 0.85, 1.0, 1)
    bmk = bmesh.new()
    for i, n in enumerate(S.names):
        h, t = Vector(S.head[i]), Vector(S.tail[i])
        rad = 0.004 if "Finger" in n else 0.009
        r = bmesh.ops.create_uvsphere(bmk, u_segments=10, v_segments=6, radius=rad * 1.8,
                                      matrix=Matrix.Translation(h))
        L = (t - h).length
        if L > 1e-4:
            rot = (t - h).to_track_quat("Z", "Y").to_matrix().to_4x4()
            bmesh.ops.create_cone(bmk, cap_ends=True, segments=6, radius1=rad, radius2=rad * 0.3, depth=L,
                                  matrix=Matrix.Translation((h + t) / 2) @ rot)
    sme = bpy.data.meshes.new("skeleton_sticks")
    bmk.to_mesh(sme)
    bmk.free()
    sob = bpy.data.objects.new("skeleton_sticks", sme)
    sk.objects.link(sob)
    sob.data.materials.append(mat_m)
    sc.display.shading.show_xray = True
    sc.display.shading.xray_alpha = 0.25
    sc.display.shading.color_type = "MATERIAL"
    for v in ("front", "side", "hand_top"):
        pth = os.path.join(REN, "skeleton_%s.png" % v)
        sc.camera = cams[v]
        sc.render.filepath = pth
        bpy.ops.render.render(write_still=True)
        files["skeleton_%s" % v] = pth
    sc.display.shading.show_xray = False
    bpy.data.objects.remove(sob)
    bpy.data.collections.remove(sk)
    for img, mode in keep_alpha:
        img.alpha_mode = mode
    for o in parts:
        a = o.data.color_attributes.get("rom")
        if a:
            o.data.color_attributes.remove(a)

    # ---- the Blender rig (rest pose), every part bound to it
    arm = make_armature(S)
    for o in parts:
        bind_part(o, arm, S, *infl[o.name])
    for o in bpy.data.objects:
        if o.type == "CURVE" and o.name.startswith("tear_"):
            mw = o.matrix_world.copy()
            o.parent = arm
            o.parent_type = "BONE"
            o.parent_bone = "bip01_head"
            o.matrix_world = mw
            o.hide_render = False
    for c in bpy.data.collections:
        c.hide_render = c.name not in ("dressed",)
    for k in list(cams.values()) + [back_cam]:
        bpy.data.objects.remove(k)

    n = S4.next_blend()
    data = {"label": "NEW JACK v%03d" % n,
            "bones": [{"name": S.names[i], "parent": S.parent[i], "head": S.head[i].round(4).tolist(),
                       "tail": S.tail[i].round(4).tolist(), "kind": S.kind[i], "rule": S.rule[i]}
                      for i in range(NB)],
            "direction_vs_first_jack_deg": dirs, "sanity": rep, "poses": results, "files": files,
            "parts": {o.name: len(rest[o.name]) for o in parts}}
    with open(os.path.join(OUT, "stage7.json"), "w") as f:
        json.dump(data, f, indent=1, default=lambda o: o.tolist() if hasattr(o, "tolist") else list(o))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "jack_v%03d.blend" % n))
    print("STAGE7 OK v%03d %.0fs" % (n, time.time() - t0))


if __name__ == "__main__":
    main()
