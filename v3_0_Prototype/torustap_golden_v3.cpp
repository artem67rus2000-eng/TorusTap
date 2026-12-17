#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

void run_golden_v3(const std::string& path, const std::string& label) {
    std::ifstream in(path);
    if (!in.is_open()) { std::cout << label << ": файл не найден\n"; return; }
    std::string line; std::getline(in, line);

    const float PHI     = 1.61803399f;
    const float INV_PHI = 0.61803399f; // 61.8% — мгновенное гашение в ЯДРЕ
    const float INV_PHI2= 0.38196601f; // 38.2% — донный возврат по красной дуге к ротору B1

    float b1 = 55.0f, b8 = 43.0f, p1 = 0, p2 = 0, pd = 0, prev_rE = 0, ind_flux = 0;
    float theta_A1 = 0.0f; // фаза верхней катушки A1 (+) [+omega]
    float theta_A2 = 0.0f; // фаза нижней катушки A2 (-) [-omega * phi^-1]
    float rotor_B1 = 0.0f; // накопитель донного обратного течения (красная дуга)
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

        // Анти-пила на донном возврате с золотым затуханием
        rotor_B1 *= (d1 * pd < 0.0f) ? (INV_PHI2 * 0.40f) : INV_PHI;
        pd = d1;

        float uX0 = (raw - base - 0.25f * rotor_B1) / 18.0f;
        float uY0 = d1 / 22.0f;
        float uZ  = d2 / 22.0f;

        // 1. Встречные катушки A1(+) и A2(-) с несоизмеримым отношением частот 1 : phi^-1
        float lobe_dir = (uX0 >= 0.0f) ? 1.0f : -1.0f;
        float beat_ang = lobe_dir * 0.26f * (std::sin(0.5f * theta_A1) - INV_PHI * std::sin(0.5f * theta_A2));
        float cR = std::cos(beat_ang), sR = std::sin(beat_ang);
        float uX = uX0 * cR - uY0 * sR;
        float uY = uX0 * sR + uY0 * cR;

        float r2_2D = uX * uX + uY * uY;
        float rE = std::sqrt(r2_2D);
        float drE = (step == 0) ? 0.0f : (rE - prev_rE);
        prev_rE = rE; ++step;

        // 2. Пересечение фиолетовой петли Уиллмора (uZ) и зелёной ленты Мёбиуса в золотой пропорции
        float mobius_flux = INV_PHI + INV_PHI2 * std::fabs(std::sin(0.5f * (theta_A1 - theta_A2)));
        float perelman_2D = ((r2_2D / (1.0f + r2_2D / (PHI * PHI))) + std::fabs(uZ) / (1.0f + INV_PHI2 * r2_2D)) * mobius_flux;

        // 3. Обратная индукция на барьере B x Y
        float strike = std::max(0.0f, drE) + INV_PHI2 * std::max(0.0f, uX0);
        ind_flux = INV_PHI * ind_flux + strike;
        float back_emf = ind_flux * std::sqrt(1.0f + rE);

        float line_BY = (uY + 0.85f * uX + 0.30f * uZ) - 0.65f;
        float radR = std::sqrt(r2_2D + uZ * uZ);
        bool br = (uX0 > 0.20f && line_BY > 0.0f) || (uX0 > 0.30f && radR > 1.15f);
        float out = raw;

        if (br) {
            ++breaches;
            float omega = 1.4323945f;
            theta_A1 += omega;
            theta_A2 -= omega * INV_PHI; // встречное вращение нижней катушки со скоростью -omega / phi
            if (theta_A1 >= 12.5663706f) theta_A1 -= 12.5663706f;
            if (theta_A2 < 0.0f)         theta_A2 += 12.5663706f;

            float ov = std::max(0.0f, line_BY) + INV_PHI2 * std::max(0.0f, radR - 0.95f);
            float gain = std::tanh(0.45f * back_emf * (perelman_2D + ov));

            // Золотое деление потока: 61.8% (INV_PHI) в ЯДРО, 38.2% (INV_PHI2) в донный возврат к B1
            float total_corr = gain * (raw - base) * 0.92f;
            float core_direct = total_corr * INV_PHI;
            float bottom_arc  = total_corr * INV_PHI2;

            rotor_B1 = total_corr;
            out = std::max(base * 0.92f, raw - (core_direct + bottom_arc));
        } else {
            // Ламинарный байпас Node 0: потоки катушек взаимно гасятся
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
    std::cout << std::fixed << std::setprecision(2) << "\n=== GOLDEN RATIO (PHI=1.618) COUNTER-ROTATING COILS v3.0 (4 LOGS) ===\n";
    run_golden_v3("C:\\Users\\Artem\\TorusTap\\ping_log.csv",             "[1] Morning Calm Log");
    run_golden_v3("C:\\Users\\Artem\\TorusTap\\ping_log_holdout.csv",     "[2] Evening Holdout Log");
    run_golden_v3("C:\\Users\\Artem\\TorusTap\\ping_log_fresh.csv",       "[3] Fresh Holdout (Dec 16)");
    run_golden_v3("C:\\Users\\Artem\\TorusTap\\ping_log_v22_holdout.csv", "[4] NEW v2.2 HOLDOUT (Dec 17)");
    return 0;
}
