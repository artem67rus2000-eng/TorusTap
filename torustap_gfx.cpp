// © Artem, 2026. TorusTap-GFX v1.6 (Disjoint GPU Profiler + INI Config + Euclidean Cosine-Cut Optics)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cmath>
#include <algorithm>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

struct AppConfig {
    int   defaultMode    = 1;     // 0=AUTO-OPTICS, 1=FORCE-CONE, 2=1:1-BYPASS
    int   neighbors      = 8;     // 8=Full Cosine Cut, 4=Fast Cross
    int   showHud        = 1;     // 1=Show top-left status bar, 0=Hide
    float sharpness      = 1.15f; // Motion-adaptive sharpness gain
    float coronaMin      = 0.28f; // Coronagraph edge protection start
    float coronaMax      = 0.55f; // Coronagraph edge protection full
    float shadowLift     = 0.05f; // Subtle dark detail lift
};

void LoadOrCreateIni(AppConfig& cfg) {
    const char* path = ".\\torustap_gfx.ini";
    FILE* f = std::fopen(path, "r");
    if (!f) {
        f = std::fopen(path, "w");
        if (f) {
            std::fprintf(f, "[TorusTapGFX]\n");
            std::fprintf(f, "default_mode=1\n");
            std::fprintf(f, "neighbors=8\n");
            std::fprintf(f, "show_hud=1\n");
            std::fprintf(f, "sharpness=1.15\n");
            std::fprintf(f, "corona_min=0.28\n");
            std::fprintf(f, "corona_max=0.55\n");
            std::fprintf(f, "shadow_lift=0.05\n");
            std::fclose(f);
        }
        return;
    }
    std::fclose(f);
    cfg.defaultMode = GetPrivateProfileIntA("TorusTapGFX", "default_mode", 1, path);
    cfg.neighbors   = (GetPrivateProfileIntA("TorusTapGFX", "neighbors", 8, path) == 4) ? 4 : 8;
    cfg.showHud     = GetPrivateProfileIntA("TorusTapGFX", "show_hud", 1, path);
    char buf[64];
    GetPrivateProfileStringA("TorusTapGFX", "sharpness", "1.15", buf, sizeof(buf), path);
    cfg.sharpness = (float)std::atof(buf);
    GetPrivateProfileStringA("TorusTapGFX", "corona_min", "0.28", buf, sizeof(buf), path);
    cfg.coronaMin = (float)std::atof(buf);
    GetPrivateProfileStringA("TorusTapGFX", "corona_max", "0.55", buf, sizeof(buf), path);
    cfg.coronaMax = (float)std::atof(buf);
    GetPrivateProfileStringA("TorusTapGFX", "shadow_lift", "0.05", buf, sizeof(buf), path);
    cfg.shadowLift = (float)std::atof(buf);
}

struct Barrier {
    enum Phase { FREE = 0, CHARGE = 1, BREAK = 2, DISCHARGE = 3 };
    Phase phase = FREE;
    float sigma_min = 0.08f;
    float q_crit    = 0.80f;
    float tau       = 6.0f;
    float q         = 0.0f;
    float t_accum   = 0.0f;

    void step(float excess, float dt) {
        if (phase == FREE) {
            if (excess > sigma_min) { phase = CHARGE; t_accum = 0.0f; }
        } else if (phase == CHARGE) {
            if (excess > sigma_min) {
                float r = excess - sigma_min;
                q += r * dt;
                t_accum += dt;
                if (q >= q_crit) phase = BREAK;
            } else {
                q *= std::exp(-dt / tau);
                if (q < 0.01f) { q = 0.0f; phase = FREE; }
            }
        } else if (phase == BREAK) {
            phase = DISCHARGE;
        } else if (phase == DISCHARGE) {
            float dis_rate = (t_accum > 0.05f) ? (q_crit / t_accum) : 0.4f;
            q -= dis_rate * dt;
            if (q <= 0.0f) { q = 0.0f; phase = FREE; }
        }
    }
};

struct Commutator {
    int tap = 0;
    int turn = 0;
    int desired_tap = 0;
    bool pending = false;
    float t = 3.1415926f;

