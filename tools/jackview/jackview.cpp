// jackview: draws our player model offline with the mod's own loader and shader (src/jackdraw.cpp) on a software
// D3D11 device (WARP), and checks the mod's bone maths (src/rigmath.h) against tools/jack2/rig.py.
//   jackview <model folder\> <solver_test.bin> <out folder\>
// Writes <out>/<view>.bmp (tone-mapped) and prints "SOLVER OK/FAIL", "IK OK/FAIL", "VIEW OK".
#include <windows.h>
#include <d3d11.h>
#include <cstdio>
#include <cstdarg>
#include <cstdint>
#include <cmath>
#include <string>
#include <vector>
#include "jackdraw.h"
#include "rigmath.h"
#include "gunanim.h"

static void Print(const char* fmt, ...) { va_list a; va_start(a, fmt); vprintf(fmt, a); va_end(a); printf("\n"); }
static const float kPi = 3.14159265f;

// ------------------------------------------------------------------------------------------------ the rig
struct Rig {
    const RModelInfo* info; int nb;
    std::vector<M3> delta; std::vector<RVec> pos;
    explicit Rig(const RModelInfo& i) : info(&i), nb((int)i.names.size()), delta(nb, Ident()), pos(i.bind) {}
    int Find(const char* n) const { for (int i = 0; i < nb; ++i) if (_stricmp(info->names[i].c_str(), n) == 0) return i; return -1; }
    bool Under(int i, int root) const { for (int b = i; b >= 0; b = info->parents[b]) if (b == root) return true; return false; }
    void Turn(const char* bone, RVec axis, float deg) {   // turn a bone and everything below it (world turns)
        int r = Find(bone); if (r < 0) return;
        M3 R = FromQ(QNorm({ cosf(deg * kPi / 360), Norm(axis).x * sinf(deg * kPi / 360), Norm(axis).y * sinf(deg * kPi / 360), Norm(axis).z * sinf(deg * kPi / 360) }));
        for (int i = 0; i < nb; ++i) if (info->rules[i].kind == 0 && Under(i, r)) delta[i] = MulM(R, delta[i]);
    }
    void Solve() { RigPositions(info->parents, info->bind, delta, pos); RigVirtual(info->rules, info->bind, delta, pos); }
    void Skin(std::vector<float>& m) const {
        m.assign(nb * 12, 0);
        for (int i = 0; i < nb; ++i) {
            const M3& r = delta[i]; RVec t = Sub(pos[i], Mul(r, info->bind[i]));
            float* o = &m[i * 12];
            o[0] = r.c[0].x; o[1] = r.c[1].x; o[2] = r.c[2].x; o[3] = t.x;
            o[4] = r.c[0].y; o[5] = r.c[1].y; o[6] = r.c[2].y; o[7] = t.y;
            o[8] = r.c[0].z; o[9] = r.c[1].z; o[10] = r.c[2].z; o[11] = t.z;
        }
    }
};

static bool SolverTest(const RModelInfo& info, const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) { Print("SOLVER FAIL: no %s", path); return false; }
    char magic[4]; uint32_t np, nb, ns;
    if (fread(magic, 1, 4, f) != 4 || memcmp(magic, "JST1", 4) || fread(&np, 4, 1, f) != 1 || fread(&nb, 4, 1, f) != 1 || fread(&ns, 4, 1, f) != 1 || nb != info.names.size()) { Print("SOLVER FAIL: bad test file"); fclose(f); return false; }
    std::vector<uint32_t> samp(ns); fread(samp.data(), 4, ns, f);
    size_t nv; const unsigned char* V = JackDevVertices(nv);
    float worstPos = 0, worstRot = 0, worstSkin = 0;
    for (uint32_t k = 0; k < np; ++k) {
        std::vector<M3> eD(nb); std::vector<RVec> eP(nb);
        for (uint32_t i = 0; i < nb; ++i) { float m[12]; fread(m, 4, 12, f); for (int c = 0; c < 3; ++c) eD[i].c[c] = { m[c * 3], m[c * 3 + 1], m[c * 3 + 2] }; eP[i] = { m[9], m[10], m[11] }; }
        std::vector<float> ex(ns * 3); fread(ex.data(), 4, ns * 3, f);
        Rig r(info);
        for (uint32_t i = 0; i < nb; ++i) if (!info.rules[i].kind) r.delta[i] = eD[i];
        r.pos[0] = eP[0];
        r.Solve();
        for (uint32_t i = 0; i < nb; ++i) {
            worstPos = fmaxf(worstPos, Len(Sub(r.pos[i], eP[i])));
            for (int c = 0; c < 3; ++c) worstRot = fmaxf(worstRot, Len(Sub(r.delta[i].c[c], eD[i].c[c])));
        }
        for (uint32_t s = 0; s < ns; ++s) {
            const unsigned char* v = V + (size_t)samp[s] * 76;
            RVec p; memcpy(&p, v, 12); RVec o{};
            for (int j = 0; j < 4; ++j) {
                int b = v[52 + j]; float w = v[56 + j] / 255.0f;
                o = Add(o, Scale(Add(Mul(r.delta[b], Sub(p, info.bind[b])), r.pos[b]), w));
            }
            worstSkin = fmaxf(worstSkin, Len(Sub(o, { ex[s * 3], ex[s * 3 + 1], ex[s * 3 + 2] })));
        }
    }
    fclose(f);
    bool ok = worstPos < 0.02f && worstRot < 2e-4f && worstSkin < 0.02f;
    Print("SOLVER %s: %u poses, worst bone position %.5f uu, worst turn %.6f, worst skinned point %.5f uu", ok ? "OK" : "FAIL", np, worstPos, worstRot, worstSkin);
    return ok;
}

