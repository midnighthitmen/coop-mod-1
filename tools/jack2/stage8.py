"""Stage 8b: the rigged Jack (stage 7 .blend) -> the mod's model file jack.jbm, version 3.

    blender -b research/jack_v2/stage7/jack_v0NN.blend --python tools/jack2/stage8.py -- <out folder>

Writes <out>/jack.jbm (the game copy lives in assets/jack/), plus research/jack_v2/stage8/solver_test.bin
(poses solved by rig.py, for the mod's own solver to match: tools/jackview) and stage8.json.

Game frame: Unreal units, X forward, Y right, Z up, origin at the actor centre (FLOOR_TO_ACTOR above the soles).
Ours: metres, facing -Y, his left +X. So game = (-y, -x, z) * UU - (0, 0, FLOOR_TO_ACTOR): a mirror, so triangle
winding is reversed and the bitangent sign flips.

JBM3 layout (little endian):
  "JBM1" u32 3
  u32 bones;    per bone: char name[32], i32 parent, f32 bind[3], i32 rule, i32 a, i32 b, i32 c, f32 f
                (rule 0 = follows the stand-in bone of that name, 1 = counter-twist(a parent, b bone, c axis-to),
                 2 = twist share (a parent, b child), 3 = half angle (a parent, b child))
  u32 vertices; per vertex (76 bytes): f32 pos[3], f32 normal[3], f32 tangent[4] (w = bitangent sign),
                f32 uv[2] (D3D: v down), u8 colour[4] (sRGB), u8 bones[4], u8 weights[4], f32 aux[4]
  u32 indices;  u32 each
  u32 sections; per section: u32 first index, u32 count, u32 material, u32 flags (1 = two-sided, 2 = the far
                model: drawn instead of the others when the body is small on screen)
                materials: 0 skin, 1 cloth, 2 eye, 3 hair shell, 4 hair cards, 5 cornea (glass)
  u32 params;   f32 each: detail tiling pores u v, knit u v, twill u v, leather u v
"""
import json
import math
import os
import struct
import sys
import time
import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rig as RG  # noqa: E402

args = sys.argv[sys.argv.index("--") + 1:]
OUT = os.path.abspath(args[0])
os.makedirs(OUT, exist_ok=True)
BLEND_DIR = os.path.dirname(bpy.data.filepath)
ROOT = os.path.dirname(os.path.dirname(HERE))
REPORT = os.path.join(os.path.dirname(BLEND_DIR), "stage8")
os.makedirs(REPORT, exist_ok=True)

UU = 171.35 / 1.88          # Unreal units per metre: the same height as the first Jack (tuned in game)
FLOOR_TO_ACTOR = 85.0
MAT = {"skin": 0, "cloth": 1, "eye": 2, "shell": 3, "cards": 4, "cornea": 5}
GAME_SUBSURF = {"jack_head_cage": 1, "jack_ear_L": 1, "jack_ear_R": 1}   # game level of detail (renders used 2)
HAIR_COLOUR = (0.030, 0.017, 0.010)
# the far model (flag 2): every part thinned out by collapsing edges, the face less than the clothes; the hair
# cards, corneas and inner eye corners are left out (too small to see from there)
FAR_KEEP = {"jack_head_cage": 0.30, "jack_ear_L": 0.25, "jack_ear_R": 0.25, "jack_eye_L": 0.35, "jack_eye_R": 0.35,
            "jack_hair_helmet": 0.5, "jack_body": 0.2, "jack_sweater": 0.08, "jack_sweater_bands": 0.06,
            "jack_trousers": 0.08, "jack_shoe_upper_L": 0.08, "jack_shoe_upper_R": 0.08, "jack_shoe_sole_L": 0.5,
            "jack_shoe_sole_R": 0.5, "jack_shoe_laces_L": 0.4, "jack_shoe_laces_R": 0.4}
t0 = time.time()


def to_game(p):
    p = np.asarray(p, np.float64)
    return np.stack([-p[..., 1] * UU, -p[..., 0] * UU, p[..., 2] * UU - FLOOR_TO_ACTOR], -1)


def dir_game(v):
    v = np.asarray(v, np.float64)
    return np.stack([-v[..., 1], -v[..., 0], v[..., 2]], -1)


MIR = np.array([[0, -1, 0], [-1, 0, 0], [0, 0, 1]], np.float64)


