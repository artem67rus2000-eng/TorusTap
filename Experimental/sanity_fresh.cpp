#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

struct FullMobiusQuadCore {
    float theta_4pi = 0.0f, prev_raw = 0.0f, prev_delta = 0.0f, feedback_red = 0.0f;
    bool has_prev = false;
    int active_pulses = 0;

    float process(float raw_ms, float base_ms, float sigma_a, float sigma_l, float dt) {
        if (!has_prev) { prev_raw = raw_ms; has_prev = true; return raw_ms; }
        float delta = raw_ms - prev_raw;
        feedback_red *= (delta * prev_delta < 0.0f) ? 0.15f : 0.45f;
        prev_delta = delta;

        float A = (raw_ms - base_ms - 0.25f * feedback_red) / std::max(sigma_a, 1.0f);
        float L = delta / std::max(sigma_l, 1.0f);
        prev_raw = raw_ms;

        float A1 = std::max(0.0f, A), A2 = std::max(0.0f, -A);
        float L_pos = std::max(0.0f, L), L_neg = std::max(0.0f, -L);
        float core_drive = (A1 * L_pos) - (A2 * L_neg);
        float core_damp  = (A1 * L_neg) - (A2 * L_pos);
        float core_energy = std::fabs(core_drive) + 0.5f * std::fabs(core_damp);

        if (core_energy < 0.15f && A1 < 1.0f) {
            feedback_red = 0.0f;
            theta_4pi += 0.35f * dt;
            if (theta_4pi >= 12.5663706f) theta_4pi -= 12.5663706f;
            return raw_ms;
        }
        ++active_pulses;
        theta_4pi += 1.4323945f * dt;
        if (theta_4pi >= 12.5663706f) theta_4pi -= 12.5663706f;

        float mobius_mod = 0.85f + 0.30f * std::fabs(std::sin(0.5f * theta_4pi));
        float gain = std::tanh((0.45f * core_energy + 0.55f * std::max(0.0f, A1 - 0.8f)) * mobius_mod);
        float correction = gain * (raw_ms - base_ms) * 0.82f + std::tanh(core_drive) * sigma_a * 0.35f;
        feedback_red = correction;
        return std::max(base_ms * 0.92f, raw_ms - correction);
    }
};

int main() {
    std::ifstream in("C:\\Users\\Artem\\TorusTap\\ping_log_fresh.csv");
    std::string line; std::getline(in, line);

    float base1 = 55.0f, base8 = 43.0f;
    FullMobiusQuadCore sys1, sys8;
    std::vector<float> live_8, live_1;
    int total = 0, timeouts = 0, spike_over_400 = 0;
    float max_live = 0.0f;

    double sq_raw_1 = 0, sq_flt_1 = 0, sq_raw_2 = 0, sq_flt_2 = 0;
    int n1 = 0, n2 = 0;

    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string idx_s, ts_s, target, lat_s, status;
        std::getline(ss, idx_s, ','); std::getline(ss, ts_s, ',');
        std::getline(ss, target, ','); std::getline(ss, lat_s, ','); std::getline(ss, status, ',');
        if (target.empty() || lat_s.empty()) continue;

        float lat = std::stof(lat_s);
        bool is_to = (status.find("OK") == std::string::npos);
        if (status == "TIMEOUT") ++timeouts;
        if (status == "TIMEOUT_SPIKE") ++spike_over_400;
        if (!is_to) {
            if (lat > max_live) max_live = lat;
            if (target == "8.8.8.8") live_8.push_back(lat); else live_1.push_back(lat);
        }

        float raw = is_to ? 250.0f : lat;
        float& base = (target == "8.8.8.8") ? base8 : base1;
        FullMobiusQuadCore& sys = (target == "8.8.8.8") ? sys8 : sys1;
        if (!is_to && raw < base + 18.0f) base = 0.02f * raw + 0.98f * base;

        float flt = sys.process(raw, base, 18.0f, 22.0f, 1.0f);
        if (total < 300) {
            sq_raw_1 += (raw - base) * (raw - base);
            sq_flt_1 += (flt - base) * (flt - base);
            ++n1;
        } else {
            sq_raw_2 += (raw - base) * (raw - base);
            sq_flt_2 += (flt - base) * (flt - base);
            ++n2;
        }
        ++total;
    }

    std::sort(live_8.begin(), live_8.end());
    std::sort(live_1.begin(), live_1.end());
    float med8 = live_8[live_8.size() / 2];
    float med1 = live_1[live_1.size() / 2];

    double rms_r1 = std::sqrt(sq_raw_1 / n1), rms_f1 = std::sqrt(sq_flt_1 / n1);
    double rms_r2 = std::sqrt(sq_raw_2 / n2), rms_f2 = std::sqrt(sq_flt_2 / n2);

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "\n=== SECTION 2.2 & 2.3 SANITY + PHASE DRIFT CHECK ===\n";
    std::cout << "Total probes: " << total << " | Timeouts (>4000ms): " << timeouts << " (" << (100.0 * timeouts / total) << "%) | Spikes >400ms: " << spike_over_400 << "\n";
    std::cout << "Max live RTT (<=400ms): " << max_live << " ms | Live Medians (8.8.8.8 / 1.1.1.1): " << med8 << " / " << med1 << " ms\n";
    std::cout << "First 5 min  (0-5m):  RMS " << rms_r1 << " -> " << rms_f1 << " ms (" << (100.0 * (1.0 - rms_f1 / rms_r1)) << "%)\n";
    std::cout << "Second 5 min (5-10m): RMS " << rms_r2 << " -> " << rms_f2 << " ms (" << (100.0 * (1.0 - rms_f2 / rms_r2)) << "%)\n";
    return 0;
}
