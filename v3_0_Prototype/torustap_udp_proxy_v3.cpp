#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iostream>
#include <iomanip>
#include <cmath>
#include <algorithm>
#include <vector>
#include <thread>
#include <atomic>
#include <chrono>
#include <random>

struct Frame { float raw_ms, gov_ms, base_ms, hold_ms; int state; };

class GoldenV3 {
public:
    static constexpr float PHI = 1.61803399f, P1 = 0.61803399f, P2 = 0.38196601f;
    Frame tick(float raw) {
        if (!cal_) {
            w_.push_back(raw);
            if ((int)w_.size() >= 8) { std::sort(w_.begin(), w_.end()); base_ = w_[4]; cal_ = true; }
            else { float s = 0; for (float v : w_) s += v; base_ = s / w_.size(); }
            p1_ = p2_ = raw;
            return {raw, raw, base_, 0.0f, 0};
        }
        if (raw > base_ * 0.6f && raw < base_ + 18.0f) base_ = 0.02f * raw + 0.98f * base_;
        if (st_ == 0) p1_ = p2_ = raw; else if (st_ == 1) { p2_ = p1_; p1_ = raw; }
        float d1 = raw - p1_, d2 = raw - 2.0f * p1_ + p2_;
        if (st_ >= 2) { p2_ = p1_; p1_ = raw; }
        rot_ *= (d1 * pd_ < 0.0f) ? (P2 * 0.40f) : P1; pd_ = d1;

        float dev = std::fabs(raw - base_);
        float uX0 = (dev - 0.25f * rot_) / 18.0f, uY0 = d1 / 22.0f, uZ = d2 / 22.0f;
        float ang = ((d1 >= 0) ? 1.0f : -1.0f) * 0.42f * (std::sin(0.5f * t1_) - P1 * std::sin(0.5f * t2_));
        float uX = uX0 * std::cos(ang) - uY0 * std::sin(ang), uY = uX0 * std::sin(ang) + uY0 * std::cos(ang);
        float r2 = uX * uX + uY * uY, rE = std::sqrt(r2), dr = (st_ == 0) ? 0.0f : (rE - pr_); pr_ = rE; ++st_;

        float mob = P1 + P2 * std::fabs(std::sin(0.5f * (t1_ - t2_)));
        float p2d = ((r2 / (1.0f + r2 / (PHI * PHI))) + std::fabs(uZ) / (1.0f + P2 * r2)) * mob;
        ind_ = P1 * ind_ + std::max(0.0f, dr) + P2 * std::max(0.0f, uX0);
        float emf = ind_ * std::sqrt(1.0f + rE);

        float lBY = (std::fabs(uY) + 0.85f * uX + 0.30f * std::fabs(uZ)) - 0.65f;
        float rad = std::sqrt(r2 + uZ * uZ);
        bool br = (uX0 > 0.25f && lBY > 0.0f) || (uX0 > 0.35f && rad > 1.15f);

        float out = raw, hold = 0.0f;
        if (br) {
            t1_ += 1.4323945f; t2_ -= 1.4323945f * P1;
            if (t1_ >= 12.5663706f) t1_ -= 12.5663706f; if (t2_ < 0) t2_ += 12.5663706f;
            float ov = std::max(0.0f, lBY) + P2 * std::max(0.0f, rad - 0.95f);
            float gain = std::tanh(0.45f * emf * (p2d + ov));
            float corr = gain * (raw - base_) * 0.92f;
            rot_ = std::fabs(corr);
            out = raw - corr;
            // Если пакет пришёл слишком быстро в слипшейся пачке (raw < base), удерживаем на разницу!
            if (out > raw) hold = std::min(65.0f, out - raw);
        } else {
            rot_ *= P2; ind_ *= P2; t1_ += 0.35f; t2_ -= 0.35f * P1;
            if (t1_ >= 12.5663706f) t1_ -= 12.5663706f; if (t2_ < 0) t2_ += 12.5663706f;
        }
        return {raw, out, base_, hold, br ? 2 : 1};
    }
private:
    std::vector<float> w_; bool cal_ = false;
    float base_ = 50, p1_ = 0, p2_ = 0, pd_ = 0, pr_ = 0, ind_ = 0, rot_ = 0, t1_ = 0, t2_ = 0; int st_ = 0;
};

