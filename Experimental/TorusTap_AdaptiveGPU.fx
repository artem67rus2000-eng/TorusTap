#include "ReShade.fxh"

uniform int iGpuProfile <
    ui_type = "combo";
    ui_items = "Lite (Radeon R7 250 / Low-End)\0Ultra (Modern GPU / High Bandwidth)\0";
    ui_label = "GPU Hardware Profile";
> = 0;

uniform float fGlobalGain <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.5; ui_step = 0.05;
    ui_label = "Fractal Integral Gain (Lambda)";
> = 0.65;

uniform float fGoldenSelfSim <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.02;
    ui_label = "Golden Self-Similarity (0.618)";
> = 0.618;

uniform float fKeelBalance <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.05;
    ui_label = "Keel Roll Stabilizer (Bottom Rims)";
> = 0.45;

uniform float fHighlightProtect <
    ui_type = "slider";
    ui_min = 0.30; ui_max = 0.90; ui_step = 0.02;
    ui_label = "Outer Rim (-) Anti-Bloom Limit";
> = 0.55;

uniform float fDepthGuard <
    ui_type = "slider";
    ui_min = 0.001; ui_max = 0.05; ui_step = 0.001;
    ui_label = "Z-Buffer Silhouette Guard";
> = 0.008;

uniform float fNoiseFloor <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 0.08; ui_step = 0.005;
    ui_label = "Dipole Eye Shutter Floor (Y-Gate)";
> = 0.032;

float GetLuma(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
float FractalKernel(float x, float tau) { float s = x / max(tau, 1e-4); return x * rsqrt(1.0 + s * s); }

float4 PS_AdaptiveGPU(float4 pos : SV_Position, float2 texcoord : TEXCOORD) : SV_Target
{
    float3 c0 = tex2D(ReShade::BackBuffer, texcoord).rgb;
    float L0 = GetLuma(c0);
    float Z0 = ReShade::GetLinearizedDepth(texcoord);

    float2 px1 = ReShade::PixelSize * max(1.0, float(BUFFER_HEIGHT) / 1050.0);
    float2 px2 = px1 * 1.61803399;

    float2 uvR = texcoord + float2( px1.x,  0.0);
    float2 uvL = texcoord + float2(-px1.x,  0.0);
    float2 uvD = texcoord + float2( 0.0,  px1.y);
    float2 uvU = texcoord + float2( 0.0, -px1.y);

    float lR = GetLuma(tex2D(ReShade::BackBuffer, uvR).rgb);
    float lL = GetLuma(tex2D(ReShade::BackBuffer, uvL).rgb);
    float lD = GetLuma(tex2D(ReShade::BackBuffer, uvD).rgb);
    float lU = GetLuma(tex2D(ReShade::BackBuffer, uvU).rgb);

    float wR = exp(-abs(Z0 - ReShade::GetLinearizedDepth(uvR)) / fDepthGuard);
    float wL = exp(-abs(Z0 - ReShade::GetLinearizedDepth(uvL)) / fDepthGuard);
    float wD = exp(-abs(Z0 - ReShade::GetLinearizedDepth(uvD)) / fDepthGuard);
    float wU = exp(-abs(Z0 - ReShade::GetLinearizedDepth(uvU)) / fDepthGuard);
    float wSum = wR + wL + wD + wU + 1e-4;
    float M1 = (lR * wR + lL * wL + lD * wD + lU * wU) / wSum;
    float silSafe = saturate(wSum * 0.25);

    // C+ Edge Bypass: ??? ?????? ?????? ????????? ??????? ??? ??????? ?????????
    float edgeSpike = saturate(abs(L0 - M1) * 4.5);
    float edgeBypass = 1.0 - 0.55 * edgeSpike;

    float m2_1 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( px2.x,  px2.y)).rgb);
    float m2_2 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(-px2.x, -px2.y)).rgb);
    float m2_3 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( px2.x, -px2.y)).rgb);
    float m2_4 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(-px2.x,  px2.y)).rgb);
    float M2 = 0.25 * (m2_1 + m2_2 + m2_3 + m2_4);

    float d0 = L0 - M1;
    float d1 = (M1 - M2) * silSafe * edgeBypass;
    float psi = fGoldenSelfSim;
    float fractalOut = 0.0;

    if (iGpuProfile == 0)
    {
        float in1 = FractalKernel(d1, 0.055);
        fractalOut = FractalKernel(d0 + psi * in1, 0.055);
    }
    else
    {
        float2 px3 = px1 * 2.61803399;
        float2 px4 = px1 * 4.23606798;
        float M3 = 0.25 * (
            GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( px3.x, 0.0)).rgb) +
            GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(-px3.x, 0.0)).rgb) +
            GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(0.0,  px3.y)).rgb) +
            GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(0.0, -px3.y)).rgb));
        float M4 = 0.25 * (
            GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( px4.x,  px4.y)).rgb) +
            GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(-px4.x, -px4.y)).rgb) +
            GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2( px4.x, -px4.y)).rgb) +
            GetLuma(tex2D(ReShade::BackBuffer, texcoord + float2(-px4.x,  px4.y)).rgb));
        float d2 = (M2 - M3) * silSafe * edgeBypass;
        float d3 = (M3 - M4) * silSafe * edgeBypass;
        float in3 = FractalKernel(d3, 0.055);
        float in2 = FractalKernel(d2 + psi * in3, 0.055);
        float in1 = FractalKernel(d1 + psi * in2, 0.055);
        fractalOut = FractalKernel(d0 + psi * in1, 0.055);
    }

    // ????????? ?????? ?????? Y (??????????? ??? ?? ?????? ????????) + ??????????? ????????
    float sigY = max(abs(d0), abs(d1));
    float shutterEye = smoothstep(fNoiseFloor, fNoiseFloor * 2.5 + 1e-4, sigY);
    fractalOut *= (shutterEye * shutterEye);

    // ??????? ????? (-) ?? ????????? + ?????? ??????? ???????????? ????? ??????????
    float maxLum = max(L0, M1);
    float outerRimNeg = 1.0 - smoothstep(fHighlightProtect, 0.88, maxLum);
    float keelRestore = 1.0 + clamp((0.5 - M1) * fKeelBalance, -0.25, 0.35);
    float delta = (fractalOut >= 0.0)
        ? (fractalOut * outerRimNeg * keelRestore)
        : (fractalOut * keelRestore * (1.0 - smoothstep(0.75, 0.95, maxLum)));

    return float4(saturate(c0 + clamp(delta * fGlobalGain, -0.10, 0.10)), 1.0);
}

technique TorusTap_AdaptiveGPU
{
    pass { VertexShader = PostProcessVS; PixelShader = PS_AdaptiveGPU; }
}
