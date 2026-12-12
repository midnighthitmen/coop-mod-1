// Enemy sync. The host's game owns the enemies:
//  - Host: numbers every enemy (AI) in the level, tells everyone what it is (class, label) and, 5 times a second,
//    where it is, its health and whether it's alive / fighting.
//  - Client: links its own enemies to the host's (same class + label, nearest), spawns a copy of any the host has
//    and it doesn't (BioShock keeps spawning splicers at random), removes its own extras. Health only goes down and
//    deaths count everywhere: damage a client deals is sent to the host; the host's health/deaths are copied.
//    An enemy that isn't fighting is moved to where the host's one is, so the worlds don't drift apart.
// Each game still runs its own enemy AI (natural animation and attacks); only who exists, health, deaths and calm
// positions are shared for now.
// Game thread only.
#include <windows.h>
#include <cstdio>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <set>
#include "enemies.h"
#include "engine.h"
#include "script.h"
#include "session.h"
#include "protocol.h"
#include "log.h"

namespace {

constexpr uint8_t kStimulusScripted = 36;   // DamageStimulusType STIMULUS_Scripted (Engine.DamageStimuliSet)

struct EF {
    bool ok = false;
    void *actor = nullptr, *shockAI = nullptr, *shockPawn = nullptr, *levelInfo = nullptr;
    int locOff = -1, rotOff = -1, physOff = -1, labelOff = -1, levelOff = -1, spawnMgrOff = -1, ownerOff = -1, instigatorOff = -1,
        pawnOff = -1;
    void *fnGetHealth = nullptr, *fnTarget = nullptr, *fnScriptedDamage = nullptr, *fnSetLocation = nullptr,
         *fnSetRotation = nullptr, *fnDestroy = nullptr, *fnSpawnScripted = nullptr;
    int nameOnDamaged = -1, nameOnKilled = -1, namePreSave = -1;
};
EF E;

bool Init() {
    if (E.ok) return true;
    static DWORD lastTry = 0;
    if (GetTickCount() - lastTry < 2000) return false;
    lastTry = GetTickCount();
    E.actor = EngineFindClass("Engine", "Actor");
    E.shockPawn = EngineFindClass("ShockGame", "ShockPawn");
    E.shockAI = EngineFindClass("ShockAI", "ShockAI");
    E.levelInfo = EngineFindClass("Engine", "LevelInfo");
    void* controller = EngineFindClass("Engine", "Controller");
    void* spawnMgr = EngineFindClass("ShockAI", "SpawningManager");
    if (!E.actor || !E.shockAI || !E.shockPawn || !E.levelInfo || !controller) return false;
    E.locOff = EnginePropertyOffset(E.actor, "Location");
    E.rotOff = EnginePropertyOffset(E.actor, "Rotation");
    E.physOff = EnginePropertyOffset(E.actor, "Physics");
    E.labelOff = EnginePropertyOffset(E.actor, "Label");
    E.levelOff = EnginePropertyOffset(E.actor, "Level");
    E.ownerOff = EnginePropertyOffset(E.actor, "Owner");
    E.instigatorOff = EnginePropertyOffset(E.actor, "Instigator");
    E.spawnMgrOff = EnginePropertyOffset(E.levelInfo, "SpawningManager");
    E.pawnOff = EnginePropertyOffset(controller, "Pawn");
    E.fnGetHealth = ScriptFindFunction(E.shockPawn, "GetHealth");
    E.fnTarget = ScriptFindFunction(E.shockAI, "GetAttackTarget");
    E.fnScriptedDamage = ScriptFindFunction(E.shockPawn, "TakeScriptedDamage");
    E.fnSetLocation = ScriptFindFunction(E.actor, "SetLocation");
    E.fnSetRotation = ScriptFindFunction(E.actor, "SetRotation");
    E.fnDestroy = ScriptFindFunction(E.actor, "Destroy");
    E.fnSpawnScripted = spawnMgr ? ScriptFindFunction(spawnMgr, "SpawnScriptedAI") : nullptr;
    E.nameOnDamaged = NameIndex("OnDamaged");
    E.nameOnKilled = NameIndex("OnKilled");
    E.namePreSave = NameIndex("PreLevelSave");
    E.ok = E.locOff > 0 && E.rotOff > 0 && E.labelOff > 0 && E.fnGetHealth && E.fnScriptedDamage && E.fnSetLocation;
    Log("Enemies: fields %s (target fn %d, spawn fn %d, spawn manager %d, owner %d, instigator %d)", E.ok ? "ready" : "MISSING",
        E.fnTarget != nullptr, E.fnSpawnScripted != nullptr, E.spawnMgrOff, E.ownerOff, E.instigatorOff);
    return E.ok;
}

template <class T> T Rd(void* obj, int off) { T v{}; if (obj && off > 0) EngineRead((uintptr_t)obj + off, &v, sizeof(T)); return v; }
void* RdPtr(void* obj, int off) { return (void*)(uintptr_t)Rd<uint32_t>(obj, off); }
std::string NameAt(void* obj, int off) { int idx = Rd<int>(obj, off); return idx > 0 ? EngineName(idx) : ""; }
int ObjIndex(void* o) { int idx = -1; EngineRead((uintptr_t)o + Engine().objIndex, &idx, 4); return idx; }
bool Alive(void* actor, int index) { return actor && EngineObject(index) == actor; }
float Dist(const Vec3& a, const Vec3& b) { float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z; return sqrtf(dx * dx + dy * dy + dz * dz); }

template <class R> bool Call0(void* obj, void* fn, R& out) {
    if (!fn || !obj) return false;
    ScriptParams p(fn);
    if (!p.ok() || !ScriptCall(obj, fn, p.data.data())) return false;
    out = p.get<R>("ReturnValue");
    return true;
}
float Health(void* ai) { float hp = 0; Call0(ai, E.fnGetHealth, hp); return hp; }
void* Target(void* ai) { void* t = nullptr; Call0(ai, E.fnTarget, t); return t; }

bool g_applying = false;   // we're changing an enemy ourselves: don't report it as the player's doing

void ScriptedDamage(void* ai, float amount) {
    ScriptParams p(E.fnScriptedDamage);
    if (!p.ok()) return;
    p.set<uint8_t>("DamageType", kStimulusScripted);
    p.set<float>("DamageAmount", amount);
    p.set<float>("DamageChance", 1.0f);
    g_applying = true;
    ScriptCall(ai, E.fnScriptedDamage, p.data.data());
    g_applying = false;
}

bool SetLoc(void* a, const Vec3& v) {
    ScriptParams p(E.fnSetLocation);
    p.set<Vec3>("NewLocation", v);
    return p.ok() && ScriptCall(a, E.fnSetLocation, p.data.data()) && p.get<int>("ReturnValue");
}
void SetYaw(void* a, uint16_t yaw) {
    if (!E.fnSetRotation) return;
    Rot3 r = Rd<Rot3>(a, E.rotOff); r.yaw = yaw;
    ScriptParams p(E.fnSetRotation);
    p.set<Rot3>("NewRotation", r);
    if (p.ok()) ScriptCall(a, E.fnSetRotation, p.data.data());
}

std::set<void*> g_dummySet;   // stand-in pawns for other players (never treated as enemies)

bool IsScout(void* o) { std::string c = EngineObjectName(EngineObjectClass(o)); return c.find("Scout") != std::string::npos; }

// every AI (enemy, turret, camera, security bot, Big Daddy, Little Sister) in my level
std::vector<void*> ScanLevel(const std::string& level) {
    std::vector<void*> out;
    for (int i = 0, n = EngineObjectCount(); i < n; i++) {
        void* o = EngineObject(i);
        if (!o || !EngineIsA(o, E.shockAI) || !EngineIsInstance(o) || IsScout(o) || g_dummySet.count(o)) continue;
        if (EngineLevelName(o) != level) continue;
        out.push_back(o);
    }
    return out;
}

// could my player see this spot? (nothing solid between my eyes and the body's middle/head)
bool Seen(void* pawn, const Vec3& at) {
    static void* fastTrace = ScriptFindFunction(E.actor, "FastTrace");
    if (!fastTrace) return true;
    Vec3 eye = Rd<Vec3>(pawn, E.locOff); eye.z += 60;
    for (float up : { 0.0f, 50.0f }) {
        ScriptParams p(fastTrace);
        Vec3 t = at; t.z += up;
        p.set<Vec3>("TraceEnd", t); p.set<Vec3>("TraceStart", eye);
        if (!p.ok() || !ScriptCall(pawn, fastTrace, p.data.data()) || p.get<int>("ReturnValue")) return true;
    }
    return false;
}

void* LocalPawn(void* pc) { return pc ? RdPtr(pc, E.pawnOff) : nullptr; }

// did my player cause this? (the shooter, or a projectile/fire/trap they own)
bool CausedBy(void* damager, void* pawn) {
    for (int d = 0; damager && d < 4; ++d) {
        if (damager == pawn) return true;
        void* inst = RdPtr(damager, E.instigatorOff);
        if (inst == pawn && pawn) return true;
        damager = RdPtr(damager, E.ownerOff);
    }
    return false;
}


// can 'from' (an enemy or my player) see this spot?
bool SeenFrom(void* from, const Vec3& at, float eyeUp) {
    static void* fastTrace = ScriptFindFunction(E.actor, "FastTrace");
    if (!fastTrace || !from) return true;
    Vec3 eye = Rd<Vec3>(from, E.locOff); eye.z += eyeUp;
    Vec3 t = at; t.z += 40;
    ScriptParams p(fastTrace);
    p.set<Vec3>("TraceEnd", t); p.set<Vec3>("TraceStart", eye);
    return !p.ok() || !ScriptCall(from, fastTrace, p.data.data()) || p.get<int>("ReturnValue");
}

void CallNoArgs(void* obj, void* fn) {
    if (!obj || !fn) return;
    ScriptParams p(fn);
    unsigned char pad[64] = {};
    ScriptCall(obj, fn, p.ok() ? p.data.data() : pad);
}

void OrderAttack(void* ai, void* target) {
    static void* fn = ScriptFindFunction(E.shockAI, "ScriptedAttackTarget");
    if (!fn || !ai || !target) return;
    ScriptParams p(fn);
    p.set<void*>("Target", target);
    if (p.ok()) ScriptCall(ai, fn, p.data.data());
}

void* AggressorClass() { static void* c = EngineFindClass("ShockAI", "Aggressor"); return c; }

// Spawn an AI the way level scripts do (at my player, then moved to 'at').
void* SpawnAI(void* pawn, void* cls, int labelName, const Vec3& at, uint16_t yaw) {
    if (!E.fnSpawnScripted || !pawn || !cls) return nullptr;
    void* level = RdPtr(pawn, E.levelOff);
    void* mgr = level ? RdPtr(level, E.spawnMgrOff) : nullptr;
    int spot = NameIndex(NameAt(pawn, E.labelOff).c_str());
    if (!mgr || spot <= 0) return nullptr;
    ScriptParams p(E.fnSpawnScripted);
    if (!p.ok()) return nullptr;
    p.set<void*>("AIClass", cls);
    p.set<int>("SpawnLocationLabel", spot);
    p.set<int>("AILabel", labelName > 0 ? labelName : 0);
    p.set<uint32_t>("bCorpseCanBeRemoved", 1);
    p.set<uint32_t>("bForceSpawn", 1);
    g_applying = true;
    bool ok = ScriptCall(mgr, E.fnSpawnScripted, p.data.data());
    g_applying = false;
    void* ai = ok ? p.get<void*>("ReturnValue") : nullptr;
    if (ai) { SetLoc(ai, at); SetYaw(ai, yaw); }
    return ai;
}

// ---------- stand-ins: an invisible, unhurtable splicer with its AI off where each other player is, so enemies
// in my game can be told to attack that player (what you see is still the player's own stand-in body) ----------
struct Dummy { int slot = -1; void* actor = nullptr; int index = -1; Vec3 pos; DWORD seen = 0, nextTry = 0; };
std::map<uint64_t, Dummy> g_dummies;
bool g_showDummies = false;
struct FakeRemote { bool on = false; Vec3 loc; } g_fake;   // dev: a pretend player in slot 1

void SetupDummy(void* d) {
    static void* fnDisable = ScriptFindFunction(E.shockAI, "DisableAI");
    static void* fnInv = ScriptFindFunction(E.shockPawn, "SetInvincible");
    static void* fnCol = ScriptFindFunction(E.actor, "SetCollision");
    static BoolProp hidden = EngineBoolProperty(E.actor, "bHidden");
    CallNoArgs(d, fnDisable);
    if (fnInv) { ScriptParams p(fnInv); p.set<uint32_t>("inInvincible", 1); if (p.ok()) ScriptCall(d, fnInv, p.data.data()); }
    if (fnCol) {   // bullets still hit it (so enemies' shots stop there), but it never blocks anyone's way
        ScriptParams p(fnCol);
        p.set<uint32_t>("NewColActors", 1); p.set<uint32_t>("NewBlockActors", 0); p.set<uint32_t>("NewBlockPlayers", 0);
        if (p.ok()) ScriptCall(d, fnCol, p.data.data());
    }
    if (hidden.ok() && !g_showDummies) {
        uint32_t w = 0; EngineRead((uintptr_t)d + hidden.offset, &w, 4); w |= hidden.mask; EngineWrite((uintptr_t)d + hidden.offset, &w, 4);
    }
}

void DestroyActor(void* a) {
    if (!E.fnDestroy || !a) return;
    ScriptParams p(E.fnDestroy);
    g_applying = true;
    if (p.ok()) ScriptCall(a, E.fnDestroy, p.data.data());
    g_applying = false;
}

void UpdateDummies(void* pawn, const std::string& level, DWORD now) {
    struct Want { uint64_t id; int slot; Vec3 loc; };
    std::vector<Want> want;
    for (auto& r : SessionRemotes())
        if (r.slot >= 0 && SameLevel(r.state.level, level.c_str()) && (r.state.flags & STATE_IN_LEVEL) && now - r.recvMs < 5000)
            want.push_back({ r.steamId, r.slot, r.state.loc });
    if (g_fake.on) want.push_back({ 2, 1, g_fake.loc });
    void* cls = nullptr;
    for (auto& w : want) {
        Dummy& d = g_dummies[w.id];
        d.slot = w.slot; d.seen = now;
        if (!Alive(d.actor, d.index)) {
            if (d.actor) { g_dummySet.erase(d.actor); d.actor = nullptr; }
            if (now < d.nextTry || !pawn) continue;
            d.nextTry = now + 5000;
            if (!cls) for (void* a : ScanLevel(level)) if (EngineIsA(a, AggressorClass())) { cls = EngineObjectClass(a); break; }
            if (!cls) continue;   // no splicers in this level: nothing needs to attack anyone
            void* a = SpawnAI(pawn, cls, 0, w.loc, 0);
            if (!a) continue;
            d.actor = a; d.index = ObjIndex(a); d.pos = w.loc;
            g_dummySet.insert(a);
            SetupDummy(a);
            Log("Enemies: stand-in target for player %d ready (%s)", w.slot, EngineObjectName(a).c_str());
        } else if (Dist(d.pos, w.loc) > 8) {
            SetLoc(d.actor, w.loc);
            d.pos = w.loc;
        }
    }
    for (auto it = g_dummies.begin(); it != g_dummies.end();) {
        if (it->second.seen == now) { ++it; continue; }
        if (Alive(it->second.actor, it->second.index)) DestroyActor(it->second.actor);
        g_dummySet.erase(it->second.actor);
        Log("Enemies: stand-in target for player %d removed", it->second.slot);
        it = g_dummies.erase(it);
    }
}

void* DummyForSlot(int slot) {
    for (auto& kv : g_dummies) if (kv.second.slot == slot && Alive(kv.second.actor, kv.second.index)) return kv.second.actor;
    return nullptr;
}
int DummySlot(void* a) {
    for (auto& kv : g_dummies) if (kv.second.actor == a) return kv.second.slot;
    return -1;
}

int g_devSlot = 1;   // the slot I pretend to be in a playback test
int MySlot() { return SessionActive() ? SessionLocalSlot() : g_devSlot; }

void ClearDummies() {
    for (auto& kv : g_dummies) if (Alive(kv.second.actor, kv.second.index)) DestroyActor(kv.second.actor);
    g_dummies.clear(); g_dummySet.clear();
}

// ---------- dev: record what a host sends / play it back as a client ----------
FILE* g_rec = nullptr; DWORD g_recStart = 0;
struct RecPkt { DWORD at; std::vector<unsigned char> bytes; };
std::vector<RecPkt> g_play; size_t g_playPos = 0; DWORD g_playStart = 0; bool g_playing = false;

std::string CoopPath(const char* file) {
    char buf[MAX_PATH]; GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string p(buf); p = p.substr(0, p.find_last_of("\\/") + 1);
    return p + "coop\\" + file;
}

void Send(const void* data, size_t n, bool unreliable) {
    SessionSendEnemy(data, n, unreliable);
    if (g_rec) {
        DWORD at = GetTickCount() - g_recStart; uint32_t len = (uint32_t)n;
        fwrite(&at, 4, 1, g_rec); fwrite(&len, 4, 1, g_rec); fwrite(data, 1, n, g_rec);
    }
}

// ---------- host ----------
struct HostEnemy { void* actor; int index; EnemyInfo info; void* ordered = nullptr; DWORD lastOrder = 0; };
std::vector<HostEnemy> g_host;
uint16_t g_nextId = 1;
DWORD g_hostScan = 0, g_hostSend = 0, g_hostInfo = 0;
uint32_t g_stateSeq = 0;

EnemyInfo Describe(void* ai, uint16_t id, const std::string& level) {
    EnemyInfo m; m.id = id;
    SetLevel(m.level, level.c_str());
    void* cls = EngineObjectClass(ai);
    strncpy(m.package, EngineObjectName(EngineObjectOuter(cls)).c_str(), sizeof(m.package) - 1);
    strncpy(m.cls, EngineObjectName(cls).c_str(), sizeof(m.cls) - 1);
    strncpy(m.label, NameAt(ai, E.labelOff).c_str(), sizeof(m.label) - 1);
    return m;
}

void HostApplyHit(const EnemyHit& h, const std::string& level) {
    if (level != h.level) return;
    for (auto& e : g_host) {
        if (e.info.id != h.id) continue;
        if (!Alive(e.actor, e.index)) return;
        float hp = Health(e.actor);
        if (hp <= 0) return;
        if (h.killed == 2) {   // it noticed that player in their game: attack them here too, if it's not busy
            void* d = DummyForSlot(h.slot);
            if (d && !Target(e.actor)) { OrderAttack(e.actor, d); e.ordered = d; e.lastOrder = GetTickCount(); Log("Enemies: %s #%u noticed player %d", e.info.cls, h.id, h.slot); }
            return;
        }
        float dmg = h.killed ? hp + 1000.0f : h.damage;
        Log("Enemies: another player %s %s #%u (%.0f -> %.0f)", h.killed ? "killed" : "hurt", e.info.cls, h.id, hp, hp - dmg);
        ScriptedDamage(e.actor, dmg);
        return;
    }
}


// Host: enemies only notice this game's own player by themselves. Point them at the other players too:
// a calm splicer that can see another player close by goes for them; a fighting one switches to a player who is
// much closer; an order the AI dropped is repeated while that player is still in sight.
void Direct(void* myPawn, DWORD now) {
    struct Cand { void* a; Vec3 p; };
    std::vector<Cand> cands;
    if (myPawn) cands.push_back({ myPawn, Rd<Vec3>(myPawn, E.locOff) });
    for (auto& kv : g_dummies) if (Alive(kv.second.actor, kv.second.index)) cands.push_back({ kv.second.actor, kv.second.pos });
    for (auto& e : g_host) {
        if (!Alive(e.actor, e.index) || !EngineIsA(e.actor, AggressorClass()) || Health(e.actor) <= 0) continue;
        Vec3 el = Rd<Vec3>(e.actor, E.locOff);
        void* cur = Target(e.actor);
        const Cand* best = nullptr; float bestD = 1e9f, curD = 1e9f;
        for (auto& c : cands) {
            float d = Dist(el, c.p);
            if (c.a == cur) curD = d;
            if (d < bestD && d < 2500 && SeenFrom(e.actor, c.p, 50)) { bestD = d; best = &c; }
        }
        void* order = nullptr;
        if (!cur) {
            if (e.ordered && DummySlot(e.ordered) >= 0 && now - e.lastOrder > 3000) {
                for (auto& c : cands) if (c.a == e.ordered && Dist(el, c.p) < 2500 && SeenFrom(e.actor, c.p, 50)) order = c.a;
            }
            if (!order && best && best->a != myPawn && bestD < 900) order = best->a;
        } else if ((cur == myPawn || DummySlot(cur) >= 0) && best && best->a != cur && bestD < 0.6f * curD && now - e.lastOrder > 4000) {
            order = best->a;
        }
        if (!order) continue;
        OrderAttack(e.actor, order);
        e.ordered = order; e.lastOrder = now;
        int slot = order == myPawn ? 0 : DummySlot(order);
        Log("Enemies: %s #%u -> attack player %d (%.0f units)", e.info.cls, e.info.id, slot, Dist(el, Rd<Vec3>(order, E.locOff)));
    }
}

void HostTick(void* pc, const std::string& level, DWORD now) {
    std::vector<unsigned char> pkt;
    while (SessionPopEnemy(pkt)) {
        EnemyHit h;
        if (DecodeEnemyHit(pkt.data(), (uint32_t)pkt.size(), h)) HostApplyHit(h, level);
    }
    if (now - g_hostScan >= 1000) {
        g_hostScan = now;
        g_host.erase(std::remove_if(g_host.begin(), g_host.end(), [](const HostEnemy& e) { return !Alive(e.actor, e.index); }), g_host.end());
        for (void* ai : ScanLevel(level)) {
            bool known = false;
            for (auto& e : g_host) if (e.actor == ai) { known = true; break; }
            if (known) continue;
            HostEnemy e; e.actor = ai; e.index = ObjIndex(ai); e.info = Describe(ai, g_nextId++, level);
            g_host.push_back(e);
            PktEnemyInfo pk = EncodeEnemyInfo(e.info);
            Send(&pk, sizeof(pk), false);
        }
    }
    if (now - g_hostInfo >= 10000) {   // repeat, for players who just joined or arrived in this level
        g_hostInfo = now;
        for (auto& e : g_host) { PktEnemyInfo pk = EncodeEnemyInfo(e.info); Send(&pk, sizeof(pk), false); }
    }
    void* myPawn = LocalPawn(pc);
    UpdateDummies(myPawn, level, now);
    static DWORD lastDirect = 0;
    if (now - lastDirect >= 500 && !g_dummies.empty()) { lastDirect = now; Direct(myPawn, now); }
    if (now - g_hostSend < 200) return;
    g_hostSend = now;
    std::vector<EnemyEntry> all;
    for (auto& e : g_host) {
        if (!Alive(e.actor, e.index)) continue;
        EnemyEntry x; x.id = e.info.id;
        x.health = Health(e.actor);
        x.loc = Rd<Vec3>(e.actor, E.locOff);
        x.yaw = (uint16_t)(Rd<Rot3>(e.actor, E.rotOff).yaw & 0xFFFF);
        void* t = x.health > 0 ? Target(e.actor) : nullptr;
        x.flags = (x.health > 0 ? ENEMY_ALIVE : 0) | (t ? ENEMY_FIGHTING : 0);
        int ts = (t && t == myPawn) ? 0 : DummySlot(t);
        x.targetSlot = ts >= 0 ? (uint16_t)ts : 0xFFFF;
        all.push_back(x);
    }
    ++g_stateSeq;
    for (size_t i = 0; i < all.size() || i == 0; i += kMaxEnemiesPerPacket) {
        int n = (int)std::min<size_t>(kMaxEnemiesPerPacket, all.size() - i);
        auto bytes = EncodeEnemyState(level.c_str(), g_stateSeq, n ? &all[i] : nullptr, n);
        Send(bytes.data(), bytes.size(), true);
        if (all.empty()) break;
    }
}

// ---------- client ----------
struct Mirror {
    EnemyInfo info; bool haveInfo = false;
    EnemyEntry last; DWORD seenMs = 0; bool seen = false;
    void* actor = nullptr; int index = -1;      // my copy
    DWORD unmatchedSince = 0, lastFix = 0;
    int spawnTries = 0;
    int fixesInARow = 0;   // corrections that didn't stick (its own script/patrol takes it back)
    bool reportedKill = false;
    DWORD lastOrder = 0, lastNotice = 0;
};
std::map<uint16_t, Mirror> g_mirror;
struct LocalAI { void* actor; int index; DWORD firstSeen; };
std::vector<LocalAI> g_local;
DWORD g_clientScan = 0, g_hostStateSince = 0, g_hostStateLast = 0;

Mirror* MirrorOf(void* actor) {
    for (auto& kv : g_mirror) if (kv.second.actor == actor && Alive(actor, kv.second.index)) return &kv.second;
    return nullptr;
}

bool Linked(void* actor) { return MirrorOf(actor) != nullptr; }

void* SpawnCopy(void* pc, void* pawn, const Mirror& m) {
    void* cls = EngineFindClass(m.info.package, m.info.cls);
    if (!cls) { Log("Enemies: can't copy %s.%s #%u (class not loaded)", m.info.package, m.info.cls, m.info.id); return nullptr; }
    void* ai = SpawnAI(pawn, cls, NameIndex(m.info.label), m.last.loc, m.last.yaw);
    Log("Enemies: copied the host's %s #%u (%s) at (%.0f %.0f %.0f): %s", m.info.cls, m.info.id, m.info.label,
        m.last.loc.x, m.last.loc.y, m.last.loc.z, ai ? "ok" : "FAILED");
    return ai;
}

void ClientReceive(const std::vector<unsigned char>& pkt, const std::string& level, DWORD now) {
    if (pkt.size() < sizeof(PktHeader)) return;
    uint8_t type = pkt[5];
    if (type == PKT_ENEMY_INFO) {
        EnemyInfo m;
        if (!DecodeEnemyInfo(pkt.data(), (uint32_t)pkt.size(), m) || level != m.level) return;
        Mirror& mm = g_mirror[m.id];
        mm.info = m; mm.haveInfo = true;
    } else if (type == PKT_ENEMY_STATE) {
        std::string lv; uint32_t seq; std::vector<EnemyEntry> es;
        if (!DecodeEnemyState(pkt.data(), (uint32_t)pkt.size(), lv, seq, es) || lv != level) return;
        if (!g_hostStateSince) { g_hostStateSince = now; Log("Enemies: host's enemy updates for %s arriving", level.c_str()); }
        g_hostStateLast = now;
        for (auto& e : es) { Mirror& mm = g_mirror[e.id]; mm.last = e; mm.seenMs = now; mm.seen = true; }
    }
}

void ClientTick(void* pc, const std::string& level, DWORD now) {
    std::vector<unsigned char> pkt;
    if (g_playing) {
        while (g_playPos < g_play.size() && now - g_playStart >= g_play[g_playPos].at) ClientReceive(g_play[g_playPos++].bytes, level, now);
        if (g_playPos >= g_play.size()) { g_playing = false; Log("Enemies: playback finished"); }
    }
    while (SessionPopEnemy(pkt)) ClientReceive(pkt, level, now);
    if (!g_hostStateSince || now - g_hostStateLast > 3000) return;   // host isn't in my level (or not sending)
    void* pawn = LocalPawn(pc);
    UpdateDummies(pawn, level, now);
    int mySlot = MySlot();

    // keep the copies in step with the host's enemies
    for (auto& kv : g_mirror) {
        Mirror& m = kv.second;
        if (m.actor && !Alive(m.actor, m.index)) { m.actor = nullptr; }
        if (!m.actor || !m.seen) continue;
        float hp = Health(m.actor);
        bool hostAlive = (m.last.flags & ENEMY_ALIVE) != 0;
        if (hp > 0 && !hostAlive) {
            Log("Enemies: %s #%u died in the host's game - killing it here", m.info.cls, kv.first);
            ScriptedDamage(m.actor, hp + 1000.0f);
            continue;
        }
        if (hp > 0 && m.last.health < hp - 0.5f) {
            Log("Enemies: %s #%u health %.0f -> %.0f (as in the host's game)", m.info.cls, kv.first, hp, m.last.health);
            ScriptedDamage(m.actor, hp - m.last.health);
        }
        if (hp <= 0 && hostAlive && !m.reportedKill) {   // died here (my damage was already sent); make sure the host knows
            m.reportedKill = true;
            EnemyHit h; SetLevel(h.level, level.c_str()); h.id = kv.first; h.killed = 1; h.slot = (uint8_t)mySlot;
            PktEnemyHit pk = EncodeEnemyHit(h); Send(&pk, sizeof(pk), false);
        }
        // fight the same player as in the host's game: me, or the stand-in of whoever it's after
        if (hp > 0 && hostAlive) {
            void* want = m.last.targetSlot == mySlot ? pawn : (m.last.targetSlot != 0xFFFF ? DummyForSlot(m.last.targetSlot) : nullptr);
            void* cur = Target(m.actor);
            if (want && cur != want && now - m.lastOrder > 3000) {
                m.lastOrder = now;
                OrderAttack(m.actor, want);
                Log("Enemies: %s #%u attacks player %d, as in the host's game", m.info.cls, kv.first, (int)m.last.targetSlot);
            } else if (!want && cur && cur == pawn && now - m.lastNotice > 3000) {   // it noticed me first: tell the host
                m.lastNotice = now;
                EnemyHit h; SetLevel(h.level, level.c_str()); h.id = kv.first; h.killed = 2; h.slot = (uint8_t)mySlot;
                PktEnemyHit pk = EncodeEnemyHit(h); Send(&pk, sizeof(pk), false);
                Log("Enemies: %s #%u noticed me - telling the host", m.info.cls, kv.first);
            }
        }
        // calm enemies: put them where the host's one is (fighting ones chase each player in their own game for now)
        if (hp > 0 && hostAlive && !(m.last.flags & ENEMY_FIGHTING) && now - m.lastFix > (m.fixesInARow >= 3 ? 30000u : 3000u) && now - m.seenMs < 1000) {
            Vec3 here = Rd<Vec3>(m.actor, E.locOff);
            float d = Dist(here, m.last.loc);
            // a jump in plain view looks broken: only fix it while I can't see either spot (or it's very far off)
            bool hidden = pawn && !Seen(pawn, here) && !Seen(pawn, m.last.loc);
            if (d <= 250) m.fixesInARow = 0;
            if (d > 250 && (hidden || d > 1500) && !Target(m.actor)) {
                m.fixesInARow++;
                m.lastFix = now;
                bool ok = SetLoc(m.actor, m.last.loc);
                SetYaw(m.actor, m.last.yaw);
                Log("Enemies: moved %s #%u %.0f units to the host's spot%s%s", m.info.cls, kv.first, d, hidden ? " (out of sight)" : "", ok ? "" : " (blocked)");
            }
        }
    }

    if (now - g_clientScan < 500) return;
    g_clientScan = now;
    // my own AIs
    std::vector<void*> mine = ScanLevel(level);
    std::vector<LocalAI> keep;
    for (void* a : mine) {
        LocalAI x{ a, ObjIndex(a), now };
        for (auto& o : g_local) if (o.actor == a) { x.firstSeen = o.firstSeen; break; }
        keep.push_back(x);
    }
    g_local.swap(keep);

    // link host enemies to mine: same class and label, nearest one
    for (auto& kv : g_mirror) {
        Mirror& m = kv.second;
        if (m.actor || !m.haveInfo || !m.seen || !(m.last.flags & ENEMY_ALIVE)) { m.unmatchedSince = 0; continue; }
        void* best = nullptr; int bestIdx = -1; float bestD = 2500;
        for (auto& l : g_local) {
            if (Linked(l.actor) || Health(l.actor) <= 0) continue;
            if (EngineObjectName(EngineObjectClass(l.actor)) != m.info.cls || NameAt(l.actor, E.labelOff) != m.info.label) continue;
            float d = Dist(Rd<Vec3>(l.actor, E.locOff), m.last.loc);
            if (d < bestD) { bestD = d; best = l.actor; bestIdx = l.index; }
        }
        if (best) {
            m.actor = best; m.index = bestIdx; m.unmatchedSince = 0;
            Log("Enemies: host's %s #%u is my %s (%.0f units apart)", m.info.cls, kv.first, EngineObjectName(best).c_str(), bestD);
            continue;
        }
        if (!m.unmatchedSince) m.unmatchedSince = now;
        if (now - m.unmatchedSince > 3000 && m.spawnTries < 3) {
            m.spawnTries++;
            if (void* ai = SpawnCopy(pc, pawn, m)) { m.actor = ai; m.index = ObjIndex(ai); }
        }
    }
    // my enemies the host doesn't have: remove them (once the host has had time to tell us about its own)
    if (now - g_hostStateSince > 8000) {
        for (auto& l : g_local) {
            if (Linked(l.actor) || now - l.firstSeen < 8000 || Health(l.actor) <= 0) continue;
            if (pawn && Target(l.actor) == pawn) continue;   // never yank one that's fighting me (e.g. my own alarm's robots)
            if (pawn && now - l.firstSeen < 30000 && Seen(pawn, Rd<Vec3>(l.actor, E.locOff))) continue;   // not in front of me
            Log("Enemies: my %s (%s) isn't in the host's game - removing it", EngineObjectName(l.actor).c_str(), NameAt(l.actor, E.labelOff).c_str());
            bool ok = false;
            if (E.fnDestroy) { ScriptParams p(E.fnDestroy); g_applying = true; ok = p.ok() && ScriptCall(l.actor, E.fnDestroy, p.data.data()) && p.get<int>("ReturnValue"); g_applying = false; }
            if (!ok) ScriptedDamage(l.actor, Health(l.actor) + 1000.0f);
            l.firstSeen = now;   // don't try again at once
        }
    }
}

std::string g_level;
bool g_wasHost = false, g_wasClient = false;

void Reset(const char* why) {
    if (!g_host.empty() || !g_mirror.empty()) Log("Enemies: reset (%s)", why);
    ClearDummies();
    g_host.clear(); g_mirror.clear(); g_local.clear();
    g_hostStateSince = g_hostStateLast = 0;
    g_hostScan = g_hostSend = g_hostInfo = g_clientScan = 0;
}

}  // namespace

