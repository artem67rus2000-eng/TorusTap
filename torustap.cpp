// © Artem, 2026. TorusTap v7.7 (ProbeHead Near-Field Scanner + Toroidal Barrier Commutator)
#include <iostream>
#include <fstream>
#include <vector>
#include <cmath>
#include <random>
#include <iomanip>
#include <algorithm>

struct Barrier {
    enum Phase { FREE = 0, CHARGE = 1, BREAK = 2, DISCHARGE = 3 };
    Phase phase = FREE;
    float sigma_min = 0.08f;
    float q_crit    = 1.20f;
    float tau       = 8.0f;
    float q         = 0.0f;
    float t_accum   = 0.0f;

    void step(float excess, float dt) {
        if (phase == FREE) {
            if (excess > sigma_min) {
                phase = CHARGE;
                t_accum = 0.0f;
            }
        } else if (phase == CHARGE) {
            if (excess > sigma_min) {
                float r = excess - sigma_min;
                q += r * dt;
                t_accum += dt;
                if (q >= q_crit) phase = BREAK;
            } else {
                q *= std::exp(-dt / tau);
                if (q < 0.01f) { q = 0.0f; phase = FREE; }
            }
        } else if (phase == BREAK) {
            phase = DISCHARGE;
        } else if (phase == DISCHARGE) {
            float dis_rate = 0.35f;
            q -= dis_rate * dt;
            if (q <= 0.0f) { q = 0.0f; phase = FREE; }
        }
    }
};

// Голова-зонд ближнего поля (НСОМ-апертура + карта мёртвой зоны с экспоненциальным остыванием)
struct ProbeHead {
    static constexpr int N = 32;
    float lambda    = 0.12f;  // Характерная длина ближнего поля
    float tau_probe = 4.50f;  // Время остывания ячеек карты (с)
    float hot_crit  = 0.00035f; // Порог локального очага по дисперсии
    float r_scan    = 0.0f;   // Текущая позиция скана [0..1]
    float map[N]    = {0.0f};

    // Отклик субволнового острия на дистанции d
    float sample(float signal, float d) const {
        return signal * std::exp(-d / lambda);
    }

    // Сканирование мёртвой зоны и экспоненциальная релаксация всей карты
    void scan(float local_signal, float dt) {
        float decay = std::exp(-dt / tau_probe);
        for (int i = 0; i < N; ++i) {
            map[i] *= decay;
        }
        int idx = static_cast<int>(r_scan * (N - 1));
        if (idx < 0) idx = 0;
        if (idx >= N) idx = N - 1;
        map[idx] += sample(local_signal, 0.0f) * dt;
        r_scan = std::fmod(r_scan + dt * 1.7f, 1.0f);
    }

    // Пространственная невязка (дисперсия): низкая = ровный фон, высокая = локальный очаг
    float hotness() const {
        float avg = 0.0f;
        for (int i = 0; i < N; ++i) avg += map[i];
        avg /= static_cast<float>(N);
        float dev = 0.0f;
        for (int i = 0; i < N; ++i) {
            float d = map[i] - avg;
            dev += d * d;
        }
        return dev / static_cast<float>(N);
    }

    int hotspot_sector() const {
        int best = 0;
        for (int i = 1; i < N; ++i) {
            if (map[i] > map[best]) best = i;
        }
        return best;
    }
};

struct Commutator {
    int   tap          = 0;
    int   turn         = 0;
    int   desired_tap  = 0;
    int   last_sector  = -1;
    bool  pending      = false;
    float t            = 3.1415926f;

    void update(Barrier& b, const ProbeHead& probe, float excess, float diff, float dt) {
        float hot = probe.hotness();
        bool local_spot = (hot > probe.hot_crit);

        // Заявка по пробою интегрального барьера ИЛИ по локальному очагу от ProbeHead
        if ((b.phase == Barrier::BREAK || local_spot) && tap == 0) {
            desired_tap = 1;
            pending = true;
            last_sector = local_spot ? probe.hotspot_sector() : -1;
        }
        if (b.phase == Barrier::FREE && !local_spot && excess <= b.sigma_min && tap == 1 && !pending) {
            desired_tap = 0;
            pending = true;
        }

        // Коммутация строго в окне покоя (|diff| < sigma_min)
        if (pending && std::fabs(diff) < b.sigma_min) {
            if (tap != desired_tap) {
                tap = desired_tap;
                if (tap == 0) ++turn;
                t = 0.0f;
            }
            pending = false;
        }
        if (t < 3.1415926f) t = std::min(3.1415926f, t + dt * 4.5f);
    }

    float blend_weight() const { return 0.5f - 0.5f * std::cos(t); }
};

int main() {
    Barrier bar;
    ProbeHead probe;
    Commutator com;

    std::ofstream csv("torustap_log.csv");
    csv << "time,raw_ms,out_ms,excess,q,hotness,sector,phase,tap,turn\n";

    std::mt19937 rng(42);
    std::normal_distribution<float> jitter(0.0f, 1.5f);

    const float dt = 0.05f;
    const float target_ms = 35.0f;
    const int steps = 1100; // 40 секунд симуляции

    float prev_excess = 0.0f;
    float max_hotness = 0.0f;
    int hotspot_triggers = 0;

    for (int i = 0; i < steps; ++i) {
        float time_s = i * dt;

        // Сценарий тракта:
        // 0..10 с: спокойный канал
        // 10..18 с: периодический локальный очаг в узком секторе (ниже порога q_crit, но ловится ProbeHead!)
        // 22..32 с: тяжёлая ступень нагрузки с пробоем барьера
        float base_ms = target_ms + jitter(rng);
        if (time_s >= 10.0f && time_s <= 18.0f) {
            if (i % 19 == 0 || i % 19 == 1) base_ms += 18.0f; // периодический очаг в конкретном секторе
        }
        if (time_s >= 22.0f && time_s <= 32.0f) {
            base_ms += 24.0f; // длительная деградация
        }

        float excess = std::max(0.0f, (base_ms - target_ms) / target_ms);
        float diff = excess - prev_excess;
        prev_excess = excess;

        // Зонд сканирует как мёртвую зону (<= sigma_min), так и микро-всплески
        probe.scan(excess, dt);
        bar.step(excess, dt);

        int prev_tap = com.tap;
        com.update(bar, probe, excess, diff, dt);
        if (prev_tap == 0 && com.tap == 1 && com.last_sector >= 0) {
            ++hotspot_triggers;
        }

        float hot = probe.hotness();
        if (hot > max_hotness) max_hotness = hot;

        float w = com.blend_weight();
        float damp = (com.tap == 1) ? (0.45f * w) : 0.0f;
        float out_ms = base_ms - (base_ms - target_ms) * damp;

        csv << std::fixed << std::setprecision(3)
            << time_s << "," << base_ms << "," << out_ms << "," << excess << ","
            << bar.q << "," << hot << "," << probe.hotspot_sector() << ","
            << bar.phase << "," << com.tap << "," << com.turn << "\n";
    }
    csv.close();

    std::cout << "=== TorusTap v7.7 (ProbeHead Near-Field + Barrier) ===\n";
    std::cout << "Full Torus Turns:      " << com.turn << "\n";
    std::cout << "Hotspot Detections:    " << hotspot_triggers << " (peak sector #" << probe.hotspot_sector() << ")\n";
    std::cout << "Max Spatial Hotness:   " << std::fixed << std::setprecision(5) << max_hotness << "\n";
    std::cout << "Final Charge q:        " << std::setprecision(3) << bar.q << "\n";
    std::cout << "CSV log saved to:      torustap_log.csv\n";
    return 0;
}



