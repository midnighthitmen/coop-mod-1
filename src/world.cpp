#include <windows.h>
#include <cmath>
#include <mutex>
#include <deque>
#include <map>
#include <set>
#include <cstdio>
#include <cstring>
#include "world.h"
#include "engine.h"
#include "script.h"
#include "session.h"
#include "protocol.h"
#include "log.h"
#include "enemies.h"
#include "body.h"

constexpr uint64_t kEchoId = 1;                 // fake Steam id for the echo test player
constexpr float kPi = 3.14159265f;
constexpr float kUnrealToRad = 2 * kPi / 65536.0f;

// ---------- engine lookups (cached) ----------
struct Fields {
    bool ok = false;
    void *actor, *controller, *pawn, *playerController;
    int pawnOff, locOff, rotOff, velOff, eyeOff, fovOff, physOff, baseOff, levelOff, nextUrlOff;
    void* levelInfo;
    BoolProp crouched, killMove, frozen;
};
static Fields F;
static bool InitFields() {
    if (F.ok) return true;
    F.actor = EngineFindClass("Engine", "Actor");
    F.controller = EngineFindClass("Engine", "Controller");
    F.pawn = EngineFindClass("Engine", "Pawn");
    F.playerController = EngineFindClass("Engine", "PlayerController");
    F.pawnOff = EnginePropertyOffset(F.controller, "Pawn");
    F.locOff = EnginePropertyOffset(F.actor, "Location");
    F.rotOff = EnginePropertyOffset(F.actor, "Rotation");
    F.velOff = EnginePropertyOffset(F.actor, "Velocity");
    F.eyeOff = EnginePropertyOffset(F.pawn, "EyeHeight");
    F.physOff = EnginePropertyOffset(F.actor, "Physics");
    F.levelInfo = EngineFindClass("Engine", "LevelInfo");
    F.levelOff = EnginePropertyOffset(F.actor, "Level");
    F.nextUrlOff = EnginePropertyOffset(F.levelInfo, "NextURL");
    F.baseOff = EnginePropertyOffset(F.actor, "Base");
    F.fovOff = EnginePropertyOffset(F.playerController, "FOVAngle");
    if (F.fovOff <= 0) F.fovOff = EnginePropertyOffset(F.playerController, "DesiredFOV");
    F.crouched = EngineBoolProperty(F.pawn, "bIsCrouched");
    F.killMove = EngineBoolProperty(F.playerController, "bKillMove");
    F.frozen = EngineBoolProperty(F.playerController, "bFrozen");
    F.ok = F.pawnOff > 0 && F.locOff > 0 && F.rotOff > 0 && F.velOff > 0 && F.physOff > 0 && F.baseOff > 0;
    Log("World: level travel fields: Level %d, NextURL %d", F.levelOff, F.nextUrlOff);
    Log("World: fields %s (eye %d, fov %d, crouch %d, killMove %d, frozen %d)", F.ok ? "ready" : "MISSING",
        F.eyeOff, F.fovOff, F.crouched.ok(), F.killMove.ok(), F.frozen.ok());
    return F.ok;
}
template <class T> static T Rd(void* obj, int off) { T v{}; if (obj && off > 0) EngineRead((uintptr_t)obj + off, &v, sizeof(T)); return v; }

// ---------- level travel ----------
struct FStringRaw { wchar_t* data; int num, max; };

static std::string ReadFString(void* obj, int off) {
    FStringRaw f{};
    if (!obj || off <= 0 || !EngineRead((uintptr_t)obj + off, &f, sizeof(f)) || !f.data || f.num <= 1 || f.num > 512) return "";
    std::wstring w(f.num, 0);
    if (!EngineRead((uintptr_t)f.data, &w[0], f.num * sizeof(wchar_t))) return "";
    std::string out;
    for (wchar_t c : w) { if (!c) break; out += (c < 128) ? (char)c : '?'; }
    return out;
}

static std::string MapOfUrl(const std::string& url) {
    size_t e = url.find_first_of("#?");
    return url.substr(0, e);
}

static std::string s_travelSeen;      // NextURL already handled in this level
static std::string s_travelFollowed;  // a level change we made because another player did

// Start the same level change the other player made (LevelInfo.ServerTravel, the event the game itself uses).
static bool FollowTravel(void* pc, const std::string& url) {
    void* level = (void*)(uintptr_t)Rd<uint32_t>(pc, F.levelOff);
    if (!level) return false;
    static void* fn = ScriptFindFunction(F.levelInfo, "ServerTravel");
    ScriptParams p(fn);
    if (!p.ok() || p.data.size() < sizeof(FStringRaw)) { Log("World: ServerTravel not found"); return false; }
    std::wstring w(url.begin(), url.end());
    FStringRaw fs{ &w[0], (int)w.size() + 1, (int)w.size() + 1 };
    p.set<FStringRaw>("URL", fs);
    bool ok = ScriptCall(level, fn, p.data.data());
    Log("World: following a level change to %s (%s)", url.c_str(), ok ? "started" : "failed");
    return ok;
}

static void TravelTick(void* pc, const std::string& myLevel) {
    void* level = pc ? (void*)(uintptr_t)Rd<uint32_t>(pc, F.levelOff) : nullptr;
    std::string next = level ? ReadFString(level, F.nextUrlOff) : "";
    if (!next.empty() && next != s_travelSeen) {
        s_travelSeen = next;
        bool mine = next != s_travelFollowed;   // I triggered it (not just following someone)
        Log("World: level change starting: %s%s", next.c_str(), mine ? "" : " (following)");
        if (SessionActive() && TravelUrlSafe(next.c_str()) && (mine || SessionLocalSlot() == 0)) {
            TravelMsg t; strncpy(t.url, next.c_str(), sizeof(t.url) - 1);
            SessionSendTravel(t);
            Log("World: told %s about the level change", SessionLocalSlot() == 0 ? "everyone" : "the host");
        }
    }
    TravelMsg t;
    while (SessionPopTravel(t)) {
        std::string url = t.url;
        if (!next.empty()) { Log("World: already changing level, ignoring %s", url.c_str()); continue; }
        if (_stricmp(MapOfUrl(url).c_str(), myLevel.c_str()) == 0) { Log("World: already in %s", myLevel.c_str()); continue; }
        if (!pc) continue;
        s_travelFollowed = url;
        FollowTravel(pc, url);
        break;
    }
}

// ---------- joining / catching up (clients) ----------
// When a client joins, or ends up in a different level than the host for a while, it asks the host for its game
// (the host saves and sends it, see sync.cpp). If the host is just starting a new game (intro of the first
// level), the client starts a new game too so everyone sees the intro together.
static bool s_joinDone = false;
static DWORD s_mismatchSince = 0, s_lastSyncAsk = 0;

