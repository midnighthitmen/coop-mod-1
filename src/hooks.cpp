#include <mutex>
#include "MinHook.h"
#include "hooks.h"
#include "log.h"

bool HooksInit() {
    static std::once_flag once;
    static bool ok = false;
    std::call_once(once, [] {
        MH_STATUS s = MH_Initialize();
        ok = (s == MH_OK || s == MH_ERROR_ALREADY_INITIALIZED);
        if (!ok) Log("MinHook init failed (%d)", (int)s);
    });
    return ok;
}
