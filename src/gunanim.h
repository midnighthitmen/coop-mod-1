#pragma once
// Jack's own long-gun animations (header only, shared by the mod and tools/jackview).
//
// The splicers we borrow animations from only have pistol, melee and throwing moves; they hold a rifle out like a
// pistol. These clips move the GUN instead (where the grip is, which way the barrel points, where the left hand is),
// in the body's frame; the arms then reach for it by two-bone IK each frame, so the same clips fit every long gun.
//
// Body frame: game units, X forward, Y to his right, Z up, from the actor centre. Times in seconds. Angles in degrees.
// Clips hold offsets from the base aim pose (kGunBase); a clip's first and last keys are zero so it starts and ends
// on the aim pose. Keys are joined by Catmull-Rom curves.
#include <cmath>
#include <vector>
#include "rigmath.h"

struct GunKey {
    float t;
    float x, y, z;          // the grip (the weapon's spot in the right hand) moves by this
    float pitch, yaw, roll; // the gun turns: + = muzzle up, muzzle to his right, top towards his left
    float grip, mag, pouch; // where the left hand is: on the front grip / under the gun at the magazine / at his left hip
    float chest, head;      // extra chest turn (right shoulder back) and head drop
};

// The aim: the right hand on the grip in front of the right shoulder, the stock against the shoulder, the chest
// turned a little so the right shoulder sits behind the gun (a rifleman's bladed stance), head down on the stock.
struct GunBase { float x, y, z; float chest, headDrop, headRoll; float pouch[3]; float mag[3]; };
static GunBase kGunBase = {   // not const: dev commands tune it in game
    38.0f, 10.0f, -5.0f,     // the grip, from the neck (bind -6.5, 0, 55.1): 31 in front of the body centre, right of it, chest height
    14.0f, 12.0f, 7.0f,       // chest turn, head drop, head roll onto the stock
    { 2.0f, -13.0f, 6.0f },   // the left-hip pouch (body frame from the actor centre)
    { 8.0f, -6.0f, 0.0f },    // the magazine: along the barrel, below, to the left of the grip (gun frame)
};

// Breathing, while aiming (loops).
static const GunKey kClipAim[] = {
    { 0.0f, 0, 0, 0,     0, 0, 0,     1, 0, 0,   0, 0 },
    { 1.6f, 0, 0, 0.45f, 0.35f, 0, 0, 1, 0, 0,   0.3f, 0 },
    { 3.2f, 0, 0, 0,     0, 0, 0,     1, 0, 0,   0, 0 },
};
// A shot: the gun kicks back into the shoulder and the muzzle rises, then settles.
static const GunKey kClipFire[] = {
    { 0.00f, 0, 0, 0,          0, 0, 0,          1, 0, 0,   0, 0 },
    { 0.04f, -2.6f, 0, 0.7f,   5.0f, -0.6f, 0.4f, 1, 0, 0,   -1.2f, -1.0f },
    { 0.12f, -1.2f, 0, 0.5f,   2.6f, -0.3f, 0.2f, 1, 0, 0,   -0.6f, -0.5f },
    { 0.26f, 0, 0, 0,          0, 0, 0,          1, 0, 0,   0, 0 },
};
// A reload: the gun drops and tilts, the left hand takes the old magazine out, puts it away at the hip, takes a new
// one, pushes it in (the gun jumps), and goes back to the front grip.
static const GunKey kClipReload[] = {
    { 0.00f, 0, 0, 0,             0, 0, 0,              1, 0, 0,   0, 0 },
    { 0.30f, 2, -3, -13,          -8, -14, -34,         0, 1, 0,   -5, -4 },   // stock out of the shoulder, gun down and over, hand on the magazine
    { 0.50f, 2, -3, -13,          -9, -14, -36,         0, 1, 0,   -5, -4 },   // pulls it out
    { 0.85f, 1, -3, -14,          -9, -14, -36,         0, 0, 1,   -7, -3 },   // old one away, new one from the pouch
    { 1.20f, 2, -3, -13,          -8, -14, -34,         0, 1, 0,   -5, -5 },   // new magazine at the gun
    { 1.32f, 2, -3, -11.5f,       -6, -13, -32,         0, 1, 0,   -5, -5 },   // pushed home: the gun jumps
    { 1.65f, 1, -1, -5,           -3, -5, -12,          1, 0, 0,   -2, -2 },   // left hand back on the front grip
    { 2.00f, 0, 0, 0,             0, 0, 0,              1, 0, 0,   0, 0 },
};
enum GunClip { kGunClipAim = 0, kGunClipFire = 1, kGunClipReload = 2 };
inline const GunKey* GunClipKeys(int c, int& n) {
    if (c == kGunClipFire) { n = (int)(sizeof(kClipFire) / sizeof(GunKey)); return kClipFire; }
    if (c == kGunClipReload) { n = (int)(sizeof(kClipReload) / sizeof(GunKey)); return kClipReload; }
    n = (int)(sizeof(kClipAim) / sizeof(GunKey)); return kClipAim;
}
inline float GunClipLength(int c) { int n; const GunKey* k = GunClipKeys(c, n); return k[n - 1].t; }

