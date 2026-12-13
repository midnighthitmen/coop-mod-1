"""Jack v2 UVs (stage 6a): seams placed by rules (never by edge index), unwrapped, density-biased, packed into
two 2048 texture sets (03_texturing_shading.md section 1).

  skin  set: head (face priority 1.25x), ears, hands + forearms (back / palm halves), the hidden body (0.15x)
  cloth set: sweater (front, back, two sleeves), bands (collar, hem, two cuffs), trousers (two halves),
             shoes (upper, bottom, soles, laces) - all at one density, so tiling detail matches everywhere

Every face also gets a FACE attribute "region" (a number per part, see REGIONS) that the texture scripts read
back through a bake. Seams follow real garment seams (side seams, sleeve underside, inseam, centre back) or
hidden places (back of the head, the forearm under the sleeve, the palm / back-of-hand line on the fingers).
Patterns (knit, tattoo, brogue holes) are made in 3D garment coordinates, so island rotation does not matter.
"""
import math
from collections import Counter

import bmesh
import bpy
import numpy as np
from mathutils import Vector

REGIONS = {
    # skin set
    "head": 1, "ear": 2, "body_hidden": 3, "hand_back_L": 4, "hand_palm_L": 5, "hand_back_R": 6, "hand_palm_R": 7,
    "face": 8,
    # cloth set
    "sw_front": 10, "sw_back": 11, "sleeve_L": 12, "sleeve_R": 13, "collar": 14, "hem": 15, "cuff_L": 16,
    "cuff_R": 17, "trousers_L": 20, "trousers_R": 21, "shoe_L": 30, "shoe_R": 31, "shoe_bottom": 32, "sole": 33,
    "lace": 34,
}
# linear texel-density factor per region (relative)
DENSITY = {"face": 1.6, "head": 0.8, "body_hidden": 0.15, "shoe_bottom": 0.4, "sole": 0.5, "lace": 0.7}
SIZE = 2048
MARGIN_PX = 16
SKIN_SET = ["jack_head_cage", "jack_ear_L", "jack_ear_R", "jack_body"]
CLOTH_SET = ["jack_sweater", "jack_sweater_bands", "jack_trousers", "jack_shoe_upper_L", "jack_shoe_upper_R",
             "jack_shoe_sole_L", "jack_shoe_sole_R", "jack_shoe_laces_L", "jack_shoe_laces_R"]


# ------------------------------------------------------------------------------------------- frames
def side_joints(joints, sx):
    return {k: Vector((v.x * sx, v.y, v.z)) for k, v in joints.items()}


def arm_frame(joints, sx):
    j = side_joints(joints, sx)
    d = (j["wrist"] - j["shoulder"]).normalized()
    z = Vector((0, 0, 1))
    up = (z - d * z.dot(d)).normalized()             # back of the hand / top of the sleeve (A-pose, palms down)
    w = d.cross(up)
    return j, d, up, w


def around(rel, d, u, w):
    """angle around axis d, 0 at u"""
    r = rel - d * rel.dot(d)
    return math.atan2(r.dot(w), r.dot(u))


# ------------------------------------------------------------------------------------------- per-object rules
def _face_centres(bm, mw):
    return {f: mw @ f.calc_center_median() for f in bm.faces}


def _smooth_labels(bm, lab, iters=3, only=None):
    for _ in range(iters):
        new = dict(lab)
        for f in bm.faces:
            if only is not None and lab[f] not in only:
                continue
            nb = [lab[g] for e in f.edges for g in e.link_faces if g is not f and lab[g] in (only or (lab[g],))]
            if nb:
                c = Counter(nb).most_common(1)[0]
                if c[1] > len(nb) / 2:
                    new[f] = c[0]
        lab = new
    return lab


def _seams_between(bm, lab, extra=None):
    """mark seams on edges between faces of different label; extra(e, fa, fb) -> True adds more"""
    n = 0
    for e in bm.edges:
        e.seam = False
        lf = e.link_faces
        if len(lf) != 2:
            continue
        a, b = lf
        if lab[a] != lab[b] or (extra is not None and extra(e, a, b)):
            e.seam = True
            n += 1
    return n


