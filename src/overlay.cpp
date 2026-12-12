#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include "MinHook.h"
#include "imgui.h"
#include "backends/imgui_impl_win32.h"
#include "backends/imgui_impl_dx11.h"
#include "overlay.h"
#include "hooks.h"
#include "input.h"
#include "session.h"
#include "engine.h"
#include "world.h"
#include "sync.h"
#include <cmath>
#include <cstdio>
#include "steam.h"
#include "log.h"
#include "version.h"
#include "render.h"
#include <string>
#include <cstring>

// Keys: F10 opens/closes the co-op menu (BioShock doesn't use F10; F8/F9 are its QuickSave/QuickLoad).
constexpr int kMenuKey = VK_F10;

using FnPresent = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
static FnPresent s_origPresent = nullptr;

static bool s_ready = false;       // ImGui set up on the game's device
static bool s_failed = false;      // device isn't D3D11 (e.g. D3D10 mode): overlay stays off
static bool s_keyWasDown = false, s_escWasDown = false;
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
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 6; st.FrameRounding = 4;
    // scale with resolution (designed at 1080p)
    float scale = d.BufferDesc.Height > 0 ? d.BufferDesc.Height / 1080.0f : 1.0f;
    if (scale < 1) scale = 1;
    io.FontGlobalScale = scale;
    st.ScaleAllSizes(scale);
    ImGui_ImplWin32_Init(s_hwnd);
    ImGui_ImplDX11_Init(s_dev, s_ctx);
    InputInstallWndProc(s_hwnd);
    RenderInstall(s_dev, s_ctx);
    Log("Overlay: ready on D3D11, %ux%u, window %p", d.BufferDesc.Width, d.BufferDesc.Height, s_hwnd);
    return true;
}

static void DrawStatusBox() {
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGuiWindowFlags f = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                         ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
    if (ImGui::Begin("##coop_status", nullptr, f)) {
        ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.5f, 1.0f), "BioShock Co-op %s", COOP_VERSION);
        if (SessionGetState() == SessionState::InLobby) {
            auto players = SessionPlayers();
            ImGui::Text("Co-op: %d/%d players%s", (int)players.size(), kMaxPlayers, SessionIsHost() ? " (host)" : "");
        }
        ImGui::TextColored(EngineReady() ? ImVec4(0.7f, 0.8f, 0.7f, 1) : ImVec4(1, 0.7f, 0.4f, 1), "%s", EngineStatus());
        if (const char* st = SyncStatus(); st && *st) ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s", st);
        ImGui::TextDisabled("F10: Co-op menu");
    }
    ImGui::End();
}

