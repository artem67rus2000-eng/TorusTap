#include "ReShade.fxh"

uniform float fGlobalGain <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 2.0; ui_step = 0.05;
    ui_label = "Global Integral Gain (Lambda)";
> = 0.95;

uniform float fFractalSelfSim <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.02;
    ui_label = "Fractal Self-Similarity (Golden = 0.618)";
> = 0.618;

uniform float fAttractorKnee <
    ui_type = "slider";
    ui_min = 0.01; ui_max = 0.25; ui_step = 0.005;
    ui_label = "Fractal Core Compression (Tau)";
> = 0.065;

uniform float fRippleFloor <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 0.08; ui_step = 0.005;
    ui_label = "Inner Bracket Noise Floor";
> = 0.022;

uniform float fUiGuardLow <
    ui_type = "slider";
    ui_min = 0.5; ui_max = 1.0; ui_step = 0.01;
    ui_label = "UI Guard Low Luma";
> = 0.82;

uniform float fUiGuardHigh <
    ui_type = "slider";
    ui_min = 0.5; ui_max = 1.0; ui_step = 0.01;
    ui_label = "UI Guard High Luma";
> = 0.95;

float GetLuma(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

// ??????????? ?????????? ??????? ???????????? ???? Phi(x)
float FractalKernel(float x, float tau)
{
    float s = x / max(tau, 1e-4);
    return (x * rsqrt(1.0 + s * s));
}

float4 PS_FractalEquation(float4 pos : SV_Position, float2 texcoord : TEXCOORD) : SV_Target
{
    float3 c0 = tex2D(ReShade::BackBuffer, texcoord).rgb;
    float L0 = GetLuma(c0);
    float2 px1 = ReShade::PixelSize * max(1.0, float(BUFFER_HEIGHT) / 1050.0);
    float2 px2 = px1 * 1.61803399; // phi^1
    float2 px3 = px1 * 2.61803399; // phi^2

    // 3 ???????????? ???????? (1.0 -> 1.618 -> 2.618)
    float m1_1 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( px1.x,  0.0)).rgb);
    float m1_2 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(-px1.x,  0.0)).rgb);
    float m1_3 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( 0.0,  px1.y)).rgb);
    float m1_4 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( 0.0, -px1.y)).rgb);
    float M1 = 0.25 * (m1_1 + m1_2 + m1_3 + m1_4);

    float m2_1 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( px2.x,  px2.y)).rgb);
    float m2_2 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(-px2.x, -px2.y)).rgb);
    float m2_3 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( px2.x, -px2.y)).rgb);
    float m2_4 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(-px2.x,  px2.y)).rgb);
    float M2 = 0.25 * (m2_1 + m2_2 + m2_3 + m2_4);

    float m3_1 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( px3.x,  0.0)).rgb);
    float m3_2 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(-px3.x,  0.0)).rgb);
    float m3_3 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( 0.0,  px3.y)).rgb);
    float m3_4 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( 0.0, -px3.y)).rgb);
    float M3 = 0.25 * (m3_1 + m3_2 + m3_3 + m3_4);

    float d0 = (L0 - M1) * smoothstep(fRippleFloor, fRippleFloor * 3.0 + 1e-4, abs(L0 - M1));
    float d1 = M1 - M2;
    float d2 = M2 - M3;

    // ????? ????????? ? ????????? ??????? ????????? ?????? ??????:
    // I = Phi( d0 + psi * Phi( d1 + psi * Phi(d2) ) )
    float psi = fFractalSelfSim;
    float inner2 = FractalKernel(d2, fAttractorKnee);
    float inner1 = FractalKernel(d1 + psi * inner2, fAttractorKnee);
    float outer0 = FractalKernel(d0 + psi * inner1, fAttractorKnee);

    float maxNear = max(L0, max(max(m1_1, m1_2), max(m1_3, m1_4)));
    float uiMask = 1.0 - smoothstep(fUiGuardLow, fUiGuardHigh, maxNear);

    float delta = outer0 * fGlobalGain * uiMask;
    return float4(saturate(c0 + delta), 1.0);
}

technique TorusTap_FractalEquation
{
    pass { VertexShader = PostProcessVS; PixelShader = PS_FractalEquation; }
}