def rules_head(bm, mw, ctx):
    """face = its own island at higher density: the cut runs just in front of the ears (sideburn), under the jaw
    and across the top of the forehead 1.5 cm inside the hair; the rest of the head opens along the back
    midline (crown to nape) under the hair"""
    lab = {}
    for f in bm.faces:
        p = mw @ f.calc_center_median()
        lab[f] = "face" if (p.y < -0.002 and 1.630 < p.z < 1.845) else "head"
    lab = _smooth_labels(bm, lab, 3)
    eps = 1e-5

    def back(e, a, b):
        p, q = (mw @ v.co for v in e.verts)
        return abs(p.x) < eps and abs(q.x) < eps and min(p.y, q.y) > 0.005
    return lab, _seams_between(bm, lab, back)


def rules_ear(bm, mw, ctx):
    for e in bm.edges:
        e.seam = False
    return {f: "ear" for f in bm.faces}, 0


def rules_body(bm, mw, ctx):
    fc = _face_centres(bm, mw)
    lab = {}
    for f in bm.faces:
        p = fc[f]
        sx = 1 if p.x >= 0 else -1
        j, d, up, w = ctx["arm"][sx]
        t = (p - j["wrist"]).dot(d)
        if t > -0.12 and abs(p.x) > 0.5:
            n = (mw.to_3x3() @ f.normal).normalized()
            lab[f] = ("hand_back_" if n.dot(up) >= 0 else "hand_palm_") + ("L" if sx > 0 else "R")
        else:
            lab[f] = "body_hidden"
    lab = _smooth_labels(bm, lab, 4, only={"hand_back_L", "hand_palm_L", "hand_back_R", "hand_palm_R"})
    return lab, _seams_between(bm, lab)


def _theta_labels(fc, f, frame_for):
    d, u, w, o = frame_for(fc[f])
    return around(fc[f] - o, d, u, w)


def rules_sweater(bm, mw, ctx):
    fc = _face_centres(bm, mw)
    lab, th = {}, {}
    for f in bm.faces:
        p = fc[f]
        sx = 1 if p.x >= 0 else -1
        j, d, up, w = ctx["arm"][sx]
        rel = p - j["shoulder"]
        t = rel.dot(d)
        r = (rel - d * t).length                     # distance from the arm axis: the torso side is far from it
        if t > 0.035 and abs(p.x) > 0.15 and r < 0.12:
            lab[f] = "sleeve_L" if sx > 0 else "sleeve_R"
            th[f] = around(p - j["shoulder"], d, up, w)
        else:
            lab[f] = "sw_front" if p.y < 0.0 else "sw_back"
    lab = _smooth_labels(bm, lab, 2)

    def under(e, a, b):          # sleeve underside seam: where the angle wraps at the bottom of the arm
        if lab[a] != lab[b] or not lab[a].startswith("sleeve") or a not in th or b not in th:
            return False
        return th[a] * th[b] < 0 and abs(th[a]) > math.pi / 2 and abs(th[b]) > math.pi / 2
    return lab, _seams_between(bm, lab, under)


def rules_bands(bm, mw, ctx):
    fc = _face_centres(bm, mw)
    lab, th = {}, {}
    for f in bm.faces:
        p = fc[f]
        if abs(p.x) > 0.5:
            sx = 1 if p.x > 0 else -1
            lab[f] = "cuff_L" if sx > 0 else "cuff_R"
            j, d, up, w = ctx["arm"][sx]
            th[f] = around(p - j["shoulder"], d, up, w)
        elif p.z > 1.4:
            lab[f] = "collar"
        else:
            lab[f] = "hem"

    def cut(e, a, b):
        if lab[a] != lab[b]:
            return False
        if lab[a].startswith("cuff"):
            return th[a] * th[b] < 0 and abs(th[a]) > math.pi / 2 and abs(th[b]) > math.pi / 2
        return fc[a].x * fc[b].x < 0 and fc[a].y > 0 and fc[b].y > 0      # centre back
    return lab, _seams_between(bm, lab, cut)


