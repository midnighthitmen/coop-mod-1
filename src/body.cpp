#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include "body.h"
#include "protocol.h"
#include "engine.h"
#include "script.h"
#include "render.h"
#include "rigmath.h"
#include "gunanim.h"
#include "log.h"

// Player bodies: our own model, drawn by us (render.cpp), moved by the bones of a hidden stand-in splicer that the
// game animates (ghost.cpp). This file is the game-thread side: it reads the camera and the bones every tick.

namespace {
constexpr float kToRad = 6.2831853f / 65536.0f;
constexpr float kDeg = 3.14159265f / 180.0f;   // degrees -> radians (kToRad is for the game's own angle units)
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

// ---------- small maths (rigmath.h): 3x3 rotations stored as columns (x, y, z axes), quaternions ----------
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
struct Rest { std::vector<std::string> names; std::vector<GhostBoneName> fnames; std::vector<int> parents; std::vector<RVec> pos; std::vector<M3> rot; float feet = 0; };   // actor-local; feet = lowest bone (below 0)
static std::map<std::string, Rest> s_rest;            // by stand-in model name
struct Probe { void* actor = nullptr; int index = -1; DWORD at = 0; std::string mesh; };
static Probe s_probe;
static std::set<std::string> s_probeFailed;

static std::string BoneText(const GhostBoneName& n) { return EngineName(n.index) + (n.number > 0 ? std::to_string(n.number - 1) : ""); }
static std::string MeshName(void* actor) { static int off = EnginePropertyOffset(ActorClass(), "Mesh"); void* m = Rd<void*>(actor, off); return m ? EngineObjectName(m) : ""; }
static int ObjIdx(void* o) { int i = -1; EngineRead((uintptr_t)o + Engine().objIndex, &i, 4); return i; }
static RVec ActorLoc(void* a) { static int off = EnginePropertyOffset(ActorClass(), "Location"); return Rd<RVec>(a, off); }
static int ActorYaw(void* a) { static int off = EnginePropertyOffset(ActorClass(), "Rotation"); return Rd<Rot3>(a, off).yaw; }
// The game only updates a model's bones while it draws it, so a stand-in that drives our body is not hidden but
// shrunk to 5 % inside our body: still drawn (bones keep moving), too small to see. Bone turns don't change with
// size; positions are scaled back up by StandInCoords.
static float kTiny = 0.05f;
static float kSole = 1.5f;   // the sole of the foot is a little below the toe bone   // dev: !upperanim tiny N
static const float kOurSole = -85.0f;   // our model's soles (tools/jack2/stage8.py: actor centre 85 units above them)
static bool s_devFeet = true;           // dev: !upperanim feet 0 = no pelvis scaling / foot IK
// Posture (docs/art/04_rigging_animation.md 7.6.3): splicers stoop; Jack stands straighter. Degrees of back tilt
// per spine bone (3 bones), the neck keeping its own direction so the arms still aim where the stand-in's do, and
// a small head lift when nothing is aimed.            dev: !upperanim posture N, !upperanim headup N
static float s_posture = 2.0f, s_headUp = 3.0f;
static float s_maxLean = 10.0f;   // the chest never leans further forward than this (splicers stoop, worst when aiming)
static float s_curl = 50.0f;   // left-hand fingers closing round the gun (degrees per joint)
// The left hand on two-handed guns: where it holds the front of the gun, from the right wrist, in units along the
// barrel / up / to his left.   dev: !upperanim support 0|1, !upperanim grip F U L
static bool s_devSupport = true;
static float s_grip[3] = { 14.0f, 5.0f, 3.0f };
static float s_gripPistol[3] = { -2.0f, -4.0f, 5.0f };   // the pistol: under and beside the right hand (dev: grippistol F U L)
// Jack's own long-gun animations (src/gunanim.h): on / off, and where the left hand holds each gun (from the grip:
// along the barrel, up, to the left).   dev: !upperanim gunanim 0|1, !upperanim gungrip F U L (the gun in hand),
// !upperanim gunclip aim|fire|reload (play it now), !upperanim gunloop 0|1 (repeat the played clip)
static bool s_devGunAnim = true;
struct LongGrip { const char* cls; float g[3]; };
static LongGrip s_longGrip[] = {
    { "MachineGun", { 22, 0, 0 } }, { "Shotgun", { 24, -1, 0 } }, { "GrenadeLauncher", { 22, -1, 0 } },
    { "ChemicalThrower", { 22, 0, 0 } }, { "Crossbow", { 22, -1, 0 } },
};
static LongGrip* LongGun(const std::string& cls) { for (auto& l : s_longGrip) if (cls == l.cls) return &l; return nullptr; }
static int s_devGunClip = -1; static bool s_devGunLoop = false; static DWORD s_devGunClipAt = 0; static float s_devGunHold = -1;   // gunhold T: hold the clip at T s
static std::string s_lastLongGun;
static float s_devFog = 1.0f;           // dev: !upperanim fog N (strength; 0 = no fog on our model)
static void SetTiny(void* a, bool tiny) {
    static void* fn = ScriptFindFunction(EngineFindClass("Engine", "Actor"), "SetDrawScale");
    ScriptParams p(fn); p.set<float>("NewScale", tiny ? kTiny : 1.0f);
    ScriptCall(a, fn, p.data.data());
}
static float DrawScaleOf(void* a) { static int off = EnginePropertyOffset(EngineFindClass("Engine", "Actor"), "DrawScale"); float d = 1; if (off > 0) EngineRead((uintptr_t)a + off, &d, 4); return d > 0.001f ? d : 1.0f; }
static RVec ActorLoc(void* a);
// A stand-in's bone (or weapon spot), with its position as if the stand-in were full size.
static bool StandInCoords(void* a, const GhostBoneName& n, float c[12], bool socket = false) {
    if (!GhostBoneCoords(a, n, c, socket)) return false;
    float s = DrawScaleOf(a);
    if (s != 1.0f) { RVec l = ActorLoc(a); c[0] = l.x + (c[0] - l.x) / s; c[1] = l.y + (c[1] - l.y) / s; c[2] = l.z + (c[2] - l.z) / s; }
    return true;
}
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
    r.feet = lo;
    r.parents = parents;
    return hi - lo > 80;   // a real standing pose (not all bones in one spot)
}

// Numbers only: the stand-in's resting skeleton (actor-local, facing +X), so tools/jack2/rest_compare.py can check
// our bones' rest directions against it. coop\standin_rest.txt, one block per stand-in model, rewritten each session.
static void WriteRestLog(const std::string& mesh, const Rest& r) {
    static bool first = true;
    wchar_t path[MAX_PATH]; swprintf_s(path, L"%sstandin_rest.txt", ModFolder());
    FILE* f = _wfopen(path, first ? L"w" : L"a");
    first = false;
    if (!f) return;
    fprintf(f, "model %s %d feet %.3f\n", mesh.c_str(), (int)r.names.size(), r.feet);
    for (size_t i = 0; i < r.names.size(); ++i) {
        const M3& m = r.rot[i]; int p = i < r.parents.size() ? r.parents[i] : -1;
        fprintf(f, "%s %s %.3f %.3f %.3f  %.5f %.5f %.5f  %.5f %.5f %.5f  %.5f %.5f %.5f\n", r.names[i].c_str(),
                p >= 0 && p < (int)r.names.size() ? r.names[p].c_str() : "-", r.pos[i].x, r.pos[i].y, r.pos[i].z,
                m.c[0].x, m.c[0].y, m.c[0].z, m.c[1].x, m.c[1].y, m.c[1].z, m.c[2].x, m.c[2].y, m.c[2].z);
    }
    fclose(f);
}

