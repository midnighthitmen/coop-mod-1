"""(Copied into the co-op mod from our own twitch-project head builder, scripts/zombie/head_cage.py - our own
code; Jack's changes are applied from head.py, this file only gained the LIP_UP / LIP_LO dials.)

New zombie head, built the way game/film artists box-model a head (fresh start, Dec 2026).

A low-poly CAGE of hand-placed points, joined into four-sided faces:
  * a grid of rows (heights) x columns (around the head) placed from measured blueprint tables
    (cross-sections for the skull/back of head, a hand-typed depth table for the face);
  * square holes cut in that grid where the eyes, mouth and nostrils go, each filled with rings
    of faces that circle the feature like real facial muscles (orbicularis loops). The inner
    rings are placed explicitly from feature measurements (eyelids resting on a 24 mm eyeball,
    lips with a vermilion border and Cupid's bow, nostril pockets).
Blender's subdivision surface then smooths the cage; creased edges keep lid margins, the lip
border and nostril rims crisp.

Units: millimetres. Face looks toward -Y, +Z up, +X = character's left. Origin: ear-canal
(porion) height ~ z=-3, y=0 at the ear canal. Pure python + numpy (no Blender needed), so it can
be checked outside Blender. Measurements: Farkas adult male norms (en-en 32, ex-ex 90, fissure
30x10, al-al 35, ch-ch 51, n-sn 53, sn-sto 21, sto-me 50, head length 196, breadth 152).
"""
import math
import numpy as np

# ------------------------------------------------------------------ grid rows (z, mm)
ROWS = [-160, -145, -132, -127, -122, -117, -112, -101, -90, -80, -72, -66, -60, -52,
        -50, -48, -46, -44, -42, -40, -38, -36, -34, -32, -30, -28, -26, -19, -12, -3, 6, 15, 24, 33, 43, 55, 68, 82, 95, 106, 114, 119]
POLE = (0.0, 7.0, 122.5)                    # crown point

# cross-sections for the skull / neck (back and sides): z, half-width a, front y, widest y, back y
BASE = [   # forehead slopes back over the crown; neck leans forward (throat and nape move forward going down)
    (-200, 64, -76, -26, 48), (-180, 62, -70, -22, 51), (-160, 61, -57, -17, 54), (-145, 61, -54, -14, 58),
    (-132, 59, -54, -13, 58.5), (-122, 56, -70, -12, 58), (-112, 55, -84, -12, 57), (-101, 54, -86, -13, 57),
    (-90, 60, -88, -15, 56), (-80, 61, -90, -15, 55), (-72, 61, -92, -14, 54), (-66, 62, -93, -13, 54),
    (-60, 63, -94, -12, 54), (-52, 64, -95, -11, 56), (-46, 65, -95, -10, 58), (-42, 65.5, -95, -9, 61),
    (-38, 66, -96, -8, 64), (-33, 67, -96, -6, 68), (-26, 68, -97, -4, 73), (-19, 69, -97, -2, 78),
    (-12, 70, -96, 0, 83), (-3, 71, -95, 2, 86), (6, 71.5, -94, 3, 91), (15, 72.5, -96, 4, 95),
    (24, 74, -98, 5, 98), (33, 75.5, -98.5, 5, 99.5), (43, 76.5, -98, 5, 99.5), (55, 76.5, -95.5, 5, 98),
    (68, 75, -91, 5, 94), (82, 71, -83, 5, 87), (95, 63, -71, 6, 77), (106, 52, -56, 7, 64),
    (114, 38, -40, 7, 49), (119, 24, -25, 7, 33), (124, 4, -4, 7, 10),
]

# columns: front ones sit at a fraction of the local half-width, back ones at an angle
F_FRONT = [0, .031, .062, .092, .123, .150, .178, .218, .26, .342, .425, .507, .589, .671, .753, .836, .904, .958, 1.0]  # 0..16
N_BACK = 7                                                                                 # 14..20
NH = len(F_FRONT) + N_BACK            # 21 half-columns (0 = front midline, 20 = back midline)
NC = 2 * (NH - 1)                     # 40 columns all the way round

# face depth table (y, mm) - the hand-made blueprint of the face. Rows = TAB_Z, columns = TAB_X.
TAB_X = [0, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60]
TAB = {
    43: [-97.6, -97.4, -96.9, -96, -94.9, -93.4, -91.5, -89.2, -86.5, -83.4, -79.7, -75.4, -70.3],
    33: [-99.5, -99.3, -98.8, -97.8, -96.6, -95.2, -93.4, -91, -88, -84.5, -80.5, -75.5, -69.5],
    24: [-99, -98.7, -98, -96.5, -95, -93.8, -92.3, -90, -87, -83, -78, -72.5, -66],
    15: [-97, -96.3, -94.5, -90, -88, -87, -86, -84.5, -82, -78, -72, -65.5, -59.5],
    6: [-92.5, -91.5, -87.5, -80, -80, -80, -80, -79, -77, -73, -68, -62.5, -55],
    -3: [-96, -94, -88.5, -84.5, -83, -82.5, -82, -80.5, -78, -74, -69, -63, -57],
    -12: [-101, -98.5, -91.5, -88, -88, -87.5, -86.5, -84.5, -82, -78, -73, -67, -60.5],
    -19: [-106, -103, -94.5, -91, -91.2, -91, -90, -88.5, -86, -82, -77, -71, -64],
    -26: [-110.8, -108, -98, -94, -93.4, -93.2, -92, -90, -87, -83, -78, -72, -65],
    -33: [-117.5, -115, -103.5, -99.5, -93.8, -93.8, -92.4, -90, -86.5, -82.5, -77.5, -71.5, -64.5],
    -38: [-117.5, -115.5, -106.5, -102.5, -93.8, -93.8, -92.4, -89.5, -86, -82, -77, -71, -64],
    -42: [-112, -109, -105, -102, -93.6, -93.5, -92, -89, -85.5, -81.5, -76.5, -70.5, -63.5],
    -46: [-101.5, -101, -99, -97, -93.2, -93.2, -91.5, -88.5, -85, -81, -76, -70, -63],
    -52: [-100.5, -101.5, -100, -98, -96, -93.8, -91, -88, -84.5, -80.5, -75.5, -69.5, -62.5],
    -60: [-103, -102.6, -101.4, -99.4, -97, -94, -90.5, -87, -83.5, -79.5, -74.5, -68.5, -61.5],
    -66: [-98, -97.6, -96.6, -95, -93, -90.5, -88.5, -86, -82.5, -78.5, -73.5, -67.5, -60.5],
    -72: [-100, -99.6, -98.5, -96.8, -94.5, -91.5, -88.5, -85.5, -82, -78, -73, -67, -60],
    -80: [-95, -94.8, -94, -92.8, -91, -89, -86.5, -83.5, -80, -76, -71, -65, -58],
    -90: [-90, -89.8, -89.2, -88.2, -86.8, -85, -82.5, -79.5, -75.5, -70.5, -64, -56, -47],
    -101: [-95.5, -95, -93.8, -91.8, -89, -85.5, -81.5, -76.5, -70.5, -63, -54, -43, -31],
    -112: [-90, -89.5, -88, -85.5, -82, -77, -71, -63, -54, -45, -35, -24, -12],
    -117: [-84, -83.5, -82, -79.5, -76, -71, -65, -58, -50, -41.5, -32, -21, -10],
    -122: [-70, -69.5, -68, -65, -61, -56, -50, -44, -37, -30, -20, -10, 0],
    -127: [-58, -57.6, -56.5, -55, -52.5, -49.5, -45.5, -41, -35.5, -29, -19, -9, 1],
    -132: [-52, -51.8, -51, -50, -48, -45.5, -42.5, -38.5, -34, -28, -18, -8, 2],
    -145: [-50, -49.8, -49.2, -48, -46.5, -44, -41, -37, -32, -26, -16, -6, 4],
}

