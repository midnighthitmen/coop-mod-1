#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include "MinHook.h"
#include "imgui.h"
#include "backends/imgui_impl_win32.h"
#include "backends/imgui_impl_dx11.h"
#include "overlay.h"
#include "steam.h"
#include "log.h"
#include "version.h"

using FnPresent = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
static FnPresent s_origPresent = nullptr;

static bool s_ready = false;       // ImGui set up on the game's device
static bool s_failed = false;      // device isn't D3D11 (e.g. D3D10 mode): overlay stays off
static bool s_visible = true;
static bool s_keyWasDown = false;
static ID3D11Device* s_dev = nullptr;
static ID3D11DeviceContext* s_ctx = nullptr;
static HWND s_hwnd = nullptr;
static unsigned long long s_frames = 0;

static bool SetupImGui(IDXGISwapChain* sc) {
    if (FAILED(sc->GetDevice(__uuidof(ID3D11Device), (void**)&s_dev))) {
        Log("Overlay: the game's swap chain is not Direct3D 11 - overlay disabled. (Is the game in DX10 mode?)");
        return false;
    }
    s_dev->GetImmediateContext(&s_ctx);
    DXGI_SWAP_CHAIN_DESC d{};
    sc->GetDesc(&d);
    s_hwnd = d.OutputWindow;
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;   // don't write imgui.ini into the game folder
    io.LogFilename = nullptr;
    ImGui::StyleColorsDark();
    ImGui_ImplWin32_Init(s_hwnd);
    ImGui_ImplDX11_Init(s_dev, s_ctx);
    Log("Overlay: ready on D3D11, %ux%u, window %p", d.BufferDesc.Width, d.BufferDesc.Height, s_hwnd);
    return true;
}

static void DrawOverlay() {
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.6f);
    ImGuiWindowFlags f = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                         ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
    if (ImGui::Begin("##coop_status", nullptr, f)) {
        ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.5f, 1.0f), "BioShock Co-op %s - mod loaded", COOP_VERSION);
        if (SteamReady()) ImGui::Text("Steam: %s", SteamPersonaName());
        else              ImGui::TextColored(ImVec4(1, 0.6f, 0.3f, 1), "Steam: not ready");
        ImGui::Text("%.0f fps", ImGui::GetIO().Framerate);
        ImGui::TextDisabled("F8: hide/show");
    }
    ImGui::End();
}

static HRESULT STDMETHODCALLTYPE HookPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    if (s_frames++ == 0) Log("Overlay: first frame presented");
    if (!s_ready && !s_failed) {
        s_ready = SetupImGui(sc);
        s_failed = !s_ready;
    }
    bool down = (GetAsyncKeyState(VK_F8) & 0x8000) != 0;
    if (down && !s_keyWasDown && GetForegroundWindow() == s_hwnd) s_visible = !s_visible;
    s_keyWasDown = down;

    if (s_ready && s_visible && !(flags & DXGI_PRESENT_TEST)) {
        ID3D11Texture2D* back = nullptr;
        ID3D11RenderTargetView* rtv = nullptr;
        if (SUCCEEDED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&back)) &&
            SUCCEEDED(s_dev->CreateRenderTargetView(back, nullptr, &rtv))) {
            ImGui_ImplDX11_NewFrame();
            ImGui_ImplWin32_NewFrame();
            ImGui::NewFrame();
            DrawOverlay();
            ImGui::Render();
            // Keep the game's render target binding intact.
            ID3D11RenderTargetView* oldRtv = nullptr; ID3D11DepthStencilView* oldDsv = nullptr;
            s_ctx->OMGetRenderTargets(1, &oldRtv, &oldDsv);
            s_ctx->OMSetRenderTargets(1, &rtv, nullptr);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            s_ctx->OMSetRenderTargets(1, &oldRtv, oldDsv);
            if (oldRtv) oldRtv->Release();
            if (oldDsv) oldDsv->Release();
        }
        if (rtv) rtv->Release();
        if (back) back->Release();
    }
    return s_origPresent(sc, sync, flags);
}

// Make a throwaway device + swap chain on a hidden window just to read the address of Present.
static void* FindPresentAddress() {
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"CoopDummyWindow";
    RegisterClassExW(&wc);
    HWND w = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 1;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = w;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    IDXGISwapChain* sc = nullptr; ID3D11Device* dev = nullptr; ID3D11DeviceContext* ctx = nullptr;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                               D3D11_SDK_VERSION, &sd, &sc, &dev, nullptr, &ctx);
    void* present = nullptr;
    if (SUCCEEDED(hr)) present = (*(void***)sc)[8];   // IDXGISwapChain::Present is vtable slot 8
    else Log("Overlay: dummy D3D11 device failed (0x%08X)", (unsigned)hr);
    if (sc) sc->Release();
    if (ctx) ctx->Release();
    if (dev) dev->Release();
    DestroyWindow(w);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return present;
}

bool OverlayInstall() {
    void* present = FindPresentAddress();
    if (!present) return false;
    if (MH_Initialize() != MH_OK) { Log("Overlay: MinHook init failed"); return false; }
    if (MH_CreateHook(present, (void*)&HookPresent, (void**)&s_origPresent) != MH_OK ||
        MH_EnableHook(present) != MH_OK) {
        Log("Overlay: could not hook Present");
        return false;
    }
    Log("Overlay: Present hooked at %p", present);
    return true;
}
