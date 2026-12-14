// © Artem, 2026. TorusTap.fx v1.6 (ReShade Port: Euclidean Cone + Cosine Wedge Cut + Coronagraph)
#include "ReShade.fxh"

uniform int uMode <
    ui_type = "combo";
    ui_label = "TorusTap Mode";
    ui_items = "AUTO-OPTICS (Frame-Time Adaptive)\0FORCE-CONE\0BYPASS (1:1)\0";
> = 0;

uniform int uLayerView <
    ui_type = "combo";
    ui_label = "Diagnostic Layer";
    ui_items = "FINAL\0L1: CORONA (Text Protection)\0L2: MOTION\0L3: EUCLID CONE\0";
> = 0;

uniform int uNeighbors <
    ui_type = "combo";
    ui_label = "Sampling Profile";
    ui_items = "8-tap (Full Cosine Cut)\04-tap (Fast Cross)\0";
> = 0;

uniform float uSharpness <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 2.5; ui_step = 0.05;
    ui_label = "Motion-Adaptive Sharpness";
> = 1.15;

uniform float uCoronaMin <
    ui_type = "slider";
    ui_min = 0.05; ui_max = 0.80; ui_step = 0.01;
    ui_label = "Coronagraph Edge Start";
> = 0.28;

uniform float uCoronaMax <
    ui_type = "slider";
    ui_min = 0.10; ui_max = 1.00; ui_step = 0.01;
    ui_label = "Coronagraph Edge Full";
> = 0.55;

uniform float uShadowLift <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 0.20; ui_step = 0.01;
    ui_label = "Dark Detail Lift";
> = 0.05;

uniform float FrameTime < source = "frametime"; >;
uniform float Timer < source = "timer"; >;

texture texTorusPrev { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = RGBA8; };
sampler samTorusPrev { Texture = texTorusPrev; };

float luma(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }

float euclideanDist(float2 deltaUV, float2 texelSz) {
    float2 px = deltaUV / texelSz;
    return sqrt(px.x * px.x + px.y * px.y);
}

