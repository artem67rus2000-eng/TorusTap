#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

struct WillmoreMobiusCore {
    float theta_4pi    = 0.0f;  // зелёная лента Мёбиуса (внешняя обойма 4*PI)
    float prev_raw     = 0.0f;
    float prev2_raw    = 0.0f;
    float feedback_red = 0.0f;  // красная дуга возврата на нижний вход (ВЫ)
    int   step         = 0;
    int   active_pulses = 0;

    float process(float raw_ms, float base_ms, float sigma_a, float sigma_l, float dt) {
        if (step == 0) { prev_raw = prev2_raw = raw_ms; ++step; return raw_ms; }
        if (step == 1) { prev2_raw = prev_raw; prev_raw = raw_ms; ++step; return raw_ms; }
        ++step;

        // 1. Средняя кривизна траектории H (вторая разность = кривизна изгиба петли Уиллмора)
        float d1 = raw_ms - prev_raw;
        float d2 = raw_ms - 2.0f * prev_raw + prev2_raw;
        prev2_raw = prev_raw;
        prev_raw  = raw_ms;

        // Энергия Уиллмора W ~ H^2 (мера резкого изгиба сигнала)
        float H = d2 / std::max(sigma_l, 1.0f);
        float willmore_energy = H * H;

        // 2. Разделение на два плеча A1(+) и A2(-) относительно узла 0 и колец
        float A = (raw_ms - base_ms - 0.25f * feedback_red) / std::max(sigma_a, 1.0f);
        float L = d1 / std::max(sigma_l, 1.0f);

        float A1    = std::max(0.0f,  A);
        float A2    = std::max(0.0f, -A);
        float L_pos = std::max(0.0f,  L);
        float L_neg = std::max(0.0f, -L);

        // Замок нулевого узла (0): если энергия изгиба Уиллмора мала и отклонение в допуске — контур спит
        if (willmore_energy < 0.12f && A1 < 0.95f && A2 < 0.65f) {
            feedback_red *= 0.35f;
            theta_4pi += 0.35f * dt;
            if (theta_4pi >= 12.5663706f) theta_4pi -= 12.5663706f;
            return raw_ms;
        }

        ++active_pulses;

        // 3. Зелёная лента Мёбиуса (4*PI): чередование полярности полусфер без взаимного гашения
        theta_4pi += 1.4323945f * dt;
        if (theta_4pi >= 12.5663706f) theta_4pi -= 12.5663706f;
        float mobius_gate = 0.85f + 0.30f * std::fabs(std::sin(0.5f * theta_4pi));

        // 4. Релаксация Уиллмора в ЯДРЕ: гасит кривизну H^2 и перекос вентилей (A1*L+, A2*L-)
        float core_drive = (A1 * L_pos) - (A2 * L_neg);
        float w_relax    = std::tanh((0.38f * willmore_energy + 0.45f * std::fabs(core_drive) + 0.55f * std::max(0.0f, A1 - 0.8f)) * mobius_gate);

        float correction = w_relax * (raw_ms - base_ms) * 0.84f + std::tanh(core_drive) * sigma_a * 0.30f;
        feedback_red = correction;

        return std::max(base_ms * 0.92f, raw_ms - correction);
    }
};

void run_test(const std::string& path, const std::string& name) {
    std::ifstream in(path);
    if (!in.is_open()) { std::cout << name << ": файл не найден\n"; return; }
    std::string line; std::getline(in, line);

    float base1 = 55.0f, base8 = 43.0f;
    WillmoreMobiusCore sys1, sys8;
    double sq_raw = 0.0, sq_flt = 0.0;
    float max_raw = 0.0f, max_flt = 0.0f;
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
        WillmoreMobiusCore& sys = (target == "8.8.8.8") ? sys8 : sys1;
        if (!is_to && raw < base + 18.0f) base = 0.02f * raw + 0.98f * base;

        float flt = sys.process(raw, base, 18.0f, 22.0f, 1.0f);
        sq_raw += (raw - base) * (raw - base);
        sq_flt += (flt - base) * (flt - base);
        if (raw > max_raw) max_raw = raw;
        if (flt > max_flt) max_flt = flt;
        ++count;
    }

    double rms_raw = std::sqrt(sq_raw / std::max(1, count));
    double rms_flt = std::sqrt(sq_flt / std::max(1, count));

    std::cout << std::fixed << std::setprecision(2);
    std::cout << name << " (N=" << count << "):\n";
    std::cout << "  RMS: " << rms_raw << " -> " << rms_flt << " ms (" << (100.0 * (1.0 - rms_flt / rms_raw))
              << "%) | Smoothed Peak: " << max_raw << " -> " << max_flt
              << " ms | Pulses (8/1): " << sys8.active_pulses << "/" << sys1.active_pulses << "\n";
}

int main() {
    std::cout << "\n=== WILLMORE SURFACE (PURPLE) + MOBIUS STRIP (GREEN) ===\n";
    run_test("C:\\Users\\Artem\\TorusTap\\ping_log.csv",         "[1] Morning Calm Log");
    run_test("C:\\Users\\Artem\\TorusTap\\ping_log_holdout.csv", "[2] Evening Holdout Log");
    run_test("C:\\Users\\Artem\\TorusTap\\ping_log_fresh.csv",   "[3] Fresh Independent Holdout");
    return 0;
}
