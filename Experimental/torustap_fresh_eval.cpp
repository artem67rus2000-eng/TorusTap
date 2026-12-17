#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

struct FullMobiusQuadCore {
    float theta_4pi = 0.0f;
    float prev_raw = 0.0f;
    float prev_delta = 0.0f;
    float feedback_red = 0.0f;
    bool  has_prev = false;
    int   active_pulses = 0;

    float process(float raw_ms, float base_ms, float sigma_a, float sigma_l, float dt) {
        if (!has_prev) {
            prev_raw = raw_ms;
            has_prev = true;
            return raw_ms;
        }

        float delta = raw_ms - prev_raw;
        // Детектор смены направления: если спайк сменился резким спадом, сбрасываем красную дугу (защита от "пилы")
        if (delta * prev_delta < 0.0f) {
            feedback_red *= 0.15f;
        } else {
            feedback_red *= 0.45f; // плавный decay срока жизни коррекции
        }
        prev_delta = delta;

        float A = (raw_ms - base_ms - 0.25f * feedback_red) / std::max(sigma_a, 1.0f);
        float L = delta / std::max(sigma_l, 1.0f);
        prev_raw = raw_ms;

        float A1    = std::max(0.0f,  A);
        float A2    = std::max(0.0f, -A);
        float L_pos = std::max(0.0f,  L);
        float L_neg = std::max(0.0f, -L);

        float core_drive  = (A1 * L_pos) - (A2 * L_neg);
        float core_damp   = (A1 * L_neg) - (A2 * L_pos);
        float core_energy = std::fabs(core_drive) + 0.5f * std::fabs(core_damp);

        // Замок нулевого узла (Node 0)
        if (core_energy < 0.15f && A1 < 1.0f) {
            feedback_red = 0.0f;
            theta_4pi += 0.35f * dt;
            if (theta_4pi >= 12.5663706f) theta_4pi -= 12.5663706f;
            return raw_ms;
        }

        ++active_pulses;

        theta_4pi += 1.4323945f * dt;
        if (theta_4pi >= 12.5663706f) theta_4pi -= 12.5663706f;

        float s_half = std::fabs(std::sin(0.5f * theta_4pi));
        float mobius_mod = 0.85f + 0.30f * s_half;

        float gain = std::tanh((0.45f * core_energy + 0.55f * std::max(0.0f, A1 - 0.8f)) * mobius_mod);
        float correction = gain * (raw_ms - base_ms) * 0.82f + std::tanh(core_drive) * sigma_a * 0.35f;
        feedback_red = correction;

        return std::max(base_ms * 0.92f, raw_ms - correction);
    }
};

void run_log(const std::string& path, const std::string& label) {
    std::ifstream in(path);
    if (!in.is_open()) { std::cout << label << ": файл не найден (" << path << ")\n"; return; }
    std::string line; std::getline(in, line);

    float base1 = 55.0f, base8 = 43.0f;
    FullMobiusQuadCore sys1, sys8;
    double sum_sq_raw = 0.0, sum_sq_full = 0.0;
    float max_raw = 0.0f, max_full = 0.0f;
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
        FullMobiusQuadCore& sys = (target == "8.8.8.8") ? sys8 : sys1;
        if (!is_to && raw < base + 18.0f) base = 0.02f * raw + 0.98f * base;

        float filtered = sys.process(raw, base, 18.0f, 22.0f, 1.0f);
        sum_sq_raw  += (raw - base) * (raw - base);
        sum_sq_full += (filtered - base) * (filtered - base);
        if (raw > max_raw) max_raw = raw;
        if (filtered > max_full) max_full = filtered;
        ++count;
    }

    double rms_raw  = std::sqrt(sum_sq_raw / std::max(1, count));
    double rms_full = std::sqrt(sum_sq_full / std::max(1, count));

    std::cout << label << " (N=" << count << "):\n";
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "  RMS: " << rms_raw << " -> " << rms_full << " ms (" << (100.0 * (1.0 - rms_full / rms_raw)) << "%) | Peak: " << max_raw << " -> " << max_full << " ms | Pulses (8/1): " << sys8.active_pulses << "/" << sys1.active_pulses << "\n";
}

int main() {
    std::cout << "\n=== ANTI-SAWTOOTH DUAL-LOOP VALIDATION ===\n";
    run_log("C:\\Users\\Artem\\TorusTap\\ping_log.csv", "[1] Morning Calm Log");
    run_log("C:\\Users\\Artem\\TorusTap\\ping_log_holdout.csv", "[2] Previous Holdout Log"); run_log("C:\\Users\\Artem\\TorusTap\\ping_log_fresh.csv", "[3] FRESH INDEPENDENT HOLDOUT LOG");
    return 0;
}

