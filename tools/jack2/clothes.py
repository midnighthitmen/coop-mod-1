"""Jack v2 clothes (stage 4): cream Aran roll-neck sweater, charcoal flat-front trousers, two-tone wingtips.

Method (docs/art/02_modelling_sculpting.md 5.1 #2 "shell from the body", plus 5.3 / 5.4):
- Sweater body + sleeves and the trousers are SHELLS cut from the smoothed body: the body's faces in the garment's
  region, pushed out by the garment's ease, smoothed (Taubin, so the anatomy melts into cloth without shrinking),
  kept a minimum gap off whatever is underneath, then shaped by garment rules: blousing above the hem band and the
  cuffs, straight trouser legs that hang from the knee/calf, a pressed front crease, and a fold layer (fold.py style
  "designed folds": a few big soft folds where tension and gravity put them, not a field of wrinkles).
- The ribbed bands (roll-neck, hem band, turned-back cuffs) are lofted from the shell's own edge loop along a
  profile (out, fold over, back) sampled against the surface underneath with rays, with real rib geometry.
- The shoes are hard-surface: a last lofted round the body's foot slices, a welted sole and a stacked heel; the
  two-tone pattern (dark wingtip cap + wings, heel counter, lace facing; pale vamp/quarters) is a material split.

Frame: metres, facing -Y, his left = +X, up = +Z, soles at z = 0 (stage 2/3 body).
"""
import math

import bmesh
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

import body as B
import proportions as P

S = P.STATURE
L = P.LENGTH

# ------------------------------------------------------------------------------------------- garment numbers
SWEATER = {
    "hem_z": 0.972,          # bottom of the ribbed hem band (top of the hips, covers the waistband)
    "band_h": 0.068,         # hem band depth
    "neck_cut_z": 1.596,     # body shell stops here round the neck; the roll-neck takes over
    "ease_torso": 0.017,     # loose, boxy
    "belly_flatten": 0.020,  # ease taken off over the stomach front (user: side view looked pot-bellied)
    "ease_arm": 0.013,
    "min_gap": 0.006,
    "collar_front_top": 1.616, "collar_back_top": 1.660, "collar_fold": 0.068,   # folded roll-neck 6-8 cm
    "cuff_fold_back": 0.045,  # cuff fold this far above the wrist joint (tattoo stays uncovered)
    "cuff_h": 0.068,          # turned-back cuff height
    "colour": (0.62, 0.55, 0.40),     # linear of ~#CFC3A6 light oatmeal
}
TROUSERS = {
    "waist_z": 1.128,        # 1950s high waist, at/above the navel
    "ease_hip": 0.009, "ease_thigh": 0.013,
    "hem_front_z": 0.074, "hem_back_z": 0.030,
    "min_gap": 0.004,
    "colour": (0.043, 0.046, 0.045),   # linear of ~#3A3C3B charcoal
}


# ------------------------------------------------------------------------------------------- helpers
def smoothstep(e0, e1, x):
    t = min(max((x - e0) / (e1 - e0), 0.0), 1.0)
    return t * t * (3 - 2 * t)


def bump(x, c, w):
    return math.exp(-0.5 * ((x - c) / w) ** 2)


def world_bvh(objs):
    dg = bpy.context.evaluated_depsgraph_get()
    verts, polys = [], []
    for ob in objs:
        ev = ob.evaluated_get(dg)
        me = ev.to_mesh()
        mw = ob.matrix_world
        off = len(verts)
        verts += [mw @ v.co for v in me.vertices]
        polys += [[off + i for i in p.vertices] for p in me.polygons]
        ev.to_mesh_clear()
    return BVHTree.FromPolygons(verts, polys)


def outer_radius(bvh, centre, direction, rmax, fallback):
    """distance from centre to the OUTERMOST surface along direction (ray cast inward from rmax)"""
    hit = bvh.ray_cast(centre + direction * rmax, -direction, rmax)
    if hit[0] is None:
        return fallback
    return rmax - hit[3]


def bm_object(bm, name, coll, mats=()):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for p in me.polygons:
        p.use_smooth = True
    for m in mats:
        me.materials.append(m)
    ob = bpy.data.objects.new(name, me)
    coll.objects.link(ob)
    return ob


def mat(name, col, rough, sheen=0.0, **kw):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*col, 1)
    b.inputs["Roughness"].default_value = rough
    if sheen:
        b.inputs["Sheen Weight"].default_value = sheen
        b.inputs["Sheen Roughness"].default_value = 0.5
    for k, v in kw.items():
        b.inputs[k].default_value = v
    return m


