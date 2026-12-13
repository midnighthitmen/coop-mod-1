"""Jack v2 rig (stage 7): skeleton, skin weights and a numpy copy of the game's skinning maths.

Frame: metres, facing -Y, Jack's left = +X, up = +Z (soles at z = 0).

Skeleton: the 52 bones of the game's stand-in (Biped names, same parents as our first Jack in tools/jack), placed
on our body by anatomy (docs/art/04_rigging_animation.md 1.2): pelvis between the hip joints, spine pivots in the
back third of the torso, neck at C7, head at the top of the neck below the ears, fingers exactly on the joints the
body generator made (body.HAND_JOINTS). Plus 14 VIRTUAL bones the game does not have; the mod computes them every
frame from the real ones (handbook 3.6): upper-arm counter-twist (shoulder) and mid twist, two forearm twist bones,
thigh counter-twist, and half-angle bones at the elbows and knees.

Weights: one smooth field of 3D position (handbook 3.5 recipes), evaluated for every vertex of every part - skin,
clothes, head, hair, shoes - so a cuff and the wrist under it, or the head's neck and the body's neck, always get
the same weights and never separate. Bands: smoothstep ramps, asymmetric at hinges (narrow inside the bend, wide
outside), at most 4 influences, pruned below 0.01, normalised.

Runtime copy: rotations are world-frame deltas from rest (handbook 0.1), positions rebuilt from our bind offsets,
virtual bones by swing-twist / half-angle rules, linear blend skinning - the same maths body.cpp will run.
"""
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))

# ------------------------------------------------------------------------------------------- names
CENTRE = ["Bip01_Pelvis", "Bip01_Spine", "Bip01_Spine1", "Bip01_Spine2", "bip01_neck", "bip01_head"]
SIDE = ["Clavicle", "UpperArm", "Forearm", "Hand",
        "Finger0", "Finger01", "Finger02", "Finger1", "Finger11", "Finger12", "Finger2", "Finger21", "Finger22",
        "Finger3", "Finger31", "Finger32", "Finger4", "Finger41", "Finger42",
        "Thigh", "Calf", "Foot", "Toe0"]
PARENT_SIDE = {"Clavicle": "bip01_neck", "UpperArm": "Clavicle", "Forearm": "UpperArm", "Hand": "Forearm",
               "Finger0": "Hand", "Finger01": "Finger0", "Finger02": "Finger01",
               "Thigh": "Bip01_Pelvis", "Calf": "Thigh", "Foot": "Calf", "Toe0": "Foot"}
for _n in "1234":
    PARENT_SIDE["Finger" + _n] = "Hand"
    PARENT_SIDE["Finger%s1" % _n] = "Finger" + _n
    PARENT_SIDE["Finger%s2" % _n] = "Finger%s1" % _n
HINGE = {"elbow": (0.028, 0.018), "knee": (0.0225, 0.0125)}   # band half-widths: outside, inside the bend (m)
VIRTUAL = ["UpperArmTwist0", "UpperArmTwist1", "ForeTwist1", "ForeTwist2", "ElbowHalf", "ThighTwist", "KneeHalf"]


def sname(side, n):
    return "Bip01_%s_%s" % ("L" if side > 0 else "R", n)


def vname(side, n):
    return "Jack_%s_%s" % ("L" if side > 0 else "R", n)


def mirror_name(n):
    for a, b in (("_L_", "_R_"), ("_R_", "_L_")):
        if a in n:
            return n.replace(a, b)
    return n