// The clip at time t (clamped; the aim clip loops).
inline GunKey GunSample(int c, float t) {
    int n; const GunKey* k = GunClipKeys(c, n);
    float len = k[n - 1].t;
    if (c == kGunClipAim) { t = fmodf(t, len); if (t < 0) t += len; }
    if (t <= 0) return k[0];
    if (t >= len) return k[n - 1];
    int i = 0; while (i < n - 2 && t > k[i + 1].t) ++i;
    float u = (t - k[i].t) / (k[i + 1].t - k[i].t);
    const float* p1 = &k[i].x; const float* p2 = &k[i + 1].x;
    const float* p0 = i > 0 ? &k[i - 1].x : p1; const float* p3 = i + 2 < n ? &k[i + 2].x : p2;
    float t0 = i > 0 ? k[i - 1].t : k[i].t, t1 = k[i].t, t2 = k[i + 1].t, t3 = i + 2 < n ? k[i + 2].t : k[i + 1].t;
    GunKey o; o.t = t; float* q = &o.x;
    const int nf = 11;
    for (int f = 0; f < nf; ++f) {
        // Catmull-Rom with tangents scaled to uneven key spacing; a key whose neighbours are equal is a hold (zero slope)
        float m1 = (t2 - t0) > 1e-6f ? (p2[f] - p0[f]) / (t2 - t0) * (t2 - t1) : 0;
        float m2 = (t3 - t1) > 1e-6f ? (p3[f] - p1[f]) / (t3 - t1) * (t2 - t1) : 0;
        float u2 = u * u, u3 = u2 * u;
        q[f] = (2 * u3 - 3 * u2 + 1) * p1[f] + (u3 - 2 * u2 + u) * m1 + (-2 * u3 + 3 * u2) * p2[f] + (u3 - u2) * m2;
    }
    return o;
}
inline GunKey GunAddKeys(const GunKey& a, const GunKey& b, float wb) {   // a + wb * b (b's left-hand weights blend instead)
    GunKey o = a; const float* p = &b.x; float* q = &o.x;
    for (int f = 0; f < 11; ++f) q[f] += p[f] * wb;
    o.grip = a.grip + (b.grip - a.grip) * wb; o.mag = a.mag + (b.mag - a.mag) * wb; o.pouch = a.pouch + (b.pouch - a.pouch) * wb;
    return o;
}

// The weapon's own frame on a stand-in: which of its axes is the barrel and which is up (signed, 1-based: 1 = +X,
// -2 = -Y ...), found once while the stand-in aims it roughly forward.
inline RVec GunAxis(const M3& m, int a) { RVec v = m.c[(a > 0 ? a : -a) - 1]; return a < 0 ? Scale(v, -1) : v; }
inline void GunSnapAxes(const M3& mesh, RVec fwd, RVec up, int& barrel, int& top) {
    float best = -2; barrel = 1;
    for (int k = 0; k < 3; ++k) { float d = Dot(mesh.c[k], fwd); if (fabsf(d) > best) { best = fabsf(d); barrel = d < 0 ? -(k + 1) : k + 1; } }
    best = -2; top = 3;
    for (int k = 0; k < 3; ++k) { if (k + 1 == (barrel > 0 ? barrel : -barrel)) continue; float d = Dot(mesh.c[k], up); if (fabsf(d) > best) { best = fabsf(d); top = d < 0 ? -(k + 1) : k + 1; } }
}
// A clean frame from a forward and an (approximate) up direction: columns forward, up, left (forward x up = left).
inline M3 GunFrame(RVec f, RVec u) { f = Norm(f); u = Norm(Sub(u, Scale(f, Dot(u, f)))); M3 m; m.c[0] = f; m.c[1] = u; m.c[2] = Cross(f, u); return m; }

