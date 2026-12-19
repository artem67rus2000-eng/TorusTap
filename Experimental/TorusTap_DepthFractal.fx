#include "ReShade.fxh"

uniform float fGlobalGain <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 2.0; ui_step = 0.05;
    ui_label = "Fractal Integral Gain (Lambda)";
> = 0.90;

uniform float fFractalSelfSim <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.02;
    ui_label = "Golden Self-Similarity (0.618)";
> = 0.618;

uniform float fDepthOcclusion <
    ui_type = "slider";
    ui_min = 0.001; ui_max = 0.05; ui_step = 0.001;
    ui_label = "Z-Buffer Silhouette Edge Guard";
> = 0.008;

uniform float fRippleFloor <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 0.08; ui_step = 0.005;
    ui_label = "Surface Noise Floor";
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

float FractalKernel(float x, float tau)
{
    float s = x / max(tau, 1e-4);
    return x * rsqrt(1.0 + s * s);
}

float4 PS_DepthFractal(float4 pos : SV_Position, float2 texcoord : TEXCOORD) : SV_Target
{
    float3 c0 = tex2D(ReShade::BackBuffer, texcoord).rgb;
    float L0 = GetLuma(c0);
    float Z0 = ReShade::GetLinearizedDepth(texcoord);

    float2 px1 = ReShade::PixelSize * max(1.0, float(BUFFER_HEIGHT) / 1050.0);
    float2 px2 = px1 * 1.61803399;
    float2 px3 = px1 * 2.61803399;

    // 1. ??????? ?????? M1 + ???????? ??????? Z (?????? ?? ?????????? ???? ? ??????)
    float2 uvR = texcoord + float2( px1.x,  0.0);
    float2 uvL = texcoord + float2(-px1.x,  0.0);
    float2 uvD = texcoord + float2( 0.0,  px1.y);
    float2 uvU = texcoord + float2( 0.0, -px1.y);

    float lR = GetLuma(tex2D(ReShade::BackBuffer, uvR).rgb);
    float lL = GetLuma(tex2D(ReShade::BackBuffer, uvL).rgb);
    float lD = GetLuma(tex2D(ReShade::BackBuffer, uvD).rgb);
    float lU = GetLuma(tex2D(ReShade::BackBuffer, uvU).rgb);

    // ???? ?? ??????? Z (?????? ??????????? ????????: ?? ????????? ???????? ???? ? ?????)
    float wR = exp(-abs(Z0 - ReShade::GetLinearizedDepth(uvR)) / fDepthOcclusion);
    float wL = exp(-abs(Z0 - ReShade::GetLinearizedDepth(uvL)) / fDepthOcclusion);
    float wD = exp(-abs(Z0 - ReShade::GetLinearizedDepth(uvD)) / fDepthOcclusion);
    float wU = exp(-abs(Z0 - ReShade::GetLinearizedDepth(uvU)) / fDepthOcclusion);
    float wSum = wR + wL + wD + wU + 1e-4;
    float M1 = (lR * wR + lL * wL + lD * wD + lU * wU) / wSum;

    // 2. ??????? (1.618) ? ??????? (2.618) ???? ???????? ????????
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

    // ????? ??????? ??????? (????????? ??????? ??????????? ?????? ?? ???????? ????????)
    float silhouetteSafe = saturate(wSum * 0.25);

    float d0 = (L0 - M1) * smoothstep(fRippleFloor, fRippleFloor * 3.0 + 1e-4, abs(L0 - M1));
    float d1 = (M1 - M2) * silhouetteSafe;
    float d2 = (M2 - M3) * silhouetteSafe;

    // ????????? ??????? ? ??????? ? Z-??????? ????????
    float psi = fFractalSelfSim;
    float inner2 = FractalKernel(d2, 0.065);
    float inner1 = FractalKernel(d1 + psi * inner2, 0.065);
    float outer0 = FractalKernel(d0 + psi * inner1, 0.065);

    float maxNear = max(L0, max(max(lR, lL), max(lD, lU)));
    float uiMask = 1.0 - smoothstep(fUiGuardLow, fUiGuardHigh, maxNear);

    return float4(saturate(c0 + outer0 * fGlobalGain * uiMask), 1.0);
}

technique TorusTap_DepthFractal
{
    pass { VertexShader = PostProcessVS; PixelShader = PS_DepthFractal; }
}