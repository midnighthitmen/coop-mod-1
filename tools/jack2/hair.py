"""Jack v2 hair (stage 5): short 1960 "Ivy League" cut - short tapered back and sides, longer top combed back and
over from a side part on his LEFT, a little lift at the front, pomade sheen; plus thick dark brows.

Method (handbook 02 section 6, 03 section 5.1): three layers, all generated from rules (nothing copied):
  1. paint  - a thin decal shell on the head (0.25 mm) carrying the hair colour where hair grows (soft, slightly
              irregular hairline) and the brows; alpha per vertex. This is the source for the stage-6 skin bake and
              stops light scalp showing between cards.
  2. helmet - the scalp pushed out by a designed thickness field (3-4 mm sides, ~8.5 mm top, front lift, a groove
              at the part, long fade at the nape); dark, alpha fading out at the hairline.
  3. cards  - strips traced along a comb-direction field over the helmet (base / medium / breakup / hairline fuzz
              layers), textured from our own strand atlas drawn here in numpy (clumped pomade strands, darker roots).

Frame: metres, facing -Y, his left = +X (same as the body).
"""
import math
import os

import bmesh
import bpy
import numpy as np
from mathutils import Vector, noise
from mathutils.bvhtree import BVHTree

import clothes as CL

smoothstep, bump = CL.smoothstep, CL.bump

HAIR = {
    "part_x": 0.031,                       # side part on his left, roughly above the outer iris
    "colour": (0.030, 0.017, 0.010),       # linear; sRGB ~ (48, 36, 26): dark brown, not black
    "atlas": 1024,
    "top_t": 0.0085,                       # helmet thickness on top
    "side_t": (0.0022, 0.0034),            # sides: low .. high
    "lift": 0.0095,                        # front lift (pomp) behind the hairline
}
O = Vector((0.0, 0.012, 1.78))             # head centre for the azimuth (ear canals are at y 0.015)

# hairline height (m) against azimuth (deg; 0 = front centre, 90 = over the ear, 180 = nape), both sides alike.
# front 6 cm above the brow line, slight temple recession, temple corner, short sideburn to mid-ear, arcs ~1 cm
# over the ear, tapered nape.
HL = np.array([(0, 1.828), (20, 1.830), (32, 1.834), (42, 1.822), (52, 1.806), (62, 1.797), (68, 1.786),
               (72, 1.762), (76, 1.745), (80, 1.748), (83, 1.792), (100, 1.794), (114, 1.786), (124, 1.764),
               (135, 1.734), (145, 1.703), (155, 1.692), (180, 1.688)])


def azimuth(p):
    return math.degrees(math.atan2(abs(p.x), -(p.y - O.y)))


def hairline(p):
    return float(np.interp(azimuth(p), HL[:, 0], HL[:, 1])) + 0.0016 * noise.noise(p * 300.0)


def scalp_mask(p, ear_bvh, soft=(0.002, 0.003)):
    """0..1: where hair grows (soft hairline, nothing within ~1 cm of the ears)"""
    hl = hairline(p)
    m = smoothstep(hl - soft[0], hl + soft[1], p.z)
    if m > 0 and ear_bvh is not None:
        loc, _, _, d = ear_bvh.find_nearest(p, 0.012)
        if loc is not None:
            m *= smoothstep(0.004, 0.010, d)
    return m, hl