# feature placement (right-hand / +X side; mirrored)
EYE_C = np.array([32.0, -70.0, 11.0])       # eyeball centre
EYE_R = 12.0                                # 24 mm globe
EYE_IN = (16.5, 9.0)                        # inner canthus (x, z)
EYE_OUT = (46.0, 12.5)                      # outer canthus, +3.5 mm canthal tilt
MOUTH_W = 25.5                              # half mouth width (cheilion x); ch-ch 51 mm = NIOSH men mean
MOUTH_Z = -66.0                             # stomion height
LIP_UP = 1.0                                # upper / lower lip fullness (1 = average adult man)
LIP_LO = 1.0
LIP_PART = 0.0                              # mm each lip pulls away from the mouth line (zombie: dried, retracted)

# holes in the grid: (z0, z1, halfcol0, halfcol1); z = grid row heights, cols = grid line indices
EYE_HOLE = (-19, 33, 6, 14)                  # z -19..33, x ~13..54
MOUTH_HOLE = (-80, -52, -11, 11)                 # z -80..-52, spans the midline
NOSTRIL_HOLE = (-44, -40, 2, 5)                 # on the nose underside after nose_project, x ~4..10


def _ss(t):
    t = min(max(t, 0.0), 1.0)
    return t * t * (3 - 2 * t)


def pchip(xk, yk, x):
    """smooth monotone cubic through the points (no overshoot) - keeps the blueprint curves smooth"""
    xk = np.asarray(xk, float); yk = np.asarray(yk, float)
    if x <= xk[0]:
        return float(yk[0])
    if x >= xk[-1]:
        return float(yk[-1])
    h = np.diff(xk); dl = np.diff(yk) / h
    m = np.zeros_like(yk)
    for i in range(1, len(xk) - 1):
        if dl[i - 1] * dl[i] > 0:
            w1, w2 = 2 * h[i] + h[i - 1], h[i] + 2 * h[i - 1]
            m[i] = (w1 + w2) / (w1 / dl[i - 1] + w2 / dl[i])
    m[0], m[-1] = dl[0], dl[-1]
    i = int(np.searchsorted(xk, x) - 1)
    t = (x - xk[i]) / h[i]
    t2, t3 = t * t, t * t * t
    return float((2 * t3 - 3 * t2 + 1) * yk[i] + (t3 - 2 * t2 + t) * h[i] * m[i] +
                 (-2 * t3 + 3 * t2) * yk[i + 1] + (t3 - t2) * h[i] * m[i + 1])


def base_at(z):
    zs = [b[0] for b in BASE]
    return [pchip(zs, [b[i] for b in BASE], z) for i in range(1, 5)]


_TZ = sorted(TAB)                           # ascending z


def _bump(x, z, cx, cz, rx, rz, d):
    t = math.sqrt(((x - cx) / rx) ** 2 + ((z - cz) / rz) ** 2)
    return d * 0.5 * (1 + math.cos(math.pi * t)) if t < 1 else 0.0


def _obump(x, z, cx, cz, rx, rz, ang, d):
    """like _bump but the oval is turned by ang degrees (long axis rx)"""
    c, s_ = math.cos(math.radians(ang)), math.sin(math.radians(ang))
    u, v = (x - cx) * c + (z - cz) * s_, -(x - cx) * s_ + (z - cz) * c
    return _bump(u, v, 0, 0, rx, rz, d)


def _seg(x, z, ax, az, bx, bz):
    """distance to a segment and which side (+1 below/right of a->b)"""
    vx, vz = bx - ax, bz - az
    t = min(max(((x - ax) * vx + (z - az) * vz) / (vx * vx + vz * vz), 0), 1)
    px, pz = ax + t * vx, az + t * vz
    side = 1.0 if (vx * (z - az) - vz * (x - ax)) < 0 else -1.0
    return math.hypot(x - px, z - pz), side, t


# Anatomy forms sculpted on top of the blueprint (negative = forward, mm). Each one is a named
# landmark an artist would block in; GAUNT scales the hollows for the zombie.
GAUNT = 0.35                 # living face (published norms pass 2026-12-03); 1.0 = zombie wasting


