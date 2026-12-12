#include <windows.h>
#include "steam.h"
#include "log.h"

// Steam "flat" C API, as exported by the game's steam_api.dll (SDK interfaces SteamFriends017 etc.)
using FnSteamFriends   = void* (__cdecl*)();
using FnGetPersonaName = const char* (__cdecl*)(void* self);

static FnSteamFriends   s_friends = nullptr;
static FnGetPersonaName s_persona = nullptr;
static bool s_tried = false;

static void Resolve() {
    if (s_tried) return;
    s_tried = true;
    HMODULE h = GetModuleHandleW(L"steam_api.dll");
    if (!h) { Log("Steam: steam_api.dll not loaded"); return; }
    s_friends = (FnSteamFriends)GetProcAddress(h, "SteamAPI_SteamFriends_v017");
    s_persona = (FnGetPersonaName)GetProcAddress(h, "SteamAPI_ISteamFriends_GetPersonaName");
    Log("Steam: flat API %s", (s_friends && s_persona) ? "found" : "MISSING");
}

bool SteamReady() {
    Resolve();
    return s_friends && s_persona && s_friends() != nullptr;
}

const char* SteamPersonaName() {
    if (!SteamReady()) return "";
    const char* n = s_persona(s_friends());
    return n ? n : "";
}
