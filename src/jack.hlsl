// Our player model's shader (src/jackdraw.cpp). Compiled when the mod is built (build.bat: fxc) and kept in
// the DLL, so nothing is compiled while the game runs (safer under Proton).
cbuffer C : register(b0) { float4 r0; float4 r1; float4 r2; float4 r3; float4 camPos; float4 camRight; float4 camUp; float4 camFwd;
                           float4 params; float4 tile0; float4 tile1; float4 fog; float4 fogR; };
cbuffer B : register(b1) { float4 bones[240]; };
cbuffer M : register(b2) { int4 mat; };
Texture2D tCol : register(t0); Texture2D tNrm : register(t1); Texture2D tM1 : register(t2); Texture2D tM2 : register(t3);
Texture2D tD0 : register(t4); Texture2D tD1 : register(t5); Texture2D tD2 : register(t6); Texture2D env : register(t7);
SamplerState sWrap : register(s0); SamplerState sClamp : register(s1);
struct VI { float3 p : POSITION; float3 n : NORMAL; float4 t : TANGENT; float2 uv : TEXCOORD0; float4 c : COLOR;
            uint4 b : BLENDINDICES; float4 w : BLENDWEIGHT; float4 a : TEXCOORD1; };
struct VO { float4 pos : SV_Position; float3 wp : TEXCOORD0; float3 n : TEXCOORD1; float4 t : TEXCOORD2; float2 uv : TEXCOORD3;
            float4 c : COLOR; float4 a : TEXCOORD4; };