def forms(x, z):
    d = 0.0
    # cheekbone: the body of the zygoma is an oblique oval rising toward the ear, highest below
    # the outer eye corner; the medial cheek (fat pad beside the nose) is a separate soft fullness
    d += _obump(x, z, 43, -13, 18, 8.5, 22, -4.3)   # malar eminence
    dist, side, t = _seg(x, z, 33, -5, 45, -25)     # mid-cheek groove (lid-cheek / malar border)
    d += 0.55 * (1 - _ss(dist / 4.0)) * _ss(t / 0.25) * (1 - _ss((t - 0.7) / 0.3))
    # the front of the face is not a flat plate: it turns back steadily from beside the nose
    d += 2.2 * _ss((x - 16) / 26) * (1 - _ss((x - 46) / 14)) * _ss((z + 76) / 18) * (1 - _ss((z + 2) / 12))
    d += _bump(x, z, 58, -10, 12, 5, -2.5)          # zygomatic arch running back
    d += _bump(x, z, 45, -54, 17, 18, 5.0 * GAUNT)  # hollow under the cheekbone
    d += _bump(x, z, 59, 26, 9, 13, 2.8 * GAUNT)    # temple hollow
    d += _bump(x, z, 30, 19, 15, 5, 3.0 * max(GAUNT - 0.35, 0))   # sunken eye: hollow under the brow
    d += _bump(x, z, 31, 2, 14, 6, 2.2 * max(GAUNT - 0.35, 0))    # sunken eye: hollow below the lower lid
    d += _bump(x, z, 50, 52, 7, 22, -1.6)           # temporal ridge (forehead turns to side)
    d += _bump(x, z, 31, 29, 19, 6, -2.2)           # brow ridge over each eye
    d += _bump(x, z, 0, 22, 11, 7, -1.2)            # glabella
    d += _bump(x, z, 0, -106, 18, 11, -4.2)         # chin (mental protuberance)
    d += _bump(x, z, 12, -109, 7, 6, -1.0)          # chin tubercles (square male chin)
    d += _bump(x, z, 0, -66, 36, 24, -0.9)          # mouth barrel over the teeth
    d += _bump(x, z, 53, -82, 9, 10, -2.2)          # jaw angle / masseter
    # nasolabial fold: crease from the nose wing down past the mouth corner, cheek rolls over it
    dist, side, t = _seg(x, z, 19.5, -38, 31, -71)
    d += 1.3 * (1 - _ss(dist / 2.8)) * _ss(t / 0.15) * (1 - _ss((t - 0.85) / 0.15))
    if side < 0:                                    # lateral side = cheek fat
        d += -0.5 * (1 - _ss(abs(dist - 4.5) / 4.5)) * _ss(t / 0.25) * (1 - _ss((t - 0.8) / 0.2))
    # jaw line: below the mandible border the surface tucks back toward the neck
    dist, side, t = _seg(x, z, 57, -84, 12, -116)
    if side < 0 and x > 4:                          # side<0 = below the a->b line
        d += 5.5 * _ss(dist / 7.0) * (1 - _ss((dist - 12) / 16)) * _ss((x - 4) / 12.0)
    elif side > 0:                                  # bone edge just above the border
        d += -0.6 * (1 - _ss(dist / 6.0)) * _ss((x - 4) / 12.0)
    # philtrum: two ridges from the nose to the lip with a shallow groove between, widening downward
    if -57 < z < -45:
        u = (-46 - z) / 10.0
        fade = _ss((z + 57) / 3.0) * _ss((-45 - z) / 1.5)
        cx = 3.2 + 2.0 * min(max(u, 0), 1)
        d += fade * (0.9 * math.exp(-(x / 1.8) ** 2) - 0.8 * math.exp(-((x - cx) / 1.6) ** 2))
    # under the eye: tear-trough groove, lower-lid bulge above it, cheek fat below
    dist, side, t = _seg(x, z, 17, 1, 37, -9)
    d += 1.1 * (1 - _ss(dist / 3.0)) * _ss(t / 0.2) * (1 - _ss((t - 0.8) / 0.2))
    d += _bump(x, z, 32, -16, 15, 9, -0.6)          # cheek fat under the tear trough
    return d


# ---- the nose, built from parts (like a sculptor blocks it): bridge, rounded tip with two domes,
# the wings (alae), the column between the nostrils. Smooth union, forward = smaller y.
def _smin(a, b, k):
    h = max(k - abs(a - b), 0.0) / k
    return min(a, b) - h * h * k * 0.25


def _ell_front(x, z, c, r):
    t = 1 - ((x - c[0]) / r[0]) ** 2 - ((z - c[2]) / r[2]) ** 2
    return c[1] - r[1] * math.sqrt(t) if t > 0 else 1e3


NOSE_Z = [-31, -28, -24, -18, -12, -6, 0, 6, 12]          # ascending for pchip
NOSE_Y = [-112.5, -110.8, -108.4, -104.9, -101.6, -98.4, -95.4, -92.6, -91.0]


def nose_y(x, z):
    ax = abs(x)
    y = 1e3
    if z > -32:
        H = pchip(NOSE_Z, NOSE_Y, z)
        r = 2.4 + 1.2 * _ss((z + 14) / -14)            # rounder low on the bridge
        sl = 1.45 - 0.35 * _ss((z - 2) / 8)            # sides gentler up at the root
        y = H + sl * (math.sqrt(ax * ax + r * r) - r)
    tip = _ell_front(ax, z, (0, -108.8, -35.2), (10.5, 9.8, 7.6))
    dome = _ell_front(ax, z, (2.9, -113.0, -35.6), (5.6, 6.0, 6.2))    # tip points ~5.8 mm apart (norm 5-6)
    tip = _smin(tip, dome, 3.5)
    y = _smin(y, tip, 5.0)
    col = _ell_front(ax, z, (0, -104.5, -42.4), (3.4, 6.5, 3.0))
    y = _smin(y, col, 3.0)
    ala = _ell_front(ax, z, (11.2, -97.6, -40.2), (6.2, 5.8, 6.2))    # al-al ~34.8 mm (Farkas men 34.7)
    y = _smin(y, ala, 3.2)              # wing grows out of the tip instead of sitting on it
    return y


ALA_C = (11.2, -40.2)


def alar_groove(x, z):
    """the crease that runs round the nose wing (over the top, down behind it to the lip)"""
    ax = abs(x)
    q = math.hypot((ax - ALA_C[0]) / 6.2, (z - ALA_C[1]) / 6.2)
    ang = math.atan2(z - ALA_C[1], ax - ALA_C[0])          # 0 = lateral, +pi/2 = top
    w = _ss((ax - 8.0) / 3.0) * (1 - _ss((-ang - 1.2) / 0.5))   # none medially or under the wing
    return 0.8 * w * math.exp(-((q - 1.05) / 0.34) ** 2)


def _table(x, z):
    col = [pchip(TAB_X, TAB[tz], x) for tz in _TZ]
    return pchip(_TZ, col, z)


def face_y_raw(x, z):
    return face_y_soft(x, z) + nose_part(x, z)


def face_y_soft(x, z):
    """everything that gets rubbed smooth: blueprint + anatomy forms (no nose)"""
    return _table(x, z) + forms(x, z)


def nose_base_part(x, z):
    """like nose_part but without the nose: the face the lower nose sits on"""
    y = _table(x, z)
    y0 = y
    wn = _ss((4 - z) / 8.0) * _ss((z + 52) / 4.0) * (1 - _ss((x - 24) / 6))
    if wn > 0:
        t = _ss((-40 - z) / 6.0)
        base = (1 - t) * _table(max(x, 20.0), z) + t * y
        y = (1 - wn) * y + wn * base
    return y - y0


# ---- the lower nose as a real 3D shape (rebuilt 2026-12-03). The old version pushed the face forward
# (a height field), which cannot have an underside, so the tip, wings and nostrils came out lumpy.
# Now the nose is a solid: rounded parts joined smoothly, sitting on the face. The grid rows in
# NOSE_BAND are then laid over the tip, under it and back to the lip, so the underside (columella,
# nostrils, wing bases) gets real faces. Sizes follow published adult-male norms (Farkas via
# Szychta 2011; 10-7-5 method, Brito 2020): al-al ~35, tip points 5-6 apart, nostrils ~14 x 8.
NOSE_BAND = (-52.0, -26.0)
NOSE_COLS = 9                    # half-columns 0..9 (x <= ~22) follow the nose
RELAX_IT = 14                    # spacing relax passes over the projected nose points
RELAX_W = 0.5


