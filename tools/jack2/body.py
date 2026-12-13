"""Jack v2 base body: ONE continuous quad cage built from rings, then smoothed (Catmull-Clark).

Method (02_modelling_sculpting.md 9.2 A + 3.3): topology is designed once as data - rings ("stations") along the
torso, arms, legs, palm and fingers - and the shape comes from the station sizes, which come from
proportions.py. The arms and legs grow out of holes left in the torso's rings, so the body is one closed surface
with no parts pushed into each other. Joints get one cage ring on the bend plus rings either side; after two
smoothing levels that is 3+ loops across every elbow, knee and finger joint.

Frame: metres, facing -Y, his left = +X, up = +Z, soles at z = 0. Pose: the game stand-in's A-pose (arms 23 deg
down, palms down, fingers slightly curled).
"""
import math

import bmesh
import numpy as np
from mathutils import Matrix, Vector

import proportions as P

S = P.STATURE
H = P.heights_m()
L = P.LENGTH


# ------------------------------------------------------------------------------------------- ring helpers
def wrap(a):
    return (a + math.pi) % (2 * math.pi) - math.pi


def angles_in(points, c, u, w):
    return [math.atan2((p - c).dot(w), (p - c).dot(u)) for p in points]


def align(n_from, ang_from, ang_to):
    """Cyclic shift s so that ang_to[(k+s)%n] best matches ang_from[k] (both lists sorted ascending)."""
    best, bs = 1e9, 0
    for s in range(n_from):
        e = sum(abs(wrap(ang_to[(k + s) % n_from] - ang_from[k])) for k in range(n_from))
        if e < best:
            best, bs = e, s
    return bs


class Loft:
    """Grows a tube out of an existing ordered vertex loop, one station (ring) at a time."""

    def __init__(self, bm, boundary, c0, u, w):
        self.bm = bm
        pts = [v.co.copy() for v in boundary]
        ang = angles_in(pts, c0, u, w)
        order = sorted(range(len(boundary)), key=lambda k: ang[k])
        self.ring = [boundary[k] for k in order]
        self.ang = [ang[k] for k in order]
        self.n = len(boundary)
        self.rings = [self.ring]

    def _add(self, cos):
        ring = [self.bm.verts.new(p) for p in cos]
        for k in range(self.n):
            j = (k + 1) % self.n
            self.bm.faces.new((self.ring[k], self.ring[j], ring[j], ring[k]))
        self.ring = ring
        self.rings.append(ring)
        return ring

    def ellipse(self, c, u, w, ru, rw, exp=2.0, to_angles=None, t=0.0, ru_neg=None, rw_neg=None):
        """Ring on an ellipse (superellipse) at angles moving from the start angles toward `to_angles` by t.
        ru_neg / rw_neg: different radius on the -u / -w side (e.g. calf behind the shin)."""
        cos = []
        for k in range(self.n):
            a = self.ang[k]
            if to_angles is not None:
                a = a + wrap(to_angles[k] - a) * t
            ca, sa = math.cos(a), math.sin(a)
            pu = (ru if ca >= 0 or ru_neg is None else ru_neg) * math.copysign(abs(ca) ** (2.0 / exp), ca)
            pw = (rw if sa >= 0 or rw_neg is None else rw_neg) * math.copysign(abs(sa) ** (2.0 / exp), sa)
            cos.append(c + u * pu + w * pw)
        return self._add(cos)

    def points(self, c, u, w, uv):
        """Ring through given (u, w) points (any order: they are matched to the loop by angle)."""
        ang = [math.atan2(b, a) for a, b in uv]
        order = sorted(range(len(uv)), key=lambda k: ang[k])
        uv = [uv[k] for k in order]
        ang = [ang[k] for k in order]
        s = align(self.n, self.ang, ang)
        cos = [c + u * uv[(k + s) % self.n][0] + w * uv[(k + s) % self.n][1] for k in range(self.n)]
        return self._add(cos), [(k + s) % self.n for k in range(self.n)]

    def cap(self):
        self.bm.faces.new(self.ring)


def perp_frame(d, up=Vector((0, 0, 1)), fwd=Vector((0, -1, 0))):
    d = d.normalized()
    u = (up - d * up.dot(d))
    if u.length < 1e-6:
        u = (fwd - d * fwd.dot(d))
    u.normalize()
    w = d.cross(u)
    if w.dot(fwd) < 0:
        w = -w
    return u, w


