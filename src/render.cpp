#include <windows.h>
#include <d3d11.h>
#include <cstdio>
#include <atomic>
#include <cstring>
#include <d3dcompiler.h>
#include <mutex>
#include <cmath>
#include "MinHook.h"
#include "render.h"
#include "jackdraw.h"
#include "hooks.h"
#include "log.h"


// Our own drawing inside the game's 3D picture (for the player bodies). For now: a dev probe that writes one frame's
// list of render passes (which picture/depth buffer the game draws into, how many draws, clears) to coop\d3d_frame.txt,
// so we can find where the 3D scene ends and its depth buffer.

static ID3D11DeviceContext* s_ctx = nullptr;
static std::atomic<int> s_capture{ 0 };   // 0 off, 1 armed (start at next Present), 2 recording
static FILE* s_out = nullptr;
static int s_lines = 0, s_draws = 0, s_firstDrawLogged = 0;
static ID3D11Device* s_dev = nullptr;
static void Line(const char* fmt, ...);
static int s_cbDumps = 0;            // constant-buffer dumps done in this capture
static bool s_inScene = false;       // current targets = full-size HDR picture + full-size depth
static ID3D11DepthStencilView* s_sceneDsv = nullptr;   // weak pointer, only compared / used inside the frame
static bool s_depthRead = false;

static void DumpBuffer(ID3D11Buffer* b, const char* what) {
    if (!b) return;
    D3D11_BUFFER_DESC d; b->GetDesc(&d);
    D3D11_BUFFER_DESC sd{}; sd.ByteWidth = d.ByteWidth; sd.Usage = D3D11_USAGE_STAGING; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Buffer* st = nullptr;
    if (FAILED(s_dev->CreateBuffer(&sd, nullptr, &st))) return;
    s_ctx->CopyResource(st, b);
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(s_ctx->Map(st, 0, D3D11_MAP_READ, 0, &m))) {
        const float* f = (const float*)m.pData;
        int n = (int)(d.ByteWidth / 4); if (n > 256) n = 256;
        Line("    %s %p: %u bytes", what, (void*)b, d.ByteWidth);
        for (int i = 0; i < n; i += 4) Line("      c%-3d %.8g %.8g %.8g %.8g", i / 4, f[i], f[i + 1], f[i + 2], f[i + 3]);
        s_ctx->Unmap(st, 0);
    }
    st->Release();
}

static void ReadCentreDepth(ID3D11DepthStencilView* dsv) {
    ID3D11Resource* r = nullptr; dsv->GetResource(&r);
    ID3D11Texture2D* t = nullptr;
    if (r && SUCCEEDED(r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t))) {
        D3D11_TEXTURE2D_DESC d; t->GetDesc(&d);
        D3D11_TEXTURE2D_DESC sd = d; sd.Usage = D3D11_USAGE_STAGING; sd.BindFlags = 0; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ; sd.MiscFlags = 0;
        ID3D11Texture2D* st = nullptr;
        if (SUCCEEDED(s_dev->CreateTexture2D(&sd, nullptr, &st))) {
            s_ctx->CopyResource(st, t);
            D3D11_MAPPED_SUBRESOURCE m;
            if (SUCCEEDED(s_ctx->Map(st, 0, D3D11_MAP_READ, 0, &m))) {
                auto at = [&](UINT x, UINT y) { return *(const float*)((const char*)m.pData + y * m.RowPitch + x * 8); };
                UINT cx = d.Width / 2, cy = d.Height / 2;
                Line("  DEPTH centre %.7f, left-quarter %.7f, right-quarter %.7f, top-quarter %.7f", at(cx, cy), at(d.Width / 4, cy), at(d.Width * 3 / 4, cy), at(cx, d.Height / 4));
                s_ctx->Unmap(st, 0);
            } else Line("  DEPTH map failed");
            st->Release();
        } else Line("  DEPTH staging failed (fmt %u)", (unsigned)d.Format);
        t->Release();
    }
    if (r) r->Release();
}

using FnOMSetRT = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, ID3D11RenderTargetView* const*, ID3D11DepthStencilView*);
using FnClearDSV = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, ID3D11DepthStencilView*, UINT, FLOAT, UINT8);
using FnClearRTV = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, ID3D11RenderTargetView*, const FLOAT[4]);
using FnDrawIndexed = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT, INT);
using FnDraw = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT);
using FnDrawIndexedInst = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT, UINT, INT, UINT);
static FnOMSetRT s_oOMSetRT = nullptr;
static FnClearDSV s_oClearDSV = nullptr;
static FnClearRTV s_oClearRTV = nullptr;
static FnDrawIndexed s_oDrawIndexed = nullptr;
static FnDraw s_oDraw = nullptr;
static FnDrawIndexedInst s_oDrawIndexedInst = nullptr;

