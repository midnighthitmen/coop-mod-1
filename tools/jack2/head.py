"""Jack's head (stage 3): our own box-modelled head cage (head_cage.py, written by us for another of the user's
projects and copied here) plus a JACK LAYER of measured shape changes, scaled to Jack and seated on the body.

The cage builder gives the professional face layout (docs/art/02 section 3.2): concentric loops round the eyes and
mouth, nasolabial line, nostril pockets, lids resting on a 24 mm eyeball, a separate ear cage, and a smoothing pass
with creased lid margins / lip border. The Jack layer pushes it toward the BioShock 1 description
(docs/art/jack_reference.md 2.3): broad square jaw, heavy straight brow ridge over deeper-set eyes, solid
cheekbones, a squarer chin with a slight dimple, a full lower lip. Our own face, no likeness of anyone.

Eyes in layers (02 section 7.2): sclera ball, iris sunk ~3 mm behind a separate clear cornea dome, pupil,
caruncle in the inner corner, wet tear line along the lower lid.

All building happens in the head's own frame (millimetres -> metres x0.001, face toward -Y, origin at the ear
canal); everything is parented to one empty "jack_head_root" that scales by HEAD_K and moves the head onto the
body (crown at Jack's stature).
"""
import math
import os
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import head_cage as HC       # noqa: E402
import eye_parts as EP       # noqa: E402
import proportions as P      # noqa: E402

HEAD_K = 1.0565              # cage is an average 1.78 m man's head; Jack is 1.88 m (P.LENGTH uses the same factor)

# ---------------------------------------------------------------------------------------------- the Jack layer
# forms() gives the depth offset of the face (negative = forward, mm, at the cage's unsquashed heights).
# Each entry: what it is, in the same bump language the cage uses: (cx, cz, rx, rz, depth) or oblique.
_base_forms = HC.forms
JACK_FORMS = [
    # brow: a heavier, straighter male brow shelf that overhangs the eyes a little more (deeper-set look)
    ("brow ridge", (30, 28, 21, 6.5, -1.7)),
    ("brow shelf low edge", (33, 23.5, 17, 3.5, -0.9)),
    ("glabella", (0, 22, 10, 7, -0.6)),
    # cheekbones: a little more solid at the outer corner of the cheek
    ("malar", (45, -14, 15, 8, -0.9)),
    ("zygomatic arch", (59, -9, 10, 4, -0.8)),
    # jaw and chin: square, strong
    ("masseter / jaw angle", (54, -86, 9, 11, -0.7)),
    ("chin front, wider", (0, -107, 22, 9, -1.1)),
    ("chin projection (profile: chin under the lower lip, not behind it)", (0, -106, 17, 12, -2.6)),
    ("chin corners", (13, -110, 7, 6, -1.3)),
    ("chin dimple", (0, -105, 2.8, 4.0, 0.9)),
    # mouth: full lower lip, the groove under it deeper so it reads
    ("mentolabial groove", (0, -82, 13, 3.5, 0.8)),
    ("less jowl beside the chin", (40, -94, 12, 11, 1.2)),
]
HC.LIP_UP, HC.LIP_LO = 1.28, 1.15        # a real upper lip (7-9 mm of red lip) and a full lower lip


def jack_forms(x, z):
    d = _base_forms(x, z)
    for _name, (cx, cz, rx, rz, dep) in JACK_FORMS:
        d += HC._bump(x, z, cx, cz, rx, rz, dep)
    # a clean, defined jaw line: the surface under the mandible border tucks further back toward the neck
    dist, side, t = HC._seg(x, z, 57, -84, 12, -116)
    if side < 0 and x > 4:
        d += 2.5 * HC._ss(dist / 6.0) * (1 - HC._ss((dist - 14) / 14)) * HC._ss((x - 4) / 12.0)
    return d


HC.forms = jack_forms

# a square jaw is also a little wider at the angle: widen the lower face sideways (the midline does not move).
# (z in the cage's final heights, mm)
JAW_WIDEN = 0.02
JAW_Z, JAW_RZ = -90.0, 26.0
# the face was ~8 % long from nasion to chin (133 mm against ~122 * 1.06): shorten the lower face a little.
# z' = z + lift(z): nothing above the nose base, +1.5 mm over the upper lip, then 6 % of the lower face.
def _lift(z):
    up = 1.5 * np.clip((-40 - z) / 20.0, 0, 1)
    lo = 0.06 * np.clip(-66 - z, 0, 54)
    return up + lo


