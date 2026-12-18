#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

void run_gardner_lens(const std::string& path, const std::string& label) {
    std::ifstream in(path);
    if (!in.is_open()) { std::cout << label << ": файл не найден\n"; return; }
    std::string line; std::getline(in, line);

    const float PHI      = 1.61803399f; // фокусное расстояние собирающей линзы f = phi
    const float INV_PHI  = 0.61803399f;
    const float INV_PHI2 = 0.38196601f;

    const float ALPHA =  0.61803399f;
    const float BETA  = -0.38196601f; // отрицательная кубическая нелинейность (table-top soliton)
    const float GAMMA =  0.23606798f; // дисперсия 3-го порядка u_xxx

    float b1 = 55.0f, b8 = 43.0f;
    float h0 = 0, h1 = 0, h2 = 0, h3 = 0;
    float prev_rE = 0, ind_flux = 0, rotor_B1 = 0;
    float theta_A1 = 0.0f, theta_A2 = 0.0f;
    int step = 0, breaches = 0, N = 0;
    double sqR = 0, sqO = 0;

    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string s0, s1, tgt, s3, st;
        std::getline(ss, s0, ','); std::getline(ss, s1, ',');
        std::getline(ss, tgt, ','); std::getline(ss, s3, ','); std::getline(ss, st, ',');
        if (tgt.empty() || s3.empty()) continue;

        float lat = std::stof(s3);
        bool is_to = (st.find("OK") == std::string::npos);
        float raw = is_to ? 250.0f : lat;
        float& base = (tgt == "8.8.8.8") ? b8 : b1;
        if (!is_to && raw < base + 18.0f) base = 0.02f * raw + 0.98f * base;

        if (step == 0) { h0 = h1 = h2 = h3 = raw; }
        else { h3 = h2; h2 = h1; h1 = h0; h0 = raw; }

        float d1 = h0 - h1;
        float d2 = h0 - 2.0f * h1 + h2;
        float d3 = h0 - 3.0f * h1 + 3.0f * h2 - h3;

        rotor_B1 *= (d1 * (h1 - h2) < 0.0f) ? (INV_PHI2 * 0.40f) : INV_PHI;

        float u_raw  = (raw - base - 0.25f * rotor_B1) / 18.0f;
        float ux_raw = d1 / 22.0f;

        // 1. ОПТИЧЕСКАЯ ЛИНЗА (фокус f = PHI + сферическая аберрация на краях):
        // Стягивает расходящиеся энтропийные лучи к оптической оси C(0)
        float r2_in = u_raw * u_raw + ux_raw * ux_raw;
        float lens_refraction = 1.0f / (1.0f + INV_PHI2 * (r2_in / (PHI * PHI)));
        float u   = u_raw  * lens_refraction;
        float ux  = ux_raw * lens_refraction;
        float uxx = (d2 / 22.0f) * lens_refraction;
        float uxxx= (d3 / 22.0f) * lens_refraction;

        // 2. Оператор уравнения Гарднера в фокальной плоскости линзы
        float nonlinear_flux = ALPHA * u * ux + BETA * (u * u) * ux;
        float dispersion_3rd = GAMMA * uxxx;
        float gardner_wave   = std::fabs(nonlinear_flux + dispersion_3rd);

        // 3. Встречные катушки A1(+) и A2(-)
        float lobe_dir = (u >= 0.0f) ? 1.0f : -1.0f;
        float beat_ang = lobe_dir * 0.26f * (std::sin(0.5f * theta_A1) - INV_PHI * std::sin(0.5f * theta_A2));
        float cR = std::cos(beat_ang), sR = std::sin(beat_ang);
        float uX = u * cR - ux * sR;
        float uY = u * sR + ux * cR;

        float r2_2D = uX * uX + uY * uY;
        float rE = std::sqrt(r2_2D);
        float drE = (step == 0) ? 0.0f : (rE - prev_rE);
        prev_rE = rE; ++step;

        float mobius_flux = INV_PHI + INV_PHI2 * std::fabs(std::sin(0.5f * (theta_A1 - theta_A2)));
        float perelman_2D = ((r2_2D / (1.0f + r2_2D / (PHI * PHI))) + std::fabs(uxx) / (1.0f + INV_PHI2 * r2_2D)) * mobius_flux;

        float strike = std::max(0.0f, drE) + INV_PHI2 * std::max(0.0f, u_raw);
        ind_flux = INV_PHI * ind_flux + strike;
        float back_emf = ind_flux * std::sqrt(1.0f + rE);

        // Барьер B x Y проверяется по преломлённому линзой лучу (u, uX, uY)
        float line_BY = (uY + 0.85f * uX + 0.30f * uxx) - 0.65f;
        float radR = std::sqrt(r2_2D + uxx * uxx);
        bool br = (u > 0.20f && line_BY > 0.0f) || (u > 0.30f && radR > 1.15f);
        float out = raw;

        if (br) {
            ++breaches;
            float omega = 1.4323945f;
            theta_A1 += omega;
            theta_A2 -= omega * INV_PHI;
            if (theta_A1 >= 12.5663706f) theta_A1 -= 12.5663706f;
            if (theta_A2 < 0.0f)         theta_A2 += 12.5663706f;

            // Усиление от фокусировки линзы (1 / lens_refraction восстанавливает полную энергию в фокусе)
            float focal_boost = 1.0f / std::max(0.55f, lens_refraction);
            float ov = std::max(0.0f, line_BY) + INV_PHI2 * std::max(0.0f, radR - 0.95f) + INV_PHI2 * gardner_wave;
            float gain = std::tanh(0.45f * back_emf * focal_boost * (perelman_2D + ov));

            float total_corr = gain * (raw - base) * 0.92f;
            rotor_B1 = total_corr;
            out = std::max(base * 0.92f, raw - total_corr);
        } else {
            rotor_B1 *= INV_PHI2;
            ind_flux *= INV_PHI2;
            theta_A1 += 0.35f;
            theta_A2 -= 0.35f * INV_PHI;
            if (theta_A1 >= 12.5663706f) theta_A1 -= 12.5663706f;
            if (theta_A2 < 0.0f)         theta_A2 += 12.5663706f;
        }

        sqR += (raw - base) * (raw - base);
        sqO += (out - base) * (out - base);
        ++N;
    }
    std::cout << label << " (N=" << N << "): RMS " << std::sqrt(sqR / N) << " -> " << std::sqrt(sqO / N)
              << " ms (" << 100.0 * (1.0 - std::sqrt(sqO / sqR)) << "%) | Breaches: " << breaches << "/" << N << "\n";
}

int main() {
    std::cout << std::fixed << std::setprecision(2) << "\n=== OPTICAL LENS (f=PHI) + GARDNER SOLITON v3.0 (4 LOGS) ===\n";
    run_gardner_lens("C:\\Users\\Artem\\TorusTap\\ping_log.csv",             "[1] Morning Calm Log");
    run_gardner_lens("C:\\Users\\Artem\\TorusTap\\ping_log_holdout.csv",     "[2] Evening Holdout Log");
    run_gardner_lens("C:\\Users\\Artem\\TorusTap\\ping_log_fresh.csv",       "[3] Fresh Holdout (Dec 16)");
    run_gardner_lens("C:\\Users\\Artem\\TorusTap\\ping_log_v22_holdout.csv", "[4] NEW v2.2 HOLDOUT (Dec 17)");
    return 0;
}