float4 PS_TorusTap(float4 vpos : SV_Position, float2 uv : TexCoord) : SV_Target {
    float2 texelSize = ReShade::PixelSize;

    // Фазовый отклик на просадку кадра (stutter damping через frametime)
    float excess = max(0.0, (FrameTime - 16.67) / 16.67);
    float stutterDamp = 1.0 - smoothstep(0.15, 0.85, excess);
    float activeWeight = (uMode == 0) ? stutterDamp : ((uMode == 1) ? 1.0 : 0.0);

    float flexPhase = (Timer * 0.001) * (2.5 + 4.0 * min(excess, 1.5));
    float coneFlex = sin(flexPhase) * activeWeight;
    float coronagraph = (uMode == 2) ? 0.0 : lerp(0.35, 1.10, activeWeight);

    // 1. Евклидова гипотенуза от оптического центра C(0.5, 0.5)
    float2 deltaC = uv - float2(0.5, 0.5);
    float maxHyp = euclideanDist(float2(0.5, 0.5), texelSize);
    float rEuclid = euclideanDist(deltaC, texelSize) / max(1.0, maxHyp);

    // 2. Динамическая аккомодация конуса
    float coneAperture = smoothstep(0.22, 0.78, rEuclid);
    float flexCurvature = 1.0 + coneAperture * abs(coneFlex) * 0.28;
    float2 stepUv = texelSize * flexCurvature;

    float3 c = tex2D(ReShade::BackBuffer, uv).rgb;
    float3 n = tex2D(ReShade::BackBuffer, uv + float2( 0.0,     -stepUv.y)).rgb;
    float3 s = tex2D(ReShade::BackBuffer, uv + float2( 0.0,      stepUv.y)).rgb;
    float3 w = tex2D(ReShade::BackBuffer, uv + float2(-stepUv.x,  0.0)).rgb;
    float3 e = tex2D(ReShade::BackBuffer, uv + float2( stepUv.x,  0.0)).rgb;

    float lc = luma(c);
    float ln = luma(n), ls = luma(s), lw = luma(w), le = luma(e);

    float lMin = min(lc, min(min(ln, ls), min(lw, le)));
    float lMax = max(lc, max(max(ln, ls), max(lw, le)));

    float3 nw = c, ne = c, sw = c, se = c;
    float lnw = lc, lne = lc, lsw = lc, lse = lc;
    if (uNeighbors == 0) {
        nw = tex2D(ReShade::BackBuffer, uv + float2(-stepUv.x, -stepUv.y)).rgb;
        ne = tex2D(ReShade::BackBuffer, uv + float2( stepUv.x, -stepUv.y)).rgb;
        sw = tex2D(ReShade::BackBuffer, uv + float2(-stepUv.x,  stepUv.y)).rgb;
        se = tex2D(ReShade::BackBuffer, uv + float2( stepUv.x,  stepUv.y)).rgb;
        lnw = luma(nw); lne = luma(ne); lsw = luma(sw); lse = luma(se);
        lMin = min(lMin, min(min(lnw, lne), min(lsw, lse)));
        lMax = max(lMax, max(max(lnw, lne), max(lsw, lse)));
    }

    // 3. Коронограф (защита HUD/текста от ореолов)
    float coronagraphMask = 1.0 - smoothstep(uCoronaMin, max(uCoronaMin + 0.01, uCoronaMax), lMax - lMin);

    if (uLayerView == 1) {
        float3 corCol = c * 0.45 + float3(1.0, 0.80, 0.15) * (1.0 - coronagraphMask) * 0.85;
        return float4(saturate(corCol), 1.0);
    }

    float3 p0 = tex2D(samTorusPrev, uv).rgb;
    float motion = smoothstep(0.015, 0.08, length(c - p0));

    if (uLayerView == 2) {
        float3 motCol = c * 0.35 + float3(0.10, 0.95, 0.55) * motion * 0.90;
        return float4(saturate(motCol), 1.0);
    }

    if (uMode == 2 && uLayerView == 0) {
        return float4(c, 1.0);
    }

    // 4. Косой срез cos(theta) по нормали контура
    float gx = (uNeighbors == 0) ? ((lne + 2.0 * le + lse) - (lnw + 2.0 * lw + lsw)) : (le - lw);
    float gy = (uNeighbors == 0) ? ((lsw + 2.0 * ls + lse) - (lnw + 2.0 * ln + lne)) : (ls - ln);
    float hypG = sqrt(gx * gx + gy * gy);
    float2 cutNormal = (hypG > 0.001) ? (float2(gx, gy) / hypG) : float2(1.0, 0.0);

    float wN = smoothstep(-0.35, 0.15, dot(float2( 0.0, -1.0), cutNormal));
    float wS = smoothstep(-0.35, 0.15, dot(float2( 0.0,  1.0), cutNormal));
    float wW = smoothstep(-0.35, 0.15, dot(float2(-1.0,  0.0), cutNormal));
    float wE = smoothstep(-0.35, 0.15, dot(float2( 1.0,  0.0), cutNormal));

    float3 wedgedAvg;
    if (uNeighbors == 0) {
        const float invSqrt2 = 0.70710678;
        float wNW = smoothstep(-0.35, 0.15, dot(float2(-invSqrt2, -invSqrt2), cutNormal)) * invSqrt2;
        float wNE = smoothstep(-0.35, 0.15, dot(float2( invSqrt2, -invSqrt2), cutNormal)) * invSqrt2;
        float wSW = smoothstep(-0.35, 0.15, dot(float2(-invSqrt2,  invSqrt2), cutNormal)) * invSqrt2;
        float wSE = smoothstep(-0.35, 0.15, dot(float2( invSqrt2,  invSqrt2), cutNormal)) * invSqrt2;
        float wSum = wN + wS + wW + wE + wNW + wNE + wSW + wSE + 0.0001;
        wedgedAvg = (n * wN + s * wS + w * wW + e * wE + nw * wNW + ne * wNE + sw * wSW + se * wSE) / wSum;
    } else {
        float wSum = wN + wS + wW + wE + 0.0001;
        wedgedAvg = (n * wN + s * wS + w * wW + e * wE) / wSum;
    }

    float flexGain = 1.0 + 0.25 * abs(coneFlex);
    float shadowLift = (1.0 - lc) * (1.0 - lc) * uShadowLift * coronagraph;
    float gain = coronagraph * coronagraphMask * (uSharpness * motion) * flexGain;

    float3 detailRGB = clamp(c + (c - wedgedAvg) * gain + shadowLift,
                             float3(lMin, lMin, lMin) * 0.95,
                             max(c, wedgedAvg) * 1.05 + shadowLift);

    if (uLayerView == 3) {
        float ring = smoothstep(0.015, 0.0, abs(rEuclid - (0.35 + 0.12 * coneFlex)));
        float3 euclidCol = detailRGB * 0.60
                         + float3(0.15, 0.70, 1.0) * coneAperture * 0.30
                         + float3(1.0, 0.85, 0.20) * ring * 0.75;
        return float4(saturate(euclidCol), 1.0);
    }

    return float4(detailRGB, 1.0);
}

float4 PS_SavePrev(float4 vpos : SV_Position, float2 uv : TexCoord) : SV_Target {
    return tex2D(ReShade::BackBuffer, uv);
}

technique TorusTap_GFX {
    pass MainOptics {
        VertexShader = PostProcessVS;
        PixelShader  = PS_TorusTap;
    }
    pass StoreHistory {
        VertexShader = PostProcessVS;
        PixelShader  = PS_SavePrev;
        RenderTarget = texTorusPrev;
    }
}
