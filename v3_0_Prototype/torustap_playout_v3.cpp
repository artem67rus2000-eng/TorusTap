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
#include <thread>
#include <atomic>
#include <chrono>
#include <random>

using Clock = std::chrono::steady_clock;
double now_ms() { return std::chrono::duration<double, std::milli>(Clock::now().time_since_epoch()).count(); }

int main() {
    timeBeginPeriod(1);
    WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa);
    SOCKET sp = socket(AF_INET, SOCK_DGRAM, 0), sk = socket(AF_INET, SOCK_DGRAM, 0), ss = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in ap{}, ak{};
    ap.sin_family = AF_INET; ap.sin_port = htons(27015); inet_pton(AF_INET, "127.0.0.1", &ap.sin_addr);
    ak.sin_family = AF_INET; ak.sin_port = htons(27016); inet_pton(AF_INET, "127.0.0.1", &ak.sin_addr);
    bind(sp, (sockaddr*)&ap, sizeof(ap)); bind(sk, (sockaddr*)&ak, sizeof(ak));

    std::atomic<bool> done{false};
    std::vector<double> t_in, t_out;
    const float PHI = 1.61803399f, P1 = 0.61803399f, P2 = 0.38196601f;

    std::thread th_sk([&]() {
        char b[32]; DWORD tv = 300; setsockopt(sk, SOL_SOCKET, SO_RCVTIMEO, (char*)&tv, sizeof(tv));
        while (!done || t_out.size() < t_in.size()) {
            if (recvfrom(sk, b, sizeof(b), 0, 0, 0) > 0) t_out.push_back(now_ms());
            else if (done) break;
        }
    });

    std::thread th_pr([&]() {
        char b[32]; DWORD tv = 300; setsockopt(sp, SOL_SOCKET, SO_RCVTIMEO, (char*)&tv, sizeof(tv));
        double last_in = 0, slot_ms = 0, buf_ms = 15.0;
        float ind = 0, rot = 0, t1 = 0, t2 = 0, p1 = 50.0f;
        while (!done || t_in.size() < 160) {
            int n = recvfrom(sp, b, sizeof(b), 0, 0, 0);
            if (n > 0) {
                double t = now_ms();
                t_in.push_back(t);
                float iat = (last_in > 0) ? (float)(t - last_in) : 50.0f;
                last_in = t;

                // Детектор барьера GoldenV3 + башня Теслы (0.42)
                float dev = std::max(0.0f, iat - 50.0f), d1 = iat - p1; p1 = iat;
                float uX = (dev - 0.25f * rot) / 18.0f, uY = d1 / 22.0f;
                float rE = std::hypot(uX, uY);
                ind = P1 * ind + std::max(0.0f, rE) + P2 * uX;
                bool br = (uX > 0.20f && (uY + 0.85f * uX) > 0.65f);
                if (br) {
                    t1 += 1.432f; t2 -= 1.432f * P1;
                    float tesla = 1.0f + 0.42f * std::fabs(std::sin(0.5f * t1) - P1 * std::sin(0.5f * t2));
                    float g = std::tanh(0.45f * ind * tesla * (rE + 0.5f));
                    buf_ms = std::min(125.0, std::max(buf_ms, (double)(dev * g * 0.95f + 15.0f)));
                    rot = dev * g;
                } else {
                    buf_ms = 15.0 + (buf_ms - 15.0) * 0.96;
                    rot *= P2; ind *= P2;
                }

                // Адаптивный Playout-слот (выпуск строго по сетке 50 мс)
                if (slot_ms == 0) slot_ms = t + buf_ms;
                else slot_ms = std::max(t + 1.0, slot_ms + 50.0);

                double wait = slot_ms - now_ms();
                if (wait > 0.5) std::this_thread::sleep_for(std::chrono::microseconds((int)(wait * 1000.0)));
                sendto(sk, b, n, 0, (sockaddr*)&ak, sizeof(ak));
            } else if (done) break;
        }
    });

    std::mt19937 rng(42); std::uniform_real_distribution<float> jit(-2.0f, 2.0f);
    for (int i = 0; i < 160; ++i) {
        sendto(ss, "PKT", 3, 0, (sockaddr*)&ap, sizeof(ap));
        int sl = 50 + (int)jit(rng);
        if (i >= 15 && i % 25 == 0) sl = 165;
        else if (i >= 15 && (i % 25 >= 1 && i % 25 <= 3)) sl = 5;
        std::this_thread::sleep_for(std::chrono::milliseconds(std::max(1, sl)));
    }
    done = true; th_pr.join(); th_sk.join();

    double sq_in = 0, sq_out = 0; int cnt = 0;
    for (size_t i = 10; i < std::min(t_in.size(), t_out.size()); ++i) {
        double di = (t_in[i] - t_in[i-1]) - 50.0, do_ = (t_out[i] - t_out[i-1]) - 50.0;
        sq_in += di * di; sq_out += do_ * do_; ++cnt;
    }
    double ri = std::sqrt(sq_in / cnt), ro = std::sqrt(sq_out / cnt);
    std::cout << std::fixed << std::setprecision(2)
              << "=== TorusTap v3.0 Adaptive Playout + Tesla Resonance ===\n"
              << "Packets: " << cnt << " | Real UDP RMS Jitter: " << ri << " ms -> " << ro
              << " ms (-" << 100.0 * (1.0 - ro / ri) << "% smoother UDP)\n";
    closesocket(ss); closesocket(sp); closesocket(sk); WSACleanup(); timeEndPeriod(1);
    return 0;
}