def _ell_sdf(x, y, z, c, r):
    qx, qy, qz = (x - c[0]) / r[0], (y - c[1]) / r[1], (z - c[2]) / r[2]
    return (math.sqrt(qx * qx + qy * qy + qz * qz) - 1.0) * min(r)


def nose_sdf(x, y, z):
    """negative inside the nose (x >= 0 half, mirrored)"""
    ax = abs(x)
    f = 1e3
    if z > -32:                                         # bridge, as before (it is hidden in the tip below)
        H = pchip(NOSE_Z, NOSE_Y, z)
        r = 2.4 + 1.2 * _ss((z + 14) / -14)
        sl = 1.45 - 0.35 * _ss((z - 2) / 8)
        f = H + sl * (math.sqrt(ax * ax + r * r) - r) - y
    tip = _ell_sdf(ax, y, z, (0, -108.3, -36.4), (10.5, 8.0, 7.6))
    dome = _ell_sdf(ax, y, z, (2.9, -110.3, -36.8), (5.6, 6.0, 6.2))
    tip = _smin(tip, dome, 3.5)
    f = _smin(f, tip, 5.0)
    col = _ell_sdf(ax, y, z, (0, -104.0, -44.6), (3.6, 7.0, 2.6))      # columella ~7 mm wide, near level (nasolabial ~95-100)
    f = _smin(f, col, 3.0)
    # side wall of the lower nose: carries the bridge's sides down over the top of the wing, so there
    # is no trench between the bridge and the wing (that trench + the wing's top made a sideways fin)
    side = _ell_sdf(ax, y, z, (8.0, -98.5, -34.5), (9.5, 6.5, 6.0))
    f = _smin(f, side, 4.0)
    return f


def ala_sdf(x, y, z):
    """the nose wing: a curved lobe, longer front-to-back than it is wide, its front end tilted up
    toward the tip (outer edge at x ~17.4 -> wings ~35 mm across)"""
    a = math.radians(15.0)
    dy, dz = y - (-97.5), z - (-41.8)
    u = -dy * math.cos(a) + dz * math.sin(a)          # along the wing, forward-up
    v = dy * math.sin(a) + dz * math.cos(a)
    qx, qu, qv = (abs(x) - 13.0) / 4.4, u / 7.5, v / 6.0
    return (math.sqrt(qx * qx + qu * qu + qv * qv) - 1.0) * 4.4


def lower_nose_f(x, z, y):
    """the whole surface in the band: face without nose, joined with the nose, wing crease cut in"""
    fb = face_nonose(abs(x), z)
    near_face = _ss((y - (fb - 7.0)) / 3.0)
    # nose joins the face softly; the wing joins both with a tighter blend, which makes the crease
    # round the wing (where it meets the cheek and the side of the tip) without cutting a groove
    return _smin(_smin(fb - y, nose_sdf(x, y, z), 6.0), ala_sdf(x, y, z), 5.0) + 0.0 * near_face


NOSE_O = np.array([0.0, -95.0, -39.0])     # a point inside the lower nose (behind it, in the face)


def nose_project(p):
    """move a grid point onto the 3D nose along a line through it: near the middle the line points
    out from NOSE_O (so the rows low on the face wrap under the nose), toward the cheek it turns
    straight forward. Only searches close to the point; keeps the point if nothing is found."""
    p = np.array(p, dtype=float)
    w = 1 - _ss((abs(p[0]) - 9.0) / 8.0)
    rad = (p - NOSE_O) / np.linalg.norm(p - NOSE_O)
    d = w * rad + (1 - w) * np.array([0.0, -1.0, 0.0])
    d /= np.linalg.norm(d)
    f = lambda t: lower_nose_f(p[0] + t * d[0], p[2] + t * d[2], p[1] + t * d[1])
    t = 14.0
    while t > -14.0 and f(t) > 0:
        t -= 0.2
    if t <= -14.0:
        return p
    lo_, hi_ = t, t + 0.2
    for _ in range(18):
        m = 0.5 * (lo_ + hi_)
        if f(m) > 0:
            hi_ = m
        else:
            lo_ = m
    return p + lo_ * d


def nose_part(x, z):
    """the nose's difference from the blueprint, kept crisp"""
    y = _table(x, z)
    y0 = y
    wn = _ss((4 - z) / 8.0) * _ss((z + 52) / 4.0) * (1 - _ss((x - 24) / 6))
    if wn > 0:
        # the face without a nose: cheek level carried in to the midline, the upper lip below
        t = _ss((-40 - z) / 6.0)
        base = (1 - t) * _table(max(x, 20.0), z) + t * y
        y = (1 - wn) * y + wn * (_smin(base, nose_y(x, z), 6.0) + alar_groove(x, z))
    return y - y0


# The blueprint + forms are rubbed smooth like clay: a soft blur everywhere except the nose and the
# eyelid openings, which stay crisp. Sampled on a 1 mm raster.
_R = {}


def _raster():
    if "y" in _R:
        return _R
    xs = np.arange(0.0, 66.0, 1.0)
    zs = np.arange(-152.0, 52.0, 1.0)
    Y = np.array([[face_y_soft(x, z) for x in xs] for z in zs])
    N = np.array([[nose_part(x, z) for x in xs] for z in zs])
    # the nose parts are ellipsoids whose edges are cliffs; a light blur (sigma 1.3 mm) rounds every
    # edge where two parts meet, so the nose reads as one form, not a fist of knuckles
    kn = np.exp(-0.5 * (np.arange(-4, 5) / 1.3) ** 2); kn /= kn.sum()
    Np = np.concatenate([N[:, :0:-1], N], 1)
    Np = np.apply_along_axis(lambda r: np.convolve(np.pad(r, 4, mode="edge"), kn, "valid"), 1, Np)
    Np = np.apply_along_axis(lambda c: np.convolve(np.pad(c, 4, mode="edge"), kn, "valid"), 0, Np)
    N = Np[:, len(xs) - 1:]
    pad = np.concatenate([Y[:, :0:-1], Y], 1)               # mirror across the midline
    sig = 4.0
    k = np.exp(-0.5 * (np.arange(-10, 11) / sig) ** 2); k /= k.sum()
    B = np.apply_along_axis(lambda r: np.convolve(np.pad(r, 10, mode="edge"), k, "valid"), 1, pad)
    B = np.apply_along_axis(lambda c: np.convolve(np.pad(c, 10, mode="edge"), k, "valid"), 0, B)
    B = B[:, len(xs) - 1:]
    X, Z = np.meshgrid(xs, zs)
    eye = np.clip(1 - np.hypot((X - 31) / 18, (Z - 12) / 9), 0, 1) ** 0.5
    chin = np.clip(1 - np.hypot(X / 22, (Z + 112) / 10), 0, 1) * 0.6   # keep the chin's lower edge crisp
    keep = np.maximum(eye, chin)
    NB = np.array([[nose_base_part(x, z) for x in xs] for z in zs])
    _R.update(xs=xs, zs=zs, y=keep * Y + (1 - keep) * B + N, nb=keep * Y + (1 - keep) * B + NB)
    return _R


