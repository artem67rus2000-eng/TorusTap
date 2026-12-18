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

#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "ws2_32.lib")

static std::atomic<bool> g_running{true};
void handle_sigint(int) { g_running = false; }

struct TelemetryFrame {
    float raw_ms;
    float gov_ms;
    float base_ms;
    float back_emf;
    float flow_core;   // 61.8% поток в ЯДРО
    float flow_rotor;  // 38.2% донный сброс к B1
    bool  breach;
};

class GoldenV3Engine {
public:
    static constexpr float PHI      = 1.61803399f;
    static constexpr float INV_PHI  = 0.61803399f;
    static constexpr float INV_PHI2 = 0.38196601f;

    explicit GoldenV3Engine(float init_base) : base_(init_base) {}

    TelemetryFrame tick(float raw, bool is_timeout) {
        if (!is_timeout && raw < base_ + 18.0f) {
            base_ = 0.02f * raw + 0.98f * base_;
        }

        if (step_ == 0) { p1_ = p2_ = raw; }
        else if (step_ == 1) { p2_ = p1_; p1_ = raw; }
        float d1 = raw - p1_;
        float d2 = raw - 2.0f * p1_ + p2_;
        if (step_ >= 2) { p2_ = p1_; p1_ = raw; }

        rotor_B1_ *= (d1 * pd_ < 0.0f) ? (INV_PHI2 * 0.40f) : INV_PHI;
        pd_ = d1;

        float uX0 = (raw - base_ - 0.25f * rotor_B1_) / 18.0f;
        float uY0 = d1 / 22.0f;
        float uZ  = d2 / 22.0f;

        // 1. Встречные катушки A1(+) и A2(-) с несоизмеримыми частотами 1 : phi^-1
        float lobe_dir = (uX0 >= 0.0f) ? 1.0f : -1.0f;
        float beat_ang = lobe_dir * 0.26f * (std::sin(0.5f * theta_A1_) - INV_PHI * std::sin(0.5f * theta_A2_));
        float cR = std::cos(beat_ang), sR = std::sin(beat_ang);
        float uX = uX0 * cR - uY0 * sR;
        float uY = uX0 * sR + uY0 * cR;

        float r2_2D = uX * uX + uY * uY;
        float rE = std::sqrt(r2_2D);
        float drE = (step_ == 0) ? 0.0f : (rE - prev_rE_);
        prev_rE_ = rE;
        ++step_;

        // 2. Пересечение петли Уиллмора и ленты Мёбиуса в золотой пропорции
        float mobius_flux = INV_PHI + INV_PHI2 * std::fabs(std::sin(0.5f * (theta_A1_ - theta_A2_)));
        float perelman_2D = ((r2_2D / (1.0f + r2_2D / (PHI * PHI))) + std::fabs(uZ) / (1.0f + INV_PHI2 * r2_2D)) * mobius_flux;

        // 3. Обратная индукция (Back-EMF) на барьере B x Y
        float strike = std::max(0.0f, drE) + INV_PHI2 * std::max(0.0f, uX0);
        ind_flux_ = INV_PHI * ind_flux_ + strike;
        float back_emf = ind_flux_ * std::sqrt(1.0f + rE);

        float line_BY = (uY + 0.85f * uX + 0.30f * uZ) - 0.65f;
        float radR = std::sqrt(r2_2D + uZ * uZ);
        bool br = (uX0 > 0.20f && line_BY > 0.0f) || (uX0 > 0.30f && radR > 1.15f);

        float out = raw;
        float core_direct = 0.0f;
        float bottom_arc  = 0.0f;

        if (br) {
            float omega = 1.4323945f;
            theta_A1_ += omega;
            theta_A2_ -= omega * INV_PHI;
            if (theta_A1_ >= 12.5663706f) theta_A1_ -= 12.5663706f;
            if (theta_A2_ < 0.0f)         theta_A2_ += 12.5663706f;

            float ov = std::max(0.0f, line_BY) + INV_PHI2 * std::max(0.0f, radR - 0.95f);
            float gain = std::tanh(0.45f * back_emf * (perelman_2D + ov));

            float total_corr = gain * (raw - base_) * 0.92f;
            core_direct = total_corr * INV_PHI;  // 61.8% в ЯДРО
            bottom_arc  = total_corr * INV_PHI2; // 38.2% донный возврат к ротору B1

            rotor_B1_ = total_corr;
            out = std::max(base_ * 0.92f, raw - (core_direct + bottom_arc));
        } else {
            // Ламинарный байпас Node 0
            rotor_B1_ *= INV_PHI2;
            ind_flux_ *= INV_PHI2;
            theta_A1_ += 0.35f;
            theta_A2_ -= 0.35f * INV_PHI;
            if (theta_A1_ >= 12.5663706f) theta_A1_ -= 12.5663706f;
            if (theta_A2_ < 0.0f)         theta_A2_ += 12.5663706f;
        }

        return {raw, out, base_, back_emf, core_direct, bottom_arc, br};
    }

private:
    float base_;
    float p1_ = 0.0f, p2_ = 0.0f, pd_ = 0.0f;
    float prev_rE_ = 0.0f, ind_flux_ = 0.0f, rotor_B1_ = 0.0f;
    float theta_A1_ = 0.0f, theta_A2_ = 0.0f;
    int   step_ = 0;
};

