#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

void run_mobius_inertial_dump(const std::string& path, const std::string& label) {
    std::ifstream in(path);
    if (!in.is_open()) { std::cout << label << ": файл не найден\n"; return; }
    std::string line; std::getline(in, line);

    float b1 = 55.0f, b8 = 43.0f, p1 = 0, p2 = 0, pd = 0, prev_rE = 0, ind_flux = 0, fb = 0;
    float theta_4pi = 0.0f;
    float heavy_mass = 0.0f; // накопитель "тяжёлых данных" выброса для инертного сброса
    int step = 0, breaches = 0, mobius_dumps = 0, N = 0;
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

        float uX0 = (raw - base - 0.25f * fb) / 18.0f;
        float uY0 = d1 / 22.0f;
        float uZ  = d2 / 22.0f;

        // 1. Кривизна сгиба оригами (гора / долина)
        float k_fold = uX0 - uY0;
        float iso_fold = std::fabs(k_fold) / (1.0f + std::fabs(k_fold));

        // 2. Встречное вращение двух лепестков петли бесконечности (oo)
        float lobe_dir = (uX0 >= 0.0f) ? 1.0f : -1.0f;
        float rot_ang  = lobe_dir * 0.30f * std::sin(0.5f * theta_4pi);
        float cR = std::cos(rot_ang), sR = std::sin(rot_ang);
        float uX = uX0 * cR - uY0 * sR;
        float uY = uX0 * sR + uY0 * cR;

        float r2_2D = uX * uX + uY * uY;
        float rE = std::sqrt(r2_2D);
        float drE = (step == 0) ? 0.0f : (rE - prev_rE);
        prev_rE = rE; ++step;

        float mobius_twist = 0.88f + 0.24f * std::fabs(std::sin(0.5f * theta_4pi));
        float perelman_2D = ((r2_2D / (1.0f + r2_2D / 4.0f)) + std::fabs(uZ) / (1.0f + 0.25f * r2_2D)) * mobius_twist;

        float strike = std::max(0.0f, drE) + 0.35f * std::max(0.0f, uX0);
        ind_flux = 0.55f * ind_flux + strike;
        float back_emf = ind_flux * std::sqrt(1.0f + rE);

        float line_BY = (uY + 0.85f * uX + 0.30f * uZ) - 0.65f;
        float radR = std::sqrt(r2_2D + uZ * uZ);

        bool fold_open = (iso_fold >= 0.20f) && ((uX0 > 0.20f && line_BY > 0.0f) || (uX0 > 0.30f && radR > 1.15f));
        float out = raw;

        if (fold_open) {
            // Фаза 1: Складка открыта -> активное гашение + накопление тяжёлой массы выброса
            ++breaches;
            theta_4pi += 1.4323945f;
            if (theta_4pi >= 12.5663706f) theta_4pi -= 12.5663706f;

            float ov = std::max(0.0f, line_BY) + 0.45f * std::max(0.0f, radR - 0.95f);
            float gain = std::tanh(0.45f * back_emf * (perelman_2D + ov));
            float corr = gain * (raw - base) * 0.92f;
            fb = corr;
            heavy_mass = std::min(250.0f, 0.65f * heavy_mass + std::max(0.0f, raw - base));
            out = std::max(base * 0.92f, raw - corr);
        } else if (heavy_mass > 4.0f && (raw - base) > 12.0f) {
            // Фаза 2: Схлопывание оригами -> образуется лента Мёбиуса с инертным сбросом тяжёлых данных!
            ++mobius_dumps;
            theta_4pi += 1.5707963f; // полуоборот на 180 градусов на ленте Мёбиуса
            if (theta_4pi >= 12.5663706f) theta_4pi -= 12.5663706f;

            // Инертный радикал сброса: стравливает тяжёлую полку в противофазу ленты
            float inert_release = heavy_mass / std::sqrt(16.0f + heavy_mass * heavy_mass);
            float dump_gain = std::tanh(inert_release * mobius_twist * 1.45f);
            float corr = dump_gain * (raw - base) * 0.88f;
            fb = corr;
            heavy_mass *= 0.72f; // постепенная разрядка тяжёлого груза
            out = std::max(base * 0.92f, raw - corr);
        } else {
            // Фаза 3: Полный покой (Node 0) — складка закрыта, груз сброшен
            heavy_mass *= 0.35f;
            fb *= 0.30f; ind_flux *= 0.35f;
            theta_4pi -= 0.35f;
            if (theta_4pi < 0.0f) theta_4pi += 12.5663706f;
        }

        sqR += (raw - base) * (raw - base);
        sqO += (out - base) * (out - base);
        ++N;
    }
    std::cout << label << " (N=" << N << "): RMS " << std::sqrt(sqR / N) << " -> " << std::sqrt(sqO / N)
              << " ms (" << 100.0 * (1.0 - std::sqrt(sqO / sqR)) << "%) | Open: " << breaches
              << " | MobiusDumps: " << mobius_dumps << "\n";
}

int main() {
    std::cout << std::fixed << std::setprecision(2) << "\n=== ORIGAMI COLLAPSE -> MOBIUS INERTIAL DUMP (4 LOGS) ===\n";
    run_mobius_inertial_dump("C:\\Users\\Artem\\TorusTap\\ping_log.csv",             "[1] Morning Calm Log");
    run_mobius_inertial_dump("C:\\Users\\Artem\\TorusTap\\ping_log_holdout.csv",     "[2] Evening Holdout Log");
    run_mobius_inertial_dump("C:\\Users\\Artem\\TorusTap\\ping_log_fresh.csv",       "[3] Fresh Holdout (Dec 16)");
    run_mobius_inertial_dump("C:\\Users\\Artem\\TorusTap\\ping_log_v22_holdout.csv", "[4] NEW v2.2 HOLDOUT (Dec 17)");
    return 0;
}