static void Describe(ID3D11View* v, char* buf, size_t n) {
    if (!v) { snprintf(buf, n, "none"); return; }
    ID3D11Resource* r = nullptr; v->GetResource(&r);
    ID3D11Texture2D* t = nullptr;
    if (r && SUCCEEDED(r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t))) {
        D3D11_TEXTURE2D_DESC d; t->GetDesc(&d);
        snprintf(buf, n, "%p %ux%u fmt%u ms%u", (void*)r, d.Width, d.Height, (unsigned)d.Format, d.SampleDesc.Count);
        t->Release();
    } else snprintf(buf, n, "%p (not 2D)", (void*)r);
    if (r) r->Release();
}

static void Line(const char* fmt, ...) {
    if (!s_out || s_lines > 4000) return;
    va_list a; va_start(a, fmt); vfprintf(s_out, fmt, a); va_end(a);
    fputc('\n', s_out); ++s_lines;
}

static void FlushDraws() { if (s_draws) { Line("    %d draws", s_draws); s_draws = 0; } }

static void NoteDraw(ID3D11DeviceContext* c, UINT count) {
    ++s_draws;
    if (s_inScene && s_cbDumps < 6 && (s_draws == 1 || s_draws == 20 || s_draws == 60)) {
        ++s_cbDumps;
        Line("    draw #%d (%u verts) vertex-shader constants:", s_draws, count);
        ID3D11Buffer* b[4] = {}; c->VSGetConstantBuffers(0, 4, b);
        for (int i = 0; i < 4; ++i) if (b[i]) { char w[16]; snprintf(w, sizeof(w), "VS cb%d", i); DumpBuffer(b[i], w); b[i]->Release(); }
    }
    if (s_firstDrawLogged) return;
    s_firstDrawLogged = 1;
    ID3D11DepthStencilState* ds = nullptr; UINT ref = 0; c->OMGetDepthStencilState(&ds, &ref);
    D3D11_VIEWPORT vp{}; UINT nvp = 1; c->RSGetViewports(&nvp, &vp);
    if (ds) {
        D3D11_DEPTH_STENCIL_DESC d; ds->GetDesc(&d);
        Line("    first draw: %u verts, depth %s func %d write %d, viewport %.0fx%.0f depth %.2f-%.2f", count,
             d.DepthEnable ? "on" : "off", (int)d.DepthFunc, (int)d.DepthWriteMask, vp.Width, vp.Height, vp.MinDepth, vp.MaxDepth);
        ds->Release();
    } else Line("    first draw: %u verts, default depth state, viewport %.0fx%.0f", count, vp.Width, vp.Height);
}

static void DrawBodies();
static ID3D11RenderTargetView* s_sceneRtvRef = nullptr;   // AddRef'd for this frame
static ID3D11DepthStencilView* s_sceneDsvRef = nullptr;
static UINT s_sceneW = 0, s_sceneH = 0;
static bool s_drawnThisFrame = false;
static void ReleaseScene() {
    if (s_sceneRtvRef) { s_sceneRtvRef->Release(); s_sceneRtvRef = nullptr; }
    if (s_sceneDsvRef) { s_sceneDsvRef->Release(); s_sceneDsvRef = nullptr; }
}
static bool TargetInfo(ID3D11RenderTargetView* v, D3D11_TEXTURE2D_DESC& d) {
    if (!v) return false;
    ID3D11Resource* r = nullptr; v->GetResource(&r);
    ID3D11Texture2D* t = nullptr; bool ok = false;
    if (r && SUCCEEDED(r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t))) { t->GetDesc(&d); ok = true; t->Release(); }
    if (r) r->Release();
    return ok;
}