// Pelvis lowered by 20 units, feet sent back to where they stood: they must land there, knees forward.
static bool IkTest(const RModelInfo& info) {
    Rig r(info);
    bool ok = true;
    for (const char* s : { "L", "R" }) {
        char th[32], ca[32], fo[32];
        snprintf(th, 32, "Bip01_%s_Thigh", s); snprintf(ca, 32, "Bip01_%s_Calf", s); snprintf(fo, 32, "Bip01_%s_Foot", s);
        int t = r.Find(th), c = r.Find(ca), ft = r.Find(fo);
        if (t < 0 || c < 0 || ft < 0) return false;
        RVec target = info.bind[ft];
        Rig q(info);
        q.pos[0] = Add(q.pos[0], { 0, 0, -20 });
        q.Solve();
        float miss = RigTwoBone(q.pos[t], q.pos[c], q.pos[ft], target, { 1, 0, 0 }, q.delta[t], q.delta[c]);
        q.Solve();
        float err = Len(Sub(q.pos[ft], target));
        float kneeFwd = q.pos[c].x - info.bind[c].x;
        Print("IK %s: foot off by %.3f uu (miss %.3f), knee moved forward %.1f uu", s, err, miss, kneeFwd);
        ok = ok && err < 0.05f && kneeFwd > 3;
    }
    Print("IK %s", ok ? "OK" : "FAIL");
    return ok;
}

static float AngleDeg(const M3& m) { float c = (m.c[0].x + m.c[1].y + m.c[2].z - 1) * 0.5f; return acosf(fminf(fmaxf(c, -1), 1)) * 180 / kPi; }

// Posture layer (body.cpp, rigmath.h RigPosture): 4 deg back per spine bone -> chest 12 deg back, neck/arms keep
// their world turn, head lifts 3 deg, the neck moves backwards.
static bool PostureTest(const RModelInfo& info, Rig& q) {
    int sp[3] = { q.Find("Bip01_Spine"), q.Find("Bip01_Spine1"), q.Find("Bip01_Spine2") };
    int nk = q.Find("bip01_neck"), hd = q.Find("bip01_head"), ua = q.Find("Bip01_L_UpperArm"), th = q.Find("Bip01_L_Thigh");
    int pin[2] = { q.Find("Bip01_L_Clavicle"), q.Find("Bip01_R_Clavicle") };
    RigPosture(info.parents, q.delta, sp, pin, hd, PitchRot({ 1, 0, 0 }, 4 * kPi / 180), PitchRot({ 1, 0, 0 }, 3 * kPi / 180));
    q.Solve();
    float chest = AngleDeg(q.delta[sp[2]]), neck = AngleDeg(q.delta[nk]), arm = AngleDeg(q.delta[ua]), head = AngleDeg(q.delta[hd]);
    float leg = AngleDeg(q.delta[th]), back = info.bind[nk].x - q.pos[nk].x;
    Print("POSTURE: chest %.2f deg (12), neck %.2f (12), arm %.2f (0), head %.2f (3), leg %.2f (0), neck moved back %.1f uu",
          chest, neck, arm, head, leg, back);
    bool ok = fabsf(chest - 12) < 0.05f && fabsf(neck - 12) < 0.05f && arm < 0.05f && fabsf(head - 3) < 0.05f && leg < 0.05f && back > 1;
    Print("POSTURE %s", ok ? "OK" : "FAIL");
    return ok;
}