static void JoinTick(const std::string& myLevel, bool traveling) {
    if (!SessionActive()) { s_joinDone = false; s_mismatchSince = 0; return; }
    if (SessionLocalSlot() == 0) return;
    RemotePlayer host; bool have = false;
    for (auto& r : SessionRemotes()) if (r.isHost) { host = r; have = true; }
    DWORD now = GetTickCount();
    if (!have || now - host.recvMs > 3000 || !(host.state.flags & STATE_IN_LEVEL) || traveling) { s_mismatchSince = 0; return; }
    bool same = SameLevel(host.state.level, myLevel.c_str());
    bool hostInIntro = _stricmp(host.state.level, "0-Lighthouse") == 0 && !(host.state.flags & STATE_HAS_CONTROL);
    if (!s_joinDone) {
        s_joinDone = true;
        if (hostInIntro) {
            if (!same) { Log("World: the host is starting a new game - starting it too"); ConsoleCommand(L"open 0-Lighthouse"); }
            return;
        }
        Log("World: joined a game in progress - asking the host for it");
        SessionRequestSync(); s_lastSyncAsk = now;
        return;
    }
    if (same) { s_mismatchSince = 0; return; }
    if (!s_mismatchSince) s_mismatchSince = now;
    if (now - s_mismatchSince > 20000 && now - s_lastSyncAsk > 30000) {
        Log("World: still not in the host's level (%s) - asking the host for its game", host.state.level);
        SessionRequestSync(); s_lastSyncAsk = now;
    }
}

static void ApplyRemoteScript(void* pc, void* pawn, const ScriptMsg& m);
static bool GiveItem(const ItemMsg& m, bool devAnyClass = false);
static DWORD s_lastHandPickup = 0;
static void OnLocalPickup(void* pawn, void* parms);
static std::set<std::string> s_remoteDone;          // "label|MessageClass" run because of another player (this level)
static std::map<std::string, void*> s_scriptByLabel; // this level's scripts
static std::map<std::string, int> s_scriptIdx;
static float Dist(const Vec3& a, const Vec3& b);
// ---------- state ----------
struct Ghost {
    void* actor = nullptr;
    int index = -1;            // object index, to check the actor still exists
    Vec3 shown;                // smoothed position
    float shownYaw = 0;
    bool placed = false;
    GhostAnims anims;
    int curAnim = -2;          // name index playing now
    int handle = -1;
    float speedSmooth = 0;
};
static std::map<uint64_t, Ghost> s_ghosts;
static std::string s_level;
static bool s_hadControl = false;
static DWORD s_controlSince = 0;
static uint32_t s_seq = 0, s_gatherId = 0, s_lastGatherApplied = 0;
static GatherMsg s_pendingGather; static bool s_hasPendingGather = false;
static DWORD s_lastTick = 0;

// echo test
static bool s_echo = false;
static std::deque<std::pair<DWORD, std::vector<unsigned char>>> s_echoQueue;
static PlayerState s_echoState; static DWORD s_echoRecv = 0; static bool s_echoHave = false;

// walker test: a fake player walking a circle around where I stood
static float s_walkerSpeed = 0, s_walkerAngle = 0; static Vec3 s_walkerCenter; static bool s_walkerCenterSet = false;
constexpr uint64_t kWalkerId = 2;
static std::string s_walkerWeapon;   // dev: what the walker holds
static int s_walkerPitch = 0; static uint8_t s_walkerShots = 0, s_walkerCasts = 0; static DWORD s_walkerReloadUntil = 0;
void WorldWalkerAction(const char* what, int arg) {   // dev: make the walker shoot / cast / reload / look up or down
    if (!strcmp(what, "fire")) { s_walkerShots += (uint8_t)(arg > 0 ? arg : 1); }
    else if (!strcmp(what, "cast")) ++s_walkerCasts;
    else if (!strcmp(what, "reload")) s_walkerReloadUntil = GetTickCount() + 2500;
    else if (!strcmp(what, "pitch")) s_walkerPitch = (int)(arg * 65536.0f / 360.0f);
    Log("World: walker %s %d", what, arg);
}
static int s_standReq = 0; static float s_standD = 0, s_standAz = 0, s_standTurn = 0;
static bool s_stand = false; static Vec3 s_standLoc; static float s_standFace = 0;
void WorldSetWalkerStand(float d, float az, float turn) { s_standD = d; s_standAz = az; s_standTurn = turn; s_standReq = 1; s_walkerSpeed = 0; Log("World: standing test player %.0f units away, %.0f deg off my view", d, az); }
void WorldSetWalkerWeapon(const char* mesh) { s_walkerWeapon = mesh; Log("World: walker holds '%s'", mesh); }

// overlay snapshot
static std::mutex s_tagMx;
static CameraView s_cam;
static std::vector<NameTag> s_tags;

static bool GhostAlive(Ghost& g) { return g.actor && EngineObject(g.index) == g.actor; }

static Vec3 Lerp(const Vec3& a, const Vec3& b, float t) { return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t }; }
static float Dist(const Vec3& a, const Vec3& b) { float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z; return sqrtf(dx * dx + dy * dy + dz * dz); }
static float AngleLerp(float a, float b, float t) { float d = fmodf(b - a + 3 * kPi, 2 * kPi) - kPi; return a + d * t; }

static int ObjIndex(void* o) { int idx = -1; EngineRead((uintptr_t)o + Engine().objIndex, &idx, 4); return idx; }

static bool CallActor(void* obj, const char* fn, ScriptParams& p) {
    if (!p.ok()) return false;
    return ScriptCall(obj, p.function, p.data.data());
}

// True if nothing solid is between the two points (the game's own FastTrace).
static bool ClearLine(void* from, const Vec3& a, const Vec3& b) {
    ScriptParams p(ScriptFindFunction(F.actor, "FastTrace"));
    p.set<Vec3>("TraceEnd", b);
    p.set<Vec3>("TraceStart", a);
    return CallActor(from, "FastTrace", p) && p.get<int>("ReturnValue") != 0;
}

// Move our own body next to the host when gathering. Each player has a preferred side (slot 1 right, 2 left,
// 3 behind). If that spot is blocked or behind a wall, try other directions around the host, then closer in.
// A spot is only used if the host could see it (no wall between), so nobody lands on the far side of a wall.
static bool TryPlace(void* pawn, const Vec3& anchor, const Vec3& at) {
    if (!ClearLine(pawn, anchor, at)) return false;
    ScriptParams p(ScriptFindFunction(F.actor, "SetLocation"));
    p.set<Vec3>("NewLocation", at);
    return CallActor(pawn, "SetLocation", p) && p.get<int>("ReturnValue");
}

