#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "ghost.h"
#include "engine.h"
#include "script.h"
#include "log.h"

// The stand-in body: one of BioShock 1's own splicer models, shown on a plain model actor that has no AI.
// SkeletalDecoration: a plain actor with a skeletal model that animates by itself (the "AttachmentModel" classes
// only animate when attached to another character).
static std::string s_classPkg = "Engine";
static std::string s_class = "SkeletalDecoration";
void GhostDevSetClass(const char* pkg, const char* cls) { s_classPkg = pkg; s_class = cls; Log("Dev: ghost class now %s.%s", pkg, cls); }
// Male splicer models in order of preference; each level only has some of them loaded.
static const char* kGhostMeshes[] = { "Agg_BreadWinner_Mesh", "Agg_Toasty_Mesh", "Agg_Waders_Mesh", "Agg_Pigskin_Mesh",
                                      "Agg_Doctor_Mesh", "Agg_Ducky_Mesh", "CorpseMale" };
constexpr unsigned char DT_Mesh = 2;

static void* ActorClass() { static void* c = EngineFindClass("Engine", "Actor"); return c; }
static int Off(const char* prop) { return EnginePropertyOffset(ActorClass(), prop); }

static void* FindObjectByName(const char* className, const char* name) {
    for (int i = 0, n = EngineObjectCount(); i < n; ++i) {
        void* o = EngineObject(i);
        if (o && EngineObjectName(o) == name && EngineObjectName(EngineObjectClass(o)) == className) return o;
    }
    return nullptr;
}

bool LocalPawnTransform(Vec3& loc, Rot3& rot) {
    void* pc = LocalPlayerController();
    static int pawnOff = EnginePropertyOffset(EngineFindClass("Engine", "Controller"), "Pawn");
    if (!pc || pawnOff < 0) return false;
    uintptr_t pawn = 0;
    EngineRead((uintptr_t)pc + pawnOff, &pawn, 4);
    if (!pawn) return false;
    static int locOff = Off("Location"), rotOff = Off("Rotation");
    return EngineRead(pawn + locOff, &loc, sizeof(loc)) && EngineRead(pawn + rotOff, &rot, sizeof(rot));
}

static bool CallOn(void* obj, const char* fnName, ScriptParams& p) {
    if (!p.ok()) { Log("Ghost: function %s not found", fnName); return false; }
    return ScriptCall(obj, p.function, p.data.data());
}