struct GunBones { int rArm = -1, rFore = -1, rHand = -1, lArm = -1, lFore = -1, lHand = -1; std::vector<int> lThumb, rThumb; };
struct GunIn {
    M3 body;            // the body frame in the world (the actor's turn)
    float pitch = 0;    // look up/down (radians, + = up)
    RVec pivot;         // where the aim turns about (the neck now)
    RVec pivotBind;     // the same point in the body frame (the neck's bind position)
    M3 handS;           // the stand-in's right hand frame and its weapon's frame (both in the world), and the weapon
    M3 meshS;           //   spot's offset in the hand frame (all three only give how the weapon sits in the hand)
    RVec spotInHand;
    M3 handRestW;       // the stand-in's right hand frame at rest, in the world (our hand's delta is measured from it)
    int barrel = 1, top = 3;
    float grip[3] = { 20, 0, 0 };   // the front grip on this weapon, from the spot: along the barrel, up, to the left
    float curl = 50;    // left-hand fingers round the gun (degrees per joint)
    float curlRight = 45;   // right-hand fingers round the grip (on top of the stand-in's own)
    float elbowOut = 0.5f, elbowDown = 1.2f, elbowBack = 0.3f;   // where the right elbow points (body frame mix)
    float w = 1;        // how much of this pose (0 = leave the arms as they are)
};
struct GunOut { RVec spot, fwd, up; M3 mesh; RVec leftGoal, leftWrist; float rightMiss = 0, leftMiss = 0; };

// Turn a bone and everything below it by R (world) about its own position, as a local turn: used for the chest turn.
inline void GunTurnLocal(const std::vector<int>& parents, std::vector<M3>& delta, int bone, const M3& R) { RigTurnBelow(parents, delta, bone, R); }

// The chest turn and head drop of the pose (before the arms are solved). spine = Spine1, Spine2; head = the head.
inline void GunTorso(const std::vector<int>& parents, std::vector<M3>& delta, const int spine[2], int neck, int head, const GunKey& k,
                     const M3& body, float w) {
    float chest = (kGunBase.chest + k.chest) * w * 3.14159265f / 180;
    RVec up = body.c[2];
    if (spine[0] >= 0) RigTurnBelow(parents, delta, spine[0], AxisAngle(up, chest * 0.45f));
    if (spine[1] >= 0) RigTurnBelow(parents, delta, spine[1], AxisAngle(up, chest * 0.55f));
    if (neck >= 0) RigTurnBelow(parents, delta, neck, AxisAngle(up, -chest * 0.6f));   // the head keeps looking ahead
    if (head >= 0) {
        RigTurnBelow(parents, delta, head, AxisAngle(up, -chest * 0.4f));
        float drop = (kGunBase.headDrop + k.head) * w * 3.14159265f / 180, roll = kGunBase.headRoll * w * 3.14159265f / 180;
        RigTurnBelow(parents, delta, head, MulM(AxisAngle(body.c[0], -roll), AxisAngle(body.c[1], drop)));   // +Y turn = nose down, -X = tilt right
    }
}

// Where the gun is (world): its spot (the grip in the right hand) and its frame.
inline void GunPlace(const GunIn& in, const GunKey& k, RVec& spot, M3& aimFrame, RVec& fwd, RVec& up) {
    aimFrame = MulM(PitchRot(in.body.c[0], in.pitch), in.body);
    RVec off{ kGunBase.x + k.x, kGunBase.y + k.y, kGunBase.z + k.z };
    spot = Add(in.pivot, Mul(aimFrame, off));
    const float d = 3.14159265f / 180;
    M3 g = MulM(AxisAngle({ 0, 0, 1 }, k.yaw * d), MulM(AxisAngle({ 0, 1, 0 }, -k.pitch * d), AxisAngle({ 1, 0, 0 }, k.roll * d)));
    fwd = Mul(aimFrame, Mul(g, RVec{ 1, 0, 0 })); up = Mul(aimFrame, Mul(g, RVec{ 0, 0, 1 }));
}