def rules_trousers(bm, mw, ctx):
    fc = _face_centres(bm, mw)
    z_crotch = ctx["z_crotch"]
    lab, th = {}, {}
    for f in bm.faces:
        p = fc[f]
        sx = 1 if p.x >= 0 else -1
        lab[f] = "trousers_L" if sx > 0 else "trousers_R"
        hip = Vector((ctx["joints"]["hip"].x * sx, 0, ctx["joints"]["hip"].z))
        ank = Vector((ctx["joints"]["ankle"].x * sx, 0, ctx["joints"]["ankle"].z))
        d = (ank - hip).normalized()
        u = Vector((sx, 0, 0))
        u = (u - d * u.dot(d)).normalized()
        th[f] = around(p - hip, d, u, d.cross(u))

    def inseam(e, a, b):
        if lab[a] != lab[b] or max(fc[a].z, fc[b].z) > z_crotch:
            return False
        return th[a] * th[b] < 0 and abs(th[a]) > math.pi / 2 and abs(th[b]) > math.pi / 2
    return lab, _seams_between(bm, lab, inseam)


def rules_shoe(bm, mw, ctx):
    fc = _face_centres(bm, mw)
    xs = [p.x for p in fc.values()]
    ys = [p.y for p in fc.values()]
    xc = 0.5 * (min(xs) + max(xs))
    yb = max(ys) - 0.035
    side = "shoe_L" if xc > 0 else "shoe_R"
    lab = {}
    for f in bm.faces:
        n = (mw.to_3x3() @ f.normal).normalized()
        lab[f] = "shoe_bottom" if n.z < -0.6 and fc[f].z < 0.03 else side
    lab = _smooth_labels(bm, lab, 2)

    def heel(e, a, b):
        return lab[a] == lab[b] == side and (fc[a].x - xc) * (fc[b].x - xc) < 0 and min(fc[a].y, fc[b].y) > yb
    return lab, _seams_between(bm, lab, heel)


def rules_smart(region):
    def r(bm, mw, ctx):
        for e in bm.edges:
            e.seam = False
        return {f: region for f in bm.faces}, -1          # -1: smart project
    return r


RULES = {"jack_head_cage": rules_head, "jack_ear_L": rules_ear, "jack_ear_R": rules_ear, "jack_body": rules_body,
         "jack_sweater": rules_sweater, "jack_sweater_bands": rules_bands, "jack_trousers": rules_trousers,
         "jack_shoe_upper_L": rules_shoe, "jack_shoe_upper_R": rules_shoe,
         "jack_shoe_sole_L": rules_smart("sole"), "jack_shoe_sole_R": rules_smart("sole"),
         "jack_shoe_laces_L": rules_smart("lace"), "jack_shoe_laces_R": rules_smart("lace")}


# ------------------------------------------------------------------------------------------- unwrap
def _object_mode():
    if bpy.context.view_layer.objects.active is not None and bpy.context.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")


def _edit(ob):
    _object_mode()
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.mode_set(mode="EDIT")
    return bmesh.from_edit_mesh(ob.data)


def unwrap_object(ob, ctx):
    me = ob.data
    if not me.uv_layers:
        me.uv_layers.new(name="UVMap")
    bm = _edit(ob)
    bm.faces.ensure_lookup_table()
    mw = ob.matrix_world
    lab, nseam = RULES[ob.name](bm, mw, ctx)
    # loose vertices (no faces) are left by some builders: they carry no UVs and are ignored
    regions = sorted(set(lab.values()))
    bmesh.update_edit_mesh(me)
    smart = nseam == -1
    for f in bm.faces:
        f.select = True
    bmesh.update_edit_mesh(me)
    if smart:
        bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.0, scale_to_bounds=False)
    else:
        # the hidden body is never seen: quick projection; everything else a proper seam unwrap
        hidden = [f for f in bm.faces if lab[f] == "body_hidden"]
        if hidden:
            for f in bm.faces:
                f.select = lab[f] == "body_hidden"
            bmesh.update_edit_mesh(me)
            bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.0, scale_to_bounds=False)
            for f in bm.faces:
                f.select = lab[f] != "body_hidden"
            bmesh.update_edit_mesh(me)
        try:
            bpy.ops.uv.unwrap(method="MINIMUM_STRETCH", fill_holes=True, margin=0.0)
        except TypeError:
            bpy.ops.uv.unwrap(method="ANGLE_BASED", fill_holes=True, margin=0.0)
    regvals = np.array([REGIONS[lab[f]] for f in bm.faces], np.float32)
    bpy.ops.object.mode_set(mode="OBJECT")
    vals = regvals if len(regvals) == len(me.polygons) else np.zeros(len(me.polygons), np.float32)
    a = me.attributes.get("region") or me.attributes.new("region", "FLOAT", "FACE")
    a.data.foreach_set("value", vals)
    return {"seams": nseam, "regions": regions}