// A two-handed aim (as body.cpp does it): the right hand brought in front of the chest, then the left hand onto the
// front of the gun (22 units along the barrel = +X, 2 down, 3 to his left = -Y) by two-bone IK on the left arm.
static bool SupportTest(const RModelInfo& info, Rig& q) {
    int rua = q.Find("Bip01_R_UpperArm"), rfa = q.Find("Bip01_R_Forearm"), rh = q.Find("Bip01_R_Hand");
    int lua = q.Find("Bip01_L_UpperArm"), lfa = q.Find("Bip01_L_Forearm"), lh = q.Find("Bip01_L_Hand");
    q.Solve();
    RVec sh = q.pos[rua];
    RVec rGoal{ sh.x + 28, sh.y - 8, sh.z - 12 };
    M3 f0 = q.delta[rfa];
    RigTwoBone(q.pos[rua], q.pos[rfa], q.pos[rh], rGoal, { 0, 0, -1 }, q.delta[rua], q.delta[rfa]);
    RigTurnBelow(info.parents, q.delta, rh, MulM(q.delta[rfa], T(f0)));
    q.Solve();
    RVec goal = Add(q.pos[rh], RVec{ 22, -3, -2 });
    M3 l0 = q.delta[lfa];
    float miss = RigTwoBone(q.pos[lua], q.pos[lfa], q.pos[lh], goal, { 0, 0, -1 }, q.delta[lua], q.delta[lfa]);
    RigTurnBelow(info.parents, q.delta, lh, MulM(q.delta[lfa], T(l0)));
    q.Solve();
    RVec tip0 = Sub(q.pos[q.Find("Bip01_L_Finger21")], q.pos[q.Find("Bip01_L_Finger2")]);
    RigCurl(info.parents, q.delta, lh, { q.Find("Bip01_L_Finger0") }, { 1, 0, 0 }, 50 * kPi / 180);
    q.Solve();
    RVec tip1 = Sub(q.pos[q.Find("Bip01_L_Finger21")], q.pos[q.Find("Bip01_L_Finger2")]);
    // the palm faces the same way as the hand's own -Z in the A-pose; curled fingers must turn towards it
    RVec palm = Mul(q.delta[lh], RVec{ 0, 0, -1 });
    float towardPalm = Dot(Norm(tip1), palm) - Dot(Norm(tip0), palm);
    Print("SUPPORT: fingers curled %.1f deg, %s the palm", acosf(fminf(1, Dot(Norm(tip0), Norm(tip1)))) * 180 / kPi, towardPalm > 0 ? "towards" : "AWAY FROM");
    float wrist = AngleDeg(MulM(T(q.delta[lfa]), q.delta[lh]));
    q.Solve();
    float err = Len(Sub(q.pos[lh], goal)), elbowDown = q.pos[lua].z - q.pos[lfa].z;
    Print("SUPPORT: left hand off by %.3f uu (out of reach %.2f), elbow %.1f uu below the shoulder, wrist bend %.1f deg (0)", err, miss, elbowDown, wrist);
    bool ok = err < 0.5f && elbowDown > 0 && wrist < 0.05f && towardPalm > 0;
    Print("SUPPORT %s", ok ? "OK" : "FAIL");
    return ok;
}

