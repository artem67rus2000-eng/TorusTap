#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

struct LemniscateDetector {
    float theta = 0.0f;
    float prev_raw = 0.0f;
    bool  has_prev = false;
    int   orbit_breaks = 0;

    float process(float raw_ms, float base_ms, float sigma_a, float sigma_l, float dt) {
        if (!has_prev) { prev_raw = raw_ms; has_prev = true; return raw_ms; }
        float A = (raw_ms - base_ms) / std::max(sigma_a, 1.0f);
        float L = (raw_ms - prev_raw) / std::max(sigma_l, 1.0f);
        prev_raw = raw_ms;

        float A2 = A * A;
        float eps = (L * L) - 4.0f * A2 * (1.0f - A2);

        float speed = (eps > 0.0f) ? 2.25f : 0.75f;
        theta += speed * dt;
        if (theta >= 6.2831853f) theta -= 6.2831853f;

        if (eps <= 0.0f && std::fabs(A) < 1.2f) return raw_ms;
        ++orbit_breaks;

        float gate = std::tanh(std::max(eps, 0.0f) * 0.25f + std::max(std::fabs(A) - 1.0f, 0.0f) * 0.5f);
        float c_th = std::fabs(std::cos(theta));
        float s_th = std::fabs(std::sin(theta));
        float quad_sign = (A * L >= 0.0f) ? 1.0f : -1.0f;

        float u_ctrl = gate * (0.68f * A * c_th + 0.22f * quad_sign * L * s_th);
        return std::max(base_ms * 0.92f, raw_ms - u_ctrl * sigma_a);
    }
};

int main() {
    std::ifstream in("C:\\Users\\Artem\\TorusTap\\ping_log_holdout.csv");
    if (!in.is_open()) { std::cout << "ping_log_holdout.csv не найден!\n"; return 1; }
    std::string line; std::getline(in, line);

    float base1 = 57.0f, base8 = 45.0f;
    LemniscateDetector det1, det8;
    double sum_sq_raw = 0.0, sum_sq_lem = 0.0;
    float max_raw = 0.0f, max_lem = 0.0f;
    int count = 0;

    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string idx_s, ts_s, target, lat_s, status;
        std::getline(ss, idx_s, ','); std::getline(ss, ts_s, ',');
        std::getline(ss, target, ','); std::getline(ss, lat_s, ','); std::getline(ss, status, ',');
        if (target.empty() || lat_s.empty()) continue;

        bool is_to = (status.find("OK") == std::string::npos);
        float raw = is_to ? 250.0f : std::stof(lat_s);
        float& base = (target == "8.8.8.8") ? base8 : base1;
        LemniscateDetector& det = (target == "8.8.8.8") ? det8 : det1;
        if (!is_to && raw < base + 18.0f) base = 0.02f * raw + 0.98f * base;

        float filtered = det.process(raw, base, 18.0f, 22.0f, 1.0f);
        sum_sq_raw += (raw - base) * (raw - base);
        sum_sq_lem += (filtered - base) * (filtered - base);
        if (raw > max_raw) max_raw = raw;
        if (filtered > max_lem) max_lem = filtered;
        ++count;
    }
    double rms_raw = std::sqrt(sum_sq_raw / std::max(1, count));
    double rms_lem = std::sqrt(sum_sq_lem / std::max(1, count));
    std::cout << "\n[1] LEMNISCATE IMPLICIT DETECTOR (N=" << count << "):\n";
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "    RMS: " << rms_raw << " -> " << rms_lem << " ms (" << (100.0 * (1.0 - rms_lem / rms_raw)) << "%) | Peak: " << max_lem << " ms\n";
    return 0;
}