# ------------------------------------------------------------------------------------------- small maths
def ss(e0, e1, x):
    t = np.clip((np.asarray(x, np.float64) - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def unit(v):
    v = np.asarray(v, np.float64)
    return v / max(np.linalg.norm(v), 1e-12)


def qmul(a, b):
    a, b = np.asarray(a, np.float64), np.asarray(b, np.float64)
    w1, x1, y1, z1 = np.moveaxis(a, -1, 0)
    w2, x2, y2, z2 = np.moveaxis(b, -1, 0)
    return np.stack([w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2, w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2,
                     w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2, w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2], -1)


def qconj(q):
    q = np.asarray(q, np.float64)
    return q * np.array([1, -1, -1, -1], np.float64)


def qaxis(axis, deg):
    a = unit(axis)
    h = math.radians(deg) / 2
    return np.array([math.cos(h), *(a * math.sin(h))])


def qmat(q):
    w, x, y, z = unit(q)
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def qrot(q, v):
    return np.asarray(v, np.float64) @ qmat(q).T


def qpow(q, f):
    """slerp(identity, q, f)"""
    q = unit(q)
    if q[0] < 0:
        q = -q
    ang = 2 * math.acos(min(1.0, q[0]))
    s = math.sin(ang / 2)
    if s < 1e-9:
        return np.array([1.0, 0, 0, 0])
    a = q[1:] / s
    return np.array([math.cos(f * ang / 2), *(a * math.sin(f * ang / 2))])


def twist_about(q, axis):
    """swing-twist: the twist part of q about the unit axis (handbook 3.6)"""
    a = unit(axis)
    p = np.dot(q[1:], a) * a
    t = np.array([q[0], *p])
    n = np.linalg.norm(t)
    return np.array([1.0, 0, 0, 0]) if n < 1e-6 else t / n


def mirror_q(q):
    """the same motion on the other side (mirror across the x = 0 plane)"""
    return np.array([q[0], q[1], -q[2], -q[3]])


# ------------------------------------------------------------------------------------------- skeleton
class Skeleton:
    def __init__(self):
        self.names, self.parent, self.head, self.tail, self.kind, self.rule = [], [], [], [], [], []

    def add(self, name, parent, head, tail, kind="mapped", rule=None):
        self.names.append(name)
        self.parent.append(parent)
        self.head.append(np.asarray(head, np.float64))
        self.tail.append(np.asarray(tail, np.float64))
        self.kind.append(kind)
        self.rule.append(rule)

    def finish(self):
        self.index = {n: i for i, n in enumerate(self.names)}
        self.pidx = [self.index[p] if p else -1 for p in self.parent]
        self.bind = np.array(self.head)
        for i, p in enumerate(self.pidx):
            assert p < i, "parents first: %s" % self.names[i]
        return self

    def B(self, n):
        return self.bind[self.index[n]]


def body_profile(body_co, z, x_max=0.03, dz=0.008):
    """front (min y) and back (max y) of the body at height z, near the midline"""
    s = body_co[(np.abs(body_co[:, 0]) < x_max) & (np.abs(body_co[:, 2] - z) < dz)]
    return float(s[:, 1].min()), float(s[:, 1].max())


def build_skeleton(J, hand_joints, lm, body_co, arm_joints):
    """J: body joints (left side), hand_joints: body.HAND_JOINTS, lm: head landmarks, body_co: body vertices,
    arm_joints(side) -> (shoulder, elbow, wrist, dir) from body.py"""
    S = Skeleton()
    hip = np.array(J["hip"], np.float64)
    sh = np.array(arm_joints(1)[0], np.float64)
    # spine: heights by anatomy (L3-L4, T12-L1, T6-T7, C7), depth = back skin minus 3.5-6 cm
    zp = hip[2]
    spine = []
    for z, back_off in ((zp + 0.068, 0.060), (zp + 0.175, 0.055), (zp + 0.365, 0.050), (sh[2] + 0.030, 0.035)):
        f, b = body_profile(body_co, z)
        spine.append(np.array([0.0, b - back_off, z]))
    # pelvis straight under the lumbar pivot (the stand-in's pelvis -> spine runs nearly straight up; a slanted
    # one would turn hip twist into a sideways tilt)
    pelvis = np.array([0.0, spine[0][1] + 0.005, zp])
    ear = np.array(lm["ear_L"], np.float64)
    head = np.array([0.0, ear[1] - 0.007, ear[2] - 0.028])
    crown = np.array(lm["crown"], np.float64)
    S.add("Bip01_Pelvis", None, pelvis, spine[0])
    S.add("Bip01_Spine", "Bip01_Pelvis", spine[0], spine[1])
    S.add("Bip01_Spine1", "Bip01_Spine", spine[1], spine[2])
    S.add("Bip01_Spine2", "Bip01_Spine1", spine[2], spine[3])
    S.add("bip01_neck", "Bip01_Spine2", spine[3], head)
    S.add("bip01_head", "bip01_neck", head, np.array([0.0, head[1], crown[2]]))
    for side in (1, -1):
        mx = np.array([side, 1.0, 1.0])
        shs, el, wr, d = (np.array(v, np.float64) for v in arm_joints(side))
        hj = hand_joints[side]
        clav = np.array([0.022 * side, shs[1] + 0.006, spine[3][2] - 0.006])
        fingers = {4 - i: [np.array(p, np.float64) for p in hj["finger%d" % i]] for i in range(4)}   # Biped 1 = index
        thumb = [np.array(p, np.float64) for p in hj["thumb"]]
        hp, kn, an = (np.array(J[k], np.float64) * mx for k in ("hip", "knee", "ankle"))
        foot = body_co[(body_co[:, 0] * side > 0.03) & (body_co[:, 2] < 0.06)]
        y_toe, y_heel = float(foot[:, 1].min()), float(foot[:, 1].max())
        ball = np.array([an[0], y_heel - 0.72 * (y_heel - y_toe), 0.025])
        toe_tip = np.array([an[0], y_toe + 0.008, 0.02])
        N = lambda n: sname(side, n)          # noqa: E731
        S.add(N("Clavicle"), "bip01_neck", clav, shs)
        S.add(N("UpperArm"), N("Clavicle"), shs, el)
        S.add(N("Forearm"), N("UpperArm"), el, wr)
        S.add(N("Hand"), N("Forearm"), wr, fingers[2][0])
        S.add(N("Finger0"), N("Hand"), thumb[0], thumb[1])
        S.add(N("Finger01"), N("Finger0"), thumb[1], thumb[2])
        S.add(N("Finger02"), N("Finger01"), thumb[2], thumb[3])
        for k in (1, 2, 3, 4):
            fj = fingers[k]
            S.add(N("Finger%d" % k), N("Hand"), fj[0], fj[1])
            S.add(N("Finger%d1" % k), N("Finger%d" % k), fj[1], fj[2])
            S.add(N("Finger%d2" % k), N("Finger%d1" % k), fj[2], fj[3])
        S.add(N("Thigh"), "Bip01_Pelvis", hp, kn)
        S.add(N("Calf"), N("Thigh"), kn, an)
        S.add(N("Foot"), N("Calf"), an, ball)
        S.add(N("Toe0"), N("Foot"), ball, toe_tip)
    # virtual bones (computed by the mod from the real ones; rule table goes into the model file at stage 8)
    for side in (1, -1):
        N = lambda n: sname(side, n)          # noqa: E731
        V = lambda n: vname(side, n)          # noqa: E731
        shs, el, wr, d = (np.array(v, np.float64) for v in arm_joints(side))
        Lu, Lf = np.linalg.norm(el - shs), np.linalg.norm(wr - el)
        hp, kn = (np.array(J[k], np.float64) * np.array([side, 1, 1]) for k in ("hip", "knee"))
        ln = lambda p, dd, L: (p, p + unit(dd) * L)   # noqa: E731
        S.add(V("UpperArmTwist0"), N("Clavicle"), *ln(shs, d, 0.08), kind="virtual",
              rule=dict(type="counter", parent=N("Clavicle"), bone=N("UpperArm"), axis_to=N("Forearm"), f=0.1))
        S.add(V("UpperArmTwist1"), N("Clavicle"), *ln(shs + d * 0.5 * Lu, d, 0.08), kind="virtual",
              rule=dict(type="counter", parent=N("Clavicle"), bone=N("UpperArm"), axis_to=N("Forearm"), f=0.5))
        S.add(V("ElbowHalf"), N("UpperArm"), *ln(el, d, 0.05), kind="virtual",
              rule=dict(type="half", parent=N("UpperArm"), child=N("Forearm"), f=0.5))
        S.add(V("ForeTwist1"), N("Forearm"), *ln(el + d * 0.33 * Lf, d, 0.06), kind="virtual",
              rule=dict(type="twist", parent=N("Forearm"), child=N("Hand"), f=0.33))
        S.add(V("ForeTwist2"), N("Forearm"), *ln(el + d * 0.66 * Lf, d, 0.06), kind="virtual",
              rule=dict(type="twist", parent=N("Forearm"), child=N("Hand"), f=0.66))
        S.add(V("ThighTwist"), "Bip01_Pelvis", *ln(hp, kn - hp, 0.10), kind="virtual",
              rule=dict(type="counter", parent="Bip01_Pelvis", bone=N("Thigh"), axis_to=N("Calf"), f=0.1))
        S.add(V("KneeHalf"), N("Thigh"), *ln(kn, kn - hp, 0.05), kind="virtual",
              rule=dict(type="half", parent=N("Thigh"), child=N("Calf"), f=0.5))
    return S.finish()


def old_directions():
    """bone directions of our first Jack (tools/jack, built to the stand-in's A-pose), in this frame"""
    sys.path.insert(0, os.path.join(HERE, "..", "jack"))
    import jack_model as JM
    pos = {n: np.array([p[1], -p[0], p[2]]) for n, p in zip(JM.NAMES, JM.BONEPOS)}
    return pos


def direction_check(S):
    """angle between our rest direction and the first Jack's for every real bone with a main child"""
    old = old_directions()
    out = {}
    main_child = {}
    for i, n in enumerate(S.names):
        p = S.parent[i]
        if S.kind[i] == "mapped" and p and p not in main_child:
            main_child[p] = n
    main_child["Bip01_Pelvis"] = "Bip01_Spine"
    for side in (1, -1):
        main_child[sname(side, "Hand")] = sname(side, "Finger2")
        main_child["bip01_neck"] = "bip01_head"
    for a, c in main_child.items():
        if a not in old or c not in old or "Clavicle" in c and a == "bip01_neck":
            continue
        if a == "bip01_neck" and c != "bip01_head":
            continue
        u = unit(S.B(c) - S.B(a))
        v = unit(old[c] - old[a])
        out["%s>%s" % (a, c)] = round(math.degrees(math.acos(np.clip(np.dot(u, v), -1, 1))), 1)
    return out


# ------------------------------------------------------------------------------------------- weights
def _chain(t, bones, trans, NB, index):
    """plateau chain: bones[0..n] along parameter t; trans[k] = (centre, half-width) between bones[k] and [k+1]
    (half-width may be per vertex). Returns V x NB weights."""
    V = len(t)
    W = np.zeros((V, NB))
    s_prev = np.ones(V)
    for k, b in enumerate(bones):
        if k < len(trans):
            c, h = trans[k]
            s = ss(c - h, c + h, t)
        else:
            s = np.zeros(V)
        W[:, index[b]] += np.clip(s_prev - s, 0, 1)
        s_prev = s
    return W


def _polyline(P, pts, extend_end=True):
    """nearest point on a polyline: distance, arc position (extends before the first / past the last point)"""
    best_d = np.full(len(P), np.inf)
    best_s = np.zeros(len(P))
    cum = 0.0
    n = len(pts) - 1
    for k in range(n):
        a, b = pts[k], pts[k + 1]
        e = b - a
        L = np.linalg.norm(e)
        u = ((P - a) @ e) / (L * L)
        uc = np.clip(u, -np.inf if k == 0 else 0.0, np.inf if (k == n - 1 and extend_end) else 1.0)
        d = np.linalg.norm(P - (a + uc[:, None] * e), axis=1)
        better = d < best_d
        best_d = np.where(better, d, best_d)
        best_s = np.where(better, cum + uc * L, best_s)
        cum += L
    return best_d, best_s


def weight_field(P, S, J, arm_joints, hand_joints, finger_hint=None):
    """V x NB weights for world positions P (handbook 3.5)"""
    P = np.asarray(P, np.float64)
    V, NB = len(P), len(S.names)
    I = S.index
    x, y, z = P[:, 0], P[:, 1], P[:, 2]
    # ---- torso: spine chain by height, clavicles over the shoulder tops
    zs = [S.B(n)[2] for n in ("Bip01_Spine", "Bip01_Spine1", "Bip01_Spine2", "bip01_neck")]
    back = ss(-0.02, 0.04, y - S.B("bip01_head")[1])          # back of the neck: the head band sits higher
    z_nh = 1.648 + 0.035 * back
    torso = _chain(z, ["Bip01_Pelvis", "Bip01_Spine", "Bip01_Spine1", "Bip01_Spine2", "bip01_neck", "bip01_head"],
                   [(zs[0], 0.040), (zs[1], 0.050), (zs[2] - 0.04, 0.060), (zs[3] + 0.012, 0.035), (z_nh, 0.026)],
                   NB, I)
    for side in (1, -1):
        c0, c1 = S.B(sname(side, "Clavicle")), S.B(sname(side, "UpperArm"))
        e = c1 - c0
        u = ((P - c0) @ e) / (e @ e)
        dist = np.linalg.norm(P - (c0 + np.clip(u, 0, 1)[:, None] * e), axis=1)
        cw = ss(0.10, 0.05, dist) * ss(-0.15, 0.25, u) * ss(c1[2] - 0.07, c1[2] - 0.025, z) * (x * side > 0)
        cw = cw * (1 - torso[:, I["bip01_head"]])
        torso *= (1 - cw)[:, None]
        torso[:, I[sname(side, "Clavicle")]] += cw
    W = torso
    legs, lws = [], []
    # ---- legs
    for side in (1, -1):
        N = lambda n: sname(side, n)            # noqa: E731
        V_ = lambda n: vname(side, n)           # noqa: E731
        hp, kn, an = (S.B(N(n)) for n in ("Thigh", "Calf", "Foot"))
        ax = np.abs(x)
        wsplit = 0.012 * ss(0.78, 0.86, z) + 1e-4               # firm left/right below the crotch
        sf = ss(-wsplit, wsplit, x * side)
        zc = hp[2] - 0.03 - 0.045 * ss(0.11, 0.03, ax) + 0.035 * ss(0.11, 0.155, ax)
        bf = ss(-0.03, 0.03, y)                                 # 1 = back (buttock)
        lo, hi = 0.03 + 0.06 * bf, 0.03 + 0.02 * bf
        lw = sf * ss(zc + hi, zc - lo, z)
        t = hp[2] - z
        Lk = hp[2] - kn[2]
        inside = ss(-0.2, 0.6, unit_rel(P, kn, side)[:, 1])     # inside of the knee = back (+y)
        he = HINGE["knee"][0] + (HINGE["knee"][1] - HINGE["knee"][0]) * inside
        foot_f = ss(-0.012, 0.012, (S.B(N("Toe0"))[1] - y))     # ball crease
        leg = _chain(t, [V_("ThighTwist"), N("Thigh"), V_("KneeHalf"), N("Calf"), N("Foot")],
                     [(0.12, 0.08), (Lk - he, he), (Lk + he, he), (hp[2] - (an[2] + 0.015), 0.025)], NB, I)
        toe = leg[:, I[N("Foot")]] * foot_f * ss(0.075, 0.05, z)
        leg[:, I[N("Foot")]] -= toe
        leg[:, I[N("Toe0")]] += toe
        legs.append(leg)
        lws.append(lw)
    W = W * (1 - lws[0] - lws[1])[:, None] + legs[0] * lws[0][:, None] + legs[1] * lws[1][:, None]
    arms_, aws = [], []
    # ---- arms (straight in the rest pose: shoulder, elbow, wrist on one line)
    for side in (1, -1):
        N = lambda n: sname(side, n)            # noqa: E731
        V_ = lambda n: vname(side, n)           # noqa: E731
        sh, el, wr, d = (np.array(v, np.float64) for v in arm_joints(side))
        Lu, Lf = np.linalg.norm(el - sh), np.linalg.norm(wr - el)
        up = unit(np.cross(np.cross(d, [0, 0, 1.0]), d))       # perpendicular to the arm, upward
        rel = P - sh
        t = rel @ d
        q = rel - t[:, None] * d
        r = np.linalg.norm(q, axis=1)
        v = q @ up
        below = ss(0.0, -0.05, v)
        a = ss(-0.07, 0.05, t) * (1 - below) + ss(-0.005, 0.075, t) * below
        rmax = 0.105 + 0.075 * ss(0.10, 0.30, t)                # nothing else is near the forearm / hand
        rg = ss(rmax + 0.03, rmax, r) * ss(-0.25, -0.15, t)
        aw = a * rg * (x * side > 0.02)
        fr = -(q[:, 1]) / np.maximum(r, 1e-6)                   # inside of the elbow = front (-y)
        inside = ss(-0.3, 0.5, fr)
        he = HINGE["elbow"][0] + (HINGE["elbow"][1] - HINGE["elbow"][0]) * inside
        arm = _chain(t, [V_("UpperArmTwist0"), V_("UpperArmTwist1"), N("UpperArm"), V_("ElbowHalf"), N("Forearm"),
                         V_("ForeTwist1"), V_("ForeTwist2"), N("Hand")],
                     [(0.27 * Lu, 0.06), (0.70 * Lu, 0.06), (Lu - he, he), (Lu + he, he),
                      (Lu + 0.2 * Lf, 0.1 * Lf), (Lu + 0.5 * Lf, 0.12 * Lf), (Lu + Lf - 0.008, 0.012)], NB, I)
        # hand: fingers and thumb, each by its nearest axis (soft choice so webs blend), chain inside the finger
        hand_w = arm[:, I[N("Hand")]]
        sel = hand_w > 1e-4
        if np.any(sel):
            Ph = P[sel]
            hj = hand_joints[side]
            chains, dists, alongs = [], [], []
            for k in (1, 2, 3, 4):
                pts = [np.array(p, np.float64) for p in hj["finger%d" % (4 - k)]]
                dd, s_ = _polyline(Ph, pts, extend_end=False)
                L0, L1 = np.linalg.norm(pts[1] - pts[0]), np.linalg.norm(pts[2] - pts[1])
                chains.append(([N("Finger%d" % k), N("Finger%d1" % k), N("Finger%d2" % k)],
                               [(L0, 0.005), (L0 + L1, 0.004)], 0.0, 0.008))
                dists.append(dd)
                alongs.append(s_)
            pts = [np.array(p, np.float64) for p in hj["thumb"]]
            dd, s_ = _polyline(Ph, pts, extend_end=False)
            L0, L1 = np.linalg.norm(pts[1] - pts[0]), np.linalg.norm(pts[2] - pts[1])
            chains.append(([N("Finger0"), N("Finger01"), N("Finger02")], [(L0, 0.008), (L0 + L1, 0.005)],
                           0.004, 0.016))
            dists.append(dd)
            alongs.append(s_)
            D = np.array(dists)
            soft = np.exp(-(D - D.min(0)) / 0.0025)
            soft /= soft.sum(0)
            if finger_hint is not None:                   # whole finger tubes, found on the mesh
                h = finger_hint[sel]
                for c in range(5):
                    soft[:, h >= 0] = 0.0
                for c in range(5):
                    soft[c, h == c] = 1.0
            sub = np.zeros((len(Ph), NB))
            mem_total = np.zeros(len(Ph))
            for (bones, trans, c0, h0), dd, s_, sw in zip(chains, dists, alongs, soft):
                mem = ss(c0 - h0, c0 + h0, s_) * ss(0.03, 0.018, dd) * sw
                sub += _chain(s_, bones, trans, NB, I) * mem[:, None]
                mem_total += mem
            mem_total = np.clip(mem_total, 0, 1)
            hw = hand_w[sel]
            part = arm[sel]
            part[:, I[N("Hand")]] = hw * (1 - mem_total)
            part += sub * hw[:, None] / np.maximum(sub.sum(1), 1e-9)[:, None] * mem_total[:, None]
            arm[sel] = part
        arms_.append(arm)
        aws.append(aw)
    W = W * (1 - aws[0] - aws[1])[:, None] + arms_[0] * aws[0][:, None] + arms_[1] * aws[1][:, None]
    return W


def finger_components(P, E, hand_joints, arm_joints):
    """per vertex: which finger tube it belongs to (0..3 = Biped fingers 1..4, 4 = thumb), -1 elsewhere. Fingers
    nearly touch, so the nearest axis is ambiguous on the sides; past the knuckle every finger is its own connected
    tube of the mesh, so take whole connected pieces and give each to the finger most of its points are nearest"""
    hint = np.full(len(P), -1, np.int64)
    for side in (1, -1):
        sh, el, wr, d = (np.array(v, np.float64) for v in arm_joints(side))
        cand = np.nonzero(((P - wr) @ unit(d)) > 0.0)[0]
        if len(cand) == 0:
            continue
        Pc = P[cand]
        hj = hand_joints[side]
        chains = [[np.array(p, np.float64) for p in hj["finger%d" % (4 - k)]] for k in (1, 2, 3, 4)]
        chains.append([np.array(p, np.float64) for p in hj["thumb"]])
        DS = [_polyline(Pc, pts, extend_end=False) for pts in chains]
        D = np.array([a_ for a_, _ in DS])
        A = np.array([b_ for _, b_ in DS])
        near = D.argmin(0)
        along = A[near, np.arange(len(Pc))]
        loc = np.full(len(P), -1, np.int64)
        loc[cand] = near
        # the webs join neighbouring fingers just past the knuckles: start the tubes further out until the hand
        # falls apart into five clean pieces
        for start in (0.004, 0.008, 0.012, 0.016, 0.020, 0.025):
            past = along > np.where(near == 4, start + 0.008, start)
            keep = np.zeros(len(P), bool)
            keep[cand[past]] = True
            parent = np.arange(len(P))

            def find(a_):
                while parent[a_] != a_:
                    parent[a_] = parent[parent[a_]]
                    a_ = parent[a_]
                return a_
            for a_, b_ in E:
                if keep[a_] and keep[b_]:
                    ra, rb = find(a_), find(b_)
                    if ra != rb:
                        parent[ra] = rb
            roots = np.array([find(v) for v in range(len(P))])
            pieces = []
            for r in np.unique(roots[keep]):
                mem = np.nonzero(keep & (roots == r))[0]
                if len(mem) < 20:
                    continue
                votes = np.bincount(loc[mem], minlength=5)
                pieces.append((mem, int(votes.argmax()), votes.max() / len(mem)))
            if len(pieces) == 5 and all(p_ >= 0.5 for _, _, p_ in pieces) and \
                    sorted(c for _, c, _ in pieces) == [0, 1, 2, 3, 4]:
                break
        else:
            raise RuntimeError("fingers do not separate into five tubes (side %d)" % side)
        for mem, c, _ in pieces:
            hint[mem] = c
    return hint


def smooth_weights(W, E, iters, a=0.5):
    """Laplacian smoothing of the weights along the mesh edges (handbook 3.8)"""
    n = len(W)
    deg = np.bincount(E.ravel(), minlength=n).astype(np.float64)
    for _ in range(iters):
        acc = np.zeros_like(W)
        np.add.at(acc, E[:, 0], W[E[:, 1]])
        np.add.at(acc, E[:, 1], W[E[:, 0]])
        has = deg > 0
        W = np.where(has[:, None], (1 - a) * W + a * acc / np.maximum(deg, 1)[:, None], W)
    return W


def unit_rel(P, c, side):
    """unit vector from the leg axis point c (vertical axis) to P, in the horizontal plane"""
    q = P - c
    q[:, 2] = 0
    return q / np.maximum(np.linalg.norm(q, axis=1), 1e-6)[:, None]


def limit4(W, prune=0.01):
    """top 4 influences, pruned below 0.01, normalised: (idx V x 4, w V x 4)"""
    W = np.where(W < prune, 0, W)
    idx = np.argsort(-W, axis=1)[:, :4]
    w = np.take_along_axis(W, idx, 1)
    s = w.sum(1, keepdims=True)
    w = w / np.maximum(s, 1e-12)
    return idx, w


def quantise_check(w):
    """8-bit weights summing to 255 (largest slot takes the remainder); returns the worst error vs float"""
    q = np.round(w * 255).astype(np.int64)
    q[:, 0] += 255 - q.sum(1)
    return float(np.abs(q / 255.0 - w).max()), int((q[:, 0] <= 0).sum())


# ------------------------------------------------------------------------------------------- runtime copy
def solve(S, pose, root_offset=(0, 0, 0)):
    """pose: {bone: quaternion} local rotations in the rest-world frame (missing = none) for the REAL bones;
    returns world deltas D (NB x 4) and positions (NB x 3) like body.cpp, virtual bones by their rules"""
    NB = len(S.names)
    D = np.zeros((NB, 4))
    POS = np.zeros((NB, 3))
    I = S.index
    ident = np.array([1.0, 0, 0, 0])
    for i, n in enumerate(S.names):
        p = S.pidx[i]
        if S.kind[i] == "mapped":
            L = pose.get(n, ident)
            if p < 0:
                D[i] = unit(L)
                POS[i] = S.bind[i] + np.asarray(root_offset)
            else:
                D[i] = unit(qmul(D[p], L))
                POS[i] = POS[p] + qrot(D[p], S.bind[i] - S.bind[p])
    for i, n in enumerate(S.names):            # virtual bones after all real ones are known
        if S.kind[i] != "virtual":
            continue
        r = S.rule[i]
        if r["type"] == "counter":
            P_, B_ = I[r["parent"]], I[r["bone"]]
            axis = S.bind[I[r["axis_to"]]] - S.bind[B_]
            q = qmul(qconj(D[P_]), D[B_])
            tw = twist_about(q, axis)
            sw = qmul(q, qconj(tw))
            D[i] = unit(qmul(qmul(D[P_], sw), qpow(tw, r["f"])))
            POS[i] = POS[B_] + qrot(D[B_], S.bind[i] - S.bind[B_])
        elif r["type"] == "twist":
            P_, C_ = I[r["parent"]], I[r["child"]]
            axis = S.bind[C_] - S.bind[P_]
            q = qmul(qconj(D[P_]), D[C_])
            D[i] = unit(qmul(D[P_], qpow(twist_about(q, axis), r["f"])))
            POS[i] = POS[P_] + qrot(D[P_], S.bind[i] - S.bind[P_])
        elif r["type"] == "half":
            P_, C_ = I[r["parent"]], I[r["child"]]
            q = qmul(qconj(D[P_]), D[C_])
            D[i] = unit(qmul(D[P_], qpow(q, r["f"])))
            POS[i] = POS[C_]
    return D, POS


def skin(S, D, POS, Pv, idx, w):
    """linear blend skinning of rest positions Pv with influences (idx, w)"""
    R = np.array([qmat(q) for q in D])                  # NB x 3 x 3
    out = np.zeros_like(Pv)
    for k in range(idx.shape[1]):
        b = idx[:, k]
        loc = Pv - S.bind[b]
        out += w[:, k:k + 1] * (np.einsum("vij,vj->vi", R[b], loc) + POS[b])
    return out


def blended_rot(D, idx, w):
    R = np.array([qmat(q) for q in D])
    return np.einsum("vk,vkij->vij", w, R[idx])