// Jack's own long-gun clips (src/gunanim.h) on a stand-in-like start pose (both arms held forward, as the splicers'
// pistol aim): the right hand must reach the grip with the weapon turned as asked, the left the point the clip says.
// The weapon sits in the hand as a pistol grip does: barrel along the hand, top on the thumb side, the grip in the palm.
struct GunPose { Rig rig; GunOut out; explicit GunPose(const RModelInfo& i) : rig(i) {} };
static bool GunTest(const RModelInfo& info, GunPose& g, int clip, float t, const char* label, float pitchDeg = 0) {
    Rig& q = g.rig;
    q.Turn("Bip01_R_UpperArm", { 0, 0, 1 }, -75); q.Turn("Bip01_R_Forearm", { 0, 0, 1 }, -15);
    q.Turn("Bip01_L_UpperArm", { 0, 0, 1 }, 75); q.Turn("Bip01_L_Forearm", { 0, 0, 1 }, 15);
    q.Solve();
    GunBones b;
    b.rArm = q.Find("Bip01_R_UpperArm"); b.rFore = q.Find("Bip01_R_Forearm"); b.rHand = q.Find("Bip01_R_Hand");
    b.lArm = q.Find("Bip01_L_UpperArm"); b.lFore = q.Find("Bip01_L_Forearm"); b.lHand = q.Find("Bip01_L_Hand");
    b.lThumb = { q.Find("Bip01_L_Finger0") }; b.rThumb = { q.Find("Bip01_R_Finger0") };
    int sp[2] = { q.Find("Bip01_Spine1"), q.Find("Bip01_Spine2") }, nk = q.Find("bip01_neck"), hd = q.Find("bip01_head");
    GunKey k = GunAddKeys(GunSample(kGunClipAim, 0), GunSample(clip, t), clip == kGunClipAim ? 0.0f : 1.0f);
    GunTorso(info.parents, q.delta, sp, nk, hd, k, Ident(), 1);
    q.Solve();
    GunIn in; in.body = Ident(); in.pitch = pitchDeg * kPi / 180; in.pivot = q.pos[nk]; in.pivotBind = info.bind[nk];
    in.handRestW = Ident();
    in.handS = q.delta[b.rHand];
    RVec L = Norm(Sub(info.bind[q.Find("Bip01_R_Finger2")], info.bind[b.rHand]));
    RVec barrel = Norm(Add(Scale(L, cosf(15 * kPi / 180)), Scale(RVec{ 1, 0, 0 }, sinf(15 * kPi / 180))));
    M3 inHand = GunFrame(barrel, { 1, 0, 0 });   // mesh X = barrel, Y = top, Z = left
    in.meshS = MulM(in.handS, inHand); in.barrel = 1; in.top = 2;
    in.spotInHand = { 1, 4, -3 };
    in.grip[0] = 22; in.grip[1] = -2; in.grip[2] = 0;
    if (getenv("JV_SWEEP") && !strcmp(label, "aim")) {   // try grip places and elbow directions: the straightest right wrist
        GunBase keep = kGunBase;
        for (float gx : { 34.f, 38.f, 42.f, 46.f }) for (float gy : { 4.f, 8.f, 12.f }) for (float gz : { -4.f, -8.f, -12.f })
        for (float eo : { 0.5f, 1.0f }) for (float ed : { 0.2f, 0.6f, 1.2f }) for (float eb : { -0.3f, 0.3f }) {
            Rig r = q; kGunBase.x = gx; kGunBase.y = gy; kGunBase.z = gz; GunIn i2 = in; i2.elbowOut = eo; i2.elbowDown = ed; i2.elbowBack = eb;
            GunOut o2 = GunArms(info.parents, info.bind, r.delta, r.pos, b, i2, k); r.Solve();
            int f2 = r.Find("Bip01_R_Finger2");
            RVec fd = Norm(Sub(r.pos[b.rHand], r.pos[b.rFore])), hv = Norm(Sub(r.pos[f2], r.pos[b.rHand]));
            float ang = acosf(fminf(1, Dot(fd, hv))) * 180 / kPi;
            Print("SWEEP %.0f %.0f %.0f  out %.1f down %.1f back %.1f : wrist %.0f deg, elbow %.0f %.0f %.0f, miss %.1f", gx, gy, gz, eo, ed, eb, ang, r.pos[b.rFore].x, r.pos[b.rFore].y, r.pos[b.rFore].z, o2.rightMiss);
        }
        kGunBase = keep;
    }
    g.out = GunArms(info.parents, info.bind, q.delta, q.pos, b, in, k);
    q.Solve();
    // checks
    RVec spot = Add(q.pos[b.rHand], Mul(q.delta[b.rHand], in.spotInHand));
    M3 mesh = MulM(q.delta[b.rHand], inHand);
    float spotErr = Len(Sub(spot, g.out.spot)), barrelErr = acosf(fminf(1, Dot(mesh.c[0], g.out.fwd))) * 180 / kPi;
    float leftErr = Len(Sub(q.pos[b.lHand], g.out.leftWrist));
    float elbowR = q.pos[b.rArm].z - q.pos[b.rFore].z, elbowL = q.pos[b.lArm].z - q.pos[b.lFore].z;
    // the wrist: the bend between forearm and hand, and the hand's twist about the forearm
    Q rel = ToQ(MulM(T(q.delta[b.rFore]), q.delta[b.rHand]));
    RVec foreAxis = Sub(info.bind[b.rHand], info.bind[b.rFore]);
    Q tw = TwistAbout(rel, foreAxis);
    float twist = 2 * acosf(fminf(1, fabsf(tw.w))) * 180 / kPi;
    float bend = AngleDeg(FromQ(QMul(rel, QConj(tw))));
    {
        int f2 = q.Find("Bip01_R_Finger2");
        RVec fd = Norm(Sub(q.pos[b.rHand], q.pos[b.rFore])), hdv = Norm(Sub(q.pos[f2], q.pos[b.rHand]));
        Print("   forearm dir %.2f %.2f %.2f, hand dir %.2f %.2f %.2f, angle %.0f; elbow at %.0f %.0f %.0f, wrist %.0f %.0f %.0f", fd.x, fd.y, fd.z, hdv.x, hdv.y, hdv.z,
              acosf(fminf(1, Dot(fd, hdv))) * 180 / kPi, q.pos[b.rFore].x, q.pos[b.rFore].y, q.pos[b.rFore].z, q.pos[b.rHand].x, q.pos[b.rHand].y, q.pos[b.rHand].z);
    }
    RVec face = Mul(q.delta[hd], RVec{ 1, 0, 0 }), chestF = Mul(q.delta[sp[1]], RVec{ 1, 0, 0 });
    Print("GUN %s: face turned %.1f deg (+ = his right), down %.1f; chest turned %.1f", label, atan2f(face.y, face.x) * 180 / kPi, -asinf(face.z) * 180 / kPi, atan2f(chestF.y, chestF.x) * 180 / kPi);
    Print("GUN %s: grip off %.2f uu, barrel off %.2f deg, left hand off %.2f (out of reach %.1f / %.1f), elbows %.0f / %.0f uu below the shoulders, right wrist bend %.0f deg twist %.0f deg",
          label, spotErr, barrelErr, leftErr, g.out.rightMiss, g.out.leftMiss, elbowR, elbowL, bend, twist);
    bool ok = spotErr < 0.5f && barrelErr < 0.5f && leftErr < 1.0f && elbowR > 0 && bend < 100 && twist < 100;   // a pistol grip held at the shoulder bends the wrist a lot
    Print("GUN %s %s", label, ok ? "OK" : "FAIL");
    return ok;
}