def face_nonose(x, z):
    return face_y(x, z, "nb")


def face_y(x, z, key="y"):
    R = _raster()
    xs, zs, Y = R["xs"], R["zs"], R[key]
    fx = min(max(x - xs[0], 0), len(xs) - 1.001)
    fz = min(max(z - zs[0], 0), len(zs) - 1.001)
    i, j = int(fx), int(fz)
    tx, tz = fx - i, fz - j
    return float((Y[j, i] * (1 - tx) + Y[j, i + 1] * tx) * (1 - tz) +
                 (Y[j + 1, i] * (1 - tx) + Y[j + 1, i + 1] * tx) * tz)


def side_forms(y, z):
    """sideways (x) push for the side of the head: ramus of the jaw, its corner, hollow behind it"""
    d = 0.0
    d += _bump(y, z, -12, -94, 12, 9, 1.3)           # jaw corner (gonion)
    d += _bump(y, z, -16, -66, 10, 22, 0.9)          # ramus / masseter
    d += _bump(y, z, 6, -58, 8, 16, -2.2)            # hollow behind the jaw, under the ear
    d += _bump(y, z, -6, -114, 26, 12, -1.5)         # neck narrower under the jaw
    return d


def grid_point(z, h):
    """3D point (x>=0) of half-column h at height z."""
    a, yf, ym, yb = base_at(z)
    if h < len(F_FRONT):
        f = F_FRONT[h]
        x = a * f
        y = ym + (yf - ym) * math.sqrt(max(1 - f * f, 0))
        # face blueprint takes over in front
        wx = 1.0 - _ss((x - min(42.0, 0.66 * a)) / max(0.97 * a - min(42.0, 0.66 * a), 1e-3))
        if z > 33:
            wz = 1.0 - _ss((z - 33) / 14.0)
        elif z < -132:
            wz = 1.0 - _ss((-132 - z) / 16.0)
        else:
            wz = 1.0
        w = wx * wz if x < 0.97 * a else 0.0
        if w > 0:
            y = w * face_y(x, z) + (1 - w) * y
        fall = 1 - _ss((x - 0.85 * a) / (0.15 * a))     # forms also reach the side of the head
        y += (1 - w) * fall * forms(x, z)
    else:
        th = math.pi / 2 + (h - len(F_FRONT) + 1) * math.pi / 2 / N_BACK
        x = a * math.sin(th)
        y = ym + (yb - ym) * (-math.cos(th))
    x += side_forms(y, z) * _ss((x - 38) / 12)
    return [x, y, z]


# ------------------------------------------------------------------ build
# ---- proportion pass: the face below the eyes was ~10 mm too long (nasion-chin 132 mm against
# ~122 mm average adult male, nose 60 mm against ~55). Everything is built at the old heights and then
# squeezed vertically: the nose band most, the mouth/chin a little, the neck just moves up.
# Masks and hair work in the unsqueezed heights through unwarp_z().
def _warp_scale(z):
    s = 1.0 - 0.11 * _ss((14 - z) / 10.0)                  # nose band: 0.89 from z 4 down
    s += 0.06 * _ss((-44 - z) / 8.0)                       # mouth/chin: 0.95 from z -52 down
    s += 0.05 * _ss((-118 - z) / 10.0)                     # neck: back to 1 below the chin
    # upper lip (nose base -> mouth line) was ~15 mm against 22.3 +- 2.1 (Farkas, adult men):
    # stretch just that band ~1.5x; nose above and lower lip/chin below keep their shape and move down
    s += 0.50 * _ss((-48 - z) / 3.0) * _ss((z + 65) / 3.0)
    return s


_WZ = np.arange(-260.0, 160.0, 0.25)
_WS = np.array([_warp_scale(z) for z in _WZ])
_WOUT = np.concatenate([[0.0], np.cumsum(0.5 * (_WS[1:] + _WS[:-1]) * 0.25)])
_WOUT += 14.0 - np.interp(14.0, _WZ, _WOUT)                  # heights above the eyes unchanged


def warp_z(z):
    return np.interp(z, _WZ, _WOUT)


def unwarp_z(z):
    return np.interp(z, _WOUT, _WZ)


def _apply_warp(cage):
    V = np.array(cage.V)
    cage.V0 = V.copy()
    cage.warp_z, cage.unwarp_z = warp_z, unwarp_z
    V[:, 2] = warp_z(V[:, 2])
    cage.V = V.tolist()


class Cage:
    def __init__(self):
        self.V = []
        self.F = []
        self.crease = {}                    # (i, j) sorted -> value
        self.groups = {}                    # name -> list of vertex ids

    def add(self, p):
        self.V.append([float(p[0]), float(p[1]), float(p[2])])
        return len(self.V) - 1

    def quad(self, a, b, c, d):
        self.F.append((a, b, c, d))

    def set_crease(self, loop, value, closed=True):
        n = len(loop)
        for k in range(n if closed else n - 1):
            e = tuple(sorted((loop[k], loop[(k + 1) % n])))
            self.crease[e] = max(self.crease.get(e, 0), value)


def col_of(j):
    """full column index 0..39 -> (half col, x sign)"""
    j %= NC
    return (j, 1.0) if j <= NH - 1 else (NC - j, -1.0)


def _rows(hole):
    z0, z1, c0, c1 = hole
    return ROWS.index(z0), ROWS.index(z1), c0, c1


def hole_cells(hole, side):
    r0, r1, c0, c1 = _rows(hole)
    cells = set()
    for r in range(r0, r1):
        for c in range(c0, c1):
            j = c if side > 0 else -(c + 1)          # mirrored cell starts at -(c+1)
            cells.add((r, j % NC))
    return cells


def hole_loop(hole, side):
    """boundary of a hole as (row, full col) pairs, starting at the middle of the low-x side
    (inner eye corner / left mouth corner), going over the top first. Returns loop, index of the
    opposite corner."""
    r0, r1, c0, c1 = _rows(hole)
    rm = (r0 + r1) // 2
    pts = [(r, c0) for r in range(rm, r1)] + [(r1, c) for c in range(c0, c1 + 1)] + \
          [(r, c1) for r in range(r1 - 1, rm - 1, -1)]
    k = len(pts) - 1
    pts += [(r, c1) for r in range(rm - 1, r0, -1)] + [(r0, c) for c in range(c1, c0 - 1, -1)] + \
           [(r, c0) for r in range(r0 + 1, rm)]
    if side < 0:
        pts = [(r, -c) for r, c in pts]
    return [(r, c % NC) for r, c in pts], k


