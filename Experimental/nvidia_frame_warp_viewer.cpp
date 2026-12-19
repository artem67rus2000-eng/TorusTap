#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <algorithm>

static float g_yawDelta = 0.22f; // Поворот мыши delta_theta (рад)
static float g_zNear    = 0.35f; // Глубина ближнего объекта Z_obj (меньше = ближе к камере)
static float g_fov      = 1.15f; // Фокусное расстояние камеры f = 1 / tan(FOV/2)
static float g_scan     = -1.0f; // Сканирующая точка по экрану x в [-1..1]
static bool  g_auto = true, g_drag = false;

// Формула NVIDIA Frame Warp (проективный сдвиг пикселя):
// x' = f * (x + f * tan(dTheta)) / (f - x * tan(dTheta)) + parallax(Z)
float nvidia_warp_shift(float x, float zDepth) {
    float t = std::tan(g_yawDelta);
    float denom = std::max(0.25f, g_fov - x * t);
    float xRot = g_fov * (x + g_fov * t) / denom;
    float rotShift = xRot - x; // Нелинейный перспективный прогиб (растёт к краям как 1 + x^2/f^2)
    float parallax = 0.14f * std::sin(g_yawDelta * 2.5f) / std::max(0.18f, zDepth);
    return rotShift + parallax;
}

POINT to_scr(float x, float y, int cx, int cy, float sx, float sy) {
    return { cx + (int)(x * sx), cy - (int)(y * sy) };
}