static void ProbeTick(const std::string& wantMesh) {
    DWORD now = GetTickCount();
    if (s_probe.actor) {
        if (EngineObject(s_probe.index) != s_probe.actor) { s_probe = Probe(); return; }
        if (now - s_probe.at < 600) return;
        Rest r;
        if (MeasureRest(s_probe.actor, r)) { s_rest[s_probe.mesh] = r; Log("Body: resting pose of %s measured (%d bones)", s_probe.mesh.c_str(), (int)r.names.size()); WriteRestLog(s_probe.mesh, r); }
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

struct Held { void* actor = nullptr; int index = -1; std::string mesh; GhostBoneName socket; int flip = 0; int barrel = 0, top = 0; };   // barrel/top: the weapon's own axes (gunanim.h), 0 = not found yet   // the weapon model in a body's hand
// The upper body: a second hidden stand-in that stands still and plays the aiming / firing / reloading animations.
struct Upper {
    void* actor = nullptr; int index = -1; std::string mesh;
    std::string kind;                 // "gun", "melee" or "" (nothing out)
    DWORD oneShotEnd = 0;             // a shot / swing / reload / cast is playing until then
    bool reloadPlayed = false, seen = false;
    uint8_t shots = 0, casts = 0;
    int pitch = 0;
    float weight = 0;                 // 0 = arms follow the walking stand-in, 1 = this one
    DWORD lastMs = 0, born = 0;
    int gen = -1;
    bool hidden = false, held = false;
    int handle = -1, topHandle = -1;
    DWORD topEnd = 0;
    DWORD fireMs = 0, reloadMs = 0, castEnd = 0, aimMs = 0;   // our long-gun clips: when the last shot / reload started
};
struct Tracked {
    void* actor = nullptr; int index = -1; std::string mesh;
    Held held;
    Upper upper;
    std::vector<int> map;          // our bone -> stand-in bone (in Rest order), -1 if it has none
    bool mapped = false, hidden = false;
    float pitchS = 0, pitchV = 0, supportW = 0, gunW = 0;   // smoothed look angle (and its speed); left-hand grip weight; our gun clips' weight
    DWORD poseMs = 0;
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
static bool TwoHanded(const std::string& cls) { return cls != "Wrench" && !cls.empty(); }   // the pistol too: left hand cupped under
static const WeaponLook kLooks[] = {
    { "Wrench",          "WP_AI_Wrench.WP_AI_Wrench",                         false, "MeleePipe", "WP_Wrench.WP_WrenchMesh" },
    { "Pistol",          "WP_AI_Pistol.WP_AI_Pistol",                         false, "Pistol",    nullptr },
    { "MachineGun",      "WP_TommyGun.TommyGunMESH",                          true,  "Pistol",    nullptr, 2 },
    { "Shotgun",         "WP_Shotgun.WP_ShotgunMesh",                         true,  "Pistol",    nullptr, 2 },
    { "GrenadeLauncher", "WP_GrenadeLauncher.WP_GrenadeLauncherMesh",         true,  "Pistol",    nullptr, 2 },
    { "ChemicalThrower", "WP_ChemicalThrower.WP_ChemicalThrowerMesh",         true,  "Pistol",    nullptr, 2 },
    { "Crossbow",        "WP_Crossbow.WP_CrossbowMesh",                       true,  "Pistol",    nullptr, 2 },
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


// The game is about to save: none of our helper actors (stand-in bodies, the weapons in their hands, the pose probe)
// may end up in the save - loading it would bring back stray splicers and floating guns. They come back by themselves.
bool BodyOnProcessEvent(void* obj, void* func) {
    static int preSave = -1;
    if (preSave == -1) { if (!EngineReady()) return false; preSave = NameIndex("PreLevelSave"); if (preSave < 0) preSave = -2; }
    if (preSave < 0 || !func || !obj || *(int*)((char*)func + Engine().objName) != preSave) return false;
    bool ours = obj == s_probe.actor;
    for (void* a : s_ghostList) ours |= a == obj;
    for (auto& b : s_bodies) ours |= b.second.held.actor == obj || b.second.upper.actor == obj;
    if (!ours) return false;
    for (auto& b : s_bodies) if (b.second.upper.actor == obj) { b.second.upper.actor = nullptr; b.second.upper.index = -1; b.second.upper.kind = "?"; }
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


// ---------- the upper body's animations ----------
// Splicer animations every splicer model here has: PI_ = pistol, ME_ = melee, GR_ = grenade throwing.
// The first one a model can play is used. "!upperanim slot NAME" (dev) tries another one first.
static const char* kGunIdle[]    = { "PI_aimposes", "PI_fidget_A_Agg", "PI_Threaten_A_agg" };   // PI_aimposes: held at 0 s = aiming straight ahead
static const char* kGunFire[]    = { "PI_Fire", "PI_Fire_B", "PI_fire_C" };
static const char* kGunReload[]  = { "PI_Reload_A" };
static const char* kMeleeIdle[]  = { "ME_Fidget_A_agg", "ME_fidget_SingleFrame_idle" };
static const char* kMeleeSwing[] = { "ME_attackMelee_A", "ME_attackMelee_B", "ME_attackMelee_F", "ME_attackMelee_K" };
static const char* kCast[]       = { "GR_AttackThrowShort_A", "GR_AttackThrowMid_A" };
static std::string s_devAnim[5];   // idle, fire, reload, swing, cast
static int s_devGen = 0;
static float s_devPauseAt = -1;   // dev: hold the idle animation at this time
static bool s_devShowUpper = false;   // dev: show the upper-body stand-in beside the body
static bool s_devBoneLog = false;
static int s_devFireChannel = 1;
static bool s_devRetiny = false;
static int s_devFlip = -1;   // dev: !upperanim flip N (-1 = the table's)
void BodyDevUpperAnim(const char* arg) {
    char slot[16] = {}, name[64] = {};
    if (sscanf(arg, "%15s %63s", slot, name) < 1) return;
    const char* slots[] = { "idle", "fire", "reload", "swing", "cast" };
    for (int i = 0; i < 5; ++i) if (!strcmp(slot, slots[i])) s_devAnim[i] = name;
    if (!strcmp(slot, "pause")) s_devPauseAt = (float)atof(name);
    if (!strcmp(slot, "show")) s_devShowUpper = atoi(name) != 0;
    if (!strcmp(slot, "log")) s_devBoneLog = atoi(name) != 0;
    if (!strcmp(slot, "firechannel")) s_devFireChannel = atoi(name);
    if (!strcmp(slot, "flip")) s_devFlip = atoi(name);
    if (!strcmp(slot, "tiny")) { kTiny = (float)atof(name); s_devRetiny = true; }
    if (!strcmp(slot, "feet")) s_devFeet = atoi(name) != 0;
    if (!strcmp(slot, "posture")) s_posture = (float)atof(name);
    if (!strcmp(slot, "headup")) s_headUp = (float)atof(name);
    if (!strcmp(slot, "maxlean")) s_maxLean = (float)atof(name);
    if (!strcmp(slot, "curl")) s_curl = (float)atof(name);
    if (!strcmp(slot, "support")) s_devSupport = atoi(name) != 0;
    if (!strcmp(slot, "fog")) s_devFog = (float)atof(name);
    if (!strcmp(slot, "far")) RenderDevFar(atoi(name));
    if (!strcmp(slot, "gunanim")) s_devGunAnim = atoi(name) != 0;
    if (!strcmp(slot, "gunloop")) s_devGunLoop = atoi(name) != 0;
    if (!strcmp(slot, "gunhold")) s_devGunHold = (float)atof(name);
    if (!strcmp(slot, "gunclip")) { s_devGunClip = !strcmp(name, "fire") ? kGunClipFire : !strcmp(name, "reload") ? kGunClipReload : -1; s_devGunClipAt = GetTickCount(); }
    if (!strcmp(slot, "gungrip")) {
        float f, up, l; LongGrip* g = LongGun(s_lastLongGun);
        if (g && sscanf(arg, "%*s %f %f %f", &f, &up, &l) == 3) { g->g[0] = f; g->g[1] = up; g->g[2] = l; }
        if (g) Log("Body: dev %s left-hand grip %.1f along, %.1f up, %.1f left", g->cls, g->g[0], g->g[1], g->g[2]);
    }
    if (!strcmp(slot, "grippistol")) {
        float f, up, l;
        if (sscanf(arg, "%*s %f %f %f", &f, &up, &l) == 3) { s_gripPistol[0] = f; s_gripPistol[1] = up; s_gripPistol[2] = l; }
        Log("Body: dev pistol left-hand grip %.1f along, %.1f up, %.1f left", s_gripPistol[0], s_gripPistol[1], s_gripPistol[2]);
    }
    if (!strcmp(slot, "grip")) {
        float f, up, l;
        if (sscanf(arg, "%*s %f %f %f", &f, &up, &l) == 3) { s_grip[0] = f; s_grip[1] = up; s_grip[2] = l; }
        Log("Body: dev left-hand grip %.1f along, %.1f up, %.1f left", s_grip[0], s_grip[1], s_grip[2]);
    }
    ++s_devGen;
    Log("Body: dev upper anim %s = '%s'", slot, name);
}
template <size_t N> static int PickAnim(void* a, const char* const (&list)[N], int devSlot, bool random = false) {
    if (!s_devAnim[devSlot].empty()) { int i = NameIndex(s_devAnim[devSlot].c_str()); if (GhostAnimValid(a, i)) return i; }
    int ok[N]; int n = 0;
    for (size_t k = 0; k < N; ++k) { int i = NameIndex(list[k]); if (GhostAnimValid(a, i)) ok[n++] = i; }
    if (!n) return -1;
    return random ? ok[GetTickCount() % n] : ok[0];
}
static void SetActorPlace(void* a, Vec3 at, Rot3 r);
static void DropUpper(Upper& u) { if (u.actor && EngineObject(u.index) == u.actor) GhostDestroy(u.actor); u = Upper(); }

static void UpdateUpper(Tracked& t, const BodyGhost& g) {
    Upper& u = t.upper;
    DWORD now = GetTickCount();
    float dt = u.lastMs ? (now - u.lastMs) / 1000.0f : 0; u.lastMs = now;
    if (dt > 0.25f) dt = 0.25f;
    if (u.actor && EngineObject(u.index) != u.actor) { u.actor = nullptr; u.index = -1; u.kind = "?"; }
    bool fired = u.seen && g.shots != u.shots, cast = u.seen && g.casts != u.casts;
    u.shots = g.shots; u.casts = g.casts; u.seen = true; u.pitch = g.pitch;
    std::string kind = g.weapon.empty() ? "" : g.weapon == "Wrench" ? "melee" : "gun";
    bool busy = u.oneShotEnd && now < u.oneShotEnd;
    bool need = !kind.empty() || cast || busy;
    float target = need ? 1.0f : 0.0f;
    u.weight += (target - u.weight) * (dt * 8 > 1 ? 1 : dt * 8);
    if (!u.actor) {   // made together with the body and kept (making one shows it for a moment)
        RVec l = ActorLoc(t.actor);
        u.actor = GhostSpawn(Vec3{ l.x, l.y, l.z }, Rot3{ 0, ActorYaw(t.actor), 0 });
        if (!u.actor) return;
        u.index = ObjIdx(u.actor); u.mesh = MeshName(u.actor); u.kind = "?"; u.oneShotEnd = 0;
        u.born = now; u.hidden = true;
        SetTiny(u.actor, true);
    }
        {
        RVec l = ActorLoc(t.actor); int yaw = ActorYaw(t.actor);
        if (s_devShowUpper) { float a = yaw * kToRad; l.x += -sinf(a) * 120; l.y += cosf(a) * 120; }
        SetActorPlace(u.actor, Vec3{ l.x, l.y, l.z }, Rot3{ 0, yaw, 0 });
        static bool shown = false;
        if (shown != s_devShowUpper) { SetTiny(u.actor, !s_devShowUpper); shown = s_devShowUpper; }
    }
    auto playOnce = [&](int anim, int channel) {   // channel 1 = on top of the aim (shots)
        if (anim < 0) { Log("Body: upper body - no animation for this action"); return; }
        int h = GhostPlayAnimIdx(u.actor, anim, false, channel ? 0.03f : 0.1f, channel);
        if (s_devBoneLog) Log("Body: upper body plays %s on channel %d -> %d", EngineName(anim).c_str(), channel, h);
        float len = GhostAnimLength(u.actor, anim);
        DWORD end = now + (DWORD)((len > 0.1f ? len : 0.3f) * 1000) - 40;
        if (channel) { u.topHandle = h; u.topEnd = end; } else { u.handle = h; u.oneShotEnd = end; }
    };
    bool restartIdle = kind != u.kind || u.gen != s_devGen;
    if (kind != u.kind) u.aimMs = now;
    u.kind = kind; u.gen = s_devGen;
    bool longGun = kind == "gun" && s_devGunAnim && LongGun(g.weapon);
    if (cast) { playOnce(PickAnim(u.actor, kCast, 4), 0); u.castEnd = u.oneShotEnd; }
    else if (fired && longGun) u.fireMs = now ? now : 1;
    else if (g.reloading && longGun && !u.reloadPlayed && !busy) { u.reloadMs = now ? now : 1; u.reloadPlayed = true; }
    else if (fired && kind == "gun") playOnce(PickAnim(u.actor, kGunFire, 1), s_devFireChannel);
    else if (fired && kind == "melee") playOnce(PickAnim(u.actor, kMeleeSwing, 3, true), 0);
    else if (g.reloading && kind == "gun" && !u.reloadPlayed && !busy) { playOnce(PickAnim(u.actor, kGunReload, 2), 0); u.reloadPlayed = true; }
    else if ((u.oneShotEnd && now >= u.oneShotEnd) || restartIdle) {
        u.oneShotEnd = 0;
        int idle = kind == "gun" ? PickAnim(u.actor, kGunIdle, 0) : kind == "melee" ? PickAnim(u.actor, kMeleeIdle, 0) : -1;
        u.handle = idle >= 0 ? GhostPlayAnimIdx(u.actor, idle, true, 0.15f) : -1;
        float hold = s_devPauseAt >= 0 ? s_devPauseAt : (idle >= 0 && EngineName(idle) == "PI_aimposes") ? 0.0f : -1;
        u.held = hold >= 0;
        if (u.held && u.handle >= 0) GhostHoldAnim(u.actor, u.handle, hold);
    }
    if (u.topHandle >= 0 && now >= u.topEnd) { GhostStopAnim(u.actor, u.topHandle); u.topHandle = -1; }
    if (!g.reloading) u.reloadPlayed = false;
    static DWORD lastLog = 0;
    if (s_devBoneLog && now - lastLog > 400) {
        lastLog = now;
        static GhostBoneName hand{ NameIndex("Bip01_R_Hand"), 0 };
        float a[12] = {}, b[12] = {};
        StandInCoords(u.actor, hand, a); StandInCoords(t.actor, hand, b);
        static int lrtOff = EnginePropertyOffset(ActorClass(), "LastRenderTime");
        RVec la = ActorLoc(u.actor), lb = ActorLoc(t.actor);
        Log("Body: dev bones: upper hand %.1f %.1f %.1f (rel z %.1f, drawn %.2f, hidden %d) | main hand rel z %.1f (drawn %.2f)", a[0] - la.x, a[1] - la.y, a[2] - la.z, a[2] - la.z,
            Rd<float>(u.actor, lrtOff), (int)u.hidden, b[2] - lb.z, Rd<float>(t.actor, lrtOff));
    }
}

void BodySetGhosts(const std::vector<BodyGhost>& ghosts) {
    s_ghostList.clear();
    for (auto& g : ghosts) s_ghostList.push_back(g.actor);
    for (auto it = s_bodies.begin(); it != s_bodies.end();) {
        bool keep = false; for (auto& g : ghosts) keep |= g.actor == it->first;
        if (!keep) { DropHeld(it->second.held); DropUpper(it->second.upper); }
        it = keep ? std::next(it) : s_bodies.erase(it);
    }
    for (auto& g : ghosts) {
        Tracked& t = s_bodies[g.actor];
        if (!t.actor) { t.actor = g.actor; t.index = ObjIdx(g.actor); t.mesh = MeshName(g.actor); }
        UpdateHeld(t, g.weapon);
        if (s_model.ok) UpdateUpper(t, g);
    }
    std::vector<void*> actors = s_ghostList;
    // a stand-in model we don't know the resting pose of yet -> measure it
    std::string want;
    for (void* a : actors) { std::string m = MeshName(a); if (!m.empty() && !s_rest.count(m) && !s_probeFailed.count(m)) { want = m; break; } }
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
static void SetActorPlace(void* a, Vec3 at, Rot3 r) {
    static void* setLoc = ScriptFindFunction(ActorClass(), "SetLocation");
    static void* setRot = ScriptFindFunction(ActorClass(), "SetRotation");
    ScriptParams pl(setLoc); pl.set<Vec3>("NewLocation", at); ScriptCall(a, pl.function, pl.data.data());
    ScriptParams pr(setRot); pr.set<Rot3>("NewRotation", r); ScriptCall(a, pr.function, pr.data.data());
}
// Put the weapon at a place with the given axes (turned half round first for the models that face the other way).
static void PlaceHeldAt(Tracked& t, RVec at, RVec x, RVec y, RVec z) {
    if (!t.held.actor || EngineObject(t.held.index) != t.held.actor) return;
    int flip = s_devFlip >= 0 ? s_devFlip : t.held.flip;
    if (flip == 1) { x = { -x.x, -x.y, -x.z }; z = { -z.x, -z.y, -z.z }; }
    if (flip == 2) { x = { -x.x, -x.y, -x.z }; y = { -y.x, -y.y, -y.z }; }
    SetActorPlace(t.held.actor, Vec3{ at.x, at.y, at.z }, AxesRot(x, y, z));
}
// Our model isn't drawn (the stand-in is shown): the weapon goes on the stand-in's own weapon spot.
static void PlaceHeldOnStandIn(Tracked& t) {
    float g[12];
    if (!t.held.actor || EngineObject(t.index) != t.actor || t.held.socket.index <= 0 || !GhostBoneCoords(t.actor, t.held.socket, g, true)) return;
    PlaceHeldAt(t, { g[0], g[1], g[2] }, { g[3], g[4], g[5] }, { g[6], g[7], g[8] }, { g[9], g[10], g[11] });
}

// ---------- rotations: quaternion blend ----------
static M3 Blend(const M3& a, const M3& b, float w) {   // a -> b
    if (w <= 0) return a;
    if (w >= 1) return b;
    Q p = ToQ(a), q = ToQ(b);
    float d = p.w * q.w + p.x * q.x + p.y * q.y + p.z * q.z;
    if (d < 0) { q = { -q.w, -q.x, -q.y, -q.z }; }
    return FromQ({ p.w + (q.w - p.w) * w, p.x + (q.x - p.x) * w, p.y + (q.y - p.y) * w, p.z + (q.z - p.z) * w });
}
// Which of our bones the upper-body animation drives (Spine1 and everything above it), and how much of the
// look-up/down angle each one takes: with a weapon the arms aim with the full angle (spine 30 %, 60 %, then 100 %
// from the neck on); without one only the neck and head turn.
struct BoneShares { bool ready = false; std::vector<bool> upper; std::vector<float> aim, look; int hand = -1, pelvis = -1, thigh[2] = { -1, -1 }, calf[2] = { -1, -1 }, foot[2] = { -1, -1 };
                    int spine[3] = { -1, -1, -1 }, neck = -1, head = -1, lArm = -1, lFore = -1, lHand = -1, rArm = -1, rFore = -1, clav[2] = { -1, -1 };
                    std::vector<int> lThumb, rThumb; std::vector<bool> gunUpright; };
static BoneShares s_shares;
static void MakeShares() {
    if (s_shares.ready) return;
    s_shares.ready = true;
    int n = (int)s_model.names.size();
    auto find = [&](const char* nm) { for (int i = 0; i < n; ++i) if (_stricmp(s_model.names[i].c_str(), nm) == 0) return i; return -1; };
    int sp1 = find("Bip01_Spine1"), sp2 = find("Bip01_Spine2"), neck = find("bip01_neck"), head = find("bip01_head");
    s_shares.hand = find("Bip01_R_Hand");
    s_shares.pelvis = find("Bip01_Pelvis");
    s_shares.spine[0] = find("Bip01_Spine"); s_shares.spine[1] = sp1; s_shares.spine[2] = sp2;
    s_shares.neck = neck; s_shares.head = head;
    s_shares.clav[0] = find("Bip01_L_Clavicle"); s_shares.clav[1] = find("Bip01_R_Clavicle");
    s_shares.lThumb = { find("Bip01_L_Finger0") }; s_shares.rThumb = { find("Bip01_R_Finger0") };
    s_shares.rArm = find("Bip01_R_UpperArm"); s_shares.rFore = find("Bip01_R_Forearm");
    s_shares.lArm = find("Bip01_L_UpperArm"); s_shares.lFore = find("Bip01_L_Forearm"); s_shares.lHand = find("Bip01_L_Hand");
    const char* sides[2] = { "L", "R" };
    for (int k = 0; k < 2; ++k) {
        char b[32];
        snprintf(b, 32, "Bip01_%s_Thigh", sides[k]); s_shares.thigh[k] = find(b);
        snprintf(b, 32, "Bip01_%s_Calf", sides[k]); s_shares.calf[k] = find(b);
        snprintf(b, 32, "Bip01_%s_Foot", sides[k]); s_shares.foot[k] = find(b);
    }
    s_shares.gunUpright.assign(n, false);
    for (int b : { sp1, sp2, neck, head, s_shares.clav[0], s_shares.clav[1] }) if (b >= 0) s_shares.gunUpright[b] = true;
    s_shares.upper.assign(n, false); s_shares.aim.assign(n, 0); s_shares.look.assign(n, 0);
    for (int i = 0; i < n; ++i) {
        for (int b = i; b >= 0; b = s_model.parents[b]) {
            if (b == sp1 && sp1 >= 0) s_shares.upper[i] = true;
            if (s_shares.aim[i] == 0) {
                if (b == head || b == neck) s_shares.aim[i] = 1.0f;
                else if (b == sp2) s_shares.aim[i] = 0.6f;
                else if (b == sp1) s_shares.aim[i] = 0.3f;
            }
            if (s_shares.look[i] == 0) { if (b == head) s_shares.look[i] = 0.7f; else if (b == neck) s_shares.look[i] = 0.3f; }
        }
    }
}

// The bone's world rotation change from rest on a stand-in (see Pose).
static bool BoneDelta(void* actor, const Rest& rest, int k, const M3& ra, M3& d, float c[12]) {
    if (!StandInCoords(actor, rest.fnames[k], c)) return false;
    d = MulM(CoordsRot(c), T(MulM(ra, rest.rot[k])));
    return true;
}

static void* LocalPawnObject();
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
    MakeShares();
    RVec loc = ActorLoc(t.actor); M3 ra = Yaw(ActorYaw(t.actor));
    // the upper-body stand-in (aiming / firing / reloading), when there is one with the same model
    Upper& u = t.upper;
    bool useUpper = u.weight > 0.001f && u.actor && u.hidden && EngineObject(u.index) == u.actor && u.mesh == t.mesh;
    M3 rau = useUpper ? Yaw(ActorYaw(u.actor)) : ra;
    float pitch = (float)(int16_t)u.pitch * kToRad;
    if (pitch > 1.3f) pitch = 1.3f;
    if (pitch < -1.3f) pitch = -1.3f;
    // the look angle comes over the network in steps: a critically damped spring (half-life 60 ms) smooths it
    DWORD nowMs = GetTickCount();
    float dt = t.poseMs ? (nowMs - t.poseMs) / 1000.0f : 1.0f; t.poseMs = nowMs;
    if (dt > 0.25f) { t.pitchS = pitch; t.pitchV = 0; }
    else if (dt > 0) {
        const float y = 1.386f / 0.06f; float j0 = t.pitchS - pitch, j1 = t.pitchV + j0 * y, e = expf(-y * dt);
        t.pitchS = e * (j0 + j1 * dt) + pitch; t.pitchV = e * (t.pitchV - j1 * y * dt);
    }
    pitch = t.pitchS;
    std::vector<M3> delta(nb); std::vector<RVec> pos(nb); std::vector<bool> have(nb, false);
    for (int i = 0; i < nb; ++i) {
        int k = t.map[i];
        if (k < 0) continue;
        float c[12];
        if (!BoneDelta(t.actor, rest, k, ra, delta[i], c)) return false;
        pos[i] = { c[0], c[1], c[2] };
        have[i] = true;
    }
    if (s_devBoneLog) {
        static DWORD lf = 0;
        if (GetTickCount() - lf > 500) {
            lf = GetTickCount(); RVec l = ActorLoc(t.actor); float lo = 1e9f; int li = -1;
            for (int i = 0; i < nb; ++i) if (have[i] && pos[i].z - l.z < lo) { lo = pos[i].z - l.z; li = i; }
            static int ch = EnginePropertyOffset(ActorClass(), "CollisionHeight");
            void* me = LocalPawnObject();
            Log("Body: dev Jack: lowest mapped bone %d at %.1f below centre; stand-in collision half-height %.1f; my half-height %.1f", li, -lo, Rd<float>(t.actor, ch), me ? Rd<float>(me, ch) : -1.0f);
        }
    }
    // long guns: our own clips (1c, 2b); the chest, neck, head and shoulders stand upright instead of the splicer's
    LongGrip* lg = LongGun(t.held.mesh);
    GunKey gk{};
    {
        bool casting = u.castEnd && nowMs < u.castEnd;
        bool want = s_devGunAnim && useUpper && u.kind == "gun" && lg && t.held.actor && !casting;
        float rate = dt < 0.25f ? dt * 8 : 1;
        t.gunW += ((want ? 1.0f : 0.0f) - t.gunW) * (rate > 1 ? 1 : rate);
        if (!lg || !t.held.actor || (!want && t.gunW < 0.01f)) t.gunW = 0;
    }
    bool longGun = t.gunW > 0.001f;
    float gunUp = t.gunW * u.weight;
    // 1. turns: the stand-in's (blended with the upper-body stand-in, tipped by the look angle); a bone it lacks
    //    follows its parent; the computed bones (twist, half-angle) come at the end
    const M3 I = Ident();
    std::vector<RVec> standPos = pos;   // where the stand-in's own bones are (its feet, for the IK)
    std::vector<RVec> bindW(nb);
    for (int i = 0; i < nb; ++i) {   // parents come before children in the file
        int p = s_model.parents[i];
        bindW[i] = Add(Mul(ra, s_model.bind[i]), loc);
        if (have[i]) {
            if (useUpper && s_shares.upper[i]) { M3 du; float c[12]; if (BoneDelta(u.actor, rest, t.map[i], rau, du, c)) delta[i] = Blend(delta[i], du, u.weight); }
            if (gunUp > 0 && s_shares.gunUpright[i]) delta[i] = Blend(delta[i], I, gunUp);
            float share = u.weight * s_shares.aim[i] + (1 - u.weight) * s_shares.look[i];
            if (share > 0 && pitch != 0) delta[i] = MulM(PitchRot(ra.c[0], pitch * share), delta[i]);
        } else delta[i] = p >= 0 ? delta[p] : I;
    }
    // 1b. posture: each spine bone tips back a little in its own (rest) frame and its children follow; the neck keeps
    //     its direction (so the shoulders, arms and the look stay as aimed), the head lifts a little when not aiming
    // how far the chest leans forward (spine bone -> neck, in the body's forward / up plane): straighten what is over
    // the limit, spread over the 3 spine bones (at most 15 deg each)
    float postureDeg = s_posture, leanDeg = 0;
    int sp0 = s_shares.spine[0], nk = s_shares.neck;
    if (sp0 >= 0 && nk >= 0) {
        RVec v = Mul(delta[s_shares.spine[2] >= 0 ? s_shares.spine[2] : sp0], Mul(ra, Sub(s_model.bind[nk], s_model.bind[sp0])));
        leanDeg = atan2f(Dot(v, ra.c[0]), v.z) / kDeg;
        float need = (leanDeg - s_maxLean) / 3;
        if (need > postureDeg) postureDeg = need > 15 ? 15 : need;
    }
    if (postureDeg != 0 || s_headUp != 0)
        RigPosture(s_model.parents, delta, s_shares.spine, s_shares.clav, s_shares.head, PitchRot(ra.c[0], postureDeg * kDeg),
                   PitchRot(ra.c[0], s_headUp * kDeg * (1 - u.weight)));
    // 1c. Jack's own long-gun clips (gunanim.h) instead of the splicer's pistol moves: the chest turn and head here,
    //     the arms after the legs. Not while a plasmid is cast (the splicer's throw shows that).
    if (longGun) {
        s_lastLongGun = t.held.mesh;
        gk = GunSample(kGunClipAim, (nowMs - u.aimMs) / 1000.0f);
        if (s_devGunClip >= 0) {   // dev: a clip played on demand (looped with a short pause, if asked)
            float td = (nowMs - s_devGunClipAt) / 1000.0f, len = GunClipLength(s_devGunClip);
            if (s_devGunLoop) td = fmodf(td, len + 0.8f);
            if (s_devGunHold >= 0) td = s_devGunHold;
            if (td <= len) gk = GunAddKeys(gk, GunSample(s_devGunClip, td), 1);
            else if (!s_devGunLoop) s_devGunClip = -1;
        }
        if (u.reloadMs) { float tr = (nowMs - u.reloadMs) / 1000.0f; if (tr <= GunClipLength(kGunClipReload)) gk = GunAddKeys(gk, GunSample(kGunClipReload, tr), 1); else u.reloadMs = 0; }
        if (u.fireMs) { float tf = (nowMs - u.fireMs) / 1000.0f; if (tf <= GunClipLength(kGunClipFire)) gk = GunAddKeys(gk, GunSample(kGunClipFire, tf), 1); else u.fireMs = 0; }
        int sp[2] = { s_shares.spine[1], s_shares.spine[2] };
        GunTorso(s_model.parents, delta, sp, s_shares.neck, s_shares.head, gk, ra, t.gunW * u.weight);
    }
    // 2. the pelvis goes where the stand-in's is, its height above the floor scaled to our legs (the splicer's are
    //    longer); then the feet are put back on the stand-in's footprints by bending our knees (two-bone IK)
    int pel = s_shares.pelvis;
    if (pel < 0 || !have[pel]) { for (int i = 0; i < nb; ++i) if (s_model.parents[i] < 0) pos[i] = have[i] ? pos[i] : bindW[i]; }
    float soleW = loc.z + rest.feet - kSole;   // the stand-in's soles (rest positions are actor-local)
    auto aboveTheirSole = [&](int k) { return rest.pos[k].z - (rest.feet - kSole); };
    if (s_devFeet && pel >= 0 && have[pel]) {
        float theirs = aboveTheirSole(t.map[pel]), ours = s_model.bind[pel].z - kOurSole;
        if (theirs > 10 && ours > 10) pos[pel].z = soleW + (pos[pel].z - soleW) * ours / theirs;
    }
    RigPositions(s_model.parents, bindW, delta, pos);
    if (s_devFeet) {
        for (int sd = 0; sd < 2; ++sd) {
            int th = s_shares.thigh[sd], ca = s_shares.calf[sd], fo = s_shares.foot[sd];
            if (th < 0 || ca < 0 || fo < 0 || !have[fo] || !have[th] || !have[ca]) continue;
            RVec target = standPos[fo];
            target.z += (s_model.bind[fo].z - kOurSole) - aboveTheirSole(t.map[fo]);
            RigTwoBone(pos[th], pos[ca], pos[fo], target, Mul(delta[th], ra.c[0]), delta[th], delta[ca]);
        }
        RigPositions(s_model.parents, bindW, delta, pos);
    }
    // 2b. long guns: both arms onto the gun where our clip puts it. How the weapon sits in the hand comes from the
    //     upper-body stand-in (its hand and weapon spot); which of the weapon's axes is the barrel is found once, while
    //     that stand-in aims it straight ahead.
    if (longGun && s_shares.hand >= 0 && t.map[s_shares.hand] >= 0 && s_shares.neck >= 0 && t.held.socket.index > 0) {
        int kh2 = t.map[s_shares.hand];
        float h[12], g[12];
        if (StandInCoords(u.actor, rest.fnames[kh2], h) && StandInCoords(u.actor, t.held.socket, g, true)) {
            M3 H = CoordsRot(h), mesh = CoordsRot(g);
            int flip = s_devFlip >= 0 ? s_devFlip : t.held.flip;
            if (flip == 1) { mesh.c[0] = Scale(mesh.c[0], -1); mesh.c[2] = Scale(mesh.c[2], -1); }
            if (flip == 2) { mesh.c[0] = Scale(mesh.c[0], -1); mesh.c[1] = Scale(mesh.c[1], -1); }
            bool oneShot = u.oneShotEnd && nowMs < u.oneShotEnd;
            if (!t.held.barrel && u.weight > 0.95f && !oneShot) {
                GunSnapAxes(mesh, rau.c[0], { 0, 0, 1 }, t.held.barrel, t.held.top);
                RVec bv = GunAxis(mesh, t.held.barrel);
                Log("Body: %s: its barrel is axis %d, its top axis %d (barrel %.0f deg off the stand-in's aim)", t.held.mesh.c_str(), t.held.barrel, t.held.top,
                    acosf(fminf(1, Dot(bv, rau.c[0]))) / kDeg);
            }
            if (t.held.barrel) {
                GunIn in; in.body = ra; in.pitch = pitch; in.pivot = pos[s_shares.neck]; in.pivotBind = s_model.bind[s_shares.neck];
                in.handS = H; in.meshS = mesh; in.spotInHand = Mul(T(H), RVec{ g[0] - h[0], g[1] - h[1], g[2] - h[2] });
                in.handRestW = MulM(ra, rest.rot[kh2]); in.barrel = t.held.barrel; in.top = t.held.top;
                for (int k = 0; k < 3; ++k) in.grip[k] = lg->g[k];
                in.curl = s_curl; in.w = t.gunW * u.weight;
                GunBones gb; gb.rArm = s_shares.rArm; gb.rFore = s_shares.rFore; gb.rHand = s_shares.hand;
                gb.lArm = s_shares.lArm; gb.lFore = s_shares.lFore; gb.lHand = s_shares.lHand; gb.lThumb = s_shares.lThumb; gb.rThumb = s_shares.rThumb;
                GunOut go = GunArms(s_model.parents, bindW, delta, pos, gb, in, gk);
                static DWORD lastLog = 0;
                if (s_devBoneLog && nowMs - lastLog > 1000) {
                    lastLog = nowMs;
                    auto local = [&](RVec p) { return Mul(T(ra), Sub(p, loc)); };
                    RVec sp = local(go.spot), lw = local(go.leftWrist);
                    Log("Body: dev own %s clip: weight %.2f, grip at %.0f %.0f %.0f, left wrist at %.0f %.0f %.0f, out of reach right %.1f left %.1f, fire %d reload %d, lean %.0f deg",
                        t.held.mesh.c_str(), in.w, sp.x, sp.y, sp.z, lw.x, lw.y, lw.z, go.rightMiss, go.leftMiss, (int)(u.fireMs != 0), (int)(u.reloadMs != 0), leanDeg);
                }
            }
        }
    }
    // 3. the weapon keeps the place it has in the hand of the stand-in whose arm we follow: in the hand's own frame
    int hi = s_shares.hand, kh = hi >= 0 ? t.map[hi] : -1;
    bool placed = false; RVec gx{}, gy{}, gz{};   // the weapon's axes as placed (after the model's own half turn)
    if (t.held.actor && kh >= 0 && t.held.socket.index > 0) {
        void* src = useUpper && u.weight > 0.5f ? u.actor : t.actor;
        float h[12], g[12];
        if (StandInCoords(src, rest.fnames[kh], h) && StandInCoords(src, t.held.socket, g, true)) {
            M3 H = CoordsRot(h), G = CoordsRot(g), HT = T(H);
            M3 S = MulM(HT, G);
            RVec o = Mul(HT, RVec{ g[0] - h[0], g[1] - h[1], g[2] - h[2] });
            M3 F = MulM(delta[hi], MulM(ra, rest.rot[kh]));   // our hand, turned like the stand-in's
            M3 W = MulM(F, S);
            PlaceHeldAt(t, Add(pos[hi], Mul(F, o)), W.c[0], W.c[1], W.c[2]);
            placed = true; gx = W.c[0]; gy = W.c[1]; gz = W.c[2];
            static DWORD lastLog = 0;
            if (s_devBoneLog && GetTickCount() - lastLog > 1000) {
                lastLog = GetTickCount();
                RVec wl = ActorLoc(t.held.actor);
                Log("Body: dev weapon %s: offset in hand %.1f %.1f %.1f, placed %.1f from our hand, actor at %.1f from it (src %s)", t.held.mesh.c_str(), o.x, o.y, o.z,
                    Len(Mul(F, o)), Len(Sub(wl, pos[hi])), src == t.actor ? "body" : "upper");
            }
        }
    }
    // 4. the left hand on the front of a two-handed gun while it is aimed or fired (not while reloading or casting,
    //    the left hand does those): two-bone IK on our left arm, the elbow bending the way it does now
    {
        bool busy = u.oneShotEnd && GetTickCount() < u.oneShotEnd;
        bool want = s_devSupport && placed && useUpper && u.kind == "gun" && !busy && TwoHanded(t.held.mesh) && !longGun;
        if (longGun) t.supportW = 0;   // our own clips hold long guns (2b)
        float rate = dt < 0.25f ? dt * 8 : 1;
        t.supportW += ((want ? 1.0f : 0.0f) - t.supportW) * (rate > 1 ? 1 : rate);
        int ua = s_shares.lArm, fa = s_shares.lFore, ha = s_shares.lHand;
        float w = t.supportW * u.weight;
        if (w > 0.01f && ua >= 0 && fa >= 0 && ha >= 0 && hi >= 0) {
            // the barrel = the weapon axis closest to where he aims; up = the closest of the others to world up
            M3 aim = PitchRot(ra.c[0], pitch);
            RVec fwdAim = Mul(aim, ra.c[0]), upAim = Mul(aim, RVec{ 0, 0, 1 });
            RVec ax[3] = { gx, gy, gz }; int bf = 0; float df = 0;
            for (int k = 0; k < 3; ++k) { float d = Dot(ax[k], fwdAim); if (fabsf(d) > fabsf(df)) { df = d; bf = k; } }
            RVec fwd = df < 0 ? Scale(ax[bf], -1) : ax[bf];
            int bu = -1; float du = 0;
            for (int k = 0; k < 3; ++k) { if (k == bf) continue; float d = Dot(ax[k], upAim); if (bu < 0 || fabsf(d) > fabsf(du)) { du = d; bu = k; } }
            RVec up = du < 0 ? Scale(ax[bu], -1) : ax[bu];
            RVec left = Cross(fwd, up);
            const float* gp = t.held.mesh == "Pistol" ? s_gripPistol : s_grip;
            RVec goal = Add(pos[hi], Add(Scale(fwd, gp[0]), Add(Scale(up, gp[1]), Scale(left, gp[2]))));
            RVec target = Add(pos[ha], Scale(Sub(goal, pos[ha]), w));
            M3 dU = delta[ua], dF = delta[fa];
            float miss = RigTwoBone(pos[ua], pos[fa], pos[ha], target, Scale(ra.c[2], -1), dU, dF);
            RigTurnBelow(s_model.parents, delta, ha, MulM(dF, T(delta[fa])));   // the hand keeps its angle to the forearm
            delta[ua] = dU; delta[fa] = dF;
            // the fingers close round the gun (about the actor's forward axis in the rest frame: towards the palm)
            RigCurl(s_model.parents, delta, ha, s_shares.lThumb, ra.c[0], s_curl * kDeg * w);
            RigPositions(s_model.parents, bindW, delta, pos);
            static DWORD lastLog = 0;
            if (s_devBoneLog && GetTickCount() - lastLog > 1000) {
                lastLog = GetTickCount();
                // in the body's frame (x forward, y right, z up, from the actor centre)
                RigPositions(s_model.parents, bindW, delta, pos);
                auto local = [&](RVec p) { return Mul(T(ra), Sub(p, loc)); };
                RVec g = local(goal), r = local(pos[hi]), l = local(pos[ha]), f = Mul(T(ra), fwd);
                Log("Body: dev left hand on %s: weight %.2f, out of reach by %.1f, barrel axis %d up axis %d; right wrist %.0f %.0f %.0f, goal %.0f %.0f %.0f, left wrist %.0f %.0f %.0f, barrel dir %.2f %.2f %.2f, lean %.0f deg straightened %.1f/bone",
                    t.held.mesh.c_str(), w, miss, bf, bu, r.x, r.y, r.z, g.x, g.y, g.z, l.x, l.y, l.z, f.x, f.y, f.z, leanDeg, postureDeg);
            }
        }
    }
    RigVirtual(s_model.rules, bindW, delta, pos);
    // 5. skin matrices: model-space vertex -> world.  v' = delta * (ra * v + loc - bindW) + pos
    out.skin.resize(nb * 12);
    for (int i = 0; i < nb; ++i) {
        M3 r = MulM(delta[i], ra);
        RVec tr = Add(Mul(delta[i], Sub(loc, bindW[i])), pos[i]);
        float* m = &out.skin[i * 12];
        m[0] = r.c[0].x; m[1] = r.c[1].x; m[2] = r.c[2].x; m[3] = tr.x;
        m[4] = r.c[0].y; m[5] = r.c[1].y; m[6] = r.c[2].y; m[7] = tr.y;
        m[8] = r.c[0].z; m[9] = r.c[1].z; m[10] = r.c[2].z; m[11] = tr.z;
    }
    return true;
}

// The game's distance fog where this player is (ZoneInfo / PhysicsVolume: DistanceFogColor, -Start, -End): the head's
// volume when it has fog of its own, else the zone. Numbers only; logged when they change.
static void ReadFog(RCamera& c) {
    c.fogMax = 0;
    if (s_devFog <= 0) return;
    void* pawn = LocalPawnObject();
    if (!pawn) return;
    static void* zoneCls = EngineFindClass("Engine", "ZoneInfo");
    static void* volCls = EngineFindClass("Engine", "PhysicsVolume");
    static int regionOff = EnginePropertyOffset(ActorClass(), "Region");
    static int headOff = EnginePropertyOffset(EngineFindClass("Engine", "Pawn"), "HeadVolume");
    static BoolProp zOn = EngineBoolProperty(zoneCls, "bDistanceFog"), vOn = EngineBoolProperty(volCls, "bDistanceFog");
    static int zCol = EnginePropertyOffset(zoneCls, "DistanceFogColor"), zStart = EnginePropertyOffset(zoneCls, "DistanceFogStart"),
               zEnd = EnginePropertyOffset(zoneCls, "DistanceFogEnd"), zMax = EnginePropertyOffset(zoneCls, "MaxFogContribution");
    static int vCol = EnginePropertyOffset(volCls, "DistanceFogColor"), vStart = EnginePropertyOffset(volCls, "DistanceFogStart"),
               vEnd = EnginePropertyOffset(volCls, "DistanceFogEnd");
    void* obj = nullptr; int col = -1, st = -1, en = -1; float mx = 1; const char* from = "";
    void* vol = headOff > 0 ? Rd<void*>(pawn, headOff) : nullptr;
    if (vol && volCls && EngineIsA(vol, volCls) && vCol > 0 && vStart > 0 && vEnd > 0 && EngineReadBool(vol, vOn)) { obj = vol; col = vCol; st = vStart; en = vEnd; from = "volume"; }
    else {
        void* zone = regionOff > 0 ? Rd<void*>(pawn, regionOff) : nullptr;   // PointRegion.Zone is its first member
        if (zone && zoneCls && EngineIsA(zone, zoneCls) && zCol > 0 && zStart > 0 && zEnd > 0 && EngineReadBool(zone, zOn)) {
            obj = zone; col = zCol; st = zStart; en = zEnd; from = "zone";
            if (zMax > 0) { float m = Rd<float>(zone, zMax); mx = m > 0.001f && m <= 1 ? m : 1; }
        }
    }
    static std::string last;
    if (!obj) { if (last != "none") { last = "none"; Log("Body: fog here: none"); } return; }
    uint8_t bgra[4]; EngineRead((uintptr_t)obj + col, bgra, 4);
    float a = Rd<float>(obj, st), b = Rd<float>(obj, en);
    if (!(b > a + 1) || !(a >= 0) || b > 1e7f) return;
    auto lin = [](uint8_t v) { return powf(v / 255.0f, 2.2f); };
    c.fogColour[0] = lin(bgra[2]); c.fogColour[1] = lin(bgra[1]); c.fogColour[2] = lin(bgra[0]);
    c.fogStart = a; c.fogEnd = b; c.fogMax = mx * (s_devFog > 1 ? 1 : s_devFog);
    char k[160]; snprintf(k, sizeof(k), "%s colour %d %d %d, from %.0f to %.0f units, up to %.2f", from, bgra[2], bgra[1], bgra[0], a, b, mx);
    if (last != k) { last = k; Log("Body: fog here: %s", k); }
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
    ReadFog(c);
    s_cam = c;
    if (!s_modelTried) { s_modelTried = true; s_model = RenderModelInfo(); }
    std::vector<RBody> bodies;
    for (void* a : s_ghostList) {
        Tracked& t = s_bodies[a];
        if (!t.actor) { t.actor = a; t.index = ObjIdx(a); t.mesh = MeshName(a); }
        RBody b;
        bool ok = s_model.ok && Pose(t, b);
        if (s_devRetiny && t.hidden) { SetTiny(a, true); s_devRetiny = false; }
        if (ok != t.hidden && EngineObject(t.index) == a) { SetTiny(a, ok); t.hidden = ok; }
        if (s_devBoneLog) {
            static DWORD lf = 0;
            if (GetTickCount() - lf > 500) {
                lf = GetTickCount(); float c[12]; RVec l = ActorLoc(a); float lo = 1e9f; std::string nm;
                if (t.names.empty()) GhostSkeleton(a, t.names, t.parents);
                for (auto& n : t.names) if (StandInCoords(a, n, c) && c[2] - l.z < lo) { lo = c[2] - l.z; nm = BoneText(n); }
                Log("Body: dev feet: lowest bone %s at %.1f below the stand-in's centre (scale %.2f)", nm.c_str(), -lo, DrawScaleOf(a));
            }
        }   // our body replaces the stand-in
        if (ok) bodies.push_back(std::move(b));
        else PlaceHeldOnStandIn(t);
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

void BodyDevAnimList() { if (!s_ghostList.empty()) GhostDevAnimList(s_ghostList[0]); else Log("Body: dev - no stand-in to list"); }

// ---------- dev: fire / reload the local weapon, and trace which game functions run on it ----------
static void* LocalPawnObject() {
    void* pc = LocalPlayerController();
    static int pawnOff = EnginePropertyOffset(EngineFindClass("Engine", "Controller"), "Pawn");
    return pc && pawnOff > 0 ? Rd<void*>(pc, pawnOff) : nullptr;
}
static bool s_peTrace = false;
static std::set<std::string> s_peSeen;
void BodyDevTrace(bool on) { s_peTrace = on; s_peSeen.clear(); Log("Body: dev trace %s", on ? "on" : "off"); }
static void* LocalHeldObject(void* pawn) {
    static void* pawnCls = EngineFindClass("ShockGame", "ShockPawn");
    static int holdOff = EnginePropertyOffset(pawnCls, "ActiveHoldable"), pendOff = EnginePropertyOffset(pawnCls, "PendingHoldable");
    void* h = Rd<void*>(pawn, holdOff); if (!h) h = Rd<void*>(pawn, pendOff);
    return h;
}
void BodyDevTraceEvent(void* obj, void* func) {
    if (!s_peTrace || !obj || !func) return;
    void* pawn = LocalPawnObject();
    if (!pawn) return;
    static int handsOff = EnginePropertyOffset(EngineFindClass("ShockGame", "ShockPawn"), "Hands");
    void* hands = Rd<void*>(pawn, handsOff), *held = LocalHeldObject(pawn);
    const char* who = obj == pawn ? "player" : obj == hands ? "hands" : obj == held ? "weapon" : nullptr;
    if (!who) return;
    std::string k = std::string(who) + "." + EngineObjectName(func);
    if (s_peSeen.insert(k).second) Log("Body: trace %s", k.c_str());
    static void* gsn = ScriptFindFunction(EngineFindClass("Core", "Object"), "GetStateName");
    static int roundsOff = EnginePropertyOffset(EngineFindClass("ShockGame", "Weapon"), "RoundsRemaining");
    auto stateOf = [&](void* o) -> std::string { if (!o) return "-"; ScriptParams p(gsn); ScriptCall(o, gsn, p.data.data()); return EngineName(p.get<int>("ReturnValue")); };
    std::string now = "hands " + stateOf(hands) + ", weapon " + (held ? EngineObjectName(held) : "-") + " " + stateOf(held) + " rounds " + std::to_string(held ? Rd<int>(held, roundsOff) : -1);
    static std::string last;
    if (now != last) { last = now; Log("Body: trace state: %s", now.c_str()); }
}

// This player's actions, from the first-person hands' state: a shot = the clip losing a round (machine gun: every
// round), or entering a firing state with a weapon that has no clip (wrench); a cast = entering AbilityFiring;
// reloading while the hands are in a reloading state.
void BodyLocalActions(void* pawn, uint8_t& shots, uint8_t& casts, uint8_t& action) {
    static uint8_t s_shots = 0, s_casts = 0;
    static std::string lastState; static void* lastWeapon = nullptr; static int lastRounds = -1;
    shots = s_shots; casts = s_casts; action = 0;
    static void* pawnCls = EngineFindClass("ShockGame", "ShockPawn");
    static int handsOff = EnginePropertyOffset(pawnCls, "Hands");
    static void* gsn = ScriptFindFunction(EngineFindClass("Core", "Object"), "GetStateName");
    static int roundsOff = EnginePropertyOffset(EngineFindClass("ShockGame", "Weapon"), "RoundsRemaining");
    static void* weaponCls = EngineFindClass("ShockGame", "Weapon");
    void* hands = handsOff > 0 ? Rd<void*>(pawn, handsOff) : nullptr;
    if (!hands || !gsn) return;
    ScriptParams p(gsn);
    if (!ScriptCall(hands, gsn, p.data.data())) return;
    std::string st = EngineName(p.get<int>("ReturnValue"));
    void* w = LocalHeldObject(pawn);
    if (w && !EngineIsA(w, weaponCls)) w = nullptr;
    int rounds = w ? Rd<int>(w, roundsOff) : -1;
    bool firing = st == "WeaponFiring" || st == "WeaponZoomedFiring";
    bool wasFiring = lastState == "WeaponFiring" || lastState == "WeaponZoomedFiring";
    bool reloading = st == "WeaponReloading" || st == "ProceduralWeaponReloading";
    if (w && w == lastWeapon && rounds >= 0 && lastRounds >= 0 && rounds < lastRounds && !reloading) s_shots += (uint8_t)(lastRounds - rounds);
    else if (firing && !wasFiring && rounds < 0) ++s_shots;   // no clip (wrench)
    if (st == "AbilityFiring" && lastState != "AbilityFiring") ++s_casts;
    lastState = st; lastWeapon = w; lastRounds = rounds;
    shots = s_shots; casts = s_casts; action = reloading ? ACTION_RELOADING : 0;
}

// How far to raise a stand-in so its feet stand on the floor: a player's centre is half its height above the floor,
// but the splicer's model hangs its feet lower than that below its own centre.
float BodyStandInLift(void* standIn, void* myPawn) {
    if (!standIn || !myPawn) return 0;
    auto it = s_rest.find(MeshName(standIn));
    if (it == s_rest.end() || it->second.feet >= 0) return 0;
    static int ch = EnginePropertyOffset(ActorClass(), "CollisionHeight");
    float lift = -it->second.feet - Rd<float>(myPawn, ch) + kSole;
    return lift > 0 && lift < 60 ? lift : 0;
}