def shoe_material():
    """two-tone leather: the mesh attribute "dark" (signed distance, m) picks dark or pale with a crisp edge"""
    m = bpy.data.materials.get("Shoe") or bpy.data.materials.new("Shoe")
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.60, 0.58, 0.54, 1)
    b.inputs["Roughness"].default_value = 0.36
    b.inputs["Coat Weight"].default_value = 0.2
    at = nt.nodes.new("ShaderNodeAttribute")
    at.attribute_name = "dark"
    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["From Min"].default_value = -0.0004
    mr.inputs["From Max"].default_value = 0.0004
    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.inputs["A"].default_value = (0.60, 0.58, 0.54, 1)        # pale: off-white calf
    mix.inputs["B"].default_value = (0.018, 0.016, 0.015, 1)     # dark: near-black calf
    rough = nt.nodes.new("ShaderNodeMapRange")
    rough.inputs["To Min"].default_value = 0.38
    rough.inputs["To Max"].default_value = 0.30
    nt.links.new(at.outputs["Fac"], mr.inputs["Value"])
    nt.links.new(mr.outputs["Result"], mix.inputs["Factor"])
    nt.links.new(mix.outputs["Result"], b.inputs["Base Color"])
    nt.links.new(mr.outputs["Result"], rough.inputs["Value"])
    nt.links.new(rough.outputs["Result"], b.inputs["Roughness"])
    return m


def materials():
    return {
        "wool": mat("Wool", SWEATER["colour"], 0.92, sheen=0.6),
        "rib": mat("WoolRib", tuple(c * 0.93 for c in SWEATER["colour"]), 0.95, sheen=0.6),
        "slacks": mat("Slacks", TROUSERS["colour"], 0.72, sheen=0.25),
        "shoe": shoe_material(),
        "sole": mat("Sole", (0.035, 0.022, 0.014), 0.55),
        "lace": mat("Lace", (0.045, 0.040, 0.036), 0.55, sheen=0.5),
    }


def boundary_loops(bm):
    """ordered vertex loops of the open edges"""
    edges = [e for e in bm.edges if e.is_boundary]
    left = set(edges)
    loops = []
    while left:
        e = left.pop()
        loop = [e.verts[0], e.verts[1]]
        while True:
            v = loop[-1]
            nxt = [x for x in v.link_edges if x in left]
            if not nxt:
                break
            x = nxt[0]
            left.discard(x)
            w = x.other_vert(v)
            if w is loop[0]:
                break
            loop.append(w)
        loops.append(loop)
    return loops


def taubin(bm, iters, lam=0.5, mu=-0.53, pinned=frozenset(), weight=None):
    """volume-keeping smoothing; boundary verts and `pinned` stay put; weight(v) in 0..1 scales the move"""
    verts = [v for v in bm.verts if not v.is_boundary and v not in pinned]
    nbrs = {v: [e.other_vert(v) for e in v.link_edges] for v in verts}
    wts = {v: (weight(v) if weight else 1.0) for v in verts}
    for _ in range(iters):
        for f in (lam, mu):
            new = {}
            for v in verts:
                ns = nbrs[v]
                avg = sum((n.co for n in ns), Vector()) / len(ns)
                new[v] = v.co + (avg - v.co) * f * wts[v]
            for v, p in new.items():
                v.co = p


def keep_gap(bm, bvh, gap, skip=frozenset()):
    """push verts that are closer than `gap` to (or inside) the surface underneath back out along its normal"""
    n = 0
    for v in bm.verts:
        if v in skip:
            continue
        loc, nor, _, d = bvh.find_nearest(v.co)
        if loc is None:
            continue
        s = (v.co - loc).dot(nor)
        if s < gap:
            v.co = loc + nor * gap
            n += 1
    return n


# ------------------------------------------------------------------------------------------- ribbed bands
def resample_loop(loop, centre_fn, frame_fn, n):
    """the loop's points as (theta, radius, axial) round an axis, resampled at n even angles (theta 0 = frame u)"""
    pts = []
    for v in loop:
        p = v.co
        # axial coordinate first, then polar in the plane through the axis point at that coordinate
        a = frame_fn("axial", p)
        c = centre_fn(a)
        u, w = frame_fn("uw", a)
        q = p - c
        th = math.atan2(q.dot(w), q.dot(u))
        r = math.hypot(q.dot(u), q.dot(w))
        pts.append((th, r, a))
    pts.sort()
    th = np.array([p[0] for p in pts])
    r = np.array([p[1] for p in pts])
    a = np.array([p[2] for p in pts])
    th2 = np.concatenate([th - 2 * math.pi, th, th + 2 * math.pi])
    out = []
    for k in range(n):
        t = -math.pi + 2 * math.pi * k / n
        out.append((t, float(np.interp(t, th2, np.tile(r, 3))), float(np.interp(t, th2, np.tile(a, 3)))))
    return out


def loft_grid(bm, rows, cyclic=True):
    """rows[i][k]: profile point i at angle k -> quads"""
    vs = [[bm.verts.new(p) for p in row] for row in rows]
    n = len(rows[0])
    for i in range(len(vs) - 1):
        for k in range(n if cyclic else n - 1):
            j = (k + 1) % n
            bm.faces.new((vs[i][k], vs[i][j], vs[i + 1][j], vs[i + 1][k]))
    return vs


