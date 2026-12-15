#include <windows.h>
#include <mutex>
#include <algorithm>
#include <vector>
#include <cstdio>
#include "MinHook.h"
#include "script.h"
#include "engine.h"
#include "hooks.h"
#include "log.h"
#include "ghost.h"
#include "world.h"
#include "enemies.h"
#include "sync.h"
#include "render.h"
#include "body.h"
#include "input.h"

// UObject::ProcessEvent(UFunction*, void* Parms, void* Result) is slot 3 of UObject's vtable (checked in Ghidra:
// it copies UFunction::ParmsSize (+0xBA) bytes into a frame, calls UFunction::Func (+0xC0), copies them back).
using FnProcessEvent = void(__thiscall*)(void* self, void* func, void* parms, void* result);
static FnProcessEvent s_origPE = nullptr;
static std::mutex s_qmx;
static std::vector<std::function<void()>> s_queue;
static DWORD s_gameThread = 0;
static int s_depth = 0;

constexpr int kFuncParmsSize = 0xBA;   // UFunction: WORD ParmsSize

static void DrainQueue() {
    std::vector<std::function<void()>> q;
    { std::lock_guard<std::mutex> l(s_qmx); q.swap(s_queue); }
    for (auto& t : q) t();
}

static void Pump() {
    if (s_depth == 0 && GetCurrentThreadId() == s_gameThread) {
        ++s_depth;
        DrainQueue();
        WorldTick();
        --s_depth;
    }
}

static void __fastcall HookPE(void* self, void* /*edx*/, void* func, void* parms, void* result) {
    if (!s_gameThread) { s_gameThread = GetCurrentThreadId(); Log("Script: game thread is %lu", s_gameThread); }
    Pump();
    if (GetCurrentThreadId() == s_gameThread) BodyDevTraceEvent(self, func);
    if (GetCurrentThreadId() == s_gameThread && (WorldOnProcessEvent(self, func, parms) || BodyOnProcessEvent(self, func))) return;
    s_origPE(self, func, parms, result);
    if (GetCurrentThreadId() == s_gameThread) BodyAfterProcessEvent(self, func, parms);
}

// Called from the input hook: the game reads input on its main thread every frame, also at the main menu where
// script events are rare. Only once our ProcessEvent hook is in (script calls need it).
void ScriptPumpFromInput() {
    if (!s_origPE) return;
    if (!s_gameThread) { s_gameThread = GetCurrentThreadId(); Log("Script: game thread is %lu (from input)", s_gameThread); }
    Pump();
}

bool ScriptInstall() {
    static bool done = false;
    if (done) return true;
    // Every UObject shares UObject::ProcessEvent unless a class overrides it (overrides call it in the end).
    // UPackage doesn't override it, so take slot 3 from any Package object.
    void* pkg = nullptr;
    for (int i = 0, n = EngineObjectCount(); i < n && !pkg; ++i) {
        void* o = EngineObject(i);
        if (o && EngineObjectName(EngineObjectClass(o)) == "Package") pkg = o;
    }
    if (!pkg || !HooksInit()) return false;
    void* pe = (*(void***)pkg)[3];
    if (MH_CreateHook(pe, (void*)&HookPE, (void**)&s_origPE) != MH_OK || MH_EnableHook(pe) != MH_OK) {
        Log("Script: could not hook ProcessEvent");
        return false;
    }
    done = true;
    Log("Script: ProcessEvent hooked (exe+0x%X)", (unsigned)((uintptr_t)pe - (uintptr_t)GetModuleHandleW(nullptr)));
    return true;
}

void RunOnGameThread(std::function<void()> task) {
    std::lock_guard<std::mutex> l(s_qmx);
    s_queue.push_back(std::move(task));
}

void* ScriptFindFunction(void* cls, const char* name) {
    const EngineLayout& L = Engine();
    for (uintptr_t c = (uintptr_t)cls, d = 0; c && d < 32; ++d) {
        uintptr_t f = 0;
        EngineRead(c + L.structChildren, &f, 4);
        for (int k = 0; f && k < 4000; ++k) {
            if (EngineObjectName(EngineObjectClass((void*)f)) == "Function" && EngineObjectName((void*)f) == name) return (void*)f;
            EngineRead(f + L.fieldNext, &f, 4);
        }
        uintptr_t s = 0;
        EngineRead(c + L.structSuper, &s, 4);
        c = s;
    }
    return nullptr;
}