def brow_mask(p, eye):
    """thick, fairly straight dark brows: full at the head, a soft arch at 2/3, thinning tail"""
    if p.y > -0.035:
        return 0.0
    u = (abs(p.x) - 0.010) / 0.052                  # 0 = inner end (1 cm off the midline), 1 = tail
    if u < -0.2 or u > 1.2:
        return 0.0
    uc = min(max(u, 0.0), 1.0)
    zc = eye.z + 0.0165 + 0.0085 * math.sin(0.5 * math.pi * min(uc / 0.68, 1.0)) - 0.006 * smoothstep(0.68, 1.0, uc)
    h = 0.0050 - 0.0010 * uc - 0.0018 * smoothstep(0.6, 1.0, uc)
    v = smoothstep(h + 0.0012, h - 0.0012, abs(p.z - zc))
    v *= smoothstep(-0.08, 0.04, u) * smoothstep(1.06, 0.93, u)
    v *= 0.78 + 0.22 * uc
    v *= 0.82 + 0.18 * noise.noise(Vector((p.x * 900.0, p.y * 60.0, p.z * 250.0)))   # stroke breakup
    return max(0.0, min(1.0, v))


def thickness(p, hl):
    """designed helmet thickness (m) over the scalp"""
    hs = HAIR
    above = p.z - hl
    back = smoothstep(110, 150, azimuth(p))
    fade = smoothstep(0.0, 0.010 + 0.025 * back, above)          # short back and sides: long taper at the nape
    w_top = smoothstep(1.822, 1.848, p.z)
    t = hs["side_t"][0] + (hs["side_t"][1] - hs["side_t"][0]) * smoothstep(1.74, 1.82, p.z)
    t += (hs["top_t"] - t) * w_top
    right = 1.0 - 0.6 * smoothstep(hs["part_x"] - 0.004, hs["part_x"] + 0.004, p.x)
    t += hs["lift"] * right * w_top * bump(p.y, -0.056, 0.020)  # the front lifts, more on the big side of the part
    pd, pw = part_fields(p)
    pg = bump(pd, 0.0, 0.0035) * pw
    t *= 1.0 - 0.85 * pg                                          # groove along the part
    return max(0.0006, t * fade)


def flow(p, n):
    """comb direction (unit, tangent): top combed back and over to his right from the part, the small side to his
    left; front rises first; sides back and down; back down and slightly in toward the nape"""
    px = HAIR["part_x"]
    w_top = smoothstep(1.824, 1.850, p.z) * (1.0 - smoothstep(0.35, 0.75, n.y))
    if p.x < px:
        vt = Vector((-0.5, 1.0, 0.05))
    else:
        vt = Vector((0.9, 0.55, -0.1))
    vt = vt + Vector((0.0, 0.0, 1.5)) * smoothstep(0.3, 0.8, -n.y)
    w_back = smoothstep(0.15, 0.6, n.y)
    sgn = 1.0 if p.x >= 0 else -1.0
    vl = Vector((0.0, 0.6, -1.0)).lerp(Vector((-0.18 * sgn, 0.08, -1.0)), w_back)
    v = vl.lerp(vt, w_top)
    v = v - n * v.dot(n)
    if v.length < 1e-6:
        v = Vector((0.0, 0.0, -1.0)) - n * (-n.z)
    return v.normalized()


# ------------------------------------------------------------------------------------------- helpers
def eval_bm(ob, level=None):
    """the evaluated mesh in world space as a bmesh; level = subdivision level to evaluate at (default: as is)"""
    sub = next((m for m in ob.modifiers if m.type == "SUBSURF"), None)
    keep = sub.levels if sub else None
    if sub and level is not None:
        sub.levels = level
        bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    ev = ob.evaluated_get(dg)
    me = ev.to_mesh()
    bm = bmesh.new()
    bm.from_mesh(me)
    ev.to_mesh_clear()
    bm.transform(ob.matrix_world)
    bm.normal_update()
    if sub and level is not None:
        sub.levels = keep
        bpy.context.view_layer.update()
    return bm


def bvh_of(bm):
    return BVHTree.FromBMesh(bm)


def smooth_field(bm, vals, iters):
    nb = {v: [e.other_vert(v) for e in v.link_edges] for v in bm.verts}
    for _ in range(iters):
        vals = {v: 0.5 * vals[v] + 0.5 * sum(vals[n] for n in nb[v]) / max(len(nb[v]), 1) for v in bm.verts}
    return vals