def arc_params(P, k):
    """p in [0,1] from corner 0 to corner k, separately along the upper and the lower half"""
    n = len(P)
    p = np.zeros(n)
    up = [0] + [i for i in range(1, k + 1)]
    lo = [0] + [i for i in range(n - 1, k - 1, -1)]
    for chain in (up, lo):
        d = [0.0]
        for a, b in zip(chain[:-1], chain[1:]):
            d.append(d[-1] + math.hypot(P[b][0] - P[a][0], P[b][2] - P[a][2]))
        for i, dd in zip(chain, d):
            p[i] = dd / d[-1]
    return p


def ring_bridge(cage, outer, inner):
    n = len(outer)
    for i in range(n):
        j = (i + 1) % n
        cage.quad(outer[i], outer[j], inner[j], inner[i])


# ---------------------------------------------------------------- eye
# eyelid pose per side (1 = character's left, -1 = right), for the face shapes:
# (blink 0..1, wide 0..1, look up(+)/down(-), look out(+)/in(-), squint 0..1); empty = resting
LID = {}


def eye_lid_y(x, z, off, sx):
    """surface hugging the globe (radius R+off), with a floor so the canthi sit on the face; the lids
    also drape over the cornea's bulge (so a closing lid slides over it instead of through it)"""
    ex = EYE_C[0] * sx
    d2 = (x - ex) ** 2 + (z - EYE_C[2]) ** 2
    k = math.sqrt(max(1.0 - d2 / EYE_R ** 2, 0.0))          # same cornea profile as the eyeball mesh
    t = min(max((k - 0.80) / 0.20, 0.0), 1.0)
    off = off + EYE_R * 0.12 * t * t * (3 - 2 * t)
    y_globe = EYE_C[1] - math.sqrt(max((EYE_R + off) ** 2 - d2, 0.0))
    u = min(max((abs(x) - EYE_IN[0]) / (EYE_OUT[0] - EYE_IN[0]), 0), 1)
    floor = min(-76.5 + 5.0 * u, face_y(abs(x), z) + 3.5) - 0.4 * off
    return min(y_globe, floor)


def eye_margin(p, upper, side=1):
    b, wide, lv, lh, sq = LID.get(side, (0.0, 0.0, 0.0, 0.0, 0.0))
    # looking sideways moves the lid's highest point along with the iris (p runs inner -> outer)
    p = min(max(p + 0.07 * lh * math.sin(math.pi * p), 0.0), 1.0)
    x = EYE_IN[0] + (EYE_OUT[0] - EYE_IN[0]) * p
    z = EYE_IN[1] + (EYE_OUT[1] - EYE_IN[1]) * p
    # published men's lids: upper lid 3.5-4 mm above the pupil centre (MRD1), highest point at or
    # just temporal of the pupil; lower lid ~5.5 mm below it (MRD2), resting on the iris's lower edge
    su = math.sin(math.pi * p ** (math.log(0.5) / math.log(0.55))) ** 0.85
    sl = math.sin(math.pi * p ** (math.log(0.5) / math.log(0.62))) ** 0.9
    z_closed = z - 3.6 * sl                       # closed: the lids meet a little below the canthal line
    if upper:
        # wide +1.8 mm; the upper lid follows the eye up/down (~2.5 mm); a squint drops it ~1 mm
        z_open = z + (4.4 + 1.8 * wide + 2.5 * lv - 1.0 * sq) * su
        z_closed -= 0.3 * sl                      # the upper lid laps just over the lower
    else:
        # the lower lid drops a little looking down / wide, rises ~2 mm in a squint
        z_open = z - (5.0 + 0.6 * wide - 0.8 * lv - 2.2 * sq) * sl
    z = (1 - b) * z_open + b * z_closed
    return x, z


def build_eye(cage, gid, side):
    loop, k = hole_loop(EYE_HOLE, side)
    B = [cage.V[gid[rc]] for rc in loop]
    bid = [gid[rc] for rc in loop]
    p = arc_params(B, k)
    n = len(loop)
    # ring spec: (t toward boundary upper, t lower, lid offset, blend to boundary y, extra push back)
    spec = [(0.0, 0.0, -1.2, 0.0, 0.0),      # conjunctiva tuck (behind the globe, open edge)
            (0.0, 0.0, 0.35, 0.0, 0.0),      # lid margin, back edge (on the eye)
            (0.035, 0.03, 1.9, 0.0, 0.0),    # lid margin, front edge
            (0.20, 0.12, 2.3, 0.10, 0.0),    # pretarsal lid
            (0.42, 0.28, 2.4, 0.50, 1.3),    # upper lid crease / lower lid fold
            (0.70, 0.58, 3.0, 0.92, 0.0)]    # under-brow fold / tear trough
    rings = []
    for (tu, tl, off, s, push) in spec:
        ring = []
        for i in range(n):
            upper = 0 < i < k
            corner = i in (0, k)
            mx, mz = eye_margin(p[i], upper, side)
            if corner:
                mx, mz = eye_margin(p[i], True, side)
            t = (tu if upper else tl) if not corner else 0.5 * (tu + tl)
            bx, bz = abs(B[i][0]), B[i][2]
            x = mx + t * (bx - mx)
            z = mz + t * (bz - mz)
            y = eye_lid_y(x * side, z, off, side)
            y = (1 - s) * y + s * face_y(abs(x), z) + push     # outer rings melt into the face
            ring.append(cage.add([x * side, y, z]))
        rings.append(ring)
    seq = [bid] + rings[::-1]
    for a, b in zip(seq[:-1], seq[1:]):
        ring_bridge(cage, a, b)
    cage.set_crease(rings[2], 0.75)          # crisp lid margin front edge
    cage.set_crease(rings[1], 0.45)
    cage.set_crease(rings[4], 0.4)           # upper lid crease line
    cage.groups.setdefault("eye_margin", []).extend(rings[1] + rings[2])
    cage.groups.setdefault("lid_in", []).extend(rings[0] + rings[1])
    cage.groups.setdefault("lid", []).extend(rings[2] + rings[3] + rings[4])
    nm = "L" if side > 0 else "R"                # lid margin front edge, inner -> outer corner
    cage.groups["lash_up_" + nm] = rings[2][0:k + 1]
    cage.groups["lash_lo_" + nm] = [rings[2][0]] + rings[2][len(rings[2]) - 1:k - 1:-1]
    cage.groups["lidback_lo_" + nm] = [rings[1][0]] + rings[1][len(rings[1]) - 1:k - 1:-1]   # tear line sits here
    return rings


