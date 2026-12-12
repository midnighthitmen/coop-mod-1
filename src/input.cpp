#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>
#include <atomic>
#include <algorithm>
#include "MinHook.h"
#include "imgui.h"
#include "backends/imgui_impl_win32.h"
#include "input.h"
#include "log.h"
#include "script.h"
#include "hooks.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

static std::atomic<bool> s_menu{ false };
static std::atomic<long> s_dx{ 0 }, s_dy{ 0 }, s_wheel{ 0 };
static std::atomic<int> s_buttons{ 0 };          // bit0 left, bit1 right, bit2 middle (from DirectInput)
static std::atomic<bool> s_diMouseSeen{ false };
static std::atomic<DWORD> s_lastWinMouse{ 0 };
static void* s_mouseDevs[4] = {};                // the game's DirectInput mouse devices (it makes more than one)
static void* s_kbDevs[4] = {};
static bool IsKeyboardDev(void* d) { for (void* k : s_kbDevs) if (k && k == d) return true; return false; }
static bool IsMouseDev(void* d) { for (void* m : s_mouseDevs) if (m && m == d) return true; return false; }
static float s_cx = -1, s_cy = -1;               // our own cursor when the mouse comes from DirectInput

bool MenuOpen() { return s_menu.load(); }
void SetMenuOpen(bool open) {
    if (open && !s_menu) { s_dx = 0; s_dy = 0; s_wheel = 0; }
    s_menu = open;
    if (open) ClipCursor(nullptr);   // goes through our hook: frees the cursor right away
}

// ---------------- DirectInput ----------------
using FnCreateDevice = HRESULT(STDMETHODCALLTYPE*)(void*, REFGUID, void**, LPUNKNOWN);
using FnGetState     = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, LPVOID);
using FnGetData      = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD);
static FnCreateDevice s_origCreate = nullptr;
static FnGetState s_origState = nullptr;
static FnGetData s_origData = nullptr;

// dev: hold the left mouse button / the R key for the game until the given time (tests firing and reloading)
static volatile DWORD s_devFireUntil = 0, s_devReloadUntil = 0;
void InputDevHold(int what, DWORD ms) { (what == 0 ? s_devFireUntil : s_devReloadUntil) = GetTickCount() + ms; }

static HRESULT STDMETHODCALLTYPE HookGetState(void* self, DWORD cb, LPVOID data) {
    ScriptPumpFromInput();
    HRESULT hr = s_origState(self, cb, data);
    if (SUCCEEDED(hr) && data && !s_menu) {
        DWORD now = GetTickCount();
        if ((cb == sizeof(DIMOUSESTATE) || cb == sizeof(DIMOUSESTATE2)) && now < s_devFireUntil) ((DIMOUSESTATE*)data)->rgbButtons[0] = 0x80;
        if (cb == 256 && now < s_devReloadUntil) ((BYTE*)data)[0x13] = 0x80;   // DIK_R
    }
    if (SUCCEEDED(hr) && s_menu && data) {
        if (cb == sizeof(DIMOUSESTATE) || cb == sizeof(DIMOUSESTATE2)) {
            auto* m = (DIMOUSESTATE*)data;
            s_dx += m->lX; s_dy += m->lY; s_wheel += m->lZ;
            s_buttons = (m->rgbButtons[0] & 0x80 ? 1 : 0) | (m->rgbButtons[1] & 0x80 ? 2 : 0) | (m->rgbButtons[2] & 0x80 ? 4 : 0);
            s_diMouseSeen = true;
        }
        // Mouse and keyboard: the game sees no movement, no keys. Controllers are left alone (zeroed joystick
        // axes would read as "stick pushed fully left").
        if (cb == sizeof(DIMOUSESTATE) || cb == sizeof(DIMOUSESTATE2) || cb == 256) memset(data, 0, cb);
    }
    return hr;
}

static HRESULT STDMETHODCALLTYPE HookGetData(void* self, DWORD cbObj, LPDIDEVICEOBJECTDATA rg, LPDWORD inOut, DWORD flags) {
    ScriptPumpFromInput();
    HRESULT hr = s_origData(self, cbObj, rg, inOut, flags);
    if (SUCCEEDED(hr) && s_menu && inOut) {
        if (IsMouseDev(self) && rg) {
            for (DWORD i = 0; i < *inOut; ++i) {
                auto* e = (DIDEVICEOBJECTDATA*)((BYTE*)rg + i * cbObj);
                switch (e->dwOfs) {
                    case DIMOFS_X: s_dx += (LONG)e->dwData; break;
                    case DIMOFS_Y: s_dy += (LONG)e->dwData; break;
                    case DIMOFS_Z: s_wheel += (LONG)e->dwData; break;
                    case DIMOFS_BUTTON0: s_buttons = (s_buttons & ~1) | ((e->dwData & 0x80) ? 1 : 0); break;
                    case DIMOFS_BUTTON1: s_buttons = (s_buttons & ~2) | ((e->dwData & 0x80) ? 2 : 0); break;
                    case DIMOFS_BUTTON2: s_buttons = (s_buttons & ~4) | ((e->dwData & 0x80) ? 4 : 0); break;
                }
            }
            s_diMouseSeen = true;
        }
        if (!(flags & DIGDD_PEEK) && (IsMouseDev(self) || IsKeyboardDev(self))) *inOut = 0;
    }
    return hr;
}