# ------------------------------------------------------------------------------------------- torso
# angles of the left half of each torso ring, from the front centre (0) round to the back centre (180);
# columns 3..6 are bunched round the side so the arm hole (3 x 3 faces) sits centred on the side.
HALF = [0, 25, 48, 68, 84, 100, 116, 145, 180]
RING = [math.radians(a) for a in HALF] + [-math.radians(a) for a in reversed(HALF[1:-1])]   # 16 verts
ARM_COLS_L = [3, 4, 5, 6]
ARM_COLS_R = [16 - c for c in ARM_COLS_L]

# z, half-width, front depth, back depth, superellipse exponent, y offset   (shape of the bare torso)
TORSO = [
    (0.905, 0.172, 0.104, 0.128, 2.4, 0.00),    # 0 crotch line (leg holes hang off this ring)
    (0.960, 0.190, 0.112, 0.146, 2.5, 0.00),    # 1 hips / glutes (buttocks behind)
    (1.030, 0.178, 0.114, 0.128, 2.5, 0.00),    # 2 iliac crest
    (1.105, 0.165, 0.126, 0.120, 2.4, 0.00),    # 3 waist / navel
    (1.185, 0.170, 0.132, 0.122, 2.4, 0.00),    # 4 lower ribs
    (1.265, 0.178, 0.142, 0.130, 2.6, 0.00),    # 5 ribcage
    (1.330, 0.184, 0.146, 0.136, 2.8, 0.00),    # 6 chest (pecs: flatter, fuller front)
    (1.390, 0.188, 0.142, 0.138, 2.8, 0.00),    # 7 arm hole row 0 (armpit)
    (1.440, 0.196, 0.130, 0.132, 2.8, 0.00),    # 8 arm hole row 1
    (1.490, 0.206, 0.114, 0.120, 2.8, 0.00),    # 9 arm hole row 2
    (1.540, 0.198, 0.090, 0.106, 2.8, 0.008),   # 10 arm hole row 3 (top of shoulders, squarer)
    (1.574, 0.104, 0.068, 0.082, 2.3, 0.014),   # 11 base of neck (trapezius)
    (1.600, 0.058, 0.052, 0.052, 2.1, 0.012),   # 12 neck (the head's own neck covers it from here up)
    (1.632, 0.054, 0.048, 0.048, 2.1, 0.010),   # 13 neck
    (1.660, 0.050, 0.045, 0.045, 2.1, 0.008),   # 14 top (inside the head's neck, stage 3)
]
ARM_ROW0 = 7


# surface forms on the torso: (angle from front centre in deg, z, angular width deg, height width m, push m)
# negative angles are mirrored automatically (both sides get every form)
FORMS = [
    (28, 1.345, 26, 0.075, 0.011),     # pectoral mass
    (40, 1.300, 16, 0.030, -0.004),    # lower edge of the pecs (soft fold toward the armpit)
    (0, 1.290, 9, 0.120, -0.004),      # breastbone valley between the pecs
    (180, 1.250, 9, 0.300, -0.007),    # spine groove
    (145, 1.420, 26, 0.090, 0.009),    # shoulder blade
    (118, 1.300, 20, 0.110, 0.006),    # lats under the arm, back side
    (150, 0.955, 30, 0.070, 0.016),    # buttock
    (150, 0.905, 30, 0.020, -0.006),   # gluteal fold (under the buttock)
    (16, 1.120, 14, 0.140, 0.004),     # abdominal wall, either side of the midline
    (82, 1.040, 18, 0.050, 0.004),     # top of the hip bone (iliac crest) on the side
    (24, 1.560, 30, 0.020, 0.005),     # collarbone, front of the shoulder top
]


def form_push(th, z):
    a = math.degrees(abs(th))
    p = 0.0
    for ang, fz, aw, zw, push in FORMS:
        da = (a - ang) / aw
        dz = (z - fz) / zw
        p += push * math.exp(-0.5 * (da * da + dz * dz))
    return p


def torso_point(z, a, f, b, e, yo, th):
    s, c = math.sin(th), math.cos(th)
    x = a * math.copysign(abs(s) ** (2.0 / e), s)
    d = f if c > 0 else b
    y = -d * math.copysign(abs(c) ** (2.0 / e), c) + yo
    p = Vector((x, y - yo, 0.0))
    if p.length > 1e-6:
        p = p + p.normalized() * form_push(th, z)
    return Vector((p.x, p.y + yo, z))


