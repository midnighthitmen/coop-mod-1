#pragma once
// Access to the game engine (Unreal Engine 2.5 "Vengeance") from inside the game.
// Found at run time by scanning memory for the engine's object and name tables, with self-checks,
// so small game patches don't break it. Every read is guarded: a wrong guess logs an error instead of crashing.
#include <cstdint>
#include <string>

struct EngineLayout {
    uintptr_t gObjects = 0;      // address of TArray<UObject*> (data, num, max)
    uintptr_t gNames = 0;        // address of TArray<FNameEntry*>
    int nameTextOffset = -1;     // where the text starts inside an FNameEntry
    bool nameWide = true;        // UTF-16 names (Unreal 2 uses wide chars)
    int objIndex = -1;           // UObject field offsets
    int objName = -1;
    int objClass = -1;
    int objOuter = -1;
    // reflection (UStruct / UField / UProperty)
    int structSuper = -1;
    int structChildren = -1;
    int fieldNext = -1;
    int propElementSize = -1;
    int propOffset = -1;
    int boolMask = -1;           // UBoolProperty: which bit inside the 32-bit word
};

bool EngineReady();                  // the scan finished and passed its checks
const EngineLayout& Engine();
int EngineObjectCount();
int EngineNameCount();
const char* EngineStatus();          // one line for the overlay
void EngineStartScan();              // runs on its own thread once the game has drawn some frames

// Object helpers (all safe: return empty/null on bad memory)
void* EngineObject(int index);
std::string EngineName(int nameIndex);
std::string EngineObjectName(void* obj);
void* EngineObjectClass(void* obj);
std::string EngineFullName(void* obj);   // "ClassName Outer.Name"
std::string EnginePath(void* obj);       // "Outer.Name"
void* EngineFindClass(const char* package, const char* name);
bool EngineIsA(void* obj, void* cls);
int EnginePropertyOffset(void* cls, const char* prop);   // searches the class and its parents; -1 if not found
bool EngineIsInstance(void* obj);        // a live object in the world (not a class/template in a script package)
bool EngineRead(uintptr_t addr, void* out, size_t n);
bool EngineWrite(uintptr_t addr, const void* in, size_t n);
struct BoolProp { int offset = -1; uint32_t mask = 0; bool ok() const { return offset >= 0 && mask; } };
BoolProp EngineBoolProperty(void* cls, const char* prop);
bool EngineReadBool(void* obj, const BoolProp& b);
std::string EngineLevelName(void* obj);   // the map an object lives in, e.g. "0-Lighthouse" (top package name)
void* EngineSuperClass(void* cls);
void* EngineObjectOuter(void* obj);
