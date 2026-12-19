#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <algorithm>

struct Vec3 { float x, y, z; };
static constexpr float PI = 3.14159265f, PHI = 1.61803399f, PSI = 0.61803399f, PSI2 = 0.38196601f;
static constexpr float R1 = 82.0f, R2 = R1 * PHI; // Вариант Б: R2 = 1.618 * R1, d = R1
static constexpr float W_GOLD = R1 * PSI2;
static float g_yaw = 0.42f, g_pitch = 0.54f, g_lift = 1.0f, g_phase = 0.0f;
static bool g_drag = false, g_auto = true;
static POINT g_last{};

POINT proj(Vec3 p, int cx, int cy, float sc) {
    float x1 = p.x * cosf(g_yaw) - p.y * sinf(g_yaw);
    float y1 = p.x * sinf(g_yaw) + p.y * cosf(g_yaw);
    float y2 = y1 * cosf(g_pitch) - p.z * sinf(g_pitch);
    float z2 = y1 * sinf(g_pitch) + p.z * cosf(g_pitch);
    float d = 460.0f / (460.0f + y2);
    return { cx + (int)(x1 * sc * d), cy - (int)(z2 * sc * d) };
}

float smootherstep(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f);
}

// Бесшовная замкнутая траектория u в [0..2] с петлёй Уилера на стыке (u ~ 0 и u ~ 1)
// Центры: O1 = (-R1, 0), O2 = (0, 0) -> расстояние d = R1, стык проходит через (0, 0) без зазора!
Vec3 wheeler_bridge_pt(float u, float s, float k, int* out_zone = nullptr) {
    while (u < 0.0f) u += 2.0f;
    while (u >= 2.0f) u -= 2.0f;

    float x = 0.0f, y = 0.0f, alpha = 0.0f, w = W_GOLD * s;
    int zone = 0; // 0 = A1 (C+ на ребре), 1 = Петля Уилера, 2 = X2 (C- на плоскости R3)

    if (u < 1.0f) {
        // Левая петля A1: старт и финиш точно в (0, 0)
        float th = u * 2.0f * PI;
        x = -R1 + R1 * cosf(th);
        y = R1 * sinf(th);
        // В узле (0,0) alpha = 0 (плоскость), в вершине C+ (u=0.5) alpha = +90° (на ребре)
        float edgeEnv = sinf(PI * u);
        alpha = 0.5f * PI * edgeEnv;
        zone = (u < 0.14f || u > 0.86f) ? 1 : 0;
    } else {
        // Правая петля X2 (R2 = 1.618 * R1): старт и финиш в (0, 0), проход через (R2, 0)
        float v = u - 1.0f;
        float th = PI - v * 2.0f * PI;
        // Плавная компенсация радиуса петлёй Уилера: R(v) от R1 на стыке до R2 = 1.618*R1 в центре C-
        float wheelerEnv = sinf(PI * v);
        float rad = R1 + (R2 - R1) * (wheelerEnv * wheelerEnv);
        x = rad + rad * cosf(th);
        y = rad * sinf(th);
        // Переворот нормали на внутреннюю сторону (alpha от 0° до -180° через -90° на стыке Уилера)
        alpha = -PI * smootherstep(v);
        w = W_GOLD * (1.0f + PSI * wheelerEnv) * s;
        zone = (v < 0.16f || v > 0.84f) ? 1 : 2;
    }

    if (out_zone) *out_zone = zone;
    // Нормаль в плоскости XY к направлению радиуса
    float len = std::hypot(x, y);
    float nx = (len > 1e-4f) ? (x / len) : 1.0f;
    float ny = (len > 1e-4f) ? (y / len) : 0.0f;
    return { x + w * cosf(alpha) * nx, y + w * cosf(alpha) * ny, k * w * sinf(alpha) };
}

