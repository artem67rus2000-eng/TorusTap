#include "ReShade.fxh"

uniform float FoldThreshold <
    ui_type = "slider";
    ui_min = 0.005; ui_max = 0.15; ui_step = 0.005;
    ui_label = "Origami Crease Threshold (Flat vs Fold)";
> = 0.030;

uniform float FlatSmooth <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.02;
    ui_label = "Unfolded Sheet Smoothing";
> = 0.45;

uniform float SphereFoldGain <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.5; ui_step = 0.05;
    ui_label = "Isometric Sphere Fold Gain (Mountain/Valley)";
> = 0.50;

uniform float uiGuardLow <
    ui_type = "slider";
    ui_min = 0.40; ui_max = 0.90; ui_step = 0.01;
    ui_label = "Bright UI Guard Start (Luma)";
> = 0.78;

uniform float uiGuardHigh <
    ui_type = "slider";
    ui_min = 0.50; ui_max = 1.00; ui_step = 0.01;
    ui_label = "Bright UI Guard Full Cut (Luma)";
> = 0.96;

uniform int ViewMode <
    ui_type = "combo";
    ui_items = "0: FINAL (Origami Sphere Isometric)\0"
               "1: Mountain (+) vs Valley (-) Creases\0"
               "2: Fold Activation Mask (2.5% Edges)\0";
    ui_label = "Origami View Mode";
> = 0;

float Luma(float3 c) {
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

float4 PS_OrigamiSphere(float4 vpos : SV_Position, float2 uv : TexCoord) : SV_Target {
    float2 px = ReShade::PixelSize;

    float3 c0 = tex2D(ReShade::BackBuffer, uv).rgb;
    float3 cN = tex2D(ReShade::BackBuffer, uv + float2(0.0, -px.y)).rgb;
    float3 cS = tex2D(ReShade::BackBuffer, uv + float2(0.0,  px.y)).rgb;
    float3 cW = tex2D(ReShade::BackBuffer, uv + float2(-px.x, 0.0)).rgb;
    float3 cE = tex2D(ReShade::BackBuffer, uv + float2( px.x, 0.0)).rgb;

    float l0 = Luma(c0);
    float lN = Luma(cN), lS = Luma(cS), lW = Luma(cW), lE = Luma(cE);

    float3 avg4 = (cN + cS + cW + cE) * 0.25;
    float lAvg4 = (lN + lS + lW + lE) * 0.25;

    // Дискретная кривизна перегиба: гора (+) / долина (-)
    float k_fold = (lN + lS) - (lW + lE);
    // Изометрическая проекция в единичную сферу S2 без растяжения площади: k / (1 + |k|)
    float iso_sphere = k_fold / (1.0 + abs(k_fold));

    // Защита яркого UI
    float uiGuard = 1.0 - smoothstep(uiGuardLow, max(uiGuardHigh, uiGuardLow + 0.01), lAvg4);

    // Активация складки только на рёбрах перегиба
    float edgeCrease = max(abs(k_fold), abs(l0 - lAvg4));
    float foldMask = smoothstep(FoldThreshold, FoldThreshold * 2.5, edgeCrease) * uiGuard;

    // Развёрнутый плоский лист -> сглаживание зерна; сложенная сфера -> изометрический рельеф
    float3 flatSheet = lerp(c0, avg4, FlatSmooth * (1.0 - foldMask));
    float3 ridgeRelief = (c0 - avg4) * (SphereFoldGain * foldMask) + iso_sphere * (0.12 * SphereFoldGain * foldMask);
    float3 finalCol = saturate(flatSheet + ridgeRelief);

    if (ViewMode == 1) {
        float mtn = max(0.0,  iso_sphere) * 6.0;
        float val = max(0.0, -iso_sphere) * 6.0;
        return float4(mtn, 0.15 * foldMask, val, 1.0);
    }
    if (ViewMode == 2) return float4(foldMask.xxx, 1.0);
    return float4(finalCol, 1.0);
}

technique TorusTap_OrigamiSphere {
    pass OrigamiPass {
        VertexShader = PostProcessVS;
        PixelShader  = PS_OrigamiSphere;
    }
}