float3 Xf(uint i, float4 p) { return float3(dot(bones[i * 3], p), dot(bones[i * 3 + 1], p), dot(bones[i * 3 + 2], p)); }
VO vs(VI i) {
    VO o;
    float4 p = float4(i.p, 1), n = float4(i.n, 0), t = float4(i.t.xyz, 0);
    float3 wp = 0, wn = 0, wt = 0;
    [unroll] for (int k = 0; k < 4; ++k) { wp += i.w[k] * Xf(i.b[k], p); wn += i.w[k] * Xf(i.b[k], n); wt += i.w[k] * Xf(i.b[k], t); }
    float4 h = float4(wp, 1);
    o.pos = float4(dot(r0, h), dot(r1, h), dot(r2, h), dot(r3, h));
    o.wp = wp; o.n = wn; o.t = float4(wt, i.t.w); o.uv = i.uv; o.c = i.c; o.a = i.a;
    return o;
}
static const float PI = 3.14159265;
float3 Lin(float3 c) { return pow(max(c, 0), 2.2); }
float Lum(float3 c) { return dot(c, float3(0.3, 0.59, 0.11)); }
float3 EnvAt(float3 d, float mip) { float2 s = float2(dot(d, camRight.xyz), -dot(d, camUp.xyz)); return env.SampleLevel(sClamp, 0.5 + 0.3 * s, mip).rgb; }
float DGgx(float nh, float a2) { float d = nh * nh * (a2 - 1) + 1; return a2 / (PI * d * d); }
float VisSmith(float nv, float nl, float a2) { float gv = nl * sqrt(nv * nv * (1 - a2) + a2), gl = nv * sqrt(nl * nl * (1 - a2) + a2); return 0.5 / max(gv + gl, 1e-5); }
float FSchlick(float f0, float c) { float x = 1 - c; float x2 = x * x; return f0 + (1 - f0) * x2 * x2 * x; }
float FRough(float f0, float nv, float r) { float x = 1 - nv; float x2 = x * x; return f0 + (max(1 - r, f0) - f0) * x2 * x2 * x; }
float SpecOcc(float nv, float ao, float r) { return saturate(pow(abs(nv + ao), exp2(-16 * r - 1)) - 1 + ao); }
// the game's distance fog: linear from fogR.x (start) at rate fogR.y, up to fog.a
float FogAt(float3 wp) { return fog.a * saturate((length(wp - camPos.xyz) - fogR.x) * fogR.y); }
float3 Nts(float2 xy) { xy = xy * 2 - 1; return float3(xy, sqrt(saturate(1 - dot(xy, xy)))); }
float3 Udn(float3 a, float3 b, float s) { return normalize(float3(a.xy + b.xy * s, a.z)); }
float Bayer(float2 p) {
    int2 q = int2(p) & 3;
    const float m[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
    return (m[q.y * 4 + q.x] + 0.5) / 16;
}
float Spec2(float nh, float nv, float nl, float r) {   // two GGX lobes (skin: broad + tight, 85 / 15)
    float a1 = r * r, b = max(r * 0.55, 0.08), a2 = b * b; a1 *= a1; a2 *= a2;
    return (0.85 * DGgx(nh, a1) * VisSmith(nv, nl, a1) + 0.15 * DGgx(nh, a2) * VisSmith(nv, nl, a2)) * nl;
}
float Spec1(float nh, float nv, float nl, float r) { float a = r * r; a *= a; return DGgx(nh, a) * VisSmith(nv, nl, a) * nl; }
float Charlie(float nh, float r) { float a = r * r, inv = 1 / a, s2 = 1 - nh * nh; return (2 + inv) * pow(max(s2, 1e-4), inv * 0.5) / (2 * PI); }
float Kajiya(float3 t, float3 h, float e) { float th = dot(t, h); return pow(sqrt(saturate(1 - th * th)), e); }

float4 ps(VO i, bool front : SV_IsFrontFace) : SV_Target {
    int m = mat.x;
    float3 N0 = normalize(i.n); if (!front) N0 = -N0;
    float3 Tg = normalize(i.t.xyz - N0 * dot(i.t.xyz, N0));
    float3 Bt = cross(N0, Tg) * (i.t.w < 0 ? -1 : 1);
    float3 V = normalize(camPos.xyz - i.wp);
    // the light around the body: average, a key from the brighter side of the picture, reflections
    float3 avg = env.SampleLevel(sClamp, float2(0.5, 0.5), 9).rgb;
    float3 eL = env.SampleLevel(sClamp, float2(0.15, 0.5), 6).rgb, eR = env.SampleLevel(sClamp, float2(0.85, 0.5), 6).rgb;
    float3 eU = env.SampleLevel(sClamp, float2(0.5, 0.15), 6).rgb, eD = env.SampleLevel(sClamp, float2(0.5, 0.85), 6).rgb;
    float2 g = clamp(float2(Lum(eR) - Lum(eL), Lum(eU) - Lum(eD)) / (Lum(avg) + 1e-4), -1.5, 1.5);
    float3 Ld = normalize(camRight.xyz * g.x * 0.6 + camUp.xyz * g.y * 0.6 - camFwd.xyz * 0.55 + float3(0, 0, 0.65));
    float3 key = lerp(avg, max(max(eL, eR), max(eU, eD)), 0.5) * params.x;
    float3 Hh = normalize(Ld + V);

    float3 col = 0;
    if (m == 5) {   // cornea / glass: reflection and the light's glint only (added on top)
        float nv = saturate(dot(N0, V)) + 1e-4, nl = saturate(dot(N0, Ld)), nh = saturate(dot(N0, Hh));
        float F = FSchlick(0.025, saturate(dot(V, Hh)));
        float3 s = key * min(Spec1(nh, nv, nl, 0.06) * F, 6.0) + EnvAt(reflect(-V, N0), 2) * params.x * FSchlick(0.025, nv);
        return float4(s * (1 - FogAt(i.wp)), 0);
    }
    float3 albedo = Lin(i.c.rgb), N = N0, Nd = N0;
    float ao = 1, rough = 0.5, f0 = 0.04, specK = 1, cav = 1, wrapR = 0.15, wrapG = 0.15, wrapB = 0.15, transl = 0, sheen = 0;
    float3 strand = 0; bool hair = false;
    float3x3 tbn = float3x3(Tg, Bt, N0);
    if (m == 0) {   // skin
        float4 c = tCol.Sample(sWrap, i.uv); albedo = c.rgb; transl = c.a;
        float2 m1 = tM1.Sample(sWrap, i.uv).rg, m2 = tM2.Sample(sWrap, i.uv).rg;
        ao = m1.x; rough = clamp(m1.y, 0.12, 1); cav = lerp(0.35, 1, m2.x); f0 = 0.028;
        float3 n = Udn(Nts(tNrm.Sample(sWrap, i.uv).rg), Nts(tD0.Sample(sWrap, i.uv * tile0.xy).rg), m2.y * 0.6);
        N = normalize(mul(n, tbn));
        Nd = normalize(mul(Nts(tNrm.SampleBias(sWrap, i.uv, 2.5).rg), tbn));
        wrapR = 0.42; wrapG = 0.2; wrapB = 0.12;
    } else if (m == 1) {   // cloth: wool, twill trousers, leather shoes by the region map
        albedo = tCol.Sample(sWrap, i.uv).rgb;
        float2 m1 = tM1.Sample(sWrap, i.uv).rg, m2 = tM2.Sample(sWrap, i.uv).rg;
        ao = m1.x; rough = clamp(m1.y, 0.12, 1); sheen = m2.y;
        float reg = m2.x;
        float3 n = Nts(tNrm.Sample(sWrap, i.uv).rg);
        if (reg < 0.185) { n = Udn(n, Nts(tD0.Sample(sWrap, i.uv * tile0.zw).rg), 1.0); specK = 0.35; wrapR = wrapG = wrapB = 0.35; }
        else if (reg < 0.26) { n = Udn(n, Nts(tD1.Sample(sWrap, i.uv * tile1.xy).rg), 0.6); specK = 0.8; wrapR = wrapG = wrapB = 0.2; }
        else { n = Udn(n, Nts(tD2.Sample(sWrap, i.uv * tile1.zw).rg), 0.5); specK = 1.2; wrapR = wrapG = wrapB = 0.05; }
        N = Nd = normalize(mul(n, tbn));
    } else if (m == 2) {   // eyes (sclera, iris, pupil, inner corner): colour per point, wet
        rough = 0.3; f0 = 0.03; wrapR = 0.25; wrapG = wrapB = 0.15;
    } else {   // hair: the close shell (fades out at the hairline, opens at the part) and the cards
        hair = true;
        float alpha;
        if (m == 3) {
            float d = i.a.y, w = i.a.z;
            float gap = exp(-0.5 * (d / 0.0011) * (d / 0.0011)) * w, dark = exp(-0.5 * (d / 0.0035) * (d / 0.0035)) * w;
            albedo *= 1 - 0.45 * dark;
            alpha = i.a.x * (1 - gap);
            strand = Tg;
        } else {
            float4 c = tCol.Sample(sWrap, i.uv); albedo = c.rgb; alpha = c.a;
            strand = Bt;
        }
        clip(alpha - (0.2 + 0.6 * Bayer(i.pos.xy)));
        rough = 0.5; wrapR = wrapG = wrapB = 0.3;
    }
    float nv = saturate(dot(N, V)) + 1e-4, ndl = dot(N, Ld), nl = saturate(ndl), nh = saturate(dot(N, Hh)), vh = saturate(dot(V, Hh));
    float ndlD = dot(Nd, Ld);
    float3 wrap = float3(wrapR, wrapG, wrapB);
    float3 diffKey = saturate((float3(ndlD, ndl, ndl) + wrap) / (1 + wrap));
    float3 irr = lerp(avg, EnvAt(Nd, 7), 0.7) * params.x * (0.8 + 0.2 * Nd.z);
    col = albedo * (irr * 0.45 * ao + key * diffKey * 0.75) + params.y * albedo;
    float so = SpecOcc(nv, ao, rough);
    if (hair) {   // strand highlights: a white-ish one along the comb, a coloured one shifted towards the tips
        float3 t1 = normalize(strand + N * 0.08), t2 = normalize(strand - N * 0.12);
        float3 s = key * (Kajiya(t1, Hh, 80) * 0.10 * float3(0.62, 0.48, 0.36) + Kajiya(t2, Hh, 22) * 0.18 * sqrt(albedo)) * saturate(ndl + 0.3);
        col += s + EnvAt(reflect(-V, N), 6) * params.x * 0.03 * so;
    } else {
        float spec = (m == 0 ? Spec2(nh, nv, nl, rough) : Spec1(nh, nv, nl, rough)) * FSchlick(f0, vh);
        float3 envR = EnvAt(reflect(-V, N), 2 + rough * 6) * params.x * FRough(f0, nv, rough);
        col += (key * spec + envR * 0.6 * so) * cav * specK;
    }
    if (m == 0)   // light through thin skin (ears, nose edges, fingers) from behind
        col += transl * key * float3(1.0, 0.28, 0.12) * (pow(saturate(dot(V, -Ld)), 2) * 0.5 + saturate(-ndl) * 0.2);
    if (sheen > 0)   // wool: a soft glow at grazing angles
        col += sheen * lerp(albedo, 1, 0.4) * (key * Charlie(nh, 0.45) * nl / (4 * (nl + nv - nl * nv) + 1e-4) * 0.5 + irr * pow(1 - nv, 3) * 0.35 * ao);
    return float4(lerp(col, fog.rgb, FogAt(i.wp)), 1);
}
