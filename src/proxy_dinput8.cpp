// dinput8.dll proxy: the game loads this file instead of Windows' dinput8.dll.
// Every DirectInput call is passed straight on to the real dinput8.dll from the system folder.
#include <windows.h>
#include <unknwn.h>
#include "log.h"
#include "input.h"

static HMODULE g_real = nullptr;

static FARPROC Real(const char* name) {
    if (!g_real) {
        wchar_t path[MAX_PATH];
        GetSystemDirectoryW(path, MAX_PATH);   // SysWOW64 for a 32-bit game (WOW64 redirection)
        wcscat_s(path, L"\\dinput8.dll");
        g_real = LoadLibraryW(path);
        if (!g_real) { Log("ERROR: could not load the real dinput8.dll"); return nullptr; }
    }
    return GetProcAddress(g_real, name);
}

extern "C" {
HRESULT WINAPI Proxy_DirectInput8Create(HINSTANCE h, DWORD v, REFIID r, LPVOID* o, LPUNKNOWN u) {
    using F = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
    F f = (F)Real("DirectInput8Create");
    HRESULT hr = f ? f(h, v, r, o, u) : E_FAIL;
    if (SUCCEEDED(hr) && o && *o) InputHookDirectInput(*o);
    return hr;
}
HRESULT WINAPI Proxy_DllCanUnloadNow() {
    using F = HRESULT(WINAPI*)();
    F f = (F)Real("DllCanUnloadNow");
    return f ? f() : S_FALSE;
}
HRESULT WINAPI Proxy_DllGetClassObject(REFCLSID c, REFIID r, LPVOID* o) {
    using F = HRESULT(WINAPI*)(REFCLSID, REFIID, LPVOID*);
    F f = (F)Real("DllGetClassObject");
    return f ? f(c, r, o) : E_FAIL;
}
HRESULT WINAPI Proxy_DllRegisterServer() {
    using F = HRESULT(WINAPI*)();
    F f = (F)Real("DllRegisterServer");
    return f ? f() : E_FAIL;
}
HRESULT WINAPI Proxy_DllUnregisterServer() {
    using F = HRESULT(WINAPI*)();
    F f = (F)Real("DllUnregisterServer");
    return f ? f() : E_FAIL;
}
}