def rot_game(R):
    return MIR @ R @ MIR


def lin_to_srgb8(c):
    c = np.clip(np.asarray(c, np.float64), 0, 1)
    s = np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)
    return np.round(s * 255).astype(np.uint8)


# ------------------------------------------------------------------------------------------- skeleton
info = json.load(open(os.path.join(BLEND_DIR, "stage7.json")))
S = RG.Skeleton()
for b in info["bones"]:
    S.add(b["name"], b["parent"], b["head"], b["tail"], b["kind"], b["rule"])
S.finish()
NB = len(S.names)
assert NB <= 80


def rule_rec(i):
    r = S.rule[i]
    if not r:
        return 0, -1, -1, -1, 0.0
    I = S.index
    if r["type"] == "counter":
        return 1, I[r["parent"]], I[r["bone"]], I[r["axis_to"]], r["f"]
    if r["type"] == "twist":
        return 2, I[r["parent"]], I[r["child"]], -1, r["f"]
    return 3, I[r["parent"]], I[r["child"]], -1, r["f"]


# ------------------------------------------------------------------------------------------- parts
arm = bpy.data.objects["jack_rig"]
parts = [o for o in bpy.data.objects if o.type == "MESH" and not o.hide_render and
         any(m.type == "ARMATURE" and m.object == arm for m in o.modifiers)]


def kind_of(o):
    n = o.name
    if n in ("jack_body", "jack_head_cage", "jack_ear_L", "jack_ear_R"):
        return "skin"
    if n.startswith(("jack_sweater", "jack_trousers", "jack_shoe")):
        return "cloth"
    if n.endswith("_cornea"):
        return "cornea"
    if n.startswith("jack_eye") or n.startswith("caruncle"):
        return "eye"
    if n == "jack_hair_helmet":
        return "shell"
    if n == "jack_hair_cards":
        return "cards"
    raise RuntimeError("no material kind for " + n)


def base_colour(m):
    if m is None or not m.node_tree:
        return (0.5, 0.5, 0.5)
    b = m.node_tree.nodes.get("Principled BSDF")
    if b is None or b.inputs["Base Color"].is_linked:
        return HAIR_COLOUR if m.name.startswith("Hair") else (1.0, 1.0, 1.0)
    return tuple(b.inputs["Base Color"].default_value[:3])


def point_attr(me, name, n=1):
    a = me.attributes.get(name)
    if a is None:
        return None
    if n == 1:
        v = np.zeros(len(a.data), np.float64)
        a.data.foreach_get("value", v)
    else:
        v = np.zeros(len(a.data) * 3, np.float64)
        a.data.foreach_get("vector", v)
        v = v.reshape(-1, 3)
    return v


# Skin under the clothes is left out: animated, it pokes through the sweater (the shoulders, when the arms go up), and
# nobody sees it. A body point is covered when a ray along its normal meets a garment within HIDE_RAY (or a garment is
# within HIDE_NEAR of it); then the covered set is shrunk by HIDE_KEEP rings so the skin under cuffs and hems stays.
from mathutils import Vector
from mathutils.bvhtree import BVHTree
HIDE_RAY, HIDE_NEAR, HIDE_KEEP = 0.05, 0.012, 3


def cloth_tree():
    verts, polys = [], []
    for o in parts:
        if kind_of(o) != "cloth":
            continue
        am = [m for m in o.modifiers if m.type == "ARMATURE"][0]
        am.show_viewport = False
        ev = o.evaluated_get(bpy.context.evaluated_depsgraph_get())
        me = ev.to_mesh()
        base = len(verts)
        verts += [o.matrix_world @ v.co for v in me.vertices]
        polys += [[base + i for i in p.vertices] for p in me.polygons]
        ev.to_mesh_clear()
        am.show_viewport = True
    return BVHTree.FromPolygons(verts, polys)


CLOTH_TREE = cloth_tree()


