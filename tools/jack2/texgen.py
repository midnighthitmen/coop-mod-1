"""Jack v2 textures from rules (stage 6b): skin and cloth colour, roughness and height, computed per texel in numpy
from the baked authoring maps (world position, world normal, AO, cavity, region id, hair paint, shoe two-tone).

Everything is decided in 3D (landmark distances, garment coordinates, 3D noise), so it is continuous across UV
seams and does not depend on how islands are rotated (03_texturing_shading.md 3.9 and 4). All colours linear.
Nothing here is copied from any official texture: values come from the handbook ranges and the reference notes
(jack_reference.md), the patterns (Aran cables, chain links, brogue holes) are our own designs.
"""
import math

import numpy as np

import texlib as T

R = {"head": 1, "ear": 2, "body_hidden": 3, "hand_back_L": 4, "hand_palm_L": 5, "hand_back_R": 6, "hand_palm_R": 7,
     "face": 8,
     "sw_front": 10, "sw_back": 11, "sleeve_L": 12, "sleeve_R": 13, "collar": 14, "hem": 15, "cuff_L": 16,
     "cuff_R": 17, "trousers_L": 20, "trousers_R": 21, "shoe_L": 30, "shoe_R": 31, "shoe_bottom": 32, "sole": 33,
     "lace": 34}

SKIN = {
    "base": (206, 156, 130),          # sRGB, light warm skin (handbook 3.2: 195-215, 145-165, 120-140)
    "forehead": (210, 166, 134),      # upper third: a touch yellower
    "ruddy": (196, 116, 100),         # middle third: blood
    "beard": (106, 116, 122),         # clean-shaven dark beard shadow, cool grey-green-blue
    "socket": (150, 110, 116),        # thin skin over veins under / around the eyes
    "lips": (176, 104, 98),           # desaturated rose
    "palm": (214, 168, 140),
    "ink": (40, 74, 68),              # aged blue-green / teal India ink
    "hair": (0.030, 0.017, 0.010),    # linear, = hair.HAIR colour
}


def lerp(a, b, t):
    """a + (b - a) t; a per-texel weight t (N,) blends colours (3,) or (N, 3) per texel"""
    a = np.asarray(a, np.float32)
    b = np.asarray(b, np.float32)
    t = np.asarray(t, np.float32)
    if t.ndim >= 1 and (a.shape[-1:] == (3,) or b.shape[-1:] == (3,)) and t.shape[-1:] != (3,):
        t = t[..., None]
    return a + (b - a) * t


def mixc(col, rgb, t):
    return lerp(col, np.broadcast_to(T.rgb8(*rgb), col.shape), t)


# ------------------------------------------------------------------------------------------- skin
def part_line(pos, part_x=0.031):
    """the same part line as hair.part_fields (skin shows through along it)"""
    x, y, z = pos[:, 0], pos[:, 1], pos[:, 2]
    d = x - part_x - 0.0006 * np.sin(y * 170.0) - 0.0003 * np.sin(y * 410.0 + 1.3)
    w = T.sstep(0.042, 0.018, y) * T.sstep(1.80, 1.815, z)
    return np.exp(-0.5 * (d / 0.0009) ** 2) * w