static void ApplyGather(void* pc, void* pawn, const GatherMsg& g, int slot) {
    (void)pc;
    s_lastGatherApplied = g.id;
    if (slot <= 0) return;
    static const float slotAngle[4] = { 0, 90, -90, 180 };   // degrees from the host's facing
    float hostYaw = g.yaw * kUnrealToRad;
    for (float dist : { 140.0f, 100.0f, 70.0f }) {
        for (int step = 0; step < 8; ++step) {
            // preferred angle first, then alternate +45, -45, +90, ...
            int k = (step + 1) / 2 * (step % 2 ? 1 : -1);
            float ang = hostYaw + (slotAngle[slot] + k * 45.0f) * kPi / 180.0f;
            Vec3 at{ g.loc.x + cosf(ang) * dist, g.loc.y + sinf(ang) * dist, g.loc.z + 10 };
            if (TryPlace(pawn, g.loc, at)) {
                Log("World: moved to my spawn spot (%.1f m from the host, %d deg off my usual side)", dist / 75.0f, k * 45);
                return;
            }
        }
    }
    Log("World: no free space around the host - staying where I am");
}

static void ForgetGhosts(const char* why) {
    if (!s_ghosts.empty()) Log("World: dropped %d stand-in bodies (%s)", (int)s_ghosts.size(), why);
    s_ghosts.clear();   // the level that owned them is gone; never touch those pointers again
}

// Walk/run/idle from the player's ground speed and which way they move relative to where they look.
static void AnimateGhost(Ghost& g, const PlayerState& st, float dt) {
    float speed = sqrtf(st.vel.x * st.vel.x + st.vel.y * st.vel.y);
    g.speedSmooth += (speed - g.speedSmooth) * (1.0f - expf(-dt * 8.0f));
    float v = g.speedSmooth;
    int dir = 0;   // 0 fwd, 1 back, 2 left, 3 right
    if (v > 1) {
        float yaw = g.shownYaw;
        float f = (st.vel.x * cosf(yaw) + st.vel.y * sinf(yaw)) / speed;     // +1 forward
        float r = (-st.vel.x * sinf(yaw) + st.vel.y * cosf(yaw)) / speed;    // +1 right
        dir = fabsf(f) >= fabsf(r) ? (f >= 0 ? 0 : 1) : (r >= 0 ? 3 : 2);
    }
    const float kWalkRef = 140.0f, kRunRef = 330.0f;   // speeds (units/s) the animations were made for (estimates)
    int want; float rate = 1;
    if (v < 25) want = g.anims.idle;
    else if (v < 230) { want = g.anims.walk[dir] >= 0 ? g.anims.walk[dir] : g.anims.walk[0]; rate = v / kWalkRef; }
    else { want = g.anims.run[dir] >= 0 ? g.anims.run[dir] : (g.anims.walk[dir] >= 0 ? g.anims.walk[dir] : g.anims.walk[0]); rate = v / (g.anims.run[dir] >= 0 ? kRunRef : kWalkRef); }
    if (want < 0) want = g.anims.idle;
    if (rate < 0.5f) rate = 0.5f; if (rate > 2.0f) rate = 2.0f;
    if (want != g.curAnim) {
        g.curAnim = want;
        g.handle = want >= 0 ? GhostPlayAnimIdx(g.actor, want, true, 0.2f) : -1;
    }
    if (g.handle >= 0 && want != g.anims.idle) GhostSetAnimRate(g.actor, g.handle, rate);
}

static void UpdateGhost(uint64_t id, const PlayerState& st, void* myPawn, float dt) {
    Ghost& g = s_ghosts[id];
    if (g.actor && !GhostAlive(g)) g = Ghost();
    // body position: the network position moved forward by velocity a little (hides the ~50 ms update gap)
    Vec3 target{ st.loc.x + st.vel.x * 0.05f, st.loc.y + st.vel.y * 0.05f, st.loc.z + st.vel.z * 0.05f };
    float targetYaw = st.viewYaw * kUnrealToRad;
    if (!g.actor) {
        Rot3 r{ 0, st.viewYaw, 0 };
        g.actor = GhostSpawn(target, r);
        if (!g.actor) return;
        g.index = ObjIndex(g.actor);
        g.shown = target; g.shownYaw = targetYaw; g.placed = true;
        g.anims = GhostResolveAnims(g.actor);
        Log("World: showing a player's stand-in body");
    }
    float t = 1.0f - expf(-dt * 15.0f);                    // smooth, frame-rate independent
    if (Dist(g.shown, target) > 600) t = 1;                 // teleported: snap
    g.shown = Lerp(g.shown, target, t);
    g.shownYaw = AngleLerp(g.shownYaw, targetYaw, t);
    Rot3 r{ 0, (int)(g.shownYaw / kUnrealToRad) & 0xFFFF, 0 };
    Vec3 at = g.shown;
    if (st.flags & STATE_CROUCHED) at.z -= 30;   // no crouch animation for splicers: lower the body a bit
    at.z += BodyStandInLift(g.actor, myPawn);     // feet on the floor, not in it
    GhostMove(g.actor, at, r);
    AnimateGhost(g, st, dt);
}

