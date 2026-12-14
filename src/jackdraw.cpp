#include <windows.h>
#include <d3d11.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>
#include "jackdraw.h"

// Our player model, drawn by us into the game's HDR scene before its glow, colour grading and HUD.
// coop\jack\jack.jbm (tools/jack2/stage8.py) + DDS textures (stage8_tex.py). Lighting comes from the picture
// around the body on screen (env): its average, a key direction guessed from which side is brighter, and blurred
// reflections. Shading: skin (wrap diffuse, blurred normal for red, two specular lobes, light through thin parts),
// wool (sheen), twill and leather (specular), eyes and glassy corneas, hair (shell + cards, strand highlights).

namespace {
struct MVtx { float p[3], n[3], t[4], uv[2]; unsigned char c[4], b[4], w[4]; float a[4]; };
static_assert(sizeof(MVtx) == 76, "model vertex");
struct Section { uint32_t first, count, material, flags; };
enum { kSkin = 0, kCloth = 1, kEye = 2, kShell = 3, kCards = 4, kCornea = 5, kMaterials = 6 };
constexpr int kMaxBones = 80;

void (*g_log)(const char*, ...) = nullptr;
RModelInfo g_info;
std::vector<MVtx> g_v; std::vector<uint32_t> g_i; std::vector<Section> g_sec; std::vector<float> g_params;
std::wstring g_folder;
bool g_gfxTried = false, g_gfxOk = false;

ID3D11Device* g_dev = nullptr;
ID3D11VertexShader* g_vs = nullptr; ID3D11PixelShader* g_ps = nullptr; ID3D11InputLayout* g_layout = nullptr;
ID3D11Buffer *g_vb = nullptr, *g_ib = nullptr, *g_cb = nullptr, *g_bones = nullptr, *g_mat[kMaterials] = {};
ID3D11SamplerState *g_wrap = nullptr, *g_clamp = nullptr;
ID3D11RasterizerState *g_rsCull = nullptr, *g_rsTwo = nullptr;
ID3D11BlendState *g_bsOpaque = nullptr, *g_bsAdd = nullptr;
ID3D11DepthStencilState *g_dsWrite = nullptr, *g_dsTest = nullptr;
enum { tSkinCol, tSkinNrm, tSkinM1, tSkinM2, tClothCol, tClothNrm, tClothM1, tClothM2, tHair, tPores, tKnit, tTwill, tLeather, tCount };
const wchar_t* kTexFiles[tCount] = { L"jack_skin_col.dds", L"jack_skin_nrm.dds", L"jack_skin_m1.dds", L"jack_skin_m2.dds",
    L"jack_cloth_col.dds", L"jack_cloth_nrm.dds", L"jack_cloth_m1.dds", L"jack_cloth_m2.dds", L"jack_hair.dds",
    L"detail_pores.dds", L"detail_knit.dds", L"detail_twill.dds", L"detail_leather.dds" };
ID3D11ShaderResourceView* g_tex[tCount] = {};

}

