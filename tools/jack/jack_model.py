"""Our own original "Jack" player body, built from code (no outside models or game files).

Units: Unreal units (about 94 per metre). Authoring frame: facing +X, the character's left = +Y, up = +Z, soles at z=0.
The exported file uses the game's frame instead (right = +Y, origin at the actor's centre, 85 units above the soles).
Bones use the same names as the game's stand-in skeleton so the mod can copy its animation onto ours; positions are
our own, chosen so the two skeletons have similar proportions and the same relaxed A-pose (arms ~23 deg down, palms down).

Look (BioShock 1's Jack, from his first-person arms): dark knit sweater with ribbed cuffs/collar/hem, dark slacks,
dark leather shoes, short dark slicked-back hair, chain tattoos round both wrists.
"""
import math
import struct
import numpy as np

FLOOR_TO_ACTOR = 85.0   # actor centre height above the soles

# ----------------------------------------------------------------------------------------------- skeleton
# name, parent name, position (authoring frame, left side; right side is mirrored)
CENTRE = [
    ("Bip01_Pelvis", None, (0.7, 0, 97.8)),
    ("Bip01_Spine", "Bip01_Pelvis", (1.2, 0, 104.1)),
    ("Bip01_Spine1", "Bip01_Spine", (1.85, 0, 113.4)),
    ("Bip01_Spine2", "Bip01_Spine1", (1.05, 0, 131.7)),
    ("bip01_neck", "Bip01_Spine2", (-3.8, 0, 142.6)),
    ("bip01_head", "bip01_neck", (-2.5, 0, 147.75)),
]
SIDE = [   # left side; "S" = L or R
    ("Bip01_S_Clavicle", "bip01_neck", (-4.5, 3.8, 142.75)),
    ("Bip01_S_UpperArm", "Bip01_S_Clavicle", (-4.2, 15.2, 140.3)),
    ("Bip01_S_Forearm", "Bip01_S_UpperArm", (-5.4, 38.3, 130.7)),
    ("Bip01_S_Hand", "Bip01_S_Forearm", (-3.5, 58.4, 122.0)),
    ("Bip01_S_Finger0", "Bip01_S_Hand", (-0.25, 59.3, 119.3)),     # thumb
    ("Bip01_S_Finger01", "Bip01_S_Finger0", (1.8, 61.1, 117.2)),
    ("Bip01_S_Finger02", "Bip01_S_Finger01", (2.9, 62.4, 115.7)),
    ("Bip01_S_Finger1", "Bip01_S_Hand", (0.65, 67.5, 117.2)),      # index
    ("Bip01_S_Finger11", "Bip01_S_Finger1", (1.0, 69.7, 115.6)),
    ("Bip01_S_Finger12", "Bip01_S_Finger11", (1.2, 71.3, 114.2)),
    ("Bip01_S_Finger2", "Bip01_S_Hand", (-1.4, 67.5, 117.5)),      # middle
    ("Bip01_S_Finger21", "Bip01_S_Finger2", (-1.1, 70.1, 115.7)),
    ("Bip01_S_Finger22", "Bip01_S_Finger21", (-0.9, 71.7, 114.4)),
    ("Bip01_S_Finger3", "Bip01_S_Hand", (-3.5, 67.3, 117.5)),      # ring
    ("Bip01_S_Finger31", "Bip01_S_Finger3", (-3.3, 69.3, 115.9)),
    ("Bip01_S_Finger32", "Bip01_S_Finger31", (-3.1, 71.0, 114.6)),
    ("Bip01_S_Finger4", "Bip01_S_Hand", (-5.3, 66.9, 117.2)),      # little
    ("Bip01_S_Finger41", "Bip01_S_Finger4", (-5.2, 68.7, 116.2)),
    ("Bip01_S_Finger42", "Bip01_S_Finger41", (-5.1, 69.9, 115.5)),
    ("Bip01_S_Thigh", "Bip01_Pelvis", (0.7, 10.5, 97.8)),
    ("Bip01_S_Calf", "Bip01_S_Thigh", (-0.55, 15.4, 53.1)),
    ("Bip01_S_Foot", "Bip01_S_Calf", (-6.8, 19.8, 11.8)),
    ("Bip01_S_Toe0", "Bip01_S_Foot", (7.4, 21.3, 3.4)),
]


