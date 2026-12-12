#include <windows.h>
#include <cmath>
#include <cstdio>
#include "ghost.h"
#include "engine.h"
#include "script.h"
#include "log.h"

// The stand-in body: one of BioShock 1's own splicer models, shown on a plain model actor that has no AI.
static const char* kGhostClassPkg = "VengeanceShared";
static const char* kGhostClass = "AnimatedMeshAttachmentModel";
static const char* kGhostMesh = "Agg_BreadWinner_Mesh";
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
    void* cls = EngineFindClass(kGhostClassPkg, kGhostClass);
    void* mesh = FindObjectByName("SkeletalMesh", kGhostMesh);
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
    } else Log("Ghost: model %s isn't loaded in this level", kGhostMesh);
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

std::string GhostDevSpawnTest() {
    Vec3 loc; Rot3 rot;
    if (!LocalPawnTransform(loc, rot)) return "no player";
    float yaw = rot.yaw * (6.2831853f / 65536.0f);
    Vec3 at{ loc.x + cosf(yaw) * 200.0f, loc.y + sinf(yaw) * 200.0f, loc.z };
    Rot3 face{ 0, (rot.yaw + 32768) & 0xFFFF, 0 };   // facing the player
    void* g = GhostSpawn(at, face);
    char buf[200];
    if (!g) return "spawn failed";
    uintptr_t mesh = 0; unsigned char dt = 0;
    static int meshOff = Off("Mesh"), dtOff = Off("DrawType");
    EngineRead((uintptr_t)g + meshOff, &mesh, 4);
    EngineRead((uintptr_t)g + dtOff, &dt, 1);
    Vec3 gl{}; EngineRead((uintptr_t)g + Off("Location"), &gl, sizeof(gl));
    snprintf(buf, sizeof(buf), "spawned %s at (%.0f,%.0f,%.0f), mesh %s, drawtype %d", EnginePath(g).c_str(),
             gl.x, gl.y, gl.z, mesh ? EngineObjectName((void*)mesh).c_str() : "none", dt);
    return buf;
}