    void update(Barrier& b, float excess, float diff, float dt) {
        if (b.phase == Barrier::BREAK && tap == 0) { desired_tap = 1; pending = true; }
        if (b.phase == Barrier::FREE && excess <= b.sigma_min && tap == 1 && !pending) { desired_tap = 0; pending = true; }
        if (pending && std::fabs(diff) < b.sigma_min) {
            if (tap != desired_tap) {
                tap = desired_tap;
                if (tap == 0) ++turn;
                t = 0.0f;
            }
            pending = false;
        }
        if (t < 3.1415926f) t = std::min(3.1415926f, t + dt * 5.0f);
    }

    float blend_weight() const { return 0.5f - 0.5f * std::cos(t); }
};

const char* g_hlsl = R"(
Texture2D texCurr : register(t0);
Texture2D texPrev : register(t1);
SamplerState samLinear : register(s0);

cbuffer FrameCB : register(b0) {
    float2 texelSize;
    float  coneFlex;
    float  coronagraph;
    int    modeId;
    int    layerView;
    int    numNeighbors;
    int    showHud;
    float  sharpness;
    float  coronaMin;
    float  coronaMax;
    float  shadowLiftK;
};

struct VSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    float2 grid = float2((id << 1) & 2, id & 2);
    o.pos = float4(grid * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
    o.uv  = grid;
    return o;
}

float luma(float3 c) { return dot(c, float3(0.299f, 0.587f, 0.114f)); }

float euclideanDist(float2 deltaUV, float2 texelSz) {
    float2 px = deltaUV / texelSz;
    return sqrt(px.x * px.x + px.y * px.y);
}