void draw_dot(HDC hdc, POINT pt, int r, COLORREF col) {
    HBRUSH b = CreateSolidBrush(col); HPEN p = CreatePen(PS_SOLID, 1, RGB(255,255,255));
    HGDIOBJ ob = SelectObject(hdc, b), op = SelectObject(hdc, p);
    Ellipse(hdc, pt.x - r, pt.y - r, pt.x + r, pt.y + r);
    SelectObject(hdc, ob); SelectObject(hdc, op); DeleteObject(b); DeleteObject(p);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_LBUTTONDOWN) { g_drag = true; SetCapture(hwnd); return 0; }
    if (msg == WM_LBUTTONUP)   { g_drag = false; ReleaseCapture(); return 0; }
    if (msg == WM_MOUSEMOVE && g_drag) {
        RECT rc; GetClientRect(hwnd, &rc);
        float nx = (float)(LOWORD(lp) - rc.right / 2) / (rc.right * 0.38f);
        g_yawDelta = std::clamp(nx * 0.45f, -0.42f, 0.42f);
        InvalidateRect(hwnd, nullptr, FALSE); return 0;
    }
    if (msg == WM_MOUSEWHEEL) {
        g_zNear = std::clamp(g_zNear + ((short)HIWORD(wp) > 0 ? 0.05f : -0.05f), 0.18f, 1.50f);
        InvalidateRect(hwnd, nullptr, FALSE); return 0;
    }
    if (msg == WM_KEYDOWN) {
        if (wp == VK_SPACE) g_auto = !g_auto;
        if (wp == VK_LEFT)  g_yawDelta = std::clamp(g_yawDelta - 0.03f, -0.42f, 0.42f);
        if (wp == VK_RIGHT) g_yawDelta = std::clamp(g_yawDelta + 0.03f, -0.42f, 0.42f);
        if (wp == VK_UP)    g_zNear = std::clamp(g_zNear - 0.05f, 0.18f, 1.50f);
        if (wp == VK_DOWN)  g_zNear = std::clamp(g_zNear + 0.05f, 0.18f, 1.50f);
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE); return 0;
    }
    if (msg == WM_TIMER) {
        if (g_auto) {
            g_scan += 0.015f;
            if (g_scan > 1.0f) g_scan = -1.0f;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps); RECT rc; GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(hdc); HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        SelectObject(mem, bmp);
        HBRUSH bg = CreateSolidBrush(RGB(14, 18, 16)); FillRect(mem, &rc, bg); DeleteObject(bg);

        int cx = rc.right / 2, cy = rc.bottom / 2 + 10;
        float sx = rc.right * 0.38f, sy = rc.bottom * 0.36f;

        // 1. Оси кадра: X (горизонталь экрана), Shift Y / Depth Z
        HPEN pGrid = CreatePen(PS_DOT, 1, RGB(38, 52, 44));
        SelectObject(mem, pGrid);
        for (int g = -4; g <= 4; ++g) {
            if (g == 0) continue;
            MoveToEx(mem, cx + (int)(g * 0.25f * sx), 65, nullptr); LineTo(mem, cx + (int)(g * 0.25f * sx), rc.bottom - 25);
            MoveToEx(mem, 30, cy - (int)(g * 0.25f * sy), nullptr); LineTo(mem, rc.right - 30, cy - (int)(g * 0.25f * sy));
        }
        DeleteObject(pGrid);

        HPEN pAxis = CreatePen(PS_SOLID, 2, RGB(130, 165, 145));
        SelectObject(mem, pAxis);
        MoveToEx(mem, 30, cy, nullptr); LineTo(mem, rc.right - 30, cy);
        MoveToEx(mem, cx, 65, nullptr); LineTo(mem, cx, rc.bottom - 25);
        DeleteObject(pAxis);

        // 2. Зона слепой окклюзии (Disocclusion Hole), которую NVIDIA закрашивает нейросетью
        float edgeHole = std::clamp(std::fabs(nvidia_warp_shift(g_yawDelta >= 0 ? -1.0f : 1.0f, 1.0f)), 0.0f, 0.55f);
        HPEN pHole = CreatePen(PS_SOLID, 1, RGB(235, 75, 85));
        SelectObject(mem, pHole);
        int hx0 = (g_yawDelta >= 0) ? (cx - (int)sx) : (cx + (int)((1.0f - edgeHole) * sx));
        int hx1 = (g_yawDelta >= 0) ? (cx - (int)((1.0f - edgeHole) * sx)) : (cx + (int)sx);
        for (int xh = hx0; xh <= hx1; xh += 5) {
            MoveToEx(mem, xh, cy - (int)(0.45f * sy), nullptr);
            LineTo(mem, xh, cy + (int)(0.45f * sy));
        }
        DeleteObject(pHole);

        // 3. Кривая 1 (зелёная NVIDIA): чисто вращательный сдвиг фона (Z -> inf)
        HPEN pBgCurve = CreatePen(PS_SOLID, 3, RGB(118, 225, 65));
        SelectObject(mem, pBgCurve);
        int N = 160;
        for (int i = 0; i < N; ++i) {
            float x0 = -1.0f + 2.0f * i / N, x1 = -1.0f + 2.0f * (i + 1) / N;
            POINT p0 = to_scr(x0, nvidia_warp_shift(x0, 50.0f), cx, cy, sx, sy);
            POINT p1 = to_scr(x1, nvidia_warp_shift(x1, 50.0f), cx, cy, sx, sy);
            MoveToEx(mem, p0.x, p0.y, nullptr); LineTo(mem, p1.x, p1.y);
        }
        DeleteObject(pBgCurve);

        // 4. Кривая 2 (голубая): сдвиг ближнего объекта с учётом параллакса 1 / Z_near
        HPEN pFgCurve = CreatePen(PS_SOLID, 2, RGB(70, 210, 255));
        SelectObject(mem, pFgCurve);
        for (int i = 0; i < N; ++i) {
            float x0 = -1.0f + 2.0f * i / N, x1 = -1.0f + 2.0f * (i + 1) / N;
            POINT p0 = to_scr(x0, nvidia_warp_shift(x0, g_zNear), cx, cy, sx, sy);
            POINT p1 = to_scr(x1, nvidia_warp_shift(x1, g_zNear), cx, cy, sx, sy);
            MoveToEx(mem, p0.x, p0.y, nullptr); LineTo(mem, p1.x, p1.y);
        }
        DeleteObject(pFgCurve);

        // 5. Бегущий пиксель и его разрыв параллакса (Fg - Bg)
        float yBg = nvidia_warp_shift(g_scan, 50.0f);
        float yFg = nvidia_warp_shift(g_scan, g_zNear);
        POINT pBg = to_scr(g_scan, yBg, cx, cy, sx, sy);
        POINT pFg = to_scr(g_scan, yFg, cx, cy, sx, sy);
        HPEN pGap = CreatePen(PS_DASH, 1, RGB(255, 220, 90)); SelectObject(mem, pGap);
        MoveToEx(mem, pBg.x, pBg.y, nullptr); LineTo(mem, pFg.x, pFg.y); DeleteObject(pGap);
        draw_dot(mem, pBg, 5, RGB(118, 225, 65));
        draw_dot(mem, pFg, 6, RGB(70, 210, 255));

        SetBkMode(mem, TRANSPARENT);
        HFONT f = CreateFontA(14, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Consolas");
        SelectObject(mem, f);
        SetTextColor(mem, RGB(130, 240, 85));
        const char* f1 = "NVIDIA Reflex 2 Formula: dx(x,Z) = f*(x + f*tan(dTheta))/(f - x*tan(dTheta)) - x + k*sin(dTheta)/Z";
        TextOutA(mem, 12, 8, f1, (int)strlen(f1));

        char f2[150], f3[150];
        std::snprintf(f2, sizeof(f2), "Mouse Turn dTheta = %+.2f rad (%+.1f deg) | Object Depth Z = %.2f | Disocclusion Hole = %.1f%%", g_yawDelta, g_yawDelta * 57.2958f, g_zNear, edgeHole * 50.0f);
        std::snprintf(f3, sizeof(f3), "Pixel x=%+.2f | Bg Shift=%+.3f | Fg Shift=%+.3f | Parallax Gap=%+.3f | Drag Mouse: Turn | Wheel: Depth Z", g_scan, yBg, yFg, yFg - yBg);
        SetTextColor(mem, RGB(255, 135, 140)); TextOutA(mem, 12, 26, f2, (int)strlen(f2));
        SetTextColor(mem, RGB(120, 225, 255)); TextOutA(mem, 12, 44, f3, (int)strlen(f3));

        SetTextColor(mem, RGB(255, 110, 115));
        TextOutA(mem, (hx0 + hx1)/2 - 42, cy - (int)(0.50f * sy), "INPAINT HOLE", 12);
        SetTextColor(mem, RGB(130, 240, 85));
        TextOutA(mem, cx + (int)(0.45f * sx), to_scr(0.45f, nvidia_warp_shift(0.45f, 50.0f), cx, cy, sx, sy).y - 20, "Bg Homography (Z=inf)", 21);
        SetTextColor(mem, RGB(85, 215, 255));
        TextOutA(mem, cx + (int)(0.35f * sx), to_scr(0.35f, nvidia_warp_shift(0.35f, g_zNear), cx, cy, sx, sy).y + 10, "Fg Parallax (1/Z)", 17);

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        DeleteObject(f); DeleteObject(bmp); DeleteDC(mem);
        EndPaint(hwnd, &ps); return 0;
    }
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    WNDCLASSA wc{}; wc.lpfnWndProc = WndProc; wc.hInstance = hInst; wc.hCursor = LoadCursorA(nullptr, IDC_ARROW); wc.lpszClassName = "NvidiaFrameWarpViewer"; RegisterClassA(&wc);
    HWND hwnd = CreateWindowA(wc.lpszClassName, "NVIDIA Reflex 2 Frame Warp Formula Lab (Homography + 1/Z Parallax + Inpaint Hole)", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 180, 120, 940, 620, nullptr, nullptr, hInst, nullptr);
    SetTimer(hwnd, 1, 25, nullptr);
    MSG msg; while (GetMessageA(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessage(&msg); }
    return 0;
}