def set_point_attr(ob, name, values):
    a = ob.data.attributes.new(name, "FLOAT", "POINT")
    a.data.foreach_set("value", np.asarray(values, dtype=np.float32))


def attr_material(name, col, rough, attr, alpha_scale=1.0, method="DITHERED"):
    m = CL.mat(name, col, rough)
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    at = nt.nodes.new("ShaderNodeAttribute")
    at.attribute_name = attr
    mul = nt.nodes.new("ShaderNodeMath")
    mul.operation = "MULTIPLY"
    mul.inputs[1].default_value = alpha_scale
    nt.links.new(at.outputs["Fac"], mul.inputs[0])
    nt.links.new(mul.outputs["Value"], b.inputs["Alpha"])
    m.surface_render_method = method
    m.use_backface_culling = False
    return m


# ------------------------------------------------------------------------------------------- the part line
def part_fields(p):
    """(signed distance across the part line in m, weight along it): the part runs from the front hairline back
    to just before the crown, with a slight wander so it is not ruler-straight"""
    d = p.x - HAIR["part_x"] - 0.0006 * math.sin(p.y * 170.0) - 0.0003 * math.sin(p.y * 410.0 + 1.3)
    w = smoothstep(0.042, 0.018, p.y) * smoothstep(1.80, 1.815, p.z)
    return d, w


def set_part_attrs(ob):
    vals = [part_fields(ob.matrix_world @ v.co) for v in ob.data.vertices]
    set_point_attr(ob, "partd", [a for a, _ in vals])
    set_point_attr(ob, "partw", [b for _, b in vals])


def apply_part(m, line_w, dark, dark_w=0.0035):
    """shader: open a thin line of scalp at the part (alpha) and darken the hair just beside it (root shadow).
    The distance is a linear field per vertex, so it interpolates exactly and the line stays sharp per pixel."""
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    ad = nt.nodes.new("ShaderNodeAttribute")
    ad.attribute_name = "partd"
    aw = nt.nodes.new("ShaderNodeAttribute")
    aw.attribute_name = "partw"

    def node(op, a=None, b_=None, c=None):
        n = nt.nodes.new("ShaderNodeMath")
        n.operation = op
        for i, x in enumerate((a, b_, c)):
            if x is None:
                continue
            if isinstance(x, (int, float)):
                n.inputs[i].default_value = x
            else:
                nt.links.new(x, n.inputs[i])
        return n.outputs["Value"]

    def gauss(width):
        q = node("DIVIDE", ad.outputs["Fac"], width)
        e = node("MULTIPLY", node("MULTIPLY", q, q), -0.5)
        return node("MULTIPLY", node("EXPONENT", e), aw.outputs["Fac"])

    keep = node("SUBTRACT", 1.0, gauss(line_w))                   # alpha *= 1 - line
    old = b.inputs["Alpha"].links[0].from_socket
    nt.links.new(node("MULTIPLY", old, keep), b.inputs["Alpha"])
    if dark <= 0.0:
        return
    dk = node("MULTIPLY_ADD", gauss(dark_w), -dark, 1.0)          # colour *= 1 - dark * band
    bc = b.inputs["Base Color"]
    mx = nt.nodes.new("ShaderNodeMix")
    mx.data_type = "RGBA"
    mx.blend_type = "MULTIPLY"
    mx.inputs["Factor"].default_value = 1.0
    if bc.links:
        nt.links.new(bc.links[0].from_socket, mx.inputs["A"])
    else:
        mx.inputs["A"].default_value = tuple(bc.default_value)
    cv = nt.nodes.new("ShaderNodeCombineColor")
    for k in ("Red", "Green", "Blue"):
        nt.links.new(dk, cv.inputs[k])
    nt.links.new(cv.outputs["Color"], mx.inputs["B"])
    nt.links.new(mx.outputs["Result"], bc)