static void STDMETHODCALLTYPE HkOMSetRT(ID3D11DeviceContext* c, UINT n, ID3D11RenderTargetView* const* rtv, ID3D11DepthStencilView* dsv) {
    // Find the end of the 3D scene: the game draws it into a full-size HDR picture (R11G11B10) with a full-size depth
    // buffer, then starts its glow step by drawing into a smaller HDR picture. Our bodies go in just before that, so
    // they are hidden by walls (depth), and get the game's glow, colour grading and HUD on top like everything else.
    if (c == s_ctx && !s_drawnThisFrame) {
        D3D11_TEXTURE2D_DESC d;
        if (n && rtv && TargetInfo(rtv[0], d) && d.Format == DXGI_FORMAT_R11G11B10_FLOAT && d.SampleDesc.Count == 1) {
            if (dsv && d.Width >= 640) {
                if (rtv[0] != s_sceneRtvRef) { ReleaseScene(); s_sceneRtvRef = rtv[0]; s_sceneRtvRef->AddRef(); s_sceneDsvRef = dsv; dsv->AddRef(); }
                else if (dsv != s_sceneDsvRef) { if (s_sceneDsvRef) s_sceneDsvRef->Release(); s_sceneDsvRef = dsv; dsv->AddRef(); }
                s_sceneW = d.Width; s_sceneH = d.Height;
            } else if (s_sceneRtvRef && d.Width < s_sceneW) {
                s_drawnThisFrame = true;
                DrawBodies();
            }
        }
    }
    if (s_capture == 2) {
        FlushDraws();
        char a[96], b[96]; Describe(n && rtv ? rtv[0] : nullptr, a, sizeof(a)); Describe(dsv, b, sizeof(b));
        Line("SetTargets %u: rt %s | depth %s", n, a, b);
        s_firstDrawLogged = 0;
        s_inScene = false;
        if (n && rtv && rtv[0] && dsv) {
            ID3D11Resource* r = nullptr; rtv[0]->GetResource(&r);
            ID3D11Texture2D* t = nullptr;
            if (r && SUCCEEDED(r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t))) {
                D3D11_TEXTURE2D_DESC d; t->GetDesc(&d);
                s_inScene = d.Format == DXGI_FORMAT_R11G11B10_FLOAT && d.Width >= 1024;
                if (s_inScene) s_sceneDsv = dsv;
                t->Release();
            }
            if (r) r->Release();
        }
        // first quarter-size HDR target after the scene = the glow (bloom) step: the 3D scene is finished here
        if (!s_depthRead && s_sceneDsv && strstr(a, "fmt26") && !strstr(a, "2560x")) { s_depthRead = true; Line("  -- post-processing starts --"); ReadCentreDepth(s_sceneDsv); }
    }
    s_oOMSetRT(c, n, rtv, dsv);
}
static void STDMETHODCALLTYPE HkClearDSV(ID3D11DeviceContext* c, ID3D11DepthStencilView* v, UINT f, FLOAT d, UINT8 s) {
    if (s_capture == 2) { FlushDraws(); char b[96]; Describe(v, b, sizeof(b)); Line("  ClearDepth %s flags %u depth %.2f stencil %u", b, f, d, s); }
    s_oClearDSV(c, v, f, d, s);
}
static void STDMETHODCALLTYPE HkClearRTV(ID3D11DeviceContext* c, ID3D11RenderTargetView* v, const FLOAT col[4]) {
    if (s_capture == 2) { FlushDraws(); char b[96]; Describe(v, b, sizeof(b)); Line("  ClearColor %s", b); }
    s_oClearRTV(c, v, col);
}
static void STDMETHODCALLTYPE HkDrawIndexed(ID3D11DeviceContext* c, UINT n, UINT s, INT b) {
    if (s_capture == 2) NoteDraw(c, n);
    s_oDrawIndexed(c, n, s, b);
}
static void STDMETHODCALLTYPE HkDraw(ID3D11DeviceContext* c, UINT n, UINT s) {
    if (s_capture == 2) NoteDraw(c, n);
    s_oDraw(c, n, s);
}
static void STDMETHODCALLTYPE HkDrawIndexedInst(ID3D11DeviceContext* c, UINT n, UINT i, UINT s, INT b, UINT si) {
    if (s_capture == 2) NoteDraw(c, n * i);
    s_oDrawIndexedInst(c, n, i, s, b, si);
}

static bool Hook(void** vt, int slot, void* fn, void** orig) {
    return MH_CreateHook(vt[slot], fn, orig) == MH_OK && MH_EnableHook(vt[slot]) == MH_OK;
}

void RenderInstall(ID3D11Device* dev, ID3D11DeviceContext* ctx) {
    if (s_ctx || !ctx || !HooksInit()) return;
    s_ctx = ctx; s_dev = dev;
    void** vt = *(void***)ctx;
    bool ok = Hook(vt, 33, (void*)&HkOMSetRT, (void**)&s_oOMSetRT) && Hook(vt, 53, (void*)&HkClearDSV, (void**)&s_oClearDSV) &&
              Hook(vt, 50, (void*)&HkClearRTV, (void**)&s_oClearRTV) && Hook(vt, 12, (void*)&HkDrawIndexed, (void**)&s_oDrawIndexed) &&
              Hook(vt, 13, (void*)&HkDraw, (void**)&s_oDraw) && Hook(vt, 20, (void*)&HkDrawIndexedInst, (void**)&s_oDrawIndexedInst);
    Log("Render: draw hooks %s", ok ? "in" : "FAILED");
}

void RenderDevCaptureFrame() { if (s_capture == 0) s_capture = 1; }

