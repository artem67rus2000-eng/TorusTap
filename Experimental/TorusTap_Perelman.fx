// TorusTap_Perelman.fx (v1.1) - 2D S^2 Conformal Metric (n=2 Liouville) + Perelman-Inspired Measure
#include "ReShade.fxh"
uniform int iPerelmanView < ui_type = "combo"; ui_items = "FINAL (S^2 Conformal Flow)\0P1: F-ENERGY DENSITY\0P2: MEASURE WEIGHT (e^-f)\0"; ui_label = "Perelman View Mode"; > = 0;
uniform float fRicciStep < ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; ui_step = 0.05; ui_label = "Ricci-Inspired Smoothing"; > = 0.50;
uniform float fMeasureScale < ui_type = "slider"; ui_min = 0.02; ui_max = 0.30; ui_step = 0.01; ui_label = "Measure Scale (sigma_f)"; > = 0.08;
uniform float fConformalSharpen < ui_type = "slider"; ui_min = 0.0; ui_max = 1.5; ui_step = 0.05; ui_label = "Boundary Crispness"; > = 0.70;
float Luma(float3 c) { return dot(max(c, 0.0), float3(0.2126, 0.7152, 0.0722)); }
float3 PS_Perelman2D(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target {
    float2 px = ReShade::PixelSize; float3 c = tex2D(ReShade::BackBuffer, uv).rgb; float lc = Luma(c);
    float2 pSphere = (uv * 2.0 - 1.0) * float2(1.0, px.x / max(px.y, 1e-6)); float r2 = dot(pSphere, pSphere);
    float invLambda2 = 0.25 * (1.0 + r2) * (1.0 + r2); // exact n=2 conformal factor 1/lambda^2
    float3 n = tex2D(ReShade::BackBuffer, uv + float2(0.0, -px.y)).rgb;
    float3 s = tex2D(ReShade::BackBuffer, uv + float2(0.0, px.y)).rgb;
    float3 w = tex2D(ReShade::BackBuffer, uv + float2(-px.x, 0.0)).rgb;
    float3 e = tex2D(ReShade::BackBuffer, uv + float2(px.x, 0.0)).rgb;
    float ln = Luma(n), ls = Luma(s), lw = Luma(w), le = Luma(e);
    float2 grad = float2(le - lw, ls - ln) * 0.5;
    float fMeasure = (dot(grad, grad) * invLambda2) / max(0.0002, fMeasureScale * fMeasureScale);
    float wPerelman = exp(-fMeasure);
    if (iPerelmanView == 1) {
        float negLaplacianS2 = -((ln + ls + lw + le) - 4.0 * lc) * invLambda2; // -Delta_{S^2} u surrogate
        float fDensity = (2.0 * abs(negLaplacianS2) + fMeasure) * wPerelman;
        return lerp(float3(0.06, 0.08, 0.16), float3(0.15, 0.95, 0.85), saturate(fDensity * 6.0));
    }
    if (iPerelmanView == 2) return lerp(float3(1.0, 0.25, 0.45), c * 0.65, wPerelman);
    float3 ringMean = 0.25 * (n + s + w + e);
    float3 ricciFlowed = lerp(c, ringMean, fRicciStep * wPerelman);
    float boundaryBand = 4.0 * wPerelman * (1.0 - wPerelman);
    return saturate(ricciFlowed + (c - ringMean) * fConformalSharpen * boundaryBand);
}
technique TorusTap_Perelman { pass PerelmanS2 { VertexShader = PostProcessVS; PixelShader = PS_Perelman2D; } }