void draw_dot(HDC hdc, POINT pt, int r, COLORREF col) {
    HBRUSH b = CreateSolidBrush(col); HPEN p = CreatePen(PS_SOLID, 1, RGB(255,255,255));
    HGDIOBJ ob = SelectObject(hdc, b), op = SelectObject(hdc, p);
    Ellipse(hdc, pt.x - r, pt.y - r, pt.x + r, pt.y + r);
    SelectObject(hdc, ob); SelectObject(hdc, op); DeleteObject(b); DeleteObject(p);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_LBUTTONDOWN) { g_drag = true; g_last = {(short)LOWORD(lp), (short)HIWORD(lp)}; SetCapture(hwnd); return 0; }
    if (msg == WM_LBUTTONUP) { g_drag = false; ReleaseCapture(); return 0; }
    if (msg == WM_MOUSEMOVE && g_drag) {
        POINT cur{(short)LOWORD(lp), (short)HIWORD(lp)};
        g_yaw += (cur.x - g_last.x) * 0.01f; g_pitch = std::clamp(g_pitch + (cur.y - g_last.y) * 0.01f, -1.45f, 1.45f);
        g_last = cur; InvalidateRect(hwnd, nullptr, FALSE); return 0;
    }
    if (msg == WM_MOUSEWHEEL) { g_lift = std::clamp(g_lift + ((short)HIWORD(wp) > 0 ? 0.08f : -0.08f), 0.0f, 1.0f); InvalidateRect(hwnd, nullptr, FALSE); return 0; }
    if (msg == WM_KEYDOWN) {
        if (wp == VK_SPACE) g_auto = !g_auto;
        if (wp == VK_UP)    g_lift = std::clamp(g_lift + 0.08f, 0.0f, 1.0f);
        if (wp == VK_DOWN)  g_lift = std::clamp(g_lift - 0.08f, 0.0f, 1.0f);
        if (wp == VK_RIGHT) { g_phase += 0.03f; if (g_phase >= 2.0f) g_phase -= 2.0f; }
        if (wp == VK_LEFT)  { g_phase -= 0.03f; if (g_phase < 0.0f) g_phase += 2.0f; }
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE); return 0;
    }
    if (msg == WM_TIMER) {
        if (g_auto) { g_phase += 0.008f; if (g_phase >= 2.0f) g_phase -= 2.0f; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    }
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps); RECT rc; GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(hdc); HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        SelectObject(mem, bmp);
        HBRUSH bg = CreateSolidBrush(RGB(14, 16, 20)); FillRect(mem, &rc, bg); DeleteObject(bg);
        int cx = rc.right / 2 - 40, cy = rc.bottom / 2 + 25; float sc = 1.05f;

        HPEN pCenter  = CreatePen(PS_SOLID, 2, RGB(130, 140, 155));
        HPEN pZoneA1  = CreatePen(PS_SOLID, 1, RGB(70, 210, 255));  // C+ на ребре
        HPEN pWheeler = CreatePen(PS_SOLID, 1, RGB(215, 115, 255)); // Петля Уилера (стык)
        HPEN pZoneX2  = CreatePen(PS_SOLID, 1, RGB(255, 160, 70));  // C- на плоскости R3
        HPEN pRim     = CreatePen(PS_SOLID, 2, RGB(235, 245, 255));

        int N = 200;
        for (int i = 0; i < N; ++i) {
            float u0 = (float)i / N * 2.0f, u1 = (float)(i + 1) / N * 2.0f;
            int z = 0;
            Vec3 m0 = wheeler_bridge_pt(u0, 0.0f, g_lift, &z);
            Vec3 m1 = wheeler_bridge_pt(u1, 0.0f, g_lift);
            Vec3 e1a = wheeler_bridge_pt(u0,  1.0f, g_lift), e1b = wheeler_bridge_pt(u1,  1.0f, g_lift);
            Vec3 e2a = wheeler_bridge_pt(u0, -1.0f, g_lift), e2b = wheeler_bridge_pt(u1, -1.0f, g_lift);

            SelectObject(mem, pCenter);
            POINT pm0 = proj(m0, cx, cy, sc), pm1 = proj(m1, cx, cy, sc);
            MoveToEx(mem, pm0.x, pm0.y, nullptr); LineTo(mem, pm1.x, pm1.y);

            SelectObject(mem, (z == 0) ? pZoneA1 : ((z == 1) ? pWheeler : pZoneX2));
            POINT pe1 = proj(e1a, cx, cy, sc), pe2 = proj(e2a, cx, cy, sc);
            MoveToEx(mem, pe1.x, pe1.y, nullptr); LineTo(mem, pe2.x, pe2.y);

            SelectObject(mem, pRim);
            POINT pr1b = proj(e1b, cx, cy, sc), pr2b = proj(e2b, cx, cy, sc);
            MoveToEx(mem, pe1.x, pe1.y, nullptr); LineTo(mem, pr1b.x, pr1b.y);
            MoveToEx(mem, pe2.x, pe2.y, nullptr); LineTo(mem, pr2b.x, pr2b.y);
        }

        int curZ = 0;
        Vec3 xp = wheeler_bridge_pt(g_phase,  1.0f, g_lift, &curZ);
        Vec3 xm = wheeler_bridge_pt(g_phase, -1.0f, g_lift);
        POINT pXp = proj(xp, cx, cy, sc), pXm = proj(xm, cx, cy, sc);
        HPEN pSpan = CreatePen(PS_DASH, 2, RGB(255, 245, 120)); SelectObject(mem, pSpan);
        MoveToEx(mem, pXp.x, pXp.y, nullptr); LineTo(mem, pXm.x, pXm.y); DeleteObject(pSpan);
        draw_dot(mem, pXp, 6, RGB(70, 245, 135));
        draw_dot(mem, pXm, 6, RGB(255, 125, 65));

        SetBkMode(mem, TRANSPARENT);
        HFONT f = CreateFontA(14, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Consolas");
        SelectObject(mem, f);
        auto lbl = [&](Vec3 p, const char* txt, COLORREF col) {
            POINT pt = proj(p, cx, cy, sc); SetTextColor(mem, col); TextOutA(mem, pt.x + 6, pt.y - 8, txt, (int)strlen(txt));
        };
        lbl(wheeler_bridge_pt(0.50f,  1.0f, g_lift), "A1 / C+ (R1, On Edge)", RGB(90, 225, 255));
        lbl(wheeler_bridge_pt(0.05f,  1.0f, g_lift), "Wheeler Loop (Seamless C1 Bridge)", RGB(220, 130, 255));
        lbl(wheeler_bridge_pt(1.50f,  1.0f, g_lift), "X2 / C- (R2 = 1.618 R1, Flat R3)", RGB(255, 190, 90));

        const char* zStr = (curZ == 0) ? "A1 (C+ On Edge)" : ((curZ == 1) ? "WHEELER BRIDGE (Gap Closed)" : "X2 / R3 (C- Flat, 1.618x)");
        char h1[150], h2[150];
        std::snprintf(h1, sizeof(h1), "Variant B (R2 = 1.618 R1) + Wheeler Loop | Active Zone: %s | Lift: %d%%", zStr, (int)(g_lift * 100));
        std::snprintf(h2, sizeof(h2), "Edge X+: (%6.1f, %6.1f, Z=%+5.1f) | Edge X-: (%6.1f, %6.1f, Z=%+5.1f) | Drag: Rotate | Space: Pause", xp.x, xp.y, xp.z, xm.x, xm.y, xm.z);
        SetTextColor(mem, RGB(220, 145, 255)); TextOutA(mem, 12, 8,  h1, (int)strlen(h1));
        SetTextColor(mem, RGB(120, 240, 175)); TextOutA(mem, 12, 26, h2, (int)strlen(h2));

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        DeleteObject(f); DeleteObject(pCenter); DeleteObject(pZoneA1); DeleteObject(pWheeler); DeleteObject(pZoneX2); DeleteObject(pRim); DeleteObject(bmp); DeleteDC(mem);
        EndPaint(hwnd, &ps); return 0;
    }
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    WNDCLASSA wc{}; wc.lpfnWndProc = WndProc; wc.hInstance = hInst; wc.hCursor = LoadCursorA(nullptr, IDC_ARROW); wc.lpszClassName = "MobiusWheelerBridgeB"; RegisterClassA(&wc);
    HWND hwnd = CreateWindowA(wc.lpszClassName, "TorusTap Geometry Lab — Variant B (R2=1.618R1) + Seamless Wheeler Loop", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 140, 85, 920, 600, nullptr, nullptr, hInst, nullptr);
    SetTimer(hwnd, 1, 25, nullptr);
    MSG msg; while (GetMessageA(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessage(&msg); }
    return 0;
}
