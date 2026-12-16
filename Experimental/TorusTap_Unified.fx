// TorusTap_Unified.fx (v1.1) - S^2 Conformal Measure + 4*PI Periodic Temporal Envelope (t-1 diff)
#include "ReShade.fxh"
uniform int iUnifiedView < ui_type = "combo"; ui_items = "FINAL (S^2 Flow + 4PI Temporal)\0U1: F-ENERGY DENSITY\0U2: TEMPORAL DIFF (t-1)\0U3: SURGERY BOUNDARY\0"; ui_label = "Unified View Mode"; > = 0;
uniform float fRicciStep < ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; ui_step = 0.05; ui_label = "S^2 Ricci-Inspired Smoothing"; > = 0.45;
uniform float fMeasureScale < ui_type = "slider"; ui_min = 0.02; ui_max = 0.30; ui_step = 0.01; ui_label = "Measure Scale (sigma_f)"; > = 0.08;
uniform float fConformalSharpen < ui_type = "slider"; ui_min = 0.0; ui_max = 1.5; ui_step = 0.05; ui_label = "Boundary Crispness"; > = 0.70;
uniform float fMobiusDamp < ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; ui_step = 0.05; ui_label = "4PI Envelope Cancellation"; > = 0.50;
uniform int iFrameCount < source = "framecount"; >;
texture2D texMobiusPrev { Width = BUFFER_WIDTH / 2; Height = BUFFER_HEIGHT / 2; Format = R8; };
sampler2D smpMobiusPrev { Texture = texMobiusPrev; AddressU = CLAMP; AddressV = CLAMP; MagFilter = LINEAR; MinFilter = LINEAR; };
float Luma(float3 c) { return dot(max(c, 0.0), float3(0.2126, 0.7152, 0.0722)); }
float ToneCompress(float l) { return l / (1.0 + l); }
float3 PS_UnifiedOptics(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target {
    float2 px = ReShade::PixelSize; float3 c = tex2D(ReShade::BackBuffer, uv).rgb; float lc = Luma(c);
    float2 pSphere = (uv * 2.0 - 1.0) * float2(1.0, px.x / max(px.y, 1e-6)); float r2 = dot(pSphere, pSphere);
    float invLambda2 = 0.25 * (1.0 + r2) * (1.0 + r2);
    float3 n = tex2D(ReShade::BackBuffer, uv + float2(0.0, -px.y)).rgb;
    float3 s = tex2D(ReShade::BackBuffer, uv + float2(0.0, px.y)).rgb;
    float3 w = tex2D(ReShade::BackBuffer, uv + float2(-px.x, 0.0)).rgb;
    float3 e = tex2D(ReShade::BackBuffer, uv + float2(px.x, 0.0)).rgb;
    float ln = Luma(n), ls = Luma(s), lw = Luma(w), le = Luma(e);
    float2 grad = float2(le - lw, ls - ln) * 0.5;
    float fMeasure = (dot(grad, grad) * invLambda2) / max(0.0002, fMeasureScale * fMeasureScale);
    float wPerelman = exp(-fMeasure);
    if (iUnifiedView == 1) {
        float negLaplacianS2 = -((ln + ls + lw + le) - 4.0 * lc) * invLambda2;
        float fDensity = (2.0 * abs(negLaplacianS2) + fMeasure) * wPerelman;
        return lerp(float3(0.06, 0.08, 0.16), float3(0.15, 0.95, 0.85), saturate(fDensity * 6.0));
    }
    // 4*PI periodic amplitude envelope gating (t - 1) tone-compressed frame difference
    float theta = frac(float(iFrameCount) * 0.0625) * 12.5663706;
    float halfDiff = 0.5 * (ToneCompress(lc) - tex2D(smpMobiusPrev, uv).r);
    if (iUnifiedView == 2) return lerp(c * 0.45, float3(0.20, 0.75, 1.0), saturate(abs(halfDiff) * 14.0));
    if (iUnifiedView == 3) return lerp(float3(1.0, 0.25, 0.45), c * 0.65, wPerelman);
    float mobiusCorrection = halfDiff * (0.4 + 0.6 * (0.5 * (1.0 - cos(0.5 * theta)))) * abs(sin(0.5 * theta)) * fMobiusDamp * wPerelman;
    float3 ringMean = 0.25 * (n + s + w + e);
    float3 ricciFlowed = lerp(c, ringMean, fRicciStep * wPerelman);
    float boundaryBand = 4.0 * wPerelman * (1.0 - wPerelman);
    return saturate(ricciFlowed + (c - ringMean) * fConformalSharpen * boundaryBand - mobiusCorrection);
}
float PS_MobiusHistory(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target { return ToneCompress(Luma(tex2D(ReShade::BackBuffer, uv).rgb)); }
technique TorusTap_Unified { pass UnifiedOptics { VertexShader = PostProcessVS; PixelShader = PS_UnifiedOptics; } pass MobiusHistory { VertexShader = PostProcessVS; PixelShader = PS_MobiusHistory; RenderTarget = texMobiusPrev; } }
