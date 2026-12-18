#include <thread>
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <mmsystem.h>
#include <iostream>
#include <iomanip>
#include <cmath>
#include <algorithm>
#include <vector>
#include <atomic>
#include <csignal>
#include <chrono>
#include <string>

static std::atomic<bool> g_run{true};
void on_sig(int) { g_run = false; }

using Clock = std::chrono::steady_clock;
double now_ms() { return std::chrono::duration<double, std::milli>(Clock::now().time_since_epoch()).count(); }

class LensTeslaAeonModulator {
public:
    static constexpr float PHI = 1.61803399f, P1 = 0.61803399f, P2 = 0.38196601f;

    double schedule_release(double t_now, float iat) {
        if (!cal_) {
            w_.push_back(iat);
            if ((int)w_.size() >= 8) {
                std::sort(w_.begin(), w_.end());
                base_ = std::max(5.0f, w_[4]);
                aeon_origin_ = t_now + std::min(120.0, (double)base_ * 1.5);
                cal_ = true;
            }
            p1_ = p2_ = iat;
            return t_now;
        }

        if (iat > base_ * 0.7f && iat < base_ + 15.0f) base_ = 0.02f * iat + 0.98f * base_;
        float d1 = iat - p1_; p1_ = iat;

        float dev = std::max(0.0f, iat - base_);
        float uX = (dev - 0.25f * rot_) / 18.0f, uY = d1 / 22.0f;
        float r2 = uX * uX + uY * uY, rE = std::sqrt(r2);
        ind_ = P1 * ind_ + std::max(0.0f, rE) + P2 * uX;
        bool br = (uX > 0.20f && (uY + 0.85f * uX) > 0.65f);

        float mod_shift = 0.0f;
        if (br) {
            ++breaches_;
            float lens_focus = (r2 / (1.0f + r2 / (PHI * PHI))) * PHI;
            t1_ += 1.432f; t2_ -= 1.432f * P1;
            float tesla_carrier = std::sin(0.5f * t1_) - P1 * std::sin(0.5f * t2_);
            float tesla_Q = 1.0f + 0.42f * lens_focus * std::fabs(tesla_carrier);
            float g = std::tanh(0.45f * ind_ * tesla_Q);
            rot_ = dev * g;
            mod_shift = P2 * tesla_carrier * g * (0.25f * g);
        } else {
            rot_ *= P2; ind_ *= P2;
            t1_ += 0.35f; t2_ -= 0.35f * P1;
        }

        double rel = aeon_origin_ + (aeon_idx_ * (double)base_) + mod_shift;
        ++aeon_idx_;
        // Защита от переполнения буфера при длительном разрыве связи (> 250 мс)
        if (rel < t_now) { aeon_origin_ = t_now + 15.0; aeon_idx_ = 1; rel = t_now; }
        if (rel - t_now > 250.0) { aeon_origin_ -= (rel - t_now - 180.0); rel = t_now + 180.0; }
        return rel;
    }

    bool is_calibrated() const { return cal_; }
    float base() const { return base_; }
    int breaches() const { return breaches_; }

private:
    std::vector<float> w_;
    bool cal_ = false;
    float base_ = 50.0f, p1_ = 50.0f, p2_ = 50.0f, ind_ = 0.0f, rot_ = 0.0f, t1_ = 0.0f, t2_ = 0.0f;
    double aeon_origin_ = 0.0;
    long long aeon_idx_ = 0;
    int breaches_ = 0;
};