void WorldTick() {
    DWORD now = GetTickCount();
    if (now - s_lastTick < 14) return;     // ~70 updates a second at most
    float dt = (now - s_lastTick) / 1000.0f; if (dt > 0.25f) dt = 0.25f;
    s_lastTick = now;
    if (!EngineReady() || !InitFields()) return;

    void* pc = LocalPlayerController();
    std::string level = pc ? EngineLevelName(pc) : "";
    if (level == "Entry") level.clear();   // the main menu
    if (level != s_level) {
        ForgetGhosts("level changed");
        s_travelSeen.clear();
        s_remoteDone.clear(); s_scriptByLabel.clear(); s_scriptIdx.clear();
        s_level = level;
        s_hadControl = false;
        if (!level.empty()) Log("World: now in level %s", level.c_str());
    }
    void* pawn = pc ? (void*)(uintptr_t)Rd<uint32_t>(pc, F.pawnOff) : nullptr;
    if (pc && !s_level.empty()) TravelTick(pc, s_level);
    JoinTick(s_level, !s_travelSeen.empty());
    EnemiesTick(pc, s_level);
    { ScriptMsg sm; while (SessionPopScript(sm)) ApplyRemoteScript(pc, pawn, sm); }
    if (pawn && s_hadControl) { ItemMsg im; while (SessionPopItem(im)) GiveItem(im); }

    // ---- my state ----
    PlayerState me;
    me.seq = ++s_seq;
    SetLevel(me.level, s_level.c_str());
    bool control = false;
    if (pawn && !s_level.empty()) {
        me.loc = Rd<Vec3>(pawn, F.locOff);
        me.vel = Rd<Vec3>(pawn, F.velOff);
        Rot3 view = Rd<Rot3>(pc, F.rotOff);
        me.viewPitch = (int16_t)(view.pitch & 0xFFFF);
        me.viewYaw = (uint16_t)(view.yaw & 0xFFFF);
        // In control = movement not locked, and the game isn't moving the body itself. During scripted scenes
        // (e.g. the plane-crash intro) the body has no physics (PHYS_None) or follows a path (PHYS_Interpolating),
        // or "walks" with nothing under it before the scene starts.
        uint8_t phys = Rd<uint8_t>(pawn, F.physOff);
        bool hasBase = Rd<uint32_t>(pawn, F.baseOff) != 0;
        bool scripted = phys == 0 || phys == 9 || (phys == 2 && !hasBase);
        control = !scripted && !EngineReadBool(pc, F.killMove) && !EngineReadBool(pc, F.frozen);
        me.flags = STATE_IN_LEVEL | (control ? STATE_HAS_CONTROL : 0) | (EngineReadBool(pawn, F.crouched) ? STATE_CROUCHED : 0);
        BodyHeldWeapon(pawn, me.weapon, sizeof(me.weapon));
        BodyLocalActions(pawn, me.shots, me.casts, me.action);
        static std::string lastHeld = "?";
        if (lastHeld != me.weapon) { lastHeld = me.weapon; Log("World: I'm holding %s", me.weapon[0] ? me.weapon : "no weapon"); }
    }
    SessionPublishLocal(me);

    // ---- gathering ----
    if (control && !s_hadControl) { s_controlSince = now; Log("World: player has control in %s at (%.0f, %.0f, %.0f)", s_level.c_str(), me.loc.x, me.loc.y, me.loc.z); }
    if (!control && s_hadControl && pawn) Log("World: player lost control (cutscene or movement locked)");
    bool settled = control && now - s_controlSince > 1500;   // had control for 1.5 s (cutscene really over)
    static bool loggedSettled = false;
    if (!settled) loggedSettled = false;
    else if (!loggedSettled) {
        loggedSettled = true;
        static int chOff = EnginePropertyOffset(F.actor, "CollisionHeight"), crOff = EnginePropertyOffset(F.actor, "CollisionRadius");
        Log("World: settled - a host would send 'gather' now, at (%.0f, %.0f, %.0f); body half-height %.0f, radius %.0f, eye %.0f",
            me.loc.x, me.loc.y, me.loc.z, Rd<float>(pawn, chOff), Rd<float>(pawn, crOff), Rd<float>(pawn, F.eyeOff));
    }
    if (SessionActive() && SessionLocalSlot() == 0 && pawn) {
        static bool sentForThisControl = false;
        if (!control) sentForThisControl = false;
        if ((settled && !sentForThisControl) || SessionTakeRegather()) {
            GatherMsg g; g.id = ++s_gatherId; SetLevel(g.level, s_level.c_str()); g.loc = me.loc; g.yaw = me.viewYaw;
            SessionSendGather(g);
            sentForThisControl = true;
            Log("World: told everyone to gather (id %u)", g.id);
        }
    }
    GatherMsg g;
    while (SessionPopGather(g)) { s_pendingGather = g; s_hasPendingGather = true; }
    if (s_hasPendingGather && settled && pawn && SameLevel(s_pendingGather.level, s_level.c_str()) && s_pendingGather.id != s_lastGatherApplied) {
        ApplyGather(pc, pawn, s_pendingGather, SessionLocalSlot());
        s_hasPendingGather = false;
    }
    s_hadControl = control;


    // ---- echo test: send myself through the packet encoder, play it back 1 s later, 1.5 m to the side ----
    if (s_echo) {
        PktState pk = EncodeState(me);
        std::vector<unsigned char> bytes((unsigned char*)&pk, (unsigned char*)&pk + sizeof(pk));
        s_echoQueue.push_back({ now, bytes });
        while (!s_echoQueue.empty() && now - s_echoQueue.front().first >= 1000) {
            PlayerState st;
            if (DecodeState(s_echoQueue.front().second.data(), (uint32_t)s_echoQueue.front().second.size(), st)) {
                float yaw = st.viewYaw * kUnrealToRad;
                st.loc.x += -sinf(yaw) * 150; st.loc.y += cosf(yaw) * 150;
                s_echoState = st; s_echoRecv = now; s_echoHave = true;
            }
            s_echoQueue.pop_front();
        }
    }

    // ---- other players' bodies ----
    std::vector<RemotePlayer> remotes = SessionRemotes();
    if (s_echo && s_echoHave) remotes.push_back({ kEchoId, "Echo test", s_echoState, s_echoRecv });
    if (s_standReq && pawn) {
        s_standReq = 0;
        float y = me.viewYaw * kUnrealToRad + s_standAz * kPi / 180.0f;
        s_standLoc = { me.loc.x + cosf(y) * s_standD, me.loc.y + sinf(y) * s_standD, me.loc.z };
        s_standFace = y + kPi + s_standTurn * kPi / 180.0f;
        s_stand = s_standD > 0;
        if (!s_stand) { auto it = s_ghosts.find(kWalkerId); if (it != s_ghosts.end()) { if (GhostAlive(it->second)) GhostDestroy(it->second.actor); s_ghosts.erase(it); } }
        void* pc = LocalPlayerController();
        static void* setRot = ScriptFindFunction(EngineFindClass("Engine", "Controller"), "ClientSetRotation");
        if (pc && setRot) { ScriptParams p(setRot); p.set<Rot3>("NewRotation", Rot3{ 0, (int)(y / kUnrealToRad) & 0xFFFF, 0 }); ScriptCall(pc, setRot, p.data.data()); }
    }
    if (s_stand && s_walkerSpeed <= 0 && pawn) {
        PlayerState w;
        w.seq = s_seq; SetLevel(w.level, s_level.c_str()); w.flags = STATE_IN_LEVEL | STATE_HAS_CONTROL;
        w.loc = s_standLoc; w.vel = { 0, 0, 0 };
        w.viewYaw = (uint16_t)((int)(s_standFace / kUnrealToRad) & 0xFFFF);
        remotes.push_back({ kWalkerId, "Walker test", w, now });
    }
    if (s_walkerSpeed > 0 && pawn) {
        const float R = 150;
        if (!s_walkerCenterSet) {   // circle centred 4 m in front of me
            float y = me.viewYaw * kUnrealToRad;
            s_walkerCenter = { me.loc.x + cosf(y) * 300, me.loc.y + sinf(y) * 300, me.loc.z };
            s_walkerCenterSet = true;
        }
        s_walkerAngle += s_walkerSpeed / R * dt;
        PlayerState w;
        w.seq = s_seq; SetLevel(w.level, s_level.c_str()); w.flags = STATE_IN_LEVEL | STATE_HAS_CONTROL;
        w.loc = { s_walkerCenter.x + cosf(s_walkerAngle) * R, s_walkerCenter.y + sinf(s_walkerAngle) * R, s_walkerCenter.z };
        float tx = -sinf(s_walkerAngle), ty = cosf(s_walkerAngle);     // moving along the circle
        w.vel = { tx * s_walkerSpeed, ty * s_walkerSpeed, 0 };
        w.viewYaw = (uint16_t)((int)(atan2f(ty, tx) / kUnrealToRad) & 0xFFFF);
        remotes.push_back({ kWalkerId, "Walker test", w, now });
    }
    std::vector<NameTag> tags;
    for (auto& r : remotes) {
        bool same = pawn && (r.state.flags & STATE_IN_LEVEL) && SameLevel(r.state.level, s_level.c_str());
        bool stale = now - r.recvMs > 5000;
        if (same && !stale) {
            UpdateGhost(r.steamId, r.state, pawn, dt);
            Ghost& gh = s_ghosts[r.steamId];
            if (gh.actor) tags.push_back({ r.name, { gh.shown.x, gh.shown.y, gh.shown.z + 85 }, true });
        } else {
            auto it = s_ghosts.find(r.steamId);
            if (it != s_ghosts.end()) { if (GhostAlive(it->second)) GhostDestroy(it->second.actor); s_ghosts.erase(it); }
        }
    }
    for (auto it = s_ghosts.begin(); it != s_ghosts.end();) {     // players who left the session
        bool known = false;
        for (auto& r : remotes) known |= r.steamId == it->first;
        if (!known) { if (GhostAlive(it->second)) GhostDestroy(it->second.actor); it = s_ghosts.erase(it); }
        else ++it;
    }

    {
        std::vector<BodyGhost> ga;
        for (auto& g : s_ghosts) {
            if (!GhostAlive(g.second)) continue;
            BodyGhost b; b.actor = g.second.actor;
            for (auto& r : remotes) if (r.steamId == g.first) {
                b.weapon = r.state.weapon; b.pitch = r.state.viewPitch;
                b.shots = r.state.shots; b.casts = r.state.casts; b.reloading = (r.state.action & ACTION_RELOADING) != 0;
            }
            if (g.first == kWalkerId) {
                b.weapon = s_walkerWeapon; b.pitch = s_walkerPitch; b.shots = s_walkerShots; b.casts = s_walkerCasts;
                b.reloading = GetTickCount() < s_walkerReloadUntil;
            }
            ga.push_back(b);
        }
        BodySetGhosts(ga);
    }

    // ---- camera snapshot for the overlay ----
    CameraView cam;
    if (pawn) {
        cam.valid = true;
        cam.loc = me.loc;
        cam.loc.z += F.eyeOff > 0 ? Rd<float>(pawn, F.eyeOff) : 60.0f;
        cam.pitch = (int16_t)me.viewPitch * kUnrealToRad;
        cam.yaw = me.viewYaw * kUnrealToRad;
        float fov = F.fovOff > 0 ? Rd<float>(pc, F.fovOff) : 90.0f;
        cam.fovDeg = (fov > 10 && fov < 170) ? fov : 90.0f;
        RCamera rc;
        if (BodyCamera(rc)) {   // the camera the game really draws with (view bob, cutscenes, zoom)
            cam.loc = { rc.loc.x, rc.loc.y, rc.loc.z };
            cam.pitch = (int16_t)rc.pitch * kUnrealToRad; cam.yaw = rc.yaw * kUnrealToRad;
            cam.hfov = rc.hfov; cam.lock = rc.lock; cam.zoom = rc.zoom;
        }
    }
    std::lock_guard<std::mutex> l(s_tagMx);
    s_cam = cam;
    s_tags = tags;
}