# ------------------------------------------------------------------------------------------- 1. paint decal
def paint(head, ear_bvh, eye, coll, hs=HAIR):
    bm = eval_bm(head)
    val = {}
    for v in bm.verts:
        s, _ = scalp_mask(v.co, ear_bvh, soft=(0.004, 0.002))
        val[v] = max(s, brow_mask(v.co, eye))
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if max(val[v] for v in f.verts) < 0.01], context="FACES")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    for v in bm.verts:
        v.co = v.co + v.normal * 0.00025
    vals = [val[v] for v in bm.verts]
    m = attr_material("HairPaint", tuple(c * 1.1 for c in hs["colour"]), 0.6, "paint", 0.92, "BLENDED")
    apply_part(m, 0.0009, 0.0)
    ob = CL.bm_object(bm, "jack_hair_paint", coll, [m])
    set_point_attr(ob, "paint", vals)
    set_part_attrs(ob)
    return ob


# ------------------------------------------------------------------------------------------- 2. helmet
def helmet(head, ear_bvh, coll, hs=HAIR):
    """built on the level-1 head (game-weight: a few thousand triangles), kept 0.5 mm off the full head"""
    bm = eval_bm(head, level=1)
    info = {v: scalp_mask(v.co, ear_bvh) for v in bm.verts}
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if max(info[v][0] for v in f.verts) < 0.02], context="FACES")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    t = smooth_field(bm, {v: thickness(v.co, info[v][1]) for v in bm.verts}, 3)
    for v in bm.verts:
        v.co = v.co + v.normal * t[v]
    CL.taubin(bm, 3)
    CL.keep_gap(bm, CL.world_bvh([head]), 0.0005)
    bm.normal_update()
    fade = [smoothstep(0.15, 0.9, info[v][0]) for v in bm.verts]
    bvh = bvh_of(bm)
    # strand coordinates: position with the along-the-comb component squeezed out, so a noise read through it
    # streaks along the flow; and the comb direction itself for the stretched highlight
    dirs = [flow(v.co, v.normal) for v in bm.verts]
    streak = [v.co - d * (v.co.dot(d) * 0.94) for v, d in zip(bm.verts, dirs)]
    ob = CL.bm_object(bm, "jack_hair_helmet", coll, [helmet_material(hs)])
    set_point_attr(ob, "fade", fade)
    set_part_attrs(ob)
    for name, vals in (("streak", streak), ("comb", dirs)):
        a = ob.data.attributes.new(name, "FLOAT_VECTOR", "POINT")
        a.data.foreach_set("vector", np.array([tuple(x) for x in vals], dtype=np.float32).ravel())
    return ob, bvh


def helmet_material(hs=HAIR):
    """the helmet reads as packed hair: fine streaks along the comb direction (colour, roughness, bump) and an
    anisotropic highlight stretched across the strands"""
    m = attr_material("HairHelmet", hs["colour"], 0.62, "fade")
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    st = nt.nodes.new("ShaderNodeAttribute")
    st.attribute_name = "streak"
    nz = nt.nodes.new("ShaderNodeTexNoise")
    nz.inputs["Scale"].default_value = 1400.0          # ~0.7 mm strands (scene in metres)
    nz.inputs["Detail"].default_value = 3.0
    nz.inputs["Roughness"].default_value = 0.6
    nt.links.new(st.outputs["Vector"], nz.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeMapRange")
    ramp.inputs["From Min"].default_value = 0.3
    ramp.inputs["From Max"].default_value = 0.7
    ramp.inputs["To Min"].default_value = 0.55
    ramp.inputs["To Max"].default_value = 1.25
    nt.links.new(nz.outputs["Fac"], ramp.inputs["Value"])
    mul = nt.nodes.new("ShaderNodeMix")
    mul.data_type = "RGBA"
    mul.blend_type = "MULTIPLY"
    mul.inputs["Factor"].default_value = 1.0
    mul.inputs["A"].default_value = (*hs["colour"], 1)
    nt.links.new(ramp.outputs["Result"], mul.inputs["B"])
    nt.links.new(mul.outputs["Result"], b.inputs["Base Color"])
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.35
    bump.inputs["Distance"].default_value = 0.0003
    nt.links.new(nz.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], b.inputs["Normal"])
    cb = nt.nodes.new("ShaderNodeAttribute")
    cb.attribute_name = "comb"
    nt.links.new(cb.outputs["Vector"], b.inputs["Tangent"])
    b.inputs["Anisotropic"].default_value = 0.6
    b.inputs["Anisotropic Rotation"].default_value = 0.0   # tangent = strand direction
    b.inputs["Specular IOR Level"].default_value = 0.25
    b.inputs["Specular Tint"].default_value = (0.62, 0.48, 0.36, 1)
    apply_part(m, 0.0011, 0.45)
    return m