int main(int argc, char* argv[]) {
    std::signal(SIGINT, on_sig);
    timeBeginPeriod(1);
    WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa);

    if (argc >= 4) {
        // Боевой режим: torustap_relay_v3.exe <local_port> <remote_ip> <remote_port>
        int lport = std::atoi(argv[1]);
        const char* rip = argv[2];
        int rport = std::atoi(argv[3]);

        SOCKET s_local  = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        SOCKET s_remote = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

        sockaddr_in addr_l{}, addr_r{}, client_addr{};
        addr_l.sin_family = AF_INET; addr_l.sin_port = htons(lport); addr_l.sin_addr.s_addr = INADDR_ANY;
        addr_r.sin_family = AF_INET; addr_r.sin_port = htons(rport); inet_pton(AF_INET, rip, &addr_r.sin_addr);

        if (bind(s_local, (sockaddr*)&addr_l, sizeof(addr_l)) != 0) {
            std::cerr << "Bind failed on port " << lport << "\n"; return 1;
        }

        u_long nb = 1;
        ioctlsocket(s_local, FIONBIO, &nb);
        ioctlsocket(s_remote, FIONBIO, &nb);

        std::cout << "=== TorusTap v3.0 Live UDP Relay Active ===\n"
                  << "Listening on 127.0.0.1:" << lport << " -> Forwarding to " << rip << ":" << rport << "\n"
                  << "Point your game/VoIP client to 127.0.0.1:" << lport << " (Ctrl+C to stop)\n";

        LensTeslaAeonModulator mod;
        bool has_client = false;
        int client_len = sizeof(client_addr);
        double last_rx = 0;
        char buf[2048];

        while (g_run) {
            // 1. Клиент -> Сервер (мгновенный транзит)
            int n1 = recvfrom(s_local, buf, sizeof(buf), 0, (sockaddr*)&client_addr, &client_len);
            if (n1 > 0) {
                has_client = true;
                sendto(s_remote, buf, n1, 0, (sockaddr*)&addr_r, sizeof(addr_r));
            }
            // 2. Сервер -> Линза/Тесла/Эон -> Клиент
            int n2 = recvfrom(s_remote, buf, sizeof(buf), 0, nullptr, nullptr);
            if (n2 > 0 && has_client) {
                double t = now_ms();
                float iat = (last_rx > 0) ? (float)(t - last_rx) : 50.0f;
                last_rx = t;
                double rel = mod.schedule_release(t, iat);
                double wait = rel - now_ms();
                if (wait > 0.5) std::this_thread::sleep_for(std::chrono::microseconds((int)(wait * 1000.0)));
                sendto(s_local, buf, n2, 0, (sockaddr*)&client_addr, client_len);
            }
            if (n1 <= 0 && n2 <= 0) Sleep(1);
        }
        closesocket(s_local); closesocket(s_remote);
    } else {
        // Живой внешний тест через реальный DNS-сервер 1.1.1.1:53 (60 реальных UDP-пакетов по ADSL)
        std::cout << std::fixed << std::setprecision(2)
                  << "=== TorusTap v3.0 Live External UDP Test (1.1.1.1:53 over ADSL) ===\n"
                  << "Usage for games/VoIP: torustap_relay_v3.exe <local_port> <server_ip> <server_port>\n\n";

        SOCKET s_ext = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        sockaddr_in dst{}; dst.sin_family = AF_INET; dst.sin_port = htons(53); inet_pton(AF_INET, "1.1.1.1", &dst.sin_addr);
        DWORD tv = 400; setsockopt(s_ext, SOL_SOCKET, SO_RCVTIMEO, (char*)&tv, sizeof(tv));

        // Минимальный валидный UDP DNS-запрос (A-запись для example.com)
        unsigned char dns_q[] = {
            0x12,0x34, 0x01,0x00, 0x00,0x01, 0x00,0x00, 0x00,0x00, 0x00,0x00,
            0x07,'e','x','a','m','p','l','e', 0x03,'c','o','m', 0x00, 0x00,0x01, 0x00,0x01
        };

        LensTeslaAeonModulator mod;
        std::vector<double> t_in, t_out;
        double start_t = now_ms(), last_in = 0;

        for (int i = 0; i < 60 && g_run; ++i) {
            double target_send = start_t + i * 50.0;
            double sl = target_send - now_ms();
            if (sl > 0.5) std::this_thread::sleep_for(std::chrono::microseconds((int)(sl * 1000.0)));

            sendto(s_ext, (char*)dns_q, sizeof(dns_q), 0, (sockaddr*)&dst, sizeof(dst));
            char resp[512];
            int r = recvfrom(s_ext, resp, sizeof(resp), 0, nullptr, nullptr);
            if (r > 0) {
                double t = now_ms();
                t_in.push_back(t);
                float iat = (last_in > 0) ? (float)(t - last_in) : 50.0f;
                last_in = t;
                double rel = mod.schedule_release(t, iat);
                double wait = rel - now_ms();
                if (wait > 0.5) std::this_thread::sleep_for(std::chrono::microseconds((int)(wait * 1000.0)));
                t_out.push_back(now_ms());
            }
        }
        closesocket(s_ext);

        if (t_out.size() > 12) {
            double sq_in = 0, sq_out = 0; int cnt = 0;
            for (size_t i = 10; i < t_out.size(); ++i) {
                double di = (t_in[i] - t_in[i-1]) - 50.0, do_ = (t_out[i] - t_out[i-1]) - 50.0;
                sq_in += di * di; sq_out += do_ * do_; ++cnt;
            }
            double ri = std::sqrt(sq_in / cnt), ro = std::sqrt(sq_out / cnt);
            std::cout << "Live External Packets: " << cnt << " | Calibrated Base: " << mod.base()
                      << " ms | Barrier Hits: " << mod.breaches() << "\n"
                      << "External ADSL UDP Inter-Arrival RMS Jitter: " << ri << " ms -> " << ro
                      << " ms (-" << 100.0 * (1.0 - ro / ri) << "%)\n";
        }
    }

    WSACleanup();
    timeEndPeriod(1);
    return 0;
}