def build_torso(bm):
    rings = []
    for z, a, f, b, e, yo in TORSO:
        rings.append([bm.verts.new(torso_point(z, a, f, b, e, yo, th)) for th in RING])
    n = len(RING)
    for r in range(len(rings) - 1):
        for i in range(n):
            j = (i + 1) % n
            if ARM_ROW0 <= r < ARM_ROW0 + 3 and (i in ARM_COLS_L[:-1] or j in ARM_COLS_R[:-1] and i in ARM_COLS_R[1:]):
                continue
            bm.faces.new((rings[r][i], rings[r][j], rings[r + 1][j], rings[r + 1][i]))
    return rings


def arm_hole(rings, side):
    cols = ARM_COLS_L if side > 0 else ARM_COLS_R
    r0 = ARM_ROW0
    loop = [rings[r0][c] for c in cols] + [rings[r0 + 1][cols[-1]], rings[r0 + 2][cols[-1]]] + \
           [rings[r0 + 3][c] for c in reversed(cols)] + [rings[r0 + 2][cols[0]], rings[r0 + 1][cols[0]]]
    return loop


# ------------------------------------------------------------------------------------------- arms and hands
def arm_joints(side):
    a = math.radians(P.ARM_DOWN_DEG)
    d = Vector((side * math.cos(a), 0.0, -math.sin(a)))
    sh = Vector((side * (L["biacromial"] / 2 - 0.025), 0.01, H["acromion"] - 0.035))
    el = sh + d * L["upper_arm"]
    wr = el + d * L["forearm"]
    return sh, el, wr, d


HAND_K = P.STYLE["hand_scale"]
# finger and thumb joint positions per side, filled by build_arm (the rig puts its finger bones on them):
# HAND_JOINTS[side]["finger%d" % i] = [knuckle (MCP), PIP, DIP, tip], i = 0 little .. 3 index;
# HAND_JOINTS[side]["thumb"] = [base (CMC), MCP, IP, tip]; plus the frame "d", "u", "w" of the hand
HAND_JOINTS = {}


def palm_uv(W, T):
    """Palm cross-section (12 points): back of hand row (+u, 5 points), thumb side, palm row, little-finger side.
    Returns points plus role names; w = forward = thumb side (palms down)."""
    pts, roles = [], []
    for i in range(5):
        pts.append((T, -W + 2 * W * i / 4)); roles.append("t%d" % i)
    pts.append((0.0, W * 1.08)); roles.append("sideF")
    for i in reversed(range(5)):
        pts.append((-T * 0.9, -W + 2 * W * i / 4)); roles.append("b%d" % i)
    pts.append((0.0, -W * 1.06)); roles.append("sideB")
    return pts, roles