def build_skeleton():
    names, parents, pos = [], [], []
    for n, p, xyz in CENTRE:
        names.append(n); parents.append(p); pos.append(xyz)
    for s, sign in (("L", 1), ("R", -1)):
        for n, p, (x, y, z) in SIDE:
            names.append(n.replace("_S_", "_%s_" % s))
            parents.append(p.replace("_S_", "_%s_" % s) if p else None)
            pos.append((x, y * sign, z))
    idx = {n: i for i, n in enumerate(names)}
    par = [idx[p] if p else -1 for p in parents]
    return names, par, np.array(pos, dtype=np.float64), idx


NAMES, PARENTS, BONEPOS, BI = build_skeleton()


def B(name):
    return BONEPOS[BI[name]]


# ----------------------------------------------------------------------------------------------- colours (sRGB)
SWEATER = (52, 56, 68, 250)   # alpha 250 = knitted (the mod draws a knit pattern on it)
RIB = (40, 43, 53, 251)       # alpha 251 = ribbed knit
TROUSERS = (56, 53, 50)
SHOE = (40, 27, 20)
SOLE = (24, 19, 16)
SKIN = (205, 156, 132)
TATTOO = (58, 62, 74)
HAIR = (38, 28, 21)
BROW = (48, 35, 26)
LIPS = (168, 108, 98)
EYE_WHITE = (205, 200, 194)
IRIS = (62, 74, 86)


def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


class Mesh:
    def __init__(self):
        self.p, self.c, self.w, self.uv, self.tris = [], [], [], [], []

    def add_vert(self, p, col, weights, uv=(0.0, 0.0)):
        """col: sRGB (r, g, b) or (r, g, b, a); a = 255 plain colour, 0 = use the face texture at uv"""
        self.p.append(np.asarray(p, dtype=np.float64)); self.c.append(tuple(col) + ((255,) if len(col) == 3 else ()))
        self.w.append(weights); self.uv.append(uv)
        return len(self.p) - 1

    def add_tri(self, a, b, c, outward_hint):
        """Adds a triangle facing away from outward_hint (a point inside the shape)."""
        pa, pb, pc = self.p[a], self.p[b], self.p[c]
        n = np.cross(pb - pa, pc - pa)
        if np.dot(n, (pa + pb + pc) / 3 - outward_hint) < 0:
            b, c = c, b
        self.tris.append((a, b, c))


def superellipse(th, e):
    c, s = math.cos(th), math.sin(th)
    return math.copysign(abs(c) ** (2 / e), c), math.copysign(abs(s) ** (2 / e), s)


def tube(m, centers, a, b, side_ref, nseg, colour_fn, weight_fn, exponent=2.0, cap0=True, cap1=True):
    """Rings around a path. a = radius along side_ref (made perpendicular to the path), b = the other radius."""
    centers = [np.asarray(c, dtype=np.float64) for c in centers]
    rings = []
    k_n = len(centers)
    for k in range(k_n):
        t = centers[min(k + 1, k_n - 1)] - centers[max(k - 1, 0)]
        t /= np.linalg.norm(t)
        s = np.asarray(side_ref, dtype=np.float64) - np.dot(side_ref, t) * t
        s /= np.linalg.norm(s)
        u = np.cross(t, s)
        ring = []
        for j in range(nseg):
            th = 2 * math.pi * j / nseg
            x, y = superellipse(th, exponent)
            p = centers[k] + s * x * a[k] + u * y * b[k]
            ring.append(m.add_vert(p, colour_fn(k, j, p), weight_fn(k, j, p)))
        rings.append(ring)
    for k in range(k_n - 1):
        hint = (centers[k] + centers[k + 1]) / 2
        for j in range(nseg):
            j2 = (j + 1) % nseg
            m.add_tri(rings[k][j], rings[k + 1][j], rings[k + 1][j2], hint)
            m.add_tri(rings[k][j], rings[k + 1][j2], rings[k][j2], hint)
    for k, on, d in ((0, cap0, 1), (k_n - 1, cap1, -1)):
        if not on:
            continue
        cen = centers[k]
        ci = m.add_vert(cen, colour_fn(k, 0, cen), weight_fn(k, 0, cen))
        hint = centers[k + d]
        for j in range(nseg):
            m.add_tri(ci, rings[k][j], rings[k][(j + 1) % nseg], hint)
    return rings