using Clock = std::chrono::steady_clock;
double ms_since(Clock::time_point t0, Clock::time_point t1) {
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

int main() {
    WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa);

    // Порт 27015: вход прокси | Порт 27016: конечный игровой приёмник
    SOCKET sock_proxy = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    SOCKET sock_sink  = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    SOCKET sock_src   = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

    sockaddr_in addr_proxy{}, addr_sink{};
    addr_proxy.sin_family = AF_INET; addr_proxy.sin_port = htons(27015); inet_pton(AF_INET, "127.0.0.1", &addr_proxy.sin_addr);
    addr_sink.sin_family  = AF_INET; addr_sink.sin_port  = htons(27016); inet_pton(AF_INET, "127.0.0.1", &addr_sink.sin_addr);

    bind(sock_proxy, (sockaddr*)&addr_proxy, sizeof(addr_proxy));
    bind(sock_sink,  (sockaddr*)&addr_sink,  sizeof(addr_sink));

    std::atomic<bool> done{false};
    std::vector<double> rx_times;
    std::vector<double> proxy_in_times;
    int paced_cnt = 0, total_rx = 0;

    // Поток 1: Конечный приёмник (измеряет реальный межпакетный джиттер на выходе)
    std::thread t_sink([&]() {
        char buf[64];
        DWORD tv = 500; setsockopt(sock_sink, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof(tv));
        while (!done ) {
            int n = recvfrom(sock_sink, buf, sizeof(buf), 0, nullptr, nullptr);
            if (n > 0) {
                rx_times.push_back(ms_since(Clock::time_point{}, Clock::now()));
                ++total_rx;
            } else if (done) break;
        }
    });

    // Поток 2: UDP-прокси TorusTap v3.0 (GoldenV3 Pacing Engine)
    std::thread t_proxy([&]() {
        char buf[64];
        GoldenV3 eng;
        DWORD tv = 500; setsockopt(sock_proxy, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof(tv));
        bool has_prev = false;
        Clock::time_point prev_t;
        while (!done ) {
            int n = recvfrom(sock_proxy, buf, sizeof(buf), 0, nullptr, nullptr);
            if (n > 0) {
                auto now = Clock::now();
                proxy_in_times.push_back(ms_since(Clock::time_point{}, now));
                float iat = has_prev ? (float)ms_since(prev_t, now) : 50.0f;
                prev_t = now; has_prev = true;

                Frame f = eng.tick(iat);
                if (f.hold_ms > 0.5f) {
                    ++paced_cnt;
                    std::this_thread::sleep_for(std::chrono::microseconds((int)(f.hold_ms * 1000.0f)));
                }
                sendto(sock_sink, buf, n, 0, (sockaddr*)&addr_sink, sizeof(addr_sink));
            } else if (done) break;
        }
    });

    // Генератор игрового трафика 20 Гц (50 мс) с имитацией заторов и слипшихся пачек ADSL
    std::cout << "=== TorusTap v3.0 Live UDP Pacing Proxy Test (127.0.0.1:27015 -> :27016) ===\n";
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> jitter(-2.0f, 2.0f);

    for (int i = 0; i < 160; ++i) {
        char pkt[16] = "GAME_TICK";
        sendto(sock_src, pkt, sizeof(pkt), 0, (sockaddr*)&addr_proxy, sizeof(addr_proxy));

        int sleep_ms = 50 + (int)jitter(rng);
        // Каждые 25 пакетов имитируем ADSL-затор: задержка 165 мс, а затем 3 пакета слипшейся пачкой по 5 мс!
        if (i >= 15 && i % 25 == 0) sleep_ms = 165;
        else if (i >= 15 && (i % 25 == 1 || i % 25 == 2 || i % 25 == 3)) sleep_ms = 5;

        std::this_thread::sleep_for(std::chrono::milliseconds(std::max(1, sleep_ms)));
    }
    done = true;
    t_proxy.join(); t_sink.join();

    // Подсчёт реального RMS-джиттера интервалов (отклонение от 50.0 мс) на входе и выходе прокси
    double sq_in = 0, sq_out = 0; int cnt = 0;
    for (size_t i = 10; i < std::min(proxy_in_times.size(), rx_times.size()); ++i) {
        double iat_in  = proxy_in_times[i] - proxy_in_times[i - 1];
        double iat_out = rx_times[i] - rx_times[i - 1];
        sq_in  += (iat_in  - 50.0) * (iat_in  - 50.0);
        sq_out += (iat_out - 50.0) * (iat_out - 50.0);
        ++cnt;
    }
    double rms_in = std::sqrt(sq_in / cnt), rms_out = std::sqrt(sq_out / cnt);
    std::cout << std::fixed << std::setprecision(2)
              << "Packets processed: " << cnt << " | Paced bursts: " << paced_cnt << "\n"
              << "Real UDP Inter-Arrival RMS Jitter: " << rms_in << " ms -> " << rms_out << " ms ("
              << 100.0 * (1.0 - rms_out / rms_in) << "% smoother pacing)\n";

    closesocket(sock_src); closesocket(sock_proxy); closesocket(sock_sink);
    WSACleanup();
    return 0;
}