inline M3 GunNlerp(const M3& a, const M3& b, float w) {   // a -> b
    if (w <= 0) return a;
    if (w >= 1) return b;
    Q p = ToQ(a), q = ToQ(b);
    if (p.w * q.w + p.x * q.x + p.y * q.y + p.z * q.z < 0) q = { -q.w, -q.x, -q.y, -q.z };
    return FromQ({ p.w + (q.w - p.w) * w, p.x + (q.x - p.x) * w, p.y + (q.y - p.y) * w, p.z + (q.z - p.z) * w });
}
inline RVec GunPerp(RVec v, RVec n) { return Sub(v, Scale(n, Dot(v, n))); }

// One arm to a wrist position, the elbow on the `pole` side, bending like an elbow does: the forearm only hinges on
// the upper arm, about the axis that, at rest (palm down, arm out), swings the forearm forward. The hand and fingers
// keep their angle to the forearm. Returns how far the wrist was out of reach.
inline float GunArm(const std::vector<int>& parents, const std::vector<RVec>& bindW, std::vector<M3>& delta, std::vector<RVec>& pos,
                    int ua, int fa, int ha, RVec wrist, RVec pole, RVec fwd) {
    RVec S = pos[ua];
    RVec a0 = Sub(bindW[fa], bindW[ua]), f0 = Sub(bindW[ha], bindW[fa]);
    float l1 = Len(a0), l2 = Len(f0);
    RVec d = Sub(wrist, S); float dist = Len(d), miss = 0;
    if (l1 < 1e-3f || l2 < 1e-3f || dist < 1e-3f) return 0;
    float maxR = (l1 + l2) * 0.998f, minR = fabsf(l1 - l2) + 1.0f;
    if (dist > maxR) { miss = dist - maxR; dist = maxR; }
    if (dist < minR) dist = minR;
    RVec dn = Norm(d);
    RVec p = GunPerp(pole, dn);
    if (Len(p) < 1e-3f) p = GunPerp({ 0, 0, -1 }, dn);
    p = Norm(p);
    float a = (l1 * l1 - l2 * l2 + dist * dist) / (2 * dist), h2 = l1 * l1 - a * a, h = h2 > 0 ? sqrtf(h2) : 0;
    RVec E = Add(Add(S, Scale(dn, a)), Scale(p, h)), Wr = Add(S, Scale(dn, dist));
    RVec a1 = Norm(Sub(E, S)), f1 = Norm(Sub(Wr, E));
    RVec h0 = Norm(Cross(Norm(f0), fwd)), h1 = Norm(Cross(p, dn));
    M3 U = MulM(GunFrame(a1, h1), T(GunFrame(Norm(a0), h0)));
    M3 F = MulM(GunFrame(f1, h1), T(GunFrame(Norm(f0), h0)));
    M3 oldF = delta[fa];
    delta[ua] = U; delta[fa] = F;
    RigTurnBelow(parents, delta, ha, MulM(F, T(oldF)));
    RigPositions(parents, bindW, delta, pos);
    return miss;
}

