#pragma once
// Small rotation maths for the player body (header only, shared by the mod and tools/jackview):
// 3x3 rotations stored as columns (x, y, z axes), quaternions, the computed "virtual" bones of our rig
// (handbook 3.6: counter-twist, twist share, half angle - the same rules as tools/jack2/rig.py solve) and a
// two-bone leg IK.
#include <cmath>
#include <vector>
#include "render.h"

struct M3 { RVec c[3]; };
inline RVec Add(RVec a, RVec b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline RVec Sub(RVec a, RVec b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline RVec Scale(RVec a, float s) { return { a.x * s, a.y * s, a.z * s }; }
inline float Dot(RVec a, RVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline RVec Mul(const M3& m, RVec v) { return { m.c[0].x * v.x + m.c[1].x * v.y + m.c[2].x * v.z, m.c[0].y * v.x + m.c[1].y * v.y + m.c[2].y * v.z, m.c[0].z * v.x + m.c[1].z * v.y + m.c[2].z * v.z }; }
inline M3 MulM(const M3& a, const M3& b) { M3 r; for (int i = 0; i < 3; ++i) r.c[i] = Mul(a, b.c[i]); return r; }
inline M3 T(const M3& m) {
    M3 r;
    r.c[0] = { m.c[0].x, m.c[1].x, m.c[2].x }; r.c[1] = { m.c[0].y, m.c[1].y, m.c[2].y }; r.c[2] = { m.c[0].z, m.c[1].z, m.c[2].z };
    return r;
}
inline float Len(RVec v) { return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z); }
inline RVec Norm(RVec v) { float l = Len(v); return l > 1e-6f ? RVec{ v.x / l, v.y / l, v.z / l } : RVec{ 1, 0, 0 }; }
inline RVec Cross(RVec a, RVec b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline M3 Ident() { M3 m; m.c[0] = { 1, 0, 0 }; m.c[1] = { 0, 1, 0 }; m.c[2] = { 0, 0, 1 }; return m; }

struct Q { float w, x, y, z; };
inline Q ToQ(const M3& m) {
    float m00 = m.c[0].x, m11 = m.c[1].y, m22 = m.c[2].z, tr = m00 + m11 + m22; Q q;
    if (tr > 0) { float s = sqrtf(tr + 1) * 2; q = { 0.25f * s, (m.c[1].z - m.c[2].y) / s, (m.c[2].x - m.c[0].z) / s, (m.c[0].y - m.c[1].x) / s }; }
    else if (m00 > m11 && m00 > m22) { float s = sqrtf(1 + m00 - m11 - m22) * 2; q = { (m.c[1].z - m.c[2].y) / s, 0.25f * s, (m.c[1].x + m.c[0].y) / s, (m.c[2].x + m.c[0].z) / s }; }
    else if (m11 > m22) { float s = sqrtf(1 + m11 - m00 - m22) * 2; q = { (m.c[2].x - m.c[0].z) / s, (m.c[1].x + m.c[0].y) / s, 0.25f * s, (m.c[2].y + m.c[1].z) / s }; }
    else { float s = sqrtf(1 + m22 - m00 - m11) * 2; q = { (m.c[0].y - m.c[1].x) / s, (m.c[2].x + m.c[0].z) / s, (m.c[2].y + m.c[1].z) / s, 0.25f * s }; }
    return q;
}
inline Q QNorm(Q q) { float n = sqrtf(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z); if (n < 1e-9f) return { 1, 0, 0, 0 }; return { q.w / n, q.x / n, q.y / n, q.z / n }; }
inline M3 FromQ(Q q) {
    q = QNorm(q);
    M3 m;
    m.c[0] = { 1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y + q.w * q.z), 2 * (q.x * q.z - q.w * q.y) };
    m.c[1] = { 2 * (q.x * q.y - q.w * q.z), 1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z + q.w * q.x) };
    m.c[2] = { 2 * (q.x * q.z + q.w * q.y), 2 * (q.y * q.z - q.w * q.x), 1 - 2 * (q.x * q.x + q.y * q.y) };
    return m;
}
inline Q QMul(Q a, Q b) {
    return { a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
             a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w };
}
inline Q QConj(Q q) { return { q.w, -q.x, -q.y, -q.z }; }
inline Q QPow(Q q, float f) {   // slerp(identity, q, f)
    q = QNorm(q);
    if (q.w < 0) q = { -q.w, -q.x, -q.y, -q.z };
    float ang = 2 * acosf(q.w > 1 ? 1 : q.w), s = sinf(ang * 0.5f);
    if (s < 1e-7f) return { 1, 0, 0, 0 };
    float k = sinf(f * ang * 0.5f) / s;
    return { cosf(f * ang * 0.5f), q.x * k, q.y * k, q.z * k };
}
inline Q TwistAbout(Q q, RVec axis) {   // swing-twist: the part of q that turns about the axis
    RVec a = Norm(axis);
    float d = q.x * a.x + q.y * a.y + q.z * a.z;
    Q t{ q.w, a.x * d, a.y * d, a.z * d };
    float n = sqrtf(t.w * t.w + t.x * t.x + t.y * t.y + t.z * t.z);
    if (n < 1e-6f) return { 1, 0, 0, 0 };
    return { t.w / n, t.x / n, t.y / n, t.z / n };
}
inline M3 RotBetween(RVec a, RVec b) {   // the smallest turn taking direction a to direction b
    a = Norm(a); b = Norm(b);
    RVec c = Cross(a, b); float d = Dot(a, b);
    if (d < -0.9999f) { RVec p = fabsf(a.x) < 0.9f ? Cross(a, { 1, 0, 0 }) : Cross(a, { 0, 1, 0 }); p = Norm(p); return FromQ({ 0, p.x, p.y, p.z }); }
    return FromQ(QNorm({ 1 + d, c.x, c.y, c.z }));
}

// Positions of all bones from their world turns: each bone hangs off its parent as in the bind pose.
// bindW = bind positions in the world (ra * bind + loc). Bones with fixed[i] keep pos[i] (the root).
inline void RigPositions(const std::vector<int>& parents, const std::vector<RVec>& bindW, const std::vector<M3>& delta, std::vector<RVec>& pos) {
    for (size_t i = 0; i < parents.size(); ++i) {
        int p = parents[i];
        if (p >= 0) pos[i] = Add(pos[p], Mul(delta[p], Sub(bindW[i], bindW[p])));
    }
}

// The virtual bones (rule != 0) from the real ones. delta = world turns away from the bind pose, pos = world
// positions, bindW = bind positions in the world. Rules come after all bones they read (checked on load).
inline void RigVirtual(const std::vector<RRule>& rules, const std::vector<RVec>& bindW, std::vector<M3>& delta, std::vector<RVec>& pos) {
    for (size_t i = 0; i < rules.size(); ++i) {
        const RRule& r = rules[i];
        if (!r.kind) continue;
        Q dp = ToQ(delta[r.a]);
        if (r.kind == 1) {          // counter: the limb's swing and only a share f of its twist
            Q q = QMul(QConj(dp), ToQ(delta[r.b]));
            Q tw = TwistAbout(q, Sub(bindW[r.c], bindW[r.b]));
            Q sw = QMul(q, QConj(tw));
            delta[i] = FromQ(QMul(QMul(dp, sw), QPow(tw, r.f)));
            pos[i] = Add(pos[r.b], Mul(delta[r.b], Sub(bindW[i], bindW[r.b])));
        } else if (r.kind == 2) {   // twist: a share f of the child's turn about the parent's length
            Q q = QMul(QConj(dp), ToQ(delta[r.b]));
            delta[i] = FromQ(QMul(dp, QPow(TwistAbout(q, Sub(bindW[r.b], bindW[r.a])), r.f)));
            pos[i] = Add(pos[r.a], Mul(delta[r.a], Sub(bindW[i], bindW[r.a])));
        } else if (r.kind == 3) {   // half: part of the way from the parent's turn to the child's, at the joint
            Q q = QMul(QConj(dp), ToQ(delta[r.b]));
            delta[i] = FromQ(QMul(dp, QPow(q, r.f)));
            pos[i] = pos[r.b];
        }
    }
}

// Turn by angle a (radians, + = up) about the body's sideways axis: forward tips towards up.
inline M3 PitchRot(RVec f, float a) {
    RVec u{ 0, 0, 1 }; float c = cosf(a), s = sinf(a);
    auto rot = [&](RVec v) {
        float vf = v.x * f.x + v.y * f.y + v.z * f.z, vu = v.z;
        RVec rest{ v.x - vf * f.x - vu * u.x, v.y - vf * f.y - vu * u.y, v.z - vf * f.z - vu * u.z };
        float nf = vf * c - vu * s, nu = vf * s + vu * c;
        return RVec{ rest.x + nf * f.x + nu * u.x, rest.y + nf * f.y + nu * u.y, rest.z + nf * f.z + nu * u.z };
    };
    M3 m; m.c[0] = rot({ 1, 0, 0 }); m.c[1] = rot({ 0, 1, 0 }); m.c[2] = rot({ 0, 0, 1 }); return m;
}

// Posture layer: each of the 3 spine bones turns by `back` in its own rest frame (children follow, the neck too); the
// pinned bones (the clavicles) keep their world turn so the arms still aim where they did; the head keeps its world
// turn (the look) with `headLift` on top.
inline void RigPosture(const std::vector<int>& parents, std::vector<M3>& delta, const int spine[3], const int pin[2], int head,
                       const M3& back, const M3& headLift) {
    std::vector<M3> d0 = delta;
    for (int i = 0; i < (int)delta.size(); ++i) {
        int p = parents[i];
        if (p < 0 || i == pin[0] || i == pin[1]) continue;
        if (i == head) { delta[i] = MulM(headLift, d0[i]); continue; }
        M3 L = MulM(T(d0[p]), d0[i]);
        if (i == spine[0] || i == spine[1] || i == spine[2]) L = MulM(L, back);
        delta[i] = MulM(delta[p], L);
    }
}

// A turn about a (unit) axis, right-handed, in radians.
inline M3 AxisAngle(RVec a, float rad) { float s = sinf(rad * 0.5f); return FromQ({ cosf(rad * 0.5f), a.x * s, a.y * s, a.z * s }); }

// Curl the fingers below `hand` (local turns about `axis`, given in the rest frame) by `rad` per joint; bones listed in
// `skip` (the thumb) stay as they are. Children follow.
inline void RigCurl(const std::vector<int>& parents, std::vector<M3>& delta, int hand, const std::vector<int>& skip, RVec axis, float rad) {
    if (hand < 0 || rad == 0) return;
    std::vector<M3> d0 = delta; M3 A = AxisAngle(axis, rad);
    for (int i = 0; i < (int)delta.size(); ++i) {
        int p = parents[i];
        if (p < 0 || i == hand) continue;
        bool under = false, skipped = false;
        for (int b = i; b >= 0; b = parents[b]) { if (b == hand) { under = true; break; } for (int k : skip) if (b == k) skipped = true; }
        if (!under) continue;
        M3 L = MulM(T(d0[p]), d0[i]);
        if (!skipped) L = MulM(L, A);
        delta[i] = MulM(delta[p], L);
    }
}

// Turn a bone and everything below it by R (world). Used after an arm IK so the hand and fingers go with the forearm.
inline void RigTurnBelow(const std::vector<int>& parents, std::vector<M3>& delta, int root, const M3& R) {
    if (root < 0) return;
    for (int i = 0; i < (int)delta.size(); ++i)
        for (int b = i; b >= 0; b = parents[b]) if (b == root) { delta[i] = MulM(R, delta[i]); break; }
}

// Two-bone IK: turn the thigh and calf (world turns dThigh, dCalf) so the ankle reaches target, keeping the knee
// in the plane it bends in now. hip/knee/ankle = current positions. Returns how far the target was out of reach.
inline float RigTwoBone(RVec hip, RVec knee, RVec ankle, RVec target, RVec kneeFwd, M3& dThigh, M3& dCalf) {
    float l1 = Len(Sub(knee, hip)), l2 = Len(Sub(ankle, knee));
    RVec d = Sub(target, hip); float dist = Len(d);
    if (l1 < 1e-3f || l2 < 1e-3f || dist < 1e-3f) return 0;
    float maxR = (l1 + l2) * 0.9995f, minR = fabsf(l1 - l2) + 0.5f, miss = 0;
    // soft limit: close to full stretch the reach eases in, so the knee doesn't snap straight
    float soft = maxR * 0.97f;
    if (dist > soft) { float e = dist - soft, room = maxR - soft; float nd = soft + room * (1 - expf(-e / room)); miss = dist - nd; dist = nd; }
    if (dist < minR) dist = minR;
    RVec dn = Norm(d);
    RVec pole = Sub(Sub(knee, hip), Scale(dn, Dot(Sub(knee, hip), dn)));
    if (Len(pole) < 0.05f * l1) pole = Sub(kneeFwd, Scale(dn, Dot(kneeFwd, dn)));
    pole = Norm(pole);
    float a = (l1 * l1 - l2 * l2 + dist * dist) / (2 * dist);
    float h2 = l1 * l1 - a * a; float h = h2 > 0 ? sqrtf(h2) : 0;
    RVec k2 = Add(Add(hip, Scale(dn, a)), Scale(pole, h));
    RVec a2 = Add(hip, Scale(dn, dist));
    M3 r1 = RotBetween(Sub(knee, hip), Sub(k2, hip));
    dThigh = MulM(r1, dThigh);
    RVec shin = Mul(r1, Sub(ankle, knee));
    M3 r2 = RotBetween(shin, Sub(a2, k2));
    dCalf = MulM(r2, MulM(r1, dCalf));
    return miss;
}