def W(*pairs):
    """weights from (bone name, amount) pairs -> normalised list of (index, weight), at most 4"""
    acc = {}
    for n, v in pairs:
        if v > 1e-4:
            acc[BI[n]] = acc.get(BI[n], 0) + v
    items = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
    tot = sum(v for _, v in items) or 1
    return [(i, v / tot) for i, v in items]


def chain_weights(points, bones, blend=3.0):
    """For a point along a limb: weight between consecutive bones, blended around each joint."""
    def f(p):
        best = None
        for i in range(len(bones) - 1):
            a, b = B(bones[i]), B(bones[i + 1])
            ab = b - a
            t = np.dot(p - a, ab) / np.dot(ab, ab)
            d = np.linalg.norm(p - (a + np.clip(t, 0, 1) * ab))
            if best is None or d < best[0]:
                best = (d, i, t, np.linalg.norm(ab))
        _, i, t, L = best
        # distance past the joint at the end of this segment
        dist_to_end = (1 - t) * L
        dist_from_start = t * L
        pairs = [(bones[i], 1.0)]
        if i + 1 < len(bones) - 1 or len(bones) == 2:
            pass
        if dist_to_end < blend:
            k = 0.5 * (1 - dist_to_end / blend)
            pairs = [(bones[i], 1 - k), (bones[i + 1], k)]
        elif dist_from_start < blend and i > 0:
            k = 0.5 * (1 - dist_from_start / blend)
            pairs = [(bones[i], 1 - k), (bones[i - 1], k)]
        if dist_to_end < 0:
            pairs = [(bones[i + 1], 1.0)]
        return W(*pairs)
    return f


# ----------------------------------------------------------------------------------------------- body parts
def torso(m):
    # z, half width (y), half depth (x), x centre
    secs = [(84, 6.0, 6.0, 0.5), (89, 11.5, 8.5, 0.5), (94.5, 15.5, 10.0, 0.6), (96.0, 18.7, 12.2, 0.8), (99, 18.4, 12.0, 0.9),
            (104, 16.6, 11.4, 1.0), (112, 15.0, 10.8, 1.5),
            (122, 15.6, 11.6, 1.6), (130, 17.0, 12.0, 1.4), (137, 18.6, 11.4, 0.4), (141.5, 18.0, 10.2, -1.6),
            (144.4, 14.0, 8.6, -2.6), (146.0, 6.4, 6.0, -2.4), (147.2, 6.0, 5.6, -2.2)]
    cen = [(x, 0, z) for z, a, b, x in secs]

    def col(k, j, p):
        z = p[2]
        if z < 95.5: return TROUSERS
        if z < 100.5 or z > 145.3: return RIB          # ribbed hem and collar
        return SWEATER

    spine = ["Bip01_Pelvis", "Bip01_Spine", "Bip01_Spine1", "Bip01_Spine2", "bip01_neck"]
    cw = chain_weights(None, spine, blend=5.0)

    def wt(k, j, p):
        base = cw(np.array([B("Bip01_Spine")[0], 0, p[2]]))
        y = abs(p[1]); side = "L" if p[1] > 0 else "R"
        k_cl = float(smooth(9, 16, y) * smooth(134, 140, p[2]))
        if p[2] < 99:   # hips follow the thighs a little
            th = float(smooth(6, 14, y) * smooth(99, 90, p[2])) * 0.5
            return W(*[(BONE_NAMES_BY_INDEX[i], v * (1 - th)) for i, v in base], ("Bip01_%s_Thigh" % side, th))
        return W(*[(BONE_NAMES_BY_INDEX[i], v * (1 - k_cl)) for i, v in base], ("Bip01_%s_Clavicle" % side, k_cl))
    tube(m, cen, [s[1] for s in secs], [s[2] for s in secs], (0, 1, 0), 32, col, wt, exponent=2.4)


BONE_NAMES_BY_INDEX = {i: n for i, n in enumerate(NAMES)}


