#pragma once
// Our player model: loading coop\jack\ (jack.jbm + DDS textures) and drawing one posed body with our own shader.
// No game knowledge here, so tools/jackview can draw the same model offline (WARP) to check it.
#include "render.h"
struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;
struct ID3D11RenderTargetView;
struct ID3D11DepthStencilView;

// folder with a trailing backslash; log may be null
bool JackLoad(const wchar_t* folder, void (*log)(const char*, ...));
const RModelInfo& JackInfo();
bool JackGfx(ID3D11Device* dev);   // once, after JackLoad (creates buffers, textures, shaders)

struct JackView {
    float vp[4][4];                       // world -> clip (rows)
    float camPos[3], camRight[3], camUp[3], camFwd[3];
    float envStrength = 2.6f;             // how strongly the surroundings light the body
    float floor = 0.004f;                 // a tiny light floor so it never turns pure black
};
// skin: nb 3x4 matrices (rows), model -> world. env: the scene around the body (mipped, 512x512 or so).
void JackDraw(ID3D11DeviceContext* ctx, const JackView& v, const float* skin, ID3D11ShaderResourceView* env,
              ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, unsigned width, unsigned height);
// tools only: the loaded vertex array (76-byte records: position at 0, bone slots at 52, weights at 56) before
// JackGfx frees it
const unsigned char* JackDevVertices(size_t& count);
