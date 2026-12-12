#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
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
struct Tracked { void* actor = nullptr; std::vector<GhostBoneName> names; std::vector<int> parents; };
static Tracked s_testBody;

static bool ReadBody(Tracked& t, RBody& out) {
    if (t.names.empty() && !GhostSkeleton(t.actor, t.names, t.parents)) return false;
    out.parents = t.parents;
    out.bones.resize(t.names.size());
    for (size_t i = 0; i < t.names.size(); ++i) if (!GhostBoneCoords(t.actor, t.names[i], &out.bones[i].o.x)) return false;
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
    std::vector<RBody> bodies;
    if (s_test) {
        void* g = GhostDevTestActor();
        if (g != s_testBody.actor) { s_testBody = Tracked(); s_testBody.actor = g; }
        RBody b;
        if (g && ReadBody(s_testBody, b)) bodies.push_back(std::move(b));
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