def arm(m, side):
    sg = 1 if side == "L" else -1
    n = lambda s: "Bip01_%s_%s" % (side, s)
    ua, fa, hd = B(n("UpperArm")), B(n("Forearm")), B(n("Hand"))
    d1 = (fa - ua) / np.linalg.norm(fa - ua); d2 = (hd - fa) / np.linalg.norm(hd - fa)
    start = ua + np.array([0.3, -7.5 * sg, 0.3])
    cen = [start, ua, ua + d1 * 8, ua + d1 * 16, fa - d1 * 2, fa + d2 * 3, fa + d2 * 10, hd - d2 * 4.5, hd - d2 * 2.0, hd - d2 * 0.6]
    a = [6.0, 5.9, 5.4, 5.0, 4.4, 4.4, 4.2, 3.7, 3.6, 3.5]     # front-back
    b = [5.0, 5.2, 5.0, 4.6, 4.1, 4.0, 3.8, 3.4, 3.4, 3.3]

    def col(k, j, p):
        return RIB if k >= 7 else SWEATER
    cw = chain_weights(None, [n("Clavicle"), n("UpperArm"), n("Forearm"), n("Hand")], blend=4.0)
    tube(m, cen, a, b, (1, 0, 0), 20, col, lambda k, j, p: cw(p), cap0=False, cap1=True)


def hand(m, side):
    sg = 1 if side == "L" else -1
    n = lambda s: "Bip01_%s_%s" % (side, s)
    fa, hd = B(n("Forearm")), B(n("Hand"))
    d = (hd - fa) / np.linalg.norm(hd - fa)
    knuck = (B(n("Finger1")) + B(n("Finger4"))) / 2
    dp = (knuck - hd) / np.linalg.norm(knuck - hd)
    # wrist (skin, inside the cuff) with the chain tattoo
    wcen = [hd - d * 4.0, hd - d * 1.0, hd + dp * 1.5]

    def wcol(k, j, p):
        return TATTOO if (k == 1 and j % 3 != 0) else SKIN
    tube(m, wcen, [2.9, 2.8, 3.1], [2.4, 2.3, 2.0], (1, 0, 0), 18, wcol, lambda k, j, p: W((n("Hand"), 1)), cap0=False, cap1=False)
    # palm: wide along the forward axis (palms face down)
    pcen = [hd + dp * 0.5, hd + dp * 3.5, hd + dp * 6.5, knuck + dp * 0.4]
    tube(m, pcen, [3.2, 4.1, 4.3, 4.1], [1.9, 1.9, 1.7, 1.4], (1, 0, 0), 18, lambda k, j, p: SKIN,
         lambda k, j, p: W((n("Hand"), 1)), exponent=2.6)
    # fingers
    for f, r in (("Finger1", 0.95), ("Finger2", 1.0), ("Finger3", 0.92), ("Finger4", 0.8), ("Finger0", 1.12)):
        j0, j1, j2 = n(f), n(f + "1") if f != "Finger0" else n("Finger01"), n(f + "2") if f != "Finger0" else n("Finger02")
        p0, p1, p2 = B(j0), B(j1), B(j2)
        tip = p2 + (p2 - p1) / np.linalg.norm(p2 - p1) * (2.3 if f != "Finger0" else 2.4)
        start = p0 - (p1 - p0) / np.linalg.norm(p1 - p0) * (1.2 if f != "Finger0" else 0.5)
        cen = [start, p0, (p0 + p1) / 2, p1, (p1 + p2) / 2, p2, (p2 + tip) / 2, tip]
        rr = [r * 1.05, r, r * 0.97, r * 0.95, r * 0.9, r * 0.88, r * 0.84, r * 0.55]
        cw = chain_weights(None, [n("Hand"), j0, j1, j2], blend=0.9)

        def fw(k, j, p, cw=cw, cen=cen, j2=j2):
            return W((j2, 1)) if k >= 6 else cw(p)
        tube(m, cen, rr, [x * 0.85 for x in rr], (0, 0, 1), 10, lambda k, j, p: SKIN, fw)


def leg(m, side):
    sg = 1 if side == "L" else -1
    n = lambda s: "Bip01_%s_%s" % (side, s)
    th, ca, ft = B(n("Thigh")), B(n("Calf")), B(n("Foot"))
    d1 = (ca - th) / np.linalg.norm(ca - th); d2 = (ft - ca) / np.linalg.norm(ft - ca)
    top = th + np.array([0, -3.5 * sg, 4])
    hem = ca + d2 * (np.linalg.norm(ft - ca) - 2.5)
    cen = [top, th, th + d1 * 14, th + d1 * 30, ca - d1 * 1, ca + d2 * 12, ca + d2 * 26, hem]
    a = [9.0, 9.4, 8.6, 7.2, 6.4, 6.2, 5.9, 5.9]    # side-side (slacks: fairly straight)
    b = [9.0, 9.6, 8.8, 7.4, 6.6, 6.4, 6.2, 6.4]
    cw = chain_weights(None, [n("Thigh"), n("Calf"), n("Foot")], blend=4.0)

    def wt(k, j, p):
        if k == 0:
            return W((n("Thigh"), 0.6), ("Bip01_Pelvis", 0.4))
        return cw(p)
    tube(m, cen, a, b, (0, 1, 0), 22, lambda k, j, p: TROUSERS, wt, cap0=False, cap1=True)