static void HookDeviceVtable(void* dev) {
    void** vt = *(void***)dev;
    static bool done = false;    // all of the game's devices share one implementation in dinput8.dll
    if (done) return;
    done = true;
    bool ok = MH_CreateHook(vt[9], (void*)&HookGetState, (void**)&s_origState) == MH_OK &&
              MH_CreateHook(vt[10], (void*)&HookGetData, (void**)&s_origData) == MH_OK &&
              MH_EnableHook(vt[9]) == MH_OK && MH_EnableHook(vt[10]) == MH_OK;
    Log("Input: DirectInput device hooks %s", ok ? "installed" : "FAILED");
}

static HRESULT STDMETHODCALLTYPE HookCreateDevice(void* self, REFGUID g, void** out, LPUNKNOWN u) {
    HRESULT hr = s_origCreate(self, g, out, u);
    if (SUCCEEDED(hr) && out && *out) {
        bool mouse = IsEqualGUID(g, GUID_SysMouse) != 0, kb = IsEqualGUID(g, GUID_SysKeyboard) != 0;
        Log("Input: game created a DirectInput %s", mouse ? "mouse" : kb ? "keyboard" : "device (other)");
        if (mouse) { for (void*& m : s_mouseDevs) if (!m) { m = *out; break; } }
        if (kb) { for (void*& k : s_kbDevs) if (!k) { k = *out; break; } }
        HookDeviceVtable(*out);
    }
    return hr;
}

void InputHookDirectInput(void* di) {
    static bool done = false;
    if (done || !di) return;
    done = true;
    if (!HooksInit()) return;
    void** vt = *(void***)di;
    bool ok = MH_CreateHook(vt[3], (void*)&HookCreateDevice, (void**)&s_origCreate) == MH_OK && MH_EnableHook(vt[3]) == MH_OK;
    Log("Input: DirectInput CreateDevice hook %s", ok ? "installed" : "FAILED");
}

// ---------------- cursor ----------------
// For mouse-look the game snaps the Windows cursor back to the middle of the window (and may clip it). While the menu is
// open we skip that, so the menu's cursor moves freely.
using FnSetCursorPos = BOOL(WINAPI*)(int, int);
using FnClipCursor = BOOL(WINAPI*)(const RECT*);
static FnSetCursorPos s_origSetCursorPos = nullptr;
static FnClipCursor s_origClipCursor = nullptr;

static BOOL WINAPI HookSetCursorPos(int x, int y) {
    if (s_menu) return TRUE;
    return s_origSetCursorPos(x, y);
}
static BOOL WINAPI HookClipCursor(const RECT* r) {
    if (s_menu) return s_origClipCursor(nullptr);
    return s_origClipCursor(r);
}

static void HookCursorFunctions() {
    static bool done = false;
    if (done || !HooksInit()) return;
    done = true;
    bool ok = MH_CreateHookApi(L"user32", "SetCursorPos", (void*)&HookSetCursorPos, (void**)&s_origSetCursorPos) == MH_OK &&
              MH_CreateHookApi(L"user32", "ClipCursor", (void*)&HookClipCursor, (void**)&s_origClipCursor) == MH_OK &&
              MH_EnableHook(MH_ALL_HOOKS) == MH_OK;
    Log("Input: cursor hooks %s", ok ? "installed" : "FAILED");
}

// ---------------- window messages ----------------
static WNDPROC s_origWndProc = nullptr;

static LRESULT CALLBACK HookWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (s_menu) {
        bool mouseMsg = (m >= WM_MOUSEFIRST && m <= WM_MOUSELAST);
        if (m == WM_MOUSEMOVE) s_lastWinMouse = GetTickCount();
        ImGui_ImplWin32_WndProcHandler(h, m, w, l);
        bool keyMsg = (m >= WM_KEYFIRST && m <= WM_KEYLAST);
        if (mouseMsg || keyMsg || m == WM_INPUT) {
            if (m == WM_INPUT) DefWindowProcW(h, m, w, l);   // lets Windows clean up the raw-input buffer
            return 0;                                        // swallowed: the game doesn't get it
        }
        if (m == WM_SETCURSOR) { SetCursor(nullptr); return TRUE; }
    }
    return CallWindowProcW(s_origWndProc, h, m, w, l);
}

void InputInstallWndProc(HWND hwnd) {
    if (s_origWndProc || !hwnd) return;
    HookCursorFunctions();
    s_origWndProc = (WNDPROC)SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)HookWndProc);
    Log("Input: window hook %s", s_origWndProc ? "installed" : "FAILED");
}

// ---------------- feed ImGui ----------------
void InputFeedImGui() {
    ImGuiIO& io = ImGui::GetIO();
    io.MouseDrawCursor = s_menu.load();
    long dx = s_dx.exchange(0), dy = s_dy.exchange(0), wheel = s_wheel.exchange(0);
    if (!s_menu) return;
    // Windows mouse messages win when they're arriving; otherwise use DirectInput movement (exclusive-mode mouse).
    bool winMouse = GetTickCount() - s_lastWinMouse.load() < 300;
    if (winMouse || !s_diMouseSeen) return;
    if (s_cx < 0) { s_cx = io.DisplaySize.x * 0.5f; s_cy = io.DisplaySize.y * 0.5f; }
    s_cx = (std::min)((std::max)(s_cx + dx, 0.0f), io.DisplaySize.x - 1);
    s_cy = (std::min)((std::max)(s_cy + dy, 0.0f), io.DisplaySize.y - 1);
    io.AddMousePosEvent(s_cx, s_cy);
    int b = s_buttons.load();
    io.AddMouseButtonEvent(0, (b & 1) != 0);
    io.AddMouseButtonEvent(1, (b & 2) != 0);
    io.AddMouseButtonEvent(2, (b & 4) != 0);
    if (wheel) io.AddMouseWheelEvent(0, wheel / 120.0f);
}