# ---------------------------------------------------------------- mouth
def build_mouth(cage, gid):
    loop, k = hole_loop(MOUTH_HOLE, 1)
    B = [cage.V[gid[rc]] for rc in loop]
    bid = [gid[rc] for rc in loop]
    p = arc_params(B, k)
    n = len(loop)

    def lip(u, upper, ring):
        f = max(1 - abs(u) ** 3.0, 0.0) ** 0.75     # full centre, lips end with body at the corners
        dx = [-1.6, 0.0, 0.9, 2.1][ring]
        x = (MOUTH_W + dx) * u
        zl = MOUTH_Z + 0.5 * (1 - u * u) - 0.6 * math.exp(-(u / 0.18) ** 2)
        yl = -98.5 + 9.8 * abs(u) ** 1.6        # corners tuck back into the cheeks
        yl += [0, 1.8, 1.0, 0.3][ring] * abs(u) ** 10   # small pit at each corner
        sg = 1 if upper else -1
        if ring == 0:                         # inside the mouth (open edge)
            return x, yl + 5.0, zl + sg * 1.0
        if ring == 1:                         # where the lips touch
            return x, yl, zl + sg * 0.08
        if ring == 2:                         # front of the lip
            tub = 0.8 * math.exp(-(u / 0.22) ** 2) if upper else 0.0     # upper lip tubercle
            if upper:
                return x, yl - 5.0 * LIP_UP * f ** 0.45 - tub, zl + (3.6 * LIP_UP + tub) * f ** 0.7
            return x, yl - 5.2 * LIP_LO * f ** 0.45, zl - 4.8 * LIP_LO * f ** 0.7
        # vermilion border, Cupid's bow on the upper lip
        if upper:
            bow = 8.6 * f ** 1.1 + 0.9 * math.exp(-((abs(u) - 0.24) / 0.09) ** 2) - \
                0.6 * math.exp(-(u / 0.08) ** 2)
            return x, yl - 3.6 * LIP_UP * f, zl + bow * (0.5 + 0.5 * LIP_UP)
        return x, yl - 1.2 * LIP_LO * f, zl - 9.8 * LIP_LO * f ** 0.8

    rings = []
    for ring_i in range(4):
        ring = []
        for i in range(n):
            upper = 0 < i < k
            u = 2 * p[i] - 1
            x, y, z = lip(u, upper, ring_i)
            if LIP_PART:                       # retracted lips: part in the middle, still meet at the corners
                fu = max(1 - abs(u) ** 2.2, 0.0) ** 0.6
                z += (1.0 if upper else -0.85) * LIP_PART * fu * (1.0, 1.0, 0.75, 0.35)[ring_i]
                if ring_i == 0:
                    y += 1.5 * fu * LIP_PART / 2.2     # inner edge tucks back over the teeth
            ring.append(cage.add([x, y, z]))
        rings.append(ring)
    # one ring between the border and the grid
    r_out = []
    for i in range(n):
        a = cage.V[rings[3][i]]
        b = B[i]
        q = [a[c] + 0.45 * (b[c] - a[c]) for c in range(3)]
        q[1] -= 0.25 * (1 - abs(2 * p[i] - 1))      # skin just outside the border rolls out
        r_out.append(cage.add(q))
    seq = [bid, r_out] + rings[::-1]
    cage.groups["mouth_in"] = list(rings[0])
    cage.groups["lip"] = rings[1] + rings[2] + rings[3]
    cage.groups["lip_wet"] = list(rings[1])                    # wet line where the lips meet
    cage.groups["lip_up"] = [r[i] for r in rings[1:] for i in range(1, k)]
    cage.groups["lip_roll"] = list(r_out)                      # pale skin roll just outside the border
    for a, b in zip(seq[:-1], seq[1:]):
        ring_bridge(cage, a, b)
    cage.set_crease(rings[3][:k + 1], 0.2, closed=False)   # upper vermilion border only
    cage.set_crease(rings[1], 0.35)
    return rings


# ---------------------------------------------------------------- nostrils
def build_nostril(cage, gid, side):
    """the nostril grows out of its hole in the nose underside: a crisp rim just inside the hole,
    then rings that narrow and climb up into the nose, closed at the top"""
    loop, k = hole_loop(NOSTRIL_HOLE, side)
    B = np.array([cage.V[gid[rc]] for rc in loop])
    bid = [gid[rc] for rc in loop]
    C = B.mean(0)
    up = np.array([0.0, 0.35, 1.0]); up /= np.linalg.norm(up)      # the passage climbs up and back
    # teardrop: the rim is pulled in less toward the tip end, more at the wide back end
    rel = B - C
    # fit an oval to the (square-ish) grid opening so the nostril is a smooth teardrop, not a box
    F = rel - np.outer(rel @ up, up)
    w_, V_ = np.linalg.eigh(F.T @ F)
    e1, e2 = V_[:, 2], V_[:, 1]
    if e1[1] < 0:
        e1 = -e1                                       # e1 points back (toward the lip)
    r1, r2 = np.abs(F @ e1).max(), np.abs(F @ e2).max()
    spec = [(0.86, 0.3), (0.74, 0.0), (0.55, 3.5), (0.34, 7.5)]     # (size, height up into the nose)
    rings = []
    for sc_, lift in spec:
        ring = []
        for q, fq in zip(rel, F):
            th = math.atan2(fq @ e2 / r2, fq @ e1 / r1)
            E = math.cos(th) * r1 * (1 + 0.12 * math.cos(th)) * e1 + math.sin(th) * r2 * e2
            flat = 0.35 * fq + 0.65 * E
            ring.append(cage.add(C + flat * sc_ + up * (q.dot(up) * sc_ + lift)))
        rings.append(ring)
    seq = [bid] + rings
    for a_, b_ in zip(seq[:-1], seq[1:]):
        ring_bridge(cage, a_, b_)
    top = cage.add(C + up * 11.0)
    last = rings[-1]
    for i in range(len(last)):
        j = (i + 1) % len(last)
        cage.F.append((last[i], last[j], top))
    cage.set_crease(rings[1], 0.25)
    cage.groups.setdefault("nostril_in", []).extend(rings[2] + rings[3] + [top])


