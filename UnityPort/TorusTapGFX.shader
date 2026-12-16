Shader "Hidden/TorusTapGFX"
{
    Properties
    {
        _MainTex ("Texture", 2D) = "white" {}
        _PrevTex ("History R8", 2D) = "black" {}
        _Mode ("Mode", Int) = 0
        _DiagLayer ("Diagnostic", Int) = 0
        _Profile ("Profile", Int) = 0
        _Sharpness ("Sharpness", Range(0.0, 2.0)) = 1.15
        _ConeFlex ("Cone Flex", Range(-1.0, 1.0)) = 0.25
        _CoronaEdge ("Coronagraph Edge", Range(0.05, 0.50)) = 0.16
        _ShadowLift ("Shadow Lift", Range(0.0, 0.25)) = 0.05
    }
    SubShader
    {
        Cull Off ZWrite Off ZTest Always
        Pass
        {
            CGPROGRAM
            #pragma vertex vert_img
            #pragma fragment frag
            #include "UnityCG.cginc"

            #define INV_SQRT2 0.70710678
            sampler2D _MainTex, _PrevTex;
            float4 _MainTex_TexelSize;
            int _Mode, _DiagLayer, _Profile;
            float _Sharpness, _ConeFlex, _CoronaEdge, _ShadowLift;

            float Luma(float3 c) { return dot(max(c, 0.0), float3(0.2126, 0.7152, 0.0722)); }
            float ToneCompress(float l) { return l / (1.0 + l); }

            fixed4 frag(v2f_img i) : SV_Target
            {
                float2 uv = i.uv;
                float3 c = tex2D(_MainTex, uv).rgb;
                if (_Mode == 2) return fixed4(c, 1.0);

                float2 texel = _MainTex_TexelSize.xy;
                float rEuclid = length((uv - 0.5) / texel) / max(1.0, length(0.5 / texel));
                float2 stepUv = texel * (1.0 + smoothstep(0.22, 0.78, rEuclid) * abs(_ConeFlex) * 0.28);

                float3 n = tex2D(_MainTex, uv + float2(0.0, -stepUv.y)).rgb;
                float3 s = tex2D(_MainTex, uv + float2(0.0,  stepUv.y)).rgb;
                float3 w = tex2D(_MainTex, uv + float2(-stepUv.x, 0.0)).rgb;
                float3 e = tex2D(_MainTex, uv + float2( stepUv.x, 0.0)).rgb;

                float lc = Luma(c), ln = Luma(n), ls = Luma(s), lw = Luma(w), le = Luma(e);
                float lMin = min(lc, min(min(ln, ls), min(lw, le)));
                float lMax = max(lc, max(max(ln, ls), max(lw, le)));

                float3 nw = c, ne = c, sw = c, se = c;
                if (_Profile == 0)
                {
                    float2 dStep = stepUv * INV_SQRT2;
                    nw = tex2D(_MainTex, uv + float2(-dStep.x, -dStep.y)).rgb;
                    ne = tex2D(_MainTex, uv + float2( dStep.x, -dStep.y)).rgb;
                    sw = tex2D(_MainTex, uv + float2(-dStep.x,  dStep.y)).rgb;
                    se = tex2D(_MainTex, uv + float2( dStep.x,  dStep.y)).rgb;
                    float lnw = Luma(nw), lne = Luma(ne), lsw = Luma(sw), lse = Luma(se);
                    lMin = min(lMin, min(min(lnw, lne), min(lsw, lse)));
                    lMax = max(lMax, max(max(lnw, lne), max(lsw, lse)));
                }

                float motion = abs(ToneCompress(lc) - tex2D(_PrevTex, uv).r);
                float stutterDamp = (_Mode == 0) ? (1.0 - smoothstep(0.04, 0.16, motion) * 0.65) : 1.0;

                float normContrast = (lMax - lMin) / max(lMax, 0.25);
                float coronaMask = (_Mode == 0) ? (1.0 - smoothstep(_CoronaEdge * 0.5, _CoronaEdge, normContrast)) : 1.0;

                float2 grad = float2(le - lw, ls - ln);
                float2 normal = (length(grad) > 0.001) ? (grad / length(grad)) : float2(1.0, 0.0);

                float wN = smoothstep(-0.35, 0.15, dot(float2(0.0, -1.0), normal));
                float wS = smoothstep(-0.35, 0.15, dot(float2(0.0,  1.0), normal));
                float wW = smoothstep(-0.35, 0.15, dot(float2(-1.0, 0.0), normal));
                float wE = smoothstep(-0.35, 0.15, dot(float2( 1.0, 0.0), normal));
                float3 sumCol = n * wN + s * wS + w * wW + e * wE;
                float sumW = wN + wS + wW + wE;

                if (_Profile == 0)
                {
                    float wNW = smoothstep(-0.35, 0.15, dot(float2(-INV_SQRT2, -INV_SQRT2), normal)) * 0.707;
                    float wNE = smoothstep(-0.35, 0.15, dot(float2( INV_SQRT2, -INV_SQRT2), normal)) * 0.707;
                    float wSW = smoothstep(-0.35, 0.15, dot(float2(-INV_SQRT2,  INV_SQRT2), normal)) * 0.707;
                    float wSE = smoothstep(-0.35, 0.15, dot(float2( INV_SQRT2,  INV_SQRT2), normal)) * 0.707;
                    sumCol += nw * wNW + ne * wNE + sw * wSW + se * wSE;
                    sumW += wNW + wNE + wSW + wSE;
                }

                float3 wedged = sumCol / max(sumW, 0.0001);

                if (_DiagLayer == 1) return fixed4(lerp(c * 0.45, float3(1.0, 0.82, 0.18), 1.0 - coronaMask), 1.0);
                if (_DiagLayer == 2) return fixed4(lerp(c * 0.45, float3(0.15, 0.75, 1.0), saturate(motion * 5.0)), 1.0);
                if (_DiagLayer == 3) return fixed4(lerp(c * 0.75, float3(0.25, 0.95, 0.45), smoothstep(0.92, 0.99, sin(rEuclid * 48.0)) * 0.7), 1.0);

                float lcSafe = saturate(lc);
                float shadowLift = (1.0 - lcSafe) * (1.0 - lcSafe) * _ShadowLift;
                float gain = coronaMask * stutterDamp * _Sharpness * (1.0 + 0.25 * abs(_ConeFlex));
                return fixed4(clamp(c + (c - wedged) * gain + shadowLift, lMin * 0.95, max(c, wedged) * 1.05 + shadowLift), 1.0);
            }
            ENDCG
        }
        Pass
        {
            CGPROGRAM
            #pragma vertex vert_img
            #pragma fragment fh
            #include "UnityCG.cginc"
            sampler2D _MainTex;
            float fh(v2f_img i) : SV_Target
            {
                float l = dot(max(tex2D(_MainTex, i.uv).rgb, 0.0), float3(0.2126, 0.7152, 0.0722));
                return l / (1.0 + l);
            }
            ENDCG
        }
    }
}