void WorldGetTags(CameraView& cam, std::vector<NameTag>& tags) {
    std::lock_guard<std::mutex> l(s_tagMx);
    cam = s_cam;
    tags = s_tags;
}

void WorldToggleEcho() {
    s_echo = !s_echo;
    s_echoQueue.clear(); s_echoHave = false;
    if (!s_echo) {
        auto it = s_ghosts.find(kEchoId);
        if (it != s_ghosts.end()) { if (GhostAlive(it->second)) GhostDestroy(it->second.actor); s_ghosts.erase(it); }
    }
    Log("World: echo test player %s", s_echo ? "ON" : "OFF");
}

void WorldTestGather() {
    void* pc = LocalPlayerController();
    void* pawn = pc ? (void*)(uintptr_t)Rd<uint32_t>(pc, F.pawnOff) : nullptr;
    if (!pawn) { Log("World: gather test needs a player in a level"); return; }
    Vec3 loc = Rd<Vec3>(pawn, F.locOff);
    Rot3 view = Rd<Rot3>(pc, F.rotOff);
    float yaw = view.yaw * kUnrealToRad;
    GatherMsg g; g.id = 0xFFFF0000u + (s_gatherId++); SetLevel(g.level, s_level.c_str());
    (void)yaw;
    g.loc = loc;   // the pretend host stands where I am; as slot 1 I should end up ~1.4 m to its right
    g.yaw = (uint16_t)(view.yaw & 0xFFFF);
    Log("World: gather test - pretending a host where I stand says gather (I'm slot 1)");
    ApplyGather(pc, pawn, g, 1);
}

void WorldSetWalker(float speed, float startDeg) {
    s_walkerSpeed = speed; s_walkerCenterSet = false; s_walkerAngle = startDeg * kPi / 180.0f;
    if (speed <= 0) {
        auto it = s_ghosts.find(kWalkerId);
        if (it != s_ghosts.end()) { if (GhostAlive(it->second)) GhostDestroy(it->second.actor); s_ghosts.erase(it); }
    }
    Log("World: walker test speed %.0f", speed);
}

void WorldTestTravel(const char* url, bool asIfFromHost) {
    void* pc = LocalPlayerController();
    if (!pc) return;
    if (asIfFromHost) { Log("World: travel test - pretending the host went to %s", url); s_travelFollowed = url; FollowTravel(pc, url); }
    else { Log("World: travel test - starting a level change to %s myself", url); FollowTravel(pc, url); }
}

// ---------- level scripts (scripted sequences, cutscenes, boss intros) ----------
// When a player sets off a level script (walking into an area, using a switch...), the other games run the same
// script (found by its label). Cutscenes/boss intros also bring the other players to the one who set it off.
// A script that ran because of another player won't run again when this player sets off the same thing.
struct ScriptRefs {
    bool ok = false;
    void *scriptCls = nullptr, *onMessage = nullptr, *beginState = nullptr, *execFromExec = nullptr, *trigMsg = nullptr;
    int labelOff = -1, curMsgOff = -1, actionsOff = -1;
    BoolProp enabled, executing;
};
static ScriptRefs SR;
static bool s_runningRemote = false;

