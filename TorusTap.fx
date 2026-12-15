// TorusTap.fx (v1.7) - ReShade Port for TorusTap-GFX
// Optimized R8 Half-Resolution Temporal History for Legacy GDDR3 GPUs

#include "ReShade.fxh"

#define INV_SQRT2 0.70710678

uniform int iMode <
    ui_type = "combo";
    ui_items = "AUTO-OPTICS (Coronagraph + Stutter-Adaptive)\0FORCE-CONE (Max Edge Sharpness)\0BYPASS (1:1 Original)\0";
    ui_label = "TorusTap Mode";
    ui_tooltip = "Switches between adaptive optics, maximum sharpness, and 1:1 bypass.";
> = 0;

uniform int iDiagLayer <
    ui_type = "combo";
    ui_items = "FINAL (Optics Output)\0L1: CORONA (Text Protection Mask)\0L2: MOTION (Temporal Stutter Field)\0L3: EUCLID (Radial Cone Grid)\0";
    ui_label = "Diagnostic Layer";
    ui_tooltip = "Visualizes internal masks for debugging and verification.";
> = 0;

uniform float fSharpness <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 2.0; ui_step = 0.05;
    ui_label = "Motion-Adaptive Sharpness";
    ui_tooltip = "Base directional edge sharpening strength.";
> = 1.15;

uniform float fConeFlex <
    ui_type = "slider";
    ui_min = -1.0; ui_max = 1.0; ui_step = 0.05;
    ui_label = "Euclidean Cone Flex";
    ui_tooltip = "Radial sampling dilation from screen center.";
> = 0.25;

uniform float fCoronaEdge <
    ui_type = "slider";
    ui_min = 0.05; ui_max = 0.50; ui_step = 0.01;
    ui_label = "Coronagraph Edge Threshold";
    ui_tooltip = "Protects high-contrast UI text and bright rays from halos.";
> = 0.16;

uniform float fShadowLift <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 0.25; ui_step = 0.01;
    ui_label = "Shadow Contrast Lift";
    ui_tooltip = "Subtle dark-tone micro-contrast without clipping highlights.";
> = 0.05;

uniform int iProfile <
    ui_type = "combo";
    ui_items = "8-tap (Full Cosine Cut)\04-tap (Fast Cross)\0";
    ui_label = "Sampling Profile";
    ui_tooltip = "8-tap includes diagonal cosine-weighted neighbors; 4-tap is fastest.";
> = 0;

texture2D texTorusPrev
{
    Width = BUFFER_WIDTH / 2;
    Height = BUFFER_HEIGHT / 2;
    Format = R8;
};

sampler2D smpTorusPrev
{
    Texture = texTorusPrev;
    AddressU = CLAMP;
    AddressV = CLAMP;
    MagFilter = LINEAR;
    MinFilter = LINEAR;
};