# ------------------------------------------------------------------------------------------- 3a. strand atlas
ATLAS_SLOTS = 8
# per slot: strands, thickness (px), length (0..1 of the strip); 0-2 dense base, 3-4 medium, 5-6 breakup, 7 fuzz
ATLAS_SPECS = [(170, 2.3, 0.92), (170, 2.3, 0.92), (150, 2.1, 0.9), (95, 1.7, 0.88), (95, 1.7, 0.88),
               (48, 1.3, 0.82), (30, 1.1, 0.78), (70, 1.0, 0.45)]
ATLAS_PULL = {"dense": (0.05, 0.30), "other": (0.25, 0.6)}


def make_atlas(path, hs=HAIR, seed=7):
    """our own hair-strip atlas: 8 vertical strips (v = root -> tip), clumped strands with darker roots"""
    rng = np.random.default_rng(seed)
    H = W = hs["atlas"]
    sw = W // ATLAS_SLOTS
    col = np.zeros((H, W, 3))
    A = np.zeros((H, W))
    base = np.array(hs["colour"])
    for k, (nstr, th0, len_) in enumerate(ATLAS_SPECS):
        lo, hi = k * sw, (k + 1) * sw
        nclump = 4 if k < 3 else (3 if k < 5 else 2)
        pull_rng = ATLAS_PULL["dense" if k < 3 else "other"]
        clumps = lo + sw * (0.2 + 0.6 * rng.random(nclump))
        for _ in range(nstr):
            x0 = lo + 3 + rng.random() * (sw - 6)
            c = clumps[np.argmin(np.abs(clumps - x0))]
            vr = rng.uniform(0.0, 0.06)
            if k < 7:
                vt = min(0.995, vr + len_ * rng.uniform(0.55, 1.0))
                pull = rng.uniform(*pull_rng)
            else:
                vt = vr + rng.uniform(0.3, 0.7)
                pull = 0.1
            wa, wf, wp = rng.uniform(0.3, 1.5), rng.uniform(1.5, 4.0), rng.uniform(0, 2 * math.pi)
            th = th0 * rng.uniform(0.7, 1.3)
            sc = base * rng.uniform(0.85, 1.15) * np.array([1.0, rng.uniform(0.95, 1.05), rng.uniform(0.9, 1.1)])
            r0, r1 = int(vr * H), int(vt * H)
            rows = np.arange(r0, r1)
            tt = np.clip((rows / H - vr) / (vt - vr), 0.0, 1.0)
            x = x0 + (c - x0) * pull * tt ** 1.6 + wa * np.sin(wf * tt * 2 * math.pi + wp)
            thick = th * (1.0 - 0.65 * tt ** 2)
            xi = np.floor(x).astype(int)
            shade = (0.55 + 0.45 * np.clip(tt / 0.35, 0, 1) ** 2) * (1.0 + 0.06 * tt)   # dark roots, warm tips
            for dx in range(-3, 4):
                cols = xi + dx
                a = np.clip(thick * 0.5 + 0.5 - np.abs(cols + 0.5 - x), 0, 1) * (1.0 - 0.55 * tt ** 2)
                ok = (cols >= lo) & (cols < hi) & (a > 0)
                rr, cc, aa = rows[ok], cols[ok], a[ok][:, None]
                col[rr, cc] = col[rr, cc] * (1 - aa) + (sc[None, :] * shade[ok][:, None]) * aa
                A[rr, cc] = A[rr, cc] + aa[:, 0] * (1 - A[rr, cc])
    # soft strip sides (cards must not show a hard long edge) and soft roots (except the fuzz strip)
    uu = (np.arange(W) % sw) / sw
    A *= (np.clip(uu / 0.12, 0, 1) * np.clip((1 - uu) / 0.12, 0, 1))[None, :] ** 0.8
    vv = np.arange(H) / H
    root = np.clip(vv / 0.07, 0, 1)[:, None] * np.ones((1, W))
    root[:, 7 * sw:] = 1.0
    A *= root
    # the colour accumulated pre-multiplied: un-premultiply, fill empty texels with the mean (no dark fringes)
    cov = A > 1e-4
    col[cov] /= np.maximum(A[cov], 1e-4)[:, None]
    col[~cov] = col[cov].mean(0)
    srgb = np.where(col <= 0.0031308, col * 12.92, 1.055 * np.power(np.clip(col, 0, None), 1 / 2.4) - 0.055)
    px = np.concatenate([np.clip(srgb, 0, 1), A[..., None]], axis=2).astype(np.float32)   # row 0 = v 0 (bottom)
    img = bpy.data.images.new("JackHairAtlas", W, H, alpha=True)
    img.pixels.foreach_set(px.ravel())
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    img.pack()
    img.alpha_mode = "STRAIGHT"
    return img, float(A.mean())