def _jaw_widen(V):
    z = V[:, 2]
    t = np.clip(1 - np.abs(z - JAW_Z) / JAW_RZ, 0, 1)
    t = t * t * (3 - 2 * t)
    front = np.clip((V[:, 1] + 20) / -40.0, 0, 1)      # only the face/jaw part (y < -20), not the back of the neck
    V[:, 0] *= 1 + JAW_WIDEN * t * front
    return V


def _ss(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


def _relax_neck(cage, V, iters=8):
    """Taubin smoothing (no shrinking) of the back and sides of the neck: the cage's tables leave ridges there
    (the jaw-width rows also set the nape's width). The face, jaw line and ears are untouched."""
    z, y = V[:, 2], V[:, 1]
    face = _ss((-y - 50) / 10) * _ss((z + 126) / 8)        # front of the face above the throat
    w = _ss((-52 - z) / 14) * (1 - face)
    E = set()
    for f in cage.F:
        for i in range(len(f)):
            a, b = f[i], f[(i + 1) % len(f)]
            E.add((min(a, b), max(a, b)))
    E = np.array(sorted(E))
    n = len(V)
    deg = np.bincount(E.ravel(), minlength=n).astype(float)[:, None]
    for _ in range(iters):
        for lam in (0.5, -0.53):
            acc = np.zeros_like(V)
            np.add.at(acc, E[:, 0], V[E[:, 1]])
            np.add.at(acc, E[:, 1], V[E[:, 0]])
            V += lam * w[:, None] * (acc / np.maximum(deg, 1) - V)
    return V


def _bury_neck_end(V):
    """the head's neck ends inside the body: pull the last rows in and down so the open edge never shows"""
    zmin = V[:, 2].min()
    t = _ss((zmin + 14 - V[:, 2]) / 14)
    c = np.array([0.0, 0.5 * (V[V[:, 2] < zmin + 2, 1].min() + V[V[:, 2] < zmin + 2, 1].max())])
    V[:, 0] = V[:, 0] * (1 - 0.12 * t)
    V[:, 1] = c[1] + (V[:, 1] - c[1]) * (1 - 0.12 * t)
    V[:, 2] -= 10 * t
    return V


def build_cage():
    cage = HC.build()
    V = np.array(cage.V, float)
    V = _jaw_widen(V)
    V[:, 2] += _lift(V[:, 2])
    V = _relax_neck(cage, V)
    V = _bury_neck_end(V)
    cage.V = V.tolist()
    return cage


def lifted(z):
    return float(z + _lift(np.array([z]))[0])


# ---------------------------------------------------------------------------------------------- objects
def _mesh_object(name, V, F, coll, crease=None):
    me = bpy.data.meshes.new(name)
    me.from_pydata([(x * 0.001, y * 0.001, z * 0.001) for x, y, z in V], [], [list(f) for f in F])
    me.validate()
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    if crease:
        attr = me.attributes.get("crease_edge") or me.attributes.new("crease_edge", "FLOAT", "EDGE")
        vals = np.zeros(len(me.edges), dtype=np.float32)
        for e in me.edges:
            vals[e.index] = crease.get(tuple(sorted(e.vertices)), 0.0)
        attr.data.foreach_set("value", vals)
    for p in me.polygons:
        p.use_smooth = True
    ob = bpy.data.objects.new(name, me)
    coll.objects.link(ob)
    return ob


def _subsurf(ob, levels=2):
    m = ob.modifiers.new("Smooth", "SUBSURF")
    m.levels = m.render_levels = levels
    m.use_creases = True
    return m


def _mat(name, col, rough=0.5, **kw):
    m = bpy.data.materials.new(name)
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*col, 1)
    b.inputs["Roughness"].default_value = rough
    for k, v in kw.items():
        b.inputs[k].default_value = v
    return m


