// BioShock Remastered Co-op: entry point.
// DllMain does almost nothing (Windows forbids heavy work there); the real start-up runs on its own thread.
#include <windows.h>
#include "log.h"
#include "overlay.h"
#include "version.h"
#include "session.h"

HMODULE g_self = nullptr;

static DWORD WINAPI StartThread(LPVOID) {
    Log("BioShock Co-op %s starting (game exe base %p)", COOP_VERSION, GetModuleHandleW(nullptr));
    SessionInit();
    if (!OverlayInstall()) Log("Overlay could not be installed - the game keeps running normally without it.");
    return 0;
}

BOOL WINAPI DllMain(HMODULE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = self;
        DisableThreadLibraryCalls(self);
        LogInit();      // only creates the log file; everything else waits for the start thread
        HANDLE t = CreateThread(nullptr, 0, StartThread, nullptr, 0, nullptr);
        if (t) CloseHandle(t);
    }
    return TRUE;
}