def build_arm(bm, rings, side):
    sh, el, wr, d = arm_joints(side)
    u, w = perp_frame(d)
    hole = arm_hole(rings, side)
    lo = Loft(bm, hole, sh - d * 0.03, u, w)
    Lu, Lf = L["upper_arm"], L["forearm"]
    # final palm angles (for the slow turn of the ring layout from the shoulder hole to the hand)
    pw, roles = palm_uv(0.040, 0.020)
    pang = sorted(math.atan2(b, a) for a, b in pw)
    s = align(lo.n, lo.ang, pang)
    target = [pang[(k + s) % lo.n] for k in range(lo.n)]
    total = Lu + Lf
    # t along the arm from the shoulder pivot, radius up/down (ru), radius front/back (rw)
    # t, up radius, front radius (biceps side), back radius (triceps side), exponent
    st = [
        (0.025, 0.080, 0.076, 0.078, 2.4), (0.085, 0.073, 0.068, 0.070, 2.3), (0.16, 0.060, 0.060, 0.062, 2.1),
        (0.25, 0.052, 0.056, 0.054, 2.0), (0.32, 0.048, 0.050, 0.050, 2.0),
        (Lu - 0.030, 0.045, 0.046, 0.048, 2.0), (Lu, 0.043, 0.044, 0.046, 2.0), (Lu + 0.030, 0.046, 0.050, 0.047, 2.0),
        (Lu + 0.085, 0.047, 0.058, 0.050, 2.1), (Lu + 0.17, 0.039, 0.049, 0.043, 2.1), (Lu + 0.24, 0.031, 0.041, 0.036, 2.2),
        (total - 0.022, 0.025, 0.036, 0.034, 2.4), (total, 0.023, 0.034, 0.032, 2.5),                  # wrist
    ]
    for t, ru, rwf, rwb, e in st:
        lo.ellipse(sh + d * t, u, w, ru, rwf, e, to_angles=target, t=min(1.0, t / total), rw_neg=rwb)
    # palm: heel of hand -> knuckles
    hk = HAND_K
    palm_len = 0.105 * hk * S / 1.78
    rows = []
    for f, W, T in ((0.22, 0.040, 0.021), (0.55, 0.045, 0.019), (0.85, 0.047, 0.016), (1.0, 0.046, 0.0135)):
        c = wr + d * (palm_len * f) - u * 0.004
        uv, rl = palm_uv(W * hk, T * hk)
        ring, idx = lo.points(c, u, w, uv)
        # remember which loop position holds which role (uv list was re-sorted inside points())
        ang = [math.atan2(b, a) for a, b in uv]
        order = sorted(range(len(uv)), key=lambda k: ang[k])
        role_at = {rl[order[j]]: ring[k] for k, j in enumerate(idx)}
        rows.append(role_at)
    knuck = rows[-1]
    # close the end of the palm between the knuckle rows: 4 finger roots + the two side triangles' quads
    end = [knuck[r] for r in ("t0", "t1", "t2", "t3", "t4", "sideF", "b4", "b3", "b2", "b1", "b0", "sideB")]
    roots = []
    for i in range(4):
        roots.append([knuck["t%d" % i], knuck["t%d" % (i + 1)], knuck["b%d" % (i + 1)], knuck["b%d" % i]])
    bm.faces.new((knuck["t4"], knuck["sideF"], knuck["b4"]))
    bm.faces.new((knuck["b0"], knuck["sideB"], knuck["t0"]))
    # fingers: i = 0 little, 1 ring, 2 middle, 3 index (thumb side is +w)
    hj = HAND_JOINTS.setdefault(side, {})
    hj.update(d=d.copy(), u=u.copy(), w=w.copy())
    lens = [0.78, 0.95, 1.0, 0.92]
    widths = [0.0080, 0.0088, 0.0094, 0.0090]
    mid_len = 0.100 * hk * S / 1.78
    for i in range(4):
        q = roots[i]
        base = sum((v.co for v in q), Vector()) / 4
        spread = math.radians((i - 1.8) * 4.0) * side
        fd = (Matrix.Rotation(spread, 3, u) @ d).normalized()
        flen = mid_len * lens[i]
        segs = [0.455, 0.318, 0.227]
        bend = math.radians(12)
        lo2 = Loft(bm, q, base, *perp_frame(fd, up=u, fwd=w))
        c, dirn = base.copy(), fd.copy()
        fj = [base.copy()]
        wd, ht = widths[i] * hk * 1.45, widths[i] * 0.9 * hk * 1.45
        for si, sl in enumerate(segs):
            fu, fw = perp_frame(dirn, up=u, fwd=w)
            for f, k in ((0.45, 1.0), (0.85, 0.96), (1.0, 1.0)):
                taper = 1.0 - 0.12 * (si + f) / 3
                p = c + dirn * (sl * flen * f)
                if si == 2 and f == 1.0:
                    p = c + dirn * (sl * flen * 0.93)
                    lo2.points(p, fu, fw, [(ht * 0.55 * taper, -wd * 0.5), (ht * 0.55 * taper, wd * 0.5),
                                           (-ht * 0.6 * taper, wd * 0.5), (-ht * 0.6 * taper, -wd * 0.5)])
                else:
                    lo2.points(p, fu, fw, [(ht * k * taper, -wd * k * taper), (ht * k * taper, wd * k * taper),
                                           (-ht * k * taper, wd * k * taper), (-ht * k * taper, -wd * k * taper)])
            c = c + dirn * (sl * flen)
            fj.append(c.copy() if si < 2 else (c - dirn * (sl * flen * 0.07)).copy())
            dirn = (Matrix.Rotation(-bend * side, 3, w) @ dirn).normalized()
        hj["finger%d" % i] = fj
        lo2.cap()
    # thumb: grows from the palm side near the wrist, between the first two palm rows on the thumb side
    r0, r1 = rows[0], rows[1]
    q = [r0["sideF"], r0["b4"], r1["b4"], r1["sideF"]]
    # remove the palm face there (it was made by the loft) so the thumb can grow out of the hole
    f = None
    for fc in q[0].link_faces:
        if all(v in fc.verts for v in q):
            f = fc
    if f is not None:
        bm.faces.remove(f)
    base = sum((v.co for v in q), Vector()) / 4
    td = (d * 0.80 + w * 0.42 - u * 0.36).normalized()
    lo3 = Loft(bm, q, base, *perp_frame(td, up=u, fwd=d))
    c, dirn = base.copy(), td
    tj = [base.copy()]
    tl = [0.048, 0.034, 0.028]
    tw = [0.017, 0.0145, 0.0130]
    for si, sl in enumerate(tl):
        tu, tw_ = perp_frame(dirn, up=u, fwd=d)
        for fr in (0.5, 1.0):
            p = c + dirn * (sl * hk * fr * (0.93 if si == 2 and fr == 1.0 else 1.0))
            r = tw[si] * hk * (0.6 if si == 2 and fr == 1.0 else 1.0)
            lo3.points(p, tu, tw_, [(r, -r), (r, r), (-r * 0.9, r), (-r * 0.9, -r)])
        c = c + dirn * sl * hk
        tj.append(c.copy() if si < 2 else (c - dirn * sl * hk * 0.07).copy())
        dirn = (Matrix.Rotation(math.radians(10) * side, 3, d) @ dirn).normalized()
    hj["thumb"] = tj
    lo3.cap()
    return {"shoulder": sh, "elbow": el, "wrist": wr}