float4 PSMain(VSOut inp) : SV_TARGET {
    if (showHud != 0 && inp.pos.x < 120.0f && inp.pos.y < 6.0f) {
        if (modeId == 0) return float4(0.15f, 0.65f, 1.0f, 1.0f);
        if (modeId == 1) return float4(0.10f, 0.95f, 0.50f, 1.0f);
        return float4(0.55f, 0.55f, 0.55f, 1.0f);
    }

    float2 deltaC = inp.uv - float2(0.5f, 0.5f);
    float maxHyp = euclideanDist(float2(0.5f, 0.5f), texelSize);
    float rEuclid = euclideanDist(deltaC, texelSize) / max(1.0f, maxHyp);

    float coneAperture = smoothstep(0.22f, 0.78f, rEuclid);
    float flexCurvature = 1.0f + coneAperture * abs(coneFlex) * 0.28f;
    float2 stepUv = texelSize * flexCurvature;

    float3 c = texCurr.Sample(samLinear, inp.uv).rgb;
    float3 n = texCurr.Sample(samLinear, inp.uv + float2( 0.0f,     -stepUv.y)).rgb;
    float3 s = texCurr.Sample(samLinear, inp.uv + float2( 0.0f,      stepUv.y)).rgb;
    float3 w = texCurr.Sample(samLinear, inp.uv + float2(-stepUv.x,  0.0f)).rgb;
    float3 e = texCurr.Sample(samLinear, inp.uv + float2( stepUv.x,  0.0f)).rgb;

    float lc = luma(c);
    float ln = luma(n), ls = luma(s), lw = luma(w), le = luma(e);

    float lMin = min(lc, min(min(ln, ls), min(lw, le)));
    float lMax = max(lc, max(max(ln, ls), max(lw, le)));

    float3 nw = c, ne = c, sw = c, se = c;
    float lnw = lc, lne = lc, lsw = lc, lse = lc;
    if (numNeighbors == 8) {
        nw = texCurr.Sample(samLinear, inp.uv + float2(-stepUv.x, -stepUv.y)).rgb;
        ne = texCurr.Sample(samLinear, inp.uv + float2( stepUv.x, -stepUv.y)).rgb;
        sw = texCurr.Sample(samLinear, inp.uv + float2(-stepUv.x,  stepUv.y)).rgb;
        se = texCurr.Sample(samLinear, inp.uv + float2( stepUv.x,  stepUv.y)).rgb;
        lnw = luma(nw); lne = luma(ne); lsw = luma(sw); lse = luma(se);
        lMin = min(lMin, min(min(lnw, lne), min(lsw, lse)));
        lMax = max(lMax, max(max(lnw, lne), max(lsw, lse)));
    }

    float coronagraphMask = 1.0f - smoothstep(coronaMin, coronaMax, lMax - lMin);

    if (layerView == 1) {
        float3 corCol = c * 0.45f + float3(1.0f, 0.80f, 0.15f) * (1.0f - coronagraphMask) * 0.85f;
        return float4(saturate(corCol), 1.0f);
    }

    float3 p0 = texPrev.Sample(samLinear, inp.uv).rgb;
    float motion = smoothstep(0.015f, 0.08f, length(c - p0));

    if (layerView == 2) {
        float3 motCol = c * 0.35f + float3(0.10f, 0.95f, 0.55f) * motion * 0.90f;
        return float4(saturate(motCol), 1.0f);
    }

    if (modeId == 2 && layerView == 0) {
        return float4(c, 1.0f);
    }

    float gx = (numNeighbors == 8) ? ((lne + 2.0f * le + lse) - (lnw + 2.0f * lw + lsw)) : (le - lw);
    float gy = (numNeighbors == 8) ? ((lsw + 2.0f * ls + lse) - (lnw + 2.0f * ln + lne)) : (ls - ln);
    float hypG = sqrt(gx * gx + gy * gy);
    float2 cutNormal = (hypG > 0.001f) ? (float2(gx, gy) / hypG) : float2(1.0f, 0.0f);

    float wN = smoothstep(-0.35f, 0.15f, dot(float2( 0.0f, -1.0f), cutNormal));
    float wS = smoothstep(-0.35f, 0.15f, dot(float2( 0.0f,  1.0f), cutNormal));
    float wW = smoothstep(-0.35f, 0.15f, dot(float2(-1.0f,  0.0f), cutNormal));
    float wE = smoothstep(-0.35f, 0.15f, dot(float2( 1.0f,  0.0f), cutNormal));

    float3 wedgedAvg;
    if (numNeighbors == 8) {
        const float invSqrt2 = 0.70710678f;
        float wNW = smoothstep(-0.35f, 0.15f, dot(float2(-invSqrt2, -invSqrt2), cutNormal)) * invSqrt2;
        float wNE = smoothstep(-0.35f, 0.15f, dot(float2( invSqrt2, -invSqrt2), cutNormal)) * invSqrt2;
        float wSW = smoothstep(-0.35f, 0.15f, dot(float2(-invSqrt2,  invSqrt2), cutNormal)) * invSqrt2;
        float wSE = smoothstep(-0.35f, 0.15f, dot(float2( invSqrt2,  invSqrt2), cutNormal)) * invSqrt2;
        float wSum = wN + wS + wW + wE + wNW + wNE + wSW + wSE + 0.0001f;
        wedgedAvg = (n * wN + s * wS + w * wW + e * wE + nw * wNW + ne * wNE + sw * wSW + se * wSE) / wSum;
    } else {
        float wSum = wN + wS + wW + wE + 0.0001f;
        wedgedAvg = (n * wN + s * wS + w * wW + e * wE) / wSum;
    }

    float flexGain = 1.0f + 0.25f * abs(coneFlex);
    float shadowLift = (1.0f - lc) * (1.0f - lc) * shadowLiftK * coronagraph;
    float gain = coronagraph * coronagraphMask * (sharpness * motion) * flexGain;

    float3 detailRGB = clamp(c + (c - wedgedAvg) * gain + shadowLift,
                             float3(lMin, lMin, lMin) * 0.95f,
                             max(c, wedgedAvg) * 1.05f + shadowLift);

    if (layerView == 3) {
        float ring = smoothstep(0.015f, 0.0f, abs(rEuclid - (0.35f + 0.12f * coneFlex)));
        float3 euclidCol = detailRGB * 0.60f
                         + float3(0.15f, 0.70f, 1.0f) * coneAperture * 0.30f
                         + float3(1.0f, 0.85f, 0.20f) * ring * 0.75f;
        return float4(saturate(euclidCol), 1.0f);
    }

    return float4(detailRGB, 1.0f);
}
)";
struct alignas(16) FrameCB {
    float texelX;
    float texelY;
    float coneFlex;
    float coronagraph;
    int   modeId;
    int   layerView;
    int   numNeighbors;
    int   showHud;
    float sharpness;
    float coronaMin;
    float coronaMax;
    float shadowLiftK;
};