// ---------- name tags (through walls) ----------
static void DrawNameTags() {
    CameraView cam; std::vector<NameTag> tags;
    WorldGetTags(cam, tags);
    if (!cam.valid || tags.empty()) return;
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();   // under our menus, over the game
    float W = io.DisplaySize.x, H = io.DisplaySize.y, cx = W * 0.5f, cy = H * 0.5f;
    float cp = cosf(cam.pitch), sp = sinf(cam.pitch), cyw = cosf(cam.yaw), syw = sinf(cam.yaw);
    float fx = cp * cyw, fy = cp * syw, fz = sp;              // forward
    float rx = -syw, ry = cyw, rz = 0;                        // right
    float ux = -sp * cyw, uy = -sp * syw, uz = cp;            // up
    // The game's FOV is for a 4:3 screen; wider screens see more at the sides ("Hor+").
    float focal = cam.hfov > 0 ? (W * 0.5f) / LensTanHalfWidth(cam.hfov, cam.lock, cam.zoom, W / H)
                               : (H * 4.0f / 3.0f) * 0.5f / tanf(cam.fovDeg * 0.5f * 3.14159265f / 180.0f);
    for (auto& t : tags) {
        float dx = t.head.x - cam.loc.x, dy = t.head.y - cam.loc.y, dz = t.head.z - cam.loc.z;
        float x = dx * rx + dy * ry + dz * rz, y = dx * ux + dy * uy + dz * uz, z = dx * fx + dy * fy + dz * fz;
        float meters = sqrtf(dx * dx + dy * dy + dz * dz) / 75.0f;   // BioShock: the player is 136 units tall (~1.8 m), so ~75 units per metre
        char label[96];
        snprintf(label, sizeof(label), "%s  %.0f m", t.name.c_str(), meters);
        ImVec2 ts = ImGui::CalcTextSize(label);
        float sx = cx + x / (z > 1 ? z : 1) * focal, sy = cy - y / (z > 1 ? z : 1) * focal;
        bool onScreen = z > 1 && sx > 0 && sx < W && sy > 0 && sy < H;
        if (onScreen) {
            float a = meters < 3 ? 0.35f : 1.0f;    // fade when standing right next to each other
            ImVec2 p(sx - ts.x * 0.5f, sy - ts.y);
            dl->AddRectFilled(ImVec2(p.x - 6, p.y - 3), ImVec2(p.x + ts.x + 6, p.y + ts.y + 3), IM_COL32(0, 0, 0, (int)(140 * a)), 4);
            dl->AddText(p, IM_COL32(120, 230, 255, (int)(255 * a)), label);
        } else {
            // off screen or behind: arrow on the screen edge pointing the way
            float ax = x, ay = -y;
            if (z <= 1) { if (fabsf(ax) < 1e-3f) ax = 1; ay = (ay > 0 ? 1 : -1) * fabsf(ay); }
            float len = sqrtf(ax * ax + ay * ay); if (len < 1e-3f) len = 1;
            ax /= len; ay /= len;
            float margin = 60 * io.FontGlobalScale;
            float k = fminf((cx - margin) / (fabsf(ax) + 1e-3f), (cy - margin) / (fabsf(ay) + 1e-3f));
            ImVec2 c(cx + ax * k, cy + ay * k);
            float s = 14 * io.FontGlobalScale;
            ImVec2 tip(c.x + ax * s, c.y + ay * s), l(c.x - ay * s * 0.6f - ax * s * 0.5f, c.y + ax * s * 0.6f - ay * s * 0.5f),
                   r(c.x + ay * s * 0.6f - ax * s * 0.5f, c.y - ax * s * 0.6f - ay * s * 0.5f);
            dl->AddTriangleFilled(tip, l, r, IM_COL32(120, 230, 255, 230));
            ImVec2 p(c.x - ax * s * 1.6f - ts.x * 0.5f, c.y - ay * s * 1.6f - ts.y * 0.5f);
            dl->AddRectFilled(ImVec2(p.x - 5, p.y - 2), ImVec2(p.x + ts.x + 5, p.y + ts.y + 2), IM_COL32(0, 0, 0, 140), 4);
            dl->AddText(p, IM_COL32(120, 230, 255, 255), label);
        }
    }
}

// ---------- co-op menu ----------
static char s_nameBuf[64] = "";
static char s_pwBuf[32] = "";
static int s_vis = (int)LobbyVisibility::FriendsOnly;
static char s_joinPwBuf[32] = "";
static uint64_t s_pwPromptLobby = 0;     // lobby finder row asking for a password
static bool s_settingsLoaded = false;
static const ImVec4 kRed(1, 0.45f, 0.4f, 1), kDim(0.6f, 0.6f, 0.65f, 1), kGreen(0.4f, 1.0f, 0.5f, 1);

static void VisibilityRadios() {
    ImGui::RadioButton("Friends only", &s_vis, (int)LobbyVisibility::FriendsOnly);
    ImGui::SameLine(); ImGui::TextDisabled("- your Steam friends can see and join it");
    ImGui::RadioButton("Public", &s_vis, (int)LobbyVisibility::Public);
    ImGui::SameLine(); ImGui::TextDisabled("- anyone with the mod can find it");
    ImGui::RadioButton("Invite only", &s_vis, (int)LobbyVisibility::InviteOnly);
    ImGui::SameLine(); ImGui::TextDisabled("- only people you invite");
}

static LobbySettings SettingsFromUi() {
    LobbySettings s;
    s.name = s_nameBuf;
    s.visibility = (LobbyVisibility)s_vis;
    s.password = s_pwBuf;
    return s;
}

static void DrawHostTab(float w) {
    ImGui::TextUnformatted("Session name");
    ImGui::SetNextItemWidth(w);
    ImGui::InputTextWithHint("##name", (std::string(SteamPersonaName()) + "'s game").c_str(), s_nameBuf, sizeof(s_nameBuf));
    ImGui::Spacing();
    ImGui::TextUnformatted("Who can join");
    VisibilityRadios();
    ImGui::Spacing();
    ImGui::TextUnformatted("Password (optional)");
    ImGui::SetNextItemWidth(w);
    ImGui::InputTextWithHint("##pw", "leave empty for no password", s_pwBuf, sizeof(s_pwBuf), ImGuiInputTextFlags_Password);
    ImGui::Spacing();
    if (ImGui::Button("Host co-op session", ImVec2(w, 0))) SessionHost(SettingsFromUi());
    ImGui::TextWrapped("Friends can also join you from an invite, or by right-clicking you in their Steam friends list and choosing \"Join Game\".");
}