// Both arms onto the gun. delta/pos: world turns and positions (as body.cpp has them, positions solved), bindW =
// bind positions in the world. Returns where the gun goes; the caller places the weapon on our right hand as usual.
inline GunOut GunArms(const std::vector<int>& parents, const std::vector<RVec>& bindW, std::vector<M3>& delta, std::vector<RVec>& pos,
                      const GunBones& b, const GunIn& in, const GunKey& k) {
    GunOut o;
    M3 aimFrame; GunPlace(in, k, o.spot, aimFrame, o.fwd, o.up);
    if (b.rArm < 0 || b.rFore < 0 || b.rHand < 0) return o;
    // the turn R taking the weapon's barrel / top (as it sits on the stand-in) onto the wanted ones; our hand = R * theirs
    RVec bS = GunAxis(in.meshS, in.barrel), uS = GunAxis(in.meshS, in.top);
    M3 R = MulM(GunFrame(o.fwd, o.up), T(GunFrame(bS, uS)));
    M3 F = MulM(R, in.handS);   // our right hand's frame
    o.mesh = MulM(R, in.meshS);
    M3 Dh = MulM(F, T(in.handRestW));   // its turn from rest
    RVec wrist = Sub(o.spot, Mul(F, in.spotInHand));
    std::vector<M3> d0 = delta;
    RVec down = Scale(in.body.c[2], -1), right = in.body.c[1], fwdB = in.body.c[0];
    // right elbow: behind the hand's length (a straight wrist), pulled down and out (a rifleman's elbow)
    int f2 = b.rHand + 1 < (int)bindW.size() ? b.rHand + 1 : b.rHand;
    for (int i = 0; i < (int)parents.size(); ++i) if (parents[i] == b.rHand) { f2 = i; break; }
    RVec L = Norm(Mul(Dh, Sub(bindW[f2], bindW[b.rHand])));
    RVec dn = Norm(Sub(wrist, pos[b.rArm]));
    RVec pole = Norm(GunPerp(Add(Scale(right, in.elbowOut), Add(Scale(down, in.elbowDown), Scale(fwdB, -in.elbowBack))), dn));
    o.rightMiss = GunArm(parents, bindW, delta, pos, b.rArm, b.rFore, b.rHand, wrist, pole, fwdB);
    RigTurnBelow(parents, delta, b.rHand, MulM(Dh, T(delta[b.rHand])));   // hand (and fingers) to F
    RigCurl(parents, delta, b.rHand, b.rThumb, Scale(in.body.c[0], -1), in.curlRight * in.w * 3.14159265f / 180);   // the right fingers close round the grip
    RigPositions(parents, bindW, delta, pos);
    // the left hand: on the front grip, at the magazine, or at the hip pouch, as the clip says
    RVec left = Cross(o.fwd, o.up), gunRight = Scale(left, -1);
    RVec gripP = Add(o.spot, Add(Scale(o.fwd, in.grip[0]), Add(Scale(o.up, in.grip[1]), Scale(left, in.grip[2]))));
    RVec magP = Add(o.spot, Add(Scale(o.fwd, kGunBase.mag[0]), Add(Scale(o.up, kGunBase.mag[1]), Scale(left, kGunBase.mag[2]))));
    RVec bodyO = Sub(in.pivot, Mul(in.body, in.pivotBind));   // the actor centre
    RVec pouchP = Add(bodyO, Mul(in.body, RVec{ kGunBase.pouch[0], kGunBase.pouch[1], kGunBase.pouch[2] }));
    float ws = k.grip + k.mag + k.pouch; if (ws < 1e-3f) ws = 1;
    float wg = k.grip / ws;
    o.leftGoal = Scale(Add(Scale(gripP, k.grip), Add(Scale(magP, k.mag), Scale(pouchP, k.pouch))), 1 / ws);
    if (b.lArm >= 0 && b.lFore >= 0 && b.lHand >= 0) {
        // on the grip the palm is under the gun, facing up into it, the fingers round its right side
        int lf2 = b.lHand;
        for (int i = 0; i < (int)parents.size(); ++i) if (parents[i] == b.lHand && i != (b.lThumb.empty() ? -1 : b.lThumb[0])) { lf2 = i; break; }
        RVec reach = Norm(Sub(o.leftGoal, pos[b.lArm]));
        RVec P = Norm(Add(o.up, Scale(gunRight, 0.25f)));
        RVec Lh = Norm(GunPerp(Add(reach, Scale(gunRight, 0.9f)), P));
        RVec L0 = Norm(Sub(bindW[lf2], bindW[b.lHand]));
        M3 Dl = MulM(GunFrame(Lh, P), T(GunFrame(L0, Scale(in.body.c[2], -1))));
        RVec wristL = Sub(o.leftGoal, Scale(Add(Scale(Lh, 5.5f), Scale(P, 2.5f)), wg));   // the palm, not the wrist, on the gun
        RVec poleL = Add(down, Scale(right, -0.4f));
        o.leftWrist = wristL;
        o.leftMiss = GunArm(parents, bindW, delta, pos, b.lArm, b.lFore, b.lHand, wristL, poleL, fwdB);
        RigTurnBelow(parents, delta, b.lHand, MulM(GunNlerp(delta[b.lHand], Dl, wg), T(delta[b.lHand])));
        float curl = in.curl * (k.grip + 0.6f * k.mag) / ws * 3.14159265f / 180;
        RigCurl(parents, delta, b.lHand, b.lThumb, in.body.c[0], curl);
    }
    // blend in (raising / lowering the gun)
    if (in.w < 0.999f) for (size_t i = 0; i < delta.size(); ++i) delta[i] = GunNlerp(d0[i], delta[i], in.w);
    RigPositions(parents, bindW, delta, pos);
    return o;
}