void* GhostSpawn(const Vec3& loc, const Rot3& rot) {
    void* pc = LocalPlayerController();
    void* cls = EngineFindClass(s_classPkg.c_str(), s_class.c_str());
    void* mesh = nullptr;
    for (const char* m : kGhostMeshes) if ((mesh = FindObjectByName("SkeletalMesh", m)) != nullptr) break;
    if (!pc || !cls) { Log("Ghost: can't spawn (player %p, class %p)", pc, cls); return nullptr; }
    ScriptParams sp(ScriptFindFunction(ActorClass(), "Spawn"));
    sp.set<void*>("SpawnClass", cls);
    sp.set<Vec3>("SpawnLocation", loc);
    sp.set<Rot3>("SpawnRotation", rot);
    sp.set<int>("bNoCollisionFail", 1);
    if (!CallOn(pc, "Spawn", sp)) return nullptr;
    void* ghost = sp.get<void*>("ReturnValue");
    if (!ghost) {
        Log("Ghost: Spawn returned nothing (parms %d bytes: class@%d owner@%d tag@%d loc@%d rot@%d nocoll@%d label@%d ret@%d)",
            (int)sp.data.size(), sp.offsetOf("SpawnClass"), sp.offsetOf("SpawnOwner"), sp.offsetOf("SpawnTag"), sp.offsetOf("SpawnLocation"),
            sp.offsetOf("SpawnRotation"), sp.offsetOf("bNoCollisionFail"), sp.offsetOf("SpawnLabel"), sp.offsetOf("ReturnValue"));
        uintptr_t func = 0; uint32_t flags = 0; uint16_t inative = 0;
        EngineRead((uintptr_t)sp.function + 0xC0, &func, 4); EngineRead((uintptr_t)sp.function + 0xB0, &flags, 4);
        EngineRead((uintptr_t)sp.function + 0xB4, &inative, 2);
        Log("Ghost: Spawn native at exe+0x%X, flags 0x%X, native index %u", (unsigned)(func - (uintptr_t)GetModuleHandleW(nullptr)), flags, inative);
        // dev comparison: can other simple classes spawn here?
        const char* tries[][2] = { { "ShockGame", "NonPhysicalReactiveActor" }, { "Engine", "Emitter" }, { "Engine", "Marker" } };
        for (auto& t : tries) {
            ScriptParams s2(sp.function);
            s2.set<void*>("SpawnClass", EngineFindClass(t[0], t[1]));
            s2.set<Vec3>("SpawnLocation", loc);
            s2.set<int>("bNoCollisionFail", 1);
            CallOn(pc, "Spawn", s2);
            Log("Ghost: comparison spawn %s.%s -> %s", t[0], t[1], s2.get<void*>("ReturnValue") ? "OK" : "nothing");
        }
        return nullptr;
    }
    if (mesh) {
        ScriptParams lm(ScriptFindFunction(ActorClass(), "LinkMesh"));
        lm.set<void*>("newMesh", mesh);
        CallOn(ghost, "LinkMesh", lm);
    } else Log("Ghost: none of the stand-in models is loaded in this level");
    ScriptParams dt(ScriptFindFunction(ActorClass(), "SetDrawType"));
    dt.set<unsigned char>("NewDrawType", DT_Mesh);
    CallOn(ghost, "SetDrawType", dt);
    return ghost;
}

void GhostMove(void* ghost, const Vec3& loc, const Rot3& rot) {
    if (!ghost) return;
    ScriptParams sl(ScriptFindFunction(ActorClass(), "SetLocation"));
    sl.set<Vec3>("NewLocation", loc);
    CallOn(ghost, "SetLocation", sl);
    ScriptParams sr(ScriptFindFunction(ActorClass(), "SetRotation"));
    sr.set<Rot3>("NewRotation", rot);
    CallOn(ghost, "SetRotation", sr);
}

void GhostDestroy(void* ghost) {
    if (!ghost) return;
    ScriptParams d(ScriptFindFunction(ActorClass(), "Destroy"));
    CallOn(ghost, "Destroy", d);
}

int GhostPlayAnim(void* ghost, const char* anim, bool loop, float easeIn) {
    return GhostPlayAnimIdx(ghost, NameIndex(anim), loop, easeIn);
}

static void* s_testGhost = nullptr; static int s_testGhostIdx = -1;
struct FNameRaw { int index, number; };

int GhostPlayAnimIdx(void* ghost, int nameIdx, bool loop, float easeIn, int channel) {
    if (!ghost || nameIdx < 0) return -1;
    ScriptParams p(ScriptFindFunction(ActorClass(), "PlayAnimationOnChannelFlatEaseIn"));
    p.set<int>("Channel", channel);
    p.set<FNameRaw>("AnimationName", { nameIdx, 0 });
    p.set<float>("EaseInTime", easeIn);
    p.set<int>("Flags", loop ? 8 /*kCAIF_EndBehaviorLoop*/ : 4 /*pause at the end*/);
    if (!CallOn(ghost, "PlayAnimationOnChannelFlatEaseIn", p)) return -1;
    int h = p.get<int>("ReturnValue");
    ScriptParams v(ScriptFindFunction(ActorClass(), "IsAnimationHandleValid"));
    v.set<int>("AnimationInstanceHandle", h);
    return CallOn(ghost, "IsAnimationHandleValid", v) && v.get<int>("ReturnValue") ? h : -1;
}

