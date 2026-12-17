#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

void run_gardner_soliton(const std::string& path, const std::string& label) {
    std::ifstream in(path);
    if (!in.is_open()) { std::cout << label << ": файл не найден\n"; return; }
    std::string line; std::getline(in, line);

    const float PHI      = 1.61803399f;
    const float INV_PHI  = 0.61803399f;
    const float INV_PHI2 = 0.38196601f;

    // Параметры уравнения Гарднера: u_t + alpha*u*u_x + beta*u^2*u_x + gamma*u_xxx = 0
    const float ALPHA =  0.61803399f; // квадратичная нелинейность (+phi^-1)
    const float BETA  = -0.38196601f; // отрицательная кубическая нелинейность (-phi^-2 -> table-top soliton!)
    const float GAMMA =  0.23606798f; // дисперсия 3-го порядка (phi^-3)

    float b1 = 55.0f, b8 = 43.0f;
    float h0 = 0, h1 = 0, h2 = 0, h3 = 0; // 4-точечный шаблон для 3-й разности u_xxx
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

        // Дискретные производные 1-го, 2-го и 3-го порядков
        float d1 = h0 - h1;                         // u_x
        float d2 = h0 - 2.0f * h1 + h2;             // u_xx (кривизна Уиллмора)
        float d3 = h0 - 3.0f * h1 + 3.0f * h2 - h3; // u_xxx (дисперсия Гарднера)

        rotor_B1 *= (d1 * (h1 - h2) < 0.0f) ? (INV_PHI2 * 0.40f) : INV_PHI;

        float u  = (raw - base - 0.25f * rotor_B1) / 18.0f;
        float ux = d1 / 22.0f;
        float uxx = d2 / 22.0f;
        float uxxx = d3 / 22.0f;

        // 1. Оператор уравнения Гарднера (KdV-mKdV с beta < 0):
        // При росте u отрицательный член BETA * u^2 * ux расплющивает вершину в солитон-плато,
        // а GAMMA * uxxx упреждает фронт выброса по 3-й производной
        float nonlinear_flux = ALPHA * u * ux + BETA * (u * u) * ux;
        float dispersion_3rd = GAMMA * uxxx;
        float gardner_wave   = std::fabs(nonlinear_flux + dispersion_3rd);

        // 2. Встречные катушки A1(+) и A2(-)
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

        float strike = std::max(0.0f, drE) + INV_PHI2 * std::max(0.0f, u);
        ind_flux = INV_PHI * ind_flux + strike;
        float back_emf = ind_flux * std::sqrt(1.0f + rE);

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

            // Солитонное сглаживание Гарднера (gardner_wave) усиливает упругость на фронте и расплющивает пик
            float ov = std::max(0.0f, line_BY) + INV_PHI2 * std::max(0.0f, radR - 0.95f) + INV_PHI2 * gardner_wave;
            float gain = std::tanh(0.45f * back_emf * (perelman_2D + ov));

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
    std::cout << std::fixed << std::setprecision(2) << "\n=== GARDNER EQUATION SOLITON (BETA < 0 + U_XXX) v3.0 (4 LOGS) ===\n";
    run_gardner_soliton("C:\\Users\\Artem\\TorusTap\\ping_log.csv",             "[1] Morning Calm Log");
    run_gardner_soliton("C:\\Users\\Artem\\TorusTap\\ping_log_holdout.csv",     "[2] Evening Holdout Log");
    run_gardner_soliton("C:\\Users\\Artem\\TorusTap\\ping_log_fresh.csv",       "[3] Fresh Holdout (Dec 16)");
    run_gardner_soliton("C:\\Users\\Artem\\TorusTap\\ping_log_v22_holdout.csv", "[4] NEW v2.2 HOLDOUT (Dec 17)");
    return 0;
}