// ------------------------------------------------------------------------------------------------ drawing
static uint16_t Half(float f) {
    uint32_t x; memcpy(&x, &f, 4);
    uint32_t s = (x >> 16) & 0x8000; int e = ((x >> 23) & 0xff) - 127 + 15; uint32_t m = (x >> 13) & 0x3ff;
    if (e <= 0) return (uint16_t)s;
    if (e >= 31) return (uint16_t)(s | 0x7c00);
    return (uint16_t)(s | (e << 10) | m);
}
static float FromHalf(uint16_t h) {
    uint32_t s = (h & 0x8000) << 16, e = (h >> 10) & 0x1f, m = h & 0x3ff;
    if (!e) return 0;
    uint32_t x = s | ((e - 15 + 127) << 23) | (m << 13); float f; memcpy(&f, &x, 4); return f;
}
static void WriteBmp(const std::string& path, int w, int h, const std::vector<unsigned char>& rgb) {
    FILE* f = fopen(path.c_str(), "wb"); if (!f) return;
    int row = (w * 3 + 3) & ~3; uint32_t size = 54 + row * h;
    unsigned char hd[54] = { 'B', 'M' };
    memcpy(hd + 2, &size, 4); uint32_t off = 54; memcpy(hd + 10, &off, 4); uint32_t hs = 40; memcpy(hd + 14, &hs, 4);
    memcpy(hd + 18, &w, 4); int hh = -h; memcpy(hd + 22, &hh, 4); uint16_t pl = 1, bpp = 24; memcpy(hd + 26, &pl, 2); memcpy(hd + 28, &bpp, 2);
    fwrite(hd, 1, 54, f);
    std::vector<unsigned char> line(row, 0);
    for (int y = 0; y < h; ++y) { for (int x = 0; x < w; ++x) { line[x * 3] = rgb[(y * w + x) * 3 + 2]; line[x * 3 + 1] = rgb[(y * w + x) * 3 + 1]; line[x * 3 + 2] = rgb[(y * w + x) * 3]; } fwrite(line.data(), 1, row, f); }
    fclose(f);
}