float Luma(float3 c)
{
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

float3 PS_TorusTap(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float3 c = tex2D(ReShade::BackBuffer, uv).rgb;
    if (iMode == 2)
        return c;

    float2 texel = ReShade::PixelSize;
    float2 deltaC = uv - 0.5;
    float rEuclid = length(deltaC / texel) / max(1.0, length(0.5 / texel));
    float flex = 1.0 + smoothstep(0.22, 0.78, rEuclid) * abs(fConeFlex) * 0.28;
    float2 stepUv = texel * flex;

    float3 n = tex2D(ReShade::BackBuffer, uv + float2(0.0, -stepUv.y)).rgb;
    float3 s = tex2D(ReShade::BackBuffer, uv + float2(0.0,  stepUv.y)).rgb;
    float3 w = tex2D(ReShade::BackBuffer, uv + float2(-stepUv.x, 0.0)).rgb;
    float3 e = tex2D(ReShade::BackBuffer, uv + float2( stepUv.x, 0.0)).rgb;

    float lc = Luma(c);
    float ln = Luma(n);
    float ls = Luma(s);
    float lw = Luma(w);
    float le = Luma(e);

    float lMin = min(lc, min(min(ln, ls), min(lw, le)));
    float lMax = max(lc, max(max(ln, ls), max(lw, le)));

    float3 nw = c, ne = c, sw = c, se = c;
    if (iProfile == 0)
    {
        float2 dStep = stepUv * INV_SQRT2;
        nw = tex2D(ReShade::BackBuffer, uv + float2(-dStep.x, -dStep.y)).rgb;
        ne = tex2D(ReShade::BackBuffer, uv + float2( dStep.x, -dStep.y)).rgb;
        sw = tex2D(ReShade::BackBuffer, uv + float2(-dStep.x,  dStep.y)).rgb;
        se = tex2D(ReShade::BackBuffer, uv + float2( dStep.x,  dStep.y)).rgb;

        float lnw = Luma(nw), lne = Luma(ne), lsw = Luma(sw), lse = Luma(se);
        lMin = min(lMin, min(min(lnw, lne), min(lsw, lse)));
        lMax = max(lMax, max(max(lnw, lne), max(lsw, lse)));
    }

    float prevLuma = tex2D(smpTorusPrev, uv).r;
    float motion = abs(lc - prevLuma);
    float stutterDamp = (iMode == 0) ? (1.0 - smoothstep(0.06, 0.24, motion) * 0.65) : 1.0;

    float edgeSpan = lMax - lMin;
    float coronaMask = (iMode == 0) ? (1.0 - smoothstep(fCoronaEdge * 0.5, fCoronaEdge, edgeSpan)) : 1.0;

    float2 grad = float2(le - lw, ls - ln);
    float hyp = length(grad);
    float2 normal = (hyp > 0.001) ? (grad / hyp) : float2(1.0, 0.0);

    float wN = smoothstep(-0.35, 0.15, dot(float2(0.0, -1.0), normal));
    float wS = smoothstep(-0.35, 0.15, dot(float2(0.0,  1.0), normal));
    float wW = smoothstep(-0.35, 0.15, dot(float2(-1.0, 0.0), normal));
    float wE = smoothstep(-0.35, 0.15, dot(float2( 1.0, 0.0), normal));

    float3 sumCol = n * wN + s * wS + w * wW + e * wE;
    float sumW = wN + wS + wW + wE;

    if (iProfile == 0)
    {
        float wNW = smoothstep(-0.35, 0.15, dot(float2(-INV_SQRT2, -INV_SQRT2), normal)) * 0.707;
        float wNE = smoothstep(-0.35, 0.15, dot(float2( INV_SQRT2, -INV_SQRT2), normal)) * 0.707;
        float wSW = smoothstep(-0.35, 0.15, dot(float2(-INV_SQRT2,  INV_SQRT2), normal)) * 0.707;
        float wSE = smoothstep(-0.35, 0.15, dot(float2( INV_SQRT2,  INV_SQRT2), normal)) * 0.707;

        sumCol += nw * wNW + ne * wNE + sw * wSW + se * wSE;
        sumW += wNW + wNE + wSW + wSE;
    }

    float3 wedged = sumCol / max(sumW, 0.0001);

    if (iDiagLayer == 1)
    {
        float maskInv = 1.0 - coronaMask;
        return lerp(c * 0.45, float3(1.0, 0.82, 0.18), maskInv);
    }
    if (iDiagLayer == 2)
    {
        return lerp(c * 0.45, float3(0.15, 0.75, 1.0), saturate(motion * 4.0));
    }
    if (iDiagLayer == 3)
    {
        float rings = smoothstep(0.92, 0.99, sin(rEuclid * 48.0));
        return lerp(c * 0.75, float3(0.25, 0.95, 0.45), rings * 0.7);
    }

    float shadowLift = (1.0 - lc) * (1.0 - lc) * fShadowLift;
    float gain = coronaMask * stutterDamp * fSharpness * (1.0 + 0.25 * abs(fConeFlex));
    float3 outCol = c + (c - wedged) * gain + shadowLift;

    return clamp(outCol, lMin * 0.95, max(c, wedged) * 1.05 + shadowLift);
}

float PS_StoreHistory(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    return Luma(tex2D(ReShade::BackBuffer, uv).rgb);
}

technique TorusTap_GFX
{
    pass MainOptics
    {
        VertexShader = PostProcessVS;
        PixelShader = PS_TorusTap;
    }
    pass StoreHistory
    {
        VertexShader = PostProcessVS;
        PixelShader = PS_StoreHistory;
        RenderTarget = texTorusPrev;
    }
}