float GhostAnimLength(void* ghost, int nameIdx) {
    if (!ghost || nameIdx < 0) return 0;
    ScriptParams p(ScriptFindFunction(ActorClass(), "GetAnimationLength"));
    p.set<FNameRaw>("AnimationName", { nameIdx, 0 });
    return CallOn(ghost, "GetAnimationLength", p) ? p.get<float>("ReturnValue") : 0;
}
bool GhostAnimValid(void* ghost, int nameIdx) {
    if (!ghost || nameIdx < 0) return false;
    ScriptParams p(ScriptFindFunction(ActorClass(), "IsAnimationValid"));
    p.set<FNameRaw>("AnimationName", { nameIdx, 0 });
    return CallOn(ghost, "IsAnimationValid", p) && p.get<int>("ReturnValue");
}

void GhostSetAnimRate(void* ghost, int handle, float rate) {
    if (!ghost || handle < 0) return;
    ScriptParams p(ScriptFindFunction(ActorClass(), "SetAnimationPlaybackRate"));
    p.set<int>("AnimationInstanceHandle", handle);
    p.set<float>("Rate", rate);
    CallOn(ghost, "SetAnimationPlaybackRate", p);
}

// Pick the first animation of each kind that this model can play in this level.
GhostAnims GhostResolveAnims(void* ghost) {
    static const char* idle[] = { "ME_Fidget_A_idle", "PI_Fidget_A_idle", "ME_fidget_SingleFrame_idle", "Fidget_LookingAroundFWD", "Decoy_Fidget" };
    static const char* walk[4][3] = { { "ME_WalkFWD_A_idle", "PI_WalkFWD_A_idle", "ME_WalkFWD_A_agg" },
                                      { "ME_WalkBWD_A_agg", "PI_WalkBWD_A_agg", nullptr },
                                      { "ME_WalkLEFT_A_agg", "PI_WalkLEFT_B_Agg", nullptr },
                                      { "ME_WalkRIGHT_A_agg", "PI_WalkRIGHT_B_Agg", nullptr } };
    static const char* run[4][3] = { { "ME_runFWD_A_agg", "PI_runFWD_agg", "ME_RunFWD_B_agg" },
                                     { "ME_runBWD_A_agg", "PI_runBWD_agg", nullptr },
                                     { "ME_runLEFT_A_agg", "PI_RunLEFT_agg", nullptr },
                                     { "ME_runRIGHT_A_agg", "PI_RunRIGHT_agg", nullptr } };
    auto first = [&](const char* const* list, int n) {
        for (int i = 0; i < n; ++i) {
            if (!list[i]) continue;
            int idx = NameIndex(list[i]);
            if (idx >= 0 && GhostPlayAnimIdx(ghost, idx, true, 0) >= 0) return idx;
        }
        return -1;
    };
    GhostAnims a;
    for (int d = 0; d < 4; ++d) { a.walk[d] = first(walk[d], 3); a.run[d] = first(run[d], 3); }
    a.idle = first(idle, 5);
    Log("Ghost: animations - idle %s, walk %s, run %s", a.idle >= 0 ? EngineName(a.idle).c_str() : "none",
        a.walk[0] >= 0 ? EngineName(a.walk[0]).c_str() : "none", a.run[0] >= 0 ? EngineName(a.run[0]).c_str() : "none");
    return a;
}