def chain_tattoo(pos, wrist, d, up, centre_back=0.028, seed=3):
    """ink density 0..1 of our chain band around the wrist (axis d through `wrist`, band centred `centre_back`
    metres up the forearm). Design: alternating face-on links (rounded-rectangle outline, 13 x 7.5 mm, 1.9 mm
    line) and edge-on links (a 13 x 2.4 mm bar), overlapping 3 mm so they interlock, with a little sag and
    per-link wobble so it is hand-done rather than machine-perfect."""
    w = np.cross(d, up)
    c = wrist - d * centre_back
    rel = pos - c
    s = rel @ d                                            # along the arm (+ toward the hand)
    th = np.arctan2(rel @ w, rel @ up)                     # around the arm, 0 on the back of the wrist
    r = np.linalg.norm(rel - s[:, None] * d, axis=1)
    r_mean = float(np.median(r[np.abs(s) < 0.01])) if np.any(np.abs(s) < 0.01) else 0.028
    pitch = 0.0115                                          # link length 14 mm minus 2.5 mm overlap
    n = max(8, int(round(2 * math.pi * r_mean / pitch)) // 2 * 2)
    a = (th / (2 * math.pi) + 0.5) * n                      # 0..n around
    rng = np.random.default_rng(seed)
    jit = rng.normal(0, 0.0006, n + 1)
    tilt = rng.normal(0, 0.06, n + 1)
    s = s + 0.0012 * np.sin(th + 0.7) + 0.0006 * np.sin(2 * th + 2.1)   # slight spiral / sag
    ink = np.zeros(len(pos), np.float32)
    for k in range(n):                                       # each link evaluated in its own frame
        x = (((a - (k + 0.5)) + n / 2) % n - n / 2) * (2 * math.pi * r_mean / n)    # arc metres from link centre
        y = s - jit[k] + tilt[k] * x
        near = np.abs(x) < 0.009
        if not np.any(near):
            continue
        hl = 0.0070
        if k % 2 == 0:                                       # face-on: rounded-rectangle outline
            hw = 0.0040
            qx = np.maximum(np.abs(x) - (hl - hw), 0)
            dd = np.sqrt(qx * qx + y * y) - hw
            m = 0.0011 - np.abs(dd + 0.0011)                # 2.2 mm line just inside the outline
        else:                                                # edge-on: a bar
            hw = 0.0015
            qx = np.maximum(np.abs(x) - (hl - hw), 0)
            m = -(np.sqrt(qx * qx + y * y) - hw)
        v = T.smooth01(m / 0.0006 + 0.5)                     # soft ink edge ~0.6 mm
        ink = np.maximum(ink, np.where(near, v, 0))
    # ink is not perfectly even: faded patches and a fine grain
    fade = 0.80 + 0.20 * T.fbm3(pos, 0.006, 3, seed=seed + 11)
    return np.clip(ink * fade, 0, 1)


def nails(pos, nrm, tips):
    """per texel: nail mask, free-edge mask, lunula mask, cuticle mask, groove (for the height), from the
    fingertip frames found on the mesh (tip point T, finger direction D, nail normal Nn)"""
    nail = np.zeros(len(pos), np.float32)
    free = np.zeros_like(nail)
    lun = np.zeros_like(nail)
    cut = np.zeros_like(nail)
    groove = np.zeros_like(nail)
    for t in tips:
        Tp, D, Nn = (np.asarray(t[k], np.float32) for k in ("tip", "D", "N"))
        L = np.cross(D, Nn)
        rel = pos - Tp
        s = rel @ D
        l = rel @ L
        hgt = rel @ Nn
        near = (np.abs(l) < 0.012) & (s > -0.02) & (s < 0.004) & (hgt > -0.004)
        if not np.any(near):
            continue
        hw = 0.0068 if t.get("thumb") else 0.0056
        facing = T.sstep(0.25, 0.55, nrm @ Nn)
        sc = -0.0125 - (0.0015 if t.get("thumb") else 0.0) + 0.0035 * (l / hw) ** 2   # rounded cuticle
        m = T.sstep(sc - 0.0004, sc + 0.0004, s) * T.sstep(hw, hw - 0.0009, np.abs(l)) * T.sstep(0.0012, 0.0002, s)
        m = m * facing * near
        nail = np.maximum(nail, m)
        free = np.maximum(free, m * T.sstep(-0.0032, -0.0022, s))
        lun = np.maximum(lun, m * T.sstep(sc + 0.0035, sc + 0.0022, s) * T.sstep(0.65 * hw, 0.45 * hw, np.abs(l)))
        cut = np.maximum(cut, facing * near * np.exp(-0.5 * ((s - sc + 0.0007) / 0.0006) ** 2)
                         * T.sstep(hw + 0.001, hw - 0.001, np.abs(l)))
        edge = np.exp(-0.5 * ((np.abs(l) - hw) / 0.00045) ** 2) * T.sstep(sc - 0.001, sc + 0.002, s) * \
            T.sstep(0.002, -0.001, s) + np.exp(-0.5 * ((s - sc) / 0.00045) ** 2) * (np.abs(l) < hw)
        groove = np.maximum(groove, edge * facing * near)
    return nail, free, lun, cut, groove


def finger_creases(pos, nrm, tips, up):
    """skin height detail on the fingers: 2-3 fine creases over each finger joint on the back, one deeper
    line on the palm side"""
    h = np.zeros(len(pos), np.float32)
    for t in tips:
        Tp, D, Nn = (np.asarray(t[k], np.float32) for k in ("tip", "D", "N"))
        rel = pos - Tp
        s = rel @ D
        lat = np.linalg.norm(rel - np.outer(s, D), axis=1)
        on = (lat < 0.012) & (s < 0.0) & (s > -0.100)
        if not np.any(on):
            continue
        dors = T.sstep(-0.1, 0.4, nrm @ Nn)
        joints = (-0.025, -0.052) if not t.get("thumb") else (-0.030,)
        if not t.get("thumb"):                   # loose wrinkles over the big knuckle (back only)
            kw = np.exp(-0.5 * ((s + 0.086) / 0.005) ** 2) * T.sstep(0.009, 0.005, lat)
            h -= on * dors * 0.18 * kw * (0.5 + 0.5 * np.cos(2 * math.pi * s / 0.0024)) ** 3
        for j in joints:
            for k in (-1, 0, 1):
                h -= on * dors * 0.35 * np.exp(-0.5 * ((s - j - k * 0.0013) / 0.00028) ** 2)
            h -= on * (1 - dors) * 0.6 * np.exp(-0.5 * ((s - j + 0.002) / 0.0004) ** 2)
    return h


def skin(pos, nrm, ao, cav, reg, paint, lm, arms, tips=(), thk=None):
    """returns colour (N,3) linear, roughness (N,), detail mask (N,), tattoo (N,), height (N, 0.5 = flat),
    translucency (N,)"""
    N = len(pos)
    col = np.broadcast_to(T.rgb8(*SKIN["base"]), (N, 3)).copy()
    rough = np.full(N, 0.52, np.float32)
    head = (reg == R["head"]) | (reg == R["ear"]) | (reg == R["face"])
    hand = (reg >= 4) & (reg <= 7)
    x, y, z = pos[:, 0], pos[:, 1], pos[:, 2]
    ax = np.abs(x)
    eye = np.array(lm["eye_L"], np.float32)
    mouth_z = lm["mouth_L"][2]
    chin = np.array(lm["chin"], np.float32)
    nose = np.array(lm["nose_tip"], np.float32)
    front = T.sstep(-0.1, 0.5, -nrm[:, 1])                  # faces forward

    # 1. large mottling (2-6 cm) and fine variation, value and a little hue
    m1 = T.fbm3(pos, 0.04, 3, seed=1) - 0.5
    m2 = T.fbm3(pos, 0.008, 3, seed=2) - 0.5
    m3 = T.fbm3(pos, 0.0025, 2, seed=5) - 0.5
    col *= (1.0 + 0.12 * m1 + 0.12 * m2 + 0.08 * m3)[:, None]
    blot = T.fbm3(pos, 0.018, 4, seed=3)
    col = mixc(col, SKIN["ruddy"], np.clip((blot - 0.42) * 1.1, 0, 0.34))
    pale = T.fbm3(pos, 0.03, 3, seed=4)
    col = mixc(col, (222, 184, 160), np.clip((pale - 0.58) * 1.2, 0, 0.18))

    # 2. zones of the face (head only)
    fh = head & (z > eye[2] + 0.018)
    col[fh] = mixc(col[fh], SKIN["forehead"], 0.45 * front[fh])
    ruddy = (T.ellipsoid_mask(pos, nose + [0, 0.004, 0], (0.012, 0.014, 0.016), 0.8) * 0.70
             + T.ellipsoid_mask(pos, (0.040, -0.060, 1.716), (0.020, 0.025, 0.018), 1.0) * 0.52
             + T.ellipsoid_mask(pos, (-0.040, -0.060, 1.716), (0.020, 0.025, 0.018), 1.0) * 0.56)
    ruddy = np.where(head, ruddy * (0.75 + 0.5 * blot), 0) + np.where(reg == R["ear"], 0.50, 0)
    col = mixc(col, SKIN["ruddy"], np.clip(ruddy, 0, 0.7))
    # fine broken veins on the nose wings and cheeks: thin wandering red lines (ridges of a noise)
    vz = np.where(head, np.clip(ruddy, 0, 1) * front, 0)
    if np.any(vz > 0.05):
        sel = vz > 0.05
        rdg = 1 - np.abs(2 * T.fbm3(pos[sel], 0.006, 3, seed=61) - 1)
        veins = T.sstep(0.955, 0.99, rdg) * T.sstep(0.55, 0.7, T.fbm3(pos[sel], 0.012, 2, seed=62))
        col[sel] = mixc(col[sel], (170, 70, 72), veins * vz[sel] * 0.30)
    sock = (T.ellipsoid_mask(pos, (eye[0], eye[1] + 0.004, eye[2] - 0.002), (0.017, 0.02, 0.010), 0.6)
            + T.ellipsoid_mask(pos, (-eye[0], eye[1] + 0.004, eye[2] - 0.002), (0.017, 0.02, 0.010), 0.6))
    col = mixc(col, SKIN["socket"], np.where(head, np.clip(sock, 0, 1) * 0.13, 0))
    # beard shadow: below a line from the sideburn bottom along the cheek to above the upper lip, front of the
    # ears, down the neck to the Adam's apple
    zl = np.interp(ax, [0.0, 0.020, 0.030, 0.050, 0.068], [mouth_z + 0.013, mouth_z + 0.012, mouth_z + 0.010,
                                                           1.712, 1.728])
    beard = T.sstep(zl + 0.006, zl - 0.010, z) * T.sstep(0.03, 0.005, y) * T.sstep(1.585, 1.62, z)
    beard *= np.where(head, 1.0, 0.0)
    lip = T.ellipsoid_mask(pos, (0.0, -0.088, mouth_z - 0.0005), (0.026, 0.02, 0.0085), 0.35) * front
    beard *= (1 - lip)
    if np.any(beard > 0.01):
        sel = beard > 0.01
        fd, fr = T.cell_points3(pos[sel], 0.0007, seed=5)
        dots = (1 - T.smooth01(fd / 0.00028)) * (fr > 0.25)
        b = beard[sel]
        col[sel] = mixc(col[sel], SKIN["beard"], b * (0.17 + 0.12 * dots))
        col[sel] *= (1 - 0.06 * b)[:, None]
    # lips
    col = mixc(col, SKIN["lips"], np.where(head, lip * 0.62, 0))
    # neck: yellower, less red
    neck = np.where(head, T.sstep(chin[2] - 0.005, chin[2] - 0.035, z), 0)
    col = mixc(col, SKIN["forehead"], neck * 0.25)
    # freckles and small sun spots: where the sun hits (face front, nose, ears, backs of the hands)
    sun = np.where(head, 0.35 + 0.65 * front, 0) * (1 - lip)
    sun = sun * (1 - np.where(head, neck * 0.6, 0))
    sun = np.where((reg == R["hand_back_L"]) | (reg == R["hand_back_R"]), 0.8, sun)
    if np.any(sun > 0.05):
        sel = sun > 0.05
        fd, fr = T.cell_points3(pos[sel], 0.0032, seed=21)
        sz = 0.00045 + 0.0006 * fr
        spot = (1 - T.smooth01(fd / sz)) * (fr > 0.45) * (0.4 + 0.6 * T.fbm3(pos[sel], 0.02, 2, seed=22))
        col[sel] = mixc(col[sel], (168, 112, 84), np.clip(spot * sun[sel] * 0.75, 0, 1))
    # pores read as tiny darker dots, most on the nose and cheeks
    pz = np.where(head, front * (0.35 + 0.65 * np.clip(ruddy * 1.5, 0, 1)) * (1 - lip), 0)
    pores = np.zeros(N, np.float32)
    if np.any(pz > 0.05):
        sel = pz > 0.05
        pd, pr = T.cell_points3(pos[sel], 0.0011, seed=31)
        pores[sel] = (1 - T.smooth01(pd / 0.00034)) * (0.6 + 0.4 * pr) * pz[sel]
        col[sel] *= (1 - 0.16 * pores[sel])[:, None]

    # 3. hands: palms lighter / yellower, backs a touch darker and ruddier, tips redder
    palm = (reg == R["hand_palm_L"]) | (reg == R["hand_palm_R"])
    back = (reg == R["hand_back_L"]) | (reg == R["hand_back_R"])
    col[palm] = mixc(col[palm], SKIN["palm"], 0.40)
    col[back] *= 0.97
    tattoo = np.zeros(N, np.float32)
    for side, (wrist, d, up) in arms.items():
        sel = hand & (np.sign(x) == side)
        if not np.any(sel):
            continue
        t = (pos[sel] - wrist) @ d
        tipr = T.sstep(0.13, 0.19, t)                         # fingertips (and the curl of the fingers)
        knuckle = T.sstep(0.075, 0.09, t) * T.sstep(0.11, 0.095, t) * back[sel]
        col[sel] = mixc(col[sel], SKIN["ruddy"], 0.22 * tipr + 0.25 * knuckle)
        tattoo[sel] = chain_tattoo(pos[sel], wrist, d, up)
        # fine dark hair on the back of the forearm and hand: too fine to draw strand by strand at this
        # density, so a soft darkening stretched along the arm
        rel = pos[sel] - wrist
        along = rel @ d
        q = np.stack([along * 0.15, rel @ up, rel @ np.cross(d, up)], 1)
        hairy = T.sstep(-0.12, -0.08, along) * T.sstep(0.10, 0.06, along) * T.sstep(-0.2, 0.4, nrm[sel] @ up)
        strands = np.clip(T.fbm3(q, 0.0009, 2, seed=71) * 2.2 - 1.0, 0, 1)
        col[sel] = lerp(col[sel], np.array(SKIN["hair"], np.float32) * 3.0, hairy * (0.05 + 0.10 * strands))
    col = mixc(col, SKIN["ink"], tattoo * 0.9)
    # nails: pink bed, whiter free edge, pale lunula, a redder cuticle line, a little grime under the edge
    nail, free, lun, cutl, groove = nails(pos, nrm, tips) if len(tips) else (np.zeros(N, np.float32),) * 5
    col = mixc(col, (214, 162, 152), nail * 0.85)
    col = mixc(col, (236, 222, 206), free * 0.8)
    col = mixc(col, (228, 200, 190), lun * 0.5)
    col = mixc(col, (180, 100, 92), cutl * 0.35 * (1 - nail))

    # 4. scalp and brows from the hair paint (skin shows along the part line)
    p = np.clip(paint * 1.4, 0, 1) * (1 - np.where(head, part_line(pos), 0))
    col = lerp(col, np.broadcast_to(np.array(SKIN["hair"], np.float32), col.shape), p * 0.94)

    # 5. cavity and AO tint (small amounts: the shader does the rest)
    col *= lerp(np.ones(3, np.float32), np.array([0.86, 0.72, 0.68], np.float32), (1 - cav) * 0.55)
    col *= lerp(np.ones(3, np.float32), np.array([0.85, 0.55, 0.50], np.float32), (1 - ao) * 0.25)

    # roughness by zone
    tz = np.where(head, np.clip(T.ellipsoid_mask(pos, nose, (0.016, 0.03, 0.03), 0.6)
                                + T.sstep(eye[2] + 0.015, eye[2] + 0.03, z) * front, 0, 1), 0)
    rough -= 0.10 * tz                                       # oily T-zone
    rough += np.where(head, 0.05 * T.ellipsoid_mask(pos, (0.04, -0.06, 1.716), (0.02, 0.025, 0.02), 1.0)
                      + 0.05 * T.ellipsoid_mask(pos, (-0.04, -0.06, 1.716), (0.02, 0.025, 0.02), 1.0), 0)
    rough = np.where(head, rough - 0.12 * lip, rough)
    rough += 0.08 * neck
    rough = np.where(back, 0.60, rough)
    rough = np.where(palm, 0.48, rough)
    rough = np.where(reg == R["ear"], 0.53, rough)
    rough = lerp(rough, 0.64, np.clip(paint, 0, 1) * 0.8)    # scalp / brows (dry hair)
    rough += 0.08 * (1 - cav) + 0.04 * (T.fbm3(pos, 0.02, 2, seed=9) - 0.5) * 2
    rough = lerp(rough, 0.30, nail)
    detail = np.where(head, 0.6 + 0.4 * np.clip(ruddy + tz, 0, 1) - 0.4 * lip, np.where(hand, 0.7, 0.3))
    detail = detail * (1 - nail)
    # height (0.5 = flat): vertical lip lines, finger-joint creases, nail plate and its grooves, a faint
    # forehead line pair (young man: barely there)
    height = np.full(N, 0.5, np.float32)
    lines = (0.5 + 0.5 * np.cos(2 * math.pi * x / 0.0017 + 2.0 * T.fbm3(pos, 0.004, 2, seed=81))) ** 4
    height -= np.where(head, lip * 0.25 * lines, 0)
    for side, (wrist, d, up) in arms.items():
        sel = hand & (np.sign(x) == side)
        st = [t for t in tips if np.sign(t["tip"][0]) == side]
        if np.any(sel) and st:
            height[sel] += 0.5 * finger_creases(pos[sel], nrm[sel], st, up)
    height += 0.18 * nail - 0.3 * groove
    fl = np.where(head, front * T.sstep(eye[2] + 0.03, eye[2] + 0.04, z) * T.sstep(1.835, 1.82, z), 0)
    height -= np.where(head, 0.16 * pores, 0)
    height += 0.035 * (T.fbm3(pos, 0.0016, 2, seed=91) - 0.5) * np.where(head | hand, 1.0, 0.3)
    if True:
        ey = eye
        for sx in (1, -1):
            e = np.array([sx * ey[0], ey[1], ey[2]], np.float32)
            rel = pos - e
            # crow's feet: 3 short lines fanning out from the outer eye corner
            out = sx * rel[:, 0] - 0.020
            ang = np.arctan2(rel[:, 2], np.maximum(out, 1e-4))
            cf = T.sstep(0.0, 0.003, out) * T.sstep(0.012, 0.005, out) * (np.sign(x) == sx)
            fan = np.cos(ang * 9.0 + 0.4) ** 8
            height -= np.where(head, 0.08 * cf * fan * T.sstep(0.6, 0.2, np.abs(ang)), 0)
            # under-eye line
            ue = np.exp(-0.5 * ((rel[:, 2] + 0.012 + 0.08 * (sx * rel[:, 0]) ** 2 * 40) / 0.0007) ** 2) * \
                T.sstep(0.016, 0.008, np.abs(rel[:, 0] + sx * 0.002)) * (np.sign(x) == sx) * front
            height -= np.where(head, 0.12 * ue, 0)
            # smile line (nasolabial): from the nose wing down to beside the mouth corner
            a = np.array([sx * 0.017, nose[1] + 0.012, nose[2] - 0.004], np.float32)
            b = np.array([sx * 0.032, -0.080, mouth_z - 0.006], np.float32)
            ab = b - a
            tt = np.clip(((pos - a) @ ab) / (ab @ ab), 0, 1)
            dl = np.linalg.norm(pos - (a + tt[:, None] * ab), axis=1)
            height -= np.where(head, 0.22 * np.exp(-0.5 * (dl / 0.0011) ** 2) * T.sstep(0.0, 0.15, tt)
                               * T.sstep(1.0, 0.75, tt) * front, 0)
    height -= fl * 0.08 * (np.exp(-0.5 * ((z - (eye[2] + 0.046)) / 0.0006) ** 2)
                           + np.exp(-0.5 * ((z - (eye[2] + 0.056)) / 0.0006) ** 2))
    transl = np.zeros(N, np.float32) if thk is None else np.clip((1 - thk) * 1.4 - 0.1, 0, 1)
    return (np.clip(col, 0, 1), np.clip(rough, 0.2, 0.9), np.clip(detail, 0, 1), tattoo,
            np.clip(height, 0, 1), transl)


# ------------------------------------------------------------------------------------------- knit
def _rope(u, v, W, P, cross=1.0):
    """two-strand rope cable, height 0..1; u across (0 = centre), v along; cross = +1 / -1 crossing direction"""
    ph = 2 * math.pi * v / P
    s1 = 0.25 * W * np.sin(ph)
    rw = 0.27 * W
    h1 = np.sqrt(np.clip(1 - ((u - s1) / rw) ** 2, 0, 1))
    h2 = np.sqrt(np.clip(1 - ((u + s1) / rw) ** 2, 0, 1))
    over = np.tanh(4 * cross * np.cos(ph))                   # which strand is on top at the crossing
    h = np.maximum(h1 * (0.78 + 0.22 * over), h2 * (0.78 - 0.22 * over))
    return h * (np.abs(u) < 0.5 * W)


def _plait(u, v, W, P):
    """three-strand braid: strands 120 deg apart; left crossings go one way, right crossings the other"""
    h = np.zeros_like(u)
    rw = 0.2 * W
    for k in range(3):
        ph = 2 * math.pi * (v / P + k / 3.0)
        sk = 0.33 * W * np.sin(ph)
        slope = np.cos(ph)
        over = np.tanh(4 * slope * np.tanh(u / 0.006))      # smooth at the centre: no seam line
        hk = np.sqrt(np.clip(1 - ((u - sk) / rw) ** 2, 0, 1)) * (0.8 + 0.2 * over)
        h = np.maximum(h, hk)
    return h * (np.abs(u) < 0.5 * W)


def _moss(u, v, cell=0.0036):
    iu, iv = np.floor(u / cell), np.floor(v / cell)
    a = iu + iv
    rnd = T._hash3(iu.astype(np.int64), iv.astype(np.int64), np.zeros_like(iu, np.int64), 61)
    fu = (u / cell) % 1 - 0.5 + (rnd - 0.5) * 0.25
    fv = (v / cell) % 1 - 0.5
    bump = np.clip(1 - (fu * fu + fv * fv * 1.6) * 4.0, 0, 1)
    return 0.22 + (0.05 + 0.05 * rnd) * bump * (a % 2 == 0) + 0.02 * bump


def _purl(u, v):
    return 0.18 + 0.06 * (0.5 + 0.5 * np.cos(2 * math.pi * v / 0.0036))


def _twist(u, v, uc, wd=0.0042):
    q = (u - uc) / (0.5 * wd)
    ridge = np.sqrt(np.clip(1 - q * q, 0, 1))
    return 0.62 * ridge * (0.85 + 0.15 * np.cos(2 * math.pi * (v / 0.006 + 0.5 * q)))


def _stock(u, v):
    """stockinette V texture on cable strands: tiny, mostly for the normal map"""
    return 0.06 * np.abs(np.sin(math.pi * u / 0.0042)) * (0.5 + 0.5 * np.cos(2 * math.pi * v / 0.0034))


def aran_torso(u, v):
    """front / back panel layout across u (0 = centre), symmetric:
    braid (9 cm) | twist | rope (3.4 cm) | twist | moss column | twist | rope | twist | moss to the sides"""
    au = np.abs(u)
    h = _moss(u, v)
    h = np.where((au < 0.092) | ((au > 0.116) & (au < 0.164)), _purl(u, v), h)
    h = np.maximum(h, _plait(u, v, 0.084, 0.060))
    sgn = np.sign(u + 1e-9)
    for uc, cr in ((0.067, 1.0), (0.140, -1.0)):
        h = np.maximum(h, _rope(au - uc, v, 0.034, 0.042, cr * sgn))
    for uc in (0.046, 0.088, 0.120, 0.162):
        h = np.maximum(h, _twist(au, v, uc))
    return h


def aran_sleeve(u, v):
    au = np.abs(u)
    h = _moss(u, v)
    h = np.where(au < 0.042, _purl(u, v), h)
    h = np.maximum(h, _rope(u, v, 0.034, 0.042, 1.0))
    for uc in (0.022, 0.034):
        h = np.maximum(h, _twist(au, v, uc))
    return h


def rib(u, v, period=0.0095):
    k = 0.5 + 0.5 * np.cos(2 * math.pi * u / period)
    return 0.15 + 0.75 * k ** 1.6 + _stock(u, v) * k


def cloth(pos, nrm, ao, cav, reg, dark, arms, joints):
    """returns colour, roughness, height (0..1 for the bump / normal), sheen weight"""
    N = len(pos)
    col = np.zeros((N, 3), np.float32)
    rough = np.full(N, 0.8, np.float32)
    height = np.full(N, 0.3, np.float32)
    sheen = np.zeros(N, np.float32)
    x, y, z = pos[:, 0], pos[:, 1], pos[:, 2]

    # ---- sweater body and sleeves
    wool = np.array((0.62, 0.55, 0.40), np.float32)
    tor = (reg == R["sw_front"]) | (reg == R["sw_back"])
    if np.any(tor):
        frontside = reg[tor] == R["sw_front"]
        phi = np.where(frontside, np.arctan2(x[tor], -y[tor]), np.arctan2(x[tor], y[tor]))
        height[tor] = aran_torso(phi * 0.165, z[tor])
    for side in (1, -1):
        sel = reg == (R["sleeve_L"] if side > 0 else R["sleeve_R"])
        if not np.any(sel):
            continue
        sh = np.array(joints["shoulder"], np.float32) * [side, 1, 1]
        wr, d, up = arms[side]
        w = np.cross(d, up)
        rel = pos[sel] - sh
        t = rel @ d
        th = np.arctan2(rel @ w, rel @ up)
        height[sel] = aran_sleeve(th * 0.052, t)
    knit = tor | (reg == R["sleeve_L"]) | (reg == R["sleeve_R"])
    # ---- bands: 2 x 2 rib running along the body / arm
    for name in ("collar", "hem"):
        sel = reg == R[name]
        if np.any(sel):
            phi = np.arctan2(x[sel], -y[sel])
            r = 0.075 if name == "collar" else 0.165
            height[sel] = rib(phi * r, z[sel])
    for side in (1, -1):
        sel = reg == (R["cuff_L"] if side > 0 else R["cuff_R"])
        if np.any(sel):
            wr, d, up = arms[side]
            w = np.cross(d, up)
            rel = pos[sel] - wr
            th = np.arctan2(rel @ w, rel @ up)
            height[sel] = rib(th * 0.045, rel @ d)
    bands = (reg >= 14) & (reg <= 17)
    allwool = knit | bands
    if np.any(allwool):
        p = pos[allwool]
        heather = 1.0 + 0.07 * (T.fbm3(p, 0.0025, 2, seed=21) - 0.5) * 2 + 0.03 * (T.fbm3(p, 0.03, 2, seed=22) - 0.5)
        h = height[allwool]
        c = wool * heather[:, None] * (0.74 + 0.30 * h)[:, None]
        c = np.where(bands[allwool][:, None], c * 0.95, c)
        # grime by cause: cuffs (hands), hem band (hands), underarm; light everywhere in the recesses
        g = 0.10 * np.isin(reg[allwool], [R["cuff_L"], R["cuff_R"]]) + 0.04 * (reg[allwool] == R["hem"])
        g = g * (0.6 + 0.8 * T.fbm3(p, 0.02, 2, seed=23))
        c *= (1 - g)[:, None]
        c *= lerp(np.ones(3, np.float32), np.array([0.80, 0.74, 0.66], np.float32), (1 - ao[allwool]) * 0.6)
        col[allwool] = c
        rough[allwool] = 0.88 + 0.06 * (1 - h)
        sheen[allwool] = 0.6
    # ---- trousers: charcoal wool, heathered; damp / dust at the hems; seat and knees a little shinier
    tr = (reg == R["trousers_L"]) | (reg == R["trousers_R"])
    if np.any(tr):
        p = pos[tr]
        base = np.array((0.043, 0.046, 0.045), np.float32)
        heather = 1.0 + 0.10 * (T.fbm3(p, 0.002, 2, seed=31) - 0.5) * 2 + 0.06 * (T.fbm3(p, 0.05, 2, seed=32) - 0.5)
        c = base * heather[:, None]
        hemd = T.sstep(0.16, 0.05, p[:, 2]) * (0.6 + 0.8 * T.fbm3(p, 0.03, 2, seed=33))
        c = lerp(c, np.array((0.060, 0.055, 0.048), np.float32), np.clip(hemd, 0, 1) * 0.5)
        c *= lerp(np.ones(3, np.float32), np.array([0.7, 0.7, 0.7], np.float32), (1 - ao[tr]) * 0.6)
        col[tr] = c
        knee = np.zeros(len(p), np.float32)
        for side in (1, -1):
            kn = np.array(joints["knee"], np.float32) * [side, 1, 1] + [0, -0.06, 0]
            knee = np.maximum(knee, T.sphere_mask(p, kn, 0.03, 0.05))
        seat = T.ellipsoid_mask(p, (0, 0.12, 0.88), (0.15, 0.06, 0.08), 0.8)
        rough[tr] = 0.76 - 0.12 * np.maximum(knee, seat) - 0.04 * T.fbm3(p, 0.01, 2, seed=34)
        sheen[tr] = 0.25
        height[tr] = 0.5 + 0.03 * (T.fbm3(p, 0.01, 2, seed=35) - 0.5)   # the twill itself is a detail tile
    # ---- shoes: two-tone calf (dark wingtip cap / wings / heel counter / lace facing; pale vamp / quarters)
    sh = (reg == R["shoe_L"]) | (reg == R["shoe_R"]) | (reg == R["shoe_bottom"])
    if np.any(sh):
        p = pos[sh]
        dk = dark[sh]
        t = T.sstep(-0.0004, 0.0004, dk)
        pale = np.array((0.60, 0.58, 0.54), np.float32)
        blk = np.array((0.018, 0.016, 0.015), np.float32)
        c = lerp(pale, blk, t)
        # brogue holes along the edges of the dark pieces (dark side, 1.2-3 mm in from the edge)
        band = T.sstep(0.0007, 0.0012, dk) * T.sstep(0.0036, 0.0029, dk)
        hd, _ = T.cell_points3(p, 0.0027, seed=41, jitter=0.2)
        hole = (1 - T.smooth01((hd - 0.00055) / 0.00018)) * band
        c = lerp(c, np.array((0.006, 0.005, 0.005), np.float32), hole)
        # wear: toe cap scuffs (lighter, rougher), welt dust, a little grain
        toe = T.sstep(-0.18, -0.24, p[:, 1]) * T.sstep(0.03, 0.01, p[:, 2] - 0.02)
        scuff = toe * np.clip(T.fbm3(p, 0.004, 3, seed=42) * 2.5 - 1.5, 0, 1)
        c = lerp(c, np.array((0.06, 0.057, 0.054), np.float32), scuff * 0.35)
        welt = T.sstep(0.028, 0.012, p[:, 2])
        c = lerp(c, np.array((0.07, 0.06, 0.05), np.float32), welt * 0.25 * (1 - t))
        c *= (1 - 0.35 * (1 - ao[sh]))[:, None]
        col[sh] = c
        rough[sh] = lerp(np.float32(0.38), np.float32(0.30), t) + 0.35 * scuff + 0.2 * hole + 0.06 * welt
        height[sh] = 0.5 - 0.4 * hole
    for name, c0, r0 in (("sole", (0.035, 0.022, 0.014), 0.62), ("lace", (0.045, 0.040, 0.036), 0.6)):
        sel = reg == R[name]
        if np.any(sel):
            col[sel] = np.array(c0, np.float32) * (0.9 + 0.2 * T.fbm3(pos[sel], 0.004, 2, seed=51))[:, None]
            rough[sel] = r0
            height[sel] = 0.5
    return np.clip(col, 0, 1), np.clip(rough, 0.15, 1.0), np.clip(height, 0, 1), sheen
