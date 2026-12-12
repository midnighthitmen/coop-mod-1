#include <windows.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include <unordered_set>
#include <algorithm>
#include "engine.h"
#include "log.h"
#include "script.h"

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
    // Outer: following it ends (null) within a few steps, and the last object is a Package.
    int bestOuter = 0;
    for (int off = 4; off <= 0x40; off += 4) {
        if (off == L.objIndex || off == L.objClass || off == L.objName) continue;
        int good = 0, hasOuter = 0;
        for (auto o : objs) {
            uintptr_t cur = o, next = U32(o + off);
            if (next) ++hasOuter;
            int steps = 0;
            while (next && all.count(next) && steps < 8) { cur = next; next = U32(cur + off); ++steps; }
            if (next == 0 && cur != o && EngineObjectName(EngineObjectClass((void*)cur)) == "Package") ++good;
            else if (next == 0 && cur == o && EngineObjectName(EngineObjectClass((void*)o)) == "Package") ++good;
        }
        if (good >= (int)objs.size() * 95 / 100 && hasOuter > (int)objs.size() / 2 && good > bestOuter) { bestOuter = good; L.objOuter = off; }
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

// ---------------- reflection ----------------
bool EngineRead(uintptr_t addr, void* out, size_t n) { return ReadRaw(addr, out, n); }
static uintptr_t Outer(uintptr_t o) { return L.objOuter >= 0 ? U32(o + L.objOuter) : 0; }

std::string EnginePath(void* obj) {
    if (!obj) return "None";
    std::string path = EngineObjectName(obj);
    uintptr_t o = Outer((uintptr_t)obj);
    for (int d = 0; o && d < 8; ++d) { path = EngineObjectName((void*)o) + "." + path; o = Outer(o); }
    return path;
}

void* EngineFindClass(const char* package, const char* name) {
    for (int i = 0, n = EngineObjectCount(); i < n; ++i) {
        void* o = EngineObject(i);
        if (!o || EngineObjectName(o) != name) continue;
        if (EngineObjectName(EngineObjectClass(o)) != "Class") continue;
        uintptr_t out = Outer((uintptr_t)o);
        if (out && EngineObjectName((void*)out) == package) return o;
    }
    return nullptr;
}

static uintptr_t Super(uintptr_t cls) { return L.structSuper >= 0 ? U32(cls + L.structSuper) : 0; }

bool EngineIsA(void* obj, void* cls) {
    if (!obj || !cls) return false;
    for (uintptr_t c = (uintptr_t)EngineObjectClass(obj), d = 0; c && d < 32; c = Super(c), ++d)
        if (c == (uintptr_t)cls) return true;
    return false;
}

static uintptr_t TopPackage(uintptr_t o) {
    uintptr_t top = o;
    for (int d = 0; d < 10; ++d) { uintptr_t n = Outer(top); if (!n) break; top = n; }
    return top;
}

bool EngineIsInstance(void* obj) {
    if (!obj) return false;
    void* cls = EngineObjectClass(obj);
    if (!cls) return false;
    if (EngineObjectName(obj).rfind("Default__", 0) == 0) return false;
    return TopPackage((uintptr_t)obj) != TopPackage((uintptr_t)cls);   // lives in a map, not in the class's script package
}

static uintptr_t FindPropertyObject(void* cls, const char* prop) {
    for (uintptr_t c = (uintptr_t)cls, d = 0; c && d < 32; c = Super(c), ++d) {
        uintptr_t f = U32(c + L.structChildren);
        for (int k = 0; f && k < 4000; ++k, f = U32(f + L.fieldNext))
            if (EngineObjectName((void*)f) == prop && EngineObjectName(EngineObjectClass((void*)f)).find("Property") != std::string::npos)
                return f;
    }
    return 0;
}

BoolProp EngineBoolProperty(void* cls, const char* prop) {
    BoolProp b;
    uintptr_t f = FindPropertyObject(cls, prop);
    if (!f || L.boolMask < 0 || EngineObjectName(EngineObjectClass((void*)f)) != "BoolProperty") return b;
    b.offset = (int)U32(f + L.propOffset);
    b.mask = U32(f + L.boolMask);
    return b;
}

bool EngineReadBool(void* obj, const BoolProp& b) {
    if (!obj || !b.ok()) return false;
    return (U32((uintptr_t)obj + b.offset) & b.mask) != 0;
}

bool EngineWrite(uintptr_t addr, const void* in, size_t n) {
    if (addr < 0x10000) return false;
    __try { memcpy((void*)addr, in, n); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

std::string EngineLevelName(void* obj) {
    return obj ? EngineObjectName((void*)TopPackage((uintptr_t)obj)) : "";
}

int EnginePropertyOffset(void* cls, const char* prop) {
    if (L.propOffset < 0) return -1;
    for (uintptr_t c = (uintptr_t)cls, d = 0; c && d < 32; c = Super(c), ++d) {
        uintptr_t f = U32(c + L.structChildren);
        for (int k = 0; f && k < 4000; ++k, f = U32(f + L.fieldNext))
            if (EngineObjectName((void*)f) == prop && EngineObjectName(EngineObjectClass((void*)f)).find("Property") != std::string::npos)
                return (int)U32(f + L.propOffset);
    }
    return -1;
}

static std::vector<uintptr_t> FieldsOf(uintptr_t cls, int childrenOff, int nextOff) {
    std::vector<uintptr_t> v;
    uintptr_t f = U32(cls + childrenOff);
    for (int k = 0; f && k < 4000; ++k) { v.push_back(f); f = U32(f + nextOff); }
    return v;
}

static bool FindReflection() {
    uintptr_t object = (uintptr_t)EngineFindClass("Core", "Object");
    uintptr_t actor = (uintptr_t)EngineFindClass("Engine", "Actor");
    uintptr_t pawn = (uintptr_t)EngineFindClass("Engine", "Pawn");
    if (!object || !actor || !pawn) { Log("Engine: core classes not found"); return false; }
    const int lo = 0x20, hi = 0xC0;
    for (int off = lo; off <= hi; off += 4)
        if (U32(pawn + off) == actor && U32(actor + off) == object) { L.structSuper = off; break; }
    // Children + Next: a chain of 30+ objects all owned by Actor.
    for (int c = lo; c <= hi && L.fieldNext < 0; c += 4) {
        if (c == L.structSuper || c == L.objOuter) continue;
        uintptr_t first = U32(actor + c);
        if (!first || Outer(first) != actor) continue;
        for (int nx = 0x20; nx <= 0x60; nx += 4) {
            auto f = FieldsOf(actor, c, nx);
            bool ok = f.size() >= 30;
            for (auto x : f) ok = ok && Outer(x) == actor;
            if (ok) { L.structChildren = c; L.fieldNext = nx; break; }
        }
    }
    if (L.structSuper < 0 || L.fieldNext < 0) { Log("Engine: struct layout not found (super %d, next %d)", L.structSuper, L.fieldNext); return false; }
    // Properties of Actor, by kind.
    auto fields = FieldsOf(actor, L.structChildren, L.fieldNext);
    struct P { uintptr_t o; std::string name, kind; };
    std::vector<P> props;
    for (auto f : fields) {
        std::string k = EngineObjectName(EngineObjectClass((void*)f));
        if (k.find("Property") != std::string::npos) props.push_back({ f, EngineObjectName((void*)f), k });
    }
    for (int es = 0x20; es <= 0x80 && L.propElementSize < 0; es += 4) {
        int checked = 0; bool ok = true;
        for (auto& p : props) {
            uint32_t v = U32(p.o + es);
            if (p.kind == "IntProperty" || p.kind == "FloatProperty") { ok &= v == 4; ++checked; }
            else if (p.kind == "ByteProperty") { ok &= v == 1; ++checked; }
            else if (p.name == "Location") { ok &= v == 12; ++checked; }
        }
        if (ok && checked >= 10) L.propElementSize = es;
    }
    for (int po = 0x20; po <= 0x80 && L.propOffset < 0 && L.propElementSize >= 0; po += 4) {
        if (po == L.propElementSize) continue;
        bool ok = true; int n = 0;
        std::unordered_set<uint32_t> seen;
        for (auto& p : props) {
            if (p.kind == "BoolProperty") continue;
            uint32_t v = U32(p.o + po);
            ok &= v >= 0x30 && v < 0x4000 && seen.insert(v).second;
            if (p.kind == "IntProperty" || p.kind == "FloatProperty" || p.kind == "ObjectProperty") ok &= (v % 4) == 0;
            ++n;
        }
        if (ok && n >= 20) L.propOffset = po;
    }
    // UBoolProperty bit mask: a field where every bool property holds a single bit, with several different bits in use.
    for (int bm = L.propOffset + 4; bm <= L.propOffset + 0x40 && L.boolMask < 0; bm += 4) {
        bool ok = true; std::unordered_set<uint32_t> bits; int n = 0;
        for (auto& p : props) {
            if (p.kind != "BoolProperty") continue;
            uint32_t v = U32(p.o + bm);
            ok &= v != 0 && (v & (v - 1)) == 0;
            bits.insert(v); ++n;
        }
        if (ok && n >= 10 && bits.size() >= 4) L.boolMask = bm;
    }
    Log("Engine: reflection: Super +0x%X, Children +0x%X, Next +0x%X, ElementSize +0x%X, Offset +0x%X, BoolMask +0x%X (%d Actor properties)",
        L.structSuper, L.structChildren, L.fieldNext, L.propElementSize, L.propOffset, L.boolMask, (int)props.size());
    if (L.propOffset < 0) return false;
    int loc = EnginePropertyOffset((void*)actor, "Location"), rot = EnginePropertyOffset((void*)actor, "Rotation");
    int pw = EnginePropertyOffset((void*)EngineFindClass("Engine", "Controller"), "Pawn");
    Log("Engine: Actor.Location +0x%X, Actor.Rotation +0x%X, Controller.Pawn +0x%X", loc, rot, pw);
    return loc > 0 && rot > 0 && pw > 0;
}

// Logs where each player controller's pawn is, every few seconds (dev check: does the reading make sense?).
static void WorldReport() {
    static void* pcCls = EngineFindClass("Engine", "PlayerController");
    static void* ctrlCls = EngineFindClass("Engine", "Controller");
    static void* actorCls = EngineFindClass("Engine", "Actor");
    static int pawnOff = EnginePropertyOffset(ctrlCls, "Pawn");
    static int locOff = EnginePropertyOffset(actorCls, "Location");
    static int rotOff = EnginePropertyOffset(actorCls, "Rotation");
    int found = 0;
    for (int i = 0, n = EngineObjectCount(); i < n; ++i) {
        void* o = EngineObject(i);
        if (!o || !EngineIsA(o, pcCls) || !EngineIsInstance(o)) continue;
        ++found;
        uintptr_t pawn = U32((uintptr_t)o + pawnOff);
        float loc[3] = {}; int rot[3] = {};
        if (pawn) { ReadRaw(pawn + locOff, loc, sizeof(loc)); ReadRaw(pawn + rotOff, rot, sizeof(rot)); }
        Log("World: %s -> pawn %s at (%.0f, %.0f, %.0f) yaw %d", EnginePath(o).c_str(),
            pawn ? EngineObjectName(EngineObjectClass((void*)pawn)).c_str() : "none", loc[0], loc[1], loc[2], rot[1] & 0xFFFF);
    }
    static int lastFound = -1;
    if (found == 0 && lastFound != 0) Log("World: no player in the world (main menu?)");
    lastFound = found;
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
    if (!FindReflection()) {
        snprintf(s_status, sizeof(s_status), "Engine: found, but not its type info");
        Log("%s", s_status);
        return 0;
    }
    snprintf(s_status, sizeof(s_status), "Engine: %d objects, %d names (%u ms)", EngineObjectCount(), EngineNameCount(), GetTickCount() - t0);
    Log("%s", s_status);
    s_ready = true;
    ScriptInstall();
    for (int tick = 1;; ++tick) {
        Sleep(1000);
        DevCommandsPoll();
        if (tick % 60 == 0) WorldReport();   // position check once a minute
    }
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

void* EngineSuperClass(void* cls) { return cls ? (void*)Super((uintptr_t)cls) : nullptr; }
void* EngineObjectOuter(void* obj) { return obj ? (void*)Outer((uintptr_t)obj) : nullptr; }
