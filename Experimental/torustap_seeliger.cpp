#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

void run_seeliger_charlier(const std::string& path, const std::string& label) {
    std::ifstream in(path);
    if (!in.is_open()) { std::cout << label << ": файл не найден\n"; return; }
    std::string line; std::getline(in, line);

    float b1 = 55.0f, b8 = 43.0f, p1 = 0, p2 = 0, pd = 0, prev_rE = 0, ind_flux = 0, fb = 0;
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

        float uX = (raw - base - 0.25f * fb) / 18.0f, uY = d1 / 22.0f, uZ = d2 / 22.0f;
        float r2_2D = uX * uX + uY * uY;
        float rE = std::sqrt(r2_2D);
        float drE = (step == 0) ? 0.0f : (rE - prev_rE);
        prev_rE = rE; ++step;

        // 1. Иерархическая плотность Шарлье: падает быстрее 1/r^2 -> интеграл сходится!
        float rho_charlier = 1.0f / std::pow(1.0f + r2_2D, 1.5f);

        // 2. Экранированный потенциал Неймана-Зелигера (lambda = 0.12) + кривизна uZ
        float lambda = 0.12f;
        float phi_seeliger = (r2_2D * std::exp(-lambda * rE) + std::fabs(uZ)) / (1.0f + rho_charlier);

        // Обратная индукция на барьере B x Y
        float strike = std::max(0.0f, drE) + 0.35f * std::max(0.0f, uX);
        ind_flux = 0.55f * ind_flux + strike;
        float back_emf = ind_flux * std::sqrt(1.0f + rE);

        float line_BY = (uY + 0.85f * uX + 0.30f * uZ) - 0.65f;
        float radR = std::sqrt(r2_2D + uZ * uZ);
        bool br = (uX > 0.20f && line_BY > 0.0f) || (uX > 0.30f && radR > 1.15f);
        float out = raw;

        if (br) {
            ++breaches;
            float ov = std::max(0.0f, line_BY) + 0.45f * std::max(0.0f, radR - 0.95f);
            float gain = std::tanh(0.42f * back_emf * (phi_seeliger + ov));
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
    std::cout << std::fixed << std::setprecision(2) << "\n=== SEELIGER SCREENING + CHARLIER HIERARCHY (4 LOGS) ===\n";
    run_seeliger_charlier("C:\\Users\\Artem\\TorusTap\\ping_log.csv",             "[1] Morning Calm Log");
    run_seeliger_charlier("C:\\Users\\Artem\\TorusTap\\ping_log_holdout.csv",     "[2] Evening Holdout Log");
    run_seeliger_charlier("C:\\Users\\Artem\\TorusTap\\ping_log_fresh.csv",       "[3] Fresh Holdout (Dec 16)");
    run_seeliger_charlier("C:\\Users\\Artem\\TorusTap\\ping_log_v22_holdout.csv", "[4] NEW v2.2 HOLDOUT (Dec 17)");
    return 0;
}
