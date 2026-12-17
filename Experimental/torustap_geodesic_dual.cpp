#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

struct GeodesicDualLoop {
    float theta_4pi    = 0.0f;  // фаза внешней ленты Мёбиуса [0, 4*PI)
    float v_lat        = 0.0f;  // поперечный створ на 2D-ленте [-1..1] (0 = 1D-ось)
    float twist_phase  = 0.0f;  // угол полуоборота в горловине
    float prev_raw     = 0.0f;
    float prev_delta   = 0.0f;
    float feedback_red = 0.0f;  // красная дуга возврата на нижний вход
    bool  has_prev     = false;
    int   active_pulses = 0;

    float process(float raw_ms, float base_ms, float sigma_a, float sigma_l, float dt) {
        if (!has_prev) {
            prev_raw = raw_ms;
            has_prev = true;
            return raw_ms;
        }

        float delta = raw_ms - prev_raw;
        // Детектор смены направления (anti-sawtooth)
        feedback_red *= (delta * prev_delta < 0.0f) ? 0.15f : 0.45f;
        prev_delta = delta;

        // 1. Внутренний узел баланса (0) и 4 вентиля (A1+, A2-, L+, L-)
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

        // Замок нулевого узла (Node 0): в покое контур остаётся строго на 1D-оси (v = 0)
        if (core_energy < 0.15f && A1 < 1.0f && std::fabs(v_lat) < 0.03f) {
            feedback_red = 0.0f;
            v_lat = 0.0f;
            twist_phase = 0.0f;
            theta_4pi += 0.35f * dt;
            if (theta_4pi >= 12.5663706f) theta_4pi -= 12.5663706f;
            return raw_ms;
        }

        ++active_pulses;

        // 2. Вынос невязки в поперечный створ +-v на 2D-ленте Мёбиуса
        float impulse = std::tanh(std::max(0.0f, A) * 0.75f);
        v_lat = std::clamp(v_lat + 0.80f * impulse, -1.0f, 1.0f);
        twist_phase += 1.5707963f; // полуоборот на 180 градусов за 2 такта
        float traverse_retract = std::fabs(v_lat);

        // 3. Внешняя 4-PI фазовая огибающая Мёбиуса
        theta_4pi += 1.4323945f * dt;
        if (theta_4pi >= 12.5663706f) theta_4pi -= 12.5663706f;
        float mobius_mod = 0.85f + 0.30f * std::fabs(std::sin(0.5f * theta_4pi));

        // 4. Совместная увязка: 4-вентильное ЯДРО + редукция поперечного створа +-v
        float core_gain = std::tanh((0.45f * core_energy + 0.55f * std::max(0.0f, A1 - 0.8f)) * mobius_mod);
        float total_gain = std::clamp(0.75f * core_gain + 0.25f * traverse_retract, 0.0f, 0.96f);

        float correction = total_gain * (raw_ms - base_ms) * 0.86f + std::tanh(core_drive) * sigma_a * 0.32f;
        feedback_red = correction;

        // Возврат с 2D-ленты обратно на 1D-ось с переворотом знака
        v_lat *= 0.42f * std::cos(twist_phase);

        return std::max(base_ms * 0.92f, raw_ms - correction);
    }
};

void run_test(const std::string& path, const std::string& name) {
    std::ifstream in(path);
    if (!in.is_open()) { std::cout << name << ": файл не найден\n"; return; }
    std::string line; std::getline(in, line);

    float base1 = 55.0f, base8 = 43.0f;
    GeodesicDualLoop sys1, sys8;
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
        GeodesicDualLoop& sys = (target == "8.8.8.8") ? sys8 : sys1;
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
    std::cout << "\n=== GEODESIC TRAVERSE (+-v) + QUAD-VALVE DUAL LOOP ===\n";
    run_test("C:\\Users\\Artem\\TorusTap\\ping_log.csv",         "[1] Morning Calm Log");
    run_test("C:\\Users\\Artem\\TorusTap\\ping_log_holdout.csv", "[2] Evening Holdout Log");
    run_test("C:\\Users\\Artem\\TorusTap\\ping_log_fresh.csv",   "[3] Fresh Independent Holdout");
    return 0;
}
