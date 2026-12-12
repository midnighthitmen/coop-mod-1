#include <windows.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include <unordered_set>
#include <algorithm>
#include "engine.h"
#include "log.h"

static EngineLayout L;
static volatile bool s_ready = false;
static char s_status[160] = "Engine: waiting for the game to start";

// ---------------- guarded memory reads ----------------
static bool ReadRaw(uintptr_t addr, void* out, size_t n) {
    if (addr < 0x10000) return false;
    __try { memcpy(out, (const void*)addr, n); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template <class T> static bool Rd(uintptr_t a, T& v) { return ReadRaw(a, &v, sizeof(T)); }
static uint32_t U32(uintptr_t a) { uint32_t v = 0; Rd(a, v); return v; }

struct Section { uintptr_t begin = 0, end = 0; };
static Section s_data, s_rdata, s_text;

static void FindSections() {
    auto base = (uintptr_t)GetModuleHandleW(nullptr);
    auto dos = (IMAGE_DOS_HEADER*)base;
    auto nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        char nm[9] = {}; memcpy(nm, sec->Name, 8);
        Section s{ base + sec->VirtualAddress, base + sec->VirtualAddress + sec->Misc.VirtualSize };
        if (!strcmp(nm, ".data")) s_data = s;
        else if (!strcmp(nm, ".rdata")) s_rdata = s;
        else if (!strcmp(nm, ".text")) s_text = s;
    }
}
static bool InRdata(uintptr_t p) { return p >= s_rdata.begin && p < s_rdata.end; }

// ---------------- names ----------------
static bool ReadNameText(uintptr_t entry, int off, bool wide, char* out, int max) {
    for (int i = 0; i < max - 1; ++i) {
        uint16_t c = 0;
        if (wide) { if (!Rd(entry + off + i * 2, c)) return false; }
        else { uint8_t b; if (!Rd(entry + off + i, b)) return false; c = b; }
        if (c == 0) { out[i] = 0; return i > 0; }
        out[i] = (c < 128) ? (char)c : '?';
    }
    out[max - 1] = 0;
    return true;
}

static bool FindNames() {
    // TArray<FNameEntry*>: { data, num, max }. Entry 0 is always "None".
    for (uintptr_t a = s_data.begin; a + 12 <= s_data.end; a += 4) {
        uint32_t data = U32(a), num = U32(a + 4), max = U32(a + 8);
        if (num < 5000 || num > 2000000 || max < num || max > num * 4 + 65536 || (data & 3)) continue;
        uint32_t e0 = U32(data);
        if (!e0) continue;
        for (int off = 0; off <= 0x20; off += 4) {
            for (int wide = 1; wide >= 0; --wide) {
                char t[8];
                if (!ReadNameText(e0, off, wide != 0, t, sizeof(t)) || strcmp(t, "None") != 0) continue;
                // second check: Unreal's fixed early names include ByteProperty / IntProperty
                int hits = 0;
                for (int i = 1; i < 12; ++i) {
                    uint32_t e = U32(data + i * 4);
                    char n[32];
                    if (e && ReadNameText(e, off, wide != 0, n, sizeof(n)) && strstr(n, "Property")) ++hits;
                }
                if (hits < 2) continue;
                L.gNames = a; L.nameTextOffset = off; L.nameWide = wide != 0;
                Log("Engine: name table at exe+0x%X, %u names, text at +0x%X (%s)", (unsigned)(a - (uintptr_t)GetModuleHandleW(nullptr)),
                    num, off, wide ? "UTF-16" : "ANSI");
                return true;
            }
        }
    }
    return false;
}

std::string EngineName(int idx) {
    if (!L.gNames) return "";
    uint32_t data = U32(L.gNames), num = U32(L.gNames + 4);
    if (idx < 0 || (uint32_t)idx >= num) return "";
    uint32_t e = U32(data + idx * 4);
    char buf[128];
    if (!e || !ReadNameText(e, L.nameTextOffset, L.nameWide, buf, sizeof(buf))) return "";
    return buf;
}

// ---------------- objects ----------------
static bool FindObjects() {
    // TArray<UObject*>: each object stores its own index in the array at a fixed offset.
    uintptr_t best = 0; int bestOff = -1; uint32_t bestNum = 0;
    for (uintptr_t a = s_data.begin; a + 12 <= s_data.end; a += 4) {
        uint32_t data = U32(a), num = U32(a + 4), max = U32(a + 8);
        if (num < 10000 || num > 4000000 || max < num || max > num * 4 + 65536 || (data & 3)) continue;
        for (int off = 4; off <= 0x40; off += 4) {
            int ok = 0, tried = 0;
            for (uint32_t k = 1; k < 40 && tried < 24; ++k) {
                uint32_t i = (uint32_t)((uint64_t)k * num / 40);
                uint32_t o = U32(data + i * 4);
                if (!o) continue;
                ++tried;
                if (U32(o + off) == i && InRdata(U32(o))) ++ok;   // index matches and vtable lives in .rdata
            }
            if (tried >= 12 && ok == tried && num > bestNum) { best = a; bestOff = off; bestNum = num; }
        }
    }
    if (!best) return false;
    L.gObjects = best; L.objIndex = bestOff;
    Log("Engine: object table at exe+0x%X, %u objects, index at +0x%X", (unsigned)(best - (uintptr_t)GetModuleHandleW(nullptr)), bestNum, bestOff);
    return true;
}

int EngineObjectCount() { return L.gObjects ? (int)U32(L.gObjects + 4) : 0; }
int EngineNameCount() { return L.gNames ? (int)U32(L.gNames + 4) : 0; }

void* EngineObject(int i) {
    if (!L.gObjects || i < 0 || i >= EngineObjectCount()) return nullptr;
    return (void*)(uintptr_t)U32(U32(L.gObjects) + i * 4);
}

static std::vector<uintptr_t> SampleObjects(int count) {
    std::vector<uintptr_t> v;
    int n = EngineObjectCount();
    for (int k = 0; k < count * 4 && (int)v.size() < count; ++k) {
        auto o = (uintptr_t)EngineObject((int)((int64_t)k * n / (count * 4)));
        if (o) v.push_back(o);
    }
    return v;
}

static bool FindObjectFields() {
    auto objs = SampleObjects(400);
    std::unordered_set<uintptr_t> all;
    for (int i = 0, n = EngineObjectCount(); i < n; ++i) if (auto o = (uintptr_t)EngineObject(i)) all.insert(o);
    int names = EngineNameCount();

    // Class: a pointer to another object; following it 1-3 times reaches the "Class" class, whose class is itself.
    for (int off = 4; off <= 0x40 && L.objClass < 0; off += 4) {
        if (off == L.objIndex) continue;
        int ok = 0;
        for (auto o : objs) {
            uintptr_t c = U32(o + off);
            for (int step = 0; step < 4 && c && all.count(c); ++step) {
                uintptr_t cc = U32(c + off);
                if (cc == c) { ++ok; break; }
                c = cc;
            }
        }
        if (ok >= (int)objs.size() * 95 / 100) L.objClass = off;
    }
    // Name: an int that is a valid name index; across objects the values are varied.
    int bestScore = 0;
    for (int off = 4; off <= 0x40; off += 4) {
        if (off == L.objIndex || off == L.objClass) continue;
        int ok = 0; std::unordered_set<uint32_t> distinct;
        for (auto o : objs) {
            uint32_t v = U32(o + off);
            if ((int)v >= 0 && (int)v < names && !EngineName((int)v).empty()) { ++ok; distinct.insert(v); }
        }
        int score = (ok >= (int)objs.size() * 98 / 100) ? (int)distinct.size() : 0;
        if (score > bestScore) { bestScore = score; L.objName = off; }
    }
    // Outer: null or another object; most objects have one (packages don't).
    for (int off = 4; off <= 0x40 && L.objOuter < 0; off += 4) {
        if (off == L.objIndex || off == L.objClass || off == L.objName) continue;
        int isObj = 0, isNull = 0;
        for (auto o : objs) { uintptr_t v = U32(o + off); if (!v) ++isNull; else if (all.count(v)) ++isObj; }
        if (isObj + isNull >= (int)objs.size() * 99 / 100 && isObj > (int)objs.size() / 2) L.objOuter = off;
    }
    Log("Engine: UObject fields: Index +0x%X, Name +0x%X, Class +0x%X, Outer +0x%X", L.objIndex, L.objName, L.objClass, L.objOuter);
    return L.objClass >= 0 && L.objName >= 0;
}

std::string EngineObjectName(void* obj) {
    if (!obj || L.objName < 0) return "";
    return EngineName((int)U32((uintptr_t)obj + L.objName));
}
void* EngineObjectClass(void* obj) {
    if (!obj || L.objClass < 0) return nullptr;
    return (void*)(uintptr_t)U32((uintptr_t)obj + L.objClass);
}
std::string EngineFullName(void* obj) {
    if (!obj) return "None";
    std::string path = EngineObjectName(obj);
    if (L.objOuter >= 0) {
        uintptr_t o = U32((uintptr_t)obj + L.objOuter);
        for (int d = 0; o && d < 8; ++d) { path = EngineObjectName((void*)o) + "." + path; o = U32(o + L.objOuter); }
    }
    return EngineObjectName(EngineObjectClass(obj)) + " " + path;
}

// A dump of every class name (no game data beyond names) to help build the next steps.
static void WriteDump() {
    wchar_t path[MAX_PATH];
    swprintf_s(path, L"%sengine_classes.txt", ModFolder());
    FILE* f = _wfopen(path, L"w");
    if (!f) return;
    std::unordered_set<uintptr_t> classes;
    int n = EngineObjectCount();
    for (int i = 0; i < n; ++i) if (auto o = EngineObject(i)) classes.insert((uintptr_t)EngineObjectClass(o));
    fprintf(f, "%d objects, %d names, %d distinct classes in use\n", n, EngineNameCount(), (int)classes.size());
    std::vector<std::string> lines;
    for (int i = 0; i < n; ++i) {
        void* o = EngineObject(i);
        if (!o) continue;
        std::string cls = EngineObjectName(EngineObjectClass(o));
        if (cls == "Class") lines.push_back(EngineFullName(o));
    }
    std::sort(lines.begin(), lines.end());
    for (auto& l : lines) fprintf(f, "%s\n", l.c_str());
    fclose(f);
    Log("Engine: wrote engine_classes.txt (%d classes)", (int)lines.size());
}

static DWORD WINAPI ScanThread(LPVOID) {
    FindSections();
    DWORD t0 = GetTickCount();
    bool names = FindNames();
    bool objs = names && FindObjects();
    bool fields = objs && FindObjectFields();
    if (!fields) {
        snprintf(s_status, sizeof(s_status), "Engine: not found (%s)", !names ? "names" : !objs ? "objects" : "fields");
        Log("%s - co-op features that need the engine are off. Please send coop.log.", s_status);
        return 0;
    }
    // Self-check: the "Class" class must be found by name.
    bool sawClass = false;
    for (int i = 0, n = EngineObjectCount(); i < n && !sawClass; ++i)
        if (auto o = EngineObject(i)) sawClass = EngineObjectName(o) == "Class" && EngineObjectClass(o) == o;
    if (!sawClass) { snprintf(s_status, sizeof(s_status), "Engine: self-check failed"); Log("%s", s_status); return 0; }
    WriteDump();
    snprintf(s_status, sizeof(s_status), "Engine: %d objects, %d names (%u ms)", EngineObjectCount(), EngineNameCount(), GetTickCount() - t0);
    Log("%s", s_status);
    s_ready = true;
    return 0;
}

void EngineStartScan() {
    static bool started = false;
    if (started) return;
    started = true;
    snprintf(s_status, sizeof(s_status), "Engine: scanning...");
    HANDLE t = CreateThread(nullptr, 0, ScanThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
}

bool EngineReady() { return s_ready; }
const EngineLayout& Engine() { return L; }
const char* EngineStatus() { return s_status; }