def shoe(m, side):
    sg = 1 if side == "L" else -1
    n = lambda s: "Bip01_%s_%s" % (side, s)
    ft = B(n("Foot"))
    y0 = ft[1]
    # x, half width, half height, centre height
    secs = [(-12.0, 3.5, 3.4, 3.9), (-8.0, 4.1, 5.6, 6.6), (-2.0, 4.5, 4.9, 5.4), (4.0, 4.9, 3.5, 3.7),
            (8.5, 4.8, 2.8, 3.0), (12.0, 4.0, 2.3, 2.5), (14.6, 2.3, 1.5, 1.9)]
    cen = [(x, y0 + sg * 0.08 * (x + 12), zc) for x, a, b, zc in secs]

    def col(k, j, p):
        return SOLE if p[2] < 1.0 else SHOE

    def wt(k, j, p):
        t = float(smooth(2.0, 7.0, p[0]))
        return W((n("Foot"), 1 - t), (n("Toe0"), t))
    tube(m, cen, [s[1] for s in secs], [s[2] for s in secs], (0, 1, 0), 20, col, wt, exponent=3.0)


def neck(m):
    cen = [(-3.0, 0, 142.0), (-2.2, 0, 147.0), (-0.8, 0, 152.5)]
    tube(m, cen, [5.2, 5.0, 5.0], [5.6, 5.3, 5.2], (0, 1, 0), 20, lambda k, j, p: SKIN,
         lambda k, j, p: W(("bip01_neck", 1 - float(smooth(145, 151, p[2]))), ("bip01_head", float(smooth(145, 151, p[2])))),
         cap0=False, cap1=False)


HEAD_C = np.array([1.2, 0.0, 159.0])
HEAD_R = np.array([9.6, 7.8, 11.0])


def head_point(th, ph, extra=0.0):
    """th: angle round the head (0 = face, +pi/2 = left), ph: from the top (0) to the bottom (pi)."""
    dx, dy, dz = math.sin(ph) * math.cos(th), math.sin(ph) * math.sin(th), math.cos(ph)
    p = HEAD_C + np.array([dx * HEAD_R[0], dy * HEAD_R[1], dz * HEAD_R[2]])
    z = p[2] - HEAD_C[2]
    front = max(0.0, math.cos(th))
    # jaw: a bit narrower towards the chin, square-ish chin pushed forward; skull tucks in at the nape
    if z < -2:
        t = min(1.0, (-2 - z) / 9.0)
        p[1] = HEAD_C[1] + (p[1] - HEAD_C[1]) * (1 - 0.20 * t * t)
        if dx < 0:
            p[0] = HEAD_C[0] + (p[0] - HEAD_C[0]) * (1 - 0.40 * t)
        else:
            p[0] += 1.0 * t * front ** 2
    if z < -8.5:   # flatten the underside of the chin
        p[2] += (-8.5 - z) * 0.45
    a = math.atan2(math.sin(th), math.cos(th))
    out = 0.0
    # nose: a ridge from between the eyes to the tip, then tucked under
    prof = smooth(1.2, -3.2, z) * (1 - smooth(-3.4, -4.5, z))
    out += 2.0 * prof * math.exp(-(a / (0.085 + 0.05 * smooth(-1, -3.8, z))) ** 2)
    # brow ridge, cheekbones
    out += 0.6 * math.exp(-((abs(a) - 0.33) / 0.30) ** 2 - ((z - 1.9) / 0.9) ** 2)
    out += 0.5 * math.exp(-((abs(a) - 0.62) / 0.22) ** 2 - ((z + 1.6) / 1.4) ** 2)
    # eye sockets
    out -= 0.8 * math.exp(-((abs(a) - 0.36) / 0.15) ** 2 - ((z - 0.35) / 1.0) ** 2)
    # lips and the dip above the chin
    out += 0.55 * math.exp(-(a / 0.30) ** 2 - ((z + 5.7) / 0.9) ** 2)
    out -= 0.35 * math.exp(-(a / 0.35) ** 2 - ((z + 7.0) / 0.6) ** 2)
    # ears
    out += 1.6 * math.exp(-((abs(a) - 1.62) / 0.11) ** 2 - ((z + 0.5) / 2.4) ** 2)
    r = np.array([dx, dy * 0.9, dz * 0.4]); r /= np.linalg.norm(r)
    return p + r * (out + extra)


