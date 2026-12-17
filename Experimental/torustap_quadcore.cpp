#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

struct QuadValveCore {
    float prev_raw = 0.0f;
    float feedback_red = 0.0f; // красная дуга возврата на нижний вход
    bool  has_prev = false;
    int   active_pulses = 0;

    float process(float raw_ms, float base_ms, float sigma_a, float sigma_l) {
        if (!has_prev) { prev_raw = raw_ms; has_prev = true; return raw_ms; }

        // Баланс относительно нулевого узла (0) с учётом красной дуги возврата
        float A = (raw_ms - base_ms - 0.25f * feedback_red) / std::max(sigma_a, 1.0f);
        float L = (raw_ms - prev_raw) / std::max(sigma_l, 1.0f);
        prev_raw = raw_ms;

        // Четыре однонаправленных вентиля: A1(+), A2(-), L+, L-
        float A1    = std::max(0.0f,  A);
        float A2    = std::max(0.0f, -A);
        float L_pos = std::max(0.0f,  L);
        float L_neg = std::max(0.0f, -L);

        // Центральное ЯДРО: суммирует перекос по диагональным плечам и обнуляется в узле 0
        float core_drive  = (A1 * L_pos) - (A2 * L_neg);
        float core_damp   = (A1 * L_neg) - (A2 * L_pos);
        float core_energy = std::fabs(core_drive) + 0.5f * std::fabs(core_damp);

        if (core_energy < 0.15f && A1 < 1.0f) {
            feedback_red *= 0.5f;
            return raw_ms;
        }
        ++active_pulses;

        // Импульс ЯДРА и замыкание по красной дуге обратной связи
        float gain = std::tanh(0.45f * core_energy + 0.55f * std::max(0.0f, A1 - 0.8f));
        float correction = gain * (raw_ms - base_ms) * 0.78f + std::tanh(core_drive) * sigma_a * 0.35f;
        feedback_red = correction;

        return std::max(base_ms * 0.92f, raw_ms - correction);
    }
};

int main() {
    std::ifstream in("C:\\Users\\Artem\\TorusTap\\ping_log_holdout.csv");
    if (!in.is_open()) { return 1; }
    std::string line; std::getline(in, line);

    float base1 = 57.0f, base8 = 45.0f;
    QuadValveCore core1, core8;
    double sum_sq_raw = 0.0, sum_sq_core = 0.0;
    float max_raw = 0.0f, max_core = 0.0f;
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
        QuadValveCore& core = (target == "8.8.8.8") ? core8 : core1;
        if (!is_to && raw < base + 18.0f) base = 0.02f * raw + 0.98f * base;

        float filtered = core.process(raw, base, 18.0f, 22.0f);
        sum_sq_raw  += (raw - base) * (raw - base);
        sum_sq_core += (filtered - base) * (filtered - base);
        if (raw > max_raw) max_raw = raw;
        if (filtered > max_core) max_core = filtered;
        ++count;
    }
    double rms_raw  = std::sqrt(sum_sq_raw / std::max(1, count));
    double rms_core = std::sqrt(sum_sq_core / std::max(1, count));
    std::cout << "[2] QUAD-VALVE CORE (A1+, A2-, L+, L-, NODE 0) (N=" << count << "):\n";
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "    RMS: " << rms_raw << " -> " << rms_core << " ms (" << (100.0 * (1.0 - rms_core / rms_raw)) << "%) | Peak: " << max_core << " ms | Pulses (8/1): " << core8.active_pulses << "/" << core1.active_pulses << "\n\n";
    return 0;
}
