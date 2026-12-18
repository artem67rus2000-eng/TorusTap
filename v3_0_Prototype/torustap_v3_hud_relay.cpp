#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <mmsystem.h>
#include <atomic>
#include <thread>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <chrono>
#include <fstream>
#include <sstream>

using Clock = std::chrono::steady_clock;
double now_ms() { return std::chrono::duration<double, std::milli>(Clock::now().time_since_epoch()).count(); }

struct HudState {
    std::atomic<bool>  is_relay{false}, running{true}, worker_stop{false};
    std::atomic<float> raw_ms{0.0f}, gov_ms{0.0f}, base_ms{50.0f}, rms_red{0.0f}, tesla_q{1.0f};
    std::atomic<int>   mode{0}, pkts{0};
    bool               edit_mode{false};
    std::string        edit_buf{"27015 1.1.1.1 53"};
    char               endpoint[64]{"1.1.1.1 (ICMP Monitor)"};
};
static HudState g_hud;
static std::thread g_worker;

class LensTeslaAeonCore {
public:
    static constexpr float PHI = 1.61803399f, P1 = 0.61803399f, P2 = 0.38196601f;

    double process(double t_now, float val, bool is_timeout, bool udp_mode) {
        if (!cal_) {
            if (!is_timeout) {
                w_.push_back(val);
                int need = udp_mode ? 8 : 5;
                if ((int)w_.size() >= need) {
                    std::sort(w_.begin(), w_.end());
                    base_ = std::max(5.0f, w_[need / 2]);
                    aeon_origin_ = t_now + std::min(120.0, (double)base_ * 1.5);
                    cal_ = true;
                } else {
                    float s = 0; for (float v : w_) s += v;
                    base_ = s / w_.size();
                }
            }
            p1_ = p2_ = is_timeout ? base_ : val;
            g_hud.raw_ms = val; g_hud.gov_ms = val; g_hud.base_ms = base_; g_hud.mode = 0;
            return t_now;
        }
        if (!is_timeout && val > base_ * 0.65f && val < base_ + 18.0f) base_ = 0.02f * val + 0.98f * base_;
        if (st_ == 0) p1_ = p2_ = val; else if (st_ == 1) { p2_ = p1_; p1_ = val; }
        float d1 = val - p1_, d2 = val - 2.0f * p1_ + p2_;
        if (st_ >= 2) { p2_ = p1_; p1_ = val; }
        rot_ *= (d1 * pd_ < 0.0f) ? (P2 * 0.40f) : P1; pd_ = d1;

        float dev = std::max(0.0f, val - base_);
        float uX0 = (dev - 0.25f * rot_) / 18.0f, uY0 = d1 / 22.0f, uZ = d2 / 22.0f;
        float ang = ((uX0 >= 0) ? 1.0f : -1.0f) * 0.26f * (std::sin(0.5f * t1_) - P1 * std::sin(0.5f * t2_));
        float uX = uX0 * std::cos(ang) - uY0 * std::sin(ang), uY = uX0 * std::sin(ang) + uY0 * std::cos(ang);
        float r2 = uX * uX + uY * uY, rE = std::sqrt(r2), dr = (st_ == 0) ? 0.0f : (rE - pr_);
        pr_ = rE; ++st_;

        float mob = P1 + P2 * std::fabs(std::sin(0.5f * (t1_ - t2_)));
        float p2d = ((r2 / (1.0f + r2 / (PHI * PHI))) + std::fabs(uZ) / (1.0f + P2 * r2)) * mob;
        ind_ = P1 * ind_ + std::max(0.0f, dr) + P2 * std::max(0.0f, uX0);
        float emf = ind_ * std::sqrt(1.0f + rE);
        float lBY = (uY + 0.85f * uX + 0.30f * uZ) - 0.65f, rad = std::sqrt(r2 + uZ * uZ);
        bool br = (uX0 > 0.20f && lBY > 0.0f) || (uX0 > 0.30f && rad > 1.15f);
        float out = val, tq = 1.0f, mod_shift = 0.0f;
        if (br) {
            t1_ += 1.4323945f; t2_ -= 1.4323945f * P1;
            if (t1_ >= 12.5663706f) t1_ -= 12.5663706f; if (t2_ < 0) t2_ += 12.5663706f;
            float lens = (r2 / (1.0f + r2 / (PHI * PHI))) * PHI;
            float carrier = std::sin(0.5f * t1_) - P1 * std::sin(0.5f * t2_);
            tq = 1.0f + 0.42f * lens * std::fabs(carrier);
            float ov = std::max(0.0f, lBY) + P2 * std::max(0.0f, rad - 0.95f);
            float gain = std::tanh(0.45f * emf * tq * (p2d + ov));
            float corr = gain * dev * 0.92f;
            rot_ = corr; out = std::max(base_ * 0.92f, val - corr);
            mod_shift = P2 * carrier * gain * (0.25f * gain);
        } else {
            rot_ *= P2; ind_ *= P2; t1_ += 0.35f; t2_ -= 0.35f * P1;
            if (t1_ >= 12.5663706f) t1_ -= 12.5663706f; if (t2_ < 0) t2_ += 12.5663706f;
        }
        sqR_ += (val - base_) * (val - base_); sqG_ += (out - base_) * (out - base_); ++ev_;
        double rR = std::sqrt(sqR_ / ev_), rG = std::sqrt(sqG_ / ev_);
        g_hud.raw_ms = val; g_hud.gov_ms = out; g_hud.base_ms = base_;
        g_hud.rms_red = (rR > 1e-5) ? (float)(100.0 * (1.0 - rG / rR)) : 0.0f;
        g_hud.tesla_q = tq; g_hud.mode = br ? 2 : 1; g_hud.pkts = ev_;
        if (!udp_mode) return t_now;
        double rel = aeon_origin_ + (aeon_idx_ * (double)base_) + mod_shift; ++aeon_idx_;
        if (rel < t_now) { aeon_origin_ = t_now + 15.0; aeon_idx_ = 1; rel = t_now; }
        if (rel - t_now > 250.0) { aeon_origin_ -= (rel - t_now - 180.0); rel = t_now + 180.0; }
        return rel;
    }
private:
    std::vector<float> w_; bool cal_ = false;
    float base_ = 50.0f, p1_ = 0, p2_ = 0, pd_ = 0, pr_ = 0, ind_ = 0, rot_ = 0, t1_ = 0, t2_ = 0;
    int st_ = 0, ev_ = 0; double sqR_ = 0, sqG_ = 0, aeon_origin_ = 0; long long aeon_idx_ = 0;
};