def eye_objects(name, c_mm, r_mm, coll, mats):
    """sclera ball with a flat iris sunk behind a separate cornea dome (all in head mm -> m).
    Iris 12 mm across (limbus at k = cos(asin(6/12)) = 0.866), pupil ~4 mm."""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=48, v_segments=40, radius=r_mm)
    k_limbus = math.sqrt(1 - (6.0 / r_mm) ** 2)
    for v in bm.verts:
        x, y, z = v.co
        v.co = Vector((x, -z, y))                      # pole forward (-Y)
        d = v.co.normalized()
        k = -d.y
        if k > k_limbus:                               # iris: nearly flat, very slightly cone-shaped toward the pupil
            rho = math.hypot(v.co.x, v.co.z)
            depth = r_mm * k_limbus + 0.35 * (1 - rho / 6.0)
            v.co = Vector((v.co.x, -depth, v.co.z))
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mats["sclera"]); me.materials.append(mats["iris"]); me.materials.append(mats["pupil"])
    for p in me.polygons:
        p.use_smooth = True
        cy = -sum(me.vertices[i].co.y for i in p.vertices) / len(p.vertices)
        rho = math.sqrt(max(0.0, sum(me.vertices[i].co.x ** 2 + me.vertices[i].co.z ** 2 for i in p.vertices) / len(p.vertices)))
        if cy > r_mm * k_limbus - 0.05 and rho < 6.0:
            p.material_index = 2 if rho < 2.0 else 1
    me.transform(__import__("mathutils").Matrix.Scale(0.001, 4))
    ob = bpy.data.objects.new(name, me)
    ob.location = Vector(c_mm) * 0.001
    coll.objects.link(ob)
    # cornea: a clear dome (radius of curvature ~7.8 mm) over the iris, bulging ~2.5 mm past the ball
    cm = bpy.data.meshes.new(name + "_cornea")
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=48, v_segments=40, radius=r_mm + 0.08)
    kill = []
    for v in bm.verts:
        x, y, z = v.co
        v.co = Vector((x, -z, y))
        d = v.co.normalized()
        k = -d.y
        if k < 0.78:
            kill.append(v)
        else:
            t = min((k - 0.80) / 0.20, 1) if k > 0.80 else 0.0
            v.co = d * (r_mm + 0.08 + r_mm * 0.11 * t * t * (3 - 2 * t))
    bmesh.ops.delete(bm, geom=kill, context="VERTS")
    bm.to_mesh(cm)
    bm.free()
    cm.transform(__import__("mathutils").Matrix.Scale(0.001, 4))
    for p in cm.polygons:
        p.use_smooth = True
    cm.materials.append(mats["cornea"])
    co = bpy.data.objects.new(name + "_cornea", cm)
    co.location = ob.location
    coll.objects.link(co)
    return ob, co


def head_materials():
    return {
        "skin": _mat("HeadClay", (0.18, 0.18, 0.18), 0.5),
        "sclera": _mat("Sclera", (0.62, 0.59, 0.55), 0.35),
        "iris": _mat("Iris", (0.10, 0.065, 0.04), 0.4),          # brown eyes (passport)
        "pupil": _mat("Pupil", (0.005, 0.005, 0.005), 0.4),
        "cornea": _mat("Cornea", (1, 1, 1), 0.02, **{"Transmission Weight": 1.0, "IOR": 1.376}),
        "caruncle": _mat("Caruncle", (0.55, 0.30, 0.28), 0.25),
        "tear": _mat("Tear", (0.9, 0.9, 0.9), 0.02, **{"Transmission Weight": 1.0, "IOR": 1.336}),
    }


def chin_mm(cage):
    """menton: the lowest point of the chin on the midline, before the surface turns back into the throat"""
    V = np.array(cage.V)
    s = V[(np.abs(V[:, 0]) < 0.5) & (V[:, 1] < -75) & (V[:, 2] < -80)]
    return s[np.argmin(s[:, 2])]


