/*
    TorusTap_Sharpen.fx
    Two-Stage Multi-Scale Detail Extraction & Curvature-Damped Soft Limiter
    Copyright (C) 2026 Artem
    License: GNU GPL v3 (https://gnu.org)
*/

#include "ReShade.fxh"

uniform float fStrength <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.5; ui_step = 0.05;
    ui_label = "Sharpen Strength";
> = 0.65;

uniform float fNoiseFloor <
    ui_type = "slider";
    ui_min = 0.001; ui_max = 0.08; ui_step = 0.001;
    ui_label = "Noise Gate Threshold (f0)";
> = 0.015;

uniform float fTau <
    ui_type = "slider";
    ui_min = 0.02; ui_max = 0.50; ui_step = 0.01;
    ui_label = "Soft Limiter Scale (tau)";
> = 0.12;

float GetLuma(float3 c)
{
    return dot(max(c, 0.0), float3(0.2126, 0.7152, 0.0722));
}

float3 PS_TorusTapSharpen(float4 vpos : SV_Position, float2 texcoord : TEXCOORD) : SV_Target
{
    float2 px = ReShade::PixelSize;
    float3 c0 = tex2D(ReShade::BackBuffer, texcoord).rgb;
    float I0  = GetLuma(c0);

    float lN = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( 0.0,  -px.y)).rgb);
    float lS = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( 0.0,   px.y)).rgb);
    float lW = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(-px.x,  0.0 )).rgb);
    float lE = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( px.x,  0.0 )).rgb);
    float M1 = 0.25 * (lN + lS + lW + lE);

    float lNW = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(-px.x, -px.y)).rgb);
    float lNE = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( px.x, -px.y)).rgb);
    float lSW = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(-px.x,  px.y)).rgb);
    float lSE = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( px.x,  px.y)).rgb);
    float M2  = 0.25 * (lNW + lNE + lSW + lSE);

    const float PHI_INV = 0.61803399;
    float d0 = I0 - M1;
    float d1 = M1 - M2;
    float x0 = d0 + PHI_INV * d1;

    float maxDiff = max(abs(d0), abs(d1));
    float s = smoothstep(fNoiseFloor, 2.5 * fNoiseFloor, maxDiff);
    float gamma = s * s;
    float x = x0 * gamma;

    float d2 = min(maxDiff, abs(d0 - d1));
    float tau = max(fTau, 1e-4);
    float f = (x * tau) / sqrt(tau * tau + x * x + d2 * d2);

    return saturate(c0 + f * fStrength);
}

technique TorusTap_Sharpen
{
    pass
    {
        VertexShader = PostProcessVS;
        PixelShader  = PS_TorusTapSharpen;
    }
}