void RenderOnPresent() {
    s_drawnThisFrame = false;
    ReleaseScene();
    if (s_capture == 2) {
        FlushDraws();
        Line("Present");
        fclose(s_out); s_out = nullptr; s_capture = 0;
        Log("Dev: wrote d3d_frame.txt (%d lines)", s_lines);
    } else if (s_capture == 1) {
        wchar_t path[MAX_PATH]; swprintf_s(path, L"%sd3d_frame.txt", ModFolder());
        s_out = _wfopen(path, L"w"); s_lines = 0; s_draws = 0; s_cbDumps = 0; s_depthRead = false; s_sceneDsv = nullptr;
        s_capture = s_out ? 2 : 0;
    }
}

// ---------------------------------------------------------------- drawing ----------------------------------------
float LensTanHalfWidth(float hfov, bool lock, float zoom, float aspect) {
    float t = tanf(hfov * 0.5f * 3.14159265f / 180.0f) * zoom;
    return lock ? t : t * aspect / (16.0f / 9.0f);   // (unlocked: assumed to be set for a 16:9 screen - not checked yet)
}
static std::mutex s_frameMx;
static RCamera s_nextCam;
static std::vector<RBody> s_nextBodies;
void RenderSetFrame(const RCamera& cam, const std::vector<RBody>& bodies) {
    std::lock_guard<std::mutex> l(s_frameMx);
    s_nextCam = cam; s_nextBodies = bodies;
}

struct Vtx { float p[3], n[3], c[3]; };
struct CB { float vp[4][4]; float light[4]; float camPos[4]; };
static ID3D11VertexShader* s_vs = nullptr;
static ID3D11PixelShader* s_ps = nullptr;
static ID3D11InputLayout* s_layout = nullptr;
static ID3D11Buffer* s_vb = nullptr;
static ID3D11Buffer* s_cb = nullptr;
static ID3D11DepthStencilState* s_dss = nullptr;
static ID3D11RasterizerState* s_rs = nullptr;
static ID3D11BlendState* s_bs = nullptr;
static bool s_gfxFailed = false;
constexpr UINT kMaxVerts = 65536;

static const char* kShader = R"(
cbuffer C : register(b0) { float4 r0; float4 r1; float4 r2; float4 r3; float4 light; float4 camPos; };
struct VI { float3 p : POSITION; float3 n : NORMAL; float3 c : COLOR; };
struct VO { float4 pos : SV_Position; float3 n : NORMAL; float3 c : COLOR; float3 w : TEXCOORD0; };
VO vs(VI i) { VO o; float4 p = float4(i.p, 1); o.pos = float4(dot(r0, p), dot(r1, p), dot(r2, p), dot(r3, p)); o.n = i.n; o.c = i.c; o.w = i.p; return o; }
float4 ps(VO i) : SV_Target {
    float3 n = normalize(i.n);
    float3 toCam = normalize(camPos.xyz - i.w);
    float key = saturate(dot(n, normalize(toCam + float3(0, 0, 0.6)))) ;
    float3 col = i.c * (light.x + light.y * key);
    return float4(col, 1);
}
)";

static bool CreateGfx() {
    if (s_vs) return true;
    if (s_gfxFailed) return false;
    s_gfxFailed = true;
    ID3DBlob *vsb = nullptr, *psb = nullptr, *err = nullptr;
    if (FAILED(D3DCompile(kShader, strlen(kShader), "coop_body", nullptr, nullptr, "vs", "vs_4_0", 0, 0, &vsb, &err)) ||
        FAILED(D3DCompile(kShader, strlen(kShader), "coop_body", nullptr, nullptr, "ps", "ps_4_0", 0, 0, &psb, &err))) {
        Log("Render: shader compile failed: %s", err ? (const char*)err->GetBufferPointer() : "?");
        if (err) err->Release(); if (vsb) vsb->Release(); return false;
    }
    D3D11_INPUT_ELEMENT_DESC el[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
    bool ok = SUCCEEDED(s_dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &s_vs)) &&
              SUCCEEDED(s_dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &s_ps)) &&
              SUCCEEDED(s_dev->CreateInputLayout(el, 3, vsb->GetBufferPointer(), vsb->GetBufferSize(), &s_layout));
    vsb->Release(); psb->Release();
    D3D11_BUFFER_DESC bd{}; bd.ByteWidth = kMaxVerts * sizeof(Vtx); bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_VERTEX_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ok = ok && SUCCEEDED(s_dev->CreateBuffer(&bd, nullptr, &s_vb));
    bd.ByteWidth = sizeof(CB); bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    ok = ok && SUCCEEDED(s_dev->CreateBuffer(&bd, nullptr, &s_cb));
    D3D11_DEPTH_STENCIL_DESC dd{}; dd.DepthEnable = TRUE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    ok = ok && SUCCEEDED(s_dev->CreateDepthStencilState(&dd, &s_dss));
    D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE;
    ok = ok && SUCCEEDED(s_dev->CreateRasterizerState(&rd, &s_rs));
    D3D11_BLEND_DESC bl{}; bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    ok = ok && SUCCEEDED(s_dev->CreateBlendState(&bl, &s_bs));
    if (!ok) { Log("Render: could not create drawing resources"); return false; }
    s_gfxFailed = false;
    Log("Render: drawing resources ready");
    return true;
}