def band(bm, base, centre_fn, uw_fn, profile_fn, rib_rows, rib_amp, rib_period=4):
    """base: resampled loop [(theta, r, a)]; profile_fn(theta, r_base, a_base) -> [(r, a, ribbed?)] in profile
    order; every point is placed at (centre(a) + dir(theta) * r) and ribbed points get +-rib_amp radially."""
    n = len(base)
    prof = [profile_fn(th, r, a) for th, r, a in base]
    m = len(prof[0])
    rows = []
    for i in range(m):
        row = []
        for k, (th, _, _) in enumerate(base):
            r, a, rib = prof[k][i]
            u, w = uw_fn(a)
            d = u * math.cos(th) + w * math.sin(th)
            if rib:
                r += rib_amp * math.cos(2 * math.pi * k / rib_period)
            row.append(centre_fn(a) + d * r)
        rows.append(row)
    return loft_grid(bm, rows)


# ------------------------------------------------------------------------------------------- sweater
def arm_frame(side):
    sh, el, wr, d = B.arm_joints(side)
    return sh, d, (wr - sh).dot(d)


def sweater(body, under_objs, coll, mats, joints):
    """returns (shell object, bands object)"""
    sw = SWEATER
    arms = {s: arm_frame(s) for s in (1, -1)}
    t_fold = {s: arms[s][2] - sw["cuff_fold_back"] for s in arms}
    t_shell_end = {s: t_fold[s] - 0.030 for s in arms}
    shell_bottom = sw["hem_z"] + sw["band_h"] - 0.004

    def region(p):
        side = 1 if p.x >= 0 else -1
        sh, d, _ = arms[side]
        t = (p - sh).dot(d)
        if t > t_shell_end[side] and abs(p.x) > 0.25:
            return False
        if p.z < shell_bottom:
            return False
        if p.z > sw["neck_cut_z"] and abs(p.x) < 0.16:
            return False
        return True

    def arm_t(p):
        side = 1 if p.x >= 0 else -1
        sh, d, _ = arms[side]
        return side, (p - sh).dot(d), sh, d

    def on_arm(p):
        side, t, sh, d = arm_t(p)
        # past the armpit/shoulder seam: dropped shoulder seam sits a little outside the shoulder joint
        return t > 0.035 and abs(p.x) > 0.20

    bm = bmesh.new()
    bm.from_mesh(body.data)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if not region(f.calc_center_median())], context="FACES")
    bm.normal_update()
    # 1. ease along the body normal
    for v in bm.verts:
        p = v.co
        e = sw["ease_arm"] if on_arm(p) else sw["ease_torso"]
        if on_arm(p):
            side, t, sh, d = arm_t(p)
            # roomier upper sleeve (set-in sleeves of a bulky knit), a little looser over the forearm end
            e += 0.006 * (1 - smoothstep(0.08, 0.30, t)) + 0.004 * bump(t, t_fold[side] - 0.11, 0.05)
        else:
            # boxy body: more ease in the hollows (small of the back, under the chest) than over the shoulders
            e += 0.006 * smoothstep(1.45, 1.25, p.z)
            # flatter belly: less ease over the stomach front (the knit falls from the chest, it does not balloon)
            fr = max(0.0, -v.normal.y)
            e -= sw["belly_flatten"] * fr * fr * bump(p.z, 1.24, 0.12) * smoothstep(1.15, 1.22, p.z)
        v.co = p + v.normal * e
    # 2. melt the anatomy (pecs, shoulder blades, spine groove) into cloth
    taubin(bm, 60)
    bvh_under = world_bvh(under_objs)
    keep_gap(bm, bvh_under, sw["min_gap"])
    taubin(bm, 8)
    keep_gap(bm, bvh_under, sw["min_gap"])
    bm.normal_update()
    # 3. garment shaping + designed folds (offset along the shell normal)
    disp = {}
    for v in bm.verts:
        p = v.co
        dn = 0.0
        if on_arm(p):
            side, t, sh, d = arm_t(p)
            u, w = B.perp_frame(d)
            q = p - (sh + d * t)
            th = math.atan2(q.dot(w), q.dot(u))         # 0 = top of the arm, +-pi = underside, + = front
            # blousing above the cuff: the sleeve is longer than the arm and gathers over the cuff
            dn += 0.007 * bump(t, t_fold[side] - 0.085, 0.022)
            # gathers above the cuff: 4 soft rings that spiral slightly (spiral folds round a turning forearm)
            g = math.sin((t - t_fold[side]) / 0.024 * math.pi + th * 0.35)
            dn += 0.0042 * g * smoothstep(t_fold[side] - 0.20, t_fold[side] - 0.09, t) * (1 - smoothstep(t_fold[side] - 0.05, t_fold[side] - 0.03, t))
            # inside of the elbow: zigzag / half-lock folds (front side of the arm near the elbow)
            el_t = L["upper_arm"]
            front = max(0.0, math.cos(th - 1.4))
            dn += 0.0055 * front * math.sin((t - el_t) / 0.026 * math.pi + th * 0.6) * bump(t, el_t, 0.050)
            # underarm: the loose sleeve hangs a little under the raised upper arm, with two long pipe folds
            # running along the arm from the armpit (drop folds from the tension point)
            under = max(0.0, -math.cos(th)) ** 2
            dn += 0.006 * under * bump(t, 0.13, 0.07)
            dn += 0.0035 * under * math.cos((abs(th) - math.pi) * 4.0) * bump(t, 0.12, 0.06)
        else:
            side = 1 if p.x >= 0 else -1
            ang = math.atan2(p.x, -p.y)          # 0 = front centre
            # blousing over the hem band
            # (half as much at the front centre, so the stomach doesn't push out in side view)
            fblouse = 1.0 - 0.5 * max(0.0, math.cos(ang)) ** 2
            dn += 0.007 * fblouse * bump(p.z, shell_bottom + 0.040, 0.030) - 0.004 * bump(p.z, shell_bottom + 0.004, 0.010)
            # soft horizontal folds where the body blouses over the band (stronger at the sides and back)
            sideness = 0.55 + 0.45 * abs(math.sin(ang))
            dn += 0.0030 * sideness * math.sin((p.z - shell_bottom) / 0.030 * math.pi + 0.6 * math.sin(ang * 3)) * \
                bump(p.z, shell_bottom + 0.045, 0.030)
            # diagonal tension folds from the armpit toward the chest/back (arms down-ish A-pose: drape from the
            # shoulder points, diaper folds between the two armpits across the back)
            ax = abs(p.x)
            s_diag = (p.z - 1.38) + (ax - 0.17) * 0.9
            near_pit = bump(ax, 0.16, 0.035) * bump(p.z, 1.36, 0.06)
            dn += 0.0050 * near_pit * math.sin(s_diag / 0.034 * math.pi)
            back = max(0.0, -math.cos(ang))
            dn += 0.0040 * back * bump(p.z, 1.40, 0.05) * math.sin((p.z - 1.40 + (ax) * 0.35) / 0.045 * math.pi) * \
                bump(ax, 0.05, 0.09)
        disp[v] = dn
    for v, dn in disp.items():
        v.co = v.co + v.normal * dn
    keep_gap(bm, bvh_under, sw["min_gap"] * 0.6)
    loops = boundary_loops(bm)
    shell = bm_object(bm, "jack_sweater", coll, [mats["wool"]])
    sol = shell.modifiers.new("Thickness", "SOLIDIFY")
    sol.thickness = 0.004
    sol.offset = -1
    sol.use_even_offset = True
    sol.use_rim = True
    sub = shell.modifiers.new("Smooth", "SUBSURF")
    sub.levels = sub.render_levels = 1

    # ---- bands, lofted from the shell's edge loops
    bvh_shell = world_bvh([shell])
    bvh_neck = world_bvh(under_objs)
    bm2 = bmesh.new()
    bm_tmp = bmesh.new()
    bm_tmp.from_mesh(shell.data)
    loops = boundary_loops(bm_tmp)

    def loop_kind(loop):
        c = sum((v.co for v in loop), Vector()) / len(loop)
        if c.z > 1.55 and abs(c.x) < 0.1:
            return "collar"
        if c.z < 1.10 and abs(c.x) < 0.1:
            return "hem"
        return "cuffL" if c.x > 0 else "cuffR"

    up = Vector((0, 0, 1))
    neck_c = Vector((0, joints.get("neck_y", 0.011), 0))

    def vcentre(a, cy=0.0):
        return Vector((0, cy, a))

    def v_uw(a):
        return Vector((0, -1, 0)), Vector((1, 0, 0))   # theta 0 = front, + toward his left

    def v_frame(kind, p, cy=0.0):
        if kind == "axial":
            return p.z
        return v_uw(p.z)

    rib_mat = []
    for loop in loops:
        kind = loop_kind(loop)
        if kind == "collar":
            cfn = lambda a: vcentre(a, neck_c.y)
            base = resample_loop(loop, cfn, lambda k, p: p.z if k == "axial" else v_uw(p), 128)

            def prof(th, rb, ab):
                R = lambda a: outer_radius(bvh_neck, cfn(a), v_uw(a)[0] * math.cos(th) + v_uw(a)[1] * math.sin(th), 0.3, 0.06)
                Rs = lambda a: outer_radius(bvh_shell, cfn(a), v_uw(a)[0] * math.cos(th) + v_uw(a)[1] * math.sin(th), 0.4, 0.0)
                back = 0.5 * (1 - math.cos(th))
                top = sw["collar_front_top"] + (sw["collar_back_top"] - sw["collar_front_top"]) * back
                bot = top - sw["collar_fold"]
                pts = [(rb - 0.004, ab - 0.006, False)]
                a1 = ab + 0.012
                pts.append((R(a1) + 0.005, a1, False))
                for f in (0.3, 0.6, 0.85):
                    a = a1 + (top - 0.006 - a1) * f
                    pts.append((R(a) + 0.005, a, False))
                rt = R(top - 0.006) + 0.005
                pts += [(rt, top - 0.004, False), (rt + 0.0075, top + 0.0035, True), (rt + 0.015, top - 0.004, True)]
                for f in (0.18, 0.4, 0.62, 0.82, 1.0):
                    a = top - 0.008 - (top - 0.008 - bot) * f
                    slouch = 0.006 * f * f + 0.002 * back
                    r = max(R(a) + 0.020 + slouch, Rs(a) + 0.004)
                    pts.append((r, a, True))
                rr = pts[-1][0]
                pts += [(rr + 0.002, bot - 0.004, True), (rr - 0.003, bot - 0.006, False)]
                return pts
            band(bm2, base, cfn, v_uw, prof, None, 0.0011)
        elif kind == "hem":
            cfn = lambda a: vcentre(a, 0.0)
            base = resample_loop(loop, cfn, lambda k, p: p.z if k == "axial" else v_uw(p), 256)

            def prof(th, rb, ab):
                dirn = lambda a: v_uw(a)[0] * math.cos(th) + v_uw(a)[1] * math.sin(th)
                R = lambda a: outer_radius(bvh_neck, cfn(a), dirn(a), 0.4, 0.15)
                bot = sw["hem_z"]
                pts = [(rb - 0.006, ab + 0.008, False), (rb - 0.004, ab - 0.002, False)]
                top_b = ab - 0.006
                for f in (0.0, 0.25, 0.5, 0.75, 0.92):
                    a = top_b - (top_b - bot - 0.006) * f
                    # the band pulls in: from the shell's radius to just over the trousers
                    r = R(a) + 0.011 + 0.004 * (1 - f)
                    pts.append((r, a, True))
                rb2 = pts[-1][0]
                pts += [(rb2 - 0.001, bot + 0.001, True), (rb2 - 0.005, bot - 0.001, False), (rb2 - 0.009, bot + 0.004, False),
                        (R(bot + 0.03) + 0.003, bot + 0.03, False)]
                return pts
            band(bm2, base, cfn, v_uw, prof, None, 0.0012)
        else:
            side = 1 if kind == "cuffL" else -1
            sh, d, _ = arms[side]
            u0, w0 = B.perp_frame(d)
            cfn = lambda a, sh=sh, d=d: sh + d * a
            uwf = lambda a, u0=u0, w0=w0: (u0, w0)

            def fr(k, p, sh=sh, d=d, u0=u0, w0=w0):
                return (p - sh).dot(d) if k == "axial" else (u0, w0)
            base = resample_loop(loop, cfn, fr, 72)
            tf = t_fold[side]

            def prof(th, rb, ab, cfn=cfn, u0=u0, w0=w0, tf=tf):
                dirn = u0 * math.cos(th) + w0 * math.sin(th)
                R = lambda a: outer_radius(bvh_neck, cfn(a), dirn, 0.12, 0.035)
                Rs = lambda a: outer_radius(bvh_shell, cfn(a), dirn, 0.15, 0.0)
                pts = [(rb - 0.003, ab - 0.006, False)]
                for a in (ab + 0.008, ab + 0.018, tf - 0.012):
                    pts.append((R(a) + 0.004, a, False))
                rt = R(tf - 0.006) + 0.004
                pts += [(rt, tf - 0.002, False), (rt + 0.0065, tf + 0.0035, True), (rt + 0.013, tf - 0.002, True)]
                for f in (0.15, 0.4, 0.65, 0.88, 1.0):
                    a = tf - 0.006 - (sw["cuff_h"] - 0.006) * f
                    r = max(R(a) + 0.017 + 0.003 * f, Rs(a) + 0.0035)
                    pts.append((r, a, True))
                rr = pts[-1][0]
                a_end = tf - sw["cuff_h"]
                pts += [(rr + 0.0015, a_end - 0.003, True), (rr - 0.003, a_end - 0.004, False)]
                return pts
            band(bm2, base, cfn, uwf, prof, None, 0.0009)
    bm_tmp.free()
    bmesh.ops.recalc_face_normals(bm2, faces=bm2.faces)
    bands = bm_object(bm2, "jack_sweater_bands", coll, [mats["rib"]])
    sub = bands.modifiers.new("Smooth", "SUBSURF")
    sub.levels = sub.render_levels = 1
    return shell, bands