// ------------------------------------------------------------------------------------------------ loading
bool JackLoad(const wchar_t* folder, void (*log)(const char*, ...)) {
    g_log = log; g_folder = folder;
    std::wstring path = g_folder + L"jack.jbm";
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) { if (log) log("Render: no player model (coop\\jack\\jack.jbm) - the stand-in bodies stay"); return false; }
    bool ok = false;
    RModelInfo info;
    do {
        char magic[4]; uint32_t ver = 0, nb = 0, nv = 0, ni = 0, ns = 0, np = 0;
        if (fread(magic, 1, 4, f) != 4 || memcmp(magic, "JBM1", 4) || fread(&ver, 4, 1, f) != 1 || ver != 3) break;
        if (fread(&nb, 4, 1, f) != 1 || nb == 0 || nb > kMaxBones) break;
        bool bad = false;
        for (uint32_t i = 0; i < nb && !bad; ++i) {
            char name[33] = {}; int32_t parent, r[4]; float p[3], fr;
            if (fread(name, 1, 32, f) != 32 || fread(&parent, 4, 1, f) != 1 || fread(p, 4, 3, f) != 3 || fread(r, 4, 4, f) != 4 || fread(&fr, 4, 1, f) != 1) { bad = true; break; }
            if (parent >= (int32_t)i || r[0] < 0 || r[0] > 3) bad = true;          // parents first; known rules
            if (r[0] && (r[1] < 0 || r[1] >= (int)nb || r[2] < 0 || r[2] >= (int)nb || r[3] >= (int)nb || r[1] == (int)i || r[2] == (int)i)) bad = true;
            RRule rule; rule.kind = r[0]; rule.a = r[1]; rule.b = r[2]; rule.c = r[3]; rule.f = fr;
            info.names.push_back(name); info.parents.push_back(parent); info.bind.push_back({ p[0], p[1], p[2] }); info.rules.push_back(rule);
        }
        for (uint32_t i = 0; i < nb && !bad; ++i) {   // a rule reads only real bones (they are all known first)
            const RRule& r = info.rules[i];
            if (r.kind && (info.rules[r.a].kind || info.rules[r.b].kind || (r.c >= 0 && info.rules[r.c].kind))) bad = true;
        }
        if (bad || fread(&nv, 4, 1, f) != 1 || nv == 0 || nv > 600000) break;
        g_v.resize(nv);
        if (fread(g_v.data(), sizeof(MVtx), nv, f) != nv) break;
        for (auto& v : g_v) for (int k = 0; k < 4; ++k) if (v.b[k] >= nb) v.b[k] = 0;
        if (fread(&ni, 4, 1, f) != 1 || ni == 0 || ni > 3000000 || ni % 3) break;
        g_i.resize(ni);
        if (fread(g_i.data(), 4, ni, f) != ni) break;
        for (auto i : g_i) if (i >= nv) { bad = true; break; }
        if (bad || fread(&ns, 4, 1, f) != 1 || ns == 0 || ns > 16) break;
        g_sec.resize(ns);
        if (fread(g_sec.data(), sizeof(Section), ns, f) != ns) break;
        for (auto& s : g_sec) if (s.material >= kMaterials || s.first > ni || s.count > ni - s.first) bad = true;
        if (bad || fread(&np, 4, 1, f) != 1 || np > 64) break;
        g_params.assign(np, 0);
        if (np && fread(g_params.data(), 4, np, f) != np) break;
        info.ok = true;
        ok = true;
    } while (false);
    fclose(f);
    if (!ok) { if (log) log("Render: coop\\jack\\jack.jbm is damaged or from another version - the stand-in bodies stay"); g_v.clear(); g_i.clear(); g_sec.clear(); return false; }
    g_info = info;
    if (log) log("Render: player model loaded (%u bones, %u points, %u triangles, %u parts)", (unsigned)info.names.size(), (unsigned)g_v.size(), (unsigned)(g_i.size() / 3), (unsigned)g_sec.size());
    return true;
}

const RModelInfo& JackInfo() { return g_info; }

// A block-compressed DDS with the DX10 header and a full mip chain (written by tools/jack2/dds.py).
static ID3D11ShaderResourceView* LoadDds(const std::wstring& path) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return nullptr;
    std::vector<unsigned char> d;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n > 148 && n < 64 * 1024 * 1024) { d.resize(n); if (fread(d.data(), 1, n, f) != (size_t)n) d.clear(); }
    fclose(f);
    if (d.size() < 148 || memcmp(d.data(), "DDS ", 4) || memcmp(d.data() + 84, "DX10", 4)) return nullptr;
    uint32_t h, w, mips, fmt;
    memcpy(&h, d.data() + 12, 4); memcpy(&w, d.data() + 16, 4); memcpy(&mips, d.data() + 28, 4); memcpy(&fmt, d.data() + 128, 4);
    UINT block = 0;
    switch (fmt) { case 71: case 72: case 80: block = 8; break; case 77: case 78: case 83: block = 16; break; default: return nullptr; }
    if (!w || !h || w > 8192 || h > 8192 || !mips || mips > 14) return nullptr;
    std::vector<D3D11_SUBRESOURCE_DATA> sub(mips);
    size_t off = 148; UINT mw = w, mh = h;
    for (UINT m = 0; m < mips; ++m) {
        UINT bw = (mw + 3) / 4, bh = (mh + 3) / 4;
        size_t sz = (size_t)bw * bh * block;
        if (off + sz > d.size()) return nullptr;
        sub[m] = { d.data() + off, bw * block, 0 };
        off += sz; mw = mw > 1 ? mw / 2 : 1; mh = mh > 1 ? mh / 2 : 1;
    }
    D3D11_TEXTURE2D_DESC td{}; td.Width = w; td.Height = h; td.MipLevels = mips; td.ArraySize = 1; td.Format = (DXGI_FORMAT)fmt;
    td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ID3D11Texture2D* t = nullptr; ID3D11ShaderResourceView* srv = nullptr;
    if (SUCCEEDED(g_dev->CreateTexture2D(&td, sub.data(), &t))) g_dev->CreateShaderResourceView(t, nullptr, &srv);
    if (t) t->Release();
    return srv;
}

// ------------------------------------------------------------------------------------------------ the shader (jack.hlsl)
// compiled by build.bat (fxc) from jack.hlsl
#include "jack_vs.h"
#include "jack_ps.h"