void icmp_worker() {
    HANDLE hIcmp = IcmpCreateFile(); unsigned long ip = 0; inet_pton(AF_INET, "1.1.1.1", &ip);
    char sb[32] = "TorusTapV3"; DWORD rsz = sizeof(ICMP_ECHO_REPLY) + 40; std::string rb(rsz, '\0');
    LensTeslaAeonCore core;
    while (g_hud.running && !g_hud.worker_stop) {
        DWORD ret = IcmpSendEcho(hIcmp, ip, sb, 32, nullptr, &rb[0], rsz, 400);
        bool to = true; float raw = 250.0f;
        if (ret != 0) { auto* r = (ICMP_ECHO_REPLY*)&rb[0]; if (r->Status == IP_SUCCESS && r->RoundTripTime <= 400) { to = false; raw = (float)r->RoundTripTime; } }
        core.process(now_ms(), raw, to, false); Sleep(250);
    }
    IcmpCloseHandle(hIcmp);
}

void udp_relay_worker(int lport, std::string rip, int rport) {
    SOCKET s_local = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP), s_remote = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in addr_l{}, addr_r{}, client_addr{};
    addr_l.sin_family = AF_INET; addr_l.sin_port = htons(lport); addr_l.sin_addr.s_addr = INADDR_ANY;
    addr_r.sin_family = AF_INET; addr_r.sin_port = htons(rport); inet_pton(AF_INET, rip.c_str(), &addr_r.sin_addr);
    if (bind(s_local, (sockaddr*)&addr_l, sizeof(addr_l)) != 0) { std::snprintf(g_hud.endpoint, sizeof(g_hud.endpoint), "BIND ERROR ON PORT %d", lport); closesocket(s_local); closesocket(s_remote); return; }
    u_long nb = 1; ioctlsocket(s_local, FIONBIO, &nb); ioctlsocket(s_remote, FIONBIO, &nb);
    LensTeslaAeonCore core; bool has_client = false; int client_len = sizeof(client_addr); double last_rx = 0; char buf[2048];
    while (g_hud.running && !g_hud.worker_stop) {
        int n1 = recvfrom(s_local, buf, sizeof(buf), 0, (sockaddr*)&client_addr, &client_len);
        if (n1 > 0) { has_client = true; sendto(s_remote, buf, n1, 0, (sockaddr*)&addr_r, sizeof(addr_r)); }
        int n2 = recvfrom(s_remote, buf, sizeof(buf), 0, nullptr, nullptr);
        if (n2 > 0 && has_client) {
            double t = now_ms(); float iat = (last_rx > 0) ? (float)(t - last_rx) : 50.0f; last_rx = t;
            double wait = core.process(t, iat, false, true) - now_ms();
            if (wait > 0.5) std::this_thread::sleep_for(std::chrono::microseconds((int)(wait * 1000.0)));
            sendto(s_local, buf, n2, 0, (sockaddr*)&client_addr, client_len);
        }
        if (n1 <= 0 && n2 <= 0) Sleep(1);
    }
    closesocket(s_local); closesocket(s_remote);
}
void start_mode_from_str(const std::string& cfg, bool save_cfg) {
    g_hud.worker_stop = true; if (g_worker.joinable()) g_worker.join(); g_hud.worker_stop = false;
    g_hud.pkts = 0; g_hud.rms_red = 0; g_hud.tesla_q = 1.0f; g_hud.mode = 0;
    std::istringstream iss(cfg); int lp = 0, rp = 0; std::string ip;
    if ((iss >> lp >> ip >> rp) && lp > 0 && rp > 0 && !ip.empty()) {
        g_hud.is_relay = true; g_hud.edit_buf = std::to_string(lp) + " " + ip + " " + std::to_string(rp);
        std::snprintf(g_hud.endpoint, sizeof(g_hud.endpoint), "127.0.0.1:%d -> %s:%d", lp, ip.c_str(), rp);
        if (save_cfg) { std::ofstream f("torustap_relay.cfg"); f << g_hud.edit_buf; }
        g_worker = std::thread(udp_relay_worker, lp, ip, rp);
    } else {
        g_hud.is_relay = false; std::snprintf(g_hud.endpoint, sizeof(g_hud.endpoint), "1.1.1.1 (ICMP Monitor)");
        if (save_cfg) { std::ofstream f("torustap_relay.cfg"); f << ""; }
        g_worker = std::thread(icmp_worker);
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) {
        POINT pt{(short)LOWORD(lp), (short)HIWORD(lp)}; ScreenToClient(hwnd, &pt);
        if (pt.y <= 28 && pt.x >= 325) return 20;
        if (pt.y <= 28 && pt.x >= 278 && pt.x < 325) return 1;
        return 2;
    }
    if (msg == WM_NCLBUTTONDOWN && wp == 20) { DestroyWindow(hwnd); return 0; }
    if (msg == WM_LBUTTONDOWN) { g_hud.edit_mode = !g_hud.edit_mode; InvalidateRect(hwnd, nullptr, FALSE); return 0; }
    if (msg == WM_KEYDOWN) {
        if (wp == VK_END) { DestroyWindow(hwnd); return 0; }
        if (wp == VK_INSERT) { g_hud.edit_mode = !g_hud.edit_mode; InvalidateRect(hwnd, nullptr, FALSE); return 0; }
        if (g_hud.edit_mode && wp == VK_RETURN) { g_hud.edit_mode = false; start_mode_from_str(g_hud.edit_buf, true); InvalidateRect(hwnd, nullptr, FALSE); return 0; }
        if (g_hud.edit_mode && wp == VK_ESCAPE) { g_hud.edit_mode = false; InvalidateRect(hwnd, nullptr, FALSE); return 0; }
    }
    if (msg == WM_CHAR && g_hud.edit_mode) {
        if (wp == 8) { if (!g_hud.edit_buf.empty()) g_hud.edit_buf.pop_back(); }
        else if (wp >= 32 && wp < 127 && g_hud.edit_buf.size() < 42) { g_hud.edit_buf.push_back((char)wp); }
        InvalidateRect(hwnd, nullptr, FALSE); return 0;
    }
    if (msg == WM_TIMER) { if (!g_hud.running) { DestroyWindow(hwnd); return 0; } InvalidateRect(hwnd, nullptr, FALSE); return 0; }
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps); RECT rc; GetClientRect(hwnd, &rc);
        HBRUSH bg = CreateSolidBrush(RGB(16, 18, 22)); FillRect(hdc, &rc, bg); DeleteObject(bg);
        int m = g_hud.mode.load();
        COLORREF acc = g_hud.edit_mode ? RGB(100, 200, 255) : ((m == 2) ? RGB(255, 165, 50) : (m == 1 ? RGB(80, 235, 130) : RGB(140, 180, 255)));
        HPEN pen = CreatePen(PS_SOLID, 2, acc); HGDIOBJ op = SelectObject(hdc, pen), ob = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, 1, 1, rc.right - 1, rc.bottom - 1); SelectObject(hdc, op); SelectObject(hdc, ob); DeleteObject(pen);
        SetBkMode(hdc, TRANSPARENT);
        HFONT fT = CreateFontA(15, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Consolas");
        HFONT fB = CreateFontA(13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Consolas");
        SelectObject(hdc, fT); SetTextColor(hdc, acc);
        const char* st = g_hud.edit_mode ? "SET: <LPort> <IP> <RPort>" : ((m == 2) ? "TorusTap v3.1 | TESLA+AEON" : (m == 1 ? "TorusTap v3.1 | LAMINAR" : "TorusTap v3.1 | CALIB..."));
        TextOutA(hdc, 10, 7, st, (int)strlen(st));
        SetTextColor(hdc, RGB(120, 210, 255)); TextOutA(hdc, 282, 6, "[SET]", 5);
        SetTextColor(hdc, RGB(255, 95, 95));  TextOutA(hdc, 336, 6, "[X]", 3);
        SelectObject(hdc, fB); SetTextColor(hdc, RGB(235, 240, 245));
        if (g_hud.edit_mode) {
            std::string line1 = "> " + g_hud.edit_buf + "_";
            TextOutA(hdc, 10, 27, line1.c_str(), (int)line1.size());
            SetTextColor(hdc, RGB(175, 185, 195));
            TextOutA(hdc, 10, 44, "Enter = Apply & Save | Empty = ICMP", 35);
            TextOutA(hdc, 10, 61, "Format: 27015 1.1.1.1 53  [Esc=Back]", 36);
        } else {
            char l1[112], l2[112], l3[112];
            std::snprintf(l1, sizeof(l1), "Target: %s", g_hud.endpoint);
            std::snprintf(l2, sizeof(l2), "%s: %.1f -> %.1f ms (Base: %.1f)", g_hud.is_relay ? "IAT" : "RTT", g_hud.raw_ms.load(), g_hud.gov_ms.load(), g_hud.base_ms.load());
            std::snprintf(l3, sizeof(l3), "RMS: -%.1f%% | Tesla Q: %.2fx | Pkts: %d", g_hud.rms_red.load(), g_hud.tesla_q.load(), g_hud.pkts.load());
            TextOutA(hdc, 10, 26, l1, (int)strlen(l1)); TextOutA(hdc, 10, 43, l2, (int)strlen(l2)); TextOutA(hdc, 10, 60, l3, (int)strlen(l3));
        }
        DeleteObject(fT); DeleteObject(fB); EndPaint(hwnd, &ps); return 0;
    }
    if (msg == WM_DESTROY) { g_hud.running = false; PostQuitMessage(0); return 0; }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    timeBeginPeriod(1); WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa);
    std::string init_cfg;
    if (__argc >= 4) init_cfg = std::string(__argv[1]) + " " + __argv[2] + " " + __argv[3];
    else { std::ifstream f("torustap_relay.cfg"); if (f.good()) std::getline(f, init_cfg); }
    start_mode_from_str(init_cfg, false);
    WNDCLASSA wc{}; wc.lpfnWndProc = WndProc; wc.hInstance = hInst; wc.hCursor = LoadCursorA(nullptr, IDC_ARROW); wc.lpszClassName = "TorusTapV31HudRelay"; RegisterClassA(&wc);
    int w = 365, h = 82, sw = GetSystemMetrics(SM_CXSCREEN);
    HWND hwnd = CreateWindowExA(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW, wc.lpszClassName, "TorusTap v3.1 HUD", WS_POPUP, sw - w - 16, 16, w, h, nullptr, nullptr, hInst, nullptr);
    SetLayeredWindowAttributes(hwnd, 0, 220, LWA_ALPHA); ShowWindow(hwnd, SW_SHOW); SetTimer(hwnd, 1, 200, nullptr);
    MSG msg; while (GetMessageA(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    g_hud.running = false; g_hud.worker_stop = true; if (g_worker.joinable()) g_worker.join(); WSACleanup(); timeEndPeriod(1); return 0;
}