def build():
    cage = Cage()
    gid = {}
    band = [r for r, z in enumerate(ROWS) if NOSE_BAND[0] <= z <= NOSE_BAND[1]]   # top row is last
    for r, z in enumerate(ROWS):
        for j in range(NC):
            h, s = col_of(j)
            x, y, zz = grid_point(z, h)
            gid[(r, j)] = cage.add([x * s, y, zz])
    # lower nose: inner band points are re-placed on the 3D nose (edges of the band stay put)
    for r in band[1:-1]:
        for h in range(NOSE_COLS + 1):
            for j in {h % NC, (-h) % NC}:
                q = nose_project(cage.V[gid[(r, j)]])
                if h == 0:
                    q[0] = 0.0
                cage.V[gid[(r, j)]] = [float(v) for v in q]
    # relax: the projection bunches points on the wing and leaves gaps at its edge, which the
    # smoothing turns into crumpled ridges ("flares"). Even the spacing (each point toward the
    # average of its 4 neighbours) and put it back on the surface, a few times.
    for _ in range(RELAX_IT):
        new = {}
        for r in band[1:-1]:
            for h in range(NOSE_COLS + 1):
                j = h % NC
                nb = [cage.V[gid[(r + 1, j)]], cage.V[gid[(r - 1, j)]],
                      cage.V[gid[(r, (h + 1) % NC)]], cage.V[gid[(r, (h - 1) % NC)]]]
                p = np.array(cage.V[gid[(r, j)]], dtype=float)
                p = (1 - RELAX_W) * p + RELAX_W * np.mean(np.array(nb, dtype=float), axis=0)
                q = nose_project(p)
                if h == 0:
                    q[0] = 0.0
                new[(r, h)] = q
        for (r, h), q in new.items():
            for j, sx in ((h % NC, 1.0), ((-h) % NC, -1.0)):
                cage.V[gid[(r, j)]] = [float(q[0]) * sx, float(q[1]), float(q[2])]
    skip = set()
    for side in (1, -1):
        skip |= hole_cells(EYE_HOLE, side) | hole_cells(NOSTRIL_HOLE, side)
    r0, r1, c0, c1 = _rows(MOUTH_HOLE)
    for r in range(r0, r1):
        for c in range(c0, c1):
            skip.add((r, c % NC))
    for r in range(len(ROWS) - 1):
        for j in range(NC):
            if (r, j) in skip:
                continue
            cage.quad(gid[(r, j)], gid[(r, (j + 1) % NC)], gid[(r + 1, (j + 1) % NC)], gid[(r + 1, j)])
    pole = cage.add(POLE)
    rt = len(ROWS) - 1
    for j in range(NC):
        cage.F.append((gid[(rt, j)], gid[(rt, (j + 1) % NC)], pole))
    for side in (1, -1):
        build_eye(cage, gid, side)
        build_nostril(cage, gid, side)
    build_mouth(cage, gid)
    cage.gid = gid
    _apply_warp(cage)
    return cage


if __name__ == "__main__":
    c = build()
    print(len(c.V), "verts", len(c.F), "faces", len(c.crease), "creased edges")


# ---------------------------------------------------------------- ears (own cage, rings around the bowl)
# outline in the ear's own plane: u = backward, v = up, mm, origin = ear canal. Front edge attaches.
EAR_OUTLINE = [(-5, 14), (0, 24), (8, 31), (17, 34), (25, 31), (30, 23), (32, 12), (31, 0), (28, -10),
               (22, -19), (15, -25), (9, -31), (2, -33), (-4, -28), (-6, -20), (-7, -10), (-7, 0), (-6, 7)]
EAR_CANAL = (69.0, 3.0, -3.0)
EAR_SCALE = 1.08         # ear length ~64 mm = ANSUR II men mean
EAR_TILT = 15.0          # long axis leans back
EAR_FLARE = 30.0         # back of the ear swings away from the head


def _closed_resample(P, n):
    P = np.array(P, float)
    m = len(P)
    out = []
    for i in range(m):                                    # Catmull-Rom, 12 samples per span
        p0, p1, p2, p3 = P[(i - 1) % m], P[i], P[(i + 1) % m], P[(i + 2) % m]
        for t in np.linspace(0, 1, 12, endpoint=False):
            t2, t3 = t * t, t * t * t
            out.append(0.5 * (2 * p1 + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 +
                              (-p0 + 3 * p1 - 3 * p2 + p3) * t3))
    out = np.array(out)
    seg = np.linalg.norm(np.diff(np.vstack([out, out[:1]]), axis=0), axis=1)
    cum = np.concatenate([[0], np.cumsum(seg)])
    tt = np.linspace(0, cum[-1], n, endpoint=False)
    return np.stack([np.interp(tt, cum, np.append(out[:, 0], out[0, 0])),
                     np.interp(tt, cum, np.append(out[:, 1], out[0, 1]))], 1)


def build_ear(side, n=36):
    cage = Cage()
    O = _closed_resample(EAR_OUTLINE, n) * EAR_SCALE
    C = np.array([9.0, 1.0]) * EAR_SCALE                 # middle of the bowl
    ang = np.degrees(np.arctan2(O[:, 1] - C[1], O[:, 0] - C[0]))
    # how much "folded cartilage" each spoke has: full at the top/back, none at the lobe and front
    back = np.clip(np.cos(np.radians(ang - 35)) * 1.3, 0, 1)
    lobe = np.exp(-((ang + 95) / 32) ** 2)
    front = np.exp(-((np.abs(ang) - 180) / 28) ** 2)
    st = back * (1 - lobe) * (1 - front)
    # rings: (fraction toward rim, height out of the ear plane for folded / flat parts)
    rings_spec = [(0.10, -11, -9), (0.30, -6.5, -5), (0.48, -1.5, -1.0), (0.62, 2.2, 0.6),
                  (0.74, 0.5, 0.9), (0.84, -0.6, 1.1), (0.93, 1.6, 1.4), (1.0, 3.0, 1.8),
                  (1.035, 0.8, 0.6), (1.0, -1.6, -1.0), (0.85, -3.5, -2.6), (0.62, -7.0, -5.0)]
    tr = math.radians(EAR_TILT * side * 0 + EAR_TILT)
    fl = math.radians(EAR_FLARE)
    hinge = -6.0 * EAR_SCALE
    cx, cy, cz = EAR_CANAL
    rings = []
    for k, (f, hfold, hflat) in enumerate(rings_spec):
        ring = []
        for i in range(n):
            u = C[0] + f * (O[i, 0] - C[0])
            v = C[1] + f * (O[i, 1] - C[1])
            h = st[i] * hfold + (1 - st[i]) * hflat
            if k == 7 and front[i] > 0.3:                # tragus: a small flap in front of the canal
                h += 2.0 * front[i]
            # tilt the long axis back
            uu = u * math.cos(tr) + v * math.sin(tr)
            vv = -u * math.sin(tr) + v * math.cos(tr)
            # flare about the front attachment
            ur = uu - hinge
            u2 = hinge + ur * math.cos(fl) - h * math.sin(fl)
            h2 = ur * math.sin(fl) + h * math.cos(fl)
            ring.append(cage.add([side * (cx + h2), cy + u2, cz + vv]))
        rings.append(ring)
    for a, b in zip(rings[:-1], rings[1:]):
        ring_bridge(cage, a, b)
    top = cage.add([side * (cx - 16), cy + 4, cz])        # ear canal, deep inside
    first = rings[0]
    for i in range(n):
        cage.F.append((first[(i + 1) % n], first[i], top))
    _apply_warp(cage)
    return cage
