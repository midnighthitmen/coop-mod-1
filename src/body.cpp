#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include "body.h"
#include "engine.h"
#include "script.h"
#include "render.h"
#include "log.h"

// Player bodies: our own model, drawn by us (render.cpp), moved by the bones of a hidden stand-in splicer that the
// game animates (ghost.cpp). This file is the game-thread side: it reads the camera and the bones every tick.

namespace {
constexpr float kToRad = 6.2831853f / 65536.0f;
template <class T> T Rd(void* obj, int off) { T v{}; if (obj && off > 0) EngineRead((uintptr_t)obj + off, &v, sizeof(T)); return v; }
void* ActorClass() { static void* c = EngineFindClass("Engine", "Actor"); return c; }
void* PCClass() { static void* c = EngineFindClass("Engine", "PlayerController"); return c; }

struct Cam { Vec3 loc; Rot3 rot; float fov = 90; bool ok = false; };
}


static int s_calcViewName = -1;
static int s_cvLoc = -1, s_cvRot = -1;
static RCamera s_cam;               // the camera of the frame the game is building now
static unsigned s_calcViews = 0;
static bool s_test = false;

// ---------- small maths: 3x3 rotation matrices stored as columns (x, y, z axes) ----------
struct M3 { RVec c[3]; };
static RVec Add(RVec a, RVec b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
static RVec Sub(RVec a, RVec b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
static RVec Mul(const M3& m, RVec v) { return { m.c[0].x * v.x + m.c[1].x * v.y + m.c[2].x * v.z, m.c[0].y * v.x + m.c[1].y * v.y + m.c[2].y * v.z, m.c[0].z * v.x + m.c[1].z * v.y + m.c[2].z * v.z }; }
static M3 MulM(const M3& a, const M3& b) { M3 r; for (int i = 0; i < 3; ++i) r.c[i] = Mul(a, b.c[i]); return r; }
static M3 T(const M3& m) {
    M3 r;
    r.c[0] = { m.c[0].x, m.c[1].x, m.c[2].x }; r.c[1] = { m.c[0].y, m.c[1].y, m.c[2].y }; r.c[2] = { m.c[0].z, m.c[1].z, m.c[2].z };
    return r;
}
static float Len(RVec v) { return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z); }
static RVec Norm(RVec v) { float l = Len(v); return l > 1e-6f ? RVec{ v.x / l, v.y / l, v.z / l } : RVec{ 1, 0, 0 }; }
static RVec Cross(RVec a, RVec b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
static M3 Ortho(RVec x, RVec y, RVec z) {   // clean rotation from the bone's axes; keeps their handedness
    M3 m; m.c[0] = Norm(x);
    RVec zz = Norm(Cross(m.c[0], y));
    float d = zz.x * z.x + zz.y * z.y + zz.z * z.z;
    if (d < 0) zz = { -zz.x, -zz.y, -zz.z };
    m.c[2] = zz;
    RVec yy = Norm(Cross(m.c[2], m.c[0]));
    float e = yy.x * y.x + yy.y * y.y + yy.z * y.z;
    if (e < 0) yy = { -yy.x, -yy.y, -yy.z };
    m.c[1] = yy;
    return m;
}
static M3 Yaw(int yaw) { float a = yaw * kToRad, c = cosf(a), s = sinf(a); M3 m; m.c[0] = { c, s, 0 }; m.c[1] = { -s, c, 0 }; m.c[2] = { 0, 0, 1 }; return m; }

// ---------- the stand-in's resting pose (per model), measured once on a hidden copy that never animates ----------
struct Rest { std::vector<std::string> names; std::vector<GhostBoneName> fnames; std::vector<RVec> pos; std::vector<M3> rot; };   // actor-local
static std::map<std::string, Rest> s_rest;            // by stand-in model name
struct Probe { void* actor = nullptr; int index = -1; DWORD at = 0; std::string mesh; };
static Probe s_probe;
static std::set<std::string> s_probeFailed;

static std::string BoneText(const GhostBoneName& n) { return EngineName(n.index) + (n.number > 0 ? std::to_string(n.number - 1) : ""); }
static std::string MeshName(void* actor) { static int off = EnginePropertyOffset(ActorClass(), "Mesh"); void* m = Rd<void*>(actor, off); return m ? EngineObjectName(m) : ""; }
static int ObjIdx(void* o) { int i = -1; EngineRead((uintptr_t)o + Engine().objIndex, &i, 4); return i; }
static RVec ActorLoc(void* a) { static int off = EnginePropertyOffset(ActorClass(), "Location"); return Rd<RVec>(a, off); }
static int ActorYaw(void* a) { static int off = EnginePropertyOffset(ActorClass(), "Rotation"); return Rd<Rot3>(a, off).yaw; }
static void SetHiddenActor(void* a, bool h) {
    ScriptParams p(ScriptFindFunction(ActorClass(), "SetHidden")); p.set<int>("NewHidden", h ? 1 : 0);
    ScriptCall(a, p.function, p.data.data());
}
static M3 CoordsRot(const float* c) { return Ortho({ c[3], c[4], c[5] }, { c[6], c[7], c[8] }, { c[9], c[10], c[11] }); }

static bool MeasureRest(void* actor, Rest& r) {
    std::vector<GhostBoneName> names; std::vector<int> parents;
    if (!GhostSkeleton(actor, names, parents)) return false;
    RVec loc = ActorLoc(actor); M3 inv = T(Yaw(ActorYaw(actor)));
    float lo = 1e9f, hi = -1e9f;
    for (auto& n : names) {
        float c[12];
        if (!GhostBoneCoords(actor, n, c)) return false;
        RVec lp = Mul(inv, Sub({ c[0], c[1], c[2] }, loc));
        r.names.push_back(BoneText(n)); r.fnames.push_back(n); r.pos.push_back(lp);
        r.rot.push_back(MulM(inv, CoordsRot(c)));
        lo = fminf(lo, lp.z); hi = fmaxf(hi, lp.z);
    }
    return hi - lo > 80;   // a real standing pose (not all bones in one spot)
}

static void ProbeTick(const std::string& wantMesh) {
    DWORD now = GetTickCount();
    if (s_probe.actor) {
        if (EngineObject(s_probe.index) != s_probe.actor) { s_probe = Probe(); return; }
        if (now - s_probe.at < 600) return;
        Rest r;
        if (MeasureRest(s_probe.actor, r)) { s_rest[s_probe.mesh] = r; Log("Body: resting pose of %s measured (%d bones)", s_probe.mesh.c_str(), (int)r.names.size()); }
        else { s_probeFailed.insert(s_probe.mesh); Log("Body: could not measure the resting pose of %s - showing the stand-in instead", s_probe.mesh.c_str()); }
        GhostDestroy(s_probe.actor);
        s_probe = Probe();
        return;
    }
    if (wantMesh.empty()) return;
    Vec3 loc; Rot3 rot;
    if (!LocalPawnTransform(loc, rot)) return;
    void* a = GhostSpawn(loc, Rot3{ 0, 0, 0 });
    if (!a) return;
    SetHiddenActor(a, true);
    s_probe.actor = a; s_probe.index = ObjIdx(a); s_probe.at = now; s_probe.mesh = MeshName(a);
    if (s_probe.mesh != wantMesh) Log("Body: rest probe got model %s (wanted %s)", s_probe.mesh.c_str(), wantMesh.c_str());
}

// ---------- our model's skeleton (from the model file) ----------
static RModelInfo s_model;
static bool s_modelTried = false;

struct Held { void* actor = nullptr; int index = -1; std::string mesh; GhostBoneName socket; int flip = 0; };   // the weapon model in a body's hand
struct Tracked {
    void* actor = nullptr; int index = -1; std::string mesh;
    Held held;
    std::vector<int> map;          // our bone -> stand-in bone (in Rest order), -1 if it has none
    bool mapped = false, hidden = false;
    std::vector<GhostBoneName> names; std::vector<int> parents;   // stick-figure test
};
static std::map<void*, Tracked> s_bodies;
static std::vector<void*> s_ghostList;
static Tracked s_testBody;

// ---------- the weapon in the hand: the game's own third-person model of it, on the stand-in's grip bone ----------
// Each player weapon -> the model we show in a hand and the spot on the stand-in's skeleton it sits on. Splicers have
// their own pistol and wrench, made for their "Pistol" and "MeleePipe" spots; the other guns use the player's model
// on the pistol spot (they all have a pistol grip). Only names from this list are ever looked up.
struct WeaponLook { const char* cls; const char* model; bool skeletal; const char* socket; const char* fallback; int flip = 0; };   // flip: 1 = half turn about the spot's Y axis, 2 = about its Z axis
static const WeaponLook kLooks[] = {
    { "Wrench",          "WP_AI_Wrench.WP_AI_Wrench",                         false, "MeleePipe", "WP_Wrench.WP_WrenchMesh" },
    { "Pistol",          "WP_AI_Pistol.WP_AI_Pistol",                         false, "Pistol",    nullptr },
    { "MachineGun",      "WP_TommyGun.TommyGunMESH",                          true,  "Pistol",    nullptr, 1 },
    { "Shotgun",         "WP_Shotgun.WP_ShotgunMesh",                         true,  "Pistol",    nullptr, 2 },
    { "GrenadeLauncher", "WP_GrenadeLauncher.WP_GrenadeLauncherMesh",         true,  "Pistol",    nullptr, 1 },
    { "ChemicalThrower", "WP_ChemicalThrower.WP_ChemicalThrowerMesh",         true,  "Pistol",    nullptr, 2 },
    { "Crossbow",        "WP_Crossbow.WP_CrossbowMesh",                       true,  "Pistol",    nullptr, 1 },
};
static const WeaponLook* LookFor(const std::string& cls) {
    for (auto& l : kLooks) if (cls == l.cls) return &l;
    return nullptr;
}

static void* FindMesh(const std::string& path, bool skeletal) {
    void* cls = EngineFindClass("Engine", skeletal ? "SkeletalMesh" : "StaticMesh");
    if (!cls) return nullptr;
    size_t dot = path.rfind('.');
    std::string name = dot == std::string::npos ? path : path.substr(dot + 1);
    for (int i = 0, n = EngineObjectCount(); i < n; ++i) {
        void* o = EngineObject(i);
        if (o && EngineObjectClass(o) == cls && EngineObjectName(o) == name && EnginePath(o) == path) return o;
    }
    // not loaded in this level: ask the game to load it
    ScriptParams p(ScriptFindFunction(EngineFindClass("Core", "Object"), "DynamicLoadObject"));
    if (!p.ok()) return nullptr;
    std::wstring w(path.begin(), path.end());
    struct FStr { const wchar_t* d; int n, m; } fs{ w.c_str(), (int)w.size() + 1, (int)w.size() + 1 };
    p.set<FStr>("ObjectName", fs); p.set<void*>("ObjectClass", cls); p.set<int>("MayFail", 1);
    ScriptCall(LocalPlayerController(), p.function, p.data.data());
    return p.get<void*>("ReturnValue");
}
static void DropHeld(Held& h) { if (h.actor && EngineObject(h.index) == h.actor) GhostDestroy(h.actor); h = Held(); }
static void UpdateHeld(Tracked& t, const std::string& want) {
    if (t.held.actor && EngineObject(t.held.index) != t.held.actor) t.held = Held();
    if (want == t.held.mesh && (t.held.actor || want.empty())) return;
    static std::set<std::string> failed;
    DropHeld(t.held);
    t.held.mesh = want;
    const WeaponLook* look = LookFor(want);
    if (!look || failed.count(want)) return;
    bool skel = look->skeletal;
    void* mesh = FindMesh(look->model, skel);
    if (!mesh && look->fallback) mesh = FindMesh(look->fallback, skel = false);
    if (!mesh) { failed.insert(want); Log("Body: no model for %s - empty hands", want.c_str()); return; }
    RVec l = ActorLoc(t.actor);
    void* a = GhostSpawn(Vec3{ l.x, l.y, l.z }, Rot3{});
    if (!a) return;
    if (skel) {
        ScriptParams lm(ScriptFindFunction(ActorClass(), "LinkMesh")); lm.set<void*>("newMesh", mesh);
        ScriptCall(a, lm.function, lm.data.data());
    } else {
        ScriptParams dt(ScriptFindFunction(ActorClass(), "SetDrawType")); dt.set<unsigned char>("NewDrawType", 8);   // DT_StaticMesh
        ScriptCall(a, dt.function, dt.data.data());
        ScriptParams sm(ScriptFindFunction(ActorClass(), "SetStaticMesh")); sm.set<void*>("NewStaticMesh", mesh);
        ScriptCall(a, sm.function, sm.data.data());
    }
    t.held.actor = a; t.held.index = ObjIdx(a); t.held.socket = { NameIndex(look->socket), 0 }; t.held.flip = look->flip;
    Log("Body: holding %s (%s)", want.c_str(), EnginePath(mesh).c_str());
}

// dev: put this weapon (already owned) in the local player's hands
void BodyDevEquip(void* pawn, const char* cls) {
    void* c = EngineFindClass("ShockGame", cls);
    if (!pawn || !c) { Log("Body: dev equip: no %s", cls); return; }
    int ownerOff = EnginePropertyOffset(ActorClass(), "Owner");
    for (int i = 0, n = EngineObjectCount(); i < n; ++i) {
        void* o = EngineObject(i);
        if (!o || !EngineIsA(o, c) || !EngineIsInstance(o) || Rd<void*>(o, ownerOff) != pawn) continue;
        ScriptParams p(ScriptFindFunction(EngineFindClass("ShockGame", "ShockPlayer"), "Equip"));
        p.set<void*>("theHoldable", o); p.set<int>("forceSwitch", 1);
        bool ok = ScriptCall(pawn, p.function, p.data.data());
        Log("Body: dev equip %s: %s", cls, ok ? "ok" : "failed");
        return;
    }
    // not owned: make one and hand it over the way the game adds a picked-up weapon
    ScriptParams sp(ScriptFindFunction(ActorClass(), "Spawn"));
    sp.set<void*>("SpawnClass", c); sp.set<void*>("SpawnOwner", pawn); sp.set<int>("bNoCollisionFail", 1);
    ScriptCall(pawn, sp.function, sp.data.data());
    void* w = sp.get<void*>("ReturnValue");
    if (!w) { Log("Body: dev equip: could not make a %s", cls); return; }
    ScriptParams add(ScriptFindFunction(EngineFindClass("ShockGame", "ShockPlayer"), "PlayerAddAvailableHoldable"));
    add.set<void*>("inHoldable", w);
    ScriptCall(pawn, add.function, add.data.data());
    ScriptParams p(ScriptFindFunction(EngineFindClass("ShockGame", "ShockPlayer"), "Equip"));
    p.set<void*>("theHoldable", w); p.set<int>("forceSwitch", 1);
    bool ok = ScriptCall(pawn, p.function, p.data.data());
    Log("Body: dev made and equipped a %s: %s", cls, ok ? "ok" : "failed");
}

// The game is about to save: none of our helper actors (stand-in bodies, the weapons in their hands, the pose probe)
// may end up in the save - loading it would bring back stray splicers and floating guns. They come back by themselves.
bool BodyOnProcessEvent(void* obj, void* func) {
    static int preSave = -1;
    if (preSave == -1) { if (!EngineReady()) return false; preSave = NameIndex("PreLevelSave"); if (preSave < 0) preSave = -2; }
    if (preSave < 0 || !func || !obj || *(int*)((char*)func + Engine().objName) != preSave) return false;
    bool ours = obj == s_probe.actor;
    for (void* a : s_ghostList) ours |= a == obj;
    for (auto& b : s_bodies) ours |= b.second.held.actor == obj;
    if (!ours) return false;
    if (obj == s_probe.actor) s_probe = Probe();
    for (auto& b : s_bodies) if (b.second.held.actor == obj) b.second.held = Held();
    GhostDestroy(obj);
    Log("Body: game is saving - a helper body/weapon removed (back in a moment)");
    return true;
}

void BodyHeldWeapon(void* pawn, char* out, int size) {
    out[0] = 0;
    static void* pawnCls = EngineFindClass("ShockGame", "ShockPawn");
    static void* weaponCls = EngineFindClass("ShockGame", "Weapon");
    static int holdOff = EnginePropertyOffset(pawnCls, "ActiveHoldable");
    static int handsOff = EnginePropertyOffset(pawnCls, "Hands");
    static void* handsCls = EngineFindClass("ShockGame", "Hands");
    static int curOff = EnginePropertyOffset(handsCls, "CurrentHoldable");
    static BoolProp weaponMode = EngineBoolProperty(handsCls, "bIsInWeaponMode");
    if (!weaponCls) return;
    // Only in weapon mode (in plasmid mode the hands show a plasmid). The game sets ActiveHoldable when the
    // equip animation is done; while switching, the weapon coming up is PendingHoldable (right after it).
    void* hands = handsOff > 0 ? Rd<void*>(pawn, handsOff) : nullptr;
    if (hands && EngineIsA(hands, handsCls) && !EngineReadBool(hands, weaponMode)) return;
    static int pendOff = EnginePropertyOffset(pawnCls, "PendingHoldable");
    void* h = holdOff > 0 ? Rd<void*>(pawn, holdOff) : nullptr;
    if (!h && pendOff > 0) h = Rd<void*>(pawn, pendOff);
    if (!h && hands && curOff > 0) h = Rd<void*>(hands, curOff);
    if (!h || !EngineIsA(h, weaponCls)) return;   // nothing -> empty hands
    for (auto& l : kLooks) {
        void* c = EngineFindClass("ShockGame", l.cls);
        if (c && EngineIsA(h, c)) { snprintf(out, size, "%s", l.cls); return; }
    }
}

void BodySetGhosts(const std::vector<BodyGhost>& ghosts) {
    s_ghostList.clear();
    for (auto& g : ghosts) s_ghostList.push_back(g.actor);
    for (auto it = s_bodies.begin(); it != s_bodies.end();) {
        bool keep = false; for (auto& g : ghosts) keep |= g.actor == it->first;
        if (!keep) DropHeld(it->second.held);
        it = keep ? std::next(it) : s_bodies.erase(it);
    }
    for (auto& g : ghosts) {
        Tracked& t = s_bodies[g.actor];
        if (!t.actor) { t.actor = g.actor; t.index = ObjIdx(g.actor); t.mesh = MeshName(g.actor); }
        UpdateHeld(t, g.weapon);
    }
    std::vector<void*> actors = s_ghostList;
    // a stand-in model we don't know the resting pose of yet -> measure it
    std::string want;
    if (s_model.ok) for (void* a : actors) { std::string m = MeshName(a); if (!m.empty() && !s_rest.count(m) && !s_probeFailed.count(m)) { want = m; break; } }
    if (want.size() || s_probe.actor) ProbeTick(want);
}

static bool ReadStick(Tracked& t, RBody& out) {
    if (t.names.empty() && !GhostSkeleton(t.actor, t.names, t.parents)) return false;
    out.parents = t.parents;
    out.bones.resize(t.names.size());
    for (size_t i = 0; i < t.names.size(); ++i) if (!GhostBoneCoords(t.actor, t.names[i], &out.bones[i].o.x)) return false;
    return true;
}

// Our bone i follows the stand-in bone it is named after: it turns by the same amount (in the world) as that bone has
// turned away from its resting pose. Positions come from our own skeleton (so our proportions stay ours), starting at
// the pelvis, which goes where the stand-in's pelvis is.
// Unreal rotation (pitch, yaw, roll in 65536ths of a turn) whose X, Y, Z axes are the given ones.
static Rot3 AxesRot(const RVec& x, const RVec& y, const RVec& z) {
    const float k = 65536.0f / 6.2831853f;
    float yaw = atan2f(x.y, x.x), pitch = atan2f(x.z, sqrtf(x.x * x.x + x.y * x.y));
    RVec sy{ -sinf(yaw), cosf(yaw), 0 };   // Y axis without roll
    float roll = atan2f(z.x * sy.x + z.y * sy.y + z.z * sy.z, y.x * sy.x + y.y * sy.y + y.z * sy.z);
    return Rot3{ (int)lrintf(pitch * k), (int)lrintf(yaw * k), (int)lrintf(roll * k) };
}
// The weapon goes where the stand-in's weapon spot is, moved by as much as our right hand is away from its right hand.
// No hand of ours (our model isn't drawn, the stand-in is shown): the weapon goes on the stand-in's own spot.
static void PlaceHeld(Tracked& t, const RVec* ourHand) {
    if (!t.held.actor || EngineObject(t.held.index) != t.held.actor || EngineObject(t.index) != t.actor) return;
    static GhostBoneName handName{ NameIndex("Bip01_R_Hand"), 0 };
    float g[12], h[12];
    if (t.held.socket.index <= 0 || !GhostBoneCoords(t.actor, t.held.socket, g, true)) return;
    Vec3 at{ g[0], g[1], g[2] };
    if (ourHand && handName.index > 0 && GhostBoneCoords(t.actor, handName, h)) at = { g[0] - h[0] + ourHand->x, g[1] - h[1] + ourHand->y, g[2] - h[2] + ourHand->z };
    RVec x{ g[3], g[4], g[5] }, y{ g[6], g[7], g[8] }, z{ g[9], g[10], g[11] };
    if (t.held.flip == 1) { x = { -x.x, -x.y, -x.z }; z = { -z.x, -z.y, -z.z }; }
    if (t.held.flip == 2) { x = { -x.x, -x.y, -x.z }; y = { -y.x, -y.y, -y.z }; }
    Rot3 r = AxesRot(x, y, z);
    static void* setLoc = ScriptFindFunction(ActorClass(), "SetLocation");
    static void* setRot = ScriptFindFunction(ActorClass(), "SetRotation");
    ScriptParams pl(setLoc); pl.set<Vec3>("NewLocation", at); ScriptCall(t.held.actor, pl.function, pl.data.data());
    ScriptParams pr(setRot); pr.set<Rot3>("NewRotation", r); ScriptCall(t.held.actor, pr.function, pr.data.data());
}

static bool Pose(Tracked& t, RBody& out) {
    if (EngineObject(t.index) != t.actor) return false;
    auto rit = s_rest.find(t.mesh);
    if (rit == s_rest.end()) return false;
    const Rest& rest = rit->second;
    int nb = (int)s_model.names.size();
    if (!t.mapped) {
        t.mapped = true;
        t.map.assign(nb, -1);
        int found = 0;
        for (int i = 0; i < nb; ++i)
            for (size_t k = 0; k < rest.names.size(); ++k)
                if (_stricmp(rest.names[k].c_str(), s_model.names[i].c_str()) == 0) { t.map[i] = (int)k; ++found; break; }
        Log("Body: %d of our %d bones follow the stand-in's", found, nb);
        if (found < nb / 2) t.map.clear();
    }
    if (t.map.empty()) return false;
    RVec loc = ActorLoc(t.actor); M3 ra = Yaw(ActorYaw(t.actor));
    std::vector<M3> delta(nb); std::vector<RVec> pos(nb); std::vector<bool> have(nb, false);
    for (int i = 0; i < nb; ++i) {
        int k = t.map[i];
        if (k < 0) continue;
        float c[12];
        if (!GhostBoneCoords(t.actor, rest.fnames[k], c)) return false;
        delta[i] = MulM(CoordsRot(c), T(MulM(ra, rest.rot[k])));
        pos[i] = { c[0], c[1], c[2] };
        have[i] = true;
    }
    out.skin.resize(nb * 12);
    for (int i = 0; i < nb; ++i) {   // parents come before children in the file
        int p = s_model.parents[i];
        if (!have[i]) delta[i] = p >= 0 ? delta[p] : M3{ { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } } };
        RVec bindW = Add(Mul(ra, s_model.bind[i]), loc);
        if (p >= 0) {
            RVec bindP = Add(Mul(ra, s_model.bind[p]), loc);
            pos[i] = Add(pos[p], Mul(delta[p], Sub(bindW, bindP)));
        } else if (!have[i]) pos[i] = bindW;
        // skin matrix: model-space vertex -> world.  v' = delta * (ra * v + loc - bindW) + pos
        M3 r = MulM(delta[i], ra);
        RVec tr = Add(Mul(delta[i], Sub(loc, bindW)), pos[i]);
        float* m = &out.skin[i * 12];
        m[0] = r.c[0].x; m[1] = r.c[1].x; m[2] = r.c[2].x; m[3] = tr.x;
        m[4] = r.c[0].y; m[5] = r.c[1].y; m[6] = r.c[2].y; m[7] = tr.y;
        m[8] = r.c[0].z; m[9] = r.c[1].z; m[10] = r.c[2].z; m[11] = tr.z;
    }
    static int ourHand = -2;
    if (ourHand == -2) { ourHand = -1; for (int i = 0; i < nb; ++i) if (_stricmp(s_model.names[i].c_str(), "Bip01_R_Hand") == 0) ourHand = i; }
    if (ourHand >= 0) PlaceHeld(t, &pos[ourHand]);
    return true;
}

// PlayerCalcView(out ViewActor, out CameraLocation, out CameraRotation): the engine asks the player controller where
// the camera is, once per frame. Afterwards the parameters hold the final camera (with view bob, shakes, cutscenes).
void BodyAfterProcessEvent(void* obj, void* func, void* parms) {
    if (s_calcViewName == -1) { if (!EngineReady()) return; s_calcViewName = NameIndex("PlayerCalcView"); if (s_calcViewName < 0) s_calcViewName = -2; }
    if (s_calcViewName < 0 || !func || !parms) return;
    if (*(int*)((char*)func + Engine().objName) != s_calcViewName) return;
    if (obj != LocalPlayerController()) return;
    if (s_cvLoc < 0) { ScriptParams p(func); s_cvLoc = p.offsetOf("CameraLocation"); s_cvRot = p.offsetOf("CameraRotation"); if (s_cvLoc < 0 || s_cvRot < 0) { s_calcViewName = -2; return; } }
    ++s_calcViews;
    RCamera c; c.ok = true;
    memcpy(&c.loc, (char*)parms + s_cvLoc, 12);
    Rot3 r; memcpy(&r, (char*)parms + s_cvRot, 12);
    c.pitch = r.pitch; c.yaw = r.yaw; c.roll = r.roll;
    // lens: the options' horizontal FOV; weapon zoom changes Controller.FovAngle away from PlayerController.DefaultFOV
    static void* settingsCls = EngineFindClass("Engine", "UserSettings");
    static int hfovOff = EnginePropertyOffset(settingsCls, "HorizontalFOV");
    static BoolProp lockProp = EngineBoolProperty(settingsCls, "bHorizontalFOVLock");
    static int fovOff = EnginePropertyOffset(EngineFindClass("Engine", "Controller"), "FovAngle");
    static int defOff = EnginePropertyOffset(PCClass(), "DefaultFOV");
    static void* settings = nullptr; static int settingsIdx = -1;
    if (!settings || EngineObject(settingsIdx) != settings) {
        settings = nullptr;
        for (int i = 0, n = EngineObjectCount(); i < n && settingsCls; ++i) {
            void* o = EngineObject(i);
            if (o && EngineIsA(o, settingsCls) && EngineIsInstance(o)) { settings = o; settingsIdx = i; break; }
        }
        if (!settings) settingsIdx = -1;
    }
    int h = settings && hfovOff > 0 ? Rd<int>(settings, hfovOff) : 90;
    c.hfov = (h >= 40 && h <= 170) ? (float)h : 90.0f;
    c.lock = settings ? EngineReadBool(settings, lockProp) : true;
    float fa = fovOff > 0 ? Rd<float>(obj, fovOff) : 0, def = defOff > 0 ? Rd<float>(obj, defOff) : 0;
    c.zoom = (fa > 1 && fa < 170 && def > 1 && def < 170) ? tanf(fa * 0.00872665f) / tanf(def * 0.00872665f) : 1.0f;
    s_cam = c;
    if (!s_modelTried) { s_modelTried = true; s_model = RenderModelInfo(); }
    std::vector<RBody> bodies;
    for (void* a : s_ghostList) {
        Tracked& t = s_bodies[a];
        if (!t.actor) { t.actor = a; t.index = ObjIdx(a); t.mesh = MeshName(a); }
        RBody b;
        bool ok = s_model.ok && Pose(t, b);
        if (ok != t.hidden && EngineObject(t.index) == a) { SetHiddenActor(a, ok); t.hidden = ok; }   // our body replaces the stand-in
        if (ok) bodies.push_back(std::move(b));
        else PlaceHeld(t, nullptr);
    }
    if (s_test) {
        void* g = GhostDevTestActor();
        if (g != s_testBody.actor) { s_testBody = Tracked(); s_testBody.actor = g; }
        RBody b;
        if (g && ReadStick(s_testBody, b)) bodies.push_back(std::move(b));
    }
    RenderSetFrame(c, bodies);
}

void BodyTick() {}

bool BodyCamera(RCamera& out) { out = s_cam; return s_cam.ok; }

void BodyDevTest() { s_test = !s_test; Log("Body: stick-figure test %s (camera updates so far: %u)", s_test ? "ON" : "OFF", s_calcViews); }

void BodyDevCamProbe() {
    Cam c; c.ok = s_cam.ok; c.loc = { s_cam.loc.x, s_cam.loc.y, s_cam.loc.z }; c.rot = { s_cam.pitch, s_cam.yaw, s_cam.roll }; c.fov = s_cam.hfov * s_cam.zoom;
    if (!c.ok) { Log("Body: camera probe - no camera (PlayerCalcView not seen)"); return; }
    float p = (int16_t)c.rot.pitch * kToRad, y = c.rot.yaw * kToRad;
    Vec3 f{ cosf(p) * cosf(y), cosf(p) * sinf(y), sinf(p) };
    void* pc = LocalPlayerController();
    ScriptParams t(ScriptFindFunction(ActorClass(), "Trace"));
    Vec3 end{ c.loc.x + f.x * 20000, c.loc.y + f.y * 20000, c.loc.z + f.z * 20000 };
    t.set<Vec3>("TraceEnd", end); t.set<Vec3>("TraceStart", c.loc);
    ScriptCall(pc, t.function, t.data.data());
    Vec3 h = t.get<Vec3>("HitLocation");
    float dx = h.x - c.loc.x, dy = h.y - c.loc.y, dz = h.z - c.loc.z;
    Log("Body: (%u camera updates) camera at (%.2f, %.2f, %.2f) pitch %d yaw %d roll %d fov %.2f; wall straight ahead %.2f units away (hit %s)",
        s_calcViews, c.loc.x, c.loc.y, c.loc.z, (int16_t)c.rot.pitch, c.rot.yaw, (int16_t)c.rot.roll, c.fov, dx * f.x + dy * f.y + dz * f.z,
        t.get<void*>("ReturnValue") ? "yes" : "no");
}