void EnemiesTick(void* pc, const std::string& level) {
    if (!Init()) return;
    DWORD now = GetTickCount();
    bool active = SessionActive();
    bool host = (active && SessionLocalSlot() == 0) || g_rec;
    bool client = (active && SessionLocalSlot() != 0) || g_playing;
    if (level != g_level || host != g_wasHost || client != g_wasClient) {
        Reset(level != g_level ? "level changed" : "role changed");
        g_level = level; g_wasHost = host; g_wasClient = client;
    }
    if (level.empty() || !pc) return;
    if (host) HostTick(pc, level, now);
    else if (client) ClientTick(pc, level, now);
}

bool EnemiesOnProcessEvent(void* obj, void* func, void* parms) {
    if (!E.ok || !func || g_applying) return false;
    int fname = -1;
    if (!g_dummySet.empty() || g_wasClient) EngineRead((uintptr_t)func + Engine().objName, &fname, 4);
    if (fname > 0 && fname == E.namePreSave && g_dummySet.count(obj)) {
        // the game is saving: stand-ins must never end up in a save (loading it would bring back a stray splicer)
        for (auto& kv : g_dummies) if (kv.second.actor == obj) { kv.second.actor = nullptr; kv.second.nextTry = GetTickCount() + 1500; }
        g_dummySet.erase(obj);
        DestroyActor(obj);
        Log("Enemies: game is saving - stand-in target removed (back in a moment)");
        return true;
    }
    if (!g_wasClient) return false;
    if (fname <= 0 || (fname != E.nameOnDamaged && fname != E.nameOnKilled)) return false;
    Mirror* m = MirrorOf(obj);
    if (!m) return false;
    static std::map<void*, std::pair<int, int>> offs;   // function -> (TotalDamageDealt, Damager)
    auto it = offs.find(func);
    if (it == offs.end()) { ScriptParams p(func); it = offs.emplace(func, std::make_pair(p.offsetOf("TotalDamageDealt"), p.offsetOf("Damager"))).first; }
    if (it->second.first < 0 || it->second.second < 0) return false;
    float dmg = 0; void* damager = nullptr;
    EngineRead((uintptr_t)parms + it->second.first, &dmg, 4);
    EngineRead((uintptr_t)parms + it->second.second, &damager, 4);
    void* pawn = LocalPawn(LocalPlayerController());
    if (!CausedBy(damager, pawn)) return false;
    bool killed = fname == E.nameOnKilled;
    EnemyHit h; SetLevel(h.level, g_level.c_str()); h.id = m->info.id; h.killed = killed ? 1 : 0; h.damage = dmg; h.slot = (uint8_t)MySlot();
    if (killed) m->reportedKill = true;
    PktEnemyHit pk = EncodeEnemyHit(h); Send(&pk, sizeof(pk), false);
    Log("Enemies: I %s %s #%u (%.0f damage) - telling the host", killed ? "killed" : "hurt", m->info.cls, h.id, dmg);
    return false;
}

