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
    ui_label = "4-PI Mobius Loop Speed";
> = 2.25;

uniform float AntiFlickerGain <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.05;
    ui_label = "Temporal Anti-Flicker Gain";
> = 0.40;

uniform int ViewMode <
    ui_type = "combo";
    ui_items = "0: FINAL (VS-Offloaded 4-PI)\0"
               "1: S2 Edge Stop Mask (w = exp(-f))\0"
               "2: Temporal Half-Loop Diff\0";
    ui_label = "Unified View Mode";
> = 0;

uniform float Timer < source = "timer"; >;

texture2D TexMobiusHistVS < pooled = false; > {
    Width = BUFFER_WIDTH / 2;
    Height = BUFFER_HEIGHT / 2;
    Format = R8;
};
sampler2D SampMobiusHistVS { Texture = TexMobiusHistVS; };

struct VS_Out {
    float4 vpos   : SV_Position;
    float2 uv     : TEXCOORD0;
    float2 mobius : TEXCOORD1; // x = carrier, y = twist (считается 3 раза на кадр!)
};

// Вершинный шейдер: вся тригонометрия 4-PI выполняется 3 раза на весь экран
VS_Out VS_MobiusOptics(uint id : SV_VertexID) {
    VS_Out o;
    PostProcessVS(id, o.vpos, o.uv);

    float phase = (Timer * 0.001) * TemporalLoopSpeed * 1.5707963; // 0..4*PI
    float sHalf, cHalf;
    sincos(0.5 * phase, sHalf, cHalf);
    float sFull = sin(phase);

    o.mobius.x = sFull;              // антипериодическая несущая 4*PI
    o.mobius.y = abs(sHalf);         // огибающая скрутки
    return o;
}

float LumaHDR(float3 c) {
    float l = dot(c, float3(0.2126, 0.7152, 0.0722));
    return l / (1.0 + l);
}

// Проход 1: Пиксельный шейдер получает готовые carrier/twist без единого sin/cos
float4 PS_UnifiedVS(float4 vpos : SV_Position, float2 uv : TexCoord) : SV_Target {
    float2 px = ReShade::PixelSize;
    
    float3 c0 = tex2D(ReShade::BackBuffer, uv).rgb;

    float2 ndc = uv * 2.0 - 1.0;
    ndc.x *= ReShade::AspectRatio;
    float r2 = dot(ndc, ndc);
    float inv_lambda2 = 1.0 + 0.15 * r2;

    float3 cN = tex2D(ReShade::BackBuffer, uv + float2(0.0, -px.y)).rgb;
    float3 cS = tex2D(ReShade::BackBuffer, uv + float2(0.0,  px.y)).rgb;
    float3 cW = tex2D(ReShade::BackBuffer, uv + float2(-px.x, 0.0)).rgb;
    float3 cE = tex2D(ReShade::BackBuffer, uv + float2( px.x, 0.0)).rgb;

    float l0 = LumaHDR(c0);
    float lN = LumaHDR(cN), lS = LumaHDR(cS), lW = LumaHDR(cW), lE = LumaHDR(cE);

    float gx = (lE - lW) * 0.5;
    float gy = (lS - lN) * 0.5;
    float grad2_S2 = (gx * gx + gy * gy) * inv_lambda2;

    float w = exp(-grad2_S2 / max(EdgeSigma * EdgeSigma, 1e-5));

    float3 blur = (cN + cS + cW + cE) * 0.25;
    float3 lapS2 = (c0 - blur) * inv_lambda2;

    

    float carrier = i.mobius.x;
    float twist   = i.mobius.y;

    float breakGate = smoothstep(0.30, 0.45, abs(halfDiff)); 
    float3 baseFiltered = lerp(c0, blur, SmoothStrength * w);
    float3 crisp = baseFiltered + lapS2 * (EdgeBoost * (1.0 - w));
    float histLuma = tex2D(SampMobiusHistVS, uv).r;
    float lCurr = dot(crisp, float3(0.2126, 0.7152, 0.0722)); float halfDiff = 0.5 * (lCurr - histLuma);
    float breakGate = smoothstep(0.15, 0.30, abs(halfDiff));
    float temporalDamp = AntiFlickerGain * (w * w) * breakGate;
    float3 finalCol = saturate(crisp);

    if (ViewMode == 1) return float4(w.xxx, 1.0);
    if (ViewMode == 2) return float4(abs(halfDiff) * 6.0, twist * 0.5, 0.2, 1.0);
    return float4(finalCol, 1.0);
}

// Проход 2: Обновление half-res истории (R8)
float PS_UpdateHistoryVS(float4 vpos : SV_Position, float2 uv : TexCoord) : SV_Target {
    float lCurr = dot(tex2D(ReShade::BackBuffer, uv).rgb, float3(0.2126, 0.7152, 0.0722));
    float lPrev = tex2D(SampMobiusHistVS, uv).r;
    return lerp(lPrev, lCurr, 0.35);
}

technique TorusTap_Unified_VS {
    pass UnifiedOpticsVS {
        VertexShader = PostProcessVS;
        PixelShader = PS_UnifiedVS;
    }
    pass MobiusHistoryVS {
        VertexShader = PostProcessVS;
        PixelShader = PS_UpdateHistoryVS;
        RenderTarget = TexMobiusHistVS;
    }
}










