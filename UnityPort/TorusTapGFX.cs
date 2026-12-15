using UnityEngine;

[ExecuteInEditMode]
[RequireComponent(typeof(Camera))]
[AddComponentMenu("Rendering/TorusTap-GFX Post-Process")]
public class TorusTapGFX : MonoBehaviour
{
    public enum OpticsMode { AutoOptics = 0, ForceCone = 1, Bypass = 2 }
    public enum DiagnosticLayer { Final = 0, L1_Corona = 1, L2_Motion = 2, L3_Euclid = 3 }
    public enum SamplingProfile { Tap8_FullCosine = 0, Tap4_FastCross = 1 }

    public Shader torusTapShader;
    public OpticsMode mode = OpticsMode.AutoOptics;
    public DiagnosticLayer diagnosticLayer = DiagnosticLayer.Final;
    public SamplingProfile samplingProfile = SamplingProfile.Tap8_FullCosine;

    [Range(0.0f, 2.0f)] public float sharpness = 1.15f;
    [Range(-1.0f, 1.0f)] public float coneFlex = 0.25f;
    [Range(0.05f, 0.50f)] public float coronaEdge = 0.16f;
    [Range(0.0f, 0.25f)] public float shadowLift = 0.05f;

    private Material _mat;
    private RenderTexture _historyTex;

    private void OnEnable()
    {
        if (torusTapShader == null)
            torusTapShader = Shader.Find("Hidden/TorusTapGFX");
        if (torusTapShader != null && _mat == null)
            _mat = new Material(torusTapShader) { hideFlags = HideFlags.HideAndDontSave };
    }

    private void OnDisable()
    {
        if (_mat != null) { DestroyImmediate(_mat); _mat = null; }
        if (_historyTex != null) { _historyTex.Release(); DestroyImmediate(_historyTex); _historyTex = null; }
    }

    private void OnRenderImage(RenderTexture src, RenderTexture dst)
    {
        if (_mat == null) { Graphics.Blit(src, dst); return; }

        int w = Mathf.Max(1, src.width / 2);
        int h = Mathf.Max(1, src.height / 2);
        if (_historyTex == null || _historyTex.width != w || _historyTex.height != h)
        {
            if (_historyTex != null) { _historyTex.Release(); DestroyImmediate(_historyTex); }
            _historyTex = new RenderTexture(w, h, 0, RenderTextureFormat.R8)
            {
                filterMode = FilterMode.Bilinear,
                wrapMode = TextureWrapMode.Clamp,
                hideFlags = HideFlags.HideAndDontSave
            };
            _historyTex.Create();
        }

        _mat.SetInt("_Mode", (int)mode);
        _mat.SetInt("_DiagLayer", (int)diagnosticLayer);
        _mat.SetInt("_Profile", (int)samplingProfile);
        _mat.SetFloat("_Sharpness", sharpness);
        _mat.SetFloat("_ConeFlex", coneFlex);
        _mat.SetFloat("_CoronaEdge", coronaEdge);
        _mat.SetFloat("_ShadowLift", shadowLift);
        _mat.SetTexture("_PrevTex", _historyTex);

        Graphics.Blit(src, dst, _mat, 0);
        Graphics.Blit(src, _historyTex, _mat, 1);
    }
}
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

            float Luma(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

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

                float motion = abs(lc - tex2D(_PrevTex, uv).r);
                float stutterDamp = (_Mode == 0) ? (1.0 - smoothstep(0.06, 0.24, motion) * 0.65) : 1.0;
                float coronaMask = (_Mode == 0) ? (1.0 - smoothstep(_CoronaEdge * 0.5, _CoronaEdge, lMax - lMin)) : 1.0;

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
                if (_DiagLayer == 2) return fixed4(lerp(c * 0.45, float3(0.15, 0.75, 1.0), saturate(motion * 4.0)), 1.0);
                if (_DiagLayer == 3) return fixed4(lerp(c * 0.75, float3(0.25, 0.95, 0.45), smoothstep(0.92, 0.99, sin(rEuclid * 48.0)) * 0.7), 1.0);

                float shadowLift = (1.0 - lc) * (1.0 - lc) * _ShadowLift;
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
            float fh(v2f_img i) : SV_Target { return dot(tex2D(_MainTex, i.uv).rgb, float3(0.2126, 0.7152, 0.0722)); }
            ENDCG
        }
    }
}