# ------------------------------------------------------------------------------------------- legs and feet
def build_leg(bm, rings, crotch, side):
    r0 = rings[0]
    n = len(RING)
    if side > 0:
        loop = [r0[i] for i in range(0, 9)] + list(reversed(crotch))
    else:
        loop = [r0[0]] + [r0[i] for i in range(n - 1, 7, -1)] + list(reversed(crotch))
    hip = Vector((side * 0.092, 0.0, H["trochanter"]))
    knee = Vector((side * 0.098, 0.0, H["knee"]))
    ankle = Vector((side * 0.100, 0.0, 0.045 * S))
    down = Vector((0, 0, -1))
    u, w = Vector((0, -1, 0)), Vector((side, 0, 0))     # u = forward, w = outward
    lo = Loft(bm, loop, Vector((side * 0.085, 0.0, 0.90)), u, w)

    def at(z):     # point on the hip-knee-ankle line at height z
        if z >= knee.z:
            t = (hip.z - z) / (hip.z - knee.z)
            return hip.lerp(knee, t)
        t = (knee.z - z) / (knee.z - ankle.z)
        return knee.lerp(ankle, t)
    # z, front radius, back radius, side radius, exponent   (u = forward: front = shin/quads, back = calf/glute)
    st = [
        (0.850, 0.092, 0.104, 0.092, 2.1), (0.770, 0.088, 0.086, 0.083, 2.0), (0.670, 0.078, 0.072, 0.072, 2.0),
        (H["knee"] + 0.035, 0.062, 0.060, 0.061, 2.1), (H["knee"], 0.060, 0.056, 0.058, 2.2),
        (H["knee"] - 0.035, 0.052, 0.060, 0.055, 2.1),                                                 # knee x3
        (0.440, 0.045, 0.076, 0.056, 2.0), (0.370, 0.043, 0.078, 0.055, 2.0), (0.280, 0.040, 0.060, 0.045, 2.0),
        (0.185, 0.036, 0.044, 0.036, 2.0), (0.125, 0.033, 0.036, 0.034, 2.0), (0.092, 0.035, 0.040, 0.036, 2.0),
    ]
    for z, rf, rb, rw, e in st:
        c = at(z)
        lo.ellipse(c, u, w, rf, rw, e, ru_neg=rb)
    # foot: the ring turns from horizontal to vertical (heel -> toes), u (forward) turns into "up"
    fl = L["foot"]
    feet = [   # centre y, centre z, tilt (0 = like the leg, 90 = pointing forward), up radius, side radius
        (0.016, 0.058, 35, 0.050, 0.037),
        (-0.050, 0.040, 90, 0.040, 0.047),
        (-0.125, 0.033, 90, 0.033, 0.055),
        (-0.195, 0.025, 90, 0.025, 0.050),
        (-fl + 0.040, 0.018, 90, 0.018, 0.040),
    ]
    for y, z, tilt, ru, rw in feet:
        a = math.radians(tilt)
        uu = Vector((0, -math.cos(a), math.sin(a)))       # forward turning to up
        c = Vector((side * 0.100, y, z))
        lo.ellipse(c, uu, w, ru, rw, 2.6)
    lo.cap()
    return {"hip": hip, "knee": knee, "ankle": ankle}


# ------------------------------------------------------------------------------------------- whole body
def build(bm):
    rings = build_torso(bm)
    crotch = [bm.verts.new(p) for p in (Vector((0, -0.052, 0.884)), Vector((0, 0.008, 0.872)), Vector((0, 0.070, 0.884)))]
    joints = {}
    for side in (1, -1):
        j = build_arm(bm, rings, side)
        if side > 0:
            joints.update(j)
        j = build_leg(bm, rings, crotch, side)
        if side > 0:
            joints.update(j)
    top = rings[-1]
    bm.faces.new(top)
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return joints