AppConfig g_cfg;
Barrier g_bar;
Commutator g_com;
int g_manualMode = 1;
int g_layerView  = 0;
bool g_overlay   = false;
HWND g_hWnd      = nullptr;

void SaveShotBMP(ID3D11Device* dev, ID3D11DeviceContext* ctx, IDXGISwapChain* sc) {
    ID3D11Texture2D* bb = nullptr;
    if (FAILED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb))) return;
    D3D11_TEXTURE2D_DESC desc; bb->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D* stag = nullptr;
    if (SUCCEEDED(dev->CreateTexture2D(&desc, nullptr, &stag))) {
        ctx->CopyResource(stag, bb);
        D3D11_MAPPED_SUBRESOURCE map;
        if (SUCCEEDED(ctx->Map(stag, 0, D3D11_MAP_READ, 0, &map))) {
            int w = (int)desc.Width, h = (int)desc.Height, row = w * 3, pad = (4 - (row % 4)) % 4, sz = (row + pad) * h;
            BITMAPFILEHEADER bfh = { 0x4D42, (DWORD)(54 + sz), 0, 0, 54 };
            BITMAPINFOHEADER bih = { 40, w, -h, 1, 24, 0, (DWORD)sz, 0, 0, 0, 0 };
            FILE* fp = std::fopen("shot.bmp", "wb");
            if (fp) {
                std::fwrite(&bfh, 14, 1, fp); std::fwrite(&bih, 40, 1, fp);
                unsigned char z[3] = {0, 0, 0};
                for (int y = 0; y < h; ++y) {
                    const unsigned char* p = (const unsigned char*)map.pData + y * map.RowPitch;
                    for (int x = 0; x < w; ++x) std::fwrite(p + x * 4, 1, 3, fp);
                    if (pad) std::fwrite(z, 1, pad, fp);
                }
                std::fclose(fp);
            }
            ctx->Unmap(stag, 0);
        }
        stag->Release();
    }
    bb->Release();
}