# ------------------------------------------------------------------------------------------- islands
def uv_islands(bm, uv):
    """face islands by UV connectivity (shared edge with matching UVs at both ends)"""
    parent = {f: f for f in bm.faces}

    def find(f):
        while parent[f] is not f:
            parent[f] = parent[parent[f]]
            f = parent[f]
        return f
    for e in bm.edges:
        lf = e.link_faces
        if len(lf) != 2:
            continue
        a, b = lf
        ok = True
        for v in e.verts:
            ua = next(l[uv].uv for l in a.loops if l.vert is v)
            ub = next(l[uv].uv for l in b.loops if l.vert is v)
            if (ua - ub).length > 1e-6:
                ok = False
                break
        if ok:
            ra, rb = find(a), find(b)
            if ra is not rb:
                parent[ra] = rb
    groups = {}
    for f in bm.faces:
        groups.setdefault(find(f), []).append(f)
    return list(groups.values())


def _uv_area(f, uv):
    pts = [l[uv].uv for l in f.loops]
    s = 0.0
    for i in range(len(pts)):
        x0, y0 = pts[i]
        x1, y1 = pts[(i + 1) % len(pts)]
        s += x0 * y1 - x1 * y0
    return abs(s) * 0.5


def bias_islands(ob):
    """scale each island so its density is DENSITY[region] x the common density (before packing)"""
    inv = {v: k for k, v in REGIONS.items()}
    me = ob.data
    reg = np.zeros(len(me.polygons), np.float32)
    me.attributes["region"].data.foreach_get("value", reg)
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.transform(ob.matrix_world)
    bm.faces.ensure_lookup_table()
    uv = bm.loops.layers.uv.active
    isl = uv_islands(bm, uv)
    for faces in isl:
        a3 = sum(f.calc_area() for f in faces)
        auv = sum(_uv_area(f, uv) for f in faces)
        if a3 <= 0 or auv <= 0:
            continue
        r = inv[int(Counter(int(reg[f.index]) for f in faces).most_common(1)[0][0])]
        k = DENSITY.get(r, 1.0)
        s = math.sqrt(a3 / auv) * k
        loops = [l for f in faces for l in f.loops]
        c = sum((l[uv].uv for l in loops), Vector((0, 0))) / len(loops)
        for l in loops:
            l[uv].uv = c + (l[uv].uv - c) * s
    bm.transform(ob.matrix_world.inverted())
    bm.to_mesh(me)
    bm.free()
    return len(isl)