void EnemiesDevRecord(bool on) {
    if (on && !g_rec) { g_rec = fopen(CoopPath("enemy_rec.bin").c_str(), "wb"); g_recStart = GetTickCount(); Log("Enemies: recording host packets %s", g_rec ? "ON" : "FAILED"); }
    if (!on && g_rec) { fclose(g_rec); g_rec = nullptr; Log("Enemies: recording OFF"); }
}

void EnemiesDevPlay() {
    g_play.clear(); g_playPos = 0;
    FILE* f = fopen(CoopPath("enemy_rec.bin").c_str(), "rb");
    if (!f) { Log("Enemies: no recording"); return; }
    for (;;) {
        DWORD at; uint32_t len;
        if (fread(&at, 4, 1, f) != 1 || fread(&len, 4, 1, f) != 1 || len > 8192) break;
        RecPkt r; r.at = at; r.bytes.resize(len);
        if (fread(r.bytes.data(), 1, len, f) != len) break;
        g_play.push_back(std::move(r));
    }
    fclose(f);
    g_playStart = GetTickCount(); g_playing = !g_play.empty();
    Log("Enemies: playing back %u host packets as if from a host", (unsigned)g_play.size());
}

// dev: hurt the nearest enemy as if my player did it (to test reporting damage)
void EnemiesDevHurt(float amount) {
    if (!Init()) return;
    void* pc = LocalPlayerController(); void* pawn = LocalPawn(pc);
    if (!pawn) return;
    Vec3 me = Rd<Vec3>(pawn, E.locOff);
    void* best = nullptr; float bd = 1e9f;
    static void* aggressor = EngineFindClass("ShockAI", "Aggressor");
    for (void* a : ScanLevel(g_level)) { if (Health(a) <= 0 || !EngineIsA(a, aggressor) || NameAt(a, E.labelOff) != EngineObjectName(EngineObjectClass(a))) continue; float d = Dist(Rd<Vec3>(a, E.locOff), me); if (d < bd) { bd = d; best = a; } }
    if (!best) { Log("Enemies: nothing to hurt"); return; }
    ScriptParams p(E.fnScriptedDamage);
    p.set<uint8_t>("DamageType", kStimulusScripted);
    p.set<float>("DamageAmount", amount);
    p.set<float>("DamageChance", 1.0f);
    p.set<void*>("Damager", pawn);
    float before = Health(best);
    ScriptCall(best, E.fnScriptedDamage, p.data.data());
    Log("Enemies: dev hurt %s %s (%.0f away): health %.0f -> %.0f", EngineObjectName(best).c_str(), MirrorOf(best) ? "[linked]" : "", bd, before, Health(best));
}