def covered_triangles(me, co, mw):
    nv = len(me.vertices)
    vn = np.zeros(nv * 3)
    me.vertices.foreach_get("normal", vn)
    vn = vn.reshape(-1, 3) @ np.linalg.inv(mw[:3, :3])
    vn /= np.linalg.norm(vn, axis=1, keepdims=True) + 1e-12
    cov = np.zeros(nv, bool)
    for i in range(nv):
        p = Vector(co[i])
        hit = CLOTH_TREE.ray_cast(p, Vector(vn[i]), HIDE_RAY)
        if hit[0] is not None or CLOTH_TREE.find_nearest(p, HIDE_NEAR)[0] is not None:
            cov[i] = True
    ev_ = np.zeros(len(me.edges) * 2, np.int64)
    me.edges.foreach_get("vertices", ev_)
    ev_ = ev_.reshape(-1, 2)
    for _ in range(HIDE_KEEP):                       # a point stays covered only if all its neighbours are
        bad = ~cov[ev_[:, 0]] | ~cov[ev_[:, 1]]
        keep = cov.copy()
        keep[ev_[bad, 0]] = False
        keep[ev_[bad, 1]] = False
        cov = keep
    tv = np.zeros(len(me.polygons) * 3, np.int64)
    me.polygons.foreach_get("vertices", tv)
    return cov[tv.reshape(-1, 3)].all(1)


V_P, V_N, V_T, V_UV, V_C, V_B, V_W, V_A = [], [], [], [], [], [], [], []
SECTIONS = {(k, lod): [] for k in MAT for lod in (0, 1)}   # (kind, model) -> list of index arrays (global)
nbase = 0
report = {}
for o, LOD in [(o, 0) for o in parts] + [(o, 1) for o in parts if o.name in FAR_KEEP]:
    kind = kind_of(o)
    am = [m for m in o.modifiers if m.type == "ARMATURE"][0]
    am.show_viewport = False
    for m in o.modifiers:
        if m.type == "SUBSURF" and o.name in GAME_SUBSURF:
            m.levels = GAME_SUBSURF[o.name]
    dec = None
    if LOD:
        dec = o.modifiers.new("__far", "DECIMATE")
        dec.decimate_type = "COLLAPSE"
        dec.ratio = FAR_KEEP[o.name]
    tri = o.modifiers.new("__tri", "TRIANGULATE")
    tri.keep_custom_normals = True
    tri.quad_method = "FIXED"
    dg = bpy.context.evaluated_depsgraph_get()
    ev = o.evaluated_get(dg)
    me = ev.to_mesh()
    mw = np.array(o.matrix_world, np.float64)
    nv, nl = len(me.vertices), len(me.loops)
    co = np.zeros(nv * 3)
    me.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3) @ mw[:3, :3].T + mw[:3, 3]
    nrm_m = np.linalg.inv(mw[:3, :3]).T
    lv = np.zeros(nl, np.int64)
    me.loops.foreach_get("vertex_index", lv)
    cn = np.zeros(nl * 3)
    me.corner_normals.foreach_get("vector", cn)
    cn = cn.reshape(-1, 3) @ nrm_m.T
    cn /= np.linalg.norm(cn, axis=1, keepdims=True) + 1e-12
    has_uv = len(me.uv_layers) > 0
    if has_uv:
        uv = np.zeros(nl * 2)
        me.uv_layers.active.data.foreach_get("uv", uv)
        uv = uv.reshape(-1, 2)
        me.calc_tangents(uvmap=me.uv_layers.active.name)
        tg = np.zeros(nl * 3)
        me.loops.foreach_get("tangent", tg)
        tg = tg.reshape(-1, 3) @ mw[:3, :3].T
        sg = np.zeros(nl)
        me.loops.foreach_get("bitangent_sign", sg)
    else:
        uv = np.zeros((nl, 2))
        ref = np.where(np.abs(cn[:, 2:3]) < 0.9, np.array([[0, 0, 1.0]]), np.array([[1.0, 0, 0]]))
        tg = np.cross(ref, cn)
        sg = np.ones(nl)
    if kind == "shell":                                 # strand direction for the highlight
        comb = point_attr(me, "comb", 3)
        if comb is not None:
            tg = comb[lv] @ mw[:3, :3].T
    tg = tg - cn * (tg * cn).sum(1, keepdims=True)
    tg /= np.linalg.norm(tg, axis=1, keepdims=True) + 1e-12
    # material per corner (eyes have three), colour from the material
    np_ = len(me.polygons)
    pm = np.zeros(np_, np.int64)
    me.polygons.foreach_get("material_index", pm)
    ls = np.zeros(np_, np.int64)
    me.polygons.foreach_get("loop_start", ls)
    ltot = np.zeros(np_, np.int64)
    me.polygons.foreach_get("loop_total", ltot)
    assert (ltot == 3).all(), o.name
    cmat = np.repeat(pm, 3)
    mats = [base_colour(m) for m in me.materials] or [(1.0, 1.0, 1.0)]
    ccol = lin_to_srgb8(np.array(mats)[np.clip(cmat, 0, len(mats) - 1)])
    calpha = np.full(nl, 255, np.uint8)
    aux = np.zeros((nl, 4))
    if kind == "shell":
        for k, nm in enumerate(("fade", "partd", "partw")):
            a = point_attr(me, nm)
            if a is not None:
                aux[:, k] = a[lv]
    # weights from the evaluated vertex groups (subdivision blends them)
    gname = {g.index: g.name for g in o.vertex_groups}
    W = np.zeros((nv, NB))
    for v in me.vertices:
        for g in v.groups:
            n = gname.get(g.group)
            if n in S.index:
                W[v.index, S.index[n]] += g.weight
    if (W.sum(1) <= 0).any():
        raise RuntimeError("%s: %d points without weights" % (o.name, int((W.sum(1) <= 0).sum())))
    idx4, w4 = RG.limit4(W)
    q = np.round(w4 * 255).astype(np.int64)
    q[:, 0] += 255 - q.sum(1)
    # unique GPU vertices per corner: same point + same normal + same uv + same colour
    key = np.concatenate([lv[:, None].astype(np.float64), np.round(cn * 1000), np.round(uv * 100000),
                          ccol.astype(np.float64)], 1)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    inv = inv.reshape(-1)
    c_ = first
    vi = lv[c_]
    V_P.append(to_game(co[vi]))
    V_N.append(dir_game(cn[c_]))
    V_T.append(np.concatenate([dir_game(tg[c_]), -sg[c_, None]], 1))
    V_UV.append(np.stack([uv[c_, 0], 1.0 - uv[c_, 1]], 1))
    V_C.append(np.concatenate([ccol[c_], calpha[c_, None]], 1))
    V_B.append(idx4[vi].astype(np.uint8))
    V_W.append(q[vi].astype(np.uint8))
    V_A.append(aux[c_])
    tri_idx = inv.reshape(-1, 3) + nbase
    hidden = 0
    if o.name == "jack_body":
        hid = covered_triangles(me, co, mw)
        hidden = int(hid.sum())
        tri_idx = tri_idx[~hid]
    SECTIONS[(kind, LOD)].append(tri_idx[:, [0, 2, 1]])   # mirrored frame: reverse the winding
    report[o.name + ("@far" if LOD else "")] = {"kind": kind, "points": len(c_), "triangles": len(tri_idx)}
    nbase += len(c_)
    ev.to_mesh_clear()
    o.modifiers.remove(tri)
    if dec:
        o.modifiers.remove(dec)
    am.show_viewport = True
    print("PART %-22s %-6s %s %6d points %6d triangles%s" % (o.name, kind, "far " if LOD else "near", len(c_),
          len(tri_idx), " (%d hidden under the clothes)" % hidden if hidden else ""), flush=True)