def build_head(coll, neck_centre_y, stature=None):
    """Builds the head objects in `coll`. Returns (root empty, dict of objects, landmarks in world metres)."""
    stature = stature or P.STATURE
    cage = build_cage()
    mats = head_materials()
    obs = {}
    head = _mesh_object("jack_head_cage", cage.V, cage.F, coll, cage.crease)
    head.data.materials.append(mats["skin"])
    _subsurf(head, 2)
    obs["head"] = head
    for s in (1, -1):
        ec = HC.build_ear(s)
        ear = _mesh_object("jack_ear_" + ("L" if s > 0 else "R"), ec.V, ec.F, coll, ec.crease)
        ear.data.materials.append(mats["skin"])
        _subsurf(ear, 2)
        obs["ear_" + ("L" if s > 0 else "R")] = ear
    E = np.array([HC.EYE_C[0], HC.EYE_C[1], float(HC.warp_z(HC.EYE_C[2]))])
    for s in (1, -1):
        nm = "L" if s > 0 else "R"
        eb, co = eye_objects("jack_eye_" + nm, (E[0] * s, E[1], E[2]), HC.EYE_R, coll, mats)
        obs["eye_" + nm], obs["cornea_" + nm] = eb, co
    for ob in EP.caruncles(tuple(E), HC.EYE_R, mats["caruncle"], coll):
        obs[ob.name] = ob
    from mathutils.bvhtree import BVHTree
    bvh = BVHTree.FromObject(head, bpy.context.evaluated_depsgraph_get())
    for ob in EP.tear_lines(cage, bvh, tuple(E), HC.EYE_R, mats["tear"], coll):
        obs[ob.name] = ob
    # place: crown at the stature; the neck's bottom ring centred over the body's neck
    V = np.array(cage.V)
    top = V[:, 2].max()
    nb = V[V[:, 2] < V[:, 2].min() + 3]
    neck_y = 0.5 * (nb[:, 1].min() + nb[:, 1].max())
    root = bpy.data.objects.new("jack_head_root", None)
    bpy.context.scene.collection.objects.link(root)          # (not in coll: collection code expects meshes there)
    root.scale = (HEAD_K,) * 3
    root.location = (0.0, neck_centre_y - neck_y * 0.001 * HEAD_K, stature - top * 0.001 * HEAD_K)
    for ob in obs.values():
        ob.parent = root
    bpy.context.view_layer.update()
    mw = root.matrix_world

    def w(p):
        return mw @ (Vector(p) * 0.001)
    lm = {
        "crown": w((0, 0, top)), "chin": w(chin_mm(cage)), "eye_L": w(E), "eye_R": w((-E[0], E[1], E[2])),
        "neck_bottom": w((0, neck_y, V[:, 2].min())),
        "mouth_L": w((HC.MOUTH_W, -95, lifted(float(HC.warp_z(HC.MOUTH_Z))))),
        "mouth_R": w((-HC.MOUTH_W, -95, lifted(float(HC.warp_z(HC.MOUTH_Z))))),
        "ear_L": w(HC.EAR_CANAL), "nasion": w((0, -90, 17.0)),
    }
    return root, obs, lm, cage


def face_measure(head_ob, lm):
    """face widths (metres, world) from the evaluated head mesh (ears are separate objects, so not included)"""
    dg = bpy.context.evaluated_depsgraph_get()
    ev = head_ob.evaluated_get(dg)
    me = ev.to_mesh()
    mw = head_ob.matrix_world
    a = np.array([tuple(mw @ v.co) for v in me.vertices])
    ev.to_mesh_clear()
    out = {}
    ez, cz = lm["eye_L"].z, lm["chin"].z
    yc = lm["crown"].y

    def width(z0, z1, ymax=None):
        s = a[(a[:, 2] > z0) & (a[:, 2] < z1)]
        if ymax is not None:
            s = s[s[:, 1] < ymax]
        return float(s[:, 0].max() - s[:, 0].min()) if len(s) else 0.0
    # cheekbones: widest point of the face between the eyes and the nose bottom (in front of the ears)
    out["f_bizygomatic"] = max(width(z - 0.003, z + 0.003, yc - 0.01) for z in np.linspace(ez - 0.035, ez - 0.005, 11))
    # jaw angle: width of the jaw ~ 3/4 of the way from the eyes down to the chin, front half of the head
    zj = cz + 0.27 * (ez - cz)
    out["f_bigonial"] = width(zj - 0.004, zj + 0.004, lm["ear_L"].y - 0.010)     # gonion ~1-2 cm in front of the ear canal
    out["f_pupil_distance"] = float((lm["eye_L"] - lm["eye_R"]).length)
    out["f_mouth_width"] = float((lm["mouth_L"] - lm["mouth_R"]).length)
    out["f_face_height_n_me"] = float(lm["nasion"].z - cz)      # nasion ~6 mm above the eye centre
    return out


def face_targets():
    t = {}
    for k in ("bizygomatic", "bigonial", "pupil_distance", "mouth_width", "face_height_n_me"):
        v = P.FACE_MM[k] * 0.001 * HEAD_K
        t["f_" + k] = (v, v * P.TOL_RATIO, "m")
    return t