static int s_lastHandle = -1;
static float AnimF(void* g, const char* fn, int h) {
    ScriptParams p(ScriptFindFunction(ActorClass(), fn)); p.set<int>("AnimationInstanceHandle", h);
    if (!CallOn(g, fn, p)) return -999;
    return p.get<float>("ReturnValue");
}
static int AnimB(void* g, const char* fn, int h) {
    ScriptParams p(ScriptFindFunction(ActorClass(), fn)); p.set<int>("AnimationInstanceHandle", h);
    if (!CallOn(g, fn, p)) return -9;
    return p.get<int>("ReturnValue");
}
std::string GhostDevAnimTest(const char* anim) {
    if (!s_testGhost || EngineObject(s_testGhostIdx) != s_testGhost) return "no test ghost (use !ghost first)";
    char buf[300];
    if (!strcmp(anim, "info")) {
        int h = s_lastHandle;
        snprintf(buf, sizeof(buf), "anim info handle %d: valid %d, paused %d, time %.2f, len %.2f, rate %.2f, weight %.2f", h,
            AnimB(s_testGhost, "IsAnimationHandleValid", h), AnimB(s_testGhost, "IsAnimationPaused", h),
            AnimF(s_testGhost, "GetAnimationCurrentTime", h), AnimF(s_testGhost, "GetAnimationLengthAbsolute", h),
            AnimF(s_testGhost, "GetAnimationPlaybackRate", h), AnimF(s_testGhost, "GetAnimationWeight", h));
        return buf;
    }
    struct FNameRaw { int index, number; };
    int idx = NameIndex(anim);
    ScriptParams p(ScriptFindFunction(ActorClass(), "PlayAnimationOnChannel"));
    p.set<int>("Channel", 0); p.set<FNameRaw>("AnimationName", { idx, 0 }); p.set<int>("Flags", 8);
    CallOn(s_testGhost, "PlayAnimationOnChannel", p);
    int h = p.get<int>("ReturnValue"); s_lastHandle = h;
    snprintf(buf, sizeof(buf), "anim %s (name %d) -> handle %d, valid %d, len %.2f, weight %.2f", anim, idx, h,
        AnimB(s_testGhost, "IsAnimationHandleValid", h), AnimF(s_testGhost, "GetAnimationLengthAbsolute", h), AnimF(s_testGhost, "GetAnimationWeight", h));
    return buf;
}

// dev: every animation this stand-in can play whose name starts with one of the prefixes -> coop\anims.txt
void GhostDevAnimList(void* g) {
    if (!g) return;
    wchar_t path[MAX_PATH]; swprintf_s(path, L"%sanims.txt", ModFolder());
    FILE* f = _wfopen(path, L"w"); if (!f) return;
    void* valid = ScriptFindFunction(ActorClass(), "IsAnimationValid");
    void* len = ScriptFindFunction(ActorClass(), "GetAnimationLength");
    struct FNameRaw { int index, number; };
    int n = 0;
    for (int i = 0, c = EngineNameCount(); i < c; ++i) {
        std::string s = EngineName(i);
        if (s.size() < 4 || s[2] != '_') continue;
        ScriptParams p(valid); p.set<FNameRaw>("AnimationName", { i, 0 });
        if (!ScriptCall(g, valid, p.data.data()) || !p.get<int>("ReturnValue")) continue;
        ScriptParams l(len); l.set<FNameRaw>("AnimationName", { i, 0 }); ScriptCall(g, len, l.data.data());
        static void* add = ScriptFindFunction(ActorClass(), "IsAnimationAdditive");
        ScriptParams ad(add); ad.set<FNameRaw>("AnimationName", { i, 0 }); ScriptCall(g, add, ad.data.data());
        fprintf(f, "%s %.2f%s\n", s.c_str(), l.get<float>("ReturnValue"), ad.get<int>("ReturnValue") ? " additive" : ""); ++n;
    }
    fclose(f);
    Log("Ghost: dev - %d animations in anims.txt", n);
}

std::string GhostDevSpawnTest() {
    Vec3 loc; Rot3 rot;
    if (!LocalPawnTransform(loc, rot)) return "no player";
    float yaw = rot.yaw * (6.2831853f / 65536.0f);
    Vec3 at{ loc.x + cosf(yaw) * 200.0f, loc.y + sinf(yaw) * 200.0f, loc.z };
    Rot3 face{ 0, (rot.yaw + 32768) & 0xFFFF, 0 };   // facing the player
    void* g = GhostSpawn(at, face);
    char buf[200];
    if (!g) return "spawn failed";
    s_testGhost = g; EngineRead((uintptr_t)g + Engine().objIndex, &s_testGhostIdx, 4);
    uintptr_t mesh = 0; unsigned char dt = 0;
    static int meshOff = Off("Mesh"), dtOff = Off("DrawType");
    EngineRead((uintptr_t)g + meshOff, &mesh, 4);
    EngineRead((uintptr_t)g + dtOff, &dt, 1);
    Vec3 gl{}; EngineRead((uintptr_t)g + Off("Location"), &gl, sizeof(gl));
    snprintf(buf, sizeof(buf), "spawned %s at (%.0f,%.0f,%.0f), mesh %s, drawtype %d", EnginePath(g).c_str(),
             gl.x, gl.y, gl.z, mesh ? EngineObjectName((void*)mesh).c_str() : "none", dt);
    return buf;
}

