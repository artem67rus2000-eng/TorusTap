#include "ReShade.fxh"

uniform float EdgeSigma <
    ui_type = "slider";
    ui_min = 0.02; ui_max = 0.50; ui_step = 0.005;
    ui_label = "S2 Edge Threshold (Sigma)";
> = 0.14;

uniform float SmoothStrength <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.02;
    ui_label = "S2 Diffusion Strength";
> = 0.55;

uniform float EdgeBoost <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.5; ui_step = 0.05;
    ui_label = "Coronagraph Boundary Boost";
> = 0.45;

uniform float TemporalLoopSpeed <
    ui_type = "slider";
    ui_min = 0.5; ui_max = 8.0; ui_step = 0.1;
    ui_label = "Piecewise 4-Segment Loop Speed";
> = 2.25;

uniform float AntiFlickerGain <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.05;
    ui_label = "Temporal Anti-Flicker Gain";
> = 0.40;

uniform int ViewMode <
    ui_type = "combo";
    ui_items = "0: FINAL (Piecewise 4-Seg)\0"
               "1: S2 Edge Stop Mask (w = exp(-f))\0"
               "2: Temporal Half-Loop Diff\0";
    ui_label = "Unified View Mode";
> = 0;

uniform float Timer < source = "timer"; >;

texture2D TexMobiusHist < pooled = false; > {
    Width = BUFFER_WIDTH / 2;
    Height = BUFFER_HEIGHT / 2;
    Format = R8;
};
sampler2D SampMobiusHist { Texture = TexMobiusHist; };

float LumaHDR(float3 c) {
    float l = dot(c, float3(0.2126, 0.7152, 0.0722));
    return l / (1.0 + l);
}

// Проход 1: Конформная S2 диффузия + временная коррекция без тригонометрии
float4 PS_UnifiedPiecewise(float4 vpos : SV_Position, float2 uv : TexCoord) : SV_Target {
    float2 px = ReShade::PixelSize;
    float3 c0 = tex2D(ReShade::BackBuffer, uv).rgb;

    // Конформный фактор S2 (n=2): lambda(r) = 2 / (1 + r^2)
    float2 ndc = uv * 2.0 - 1.0;
    ndc.x *= ReShade::AspectRatio;
    float r2 = dot(ndc, ndc);
    float inv_lambda2 = 0.25 * (1.0 + r2) * (1.0 + r2);

    float3 cN = tex2D(ReShade::BackBuffer, uv + float2(0.0, -px.y)).rgb;
    float3 cS = tex2D(ReShade::BackBuffer, uv + float2(0.0,  px.y)).rgb;
    float3 cW = tex2D(ReShade::BackBuffer, uv + float2(-px.x, 0.0)).rgb;
    float3 cE = tex2D(ReShade::BackBuffer, uv + float2( px.x, 0.0)).rgb;

    float l0 = LumaHDR(c0);
    float lN = LumaHDR(cN), lS = LumaHDR(cS), lW = LumaHDR(cW), lE = LumaHDR(cE);

    float gx = (lE - lW) * 0.5;
    float gy = (lS - lN) * 0.5;
    float grad2_S2 = (gx * gx + gy * gy) * inv_lambda2;

    // Единственный exp() на пиксель: мера остановки границ
    float w = exp(-grad2_S2 / max(EdgeSigma * EdgeSigma, 1e-5));

    float3 blur = (cN + cS + cW + cE) * 0.25;
    float3 lapS2 = (c0 - blur) * inv_lambda2;

    // Чтение half-res буфера истории R8
    float histLuma = tex2D(SampMobiusHist, uv).r;
    float halfDiff = 0.5 * (l0 - histLuma);

    // Кусочно-линейная 4-сегментная петля u в [0, 4) БЕЗ sin/cos
    float u = frac((Timer * 0.001) * TemporalLoopSpeed * 0.25) * 4.0;
    float tri = 1.0 - abs(frac(u * 0.5) * 2.0 - 1.0); // 0 -> 1 -> 0 на полуцикле
    float signFlip = (u < 2.0) ? 1.0 : -1.0;          // инверсия Мёбиуса на [2, 4)
    float carrier = tri * signFlip;                   // 4 прямых отрезка
    float twist = 1.0 - abs(u * 0.5 - 1.0);           // линейная палатка 0 -> 1 -> 0

    float temporalDamp = saturate(0.6 * twist + 0.4 * abs(carrier)) * AntiFlickerGain * w;
    float3 baseFiltered = lerp(c0, blur, SmoothStrength * w);
    float3 crisp = baseFiltered + lapS2 * (EdgeBoost * (1.0 - w));
    float3 finalCol = saturate(crisp - halfDiff * temporalDamp * carrier);

    if (ViewMode == 1) return float4(w.xxx, 1.0);
    if (ViewMode == 2) return float4(abs(halfDiff) * 6.0, twist * 0.5, 0.2, 1.0);
    return float4(finalCol, 1.0);
}

// Проход 2: Обновление half-res истории (R8)
float PS_UpdateHistoryPiecewise(float4 vpos : SV_Position, float2 uv : TexCoord) : SV_Target {
    float lCurr = LumaHDR(tex2D(ReShade::BackBuffer, uv).rgb);
    float lPrev = tex2D(SampMobiusHist, uv).r;
    return lerp(lPrev, lCurr, 0.35);
}

technique TorusTap_Unified_Piecewise {
    pass UnifiedOpticsPiecewise {
        VertexShader = PostProcessVS;
        PixelShader = PS_UnifiedPiecewise;
    }
    pass MobiusHistoryPiecewise {
        VertexShader = PostProcessVS;
        PixelShader = PS_UpdateHistoryPiecewise;
        RenderTarget = TexMobiusHist;
    }
}