int main(int argc, char* argv[]) {
    std::signal(SIGINT, handle_sigint);

    int interval_ms = (argc > 1) ? std::max(50, std::atoi(argv[1])) : 250; // по умолчанию 4 Гц (250 мс)
    int max_ticks   = (argc > 2) ? std::atoi(argv[2]) : 120;               // 120 тактов (~30 сек) или 0 = бесконечно

    HANDLE hIcmp = IcmpCreateFile();
    if (hIcmp == INVALID_HANDLE_VALUE) {
        std::cerr << "IcmpCreateFile failed\n";
        return 1;
    }

    const char* targets[2] = {"8.8.8.8", "1.1.1.1"};
    unsigned long ip_addrs[2];
    inet_pton(AF_INET, targets[0], &ip_addrs[0]);
    inet_pton(AF_INET, targets[1], &ip_addrs[1]);

    char send_buf[32] = "TorusTapV3";
    DWORD reply_size = sizeof(ICMP_ECHO_REPLY) + sizeof(send_buf) + 8;
    std::string reply_buf(reply_size, '\0');

    GoldenV3Engine engines[2] = {GoldenV3Engine(45.0f), GoldenV3Engine(55.0f)};

    std::ofstream log("C:\\Users\\Artem\\TorusTap\\v3_0_Prototype\\live_daemon_v3.csv");
    log << "tick,target,raw_ms,gov_ms,base_ms,back_emf,core_61_8,rotor_38_2,mode\n";

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "=== TorusTap v3.0 Live Background Governor (Interval: " << interval_ms
              << " ms | Ctrl+C to stop) ===\n";

    double sq_raw = 0.0, sq_gov = 0.0;
    int active_cnt = 0, tick = 0;

    while (g_running && (max_ticks == 0 || tick < max_ticks)) {
        int ch = tick % 2;
        DWORD dwRet = IcmpSendEcho(hIcmp, ip_addrs[ch], send_buf, sizeof(send_buf),
                                   nullptr, &reply_buf[0], reply_size, 400);

        bool is_to = true;
        float raw_ms = 250.0f;
        if (dwRet != 0) {
            auto* rep = reinterpret_cast<ICMP_ECHO_REPLY*>(&reply_buf[0]);
            if (rep->Status == IP_SUCCESS && rep->RoundTripTime <= 400) {
                is_to = false;
                raw_ms = static_cast<float>(rep->RoundTripTime);
            }
        }

        TelemetryFrame f = engines[ch].tick(raw_ms, is_to);
        sq_raw += (f.raw_ms - f.base_ms) * (f.raw_ms - f.base_ms);
        sq_gov += (f.gov_ms - f.base_ms) * (f.gov_ms - f.base_ms);
        if (f.breach) ++active_cnt;
        ++tick;

        log << tick << "," << targets[ch] << "," << f.raw_ms << "," << f.gov_ms << ","
            << f.base_ms << "," << f.back_emf << "," << f.flow_core << "," << f.flow_rotor << ","
            << (f.breach ? "CORE_BY" : "NODE0_BYPASS") << "\n";

        if (tick % 10 == 0 || f.breach) {
            double rms_r = std::sqrt(sq_raw / tick);
            double rms_g = std::sqrt(sq_gov / tick);
            double red   = (rms_r > 1e-5) ? (100.0 * (1.0 - rms_g / rms_r)) : 0.0;
            std::cout << "[" << std::setw(3) << tick << "] " << targets[ch]
                      << " | Raw: " << std::setw(6) << f.raw_ms << " -> Gov: " << std::setw(6) << f.gov_ms << " ms"
                      << " | Mode: " << (f.breach ? "CORE(61.8/38.2)" : "NODE0_LAMINAR  ")
                      << " | Live RMS: -" << red << "%\n";
        }

        Sleep(interval_ms);
    }

    double final_r = std::sqrt(sq_raw / std::max(1, tick));
    double final_g = std::sqrt(sq_gov / std::max(1, tick));
    std::cout << "\n=== Session Summary (" << tick << " live ticks) ===\n"
              << "Live RMS Jitter: " << final_r << " -> " << final_g << " ms ("
              << (final_r > 1e-5 ? 100.0 * (1.0 - final_g / final_r) : 0.0) << "%)"
              << " | Core Activations: " << active_cnt << "/" << tick << "\n"
              << "Telemetry saved to: v3_0_Prototype\\live_daemon_v3.csv\n";

    IcmpCloseHandle(hIcmp);
    return 0;
}