# ------------------------------------------------------------------------------------------- trousers
def leg_axis(side, z):
    hip = Vector((side * 0.092, 0.0, P.heights_m()["trochanter"]))
    knee = Vector((side * 0.098, 0.0, P.heights_m()["knee"]))
    ankle = Vector((side * 0.100, 0.0, 0.045 * S))
    if z >= knee.z:
        return hip.lerp(knee, min(1.0, (hip.z - z) / (hip.z - knee.z)))
    return knee.lerp(ankle, min(1.5, (knee.z - z) / (knee.z - ankle.z)))


def trousers(body, shoe_objs, coll, mats):
    tr = TROUSERS
    knee_z = P.heights_m()["knee"]
    cut_lo = 0.100

    def region(p):
        return cut_lo < p.z < tr["waist_z"] and not (abs(p.x) > 0.25 and p.z > 1.0)

    bm = bmesh.new()
    bm.from_mesh(body.data)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if not region(f.calc_center_median())], context="FACES")
    bm.normal_update()
    body_bvh = world_bvh([body])
    # 1. ease: fitted at the waist, roomy seat and thigh
    for v in bm.verts:
        p = v.co
        e = tr["ease_hip"] + (tr["ease_thigh"] - tr["ease_hip"]) * smoothstep(1.06, 0.90, p.z)
        v.co = p + v.normal * e
    taubin(bm, 20)
    keep_gap(bm, body_bvh, tr["min_gap"])
    # 2. straight legs: below the seat each leg hangs straight from its widest point (no calf/knee shape)
    nb = 48
    legs = {1: {}, -1: {}}
    for v in bm.verts:
        p = v.co
        if p.z > 0.86:
            continue
        side = 1 if p.x >= 0 else -1
        c = leg_axis(side, p.z)
        q = Vector((p.x - c.x, p.y - c.y))
        th = math.atan2(q.y, q.x * side)
        legs[side][v] = (c, th, q.length)
    for side, vs in legs.items():
        # per angle bin, walking down the leg: below the knee the cloth hangs straight from the widest point
        # above it (knee in front, calf behind), tapering ~8 % per metre; above the knee it follows the thigh
        rows = sorted(vs.items(), key=lambda kv: -kv[0].co.z)
        best = [(0.0, 1.0)] * nb
        for v, (c, th, r) in rows:
            b = int((th + math.pi) / (2 * math.pi) * nb) % nb
            z = v.co.z
            br, bz = best[b]
            hang = br * (1 - 0.08 * max(0.0, bz - z))
            straight = smoothstep(knee_z + 0.16, knee_z - 0.02, z)
            target = max(r, hang, 0.068 + 0.016 * smoothstep(0.25, 0.75, z))
            rn = r + (target - r) * max(straight, 0.35 * smoothstep(0.84, 0.70, z))
            # never a bell: front and sides are capped (the back may hang off the calf)
            back_dir = math.sin(th) > 0.35
            if not back_dir:
                rn = min(rn, max(r, 0.079 + 0.030 * smoothstep(knee_z, 0.80, z)))
            if rn >= hang and z < knee_z + 0.10:
                best[b] = (rn, z)
            dirv = Vector((math.cos(th) * side, math.sin(th), 0.0))
            p = Vector((c.x, c.y, z)) + dirv * rn
            if p.x * side < 0.004 and z < 0.84:            # the two legs never cross the middle
                p.x = 0.004 * side
            v.co = p
    taubin(bm, 6, weight=lambda v: 1.0 if v.co.z < 0.86 else 0.3)
    keep_gap(bm, body_bvh, tr["min_gap"])
    # 3. hem: extend each leg's bottom loop down onto the shoe, with the break resting on the instep
    shoe_bvh = world_bvh(shoe_objs)
    loops = boundary_loops(bm)
    for loop in loops:
        c0 = sum((v.co for v in loop), Vector()) / len(loop)
        if c0.z > 0.5:
            continue          # waist
        side = 1 if c0.x >= 0 else -1
        ax = leg_axis(side, 0.06)
        prev = loop
        steps = 4
        for si in range(1, steps + 1):
            f = si / steps
            ring = []
            for v in loop:
                q = Vector((v.co.x - ax.x, v.co.y - ax.y, 0))
                r0 = q.length
                dirv = q.normalized()
                front = max(0.0, -dirv.y)
                hz = tr["hem_back_z"] + (tr["hem_front_z"] - tr["hem_back_z"]) * (0.5 - 0.5 * dirv.y)
                z = v.co.z + (hz - v.co.z) * f
                rs = outer_radius(shoe_bvh, Vector((ax.x, ax.y, z)), dirv, 0.35, 0.0)
                r = max(r0 + 0.003 * f, min(rs + 0.004, r0 + 0.020))
                r += 0.004 * front * f
                ring.append(bm.verts.new(Vector((ax.x, ax.y, z)) + dirv * r))
            n = len(loop)
            for k in range(n):
                j = (k + 1) % n
                try:
                    bm.faces.new((prev[k], prev[j], ring[j], ring[k]))
                except ValueError:
                    pass
            prev = ring
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.normal_update()
    # 4. pressed front crease + folds: break above the shoe, a few soft knee/crotch folds
    disp = {}
    for v in bm.verts:
        p = v.co
        dn = 0.0
        if p.z < 0.88:
            side = 1 if p.x >= 0 else -1
            c = leg_axis(side, p.z)
            q = Vector((p.x - c.x, p.y - c.y)).normalized()
            front = -q.y
            ang = math.atan2(q.x * side, -q.y)            # 0 = front of the leg, + = outside
            # pressed crease down the front (and back) of each leg, fading out at the hem break
            crease = math.exp(-0.5 * (ang / 0.10) ** 2) + 0.6 * math.exp(-0.5 * ((abs(ang) - math.pi) / 0.12) ** 2)
            dn += 0.0035 * crease * smoothstep(0.08, 0.16, p.z) * (1 - smoothstep(0.80, 0.90, p.z))
            # break: the hem rests on the shoe and folds once across the front
            dn += 0.005 * max(0.0, front) * bump(p.z, 0.125, 0.018) - 0.002 * max(0.0, front) * bump(p.z, 0.100, 0.01)
            # back of the knee: a couple of soft horizontal folds (half-lock) and a little hollow
            back = max(0.0, -front)
            dn += 0.0022 * back * math.sin((p.z - knee_z) / 0.03 * math.pi) * bump(p.z, knee_z, 0.05)
            # crotch diaper folds: radiate from the crotch down the inner thigh
            inner = max(0.0, -math.sin(ang))
            dn += 0.0025 * inner * math.sin((p.z + 0.4 * abs(p.y)) / 0.035 * math.pi) * bump(p.z, 0.83, 0.05)
        disp[v] = dn
    for v, dn in disp.items():
        v.co = v.co + v.normal * dn
    ob = bm_object(bm, "jack_trousers", coll, [mats["slacks"]])
    sol = ob.modifiers.new("Thickness", "SOLIDIFY")
    sol.thickness = 0.002
    sol.offset = -1
    sol.use_even_offset = True
    sol.use_rim = True
    sub = ob.modifiers.new("Smooth", "SUBSURF")
    sub.levels = sub.render_levels = 1
    return ob


