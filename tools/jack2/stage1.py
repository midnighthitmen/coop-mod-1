"""Stage 1 (Blender, background): target mannequin + guide data, renders and measurements.

blender -b --factory-startup --python tools/jack2/stage1.py -- <out folder>

Builds two subjects in the same frame (metres, facing -Y, his left = +X, soles at z = 0):
  target  - a simple mannequin built ONLY from proportions.py (the proportions we are aiming for)
  current - the Jack the mod ships today (tools/jack/jack_model.py), scaled to the same stature
Renders each from front / side / back / 3-4 in grey clay (one key light) and as a black silhouette, saves the
camera mapping and measurements to <out>/stage1.json. tools/jack2/sheet.py turns that into the comparison sheet.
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
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "jack"))
import proportions as P  # noqa: E402

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.abspath(args[0] if args else os.path.join(HERE, "out"))
os.makedirs(OUT, exist_ok=True)

S = P.STATURE
H = P.heights_m()
L = P.LENGTH


# ------------------------------------------------------------------------------------------- mesh helpers
def ellipsoid(name, centre, radii, coll, segs=32, rings=16, rot=None):
    me = bpy.data.meshes.new(name)
    verts, faces = [], []
    for r in range(rings + 1):
        th = math.pi * r / rings
        for s in range(segs):
            ph = 2 * math.pi * s / segs
            verts.append((math.sin(th) * math.cos(ph), math.sin(th) * math.sin(ph), math.cos(th)))
    for r in range(rings):
        for s in range(segs):
            a, b = r * segs + s, r * segs + (s + 1) % segs
            faces.append((a, b, b + segs, a + segs))
    v = np.array(verts) * np.array(radii)
    if rot is not None:
        v = v @ np.array(rot).T
    v += np.array(centre)
    me.from_pydata(v.tolist(), [], faces)
    for p in me.polygons:
        p.use_smooth = True
    ob = bpy.data.objects.new(name, me)
    coll.objects.link(ob)
    return ob


def frame_from(direction, up_hint=(0, 0, 1)):
    """3x3 matrix whose Z column is `direction` (normalised)."""
    z = Vector(direction).normalized()
    u = Vector(up_hint)
    if abs(z.dot(u)) > 0.95:
        u = Vector((0, 1, 0))
    x = u.cross(z).normalized()
    y = z.cross(x)
    return [[x[i], y[i], z[i]] for i in range(3)]


def limb(name, a, b, ra, rb, coll, flat=1.0, up_hint=(0, 0, 1)):
    """Tapered capsule from point a (radius ra) to b (radius rb); `flat` squashes it along its local Y."""
    a, b = Vector(a), Vector(b)
    d = b - a
    rot = np.array(frame_from(d, up_hint))
    segs, rings = 24, 12
    me = bpy.data.meshes.new(name)
    verts, faces = [], []
    # rings along the limb (hemisphere caps + tapered middle)
    prof = []
    for i in range(rings // 2 + 1):          # start cap
        t = -math.pi / 2 + (math.pi / 2) * i / (rings // 2)
        prof.append((ra * math.sin(t), ra * math.cos(t)))
    for i in range(1, 8):
        f = i / 8.0
        prof.append((d.length * f, ra + (rb - ra) * f))
    for i in range(rings // 2 + 1):          # end cap
        t = (math.pi / 2) * i / (rings // 2)
        prof.append((d.length + rb * math.sin(t), rb * math.cos(t)))
    for zc, r in prof:
        for s in range(segs):
            ph = 2 * math.pi * s / segs
            verts.append((r * math.cos(ph), r * math.sin(ph) * flat, zc))
    n = len(prof)
    for r in range(n - 1):
        for s in range(segs):
            p0, p1 = r * segs + s, r * segs + (s + 1) % segs
            faces.append((p0, p1, p1 + segs, p0 + segs))
    v = np.array(verts) @ rot.T + np.array(a)
    me.from_pydata(v.tolist(), [], faces)
    for p in me.polygons:
        p.use_smooth = True
    ob = bpy.data.objects.new(name, me)
    coll.objects.link(ob)
    return ob


def collection(name):
    c = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(c)
    return c


# ------------------------------------------------------------------------------------------- target mannequin
def target_joints():
    """Joint pivots and landmarks of the target figure (left side; right = mirrored x)."""
    j = {}
    j["ankle"] = Vector((0.10, 0.0, 0.045 * S))
    j["knee"] = Vector((0.098, 0.0, H["knee"]))
    j["hip"] = Vector((0.092, 0.0, H["trochanter"]))
    j["pelvis"] = Vector((0.0, 0.0, H["trochanter"] + 0.03))
    sh_x = L["biacromial"] / 2 - 0.025
    j["shoulder"] = Vector((sh_x, 0.01, H["acromion"] - 0.035))
    a = math.radians(P.ARM_DOWN_DEG)
    arm_dir = Vector((math.cos(a), 0.0, -math.sin(a)))
    j["elbow"] = j["shoulder"] + arm_dir * L["upper_arm"]
    j["wrist"] = j["elbow"] + arm_dir * L["forearm"]
    j["fingertip"] = j["wrist"] + arm_dir * (L["hand"] * P.STYLE["hand_scale"])
    j["neck"] = Vector((0.0, 0.02, H["c7"]))
    j["chin"] = Vector((0.0, -0.08, H["chin"]))
    j["vertex"] = Vector((0.0, 0.0, S))
    j["eye"] = Vector((0.032, -0.085, H["eye"]))
    return j


def build_target():
    c = collection("target")
    j = target_joints()
    hd = P.HEAD
    head_c = (0.0, 0.012, S - hd * 0.47)
    ellipsoid("t_skull", head_c, (P.LENGTH["head_breadth"] / 2, P.LENGTH["head_length"] / 2, hd * 0.47), c)
    ellipsoid("t_jaw", (0.0, -0.035, H["chin"] + hd * 0.22), (0.058 * P.STYLE["jaw_width"], 0.07, hd * 0.24), c)
    limb("t_neck", (0, 0.015, H["c7"] - 0.06), (0, 0.0, H["chin"] + 0.04), L["neck_width"] / 2, L["neck_width"] / 2 * 0.92, c)
    ellipsoid("t_ribcage", (0, 0.0, H["nipple"] + 0.02), (0.165, L["chest_depth"] / 2, 0.215), c)
    ellipsoid("t_belly", (0, -0.005, H["navel"] - 0.01), (0.15, L["waist_depth"] / 2, 0.13), c)
    ellipsoid("t_pelvis", (0, 0.01, j["pelvis"].z - 0.04), (L["hip_width"] / 2 - 0.01, 0.115, 0.12), c)
    for s in (1, -1):
        m = lambda v: Vector((v.x * s, v.y, v.z))
        dl = (L["bideltoid"] * P.STYLE["shoulder_width"]) / 2 - j["shoulder"].x
        ellipsoid("t_deltoid", m(j["shoulder"]) + Vector((0, 0, -0.01)), (dl, 0.065, 0.075), c)
        limb("t_upperarm", m(j["shoulder"]), m(j["elbow"]), 0.058, 0.043, c, flat=0.9)
        limb("t_forearm", m(j["elbow"]), m(j["wrist"]), 0.045, 0.030, c, flat=0.75)
        hl = L["hand"] * P.STYLE["hand_scale"]
        hand_c = m(j["wrist"]) + (m(j["fingertip"]) - m(j["wrist"])) * 0.5
        d = (m(j["fingertip"]) - m(j["wrist"])).normalized()
        rot = np.array(frame_from(d, (0, 1, 0)))           # flat side facing down-ish (palms down)
        ellipsoid("t_hand", tuple(hand_c), (L["hand_breadth"] * P.STYLE["hand_scale"] / 2, 0.016, hl / 2), c, rot=rot.tolist())
        limb("t_thigh", m(j["hip"]) + Vector((0, 0, 0.03)), m(j["knee"]), 0.085, 0.055, c, flat=0.95)
        limb("t_shin", m(j["knee"]), m(j["ankle"]), 0.052, 0.035, c, flat=0.9)
        ellipsoid("t_calf", m(Vector((j["knee"].x, 0.025, H["calf_widest"] + 0.06))), (0.055, 0.058, 0.13), c)
        fl = L["foot"]
        ellipsoid("t_foot", (j["ankle"].x * s, 0.045 - fl * 0.5, 0.045), (L["foot_breadth"] / 2, fl / 2, 0.045), c)
    return c, j


# ------------------------------------------------------------------------------------------- the current Jack
def build_current():
    import jack_model as jm
    m, Pv, N, T = jm.build()
    Pv = np.array(Pv, dtype=np.float64)
    # authoring frame: facing +X, left +Y, up +Z  ->  ours: facing -Y, left +X  (turn -90 deg about Z)
    q = np.stack([Pv[:, 1], -Pv[:, 0], Pv[:, 2]], axis=1)
    zmin, zmax = q[:, 2].min(), q[:, 2].max()
    k = S / (zmax - zmin)                      # same stature, so only proportions differ
    q[:, 2] -= zmin
    q *= k
    c = collection("current")
    me = bpy.data.meshes.new("current_jack")
    me.from_pydata(q.tolist(), [], np.array(T).tolist())
    for p in me.polygons:
        p.use_smooth = True
    ob = bpy.data.objects.new("current_jack", me)
    c.objects.link(ob)
    # its skeleton, same transform
    names, _par, pos, _idx = jm.build_skeleton()
    bj = {}
    for n, p in zip(names, pos):
        x, y, z = p
        bj[n] = Vector((y * k, -x * k, (z - zmin) * k))
    j = {
        "shoulder": bj["Bip01_L_UpperArm"], "elbow": bj["Bip01_L_Forearm"], "wrist": bj["Bip01_L_Hand"],
        "hip": bj["Bip01_L_Thigh"], "knee": bj["Bip01_L_Calf"], "ankle": bj["Bip01_L_Foot"],
        "neck": bj["bip01_neck"], "vertex": Vector((0, 0, S)),
    }
    # fingertip = farthest vertex of the left hand beyond the wrist, along the forearm direction
    d = (j["wrist"] - j["elbow"]).normalized()
    rel = q - np.array(j["wrist"])
    along = rel @ np.array(d)
    near = np.linalg.norm(rel - np.outer(along, np.array(d)), axis=1) < 0.06
    j["fingertip"] = j["wrist"] + d * float(along[near].max())
    return c, j, ob, k


# ------------------------------------------------------------------------------------------- measuring
def measure(objs, j):
    """Numbers to compare with proportions.targets(); `objs` = mesh objects of one subject."""
    pts = []
    for ob in objs:
        mw = ob.matrix_world
        pts += [mw @ v.co for v in ob.data.vertices]
    a = np.array([tuple(p) for p in pts])
    out = {}
    out["h_vertex"] = float(a[:, 2].max())
    for name, key, extra in (("h_trochanter", "hip", 0.0), ("h_knee", "knee", 0.0), ("h_ankle", "ankle", -0.005)):
        if key in j:
            out[name] = float(j[key].z + extra)
    if "chin" in j:
        out["h_chin"] = float(j["chin"].z)
        out["r_heads"] = out["h_vertex"] / (out["h_vertex"] - out["h_chin"])
    if "shoulder" in j:
        out["h_acromion"] = float(j["shoulder"].z + 0.035)
    for name, p, q in (("l_upper_arm", "shoulder", "elbow"), ("l_forearm", "elbow", "wrist"), ("l_hand", "wrist", "fingertip"),
                       ("l_thigh", "hip", "knee"), ("l_shin", "knee", "ankle")):
        if p in j and q in j:
            out[name] = float((j[q] - j[p]).length)

    def band(z0, z1, xmax=None):
        sel = (a[:, 2] >= z0) & (a[:, 2] <= z1)
        if xmax is not None:
            sel &= np.abs(a[:, 0]) <= xmax
        return a[sel]
    # (shoulder width over the deltoids can't be measured in the arms-out A-pose; chest breadth instead)
    b = band(H["nipple"] - 0.01, H["nipple"] + 0.01, 0.30)
    if len(b):
        out["l_chest_breadth"] = float(b[:, 0].max() - b[:, 0].min())
    b = band(H["trochanter"] - 0.01, H["trochanter"] + 0.01, 0.30)
    if len(b):
        out["l_hip_width"] = float(b[:, 0].max() - b[:, 0].min())
    b = band(H["nipple"] - 0.01, H["nipple"] + 0.01, 0.15)
    if len(b):
        out["l_chest_depth"] = float(b[:, 1].max() - b[:, 1].min())
    b = band(H["navel"] - 0.01, H["navel"] + 0.01, 0.15)
    if len(b):
        out["l_waist_depth"] = float(b[:, 1].max() - b[:, 1].min())
    b = band(H["eye"] - 0.01, H["eye"] + 0.03, 0.15)
    if len(b):
        out["l_head_breadth"] = float(b[:, 0].max() - b[:, 0].min())
        out["l_head_length"] = float(b[:, 1].max() - b[:, 1].min())
    feet = a[(a[:, 2] < 0.04) & (a[:, 0] > 0)]
    if len(feet):
        out["l_foot"] = float(feet[:, 1].max() - feet[:, 1].min())
    return out


def compare(meas):
    rows = []
    for k, (tgt, tol, unit) in P.targets().items():
        if k in meas:
            v = meas[k]
            rows.append({"name": k, "value": round(v, 4), "target": round(tgt, 4), "tol": round(tol, 4),
                         "err_pct": round((v - tgt) / tgt * 100, 1), "ok": abs(v - tgt) <= tol})
    return rows


# ------------------------------------------------------------------------------------------- rendering
RES_X, RES_Y = 800, 1100
ORTHO = 2.2
CAM_Z = 1.0
VIEWS = {   # camera direction (where the camera sits, seen from the character), yaw in degrees
    "front": 0, "side": 90, "back": 180, "q34": 35,
}


def setup_scene():
    sc = bpy.context.scene
    sc.render.resolution_x, sc.render.resolution_y = RES_X, RES_Y
    sc.render.resolution_percentage = 100
    sc.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("W")
    sc.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (0.02, 0.02, 0.022, 1)
    bg.inputs["Strength"].default_value = 1.0
    cd = bpy.data.cameras.new("Cam")
    cd.type = "ORTHO"
    cd.ortho_scale = ORTHO
    cam = bpy.data.objects.new("Cam", cd)
    sc.collection.objects.link(cam)
    sc.camera = cam
    # clay light: one key 45 deg up / 45 deg to the side, a weak fill (01 section 8.4)
    key = bpy.data.lights.new("Key", "SUN"); key.energy = 3.2; key.angle = math.radians(3)
    ko = bpy.data.objects.new("Key", key); sc.collection.objects.link(ko)
    fill = bpy.data.lights.new("Fill", "SUN"); fill.energy = 0.5
    fo = bpy.data.objects.new("Fill", fill); sc.collection.objects.link(fo)
    clay = bpy.data.materials.new("Clay")
    b = clay.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.18, 0.18, 0.18, 1)
    b.inputs["Roughness"].default_value = 0.5
    return sc, cam, ko, fo, clay


def place_camera(cam, ko, fo, yaw_deg):
    a = math.radians(yaw_deg - 90)            # yaw 0 = in front of him (-Y)
    cam.location = (10 * math.cos(a), 10 * math.sin(a), CAM_Z)
    cam.rotation_euler = (math.radians(90), 0, a + math.radians(90))
    ko.rotation_euler = (math.radians(45), 0, a + math.radians(90) - math.radians(45))
    fo.rotation_euler = (math.radians(80), 0, a + math.radians(90) + math.radians(60))


def render_subject(sc, cam, ko, fo, clay, coll_name, colls, prefix):
    for c in colls:
        c.hide_render = c.name != coll_name
        for ob in c.objects:
            ob.data.materials.clear()
            ob.data.materials.append(clay)
    files = {}
    for mode in ("clay", "sil"):
        if mode == "clay":
            sc.render.engine = "BLENDER_EEVEE"
            sc.render.film_transparent = False
        else:
            sc.render.engine = "BLENDER_WORKBENCH"
            sh = sc.display.shading
            sh.light = "FLAT"; sh.color_type = "SINGLE"; sh.single_color = (0, 0, 0); sh.show_cavity = False
            sc.render.film_transparent = True
        for v, yaw in VIEWS.items():
            place_camera(cam, ko, fo, yaw)
            f = os.path.join(OUT, "%s_%s_%s.png" % (prefix, mode, v))
            sc.render.filepath = f
            bpy.ops.render.render(write_still=True)
            files["%s_%s" % (mode, v)] = f
    return files


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    tc, tj = build_target()
    cc, cj, cob, k = build_current()
    sc, cam, ko, fo, clay = setup_scene()
    data = {"stature": S, "heads": P.HEADS, "camera": {"ortho_scale": ORTHO, "cam_z": CAM_Z, "res": [RES_X, RES_Y]},
            "guides": {k_: v for k_, v in H.items()}, "head": P.HEAD, "subjects": {}}
    for name, coll, j, objs in (("target", tc, tj, list(tc.objects)), ("current", cc, cj, [cob])):
        meas = measure(objs, j)
        files = render_subject(sc, cam, ko, fo, clay, coll.name, [tc, cc], name)
        data["subjects"][name] = {"measure": meas, "checks": compare(meas), "files": files}
    data["subjects"]["current"]["note"] = "scaled x%.4f so both are %.2f m tall (game units -> metres)" % (k, S)
    with open(os.path.join(OUT, "stage1.json"), "w") as f:
        json.dump(data, f, indent=1)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "stage1_v001.blend"))
    print("STAGE1 OK", OUT)


if __name__ == "__main__" and os.path.basename(sys.argv[sys.argv.index("--python") + 1] if "--python" in sys.argv else "") == "stage1.py":
    main()
