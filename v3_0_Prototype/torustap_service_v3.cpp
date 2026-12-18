#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <fstream>
#include <iomanip>
#include <cmath>
#include <algorithm>
#include <atomic>
#include <csignal>
#include <string>
#include <vector>

static std::atomic<bool> g_running{true};
void handle_sigint(int) { g_running = false; }
struct Frame { float raw_ms, gov_ms, base_ms, emf, c61, r38; int state; };

class GoldenV3 {
public:
    static constexpr float PHI = 1.61803399f, P1 = 0.61803399f, P2 = 0.38196601f;
    Frame tick(float raw, bool to) {
        if (!cal_) {
            if (!to) {
                w_.push_back(raw);
                if ((int)w_.size() >= 5) { std::sort(w_.begin(), w_.end()); base_ = w_[2]; cal_ = true; }
                else { float s = 0; for (float v : w_) s += v; base_ = s / w_.size(); }
            }
            p1_ = p2_ = to ? base_ : raw;
            return {raw, raw, base_, 0, 0, 0, 0};
        }
        if (!to && raw < base_ + 18.0f) base_ = 0.02f * raw + 0.98f * base_;
        if (st_ == 0) p1_ = p2_ = raw; else if (st_ == 1) { p2_ = p1_; p1_ = raw; }
        float d1 = raw - p1_, d2 = raw - 2.0f * p1_ + p2_;
        if (st_ >= 2) { p2_ = p1_; p1_ = raw; }
        rot_ *= (d1 * pd_ < 0.0f) ? (P2 * 0.40f) : P1; pd_ = d1;
        float uX0 = (raw - base_ - 0.25f * rot_) / 18.0f, uY0 = d1 / 22.0f, uZ = d2 / 22.0f;
        float ang = ((uX0 >= 0) ? 1.0f : -1.0f) * 0.26f * (std::sin(0.5f * t1_) - P1 * std::sin(0.5f * t2_));
        float uX = uX0 * std::cos(ang) - uY0 * std::sin(ang), uY = uX0 * std::sin(ang) + uY0 * std::cos(ang);
        float r2 = uX * uX + uY * uY, rE = std::sqrt(r2), dr = (st_ == 0) ? 0.0f : (rE - pr_); pr_ = rE; ++st_;
        float mob = P1 + P2 * std::fabs(std::sin(0.5f * (t1_ - t2_)));
        float p2d = ((r2 / (1.0f + r2 / (PHI * PHI))) + std::fabs(uZ) / (1.0f + P2 * r2)) * mob;
        ind_ = P1 * ind_ + std::max(0.0f, dr) + P2 * std::max(0.0f, uX0);
        float emf = ind_ * std::sqrt(1.0f + rE);
        float lBY = (uY + 0.85f * uX + 0.30f * uZ) - 0.65f, rad = std::sqrt(r2 + uZ * uZ);
        bool br = (uX0 > 0.20f && lBY > 0.0f) || (uX0 > 0.30f && rad > 1.15f);
        float out = raw, c1 = 0, c2 = 0;
        if (br) {
            t1_ += 1.4323945f; t2_ -= 1.4323945f * P1;
            if (t1_ >= 12.5663706f) t1_ -= 12.5663706f; if (t2_ < 0) t2_ += 12.5663706f;
            float ov = std::max(0.0f, lBY) + P2 * std::max(0.0f, rad - 0.95f);
            float corr = std::tanh(0.45f * emf * (p2d + ov)) * (raw - base_) * 0.92f;
            c1 = corr * P1; c2 = corr * P2; rot_ = corr; out = std::max(base_ * 0.92f, raw - corr);
        } else {
            rot_ *= P2; ind_ *= P2; t1_ += 0.35f; t2_ -= 0.35f * P1;
            if (t1_ >= 12.5663706f) t1_ -= 12.5663706f; if (t2_ < 0) t2_ += 12.5663706f;
        }
        return {raw, out, base_, emf, c1, c2, br ? 2 : 1};
    }
private:
    std::vector<float> w_; bool cal_ = false;
    float base_ = 50, p1_ = 0, p2_ = 0, pd_ = 0, pr_ = 0, ind_ = 0, rot_ = 0, t1_ = 0, t2_ = 0; int st_ = 0;
};

int main() {
    std::signal(SIGINT, handle_sigint);
    HANDLE h = IcmpCreateFile();
    const char* tg[2] = {"8.8.8.8", "1.1.1.1"}; unsigned long ip[2];
    inet_pton(AF_INET, tg[0], &ip[0]); inet_pton(AF_INET, tg[1], &ip[1]);
    char sb[32] = "TorusTapV3"; DWORD rsz = sizeof(ICMP_ECHO_REPLY) + 40; std::string rb(rsz, '\0');
    GoldenV3 eng[2];
    std::ofstream log("C:\\Users\\Artem\\TorusTap\\v3_0_Prototype\\live_service_v3.csv");
    log << "tick,target,raw_ms,gov_ms,base_ms,emf,core_61_8,rotor_38_2,mode\n";
    std::cout << std::fixed << std::setprecision(2) << "=== TorusTap v3.0 Auto-Calibrated Service (4 Hz) ===\n";
    double sqR = 0, sqG = 0; int act = 0, ev = 0, tk = 0;
    while (g_running && tk < 120) {
        int ch = tk % 2;
        DWORD ret = IcmpSendEcho(h, ip[ch], sb, 32, nullptr, &rb[0], rsz, 400);
        bool to = true; float raw = 250.0f;
        if (ret != 0) { auto* r = (ICMP_ECHO_REPLY*)&rb[0]; if (r->Status == IP_SUCCESS && r->RoundTripTime <= 400) { to = false; raw = (float)r->RoundTripTime; } }
        auto f = eng[ch].tick(raw, to); ++tk;
        const char* ms = (f.state == 0) ? "CALIBRATING    " : (f.state == 2 ? "CORE(61.8/38.2)" : "NODE0_LAMINAR  ");
        if (f.state > 0) { sqR += (f.raw_ms - f.base_ms)*(f.raw_ms - f.base_ms); sqG += (f.gov_ms - f.base_ms)*(f.gov_ms - f.base_ms); if (f.state == 2) ++act; ++ev; }
        log << tk << "," << tg[ch] << "," << f.raw_ms << "," << f.gov_ms << "," << f.base_ms << "," << f.emf << "," << f.c61 << "," << f.r38 << "," << ms << "\n";
        if (tk <= 12 || tk % 10 == 0 || f.state == 2) {
            double rR = ev ? std::sqrt(sqR/ev) : 0, rG = ev ? std::sqrt(sqG/ev) : 0;
            std::cout << "[" << std::setw(3) << tk << "] " << tg[ch] << " | Raw:" << std::setw(6) << f.raw_ms << " -> Gov:" << std::setw(6) << f.gov_ms << " (Base:" << std::setw(5) << f.base_ms << ") | " << ms << " | RMS: -" << (rR > 1e-5 ? 100*(1-rG/rR) : 0) << "%\n";
        }
        Sleep(250);
    }
    double fR = ev ? std::sqrt(sqR/ev) : 0, fG = ev ? std::sqrt(sqG/ev) : 0;
    std::cout << "\nSummary (" << ev << " ticks): RMS " << fR << " -> " << fG << " ms (-" << (fR > 1e-5 ? 100*(1-fG/fR) : 0) << "%) | Core: " << act << "/" << ev << "\n";
    IcmpCloseHandle(h); return 0;
}