// UObject::ProcessEvent skips functions that have a fixed native number (UFunction::iNative at +0xB4, e.g. Spawn = 278),
// so those are run the way ProcessEvent runs other natives: build an FFrame with the engine's own FFrame constructor
// (exe+0x55FEB0, seen in ProcessEvent) and call UFunction::Func (+0xC0) with the result slot at ReturnValueOffset (+0xBC).
constexpr int kFuncINative = 0xB4, kFuncReturnOffset = 0xBC, kFuncFunc = 0xC0, kFuncPropsSize = 0x60;
constexpr uintptr_t kFFrameCtorRva = 0x55FEB0;
using FnFrameCtor = void*(__thiscall*)(void* frame, void* obj, void* node, int codeOffset, void* locals, void* prev);
using FnNative = void(__thiscall*)(void* obj, void* frame, void* result);

static bool CallNativeRaw(void* obj, void* func, unsigned char* locals, void* result) {
    static FnFrameCtor ctor = (FnFrameCtor)((uintptr_t)GetModuleHandleW(nullptr) + kFFrameCtorRva);
    FnNative fn = nullptr;
    if (!EngineRead((uintptr_t)func + kFuncFunc, &fn, 4) || !fn) return false;
    __declspec(align(16)) unsigned char frame[0x100] = {};
    __try {
        ctor(frame, obj, func, 0, locals, nullptr);
        fn(obj, frame, result);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

static bool CallNative(void* obj, void* func, void* parms) {
    uint16_t parmsSize = 0, retOff = 0; int32_t propsSize = 0;
    EngineRead((uintptr_t)func + kFuncParmsSize, &parmsSize, 2);
    EngineRead((uintptr_t)func + kFuncReturnOffset, &retOff, 2);
    EngineRead((uintptr_t)func + kFuncPropsSize, &propsSize, 4);
    std::vector<unsigned char> locals((size_t)(std::max)((int)parmsSize, (int)propsSize) + 16, 0);
    memcpy(locals.data(), parms, parmsSize);
    void* result = (retOff < parmsSize) ? &locals[retOff] : nullptr;
    unsigned char dummy[16] = {};
    if (!CallNativeRaw(obj, func, locals.data(), result ? result : dummy)) { Log("Script: a native call crashed and was stopped"); return false; }
    memcpy(parms, locals.data(), parmsSize);
    return true;
}

static bool CallPE(void* obj, void* func, void* parms) {
    __try { s_origPE(obj, func, parms, nullptr); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool ScriptCall(void* obj, void* func, void* parms) {
    if (!obj || !func || !s_origPE) return false;
    if (GetCurrentThreadId() != s_gameThread) { Log("Script: call from the wrong thread refused"); return false; }
    uint16_t iNative = 0;
    EngineRead((uintptr_t)func + kFuncINative, &iNative, 2);
    if (iNative != 0) return CallNative(obj, func, parms);
    if (!CallPE(obj, func, parms)) { Log("Script: a script call crashed and was stopped"); return false; }
    return true;
}

void* LocalPlayerController() {
    // The local player's controller is the PlayerController instance whose "Player" (the viewport) is set.
    // Cached; the full search runs at most twice a second.
    static void* pcCls = EngineFindClass("Engine", "PlayerController");
    static int playerOff = EnginePropertyOffset(pcCls, "Player");
    static void* cached = nullptr; static int cachedIdx = -1; static DWORD lastScan = 0;
    auto hasPlayer = [&](void* o) { uintptr_t p = 0; return playerOff > 0 && EngineRead((uintptr_t)o + playerOff, &p, 4) && p != 0; };
    if (cached && EngineObject(cachedIdx) == cached && hasPlayer(cached)) return cached;
    cached = nullptr;
    DWORD now = GetTickCount();
    if (now - lastScan < 500) return nullptr;
    lastScan = now;
    for (int i = 0, n = EngineObjectCount(); i < n; ++i) {
        void* o = EngineObject(i);
        if (!o || !EngineIsA(o, pcCls) || !EngineIsInstance(o) || !hasPlayer(o)) continue;
        cached = o; cachedIdx = i;
        return o;
    }
    return nullptr;
}

struct FString { wchar_t* data; int num; int max; };

std::string ConsoleCommand(const std::wstring& cmd) {
    void* pc = LocalPlayerController();
    if (!pc) { Log("Script: no local player for console command"); return ""; }
    static void* fn = ScriptFindFunction(EngineObjectClass(pc), "ConsoleCommand");
    if (!fn) { Log("Script: ConsoleCommand not found"); return ""; }
    uint16_t parmsSize = 0;
    EngineRead((uintptr_t)fn + kFuncParmsSize, &parmsSize, 2);
    if (parmsSize != sizeof(FString) * 2) { Log("Script: ConsoleCommand has an unexpected shape (%u bytes)", parmsSize); return ""; }
    std::wstring buf = cmd;
    struct { FString command; FString result; } p{ { &buf[0], (int)buf.size() + 1, (int)buf.size() + 1 }, { nullptr, 0, 0 } };
    if (!ScriptCall(pc, fn, &p)) return "";
    std::string out;
    for (int i = 0; p.result.data && i < p.result.num && p.result.data[i]; ++i) out += (char)(p.result.data[i] < 128 ? p.result.data[i] : '?');
    return out;   // (the engine owns the result string's memory; it's small and left alone)
}

ScriptParams::ScriptParams(void* fn) : function(fn) {
    uint16_t size = 0;
    if (fn && EngineRead((uintptr_t)fn + kFuncParmsSize, &size, 2) && size > 0 && size < 4096) data.assign(size, 0);
}

int ScriptParams::offsetOf(const char* name) const {
    const EngineLayout& L = Engine();
    uintptr_t f = 0;
    EngineRead((uintptr_t)function + L.structChildren, &f, 4);
    for (int k = 0; f && k < 64; ++k) {
        if (EngineObjectName((void*)f) == name) { uint32_t off = 0; EngineRead(f + L.propOffset, &off, 4); return (int)off; }
        EngineRead(f + L.fieldNext, &f, 4);
    }
    return -1;
}

int NameIndex(const char* name) {
    // Found names are cached for good (indexes never change); misses only until new names get loaded.
    static std::vector<std::pair<std::string, int>> cache;
    static int countAtMiss = -1;
    int count = EngineNameCount();
    if (count != countAtMiss) {
        countAtMiss = count;
        cache.erase(std::remove_if(cache.begin(), cache.end(), [](auto& c) { return c.second < 0; }), cache.end());
    }
    for (auto& c : cache) if (c.first == name) return c.second;
    int found = -1;
    for (int i = 0; i < count; ++i) if (EngineName(i) == name) { found = i; break; }
    cache.push_back({ name, found });
    return found;
}

// "!dumpworld": what's in the current level (class counts of live objects, loaded skeletal meshes) -> coop\world_dump.txt
static void DumpWorld() {
    wchar_t path[MAX_PATH];
    swprintf_s(path, L"%sworld_dump.txt", ModFolder());
    FILE* f = _wfopen(path, L"w");
    if (!f) return;
    std::vector<std::pair<std::string, int>> counts;
    auto bump = [&](const std::string& k) { for (auto& c : counts) if (c.first == k) { ++c.second; return; } counts.push_back({ k, 1 }); };
    std::vector<std::string> meshes, anims;
    for (int i = 0, n = EngineObjectCount(); i < n; ++i) {
        void* o = EngineObject(i);
        if (!o) continue;
        std::string cls = EngineObjectName(EngineObjectClass(o));
        if (cls == "SkeletalMesh") meshes.push_back(EnginePath(o));
        else if (cls.find("Anim") != std::string::npos && anims.size() < 400) anims.push_back(cls + " " + EnginePath(o));
        static void* actorCls = EngineFindClass("Engine", "Actor");
        if (EngineIsA(o, actorCls) && EngineIsInstance(o)) bump(cls);
    }
    fprintf(f, "== actors in the level, by class ==\n");
    for (auto& c : counts) fprintf(f, "%6d %s\n", c.second, c.first.c_str());
    fprintf(f, "\n== skeletal meshes loaded (%d) ==\n", (int)meshes.size());
    for (auto& m : meshes) fprintf(f, "%s\n", m.c_str());
    fprintf(f, "\n== animation objects (first 400) ==\n");
    for (auto& a : anims) fprintf(f, "%s\n", a.c_str());
    fclose(f);
    Log("Dev: wrote world_dump.txt (%d classes, %d meshes)", (int)counts.size(), (int)meshes.size());
}

void DevCommandsPoll() {
    wchar_t path[MAX_PATH];
    swprintf_s(path, L"%sdev_commands.txt", ModFolder());
    FILE* f = _wfopen(path, L"r");
    if (!f) return;
    std::vector<std::wstring> lines;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        std::wstring w;
        for (char* c = line; *c && *c != '\r' && *c != '\n'; ++c) w += (wchar_t)(unsigned char)*c;
        if (!w.empty()) lines.push_back(w);
    }
    fclose(f);
    DeleteFileW(path);
    for (auto& l : lines) {
        if (l == L"!dumpworld") { RunOnGameThread([] { DumpWorld(); }); continue; }
        if (l.rfind(L"!ghostclass ", 0) == 0) {   // "!ghostclass Pkg Class"
            std::string a(l.begin() + 12, l.end()); size_t sp = a.find(' ');
            if (sp != std::string::npos) { std::string pk = a.substr(0, sp), c = a.substr(sp + 1); RunOnGameThread([pk, c] { GhostDevSetClass(pk.c_str(), c.c_str()); }); }
            continue;
        }
        if (l == L"!trace on" || l == L"!trace off") { bool on = l == L"!trace on"; RunOnGameThread([on] { BodyDevTrace(on); }); continue; }
        if (l.rfind(L"!click", 0) == 0) { InputDevHold(0, l.size() > 7 ? (DWORD)_wtoi(l.c_str() + 7) : 150); continue; }   // "!click 2000" = hold 2 s
        if (l == L"!presskey r") { InputDevHold(1, 150); continue; }
        if (l.rfind(L"!walkerdo ", 0) == 0) {
            char w[16] = {}; int n = 0; std::string a(l.begin() + 10, l.end());
            if (sscanf(a.c_str(), "%15s %d", w, &n) >= 1) { std::string W = w; RunOnGameThread([W, n] { WorldWalkerAction(W.c_str(), n); }); }
            continue;
        }
        if (l.rfind(L"!upperanim ", 0) == 0) { std::string a(l.begin() + 11, l.end()); RunOnGameThread([a] { BodyDevUpperAnim(a.c_str()); }); continue; }
        if (l == L"!animlist") { RunOnGameThread([] { BodyDevAnimList(); }); continue; }
        if (l.rfind(L"!walkerweapon", 0) == 0) { std::string a(l.begin() + (l.size() > 14 ? 14 : l.size()), l.end()); RunOnGameThread([a] { WorldSetWalkerWeapon(a.c_str()); }); continue; }
        if (l.rfind(L"!walkerstand ", 0) == 0) { float d = 0, az = 0, tu = 0; swscanf(l.c_str() + 13, L"%f %f %f", &d, &az, &tu); RunOnGameThread([d, az, tu] { WorldSetWalkerStand(d, az, tu); }); continue; }
        if (l.rfind(L"!walker ", 0) == 0) { float sp = 0, ang = 0; swscanf(l.c_str() + 8, L"%f %f", &sp, &ang); RunOnGameThread([sp, ang] { WorldSetWalker(sp, ang); }); continue; }
        if (l.rfind(L"!travel ", 0) == 0) { std::string u(l.begin() + 8, l.end()); RunOnGameThread([u] { WorldTestTravel(u.c_str(), true); }); continue; }
        if (l.rfind(L"!script ", 0) == 0) { std::string a(l.begin() + 8, l.end()); RunOnGameThread([a] { WorldTestScript(a.c_str()); }); continue; }
        if (l == L"!volumes") { RunOnGameThread([] { WorldDevVolumes(nullptr); }); continue; }
        if (l.rfind(L"!intovolume ", 0) == 0) { std::string a(l.begin() + 12, l.end()); RunOnGameThread([a] { WorldDevVolumes(a.c_str()); }); continue; }
        if (l.rfind(L"!give ", 0) == 0) {   // "!give Package Class amount"
            std::string a(l.begin() + 6, l.end()); char pk[64] = {}, cl[64] = {}; int n = 1;
            if (sscanf(a.c_str(), "%63s %63s %d", pk, cl, &n) >= 2) { std::string P = pk, C = cl; RunOnGameThread([P, C, n] { WorldTestGive(P.c_str(), C.c_str(), n); }); }
            continue;
        }
        if (l == L"!itemclasses") { RunOnGameThread([] { WorldDevItemClasses(); }); continue; }
        if (l == L"!synctest") { SyncDevLoopback(); continue; }
        if (l == L"!enemyrec on" || l == L"!enemyrec off") { bool on = l == L"!enemyrec on"; RunOnGameThread([on] { EnemiesDevRecord(on); }); continue; }
        if (l == L"!fakeplayer") { RunOnGameThread([] { EnemiesDevFakePlayer(); }); continue; }
        if (l == L"!showdummies") { RunOnGameThread([] { EnemiesDevShowDummies(true); }); continue; }
        if (l == L"!watch") { RunOnGameThread([] { EnemiesDevWatch(); }); continue; }
        if (l == L"!enemyplay") { RunOnGameThread([] { EnemiesDevPlay(); }); continue; }
        if (l.rfind(L"!hurt ", 0) == 0) { float a = (float)_wtof(l.c_str() + 6); RunOnGameThread([a] { EnemiesDevHurt(a); }); continue; }
        if (l.rfind(L"!enemies", 0) == 0) { std::string a(l.begin() + (l.size() > 9 ? 9 : l.size()), l.end()); RunOnGameThread([a] { EnemiesDevList(a.c_str()); }); continue; }
        if (l.rfind(L"!sleep ", 0) == 0) { Sleep(_wtoi(l.c_str() + 7) * 1000); continue; }   // dev: pause between commands
        if (l.rfind(L"!anim ", 0) == 0) {
            std::string a(l.begin() + 6, l.end());
            RunOnGameThread([a] { Log("Dev: %s", GhostDevAnimTest(a.c_str()).c_str()); });
            continue;
        }
        if (l == L"!names") {   // every FName -> coop\names.txt (local dev file)
            RunOnGameThread([] {
                wchar_t path[MAX_PATH]; swprintf_s(path, L"%snames.txt", ModFolder());
                FILE* f = _wfopen(path, L"w"); if (!f) return;
                for (int i = 0, n = EngineNameCount(); i < n; ++i) fprintf(f, "%s\n", EngineName(i).c_str());
                fclose(f); Log("Dev: wrote names.txt");
            });
            continue;
        }
        if (l == L"!d3dframe") { RenderDevCaptureFrame(); continue; }
        if (l.rfind(L"!props ", 0) == 0) {   // "!props Package Class Prop1 Prop2 ..." -> values on every object of that class
            std::string a(l.begin() + 7, l.end());
            RunOnGameThread([a] {
                char pk[64] = {}, cl[64] = {}; int used = 0;
                if (sscanf(a.c_str(), "%63s %63s %n", pk, cl, &used) < 2) return;
                void* cls = EngineFindClass(pk, cl);
                if (!cls) { Log("Dev: no class %s.%s", pk, cl); return; }
                std::vector<std::string> props; char pr[64]; const char* q = a.c_str() + used; int u2 = 0;
                while (sscanf(q, "%63s %n", pr, &u2) == 1) { props.push_back(pr); q += u2; }
                int shown = 0;
                for (int i = 0, n = EngineObjectCount(); i < n && shown < 30; ++i) {
                    void* o = EngineObject(i);
                    if (!o || !EngineIsA(o, cls) || !EngineIsInstance(o)) continue;
                    std::string line = EngineFullName(o) + ":";
                    for (auto& p : props) {
                        int off = EnginePropertyOffset(cls, p.c_str());
                        BoolProp bp = EngineBoolProperty(cls, p.c_str());
                        uint32_t v = 0; if (off >= 0) EngineRead((uintptr_t)o + off, &v, 4);
                        float f; memcpy(&f, &v, 4);
                        std::string objName;   // an object pointer? -> its name
                        int idx = -1;
                        if (v > 0x10000 && EngineRead((uintptr_t)v + Engine().objIndex, &idx, 4) && idx >= 0 && EngineObject(idx) == (void*)(uintptr_t)v) objName = " " + EngineFullName((void*)(uintptr_t)v);
                        char b[256]; snprintf(b, sizeof(b), " %s@%d=%d/%.4g%s%s", p.c_str(), off, (int)v, f, objName.c_str(), bp.ok() ? (EngineReadBool(o, bp) ? " (bool true)" : " (bool false)") : "");
                        line += b;
                    }
                    Log("Dev: %s", line.c_str()); ++shown;
                }
            });
            continue;
        }
        if (l == L"!bodytest") { RunOnGameThread([] { BodyDevTest(); }); continue; }
        if (l == L"!camprobe") { RunOnGameThread([] { BodyDevCamProbe(); }); RenderDevCaptureFrame(); continue; }
        if (l.rfind(L"!bones", 0) == 0) { std::string a(l.begin() + (l.size() > 7 ? 7 : l.size()), l.end()); RunOnGameThread([a] { Log("Dev: %s", GhostDevBones(a.c_str()).c_str()); }); continue; }
        if (l == L"!echo") { RunOnGameThread([] { WorldToggleEcho(); }); continue; }
        if (l == L"!gathertest") { RunOnGameThread([] { WorldTestGather(); }); continue; }
        if (l == L"!ghost") { RunOnGameThread([] { Log("Dev: ghost test: %s", GhostDevSpawnTest().c_str()); }); continue; }
        RunOnGameThread([l] {
            std::string r = ConsoleCommand(l);
            Log("Dev: ran console command (%d chars) -> \"%s\"", (int)l.size(), r.c_str());
        });
    }
}