// Projection the game uses (read from its own shader constants): Unreal axes (X forward, Y right, Z up), horizontal
// FOV given for a 4:3 screen and widened for wider screens, near plane ~10 units.
static float s_near = 10.0f, s_far = 65536.0f;   // from the game's matrix: z row 1.0001526, offset -10.0015
static void ViewProj(const RCamera& c, float aspect, float m[4][4]) {
    const float k = 3.14159265f / 32768.0f;
    float P = (short)c.pitch * k, Y = c.yaw * k, R = (short)c.roll * k;
    float SP = sinf(P), CP = cosf(P), SY = sinf(Y), CY = cosf(Y), SR = sinf(R), CR = cosf(R);
    float X[3] = { CP * CY, CP * SY, SP };
    float Yx[3] = { SR * SP * CY - CR * SY, SR * SP * SY + CR * CY, -SR * CP };
    float Z[3] = { -(CR * SP * CY + SR * SY), CY * SR - CR * SP * SY, CR * CP };
    float t = LensTanHalfWidth(c.hfov, c.lock, c.zoom, aspect);
    float xs = 1.0f / t, ys = xs * aspect;
    float A = s_far / (s_far - s_near), B = -s_near * A;
    auto row = [&](float* out, const float* ax, float s) {
        out[0] = ax[0] * s; out[1] = ax[1] * s; out[2] = ax[2] * s;
        out[3] = -(ax[0] * c.loc.x + ax[1] * c.loc.y + ax[2] * c.loc.z) * s;
    };
    row(m[0], Yx, xs); row(m[1], Z, ys); row(m[3], X, 1);
    for (int i = 0; i < 4; ++i) m[2][i] = m[3][i] * A;
    m[2][3] += B;
}

static void AddBox(std::vector<Vtx>& v, const RVec& a, const RVec& b, float half, const float col[3]) {
    float d[3] = { b.x - a.x, b.y - a.y, b.z - a.z };
    float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len < 0.01f) return;
    for (float& x : d) x /= len;
    float up[3] = { 0, 0, 1 }; if (fabsf(d[2]) > 0.9f) { up[0] = 1; up[2] = 0; }
    float u[3] = { d[1] * up[2] - d[2] * up[1], d[2] * up[0] - d[0] * up[2], d[0] * up[1] - d[1] * up[0] };
    float ul = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]); for (float& x : u) x /= ul;
    float w[3] = { d[1] * u[2] - d[2] * u[1], d[2] * u[0] - d[0] * u[2], d[0] * u[1] - d[1] * u[0] };
    auto corner = [&](int i, float* out) {
        const RVec& base = (i & 4) ? b : a;
        float su = (i & 1) ? half : -half, sw = (i & 2) ? half : -half;
        out[0] = base.x + u[0] * su + w[0] * sw; out[1] = base.y + u[1] * su + w[1] * sw; out[2] = base.z + u[2] * su + w[2] * sw;
    };
    static const int faces[6][4] = { { 0, 1, 3, 2 }, { 4, 6, 7, 5 }, { 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 5, 7, 3 } };
    const float* fn[6] = { nullptr };
    float nrm[6][3] = { { -d[0], -d[1], -d[2] }, { d[0], d[1], d[2] }, { -w[0], -w[1], -w[2] }, { w[0], w[1], w[2] }, { -u[0], -u[1], -u[2] }, { u[0], u[1], u[2] } };
    (void)fn;
    for (int f = 0; f < 6; ++f) {
        float q[4][3]; for (int k = 0; k < 4; ++k) corner(faces[f][k], q[k]);
        int tri[6] = { 0, 1, 2, 0, 2, 3 };
        for (int k : tri) { Vtx x; memcpy(x.p, q[k], 12); memcpy(x.n, nrm[f], 12); memcpy(x.c, col, 12); v.push_back(x); }
    }
}

