#include <windows.h>
#include <mutex>
#include <vector>
#include <cstdio>
#include "MinHook.h"
#include "script.h"
#include "engine.h"
#include "hooks.h"
#include "log.h"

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

static void __fastcall HookPE(void* self, void* /*edx*/, void* func, void* parms, void* result) {
    if (!s_gameThread) { s_gameThread = GetCurrentThreadId(); Log("Script: game thread is %lu", s_gameThread); }
    if (s_depth == 0 && GetCurrentThreadId() == s_gameThread) {
        ++s_depth;
        DrainQueue();
        --s_depth;
    }
    s_origPE(self, func, parms, result);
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

bool ScriptCall(void* obj, void* func, void* parms) {
    if (!obj || !func || !s_origPE) return false;
    if (GetCurrentThreadId() != s_gameThread) { Log("Script: call from the wrong thread refused"); return false; }
    __try { s_origPE(obj, func, parms, nullptr); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { Log("Script: a script call crashed and was stopped"); return false; }
}

void* LocalPlayerController() {
    // The local player's controller is the PlayerController instance whose "Player" (the viewport) is set.
    static void* pcCls = EngineFindClass("Engine", "PlayerController");
    static int playerOff = EnginePropertyOffset(pcCls, "Player");
    for (int i = 0, n = EngineObjectCount(); i < n; ++i) {
        void* o = EngineObject(i);
        if (!o || !EngineIsA(o, pcCls) || !EngineIsInstance(o)) continue;
        uintptr_t player = 0;
        if (playerOff > 0) EngineRead((uintptr_t)o + playerOff, &player, 4);
        if (player) return o;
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
        RunOnGameThread([l] {
            std::string r = ConsoleCommand(l);
            Log("Dev: ran console command (%d chars) -> \"%s\"", (int)l.size(), r.c_str());
        });
    }
}