void EnemiesDevList(const char* tag) {
    if (!Init()) { Log("Enemies: not ready"); return; }
    Log("Enemies: --- list '%s' in %s ---", tag ? tag : "", g_level.c_str());
    int count = 0;
    for (void* o : ScanLevel(g_level)) {
        Vec3 loc = Rd<Vec3>(o, E.locOff);
        void* cls = EngineObjectClass(o);
        void* tgt = Target(o);
        Log("Enemies:  %s [%s super %s] label '%s' at (%.0f %.0f %.0f) hp %.0f target %s%s", EngineObjectName(o).c_str(),
            EnginePath(cls).c_str(), EnginePath(EngineSuperClass(cls)).c_str(), NameAt(o, E.labelOff).c_str(),
            loc.x, loc.y, loc.z, Health(o), tgt ? EngineObjectName(tgt).c_str() : "none", MirrorOf(o) ? " [linked]" : "");
        count++;
    }
    Log("Enemies: --- %d AI ---", count);
}


// dev: a pretend player in slot 1, standing 5 m from the nearest ordinary splicer it can see
void EnemiesDevFakePlayer() {
    if (!Init()) return;
    void* pawn = LocalPawn(LocalPlayerController());
    if (!pawn) return;
    if (g_fake.on) { g_fake.on = false; Log("Enemies: fake player OFF"); return; }
    Vec3 me = Rd<Vec3>(pawn, E.locOff);
    void* best = nullptr; float bd = 1e9f;
    for (void* a : ScanLevel(g_level)) {
        if (Health(a) <= 0 || !EngineIsA(a, AggressorClass()) || NameAt(a, E.labelOff) != EngineObjectName(EngineObjectClass(a))) continue;
        float d = Dist(Rd<Vec3>(a, E.locOff), me); if (d < bd) { bd = d; best = a; }
    }
    if (!best) { Log("Enemies: fake player: no splicer"); return; }
    Vec3 at = Rd<Vec3>(best, E.locOff);
    for (int k = 0; k < 16; ++k) {
        float ang = k * 3.14159265f / 8;
        Vec3 c{ at.x + cosf(ang) * 450, at.y + sinf(ang) * 450, at.z };
        if (SeenFrom(best, c, 50)) { g_fake.loc = c; g_fake.on = true; break; }
    }
    if (!g_fake.on) { g_fake.loc = at; g_fake.loc.x += 450; g_fake.on = true; }
    Log("Enemies: fake player (slot 1) placed %.0f units from %s at (%.0f %.0f %.0f)", Dist(g_fake.loc, at), EngineObjectName(best).c_str(),
        g_fake.loc.x, g_fake.loc.y, g_fake.loc.z);
}

void EnemiesDevShowDummies(bool on) { g_showDummies = on; Log("Enemies: stand-in targets %s (for new ones)", on ? "VISIBLE" : "hidden"); }

void EnemiesDevWatch() {
    if (!Init()) return;
    void* pawn = LocalPawn(LocalPlayerController());
    for (void* a : ScanLevel(g_level)) {
        if (!EngineIsA(a, AggressorClass()) || Health(a) <= 0) continue;
        void* t = Target(a);
        int slot = !t ? -2 : t == pawn ? MySlot() : DummySlot(t);
        Vec3 l = Rd<Vec3>(a, E.locOff);
        Log("Enemies: watch %s at (%.0f %.0f %.0f): target %s (player %d), %.0f from fake player", NameAt(a, E.labelOff).c_str(), l.x, l.y, l.z,
            t ? EngineObjectName(t).c_str() : "none", slot, g_fake.on ? Dist(l, g_fake.loc) : -1.0f);
    }
}