struct StateBackup {
    ID3D11InputLayout* layout; D3D11_PRIMITIVE_TOPOLOGY topo; ID3D11Buffer* vb; UINT stride, offset; ID3D11Buffer* ib; DXGI_FORMAT ibFmt; UINT ibOff;
    ID3D11VertexShader* vs; ID3D11PixelShader* ps; ID3D11GeometryShader* gs; ID3D11HullShader* hs; ID3D11DomainShader* ds;
    ID3D11ClassInstance* vsInst[256]; ID3D11ClassInstance* psInst[256]; UINT vsInstN, psInstN;
    ID3D11Buffer* vsCb; ID3D11Buffer* psCb; ID3D11RasterizerState* rs; D3D11_VIEWPORT vp[16]; UINT vpN; D3D11_RECT sc[16]; UINT scN;
    ID3D11BlendState* bs; float bf[4]; UINT mask; ID3D11DepthStencilState* dss; UINT sref;
    ID3D11RenderTargetView* rtv[8]; ID3D11DepthStencilView* dsv;
    void Save(ID3D11DeviceContext* c) {
        c->IAGetInputLayout(&layout); c->IAGetPrimitiveTopology(&topo); c->IAGetVertexBuffers(0, 1, &vb, &stride, &offset); c->IAGetIndexBuffer(&ib, &ibFmt, &ibOff);
        vsInstN = psInstN = 256; c->VSGetShader(&vs, vsInst, &vsInstN); c->PSGetShader(&ps, psInst, &psInstN);
        c->GSGetShader(&gs, nullptr, nullptr); c->HSGetShader(&hs, nullptr, nullptr); c->DSGetShader(&ds, nullptr, nullptr);
        c->VSGetConstantBuffers(0, 1, &vsCb); c->PSGetConstantBuffers(0, 1, &psCb); c->RSGetState(&rs);
        vpN = 16; c->RSGetViewports(&vpN, vp); scN = 16; c->RSGetScissorRects(&scN, sc);
        c->OMGetBlendState(&bs, bf, &mask); c->OMGetDepthStencilState(&dss, &sref); c->OMGetRenderTargets(8, rtv, &dsv);
    }
    void Restore(ID3D11DeviceContext* c) {
        c->IASetInputLayout(layout); c->IASetPrimitiveTopology(topo); c->IASetVertexBuffers(0, 1, &vb, &stride, &offset); c->IASetIndexBuffer(ib, ibFmt, ibOff);
        c->VSSetShader(vs, vsInst, vsInstN); c->PSSetShader(ps, psInst, psInstN); c->GSSetShader(gs, nullptr, 0); c->HSSetShader(hs, nullptr, 0); c->DSSetShader(ds, nullptr, 0);
        c->VSSetConstantBuffers(0, 1, &vsCb); c->PSSetConstantBuffers(0, 1, &psCb); c->RSSetState(rs);
        c->RSSetViewports(vpN, vp); c->RSSetScissorRects(scN, sc);
        c->OMSetBlendState(bs, bf, mask); c->OMSetDepthStencilState(dss, sref); s_oOMSetRT(c, 8, rtv, dsv);
        auto rel = [](IUnknown* p) { if (p) p->Release(); };
        rel(layout); rel(vb); rel(ib); rel(vs); rel(ps); rel(gs); rel(hs); rel(ds); rel(vsCb); rel(psCb); rel(rs); rel(bs); rel(dss); rel(dsv);
        for (UINT i = 0; i < vsInstN; ++i) rel(vsInst[i]);
        for (UINT i = 0; i < psInstN; ++i) rel(psInst[i]);
        for (auto* r : rtv) rel(r);
    }
};