NEAR_POINTS = sum(len(x) for x, (o, lod) in zip(V_P, [(o, 0) for o in parts] + [(o, 1) for o in parts
                                                                                     if o.name in FAR_KEEP]) if not lod)
P = np.concatenate(V_P).astype(np.float32)
Nn = np.concatenate(V_N).astype(np.float32)
Tt = np.concatenate(V_T).astype(np.float32)
UVs = np.concatenate(V_UV).astype(np.float32)
Cc = np.concatenate(V_C).astype(np.uint8)
Bb = np.concatenate(V_B).astype(np.uint8)
Ww = np.concatenate(V_W).astype(np.uint8)
Aa = np.concatenate(V_A).astype(np.float32)
order = ["skin", "cloth", "eye", "shell", "cards", "cornea"]     # glass last (blended)
IDX, SEC = [], []
for lod in (0, 1):
    for k in order:
        if not SECTIONS[(k, lod)]:
            continue
        a = np.concatenate(SECTIONS[(k, lod)]).reshape(-1)
        SEC.append((sum(len(x) for x in IDX), len(a), MAT[k],
                    (1 if k in ("cards", "shell", "cornea") else 0) | (2 if lod else 0)))
        IDX.append(a)
IDX = np.concatenate(IDX).astype(np.uint32)
tiling = json.load(open(os.path.join(os.path.dirname(BLEND_DIR), "stage6", "stage6.json")))["detail_tiling"]
params = [*tiling["pores"], *tiling["knit"], *tiling["twill"], *tiling["leather"]]