// ---------- dev: the skeleton of the stand-in model (for fitting our own Jack model onto its animations) ----------
// "!bones" -> coop\bones_dump.txt (every bone: index, name, parent, position and axes in the world);
// "!bones hide" / "!bones show" -> hide the model (does it still animate?); "!bones track N" -> log bone N's position.
struct FNameRaw2 { int index, number; };
struct CoordsRaw { Vec3 o, x, y, z; };
static FNameRaw2 BoneFName(void* g, int i) {
    ScriptParams p(ScriptFindFunction(ActorClass(), "GetHighBoneNameFromIndex"));
    p.set<int>("BoneIndex", i);
    if (!CallOn(g, "GetHighBoneNameFromIndex", p)) return { 0, 0 };
    return p.get<FNameRaw2>("ReturnValue");
}
static std::string FNameText(FNameRaw2 n) { return n.index > 0 ? EngineName(n.index) + (n.number ? "#" + std::to_string(n.number) : "") : ""; }
static CoordsRaw BoneCoords(void* g, FNameRaw2 name) {
    ScriptParams p(ScriptFindFunction(ActorClass(), "GetBoneCoords"));
    p.set<FNameRaw2>("BoneName", name);
    CallOn(g, "GetBoneCoords", p);
    return p.get<CoordsRaw>("ReturnValue");
}
std::string GhostDevBones(const char* arg) {
    if (!s_testGhost || EngineObject(s_testGhostIdx) != s_testGhost) return "no test ghost (use !ghost first)";
    void* g = s_testGhost;
    char buf[300];
    if (!strcmp(arg, "hide") || !strcmp(arg, "show")) {
        ScriptParams p(ScriptFindFunction(ActorClass(), "SetHidden"));
        p.set<int>("NewHidden", !strcmp(arg, "hide"));
        CallOn(g, "SetHidden", p);
        return std::string("bones: model ") + arg;
    }
    if (!strncmp(arg, "track ", 6)) {
        int i = atoi(arg + 6);
        FNameRaw2 fn = BoneFName(g, i); std::string n = FNameText(fn);
        CoordsRaw c = BoneCoords(g, fn);
        snprintf(buf, sizeof(buf), "bone %d %s at (%.2f, %.2f, %.2f) x-axis (%.3f, %.3f, %.3f)", i, n.c_str(), c.o.x, c.o.y, c.o.z, c.x.x, c.x.y, c.x.z);
        return buf;
    }
    wchar_t path[MAX_PATH]; swprintf_s(path, L"%sbones_dump.txt", ModFolder());
    FILE* f = _wfopen(path, L"w");
    if (!f) return "can't write bones_dump.txt";
    Vec3 al{}; EngineRead((uintptr_t)g + Off("Location"), &al, sizeof(al));
    Rot3 ar{}; EngineRead((uintptr_t)g + Off("Rotation"), &ar, sizeof(ar));
    uintptr_t mesh = 0; EngineRead((uintptr_t)g + Off("Mesh"), &mesh, 4);
    fprintf(f, "model %s, actor at (%.2f, %.2f, %.2f) yaw %d\n", mesh ? EngineObjectName((void*)mesh).c_str() : "none", al.x, al.y, al.z, ar.yaw);
    fprintf(f, "index name parent | origin | x axis | y axis | z axis\n");
    int count = 0;
    for (int i = 0; i < 400; ++i) {
        FNameRaw2 fn = BoneFName(g, i); std::string n = FNameText(fn);
        if (n.empty()) break;
        ScriptParams pp(ScriptFindFunction(ActorClass(), "GetHighBoneParent"));
        pp.set<int>("BoneIndex", i); CallOn(g, "GetHighBoneParent", pp);
        CoordsRaw c = BoneCoords(g, fn);
        fprintf(f, "%d %s %d | %.3f %.3f %.3f | %.4f %.4f %.4f | %.4f %.4f %.4f | %.4f %.4f %.4f\n", i, n.c_str(), pp.get<int>("ReturnValue"),
                c.o.x, c.o.y, c.o.z, c.x.x, c.x.y, c.x.z, c.y.x, c.y.y, c.y.z, c.z.x, c.z.y, c.z.z);
        ++count;
    }
    fclose(f);
    snprintf(buf, sizeof(buf), "wrote bones_dump.txt (%d bones)", count);
    return buf;
}