# ------------------------------------------------------------------------------------------- shoes
def foot_slices(body, side):
    a = np.array([tuple(v.co) for v in body.data.vertices])
    a = a[(a[:, 0] * side > 0.02) & (a[:, 2] < 0.13)]
    return a


def shoe(body, coll, mats, side):
    """one shoe: an upper lofted round the foot, a welted sole and a stacked heel"""
    a = foot_slices(body, 1)
    ymin, ymax = a[:, 1].min(), a[:, 1].max()
    toe_y = ymin - 0.016
    heel_y = ymax + 0.008
    TOE, HEEL = 0.068, 0.042          # lengths of the rounded toe box and heel counter (plan view half-ellipses)

    def body_slice(y):
        s = a[np.abs(a[:, 1] - min(max(y, ymin + 0.004), ymax - 0.004)) < 0.010]
        xc = 0.5 * (s[:, 0].min() + s[:, 0].max())
        hw = 0.5 * (s[:, 0].max() - s[:, 0].min()) + 0.007
        top = min(s[:, 2].max() + 0.007, 0.086)
        return [y, xc, hw, top]

    def ell(t):
        t = min(max(t, 0.0), 1.0)
        return math.sqrt(max(0.0, 1 - (1 - t) ** 2))
    st = []
    # heel: rounded counter, a little narrower than the foot at the very back
    ref = body_slice(heel_y - HEEL)
    for e in (0.0012, 0.005, 0.012, 0.022, 0.032):
        k = ell(e / HEEL)
        st.append([heel_y - e, ref[1], ref[2] * (0.25 + 0.75 * k) * k ** 0.15 * 0.97, 0.056 + 0.012 * k])
    for y in np.linspace(heel_y - HEEL, toe_y + TOE, 9):
        st.append(body_slice(float(y)))
    for q in st[5:8]:
        q[3] = min(q[3], 0.072 + 0.006 * (q is st[7]))      # opening/instep under the trouser hem
    # toe: rounded in plan, the toe box falls to a low rounded tip; a slight toe spring
    ref = st[-1]
    for sd in (0.052, 0.038, 0.026, 0.016, 0.009, 0.004, 0.001):
        k = ell(sd / TOE)
        st.append([toe_y + sd, ref[1] - 0.005 * (1 - k), ref[2] * (0.06 + 0.94 * k ** 1.1),
                   0.020 + (ref[3] - 0.020) * k ** 1.4])

    def zb(y):        # bottom of the upper: on the sole, raised over the heel block
        return 0.010 + 0.011 * smoothstep(-0.03, 0.0, y) + 0.006 * smoothstep(toe_y + 0.035, toe_y, y) ** 2

    n = 32
    bm = bmesh.new()
    rings = []
    for y, xc, hw, top in st:
        z0 = zb(y)
        zc = 0.5 * (top + z0)
        hh = 0.5 * (top - z0)
        ring = []
        for k in range(n):
            ph = 2 * math.pi * k / n
            c, s_ = math.cos(ph), math.sin(ph)
            ex = (2.0 + 0.3 * smoothstep(toe_y + 0.03, toe_y + 0.09, y)) if s_ > 0 else 7.0
            x = xc + hw * math.copysign(abs(c) ** (2.0 / ex), c)
            z = zc + hh * math.copysign(abs(s_) ** (2.0 / ex), s_)
            ring.append(bm.verts.new((x, y, z)))
        rings.append(ring)
    for i in range(len(rings) - 1):
        for k in range(n):
            j = (k + 1) % n
            bm.faces.new((rings[i][k], rings[i][j], rings[i + 1][j], rings[i + 1][k]))
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    upper = bm_object(bm, "jack_shoe_upper", coll, [mats["shoe"]])
    # smooth it for real (2 levels), then paint the two-tone split as a signed distance per vertex ("dark" > 0):
    # dark wingtip cap + wings, heel counter, lace facing; pale vamp/quarters. The shader thresholds it at 0, so
    # the colour lines are smooth curves whatever the mesh (and bake cleanly in stage 6).
    sub = upper.modifiers.new("Smooth", "SUBSURF")
    sub.levels = sub.render_levels = 2
    dg = bpy.context.evaluated_depsgraph_get()
    me2 = bpy.data.meshes.new_from_object(upper.evaluated_get(dg))
    upper.modifiers.remove(sub)
    old = upper.data
    upper.data = me2
    bpy.data.meshes.remove(old)
    ys_ = [-q[0] for q in st]
    order = np.argsort(ys_)
    ys_s = np.array(ys_)[order]
    tab = np.array(st)[order]
    vals = np.zeros(len(me2.vertices), dtype=np.float32)
    for v in me2.vertices:
        c = v.co
        s = c.y - toe_y                                  # 0 at the toe tip
        xc = float(np.interp(-c.y, ys_s, tab[:, 1]))
        hw = float(np.interp(-c.y, ys_s, tab[:, 2]))
        top = float(np.interp(-c.y, ys_s, tab[:, 3]))
        xr = (c.x - xc) / max(hw, 1e-4)
        # cap seam: W-shaped from above (a point back at the centre), then the wings sweep back low to the sole
        cap_line = 0.086 + 0.016 * max(0.0, 1 - abs(xr) / 0.5) ** 2 - 0.008 * min(1.0, abs(xr) / 0.8)
        wing_z = 0.012 + 0.036 * (1 - smoothstep(0.078, 0.185, s))
        g_cap = cap_line - s
        g_wing = min(wing_z - c.z, 0.185 - s)
        g_heel = c.y - (-0.022 + 0.70 * (c.z - 0.012))
        g_lace = min(c.y + 0.140, -0.042 - c.y, (0.22 - abs(xr)) * hw, c.z - (top - 0.016))
        vals[v.index] = max(g_cap, g_wing, g_heel, g_lace)
    attr = me2.attributes.new("dark", "FLOAT", "POINT")
    attr.data.foreach_set("value", vals)
    for f in me2.polygons:
        f.use_smooth = True
    # laces: five flat waxed-cotton bars across the facing, sitting on the upper
    ubvh = world_bvh([upper])
    bm = bmesh.new()
    for i in range(5):
        y = -0.132 + i * 0.020
        xc = float(np.interp(-y, ys_s, tab[:, 1]))
        hit = ubvh.ray_cast(Vector((xc, y, 0.3)), Vector((0, 0, -1)), 1.0)
        if hit[0] is None:
            continue
        zt = hit[0].z
        half = 0.013 - 0.001 * i
        g = bmesh.ops.create_cube(bm, size=1.0)
        for v in g["verts"]:
            v.co = Vector((xc + v.co.x * half * 2, y + v.co.y * 0.0045, zt + 0.0008 + v.co.z * 0.0024))
            v.co.z -= 0.0035 * (v.co.x - xc) ** 2 / half ** 2      # follows the curve of the instep
    laces = bm_object(bm, "jack_shoe_laces", coll, [mats["lace"]])
    lb = laces.modifiers.new("Bevel", "BEVEL")
    lb.width = 0.0009
    lb.segments = 2
    # sole: outline of the upper's footprint + 4 mm welt, 11 mm thick; stacked heel under the back
    bm = bmesh.new()
    outline_l, outline_r = [], []
    for y, xc, hw, top in st:
        w = hw + 0.004 if y not in (st[0][0], st[-1][0]) else hw * 0.9 + 0.003
        outline_l.append((xc + w, y))
        outline_r.append((xc - w, y))
    outline = outline_l + list(reversed(outline_r))

    def slab(pts, z0, z1, bm):
        lo = [bm.verts.new((x, y, z0)) for x, y in pts]
        hi = [bm.verts.new((x, y, z1)) for x, y in pts]
        n_ = len(pts)
        bm.faces.new(list(reversed(lo)))
        bm.faces.new(hi)
        for k in range(n_):
            j = (k + 1) % n_
            bm.faces.new((lo[k], lo[j], hi[j], hi[k]))
    slab(outline, 0.0, 0.011, bm)
    heel = [(x, y) for x, y in outline if y > -0.035]
    hx = [p for p in outline_l if p[1] > -0.035]
    hr = [p for p in outline_r if p[1] > -0.035]
    heel = [(x - 0.002, y) for x, y in hx] + [(x + 0.002, y) for x, y in reversed(hr)]
    slab([(x, y + (0.0 if y > -0.03 else 0.0)) for x, y in heel], 0.011, 0.023, bm)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    sole = bm_object(bm, "jack_shoe_sole", coll, [mats["sole"]])
    bev = sole.modifiers.new("Bevel", "BEVEL")
    bev.width = 0.0015
    bev.segments = 2
    objs = [upper, sole, laces]
    if side < 0:
        for ob in objs:
            ob.data.transform(__import__("mathutils").Matrix.Scale(-1, 4, (1, 0, 0)))
            bmf = bmesh.new()
            bmf.from_mesh(ob.data)
            bmesh.ops.reverse_faces(bmf, faces=bmf.faces)
            bmf.to_mesh(ob.data)
            bmf.free()
            ob.name = ob.name + "_R"
    else:
        for ob in objs:
            ob.name = ob.name + "_L"
    return objs


def build(coll, body, head_objs, joints):
    """all clothes; returns dict of objects"""
    mats = materials()
    shoes = shoe(body, coll, mats, 1) + shoe(body, coll, mats, -1)
    bpy.context.view_layer.update()
    tr = trousers(body, shoes, coll, mats)
    bpy.context.view_layer.update()
    sw, bands = sweater(body, [body, tr] + list(head_objs), coll, mats, joints)
    return {"sweater": sw, "sweater_bands": bands, "trousers": tr, "shoes": shoes, "materials": mats}
