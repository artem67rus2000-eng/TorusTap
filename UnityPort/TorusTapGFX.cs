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

    private RenderTextureFormat GetBestHistoryFormat()
    {
        if (SystemInfo.SupportsRenderTextureFormat(RenderTextureFormat.R8))
            return RenderTextureFormat.R8;
        if (SystemInfo.SupportsRenderTextureFormat(RenderTextureFormat.RHalf))
            return RenderTextureFormat.RHalf;
        return RenderTextureFormat.ARGB32;
    }

    private void OnRenderImage(RenderTexture src, RenderTexture dst)
    {
        if (_mat == null) { Graphics.Blit(src, dst); return; }

        int w = Mathf.Max(1, src.width / 2);
        int h = Mathf.Max(1, src.height / 2);
        if (_historyTex == null || _historyTex.width != w || _historyTex.height != h)
        {
            if (_historyTex != null) { _historyTex.Release(); DestroyImmediate(_historyTex); }
            _historyTex = new RenderTexture(w, h, 0, GetBestHistoryFormat())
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