void* GhostDevTestActor() { return (s_testGhost && EngineObject(s_testGhostIdx) == s_testGhost) ? s_testGhost : nullptr; }

bool GhostSkeleton(void* g, std::vector<GhostBoneName>& names, std::vector<int>& parents) {
    names.clear(); parents.clear();
    void* fnName = ScriptFindFunction(ActorClass(), "GetHighBoneNameFromIndex");
    void* fnParent = ScriptFindFunction(ActorClass(), "GetHighBoneParent");
    for (int i = 0; i < 256; ++i) {
        ScriptParams p(fnName); p.set<int>("BoneIndex", i);
        if (!ScriptCall(g, p.function, p.data.data())) return false;
        FNameRaw2 n = p.get<FNameRaw2>("ReturnValue");
        if (n.index <= 0) break;
        ScriptParams pp(fnParent); pp.set<int>("BoneIndex", i);
        ScriptCall(g, pp.function, pp.data.data());
        names.push_back({ n.index, n.number });
        parents.push_back(pp.get<int>("ReturnValue"));
    }
    return !names.empty();
}

bool GhostBoneCoords(void* g, const GhostBoneName& n, float out[12], bool socket) {
    static void* fn = ScriptFindFunction(ActorClass(), "GetBoneCoords");
    static ScriptParams tmpl(fn);
    static int nameOff = tmpl.offsetOf("BoneName"), retOff = tmpl.offsetOf("ReturnValue"), sockOff = tmpl.offsetOf("bGetSocketCoords");
    if (!fn || nameOff < 0 || retOff < 0) return false;
    unsigned char buf[256] = {};
    if (tmpl.data.size() > sizeof(buf)) return false;
    memcpy(buf + nameOff, &n, 8);
    if (socket) { if (sockOff < 0) return false; *(int*)(buf + sockOff) = 1; }
    if (!ScriptCall(g, fn, buf)) return false;
    memcpy(out, buf + retOff, 48);
    return true;
}

void GhostHoldAnim(void* ghost, int handle, float time) {
    if (!ghost || handle < 0) return;
    ScriptParams st(ScriptFindFunction(ActorClass(), "SetAnimationCurrentTime")); st.set<int>("AnimationInstanceHandle", handle); st.set<float>("Time", time);
    CallOn(ghost, "SetAnimationCurrentTime", st);
    ScriptParams pa(ScriptFindFunction(ActorClass(), "PauseAnimation")); pa.set<int>("AnimationInstanceHandle", handle);
    CallOn(ghost, "PauseAnimation", pa);
}
void GhostStopAnim(void* ghost, int handle) {
    if (!ghost || handle < 0) return;
    ScriptParams p(ScriptFindFunction(ActorClass(), "FlatEaseOutAnimation")); p.set<int>("AnimationInstanceHandle", handle); p.set<float>("Time", 0.1f);
    CallOn(ghost, "FlatEaseOutAnimation", p);
}
