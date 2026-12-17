#include "ReShade.fxh"

uniform float WillmoreDeadzone <
    ui_type = "slider";
    ui_min = 0.0005; ui_max = 0.02; ui_step = 0.0005;
    ui_label = "Willmore Energy Deadzone (Node 0)";
> = 0.0025;

uniform float FlatRelaxStrength <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.02;
    ui_label = "Minimal Surface Smoothing (Low H^2)";
> = 0.50;

uniform float RidgePreserveGain <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.5; ui_step = 0.05;
    ui_label = "Crease Curvature Crispness (High H^2)";
> = 0.55;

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
    ui_items = "0: FINAL (Willmore Minimal Surface)\0"
               "1: Willmore Bending Energy (H^2)\0"
               "2: Active Curvature Gate\0";
    ui_label = "Willmore View Mode";
> = 0;

float Luma(float3 c) {
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

float4 PS_Willmore(float4 vpos : SV_Position, float2 uv : TexCoord) : SV_Target {
    float2 px = ReShade::PixelSize;

    float3 c0 = tex2D(ReShade::BackBuffer, uv).rgb;
    float3 cN = tex2D(ReShade::BackBuffer, uv + float2(0.0, -px.y)).rgb;
    float3 cS = tex2D(ReShade::BackBuffer, uv + float2(0.0,  px.y)).rgb;
    float3 cW = tex2D(ReShade::BackBuffer, uv + float2(-px.x, 0.0)).rgb;
    float3 cE = tex2D(ReShade::BackBuffer, uv + float2( px.x, 0.0)).rgb;

    float l0 = Luma(c0);
    float lN = Luma(cN), lS = Luma(cS), lW = Luma(cW), lE = Luma(cE);

    // Вторая разность по осям X и Y = дискретная средняя кривизна Hx, Hy (как d2 в torustap_willmore_mobius.cpp)
    float Hx = lE - 2.0 * l0 + lW;
    float Hy = lS - 2.0 * l0 + lN;
    float willmoreH2 = Hx * Hx + Hy * Hy; // плотность энергии Уиллмора W ~ H^2

    float3 avg4 = (cN + cS + cW + cE) * 0.25;
    float lAvg4 = (lN + lS + lW + lE) * 0.25;

    float uiGuard = 1.0 - smoothstep(uiGuardLow, max(uiGuardHigh, uiGuardLow + 0.01), lAvg4);
    float wGate = smoothstep(WillmoreDeadzone, WillmoreDeadzone * 4.0, willmoreH2) * uiGuard;

    // Релаксация Уиллмора: выглаживаем мелкую рябь (низкая кривизна) и сохраняем чёткие изломы (высокая H^2)
    float3 minimalSurf = lerp(c0, avg4, FlatRelaxStrength * (1.0 - wGate));
    float3 edgeAccent  = max(c0 - avg4, 0.0) * (RidgePreserveGain * wGate);
    float3 finalCol    = saturate(minimalSurf + edgeAccent);

    if (ViewMode == 1) return float4(saturate(willmoreH2 * 80.0), saturate(abs(Hx) * 6.0), saturate(abs(Hy) * 6.0), 1.0);
    if (ViewMode == 2) return float4(wGate.xxx, 1.0);
    return float4(finalCol, 1.0);
}

technique TorusTap_Willmore {
    pass WillmorePass {
        VertexShader = PostProcessVS;
        PixelShader  = PS_Willmore;
    }
}