def card_material(img):
    m = bpy.data.materials.new("HairCards")
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = img
    nt.links.new(tex.outputs["Color"], b.inputs["Base Color"])
    nt.links.new(tex.outputs["Alpha"], b.inputs["Alpha"])
    b.inputs["Roughness"].default_value = 0.48           # pomade: a fairly tight highlight
    b.inputs["Specular IOR Level"].default_value = 0.28
    b.inputs["Specular Tint"].default_value = (0.62, 0.48, 0.36, 1)   # hair highlights take the hair's colour
    b.inputs["Anisotropic"].default_value = 0.6
    b.inputs["Anisotropic Rotation"].default_value = 0.25   # highlight across the strands (strands run along V)
    tg = nt.nodes.new("ShaderNodeTangent")
    tg.direction_type = "UV_MAP"
    tg.uv_map = "UVMap"
    nt.links.new(tg.outputs["Tangent"], b.inputs["Tangent"])
    m.surface_render_method = "DITHERED"
    m.use_backface_culling = False
    return m


# ------------------------------------------------------------------------------------------- 3b. cards
LAYERS = {
    # name: packing (along, across: share of the card's length / width), width (top, side, back), length ranges (top, front, side, back),
    #       offset above the helmet, rise toward the tip, atlas slots, where
    "base": dict(pack=(0.62, 0.55), w=(0.030, 0.022, 0.024),
                 L=((0.045, 0.065), (0.055, 0.070), (0.016, 0.026), (0.018, 0.030)),
                 off=0.0004, rise=(0.0022, 0.0006), slots=(0, 1, 2), where="all"),
    "medium": dict(pack=(0.8, 1.0), w=(0.015, 0.012, 0.013),
                   L=((0.040, 0.058), (0.050, 0.064), (0.014, 0.024), (0.016, 0.026)),
                   off=0.0012, rise=(0.0020, 0.0006), slots=(3, 4), where="all"),
    "breakup": dict(pack=(0.9, 1.8), w=(0.010, 0.009, 0.009),
                    L=((0.040, 0.060), (0.050, 0.065), (0.014, 0.020), (0.014, 0.020)),
                    off=0.0030, rise=(0.0020, 0.0008), slots=(5, 6), where="top"),
    "fuzz": dict(pack=(0.8, 0.9), w=(0.009, 0.008, 0.008),
                 L=((0.008, 0.014), (0.008, 0.014), (0.008, 0.012), (0.008, 0.012)),
                 off=0.0003, rise=(0.0004, 0.0003), slots=(7,), where="edge"),
}