// ------------------------------------------------------------------------------------------------ resources
bool JackGfx(ID3D11Device* dev) {
    if (g_gfxTried) return g_gfxOk;
    g_gfxTried = true;
    if (!g_info.ok || !dev) return false;
    g_dev = dev;
    D3D11_INPUT_ELEMENT_DESC el[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 40, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 48, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 52, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "BLENDWEIGHT", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 56, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 60, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
    bool ok = SUCCEEDED(dev->CreateVertexShader(g_jackVs, sizeof(g_jackVs), nullptr, &g_vs)) &&
              SUCCEEDED(dev->CreatePixelShader(g_jackPs, sizeof(g_jackPs), nullptr, &g_ps)) &&
              SUCCEEDED(dev->CreateInputLayout(el, 8, g_jackVs, sizeof(g_jackVs), &g_layout));
    D3D11_BUFFER_DESC bd{}; D3D11_SUBRESOURCE_DATA sd{};
    bd.Usage = D3D11_USAGE_IMMUTABLE; bd.BindFlags = D3D11_BIND_VERTEX_BUFFER; bd.ByteWidth = (UINT)(g_v.size() * sizeof(MVtx)); sd.pSysMem = g_v.data();
    ok = ok && SUCCEEDED(dev->CreateBuffer(&bd, &sd, &g_vb));
    bd.BindFlags = D3D11_BIND_INDEX_BUFFER; bd.ByteWidth = (UINT)(g_i.size() * 4); sd.pSysMem = g_i.data();
    ok = ok && SUCCEEDED(dev->CreateBuffer(&bd, &sd, &g_ib));
    for (int k = 0; k < kMaterials && ok; ++k) {
        int m[4] = { k, 0, 0, 0 };
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.ByteWidth = 16; sd.pSysMem = m;
        ok = SUCCEEDED(dev->CreateBuffer(&bd, &sd, &g_mat[k]));
    }
    bd.Usage = D3D11_USAGE_DYNAMIC; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.ByteWidth = 16 * 16; ok = ok && SUCCEEDED(dev->CreateBuffer(&bd, nullptr, &g_cb));
    bd.ByteWidth = 240 * 16; ok = ok && SUCCEEDED(dev->CreateBuffer(&bd, nullptr, &g_bones));
    D3D11_SAMPLER_DESC sa{}; sa.Filter = D3D11_FILTER_ANISOTROPIC; sa.MaxAnisotropy = 8;
    sa.AddressU = sa.AddressV = sa.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; sa.MaxLOD = D3D11_FLOAT32_MAX;
    ok = ok && SUCCEEDED(dev->CreateSamplerState(&sa, &g_wrap));
    sa.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sa.MaxAnisotropy = 1; sa.AddressU = sa.AddressV = sa.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    ok = ok && SUCCEEDED(dev->CreateSamplerState(&sa, &g_clamp));
    D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_BACK; rd.FrontCounterClockwise = FALSE; rd.DepthClipEnable = TRUE;
    ok = ok && SUCCEEDED(dev->CreateRasterizerState(&rd, &g_rsCull));
    rd.CullMode = D3D11_CULL_NONE;
    ok = ok && SUCCEEDED(dev->CreateRasterizerState(&rd, &g_rsTwo));
    D3D11_BLEND_DESC bl{}; bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    ok = ok && SUCCEEDED(dev->CreateBlendState(&bl, &g_bsOpaque));
    bl.RenderTarget[0].BlendEnable = TRUE; bl.RenderTarget[0].SrcBlend = bl.RenderTarget[0].DestBlend = D3D11_BLEND_ONE; bl.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO; bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE; bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    ok = ok && SUCCEEDED(dev->CreateBlendState(&bl, &g_bsAdd));
    D3D11_DEPTH_STENCIL_DESC dd{}; dd.DepthEnable = TRUE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    ok = ok && SUCCEEDED(dev->CreateDepthStencilState(&dd, &g_dsWrite));
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    ok = ok && SUCCEEDED(dev->CreateDepthStencilState(&dd, &g_dsTest));
    if (!ok) { if (g_log) g_log("Render: could not set up the player model for drawing"); return false; }
    for (int k = 0; k < tCount; ++k) {
        g_tex[k] = LoadDds(g_folder + kTexFiles[k]);
        if (!g_tex[k]) { if (g_log) g_log("Render: model texture coop\\jack\\%ls missing or damaged - the stand-in bodies stay", kTexFiles[k]); return false; }
    }
    g_v.clear(); g_v.shrink_to_fit();
    g_gfxOk = true;
    if (g_log) g_log("Render: player model ready to draw");
    return true;
}

// ------------------------------------------------------------------------------------------------ drawing
void JackDraw(ID3D11DeviceContext* c, const JackView& v, const float* skin, ID3D11ShaderResourceView* env,
              ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, unsigned width, unsigned height, bool farModel) {
    if (!g_gfxOk) return;
    if (!JackHasFar()) farModel = false;
    struct CB { float vp[4][4]; float camPos[4], camRight[4], camUp[4], camFwd[4], params[4], tile0[4], tile1[4], fog[4], fogR[4]; } cb{};
    memcpy(cb.vp, v.vp, sizeof(cb.vp));
    memcpy(cb.camPos, v.camPos, 12); memcpy(cb.camRight, v.camRight, 12); memcpy(cb.camUp, v.camUp, 12); memcpy(cb.camFwd, v.camFwd, 12);
    cb.params[0] = v.envStrength; cb.params[1] = v.floor;
    memcpy(cb.fog, v.fogColour, 12); cb.fog[3] = v.fogMax;
    cb.fogR[0] = v.fogStart; cb.fogR[1] = v.fogEnd > v.fogStart + 1 ? 1.0f / (v.fogEnd - v.fogStart) : 0.0f;
    if (cb.fogR[1] == 0) cb.fog[3] = 0;
    for (int k = 0; k < 4 && k < (int)g_params.size(); ++k) cb.tile0[k] = g_params[k];
    for (int k = 0; k < 4 && k + 4 < (int)g_params.size(); ++k) cb.tile1[k] = g_params[k + 4];
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(c->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); c->Unmap(g_cb, 0); }
    float rows[240 * 4] = {};
    memcpy(rows, skin, g_info.names.size() * 12 * sizeof(float));
    if (SUCCEEDED(c->Map(g_bones, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, rows, sizeof(rows)); c->Unmap(g_bones, 0); }
    c->OMSetRenderTargets(1, &rtv, dsv);
    D3D11_VIEWPORT vp{ 0, 0, (float)width, (float)height, 0, 1 };
    c->RSSetViewports(1, &vp);
    UINT stride = sizeof(MVtx), off = 0;
    c->IASetInputLayout(g_layout); c->IASetVertexBuffers(0, 1, &g_vb, &stride, &off);
    c->IASetIndexBuffer(g_ib, DXGI_FORMAT_R32_UINT, 0); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->VSSetShader(g_vs, nullptr, 0); c->PSSetShader(g_ps, nullptr, 0);
    c->GSSetShader(nullptr, nullptr, 0); c->HSSetShader(nullptr, nullptr, 0); c->DSSetShader(nullptr, nullptr, 0);
    ID3D11Buffer* cbs[2] = { g_cb, g_bones };
    c->VSSetConstantBuffers(0, 2, cbs); c->PSSetConstantBuffers(0, 1, &g_cb);
    ID3D11SamplerState* ss[2] = { g_wrap, g_clamp };
    c->PSSetSamplers(0, 2, ss);
    c->PSSetShaderResources(7, 1, &env);
    for (auto& s : g_sec) {
        if (((s.flags & 2) != 0) != farModel) continue;
        ID3D11ShaderResourceView* t[7] = {};
        if (s.material == kSkin) { t[0] = g_tex[tSkinCol]; t[1] = g_tex[tSkinNrm]; t[2] = g_tex[tSkinM1]; t[3] = g_tex[tSkinM2]; t[4] = g_tex[tPores]; }
        else if (s.material == kCloth) { t[0] = g_tex[tClothCol]; t[1] = g_tex[tClothNrm]; t[2] = g_tex[tClothM1]; t[3] = g_tex[tClothM2]; t[4] = g_tex[tKnit]; t[5] = g_tex[tTwill]; t[6] = g_tex[tLeather]; }
        else if (s.material == kCards) t[0] = g_tex[tHair];
        c->PSSetShaderResources(0, 7, t);
        c->PSSetConstantBuffers(2, 1, &g_mat[s.material]);
        c->RSSetState((s.flags & 1) ? g_rsTwo : g_rsCull);
        bool glass = s.material == kCornea;
        c->OMSetBlendState(glass ? g_bsAdd : g_bsOpaque, nullptr, 0xFFFFFFFF);
        c->OMSetDepthStencilState(glass ? g_dsTest : g_dsWrite, 0);
        c->DrawIndexed(s.count, s.first, 0);
    }
    ID3D11ShaderResourceView* none[8] = {};
    c->PSSetShaderResources(0, 8, none);
}

bool JackHasFar() { for (auto& s : g_sec) if (s.flags & 2) return true; return false; }

const unsigned char* JackDevVertices(size_t& count) { count = g_v.size(); return (const unsigned char*)g_v.data(); }
