#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

void run_gardner_shear(const std::string& path, const std::string& label) {
    std::ifstream in(path);
    if (!in.is_open()) { std::cout << label << ": файл не найден\n"; return; }
    std::string line; std::getline(in, line);

    const float PHI      = 1.61803399f;
    const float INV_PHI  = 0.61803399f; // 8 / 13
    const float INV_PHI2 = 0.38196601f; // 5 / 13
    // Соседние наклоны Фибоначчи из парадокса Гарднера (квадрат 8x8 = 64 vs 5x13 = 65):
    const float SLOPE_5_13 = 2.0f / 5.0f; // 0.400 (наклон в прямоугольнике 5x13)
    const float SLOPE_8_8  = 3.0f / 8.0f; // 0.375 (наклон после перестановки в квадрат 8x8)

    float b1 = 55.0f, b8 = 43.0f, p1 = 0, p2 = 0, pd = 0, prev_rE = 0, ind_flux = 0, fb = 0;
    float cassini_parity = 1.0f; // чередование знака (-1)^n из тождества Кассини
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

        if (step == 0) p1 = p2 = raw;
        else if (step == 1) { p2 = p1; p1 = raw; }
        float d1 = raw - p1, d2 = raw - 2.0f * p1 + p2;
        if (step >= 2) { p2 = p1; p1 = raw; }

        fb *= (d1 * pd < 0.0f) ? 0.15f : 0.45f;
        pd = d1;

        float uX = (raw - base - 0.25f * fb) / 18.0f;
        float uY = d1 / 22.0f;
        float uZ = d2 / 22.0f;

        // 1. Диагональный сдвиг Гарднера: разница наклонов 2/5 и 3/8 образует параллелограмм невязки (+-1)
        float diag_5_13 = uY - SLOPE_5_13 * uX;
        float diag_8_8  = uY - SLOPE_8_8  * uX;
        float gardner_slit = std::fabs(diag_5_13 - diag_8_8) * (1.0f + 0.15f * cassini_parity);

        float r2_2D = uX * uX + uY * uY;
        float rE = std::sqrt(r2_2D);
        float drE = (step == 0) ? 0.0f : (rE - prev_rE);
        prev_rE = rE; ++step;

        // 2. 2D-функционал Перельмана с поправкой на щель Гарднера
        float perelman_2D = (r2_2D / (1.0f + r2_2D / (PHI * PHI))) + std::fabs(uZ) / (1.0f + INV_PHI2 * r2_2D) + gardner_slit;

        float strike = std::max(0.0f, drE) + INV_PHI2 * std::max(0.0f, uX);
        ind_flux = INV_PHI * ind_flux + strike;
        float back_emf = ind_flux * std::sqrt(1.0f + rE);

        // Переключение геометрии барьера: в покое 5x13 (65), на выбросе перестановка в квадрат 8x8 (64)
        float line_BY = (uY + 0.85f * uX + 0.30f * uZ) - 0.65f;
        float radR = std::sqrt(r2_2D + uZ * uZ);
        bool br = (uX > 0.20f && line_BY > 0.0f) || (uX > 0.30f && radR > 1.15f);
        float out = raw;

        if (br) {
            ++breaches;
            cassini_parity = -cassini_parity; // (-1)^n: смена знака невязки при перестановке частей
            float ov = std::max(0.0f, line_BY) + INV_PHI2 * std::max(0.0f, radR - 0.95f);
            float gain = std::tanh(0.45f * back_emf * (perelman_2D + ov));
            float corr = gain * (raw - base) * 0.92f;
            fb = corr;
            out = std::max(base * 0.92f, raw - corr);
        } else {
            fb *= 0.30f; ind_flux *= 0.35f;
        }

        sqR += (raw - base) * (raw - base);
        sqO += (out - base) * (out - base);
        ++N;
    }
    std::cout << label << " (N=" << N << "): RMS " << std::sqrt(sqR / N) << " -> " << std::sqrt(sqO / N)
              << " ms (" << 100.0 * (1.0 - std::sqrt(sqO / sqR)) << "%) | Breaches: " << breaches << "/" << N << "\n";
}

int main() {
    std::cout << std::fixed << std::setprecision(2) << "\n=== MARTIN GARDNER FIBONACCI SHEAR (64 vs 65) ON ALL 4 LOGS ===\n";
    run_gardner_shear("C:\\Users\\Artem\\TorusTap\\ping_log.csv",             "[1] Morning Calm Log");
    run_gardner_shear("C:\\Users\\Artem\\TorusTap\\ping_log_holdout.csv",     "[2] Evening Holdout Log");
    run_gardner_shear("C:\\Users\\Artem\\TorusTap\\ping_log_fresh.csv",       "[3] Fresh Holdout (Dec 16)");
    run_gardner_shear("C:\\Users\\Artem\\TorusTap\\ping_log_v22_holdout.csv", "[4] NEW v2.2 HOLDOUT (Dec 17)");
    return 0;
}