def hair_amount(th, z):
    """0 = no hair, 1 = full hair. Hairline: forehead, temples, above the ears, nape."""
    a = np.abs(np.arctan2(np.sin(th), np.cos(th)))
    line = 7.0 - 2.0 * smooth(0.25, 0.75, a) - 4.5 * smooth(0.9, 1.4, a) - 3.0 * smooth(1.8, 2.4, a)
    return smooth(line - 0.5, line + 0.5, z)


def face_texture(w=1024, h=512, ss=2):
    """The head's colours painted at high resolution (u = round the head from the back, v = top to bottom)."""
    W2, H2 = w * ss, h * ss
    u = (np.arange(W2) + 0.5) / W2
    v = (np.arange(H2) + 0.5) / H2
    th = -math.pi + 2 * math.pi * u[None, :]
    ph = math.pi * v[:, None]
    z = HEAD_R[2] * np.cos(ph) + 0 * th
    a = np.arctan2(np.sin(th), np.cos(th)) + 0 * ph
    aa = np.abs(a)
    col = np.zeros((H2, W2, 3)); col[:] = np.array(SKIN, dtype=np.float64)

    def mix(mask, c):
        m = np.clip(mask, 0, 1)[..., None]
        col[:] = col * (1 - m) + np.array(c, dtype=np.float64) * m
    # skin variation: warmer cheeks and nose, a faint shave shadow on the jaw and upper lip
    mix(0.18 * np.exp(-((aa - 0.55) / 0.25) ** 2 - ((z + 2.2) / 1.8) ** 2), (205, 120, 110))
    mix(0.15 * np.exp(-(aa / 0.1) ** 2 - ((z + 2.5) / 1.5) ** 2), (210, 125, 115))
    mix(0.22 * smooth(-4.6, -7.0, z) * smooth(1.35, 0.9, aa) * (1 - np.exp(-(aa / 0.22) ** 2 - ((z + 5.7) / 0.7) ** 2)), (120, 105, 100))
    # eyes (almond), irises, upper lid line
    ex, ez = (aa - 0.36) * 7.8, z - 0.35
    eye = 1 - ((ex / 1.35) ** 2 + (ez / (0.62 * np.clip(1 - (ex / 1.35) ** 2, 0, 1) ** 0.5 + 1e-3)) ** 2)
    mix(smooth(-0.15, 0.15, eye), EYE_WHITE)
    ir = np.sqrt(ex ** 2 + ez ** 2)
    mix(smooth(-0.15, 0.15, eye) * smooth(0.62, 0.5, ir), IRIS)
    mix(smooth(-0.15, 0.15, eye) * smooth(0.27, 0.18, ir), (18, 16, 16))
    lid = np.exp(-((ez - 0.62 * np.clip(1 - (ex / 1.4) ** 2, 0, 1) ** 0.5) / 0.13) ** 2) * (np.abs(ex) < 1.5)
    mix(0.8 * lid, (45, 32, 28))
    # eyebrows: thicker near the nose, arched
    t = np.clip((aa - 0.13) / 0.5, 0, 1)
    bz = 2.05 + 0.35 * np.sin(t * math.pi * 0.85)
    brow = smooth(0.12, 0.16, aa) * smooth(0.66, 0.6, aa) * smooth(0.42 - 0.18 * t, 0.28 - 0.18 * t, np.abs(z - bz))
    mix(0.9 * brow, BROW)
    # lips and the line between them
    lipw = 0.23 * (1 - 0.0 * z)
    upper = smooth(lipw, lipw - 0.04, aa) * smooth(-5.05, -5.25, z) * smooth(-5.75, -5.6, z)
    lower = smooth(lipw - 0.02, lipw - 0.07, aa) * smooth(-5.6, -5.75, z) * smooth(-6.45, -6.2, z)
    mix(0.85 * upper + 0.75 * lower, LIPS)
    mix(0.7 * smooth(lipw, lipw - 0.05, aa) * np.exp(-((z + 5.65) / 0.09) ** 2), (95, 55, 50))
    # nostrils
    mix(0.6 * np.exp(-((aa - 0.07) / 0.03) ** 2 - ((z + 3.9) / 0.25) ** 2), (90, 55, 48))
    # scalp under the hair
    mix(hair_amount(th, z), HAIR)
    img = col.reshape(h, ss, w, ss, 3).mean(axis=(1, 3))
    return np.clip(img, 0, 255).astype(np.uint8)