def orient_islands(ob, up_of):
    """rotate each island so the garment's 'up' (up_of(region, world point) -> unit vector) points along +V:
    knit wales, rib and twill in the tiling detail maps then run the right way on every island"""
    inv = {v: k for k, v in REGIONS.items()}
    me = ob.data
    reg = np.zeros(len(me.polygons), np.float32)
    me.attributes["region"].data.foreach_get("value", reg)
    bm = bmesh.new()
    bm.from_mesh(me)
    mw = ob.matrix_world
    uv = bm.loops.layers.uv.active
    bm.faces.ensure_lookup_table()
    for faces in uv_islands(bm, uv):
        r = inv[int(Counter(int(reg[f.index]) for f in faces).most_common(1)[0][0])]
        loops = [l for f in faces for l in f.loops]
        P = np.array([tuple(mw @ l.vert.co) for l in loops])
        U = np.array([tuple(l[uv].uv) for l in loops])
        c3 = P.mean(0)
        up = np.array(tuple(up_of(r, Vector(tuple(c3)))))
        f = P @ up
        A = np.c_[U, np.ones(len(U))]
        (a, b, _), *_ = np.linalg.lstsq(A, f, rcond=None)
        if abs(a) + abs(b) < 1e-9:
            continue
        ang = math.pi / 2 - math.atan2(b, a)
        ca, sa = math.cos(ang), math.sin(ang)
        cu = U.mean(0)
        for l in loops:
            x, y = l[uv].uv.x - cu[0], l[uv].uv.y - cu[1]
            l[uv].uv = Vector((cu[0] + ca * x - sa * y, cu[1] + sa * x + ca * y))
    bm.to_mesh(me)
    bm.free()


def pack(objs, rotate=True):
    _object_mode()
    bpy.ops.object.select_all(action="DESELECT")
    for ob in objs:
        ob.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.mode_set(mode="EDIT")
    ts = bpy.context.scene.tool_settings
    ts.use_uv_select_sync = True
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.pack_islands(udim_source="CLOSEST_UDIM", rotate=rotate, rotate_method="ANY", scale=True,
                            merge_overlap=False, margin_method="FRACTION", margin=MARGIN_PX / SIZE,
                            shape_method="CONCAVE")
    bpy.ops.object.mode_set(mode="OBJECT")


# ------------------------------------------------------------------------------------------- reports
def density_report(objs):
    """px/cm per region (base meshes) and the share of the square that islands cover"""
    inv = {v: k for k, v in REGIONS.items()}
    acc = {}
    total_uv = 0.0
    for ob in objs:
        me = ob.data
        reg = np.zeros(len(me.polygons), np.float32)
        me.attributes["region"].data.foreach_get("value", reg)
        bm = bmesh.new()
        bm.from_mesh(me)
        bm.transform(ob.matrix_world)
        uv = bm.loops.layers.uv.active
        for f in bm.faces:
            r = inv.get(int(reg[f.index]), "?")
            a3, au = f.calc_area(), _uv_area(f, uv)
            s = acc.setdefault(r, [0.0, 0.0])
            s[0] += a3
            s[1] += au
            total_uv += au
        bm.free()
    out = {r: round(math.sqrt(au / a3) * SIZE / 100.0, 1) for r, (a3, au) in acc.items() if a3 > 0}
    return out, round(total_uv, 3)


def overlaps(objs, res=512):
    """share of covered layout cells claimed by more than one face (rasterised face centres + corners)"""
    grid = np.zeros((res, res), np.int32)
    for ob in objs:
        me = ob.data
        uvd = np.zeros(len(me.loops) * 2, np.float32)
        me.uv_layers.active.data.foreach_get("uv", uvd)
        uvd = uvd.reshape(-1, 2)
        for p in me.polygons:
            pts = uvd[p.loop_start:p.loop_start + p.loop_total]
            c = pts.mean(0)
            q = np.clip((c * res).astype(int), 0, res - 1)
            grid[q[1], q[0]] += 1
    used = grid > 0
    return float((grid > 1).sum()) / max(int(used.sum()), 1)


def layout_image(objs, path_img_name, res=1024):
    """UV wireframe, coloured per region, as a Blender image (saved by the caller)"""
    rng = np.random.default_rng(3)
    pal = {v: rng.uniform(0.25, 1.0, 3) for v in REGIONS.values()}
    img = np.zeros((res, res, 4), np.float32)
    img[..., 3] = 1.0
    img[..., :3] = 0.08
    for ob in objs:
        me = ob.data
        reg = np.zeros(len(me.polygons), np.float32)
        me.attributes["region"].data.foreach_get("value", reg)
        uvd = np.zeros(len(me.loops) * 2, np.float32)
        me.uv_layers.active.data.foreach_get("uv", uvd)
        uvd = uvd.reshape(-1, 2)
        for p in me.polygons:
            pts = uvd[p.loop_start:p.loop_start + p.loop_total]
            col = pal.get(int(reg[p.index]), np.ones(3))
            for i in range(len(pts)):
                a, b = pts[i], pts[(i + 1) % len(pts)]
                n = int(max(abs(b - a).max() * res * 1.5, 2))
                t = np.linspace(0, 1, n)[:, None]
                q = np.clip(((a + (b - a) * t) * res).astype(int), 0, res - 1)
                img[q[:, 1], q[:, 0], :3] = col
    return img