def region(p, n):
    """0 top, 1 front (top, forward of the crown line), 2 side, 3 back"""
    if p.z > 1.835 and n.y < 0.5:
        return 1 if p.y < -0.045 else 0
    return 3 if n.y > 0.45 else 2


def trace(seed, L, hbvh, ear_bvh, mask_at, stop):
    """walk along the comb field over the helmet; returns [(point, normal, direction)]"""
    step = 0.002
    loc, nor, _, _ = hbvh.find_nearest(seed)
    pts = [(loc, nor)]
    walked = 0.0
    while walked < L:
        p, n = pts[-1]
        d = flow(p, n)
        q, nq, _, _ = hbvh.find_nearest(p + d * step)
        if q is None or (q - p).length < 1e-5:
            break
        if mask_at(q) < stop or nq.dot(n) < 0.6:
            break
        if ear_bvh is not None and ear_bvh.find_nearest(q, 0.006)[0] is not None:
            break
        walked += (q - p).length
        pts.append((q, nq))
    out = []
    for i, (p, n) in enumerate(pts):
        if i + 1 < len(pts):
            d = (pts[i + 1][0] - p).normalized()
        else:
            d = (p - pts[i - 1][0]).normalized() if i else flow(p, n)
        out.append((p, n, d))
    return out, walked


