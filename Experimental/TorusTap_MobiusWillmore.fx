#include "ReShade.fxh"

uniform float fContrast <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 2.0; ui_step = 0.05;
    ui_label = "Mobius Edge Contrast";
> = 0.75;

uniform float fWillmoreDamp <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 10.0; ui_step = 0.25;
    ui_label = "Willmore H2 Noise Damping";
> = 3.5;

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

float GetLuma(float3 c)
{
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

float4 PS_MobiusWillmore(float4 pos : SV_Position, float2 texcoord : TEXCOORD) : SV_Target
{
    float3 col0 = tex2D(ReShade::BackBuffer, texcoord).rgb;
    float l0 = GetLuma(col0);

    float scale = max(1.0, float(BUFFER_HEIGHT) / 1050.0);
    float2 px = ReShade::PixelSize * scale;
    float parity = (frac((floor(pos.x) + floor(pos.y)) * 0.5) > 0.25) ? -1.0 : 1.0;

    float2 dirA = float2(px.x, px.y * parity);
    float l1 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + dirA).rgb);
    float l2 = GetLuma(tex2D(ReShade::BackBuffer, texcoord - dirA).rgb);

    float H = 0.5 * (l1 + l2) - l0;
    float willmoreEnergy = H * H;
    float smoothGate = 1.0 / (1.0 + fWillmoreDamp * willmoreEnergy * 64.0);

    float maxNeighbour = max(l0, max(l1, l2));
    float uiMask = 1.0 - smoothstep(fUiGuardLow, fUiGuardHigh, maxNeighbour);

    float delta = -H * fContrast * smoothGate * uiMask;
    return float4(saturate(col0 + delta), 1.0);
}

technique TorusTap_MobiusWillmore
{
    pass
    {
        VertexShader = PostProcessVS;
        PixelShader  = PS_MobiusWillmore;
    }
}