struct Cam { RVec at, look; float hfov; };
static void MakeView(const Cam& c, float aspect, JackView& v) {
    RVec f = Norm(Sub(c.look, c.at)), r = Norm(Cross({ 0, 0, 1 }, f)), u = Cross(f, r);
    // Unreal frame (X forward, Y right, Z up): right = up x forward
    float t = tanf(c.hfov * kPi / 360), xs = 1 / t, ys = xs * aspect, n = 5, fa = 20000, A = fa / (fa - n), B = -n * A;
    auto row = [&](float* o, RVec ax, float s) { o[0] = ax.x * s; o[1] = ax.y * s; o[2] = ax.z * s; o[3] = -Dot(ax, c.at) * s; };
    row(v.vp[0], r, xs); row(v.vp[1], u, ys); row(v.vp[3], f, 1);
    for (int i = 0; i < 4; ++i) v.vp[2][i] = v.vp[3][i] * A;
    v.vp[2][3] += B;
    memcpy(v.camPos, &c.at, 12); memcpy(v.camRight, &r, 12); memcpy(v.camUp, &u, 12); memcpy(v.camFwd, &f, 12);
}

int main(int argc, char** argv) {
    if (argc < 4) { Print("usage: jackview <model folder\\> <solver_test.bin> <out folder\\>"); return 2; }
    std::wstring folder(argv[1], argv[1] + strlen(argv[1]));
    if (!JackLoad(folder.c_str(), Print)) return 1;
    const RModelInfo& info = JackInfo();
    bool ok = SolverTest(info, argv[2]);
    ok = IkTest(info) && ok;
    Rig straight(info); ok = PostureTest(info, straight) && ok;
    Rig aim(info); ok = SupportTest(info, aim) && ok;
    GunPose gAim(info), gUp(info), gFire(info), gMag(info), gPouch(info), gPush(info);
    ok = GunTest(info, gAim, kGunClipAim, 0, "aim") && ok;
    ok = GunTest(info, gUp, kGunClipAim, 0, "aim 35 deg up", 35) && ok;
    ok = GunTest(info, gFire, kGunClipFire, 0.04f, "fire kick") && ok;
    ok = GunTest(info, gMag, kGunClipReload, 0.5f, "reload magazine out") && ok;
    ok = GunTest(info, gPouch, kGunClipReload, 0.85f, "reload at the pouch") && ok;
    ok = GunTest(info, gPush, kGunClipReload, 1.32f, "reload pushed in") && ok;
    Print("FAR MODEL: %s", JackHasFar() ? "yes" : "no");

    ID3D11Device* dev = nullptr; ID3D11DeviceContext* ctx = nullptr;
    D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &dev, nullptr, &ctx))) { Print("no WARP device"); return 1; }
    if (!JackGfx(dev)) return 1;
    const int W = 900, H = 1200, E = 512;
    // the "screen around the body": a dim room, lit from the upper left, warm light
    ID3D11Texture2D* envT; ID3D11ShaderResourceView* envS;
    D3D11_TEXTURE2D_DESC ed{}; ed.Width = ed.Height = E; ed.MipLevels = 0; ed.ArraySize = 1; ed.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; ed.SampleDesc.Count = 1;
    ed.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; ed.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    dev->CreateTexture2D(&ed, nullptr, &envT); dev->CreateShaderResourceView(envT, nullptr, &envS);
    std::vector<uint16_t> ep(E * E * 4);
    for (int y = 0; y < E; ++y) for (int x = 0; x < E; ++x) {
        float u = x / (float)E, w = y / (float)E;
        float lamp = expf(-((u - 0.2f) * (u - 0.2f) + (w - 0.15f) * (w - 0.15f)) * 18) * 1.6f;
        float base = 0.05f + 0.08f * (1 - w);
        float c[3] = { base + lamp * 1.0f, base * 1.05f + lamp * 0.8f, base * 1.2f + lamp * 0.6f };
        for (int k = 0; k < 3; ++k) ep[(y * E + x) * 4 + k] = Half(c[k]);
        ep[(y * E + x) * 4 + 3] = Half(1);
    }
    ctx->UpdateSubresource(envT, 0, nullptr, ep.data(), E * 8, 0); ctx->GenerateMips(envS);
    D3D11_TEXTURE2D_DESC td{}; td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
    ID3D11Texture2D* rt; ID3D11RenderTargetView* rtv; dev->CreateTexture2D(&td, nullptr, &rt); dev->CreateRenderTargetView(rt, nullptr, &rtv);
    td.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ID3D11Texture2D* dt; ID3D11DepthStencilView* dsv; dev->CreateTexture2D(&td, nullptr, &dt); dev->CreateDepthStencilView(dt, nullptr, &dsv);
    td.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D* st; dev->CreateTexture2D(&td, nullptr, &st);

    Rig rest(info); rest.Solve();
    Rig pose(info);   // a relaxed standing pose: arms down, elbows a little bent, weight on one leg, head turned
    pose.Turn("Bip01_L_UpperArm", { 1, 0, 0 }, 52); pose.Turn("Bip01_R_UpperArm", { 1, 0, 0 }, -52);
    pose.Turn("Bip01_L_Forearm", { 0, 0, 1 }, 25); pose.Turn("Bip01_R_Forearm", { 0, 0, 1 }, -25);
    pose.Turn("Bip01_L_Thigh", { 0, 1, 0 }, -14); pose.Turn("Bip01_L_Calf", { 0, 1, 0 }, 22);
    pose.Turn("bip01_head", { 0, 0, 1 }, 20); pose.Turn("Bip01_Spine1", { 0, 0, 1 }, -8);
    pose.Solve();
    Rig fist(info);   // a gun grip on the right hand
    // fingers curl towards the palm (it faces down in the A-pose; the right hand points along +Y): about -X
    for (const char* b : { "Bip01_R_Finger2", "Bip01_R_Finger3", "Bip01_R_Finger4" }) fist.Turn(b, { -1, 0, 0 }, 70);
    for (const char* b : { "Bip01_R_Finger21", "Bip01_R_Finger31", "Bip01_R_Finger41", "Bip01_R_Finger22", "Bip01_R_Finger32", "Bip01_R_Finger42" }) fist.Turn(b, { -1, 0, 0 }, 60);
    fist.Solve();
    struct Shot { const char* name; const Rig* rig; Cam cam; bool farModel = false; bool fog = false; const GunOut* gun = nullptr; };
    float d = 330;
    auto around = [&](float deg, float dist, RVec look, float z) { float a = deg * kPi / 180; return Cam{ { look.x + cosf(a) * dist, look.y + sinf(a) * dist, z }, look, 40 }; };
    int hd = rest.Find("bip01_head"), hr = rest.Find("Bip01_R_Hand");
    RVec head = rest.pos[hd]; head.x += 6; head.z += 3;
    RVec hand = fist.pos[hr];
    std::vector<Shot> shots = {
        { "front", &rest, around(0, d, { 0, 0, -2 }, -2) }, { "q34", &rest, around(-35, d, { 0, 0, -2 }, 6) },
        { "side", &rest, around(-90, d, { 0, 0, -2 }, -2) }, { "back", &rest, around(180, d, { 0, 0, -2 }, -2) },
        { "pose_front", &pose, around(-15, d, { 0, 0, -2 }, 8) }, { "pose_q34", &pose, around(-50, d, { 0, 0, -2 }, 10) },
        { "face", &rest, Cam{ { head.x + 55, head.y - 14, head.z + 2 }, head, 30 } },
        { "face_side", &rest, Cam{ { head.x + 18, head.y - 58, head.z + 2 }, head, 30 } },
        { "hand", &fist, Cam{ { hand.x + 35, hand.y + 18, hand.z + 25 }, hand, 35 } },
        { "far_front", &rest, around(0, d, { 0, 0, -2 }, -2), true }, { "far_q34", &pose, around(-50, d, { 0, 0, -2 }, 10), true },
        { "fog_q34", &pose, around(-50, d, { 0, 0, -2 }, 10), false, true },
        { "posture_side", &straight, around(-90, d, { 0, 0, -2 }, -2) },
        { "aim_q34", &aim, around(-40, 260, { 10, 0, 30 }, 40) }, { "aim_side", &aim, around(-90, 260, { 10, 0, 30 }, 40) },
        { "gun_aim_q34", &gAim.rig, around(-40, 230, { 10, 0, 35 }, 45), false, false, &gAim.out },
        { "gun_aim_side", &gAim.rig, around(-90, 230, { 10, 0, 35 }, 45), false, false, &gAim.out },
        { "gun_aim_front", &gAim.rig, around(15, 230, { 10, 0, 35 }, 45), false, false, &gAim.out },
        { "gun_aim_back", &gAim.rig, around(160, 230, { 10, 0, 35 }, 50), false, false, &gAim.out },
        { "gun_up_side", &gUp.rig, around(-90, 230, { 10, 0, 40 }, 45), false, false, &gUp.out },
        { "gun_fire_side", &gFire.rig, around(-90, 230, { 10, 0, 35 }, 45), false, false, &gFire.out },
        { "gun_reload_mag", &gMag.rig, around(-35, 230, { 10, 0, 30 }, 45), false, false, &gMag.out },
        { "gun_reload_pouch", &gPouch.rig, around(-35, 230, { 10, 0, 25 }, 45), false, false, &gPouch.out },
        { "gun_reload_push", &gPush.rig, around(-35, 230, { 10, 0, 30 }, 45), false, false, &gPush.out },
    };
    for (auto& s : shots) {
        JackView v; MakeView(s.cam, (float)W / H, v);
        float bg[4] = { 0.03f, 0.03f, 0.035f, 1 };
        ctx->ClearRenderTargetView(rtv, bg); ctx->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH, 1, 0);
        std::vector<float> m; s.rig->Skin(m);
        if (s.fog) { v.fogColour[0] = 0.02f; v.fogColour[1] = 0.05f; v.fogColour[2] = 0.07f; v.fogStart = 100; v.fogEnd = 700; v.fogMax = 0.9f; }
        JackDraw(ctx, v, m.data(), envS, rtv, dsv, W, H, s.farModel);
        ctx->CopyResource(st, rt);
        D3D11_MAPPED_SUBRESOURCE mp; ctx->Map(st, 0, D3D11_MAP_READ, 0, &mp);
        std::vector<unsigned char> rgb(W * H * 3);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) for (int k = 0; k < 3; ++k) {
            float c = FromHalf(((uint16_t*)((char*)mp.pData + y * mp.RowPitch))[x * 4 + k]) * 1.6f;
            c = c * (2.51f * c + 0.03f) / (c * (2.43f * c + 0.59f) + 0.14f);   // ACES-like curve, as a stand-in for the game's
            c = c <= 0.0031308f ? c * 12.92f : 1.055f * powf(c, 1 / 2.4f) - 0.055f;
            rgb[(y * W + x) * 3 + k] = (unsigned char)(fminf(fmaxf(c, 0), 1) * 255 + 0.5f);
        }
        ctx->Unmap(st, 0);
        if (s.gun) {   // a stick gun: barrel, stock, and the left hand's goal (drawn over the picture)
            auto proj = [&](RVec p, float& x, float& y) {
                float c[4]; for (int r = 0; r < 4; ++r) c[r] = v.vp[r][0] * p.x + v.vp[r][1] * p.y + v.vp[r][2] * p.z + v.vp[r][3];
                x = (c[0] / c[3] + 1) * 0.5f * W; y = (1 - c[1] / c[3]) * 0.5f * H;
            };
            auto line = [&](RVec a, RVec b, unsigned char r, unsigned char gg, unsigned char bb) {
                float x0, y0, x1, y1; proj(a, x0, y0); proj(b, x1, y1);
                int n = (int)(fmaxf(fabsf(x1 - x0), fabsf(y1 - y0))) + 1;
                for (int i = 0; i <= n; ++i) {
                    float x = x0 + (x1 - x0) * i / n, y = y0 + (y1 - y0) * i / n;
                    for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx) {
                        int px = (int)x + dx, py = (int)y + dy;
                        if (px < 0 || py < 0 || px >= W || py >= H) continue;
                        unsigned char* o = &rgb[(py * W + px) * 3]; o[0] = r; o[1] = gg; o[2] = bb;
                    }
                }
            };
            const GunOut& g = *s.gun;
            RVec top = Add(g.spot, Scale(g.up, 5));
            line(g.spot, top, 255, 140, 0);                                                    // the grip
            line(top, Add(top, Scale(g.fwd, 45)), 255, 140, 0);                                // the barrel
            line(top, Add(Sub(top, Scale(g.fwd, 24)), Scale(g.up, -3)), 200, 90, 30);           // the stock
            line(g.leftGoal, Add(g.leftGoal, { 0, 0, 0.5f }), 60, 220, 255);                    // left hand's goal
        }
        WriteBmp(std::string(argv[3]) + s.name + ".bmp", W, H, rgb);
    }
    Print("VIEW OK: %d pictures", (int)shots.size());
    return ok ? 0 : 3;
}