static void DrawSkinned(const RCamera& cam, const std::vector<RBody>& bodies);
static void DrawBodies() {
    RCamera cam; std::vector<RBody> bodies;
    { std::lock_guard<std::mutex> l(s_frameMx); cam = s_nextCam; bodies = s_nextBodies; }
    if (!cam.ok || bodies.empty() || !CreateGfx()) return;
    DrawSkinned(cam, bodies);
    static std::vector<Vtx> verts; verts.clear();
    const float orange[3] = { 0.9f, 0.35f, 0.08f }, blue[3] = { 0.1f, 0.4f, 0.9f };
    for (auto& b : bodies)
        for (size_t i = 0; b.skin.empty() && i < b.bones.size() && verts.size() + 36 < kMaxVerts; ++i) {
            int p = i < b.parents.size() ? b.parents[i] : -1;
            if (p >= 0 && p < (int)b.bones.size()) AddBox(verts, b.bones[p].o, b.bones[i].o, 1.2f, (i % 2) ? orange : blue);
            RVec tip{ b.bones[i].o.x + b.bones[i].x.x * 3, b.bones[i].o.y + b.bones[i].x.y * 3, b.bones[i].o.z + b.bones[i].x.z * 3 };
            AddBox(verts, b.bones[i].o, tip, 0.5f, blue);
        }
    if (verts.empty()) return;
    StateBackup st; memset(&st, 0, sizeof(st)); st.Save(s_ctx);
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(s_ctx->Map(s_vb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, verts.data(), verts.size() * sizeof(Vtx)); s_ctx->Unmap(s_vb, 0); }
    CB cb{}; ViewProj(cam, (float)s_sceneW / (float)s_sceneH, cb.vp);
    cb.light[0] = 0.15f; cb.light[1] = 0.85f; cb.camPos[0] = cam.loc.x; cb.camPos[1] = cam.loc.y; cb.camPos[2] = cam.loc.z;
    if (SUCCEEDED(s_ctx->Map(s_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); s_ctx->Unmap(s_cb, 0); }
    s_oOMSetRT(s_ctx, 1, &s_sceneRtvRef, s_sceneDsvRef);
    D3D11_VIEWPORT vp{ 0, 0, (float)s_sceneW, (float)s_sceneH, 0, 1 };
    s_ctx->RSSetViewports(1, &vp); s_ctx->RSSetState(s_rs);
    s_ctx->OMSetBlendState(s_bs, nullptr, 0xFFFFFFFF); s_ctx->OMSetDepthStencilState(s_dss, 0);
    UINT stride = sizeof(Vtx), off = 0;
    s_ctx->IASetInputLayout(s_layout); s_ctx->IASetVertexBuffers(0, 1, &s_vb, &stride, &off); s_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    s_ctx->VSSetShader(s_vs, nullptr, 0); s_ctx->PSSetShader(s_ps, nullptr, 0);
    s_ctx->GSSetShader(nullptr, nullptr, 0); s_ctx->HSSetShader(nullptr, nullptr, 0); s_ctx->DSSetShader(nullptr, nullptr, 0);
    s_ctx->VSSetConstantBuffers(0, 1, &s_cb); s_ctx->PSSetConstantBuffers(0, 1, &s_cb);
    s_oDraw(s_ctx, (UINT)verts.size(), 0);
    st.Restore(s_ctx);
}

// ---------------------------------------------------------------- our player model ------------------------------
// coop\jack\ (jack.jbm + DDS textures, made by tools/jack2/stage8*.py): loaded and drawn by jackdraw.cpp. Here: the
// picture around each body is copied (before the body is drawn) to light it.
static std::mutex s_modelMx;
static bool s_modelLoaded = false;
static ID3D11Texture2D* s_env = nullptr; static ID3D11ShaderResourceView* s_envSrv = nullptr;
static bool s_skinFailed = false;
static int s_devFar = -1;
void RenderDevFar(int mode) { s_devFar = mode < -1 || mode > 1 ? -1 : mode; Log("Render: dev far model %d", s_devFar); }
constexpr int kEnvSize = 512;

static void LoadModel() {
    std::lock_guard<std::mutex> l(s_modelMx);
    if (s_modelLoaded) return;
    s_modelLoaded = true;
    wchar_t path[MAX_PATH]; swprintf_s(path, L"%sjack\\", ModFolder());
    JackLoad(path, Log);
}

RModelInfo RenderModelInfo() { LoadModel(); std::lock_guard<std::mutex> l(s_modelMx); return JackInfo(); }

static bool CreateSkinGfx() {
    if (s_envSrv) return true;
    if (s_skinFailed) return false;
    s_skinFailed = true;
    LoadModel();
    if (!JackGfx(s_dev)) return false;
    D3D11_TEXTURE2D_DESC ed{}; ed.Width = ed.Height = kEnvSize; ed.MipLevels = 0; ed.ArraySize = 1; ed.Format = DXGI_FORMAT_R11G11B10_FLOAT;
    ed.SampleDesc.Count = 1; ed.Usage = D3D11_USAGE_DEFAULT; ed.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; ed.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    if (FAILED(s_dev->CreateTexture2D(&ed, nullptr, &s_env)) || FAILED(s_dev->CreateShaderResourceView(s_env, nullptr, &s_envSrv))) {
        Log("Render: could not make the lighting picture for the player model"); return false;
    }
    s_skinFailed = false;
    return true;
}

static void DrawSkinned(const RCamera& cam, const std::vector<RBody>& bodies) {
    bool any = false; for (auto& b : bodies) any |= !b.skin.empty();
    if (!any || !CreateSkinGfx()) return;
    int nb = (int)JackInfo().names.size();
    ID3D11Resource* sceneRes = nullptr; s_sceneRtvRef->GetResource(&sceneRes);
    StateBackup st; memset(&st, 0, sizeof(st)); st.Save(s_ctx);
    ID3D11ShaderResourceView* oldSrv[8] = {}; s_ctx->PSGetShaderResources(0, 8, oldSrv);
    ID3D11SamplerState* oldSamp[2] = {}; s_ctx->PSGetSamplers(0, 2, oldSamp);
    ID3D11Buffer* oldVsCb1 = nullptr; s_ctx->VSGetConstantBuffers(1, 1, &oldVsCb1);
    ID3D11Buffer* oldPsCb2 = nullptr; s_ctx->PSGetConstantBuffers(2, 1, &oldPsCb2);
    JackView v{};
    ViewProj(cam, (float)s_sceneW / (float)s_sceneH, v.vp);
    v.camPos[0] = cam.loc.x; v.camPos[1] = cam.loc.y; v.camPos[2] = cam.loc.z;
    float sx = 1.0f / sqrtf(v.vp[0][0] * v.vp[0][0] + v.vp[0][1] * v.vp[0][1] + v.vp[0][2] * v.vp[0][2]);
    float sy = 1.0f / sqrtf(v.vp[1][0] * v.vp[1][0] + v.vp[1][1] * v.vp[1][1] + v.vp[1][2] * v.vp[1][2]);
    float sf = 1.0f / sqrtf(v.vp[3][0] * v.vp[3][0] + v.vp[3][1] * v.vp[3][1] + v.vp[3][2] * v.vp[3][2]);
    for (int k = 0; k < 3; ++k) { v.camRight[k] = v.vp[0][k] * sx; v.camUp[k] = v.vp[1][k] * sy; v.camFwd[k] = v.vp[3][k] * sf; }
    v.envStrength = 2.6f;   // how strongly the surroundings light the body
    v.floor = 0.004f;       // a tiny floor so it never turns pure black
    memcpy(v.fogColour, cam.fogColour, 12); v.fogStart = cam.fogStart; v.fogEnd = cam.fogEnd; v.fogMax = cam.fogMax;
    for (auto& b : bodies) {
        if ((int)b.skin.size() != nb * 12) continue;
        // small on screen (under ~260 pixels tall) -> the lighter far model
        float bx = b.skin[3] - cam.loc.x, by = b.skin[7] - cam.loc.y, bz = b.skin[11] - cam.loc.z;
        float dist = sqrtf(bx * bx + by * by + bz * bz), tall = dist > 1 ? 171.0f / (sy * dist) * s_sceneH * 0.5f : 1e6f;
        bool farModel = s_devFar >= 0 ? s_devFar == 1 : tall < 260.0f;
        // where the body is on screen -> copy the picture around it (before we draw it) for its lighting
        float wx = b.skin[3], wy = b.skin[7], wz = b.skin[11];
        float cx = v.vp[0][0] * wx + v.vp[0][1] * wy + v.vp[0][2] * wz + v.vp[0][3];
        float cyy = v.vp[1][0] * wx + v.vp[1][1] * wy + v.vp[1][2] * wz + v.vp[1][3];
        float cw = v.vp[3][0] * wx + v.vp[3][1] * wy + v.vp[3][2] * wz + v.vp[3][3];
        int px = (int)s_sceneW / 2, py = (int)s_sceneH / 2;
        if (cw > 1) { px = (int)((cx / cw * 0.5f + 0.5f) * s_sceneW); py = (int)((0.5f - cyy / cw * 0.5f) * s_sceneH); }
        int half = kEnvSize / 2;
        int x0 = px - half, y0 = py - half;
        if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
        if (x0 + kEnvSize > (int)s_sceneW) x0 = (int)s_sceneW - kEnvSize; if (y0 + kEnvSize > (int)s_sceneH) y0 = (int)s_sceneH - kEnvSize;
        if (sceneRes && x0 >= 0 && y0 >= 0) {
            D3D11_BOX box{ (UINT)x0, (UINT)y0, 0, (UINT)(x0 + kEnvSize), (UINT)(y0 + kEnvSize), 1 };
            s_ctx->CopySubresourceRegion(s_env, 0, 0, 0, 0, sceneRes, 0, &box);
            s_ctx->GenerateMips(s_envSrv);
        }
        JackDraw(s_ctx, v, b.skin.data(), s_envSrv, s_sceneRtvRef, s_sceneDsvRef, s_sceneW, s_sceneH, farModel);
    }
    s_ctx->PSSetShaderResources(0, 8, oldSrv); s_ctx->PSSetSamplers(0, 2, oldSamp);
    s_ctx->VSSetConstantBuffers(1, 1, &oldVsCb1); s_ctx->PSSetConstantBuffers(2, 1, &oldPsCb2);
    for (auto* p : oldSrv) if (p) p->Release();
    for (auto* p : oldSamp) if (p) p->Release();
    if (oldVsCb1) oldVsCb1->Release(); if (oldPsCb2) oldPsCb2->Release();
    if (sceneRes) sceneRes->Release();
    st.Restore(s_ctx);
}