def overlap_faces(objs):
    """faces whose UVs overlap another face (Blender's own test), per object"""
    out = {}
    for ob in objs:
        _edit(ob)
        ts = bpy.context.scene.tool_settings
        ts.use_uv_select_sync = False
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.select_all(action="DESELECT")
        bpy.ops.uv.select_overlap(extend=False)
        bm = bmesh.from_edit_mesh(ob.data)
        uv = bm.loops.layers.uv.active
        n = sum(1 for f in bm.faces if all(l.uv_select_vert for l in f.loops)) if hasattr(bm.faces[0].loops[0], "uv_select_vert") else sum(1 for f in bm.faces if all(l[uv].select for l in f.loops))
        out[ob.name] = n
        _object_mode()
    return out


def region_boxes(objs):
    inv = {v: k for k, v in REGIONS.items()}
    box = {}
    for ob in objs:
        me = ob.data
        reg = np.zeros(len(me.polygons), np.float32)
        me.attributes["region"].data.foreach_get("value", reg)
        uvd = np.zeros(len(me.loops) * 2, np.float32)
        me.uv_layers.active.data.foreach_get("uv", uvd)
        uvd = uvd.reshape(-1, 2)
        li = np.zeros(len(me.loops), np.int32)
        for p in me.polygons:
            li[p.loop_start:p.loop_start + p.loop_total] = int(reg[p.index])
        for r in np.unique(li):
            q = uvd[li == r]
            box[inv.get(int(r), "?")] = [round(float(x), 2) for x in (*q.min(0), *q.max(0))]
    return box


def run(objs_by_name, joints, trousers_ob, body_ob=None):
    """unwrap + pack both sets; returns a report dict"""
    ctx = {"joints": joints, "arm": {sx: arm_frame(joints, sx) for sx in (1, -1)}}
    # the crotch: lowest point of the trousers' centre line above the knees (between the legs nothing is
    # on the centre line, so the lowest centre-line point is the crotch seam)
    tv = [trousers_ob.matrix_world @ v.co for v in trousers_ob.data.vertices]
    low = [p.z for p in tv if abs(p.x) < 0.004 and p.z > joints["knee"].z + 0.1]
    ctx["z_crotch"] = min(low) + 0.01 if low else 0.85
    rep = {"objects": {}}
    for name in SKIN_SET + CLOTH_SET:
        ob = objs_by_name[name]
        r = unwrap_object(ob, ctx)
        r["islands"] = bias_islands(ob)
        rep["objects"][name] = r
    arm_up = {sx: -ctx["arm"][sx][1] for sx in (1, -1)}        # toward the shoulder

    def up_of(r, p):
        if r in ("sleeve_L", "cuff_L"):
            return arm_up[1]
        if r in ("sleeve_R", "cuff_R"):
            return arm_up[-1]
        return Vector((0, 0, 1))
    for name in CLOTH_SET:
        orient_islands(objs_by_name[name], up_of)
    for key, names in (("skin", SKIN_SET), ("cloth", CLOTH_SET)):
        objs = [objs_by_name[n] for n in names]
        pack(objs, rotate=(key == "skin"))
        dens, cover = density_report(objs)
        rep[key] = {"px_per_cm": dens, "uv_cover": cover, "overlap_faces": overlap_faces(objs),
                    "boxes": region_boxes(objs)}
    rep["z_crotch"] = round(ctx["z_crotch"], 3)
    return rep