static std::string NameAt(void* obj, int off) {
    int idx = -1;
    if (!obj || off <= 0 || !EngineRead((uintptr_t)obj + off, &idx, 4) || idx < 0 || idx >= EngineNameCount()) return "";
    return EngineName(idx);
}

static bool InitScriptRefs() {
    if (SR.ok) return true;
    if (!EngineReady() || !InitFields()) return false;
    SR.scriptCls = EngineFindClass("Scripting", "Script");
    if (!SR.scriptCls) return false;
    SR.onMessage = ScriptFindFunction(SR.scriptCls, "onMessage");
    SR.execFromExec = ScriptFindFunction(SR.scriptCls, "executeFromExec");
    SR.trigMsg = ScriptFindFunction(SR.scriptCls, "triggeringMessage");
    for (int i = 0, n = EngineObjectCount(); i < n && !SR.beginState; ++i) {   // ExecuteScript state's BeginState
        void* o = EngineObject(i);
        if (o && EngineObjectName(o) == "BeginState" && EnginePath(o).find("ExecuteScript") != std::string::npos) SR.beginState = o;
    }
    SR.labelOff = EnginePropertyOffset(F.actor, "Label");
    SR.curMsgOff = EnginePropertyOffset(SR.scriptCls, "currentMessage");
    SR.actionsOff = EnginePropertyOffset(SR.scriptCls, "Actions");
    SR.enabled = EngineBoolProperty(SR.scriptCls, "enabled");
    SR.executing = EngineBoolProperty(SR.scriptCls, "bIsExecuting");
    SR.ok = SR.onMessage && SR.beginState && SR.execFromExec && SR.trigMsg && SR.labelOff > 0;
    static bool logged = false; if (SR.ok || !logged) { logged = true;
    Log("World: level script sharing %s (onMessage %d, BeginState %d, executeFromExec %d, Label %d, currentMessage %d, Actions %d)",
        SR.ok ? "ready" : "UNAVAILABLE", !!SR.onMessage, !!SR.beginState, !!SR.execFromExec, SR.labelOff, SR.curMsgOff, SR.actionsOff); }
    return SR.ok;
}

static bool HasCinematic(void* script) {
    struct { uintptr_t data; int num, max; } arr{};
    if (SR.actionsOff <= 0 || !EngineRead((uintptr_t)script + SR.actionsOff, &arr, sizeof(arr)) || !arr.data || arr.num <= 0 || arr.num > 512) return false;
    for (int i = 0; i < arr.num; ++i) {
        uintptr_t a = 0; EngineRead(arr.data + i * 4, &a, 4);
        if (!a) continue;
        std::string c = EngineObjectName(EngineObjectClass((void*)a));
        if (c == "ActionCinematicEnter" || c == "ActionDisablePlayerMovement" || c == "ActionPlayMovie") return true;
    }
    return false;
}

// Messages that only a player causes, and ones that also say who caused them (then it must be this player).
static bool PlayerOnlyMessage(const std::string& c) {
    static const char* k[] = { "MessageMoverPlayerBump", "MessageDoorButtonPressed", "MessageDoorKeypadUsed", "MessageKeypadContainerUsed",
        "MessagePlayerUsedObject", "MessagePlayerUsedMachine", "MessagePlayerFinishedUsingMachine", "MessagePlayerFinishedUsingObject",
        "MessageFuseReplaced", "MessagePlayerFinishedHacking", "MessageObjectPhotographed" };
    for (auto* x : k) if (c == x) return true;
    return false;
}
static bool InstigatorMessage(const std::string& c) {
    static const char* k[] = { "MessageTriggerVolumeEnter", "MessageTriggerVolumeExit", "MessageTrigger", "MessageTriggerEnter",
        "MessageTriggerExit", "MessageZoneEntered", "MessageZoneExited" };
    for (auto* x : k) if (c == x) return true;
    return false;
}

static void* LocalPawn() {
    void* pc = LocalPlayerController();
    return pc ? (void*)(uintptr_t)Rd<uint32_t>(pc, F.pawnOff) : nullptr;
}

static void OnScriptStarted(void* script) {
    ScriptParams tp(SR.trigMsg);
    void* msg = (tp.ok() && ScriptCall(script, SR.trigMsg, tp.data.data())) ? tp.get<void*>("ReturnValue") : nullptr;
    std::string label = NameAt(script, SR.labelOff);
    std::string cls = msg ? EngineObjectName(EngineObjectClass(msg)) : "none";
    bool share = false; std::string who;
    if (!s_runningRemote && msg && !label.empty()) {
        if (PlayerOnlyMessage(cls)) share = true;
        else if (InstigatorMessage(cls)) {
            void* mc = EngineObjectClass(msg);
            int io = EnginePropertyOffset(mc, "Instigator");   // names are stored once; Actor's "Instigator" came first
            if (io <= 0) io = EnginePropertyOffset(mc, "instigator");
            who = NameAt(msg, io);
            void* pawn = LocalPawn();
            std::string mine = pawn ? NameAt(pawn, SR.labelOff) : "";
            share = !who.empty() && (who == mine || who == "Player" || who == "ShockPlayer");
            if (!share) who += " vs mine " + mine;
        }
    }
    bool cine = HasCinematic(script);
    Log("World: script %s started by %s%s%s%s", label.c_str(), cls.c_str(), who.empty() ? "" : (" (" + who + ")").c_str(),
        cine ? " [cutscene]" : "", s_runningRemote ? " [from another player]" : (share ? " -> sharing" : ""));
    if (!share || !SessionActive()) return;
    ScriptMsg m;
    SetLevel(m.level, s_level.c_str());
    strncpy(m.label, label.c_str(), sizeof(m.label) - 1);
    strncpy(m.message, cls.c_str(), sizeof(m.message) - 1);
    if (void* pawn = LocalPawn()) m.loc = Rd<Vec3>(pawn, F.locOff);
    if (void* pc = LocalPlayerController()) m.yaw = (uint16_t)(Rd<Rot3>(pc, F.rotOff).yaw & 0xFFFF);
    m.cinematic = cine ? 1 : 0;
    if (IdentSafe(m.label, 63) && IdentSafe(m.message, 47)) SessionSendScript(m);
}

