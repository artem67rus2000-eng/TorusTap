#include "ReShade.fxh"

uniform float fEdgeCPlus <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.5; ui_step = 0.05;
    ui_label = "A1 / C+ Edge Sharpness (R1 = 1.0)";
> = 0.42;

uniform float fPlaneCMinus <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.2; ui_step = 0.05;
    ui_label = "X2 / C- Golden Relief (R2 = 1.618)";
> = 0.22;

uniform float fNoiseFloor <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 0.10; ui_step = 0.005;
    ui_label = "Texture Ripple Suppression (Deadzone)";
> = 0.025;

uniform float fWheelerBridge <
    ui_type = "slider";
    ui_min = 0.5; ui_max = 8.0; ui_step = 0.25;
    ui_label = "Wheeler C1 Bridge Transition";
> = 2.5;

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
float SmootherStep(float x) { x = saturate(x); return x * x * x * (x * (x * 6.0 - 15.0) + 10.0); }

float4 PS_WheelerGolden(float4 pos : SV_Position, float2 texcoord : TEXCOORD) : SV_Target
{
    float3 c0 = tex2D(ReShade::BackBuffer, texcoord).rgb;
    float L0 = GetLuma(c0);
    float2 px1 = ReShade::PixelSize * max(1.0, float(BUFFER_HEIGHT) / 1050.0);

    float lR = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( px1.x,  0.0)).rgb);
    float lL = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(-px1.x,  0.0)).rgb);
    float lD = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( 0.0,  px1.y)).rgb);
    float lU = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( 0.0, -px1.y)).rgb);
    float zCPlus = L0 - 0.25 * (lR + lL + lD + lU);

    // ?????????? ?????? ???? ???????? (??????? ???? ?? ???? ????)
    float noiseGate = smoothstep(fNoiseFloor, fNoiseFloor * 3.0 + 1e-4, abs(zCPlus));

    // ??????? ??????? ???? X2 ?????? ?? ?????????? ???????? (??? ?????????? ???????? ?? ????)
    float2 grad = float2(lR - lL, lD - lU);
    float gLen = length(grad);
    float2 dir = (gLen > fNoiseFloor * 2.0) ? (grad / gLen) : float2(0.70710678, 0.70710678);
    float2 ortho = float2(-dir.y, dir.x);
    float2 step2 = px1 * 1.61803399;

    float x2_1 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + dir * step2).rgb);
    float x2_2 = GetLuma(tex2D(ReShade::BackBuffer, texcoord - dir * step2).rgb);
    float x2_3 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + ortho * step2).rgb);
    float x2_4 = GetLuma(tex2D(ReShade::BackBuffer, texcoord - ortho * step2).rgb);
    float zCMinus = L0 - 0.25 * (x2_1 + x2_2 + x2_3 + x2_4);

    float wBridge = SmootherStep(abs(zCPlus) * fWheelerBridge * 6.0);
    float combinedZ = lerp(zCMinus * fPlaneCMinus, zCPlus * fEdgeCPlus, wBridge) * noiseGate;

    float maxNear = max(L0, max(max(lR, lL), max(lD, lU)));
    float uiMask = 1.0 - smoothstep(fUiGuardLow, fUiGuardHigh, maxNear);
    return float4(saturate(c0 + clamp(combinedZ, -0.14, 0.14) * uiMask), 1.0);
}

technique TorusTap_WheelerGolden
{
    pass { VertexShader = PostProcessVS; PixelShader = PS_WheelerGolden; }
}