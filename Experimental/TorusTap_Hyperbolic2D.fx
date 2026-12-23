// TorusTap_Hyperbolic2D.fx: 2D Hyperbolic Projection with Gradient Rotation
// Formula: z = (x * tau) / (pi * alpha * sqrt(tau^2 + x^2 + (eps * delta_theta)^2))
#include "ReShade.fxh"

uniform float fDetailStrength <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.5; ui_step = 0.05;
    ui_label = "2D Hyperbolic Strength";
> = 0.70;

uniform float fHyperTau <
    ui_type = "slider";
    ui_min = 0.04; ui_max = 0.30; ui_step = 0.01;
    ui_label = "Euclidean Scale Threshold (Tau)";
> = 0.07;

uniform float fNoiseFloor <
    ui_type = "slider";
    ui_min = 0.005; ui_max = 0.08; ui_step = 0.002;
    ui_label = "Dipole Eye Shutter Floor (Y-Gate)";
> = 0.038;

uniform float fHighlightProtect <
    ui_type = "slider";
    ui_min = 0.30; ui_max = 0.85; ui_step = 0.02;
    ui_label = "Outer Rim (-) Anti-Bloom Limit";
> = 0.55;

uniform float fKeelBalance <
    ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.05;
    ui_label = "Symmetric Keel Bridge (P / P^-1)";
> = 0.45;

uniform float fDepthGuard <
    ui_type = "slider";
    ui_min = 0.001; ui_max = 0.05; ui_step = 0.001;
    ui_label = "Z-Buffer Silhouette Guard";
> = 0.008;

float GetLuma(float3 c)
{
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

float4 PS_TorusTapHyperbolic2D(float4 vpos : SV_Position, float2 texcoord : TexCoord) : SV_Target
{
    float4 centerCol = tex2D(ReShade::BackBuffer, texcoord);
    float L0 = GetLuma(centerCol.rgb);
    float Z0 = ReShade::GetLinearizedDepth(texcoord);

    float resScale = max(1.0, BUFFER_HEIGHT / 1050.0);
    float2 px1 = ReShade::PixelSize * resScale;

    // 1. ?????????? ????? ? Z-??????? ????????
    float2 uvR = texcoord + float2( px1.x, 0.0);
    float2 uvL = texcoord + float2(-px1.x, 0.0);
    float2 uvD = texcoord + float2(0.0,  px1.y);
    float2 uvU = texcoord + float2(0.0, -px1.y);

    float lR = GetLuma(tex2D(ReShade::BackBuffer, uvR).rgb);
    float lL = GetLuma(tex2D(ReShade::BackBuffer, uvL).rgb);
    float lD = GetLuma(tex2D(ReShade::BackBuffer, uvD).rgb);
    float lU = GetLuma(tex2D(ReShade::BackBuffer, uvU).rgb);

    float invGuard = rcp(max(fDepthGuard, 1e-4));
    float wR = rcp(1.0 + abs(Z0 - ReShade::GetLinearizedDepth(uvR)) * invGuard);
    float wL = rcp(1.0 + abs(Z0 - ReShade::GetLinearizedDepth(uvL)) * invGuard);
    float wD = rcp(1.0 + abs(Z0 - ReShade::GetLinearizedDepth(uvD)) * invGuard);
    float wU = rcp(1.0 + abs(Z0 - ReShade::GetLinearizedDepth(uvU)) * invGuard);
    float wSum1 = max(wR + wL + wD + wU, 1e-4);
    float M1 = (lR * wR + lL * wL + lD * wD + lU * wU) / wSum1;

    // 2. ??????? ??????? ??????? ?? ????????? (sincos) + ??????? ?????? 1.618
    float gx = lR - lL;
    float gy = lD - lU;
    float delta2 = saturate((gx * gx + gy * gy) * 18.0);
    float ang2 = delta2 * 0.785398;
    float sa, ca;
    sincos(ang2, sa, ca);

    float2 px2 = px1 * 1.618034;
    float2 rx2 = float2(px2.x * ca - px2.y * sa, px2.x * sa + px2.y * ca);
    float2 rx2_perp = float2(rx2.y, -rx2.x);

    float m2_1 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + rx2).rgb);
    float m2_2 = GetLuma(tex2D(ReShade::BackBuffer, texcoord - rx2).rgb);
    float m2_3 = GetLuma(tex2D(ReShade::BackBuffer, texcoord + rx2_perp).rgb);
    float m2_4 = GetLuma(tex2D(ReShade::BackBuffer, texcoord - rx2_perp).rgb);
    float M2 = 0.25 * (m2_1 + m2_2 + m2_3 + m2_4);

    // ?????????? ???????? ?? ??????? ?????? (Delta_theta) ? ??????? ?????? eps
    float gRotX = m2_1 - m2_2;
    float gRotY = m2_3 - m2_4;
    float deltaTheta = sqrt(gRotX * gRotX + gRotY * gRotY + 1e-6);
    float eps = 1.0 - rsqrt(1.0 + delta2);

    // 3. ??????????????? ?????????? x ? ?????? ???? Y-Gate (?? 2D-?????????)
    float d0 = L0 - M1;
    float d1 = M1 - M2;
    float xRaw = d0 + 0.618034 * d1;
    float shutterEye = smoothstep(fNoiseFloor, fNoiseFloor * 2.5 + 1e-4, max(abs(d0), abs(d1)));
    float x = xRaw * (shutterEye * shutterEye);

    // 4. 2D-??????????????? ????????: z = (x * tau) / (pi * alpha * sqrt(tau^2 + x^2 + (eps * deltaTheta)^2))
    // ??? pi * alpha = 3.14159265 * 0.618034 = 1.941611 (1 / (pi * alpha) = 0.515036)
    float tau = max(fHyperTau, 1e-4);
    float epsDelta = eps * deltaTheta * 2.5;
    float hyperOut = (x * tau * 1.45) * rsqrt(tau * tau + x * x + epsDelta * epsDelta);

    // 5. ????????? ???? P / P^-1 ?? ??????????? smoothstep
    float maxLum = max(L0, max(max(lR, lL), max(lD, lU)));
    float minLum = min(L0, min(min(lR, lL), min(lD, lU)));
    float pDirect = saturate(maxLum - minLum);
    float pInverse = saturate((1.0 - minLum) * maxLum);
    float outerRimNeg = 1.0 - smoothstep(fHighlightProtect, 0.88, maxLum);
    float keelBridge = 1.0 + clamp((pInverse - pDirect * 0.5) * fKeelBalance, -0.25, 0.35);
    float shadowGuard = smoothstep(0.03, 0.18, minLum);

    float delta = (hyperOut >= 0.0)
        ? (hyperOut * outerRimNeg * keelBridge)
        : (hyperOut * keelBridge * shadowGuard * (1.0 - smoothstep(0.75, 0.95, maxLum)));

    float3 outCol = saturate(centerCol.rgb + clamp(fDetailStrength * delta, -0.10, 0.10));
    return float4(outCol, centerCol.a);
}

technique TorusTap_Hyperbolic2D
{
    pass
    {
        VertexShader = PostProcessVS;
        PixelShader = PS_TorusTapHyperbolic2D;
    }
}