bool WorldOnProcessEvent(void* obj, void* func, void* parms) {
    if (EnemiesOnProcessEvent(obj, func, parms)) return true;
    if (!SR.ok) { static DWORD last = 0; if (GetTickCount() - last > 2000) { last = GetTickCount(); InitScriptRefs(); } if (!SR.ok) return false; }
    if (func == SR.beginState) { OnScriptStarted(obj); return false; }
    static void* pickupFn = nullptr; static bool pickupInit = false;
    if (!pickupInit) { pickupInit = true; void* sp = EngineFindClass("ShockGame", "ShockPlayer"); pickupFn = sp ? ScriptFindFunction(sp, "OnPickedUpInventoryItem") : nullptr; }
    if (func == pickupFn && obj == LocalPawn()) { OnLocalPickup(obj, parms); return false; }
    // picking things up by hand: using a pickup in the level, or taking items from a container
    static void *pickupCls = nullptr, *onUsed = nullptr, *collectSlot = nullptr, *collectAll = nullptr, *takeAll = nullptr; static bool handInit = false;
    if (!handInit) {
        handInit = true;
        pickupCls = EngineFindClass("ShockGame", "Pickup");
        onUsed = pickupCls ? ScriptFindFunction(pickupCls, "OnUsed") : nullptr;
        void* spc = EngineFindClass("ShockGame", "ShockPlayerController"), *sp = EngineFindClass("ShockGame", "ShockPlayer");
        collectSlot = spc ? ScriptFindFunction(spc, "CollectContainerItemInSlot") : nullptr;
        collectAll = spc ? ScriptFindFunction(spc, "CollectAllContainerItems") : nullptr;
        takeAll = sp ? ScriptFindFunction(sp, "TakeAll") : nullptr;
    }
    if (func && (func == onUsed || func == collectSlot || func == collectAll || func == takeAll)) s_lastHandPickup = GetTickCount();
    if (func == SR.onMessage && !s_remoteDone.empty()) {
        void* msg = nullptr; EngineRead((uintptr_t)parms, &msg, 4);
        if (!msg) return false;
        std::string key = NameAt(obj, SR.labelOff) + "|" + EngineObjectName(EngineObjectClass(msg));
        if (s_remoteDone.count(key)) { Log("World: script %s already ran for another player - not running it again", key.c_str()); return true; }
    }
    return false;
}

static std::string StateName(void* o) {
    static void* fn = ScriptFindFunction(EngineFindClass("Core", "Object"), "GetStateName");
    ScriptParams p(fn);
    if (!p.ok() || !ScriptCall(o, fn, p.data.data())) return "?";
    return EngineName(p.get<int>("ReturnValue"));
}

static void* FindScript(const std::string& label) {
    auto it = s_scriptByLabel.find(label);
    if (it != s_scriptByLabel.end() && EngineObject(s_scriptIdx[label]) == it->second) return it->second;
    for (int i = 0, n = EngineObjectCount(); i < n; ++i) {
        void* o = EngineObject(i);
        if (!o || !EngineIsA(o, SR.scriptCls) || !EngineIsInstance(o)) continue;
        if (EngineLevelName(o) != s_level) continue;
        if (NameAt(o, SR.labelOff) == label) { s_scriptByLabel[label] = o; s_scriptIdx[label] = i; return o; }
    }
    return nullptr;
}

static void ApplyRemoteScript(void* pc, void* pawn, const ScriptMsg& m) {
    if (!SR.ok || !SameLevel(m.level, s_level.c_str())) { Log("World: another player set off script %s in %s (not my level)", m.label, m.level); return; }
    void* script = FindScript(m.label);
    if (!script) { Log("World: another player set off script %s - not found here", m.label); return; }
    s_remoteDone.insert(std::string(m.label) + "|" + m.message);
    if (m.cinematic && pawn && Dist(Rd<Vec3>(pawn, F.locOff), m.loc) > 1125) {   // > 15 m away: come along
        GatherMsg g; g.id = 0xFFFE0000u + (++s_gatherId); SetLevel(g.level, s_level.c_str()); g.loc = m.loc; g.yaw = m.yaw;
        Log("World: cutscene/boss fight %s started by another player - moving there", m.label);
        ApplyGather(pc, pawn, g, SessionLocalSlot() > 0 ? SessionLocalSlot() : 1);
    }
    if (SR.enabled.ok() && !EngineReadBool(script, SR.enabled)) { Log("World: script %s is switched off here - skipped", m.label); return; }
    if (SR.executing.ok() && EngineReadBool(script, SR.executing)) { Log("World: script %s is already running here", m.label); return; }
    unsigned char none[16] = {};
    s_runningRemote = true;
    bool ok = ScriptCall(script, SR.execFromExec, none);
    s_runningRemote = false;
    Log("World: ran script %s for another player (%s; running now %d, state %s)", m.label, ok ? "ok" : "failed",
        SR.executing.ok() ? (int)EngineReadBool(script, SR.executing) : -1, StateName(script).c_str());
}

void WorldTestScript(const char* label) {
    ScriptMsg m; SetLevel(m.level, s_level.c_str()); strncpy(m.label, label, sizeof(m.label) - 1); strncpy(m.message, "MessageTriggerVolumeEnter", sizeof(m.message) - 1);
    void* pawn = LocalPawn(); if (pawn) m.loc = Rd<Vec3>(pawn, F.locOff);
    ApplyRemoteScript(LocalPlayerController(), pawn, m);
}

// Dev: list this level's trigger volumes (label + centre) to coop\volumes.txt, or move the player into one.
void WorldDevVolumes(const char* moveInto) {
    InitScriptRefs();
    void* volCls = EngineFindClass("Engine", "Volume");
    FILE* f = nullptr;
    if (!moveInto) { wchar_t path[MAX_PATH]; swprintf_s(path, L"%svolumes.txt", ModFolder()); f = _wfopen(path, L"w"); }
    for (int i = 0, n = EngineObjectCount(); i < n; ++i) {
        void* o = EngineObject(i);
        if (!o || !volCls || !EngineIsA(o, volCls) || !EngineIsInstance(o) || EngineLevelName(o) != s_level) continue;
        std::string label = NameAt(o, SR.labelOff);
        Vec3 c = Rd<Vec3>(o, F.locOff);
        if (f) fprintf(f, "%s %s (%.0f, %.0f, %.0f)\n", EngineObjectName(EngineObjectClass(o)).c_str(), label.c_str(), c.x, c.y, c.z);
        if (moveInto && label == moveInto) {
            void* pawn = LocalPawn();
            ScriptParams p(ScriptFindFunction(F.actor, "SetLocation"));
            p.set<Vec3>("NewLocation", c);
            bool ok = pawn && CallActor(pawn, "SetLocation", p) && p.get<int>("ReturnValue");
            Log("World: dev - moved into volume %s at (%.0f, %.0f, %.0f): %s", moveInto, c.x, c.y, c.z, ok ? "ok" : "blocked");
            return;
        }
    }
    if (f) { fclose(f); Log("World: dev - wrote volumes.txt"); }
    else Log("World: dev - volume %s not found", moveInto);
}