void ToggleOverlay(UINT deskW, UINT deskH, IDXGISwapChain* sc, ID3D11Device* dev, ID3D11DeviceContext* ctx, ID3D11RenderTargetView*& rtv) {
    g_overlay = !g_overlay;
    LONG exStyle = GetWindowLongA(g_hWnd, GWL_EXSTYLE);
    UINT targetW = deskW, targetH = deskH;
    if (g_overlay) {
        SetWindowDisplayAffinity(g_hWnd, WDA_EXCLUDEFROMCAPTURE);
        SetWindowLongA(g_hWnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowLongA(g_hWnd, GWL_EXSTYLE, exStyle | WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED);
        SetLayeredWindowAttributes(g_hWnd, 0, 255, LWA_ALPHA);
        SetWindowPos(g_hWnd, HWND_TOPMOST, 0, 0, (int)deskW, (int)deskH, SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOACTIVATE);
    } else {
        targetW = 960; targetH = 540;
        SetWindowDisplayAffinity(g_hWnd, 0);
        SetWindowLongA(g_hWnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowLongA(g_hWnd, GWL_EXSTYLE, exStyle & ~(WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED));
        SetWindowPos(g_hWnd, HWND_NOTOPMOST, 80, 80, 960, 540, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
    ctx->OMSetRenderTargets(0, nullptr, nullptr);
    if (rtv) { rtv->Release(); rtv = nullptr; }
    sc->ResizeBuffers(0, targetW, targetH, DXGI_FORMAT_UNKNOWN, 0);
    ID3D11Texture2D* bb = nullptr;
    sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb);
    dev->CreateRenderTargetView(bb, nullptr, &rtv);
    bb->Release();
}

bool InitDuplication(ID3D11Device* dev, IDXGIOutput1* output1, IDXGIOutputDuplication*& dup) {
    if (dup) { dup->Release(); dup = nullptr; }
    return SUCCEEDED(output1->DuplicateOutput(dev, &dup));
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN) {
        if (wp == 'M') g_manualMode = (g_manualMode + 1) % 3;
        if (wp == 'V') g_layerView  = (g_layerView + 1) % 4;
        if (wp == VK_ESCAPE) PostQuitMessage(0);
    }
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(hWnd, msg, wp, lp);
}

int main() {
    SetProcessDPIAware();
    LoadOrCreateIni(g_cfg);
    g_manualMode = std::max(0, std::min(2, g_cfg.defaultMode));

    WNDCLASSA wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "TorusTapV16ProfilerWnd";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassA(&wc);

    g_hWnd = CreateWindowA(wc.lpszClassName, "TorusTap-GFX v1.6 | Loading GPU Profiler...",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE, 80, 80, 960, 540, nullptr, nullptr, wc.hInstance, nullptr);

    SetWindowDisplayAffinity(g_hWnd, 0);

    DXGI_SWAP_CHAIN_DESC scd = {};
    scd.BufferCount = 2;
    scd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = g_hWnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;

    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    IDXGISwapChain* sc = nullptr;
    if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &scd, &sc, &dev, nullptr, &ctx))) {
        MessageBoxA(g_hWnd, "DirectX 11 init failed", "TorusTap-GFX", MB_OK);
        return 1;
    }

    // Кольцевой буфер GPU-запросов с защитой от прыжков частоты GCN 1.0 (TIMESTAMP_DISJOINT)
    const int Q_RING = 3;
    ID3D11Query *qDisjoint[Q_RING] = {}, *qStart[Q_RING] = {}, *qEnd[Q_RING] = {};
    D3D11_QUERY_DESC qdDis = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
    D3D11_QUERY_DESC qdTs  = { D3D11_QUERY_TIMESTAMP, 0 };
    for (int i = 0; i < Q_RING; ++i) {
        dev->CreateQuery(&qdDis, &qDisjoint[i]);
        dev->CreateQuery(&qdTs,  &qStart[i]);
        dev->CreateQuery(&qdTs,  &qEnd[i]);
    }
    int frameIdx = 0;
    float gpuShaderMs = 0.0f;

    IDXGIDevice* dxgiDev = nullptr;
    dev->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgiDev);
    IDXGIAdapter* adapter = nullptr;
    dxgiDev->GetParent(__uuidof(IDXGIAdapter), (void**)&adapter);
    IDXGIOutput* output = nullptr;
    adapter->EnumOutputs(0, &output);
    IDXGIOutput1* output1 = nullptr;
    output->QueryInterface(__uuidof(IDXGIOutput1), (void**)&output1);

    IDXGIOutputDuplication* dup = nullptr;
    if (!InitDuplication(dev, output1, dup)) {
        MessageBoxA(g_hWnd, "Desktop Duplication failed", "TorusTap-GFX", MB_OK);
        return 1;
    }

    DXGI_OUTDUPL_DESC dupDesc;
    dup->GetDesc(&dupDesc);
    UINT deskW = dupDesc.ModeDesc.Width;
    UINT deskH = dupDesc.ModeDesc.Height;

    D3D11_TEXTURE2D_DESC td = {};
    td.Width = deskW;
    td.Height = deskH;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    ID3D11Texture2D *currTex = nullptr, *prevTex = nullptr;
    ID3D11ShaderResourceView *srvCurr = nullptr, *srvPrev = nullptr;
    dev->CreateTexture2D(&td, nullptr, &currTex);
    dev->CreateTexture2D(&td, nullptr, &prevTex);
    dev->CreateShaderResourceView(currTex, nullptr, &srvCurr);
    dev->CreateShaderResourceView(prevTex, nullptr, &srvPrev);

    ID3D11Texture2D* backBuf = nullptr;
    sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&backBuf);
    ID3D11RenderTargetView* rtv = nullptr;
    dev->CreateRenderTargetView(backBuf, nullptr, &rtv);
    backBuf->Release();

    ID3DBlob *vsBlob = nullptr, *psBlob = nullptr;
    D3DCompile(g_hlsl, strlen(g_hlsl), nullptr, nullptr, nullptr, "VSMain", "vs_4_0", 0, 0, &vsBlob, nullptr);
    D3DCompile(g_hlsl, strlen(g_hlsl), nullptr, nullptr, nullptr, "PSMain", "ps_4_0", 0, 0, &psBlob, nullptr);
    ID3D11VertexShader* vs = nullptr;
    ID3D11PixelShader* ps = nullptr;
    dev->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &vs);
    dev->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &ps);
    vsBlob->Release(); psBlob->Release();

    D3D11_SAMPLER_DESC sd = {};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    ID3D11SamplerState* sam = nullptr;
    dev->CreateSamplerState(&sd, &sam);

    D3D11_BUFFER_DESC cbd = {};
    cbd.ByteWidth = sizeof(FrameCB);
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ID3D11Buffer* cb = nullptr;
    dev->CreateBuffer(&cbd, nullptr, &cb);

    LARGE_INTEGER freq, prev, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);

    const float targetMs = 16.67f;
    float uiTimer = 0.0f, prevExcess = 0.0f, zTimer = 0.0f, flexPhase = 0.0f;

    MSG msg = {};
    while (msg.message != WM_QUIT) {
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }

        static bool k1 = false, k2 = false, k3 = false, k4 = false;
        bool alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
        if (alt && (GetAsyncKeyState('1') & 0x8000)) { if (!k1) { ToggleOverlay(deskW, deskH, sc, dev, ctx, rtv); k1 = true; } } else k1 = false;
        if (alt && (GetAsyncKeyState('2') & 0x8000)) { if (!k2) { g_manualMode = (g_manualMode + 1) % 3; SaveShotBMP(dev, ctx, sc); k2 = true; } } else k2 = false;
        if (alt && (GetAsyncKeyState('3') & 0x8000)) { if (!k3) { g_layerView  = (g_layerView + 1) % 4; k3 = true; } } else k3 = false;
        if ((GetAsyncKeyState(VK_SNAPSHOT) & 0x8000) || (alt && (GetAsyncKeyState('4') & 0x8000))) { if (!k4) { SaveShotBMP(dev, ctx, sc); k4 = true; } } else k4 = false;

        QueryPerformanceCounter(&now);
        float dt = (float)(now.QuadPart - prev.QuadPart) / (float)freq.QuadPart;
        prev = now;
        if (dt > 0.25f) dt = 0.25f;
        uiTimer += dt;
        zTimer  += dt;
        float frameMs = dt * 1000.0f;

        if (g_overlay && zTimer >= 0.20f) {
            zTimer = 0.0f;
            if (GetTopWindow(nullptr) != g_hWnd) {
                SetWindowPos(g_hWnd, HWND_TOPMOST, 0, 0, (int)deskW, (int)deskH, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
            }
        }

        ctx->CopyResource(prevTex, currTex);

        IDXGIResource* deskRes = nullptr;
        DXGI_OUTDUPL_FRAME_INFO frameInfo;
        HRESULT hr = dup ? dup->AcquireNextFrame(16, &frameInfo, &deskRes) : DXGI_ERROR_ACCESS_LOST;
        if (SUCCEEDED(hr)) {
            ID3D11Texture2D* deskTex = nullptr;
            deskRes->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&deskTex);
            ctx->CopyResource(currTex, deskTex);
            deskTex->Release();
            deskRes->Release();
            dup->ReleaseFrame();
        } else if (hr == DXGI_ERROR_ACCESS_LOST || hr == DXGI_ERROR_INVALID_CALL) {
            InitDuplication(dev, output1, dup);
        }

        float excess = std::max(0.0f, (frameMs - targetMs) / targetMs);
        float diff = excess - prevExcess;
        prevExcess = excess;

        g_bar.step(excess, dt);
        g_com.update(g_bar, excess, diff, dt);

        int activeTap = g_com.tap;
        if (g_manualMode == 1) activeTap = 1;
        if (g_manualMode == 2) activeTap = 0;

        float w = (g_manualMode == 0) ? g_com.blend_weight() : 1.0f;
        flexPhase += dt * (2.5f + 6.0f * excess);
        float flexVal = (activeTap == 1) ? (std::sin(flexPhase) * w) : 0.00f;
        float corVal  = (activeTap == 1) ? (1.10f * w) : 0.35f;
        if (g_manualMode == 2) { flexVal = 0.0f; corVal = 0.0f; }

        RECT rc;
        GetClientRect(g_hWnd, &rc);
        UINT winW = (UINT)std::max(1L, rc.right);
        UINT winH = (UINT)std::max(1L, rc.bottom);
        D3D11_VIEWPORT vp = { 0, 0, (float)winW, (float)winH, 0.0f, 1.0f };
        ctx->RSSetViewports(1, &vp);

        D3D11_MAPPED_SUBRESOURCE mapped;
        ctx->Map(cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        FrameCB* data = (FrameCB*)mapped.pData;
        data->texelX = 1.0f / (float)deskW;
        data->texelY = 1.0f / (float)deskH;
        data->coneFlex = flexVal;
        data->coronagraph = corVal;
        data->modeId = g_manualMode;
        data->layerView = g_layerView;
        data->numNeighbors = g_cfg.neighbors;
        data->showHud = g_cfg.showHud;
        data->sharpness = g_cfg.sharpness;
        data->coronaMin = g_cfg.coronaMin;
        data->coronaMax = g_cfg.coronaMax;
        data->shadowLiftK = g_cfg.shadowLift;
        ctx->Unmap(cb, 0);

        int curQ = frameIdx % Q_RING;
        int oldQ = (frameIdx + 1) % Q_RING;
        if (frameIdx >= Q_RING) {
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disj = {};
            UINT64 ts0 = 0, ts1 = 0;
            if (ctx->GetData(qDisjoint[oldQ], &disj, sizeof(disj), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
                ctx->GetData(qStart[oldQ], &ts0, sizeof(ts0), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
                ctx->GetData(qEnd[oldQ], &ts1, sizeof(ts1), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK) {
                if (!disj.Disjoint && disj.Frequency > 0 && ts1 >= ts0) {
                    float rawMs = (float)(ts1 - ts0) * 1000.0f / (float)disj.Frequency;
                    gpuShaderMs = (gpuShaderMs <= 0.001f) ? rawMs : (gpuShaderMs * 0.85f + rawMs * 0.15f);
                }
            }
        }

        ctx->Begin(qDisjoint[curQ]);
        ctx->End(qStart[curQ]);

        ID3D11ShaderResourceView* srvs[2] = { srvCurr, srvPrev };
        ctx->OMSetRenderTargets(1, &rtv, nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs, nullptr, 0);
        ctx->PSSetShader(ps, nullptr, 0);
        ctx->PSSetShaderResources(0, 2, srvs);
        ctx->PSSetSamplers(0, 1, &sam);
        ctx->PSSetConstantBuffers(0, 1, &cb);
        ctx->Draw(3, 0);

        ctx->End(qEnd[curQ]);
        ctx->End(qDisjoint[curQ]);
        ++frameIdx;

        sc->Present(1, 0);

        if (uiTimer >= 0.25f) {
            uiTimer = 0.0f;
            const char* lNames[4] = { "FINAL", "L1:CORONA", "L2:MOTION", "L3:EUCLID" };
            const char* mNames[3] = { "AUTO-OPTICS", "FORCE-CONE", "1:1-BYPASS" };
            char title[256];
            std::snprintf(title, sizeof(title),
                "TorusTap-GFX v1.6 | %.0f FPS | GPU: %.2f ms @ %d-tap | [Alt+1] Overlay | [Alt+2] %s | [Alt+3] %s",
                (dt > 0.0001f ? 1.0f / dt : 0.0f), gpuShaderMs, g_cfg.neighbors, mNames[g_manualMode], lNames[g_layerView]);
            SetWindowTextA(g_hWnd, title);
        }
    }
    return 0;
}