vrec = np.zeros(len(P), dtype=np.dtype([("p", "<f4", 3), ("n", "<f4", 3), ("t", "<f4", 4), ("uv", "<f4", 2),
                                         ("c", "u1", 4), ("b", "u1", 4), ("w", "u1", 4), ("a", "<f4", 4)]))
assert vrec.dtype.itemsize == 76
vrec["p"], vrec["n"], vrec["t"], vrec["uv"], vrec["c"], vrec["b"], vrec["w"], vrec["a"] = P, Nn, Tt, UVs, Cc, Bb, Ww, Aa
bind_g = to_game(S.bind)
path = os.path.join(OUT, "jack.jbm")
with open(path, "wb") as f:
    f.write(b"JBM1")
    f.write(struct.pack("<I", 3))
    f.write(struct.pack("<I", NB))
    for i, n in enumerate(S.names):
        r, a, b, c, fr = rule_rec(i)
        f.write(n.encode("ascii").ljust(32, b"\0"))
        f.write(struct.pack("<i3f4if", S.pidx[i], *bind_g[i], r, a, b, c, fr))
    f.write(struct.pack("<I", len(P)))
    f.write(vrec.tobytes())
    f.write(struct.pack("<I", len(IDX)))
    f.write(IDX.tobytes())
    f.write(struct.pack("<I", len(SEC)))
    for s in SEC:
        f.write(struct.pack("<4I", *s))
    f.write(struct.pack("<I", len(params)))
    f.write(struct.pack("<%df" % len(params), *params))
print("JBM %s: %d bones, %d points, %d triangles, %.1f MB" % (path, NB, len(P), len(IDX) // 3,
                                                           os.path.getsize(path) / 2 ** 20), flush=True)

# ------------------------------------------------------------------------------------------- solver test
# random poses of the real bones (local turns in the rest frame, up to 50 deg) + a moved pelvis; the expected
# results come from rig.solve / rig.skin (the numbers the ROM checks were made with), in the game frame.
rng = np.random.default_rng(8)
mapped = [i for i in range(NB) if S.kind[i] == "mapped"]
samples = rng.choice(NEAR_POINTS, 400, replace=False)
w_s = Ww[samples].astype(np.float64) / 255.0
b_s = Bb[samples].astype(np.int64)
P_model = np.stack([-P[samples, 1].astype(np.float64), -P[samples, 0].astype(np.float64),
                    P[samples, 2].astype(np.float64) + FLOOR_TO_ACTOR], 1) / UU     # back to our frame (metres)
tp = os.path.join(REPORT, "solver_test.bin")
NPOSE = 12
with open(tp, "wb") as f:
    f.write(b"JST1")
    f.write(struct.pack("<III", NPOSE, NB, len(samples)))
    f.write(samples.astype(np.uint32).tobytes())
    for k in range(NPOSE):
        pose = {}
        for i in mapped:
            ax = rng.normal(size=3)
            pose[S.names[i]] = RG.qaxis(ax, rng.uniform(0, 50 if k else 0))
        off = rng.normal(0, 0.05, 3) if k else np.zeros(3)
        D, POS = RG.solve(S, pose, off)
        for i in range(NB):
            f.write(struct.pack("<9f", *rot_game(RG.qmat(D[i])).T.reshape(-1)))     # columns (x, y, z axes)
            f.write(struct.pack("<3f", *to_game(POS[i])))
        out = RG.skin(S, D, POS, P_model, b_s, w_s)
        f.write(to_game(out).astype(np.float32).tobytes())
print("TEST %s: %d poses" % (tp, NPOSE))
far_tris = sum(s[1] for s in SEC if s[3] & 2) // 3
print("FAR MODEL %d triangles (near %d)" % (far_tris, len(IDX) // 3 - far_tris))
json.dump({"parts": report, "points": int(len(P)), "triangles": int(len(IDX) // 3), "far_triangles": far_tris,
           "sections": SEC,
           "uu_per_m": UU, "params": params}, open(os.path.join(REPORT, "stage8.json"), "w"),
          indent=1)
print("STAGE8 OK %.0fs" % (time.time() - t0))