// ---------- shared quest items ----------
// Quest items and audio diaries one player picks up are given to everyone (through the game's own scripted
// "give items to player" action, so each game's quest scripts react as if picked up there).
static bool s_givingRemote = false;

static bool ClassIsChildOf(void* cls, void* parent) {
    for (int d = 0; cls && d < 64; ++d) {
        if (cls == parent) return true;
        uintptr_t sup = 0; EngineRead((uintptr_t)cls + Engine().structSuper, &sup, 4); cls = (void*)sup;
    }
    return false;
}

// Audio diaries are shared only when picked up by hand (a pickup in the level, or taken from a container):
// radio messages are QuestLogs too, but scripts hand them out, and those scripts are shared already.

static bool IsQuestLog(void* cls) {
    static void* questLog = EngineFindClass("ShockGame", "QuestLog");
    return questLog && ClassIsChildOf(cls, questLog);
}

static bool SharedItemClass(void* cls) {
    static void* questItem = EngineFindClass("ShockGame", "QuestItem");
    if (!cls) return false;
    return (questItem && ClassIsChildOf(cls, questItem)) || IsQuestLog(cls);
}

static void OnLocalPickup(void* pawn, void* parms) {
    struct { void* cls; int amount; } p{};
    EngineRead((uintptr_t)parms, &p, sizeof(p));
    if (!p.cls || p.amount <= 0) return;
    std::string name = EngineObjectName(p.cls), pkg = EngineLevelName(p.cls);
    bool shareable = SharedItemClass(p.cls) && (!IsQuestLog(p.cls) || GetTickCount() - s_lastHandPickup < 3000);
    bool settled = s_hadControl && GetTickCount() - s_controlSince > 3000;   // not the carried items restored at level start
    Log("World: picked up %s.%s x%d%s", pkg.c_str(), name.c_str(), p.amount,
        s_givingRemote ? " (given for another player)" : (shareable && settled ? " -> sharing" : ""));
    if (s_givingRemote || !shareable || !settled || !SessionActive()) return;
    ItemMsg m;
    strncpy(m.package, pkg.c_str(), sizeof(m.package) - 1);
    strncpy(m.itemClass, name.c_str(), sizeof(m.itemClass) - 1);
    m.amount = p.amount;
    if (IdentSafe(m.package, 47) && IdentSafe(m.itemClass, 63)) SessionSendItem(m);
}

static bool GiveItem(const ItemMsg& m, bool devAnyClass) {
    void* cls = EngineFindClass(m.package, m.itemClass);
    if (!cls || (!devAnyClass && !SharedItemClass(cls))) { Log("World: another player's item %s.%s isn't known here", m.package, m.itemClass); return false; }
    static void* giverCls = EngineFindClass("ShockGame", "ActionGiveItemsToPlayer");
    static void* actionCls = EngineFindClass("Scripting", "Action");
    void* giver = nullptr;
    for (int i = 0, n = EngineObjectCount(); i < n && !giver; ++i) {
        void* o = EngineObject(i);
        if (o && giverCls && EngineObjectClass(o) == giverCls && EngineIsInstance(o)) giver = o;
    }
    if (!giver) { Log("World: no way to give items in this level (no give action)"); return false; }
    int clsOff = EnginePropertyOffset(giverCls, "ItemClass"), sizeOff = EnginePropertyOffset(giverCls, "StackSize");
    int parentOff = EnginePropertyOffset(actionCls, "parentScript");
    void* fn = ScriptFindFunction(giverCls, "execute");
    if (clsOff <= 0 || sizeOff <= 0 || parentOff <= 0 || !fn) return false;
    uintptr_t oldCls = 0, oldParent = 0; int oldSize = 0;
    EngineRead((uintptr_t)giver + clsOff, &oldCls, 4); EngineRead((uintptr_t)giver + sizeOff, &oldSize, 4); EngineRead((uintptr_t)giver + parentOff, &oldParent, 4);
    if (!oldParent) {   // the action needs a script to belong to; use any script of this level
        for (int i = 0, n = EngineObjectCount(); i < n && !oldParent; ++i) {
            void* o = EngineObject(i);
            if (o && SR.scriptCls && EngineIsA(o, SR.scriptCls) && EngineIsInstance(o) && EngineLevelName(o) == s_level) {
                uintptr_t sp = (uintptr_t)o; EngineWrite((uintptr_t)giver + parentOff, &sp, 4); oldParent = 0; break;
            }
        }
    }
    uintptr_t newCls = (uintptr_t)cls; int amount = m.amount;
    EngineWrite((uintptr_t)giver + clsOff, &newCls, 4); EngineWrite((uintptr_t)giver + sizeOff, &amount, 4);
    ScriptParams p(fn);
    s_givingRemote = true;
    bool ok = ScriptCall(giver, fn, p.data.empty() ? nullptr : p.data.data());
    s_givingRemote = false;
    EngineWrite((uintptr_t)giver + clsOff, &oldCls, 4); EngineWrite((uintptr_t)giver + sizeOff, &oldSize, 4);
    EngineWrite((uintptr_t)giver + parentOff, &oldParent, 4);
    Log("World: received %s x%d from another player (%s)", m.itemClass, m.amount, ok ? "ok" : "failed");
    return ok;
}

void WorldTestGive(const char* pkg, const char* cls, int amount) {
    ItemMsg m; strncpy(m.package, pkg, sizeof(m.package) - 1); strncpy(m.itemClass, cls, sizeof(m.itemClass) - 1); m.amount = amount;
    GiveItem(m, true);   // dev test: any class (e.g. a weapon)
}

void WorldDevItemClasses() {
    wchar_t path[MAX_PATH]; swprintf_s(path, L"%sitem_classes.txt", ModFolder());
    FILE* f = _wfopen(path, L"w"); if (!f) return;
    static void* classCls = EngineFindClass("Core", "Class");
    int n = 0;
    for (int i = 0, c = EngineObjectCount(); i < c; ++i) {
        void* o = EngineObject(i);
        if (!o || EngineObjectClass(o) != classCls || !SharedItemClass(o)) continue;
        uintptr_t sup = 0; EngineRead((uintptr_t)o + Engine().structSuper, &sup, 4);
        fprintf(f, "%s.%s (parent %s)\n", EngineLevelName(o).c_str(), EngineObjectName(o).c_str(), sup ? EngineObjectName((void*)sup).c_str() : "?");
        ++n;
    }
    fclose(f);
    Log("World: dev - %d shared item classes in item_classes.txt", n);
}