def head(m):
    nt, nph = 96, 72
    def grid_of(extra_fn, colour, weight_fn, use_tex):
        g = []
        for i in range(nph + 1):
            ph = math.pi * i / nph
            row = []
            for j in range(nt + 1):
                th = -math.pi + 2 * math.pi * j / nt
                p0 = head_point(th, ph)
                z = p0[2] - HEAD_C[2]
                p = head_point(th, ph, extra_fn(th, z)) if extra_fn else p0
                c = (255, 255, 255, 0) if use_tex else colour
                row.append(m.add_vert(p, c, weight_fn(z), (j / nt, i / nph)))
            g.append(row)
        for i in range(nph):
            for j in range(nt):
                if i > 0: m.add_tri(g[i][j], g[i + 1][j], g[i + 1][j + 1], HEAD_C)
                if i < nph - 1: m.add_tri(g[i][j], g[i + 1][j + 1], g[i][j + 1], HEAD_C)
    neckw = lambda z: W(("bip01_head", float(smooth(-11, -8, z))), ("bip01_neck", 1 - float(smooth(-11, -8, z))))
    grid_of(None, None, neckw, True)
    # hair: a shell that lies inside the head where there is no hair, so the hairline is a clean curve;
    # thicker on top, swept back, a little lift at the front
    def thick(th, z):
        h = float(hair_amount(th, z))
        a = math.atan2(math.sin(th), math.cos(th))
        top = 1 - smooth(9.0, 10.8, z)   # same thickness all round at the crown (no spike)
        return -0.6 + h * (0.95 + 1.0 * smooth(2, 10, z) + 0.8 * math.exp(-(a / 0.55) ** 2) * smooth(5, 9, z) * top)
    grid_of(thick, HAIR, lambda z: W(("bip01_head", 1)), False)


def build():
    m = Mesh()
    torso(m)
    neck(m)
    head(m)
    for s in ("L", "R"):
        arm(m, s); hand(m, s); leg(m, s); shoe(m, s)
    P = np.array(m.p)
    T = np.array(m.tris, dtype=np.int64)
    # smooth normals
    N = np.zeros_like(P)
    fn = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    for k in range(3):
        np.add.at(N, T[:, k], fn)
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    return m, P, N, T


def export(path, m, P, N, T, tex):
    """JBM1 file for the mod (game frame: right = +Y, origin at the actor centre)."""
    used = sorted({i for w in m.w for i, _ in w})
    with open(path, "wb") as f:
        f.write(b"JBM1"); f.write(struct.pack("<I", 2))
        f.write(struct.pack("<I", len(NAMES)))
        for i, n in enumerate(NAMES):
            x, y, z = BONEPOS[i]
            f.write(n.encode("ascii").ljust(32, b"\0"))
            f.write(struct.pack("<i3f", PARENTS[i], x, -y, z - FLOOR_TO_ACTOR))
        f.write(struct.pack("<I", len(P)))
        for v in range(len(P)):
            x, y, z = P[v]; nx, ny, nz = N[v]
            r, g, b, al = m.c[v]; tu, tv = m.uv[v]
            ws = list(m.w[v]) + [(0, 0.0)] * (4 - len(m.w[v]))
            q = [int(round(w * 255)) for _, w in ws]
            q[0] += 255 - sum(q)
            f.write(struct.pack("<3f3f2f4B4B4B", x, -y, z - FLOOR_TO_ACTOR, nx, -ny, nz, tu, tv, r, g, b, al,
                                *[i for i, _ in ws], *q))
        f.write(struct.pack("<I", len(T) * 3))
        for a, b, c in T:
            f.write(struct.pack("<3I", a, c, b))   # mirrored frame: reverse the winding
        th, tw = tex.shape[:2]
        f.write(struct.pack("<II", tw, th))
        rgba = np.concatenate([tex, np.full((th, tw, 1), 255, np.uint8)], axis=2)
        f.write(rgba.tobytes())
    return used