static void DrawFindTab(float w) {
    bool busy = SessionLobbyListBusy();
    if (busy) ImGui::BeginDisabled();
    if (ImGui::Button(busy ? "Searching..." : "Refresh", ImVec2(w, 0))) SessionRefreshLobbyList();
    if (busy) ImGui::EndDisabled();
    auto list = SessionLobbyList();
    if (list.empty()) { ImGui::TextDisabled(busy ? "Searching..." : "No sessions found. Press Refresh, or host your own."); return; }
    if (ImGui::BeginTable("lobbies", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY,
                          ImVec2(w, 320 * ImGui::GetIO().FontGlobalScale))) {
        ImGui::TableSetupColumn("Session", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Players", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableHeadersRow();
        for (auto& l : list) {
            ImGui::PushID((int)(l.lobby & 0x7fffffff));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%s%s", l.name.c_str(), l.hasPassword ? "  [password]" : "");
            ImGui::TextColored(kDim, "host: %s%s", l.hostName.c_str(), l.friendsOnly ? "  (friend's game)" : "");
            ImGui::TableNextColumn(); ImGui::Text("%d/%d", l.players, kMaxPlayers);
            ImGui::TableNextColumn(); ImGui::TextUnformatted(l.status.c_str());
            ImGui::TableNextColumn();
            bool full = l.players >= kMaxPlayers;
            if (!l.versionOk) ImGui::TextColored(kRed, "needs v%s", l.version.c_str());
            else if (full) ImGui::TextDisabled("full");
            else if (ImGui::Button("Join")) {
                if (l.hasPassword) { s_pwPromptLobby = l.lobby; s_joinPwBuf[0] = 0; }
                else SessionJoin(l.lobby, "");
            }
            if (s_pwPromptLobby == l.lobby) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                bool enter = ImGui::InputTextWithHint("##jpw", "password", s_joinPwBuf, sizeof(s_joinPwBuf),
                                                      ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
                ImGui::TableNextColumn(); ImGui::TableNextColumn(); ImGui::TableNextColumn();
                if (ImGui::Button("OK") || enter) { SessionJoin(l.lobby, s_joinPwBuf); s_pwPromptLobby = 0; }
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

static void DrawPlayers() {
    auto players = SessionPlayers();
    ImGui::Text("Players (%d/%d)", (int)players.size(), kMaxPlayers);
    if (ImGui::BeginTable("players", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Role", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Ping", ImGuiTableColumnFlags_WidthFixed);
        for (auto& p : players) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(p.name.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(p.isHost ? "Host" : "Player");
            ImGui::TableNextColumn();
            if (p.isLocal) ImGui::TextDisabled("you");
            else if (!p.welcomed) ImGui::TextDisabled("joining...");
            else if (p.pingMs < 0) ImGui::TextDisabled("connecting...");
            else ImGui::Text("%d ms", p.pingMs);
        }
        ImGui::EndTable();
    }
}

static void DrawSessionPanel(float w) {
    if (SessionIsHost()) {
        if (!s_settingsLoaded) {
            LobbySettings cur = SessionGetSettings();
            strncpy(s_nameBuf, cur.name.c_str(), sizeof(s_nameBuf) - 1);
            strncpy(s_pwBuf, cur.password.c_str(), sizeof(s_pwBuf) - 1);
            s_vis = (int)cur.visibility;
            s_settingsLoaded = true;
        }
        if (ImGui::CollapsingHeader("Session settings")) {
            ImGui::SetNextItemWidth(w);
            ImGui::InputText("##name", s_nameBuf, sizeof(s_nameBuf));
            VisibilityRadios();
            ImGui::SetNextItemWidth(w);
            ImGui::InputTextWithHint("##pw", "password (empty = none)", s_pwBuf, sizeof(s_pwBuf), ImGuiInputTextFlags_Password);
            if (ImGui::Button("Apply settings", ImVec2(w, 0))) SessionApplySettings(SettingsFromUi());
            ImGui::Separator();
        }
    }
    if (ImGui::Button("Invite Steam friends", ImVec2(w, 0))) SessionInviteFriends();
    if (ImGui::Button("Leave session", ImVec2(w, 0))) { SessionLeave(); s_settingsLoaded = false; }
    ImGui::Spacing();
    DrawPlayers();
}

static void DrawMenu() {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(640 * io.FontGlobalScale, 0), ImGuiCond_Always);
    bool open = true;
    if (ImGui::Begin("BioShock Co-op", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        if (!SteamReady()) {
            ImGui::TextColored(ImVec4(1, 0.6f, 0.3f, 1), "Steam isn't ready yet. Make sure Steam is running and online.");
        } else {
            ImGui::Text("You: %s", SteamPersonaName());
            SessionState st = SessionGetState();
            ImGui::TextColored(st == SessionState::Failed ? kRed : st == SessionState::InLobby ? kGreen : ImVec4(0.8f, 0.85f, 1, 1),
                               "%s", SessionStatusText());
            ImGui::Separator();
            float w = ImGui::GetContentRegionAvail().x;
            if (st == SessionState::InLobby) {
                DrawSessionPanel(w);
            } else if (st == SessionState::Handshake && SessionWaitingForPassword()) {
                ImGui::TextUnformatted("Enter the session password:");
                ImGui::SetNextItemWidth(w);
                bool enter = ImGui::InputText("##ipw", s_joinPwBuf, sizeof(s_joinPwBuf),
                                              ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
                if (ImGui::Button("Join", ImVec2(w, 0)) || enter) SessionSubmitPassword(s_joinPwBuf);
                if (ImGui::Button("Cancel", ImVec2(w, 0))) SessionLeave();
            } else if (st == SessionState::Creating || st == SessionState::Joining || st == SessionState::Handshake) {
                ImGui::TextDisabled("Please wait...");
                if (ImGui::Button("Cancel", ImVec2(w, 0))) SessionLeave();
            } else {
                s_settingsLoaded = false;
                if (ImGui::BeginTabBar("tabs")) {
                    if (ImGui::BeginTabItem("Host a game")) { DrawHostTab(w); ImGui::EndTabItem(); }
                    if (ImGui::BeginTabItem("Find a game")) {
                        static bool first = true;
                        if (first) { SessionRefreshLobbyList(); first = false; }
                        DrawFindTab(w);
                        ImGui::EndTabItem();
                    }
                    ImGui::EndTabBar();
                }
            }
        }
        ImGui::Spacing();
        ImGui::TextDisabled("F10 or Esc closes this menu. The game doesn't see your mouse/keys while it's open.");
    }
    ImGui::End();
    if (!open) SetMenuOpen(false);
}

static HRESULT STDMETHODCALLTYPE HookPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    if (s_frames++ == 0) Log("Overlay: first frame presented (thread %lu)", GetCurrentThreadId());
    if (!s_ready && !s_failed) {
        s_ready = SetupImGui(sc);
        s_failed = !s_ready;
    }
    SessionTick();
    if (s_frames == 120) EngineStartScan();   // the engine is up and running by now

    bool focused = GetForegroundWindow() == s_hwnd;
    bool down = (GetAsyncKeyState(kMenuKey) & 0x8000) != 0;
    if (down && !s_keyWasDown && focused) SetMenuOpen(!MenuOpen());
    s_keyWasDown = down;
    // Esc closes the menu when it is *released*, so the game never sees it held down and doesn't open its pause menu.
    bool esc = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
    if (!esc && s_escWasDown && MenuOpen()) SetMenuOpen(false);
    s_escWasDown = esc && MenuOpen();

    if (s_ready) RenderOnPresent();
    if (s_ready && !(flags & DXGI_PRESENT_TEST)) {
        ID3D11Texture2D* back = nullptr;
        ID3D11RenderTargetView* rtv = nullptr;
        if (SUCCEEDED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&back)) &&
            SUCCEEDED(s_dev->CreateRenderTargetView(back, nullptr, &rtv))) {
            ImGui_ImplDX11_NewFrame();
            ImGui_ImplWin32_NewFrame();
            InputFeedImGui();
            ImGui::NewFrame();
            DrawNameTags();
            DrawStatusBox();
            if (MenuOpen()) DrawMenu();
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
    if (!HooksInit()) return false;
    if (MH_CreateHook(present, (void*)&HookPresent, (void**)&s_origPresent) != MH_OK ||
        MH_EnableHook(present) != MH_OK) {
        Log("Overlay: could not hook Present");
        return false;
    }
    Log("Overlay: Present hooked at %p", present);
    return true;
}