def cards(helm_ob, hbvh, hmask, ear_bvh, img, coll, rng_seed=11):
    rng = np.random.default_rng(rng_seed)
    hv = [(v.co.copy(), v.normal.copy()) for v in helm_ob.data.vertices]
    hm = list(hmask)

    def mask_at(q):
        return scalp_mask(q, None)[0]

    px = HAIR["part_x"]
    bm = bmesh.new()
    uvl = bm.loops.layers.uv.new("UVMap")
    stats = {}
    order = rng.permutation(len(hv))
    for lname, cfg in LAYERS.items():
        grid = {}
        cell = 0.012
        fa, fw = cfg["pack"]
        n_cards = 0
        for i in order:
            p, n = hv[i]
            m = hm[i]
            if cfg["where"] == "edge":
                if not (0.25 < m < 0.85):
                    continue
            elif m < 0.6:
                continue
            reg = region(p, n)
            pd, pw = part_fields(p)
            if reg <= 1 and abs(pd) < 0.0025 + 0.0015 * pw:
                continue
            if cfg["where"] == "top" and reg > 1:
                continue
            wi = 0 if reg <= 1 else (1 if reg == 2 else 2)
            width = cfg["w"][wi] * rng.uniform(0.85, 1.15)
            if reg <= 1:                                       # never straddle the part
                width = min(width, 2.0 * max(abs(pd) - 0.0015 * pw, 0.0) + 0.004)
            lo, hi = cfg["L"][reg]
            L = rng.uniform(lo, hi)
            d0 = flow(p, n)
            ctr = p + d0 * (0.5 * L)
            # flow-aligned packing: each card owns an ellipse (long along the comb direction, narrow across it), so
            # cards line up in overlapping rows - tips over the next roots, edges over the neighbours' edges
            key = tuple(int(math.floor(c / cell)) for c in ctr)
            ok = True
            for dx in range(-4, 5):
                for dy in range(-4, 5):
                    for dz in range(-4, 5):
                        for (cq, dq, Lq, Wq) in grid.get((key[0] + dx, key[1] + dy, key[2] + dz), ()):
                            dd = d0 + dq
                            dd = dd.normalized() if dd.length > 1e-6 else d0
                            dl = ctr - cq
                            al = dl.dot(dd)
                            cr = (dl - dd * al).length
                            if (al / (fa * 0.5 * (L + Lq))) ** 2 + (cr / (fw * 0.5 * (width + Wq))) ** 2 < 1.0:
                                ok = False
                                break
                        if not ok:
                            break
                    if not ok:
                        break
                if not ok:
                    break
            if not ok:
                continue
            grid.setdefault(key, []).append((ctr, d0, L, width))
            stop = 0.0 if lname == "fuzz" else 0.25
            path, walked = trace(p, L, hbvh, ear_bvh, mask_at, stop)
            if walked < 0.006 or len(path) < 3:
                continue
            # resample to ~8 mm segments
            nseg = max(2, int(round(walked / 0.010)))
            idx = np.linspace(0, len(path) - 1, nseg + 1)
            slot = cfg["slots"][int(rng.integers(len(cfg["slots"])))]
            u0 = slot / ATLAS_SLOTS
            du = 1.0 / ATLAS_SLOTS
            rise = cfg["rise"][0] if reg <= 1 else cfg["rise"][1]
            rows = []
            for k, f in enumerate(idx):
                a = path[int(math.floor(f))]
                b = path[min(int(math.floor(f)) + 1, len(path) - 1)]
                t = f - math.floor(f)
                c = a[0].lerp(b[0], t)
                nn = a[1].lerp(b[1], t).normalized()
                d = a[2].lerp(b[2], t).normalized()
                s = k / nseg
                off = cfg["off"] + rise * s - 0.0009 * (1 - s) ** 4           # root tucked into the helmet
                side = nn.cross(d).normalized() * (0.5 * width * (1.0 - 0.3 * s))
                ctr = c + nn * off
                vs = [bm.verts.new(ctr - side - nn * 0.0006), bm.verts.new(ctr + nn * 0.0004),
                      bm.verts.new(ctr + side - nn * 0.0006)]
                rows.append([(v, (u0 + du * (0.06 + 0.88 * j / 2), 0.01 + 0.98 * s)) for j, v in enumerate(vs)])
            for k in range(nseg):
                for j in range(2):
                    quad = [rows[k][j], rows[k][j + 1], rows[k + 1][j + 1], rows[k + 1][j]]
                    f = bm.faces.new([q[0] for q in quad])
                    for lp, q in zip(f.loops, quad):
                        lp[uvl].uv = q[1]
            n_cards += 1
        stats[lname] = n_cards
    bm.normal_update()
    ob = CL.bm_object(bm, "jack_hair_cards", coll, [card_material(img)])
    stats["tris"] = sum(len(p.vertices) - 2 for p in ob.data.polygons)
    return ob, stats


# ------------------------------------------------------------------------------------------- build
def build(coll, head, ears, lm, out_dir):
    """head: the head object; ears: ear objects; lm: head landmarks (world). Returns dict of objects + stats."""
    ear_bvh = CL.world_bvh(ears)
    pnt = paint(head, ear_bvh, lm["eye_L"], coll)
    helm, hbvh = helmet(head, ear_bvh, coll)
    img, cover = make_atlas(os.path.join(out_dir, "hair_atlas.png"))
    # helmet mask per mesh vertex (same order as the bmesh it came from)
    mvals = [scalp_mask(v.co, ear_bvh)[0] for v in helm.data.vertices]
    crd, stats = cards(helm, hbvh, mvals, ear_bvh, img, coll)
    for ob in (pnt, helm, crd):
        ob.parent = head.parent
        ob.matrix_parent_inverse = head.parent.matrix_world.inverted()
    stats["helmet_tris"] = sum(len(p.vertices) - 2 for p in helm.data.polygons)
    stats["atlas_coverage"] = round(cover, 3)
    return {"paint": pnt, "helmet": helm, "cards": crd, "stats": stats}
