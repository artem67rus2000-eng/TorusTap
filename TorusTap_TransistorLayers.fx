#include "ReShade.fxh"

uniform float KeyThreshold <
    ui_type = "slider";
    ui_min = 0.005; ui_max = 0.15; ui_step = 0.005;
    ui_label = "Transistor Key Threshold (Node 0 Deadzone)";
> = 0.035;

uniform float LayerSmooth <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.02;
    ui_label = "Base Layer Smoothing (Flat Zones)";
> = 0.50;

uniform float EdgeDrive <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.5; ui_step = 0.05;
    ui_label = "Quad-Valve Core Edge Drive";
> = 0.55;

uniform float uiGuardLow <
    ui_type = "slider";
    ui_min = 0.40; ui_max = 0.90; ui_step = 0.01;
    ui_label = "Bright UI Guard Start (Luma)";
> = 0.75;

uniform float uiGuardHigh <
    ui_type = "slider";
    ui_min = 0.50; ui_max = 1.00; ui_step = 0.01;
    ui_label = "Bright UI Guard Full Cut (Luma)";
> = 0.95;

uniform int ViewLayer <
    ui_type = "combo";
    ui_items = "0: FINAL (Transistor Quad-Core)\0"
               "1: Transistor Key Mask (Active Edges)\0"
               "2: Valve Balance (A1+/A2- vs L+/L-)\0";
    ui_label = "Layer View";
> = 0;

float Luma(float3 c) {
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

float4 PS_TransistorLayers(float4 vpos : SV_Position, float2 uv : TexCoord) : SV_Target {
    float2 px = ReShade::PixelSize;

    // Слой 0: исходный пиксель и 4 ортогональных соседа (без радиальной виньетки!)
    float3 c0 = tex2D(ReShade::BackBuffer, uv).rgb;
    float3 cN = tex2D(ReShade::BackBuffer, uv + float2(0.0, -px.y)).rgb;
    float3 cS = tex2D(ReShade::BackBuffer, uv + float2(0.0,  px.y)).rgb;
    float3 cW = tex2D(ReShade::BackBuffer, uv + float2(-px.x, 0.0)).rgb;
    float3 cE = tex2D(ReShade::BackBuffer, uv + float2( px.x, 0.0)).rgb;

    float l0 = Luma(c0);
    float lN = Luma(cN), lS = Luma(cS), lW = Luma(cW), lE = Luma(cE);

    // Слой 1: усреднённая база и дифференциальный сигнал относительно узла 0
    float3 blur = (cN + cS + cW + cE) * 0.25;
    float lBlur = (lN + lS + lW + lE) * 0.25;

    float A = l0 - lBlur;                 // амплитудное отклонение от узла 0
    float L = max(abs(lE - lW), abs(lS - lN)); // локальный градиент (скорость перепада)

    // Четыре однонаправленных ключа (A1+, A2-, L+) вокруг узла 0
    float A1 = max(0.0,  A);
    float A2 = max(0.0, -A);

    // Защита белого UI: на ярких плоских панелях (инвентарь) ключ мягко запирается
    float uiGuard = 1.0 - smoothstep(uiGuardLow, max(uiGuardHigh, uiGuardLow + 0.01), lBlur);

    // Транзисторный ключ: открывается только при пробое порога KeyThreshold
    float energy = (A1 + A2) * 0.5 + L * 0.5;
    float keyOpen = smoothstep(KeyThreshold, KeyThreshold * 2.5, energy) * uiGuard;

    // Слой 2: подавление зерна на закрытом ключе + подчёркивание контуров на открытом
    float3 flatLayer = lerp(c0, blur, LayerSmooth * (1.0 - keyOpen));
    float3 edgePulse = max(c0 - blur, 0.0) * (EdgeDrive * keyOpen); // без ухода в тёмный ореол!
    float3 finalCol  = saturate(flatLayer + edgePulse);

    if (ViewLayer == 1) return float4(keyOpen.xxx, 1.0);
    if (ViewLayer == 2) return float4(A1 * 4.0, A2 * 4.0, L * 2.0, 1.0);
    return float4(finalCol, 1.0);
}

technique TorusTap_TransistorLayers {
    pass MainPass {
        VertexShader = PostProcessVS;
        PixelShader  = PS_TransistorLayers;
    }
}

