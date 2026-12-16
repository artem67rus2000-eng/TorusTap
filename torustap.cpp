// © Artem, 2026. TorusTap v7.8 (Per-Node Calibrated Governor + ProbeHead + Barrier)
#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <cmath>
#include <random>
#include <iomanip>
#include <algorithm>

struct NodeProfile {
    std::string name;
    float baseline_ms = 50.0f, sigma_ms = 2.5f, sigma_min_ms = 2.5f, ema_alpha = 0.02f;
    float probe_timeout_ms = 400.0f;
    int consec_timeouts = 0, quarantine_hits = 0;
    float quarantine_rem = 0.0f, quarantine_base = 15.0f, quarantine_cap = 60.0f;

    void init(const std::string& n, float init_med) { name = n; baseline_ms = init_med; sigma_ms = sigma_min_ms; }
    float charge_threshold_ms() const { return baseline_ms + std::max(3.0f * sigma_ms, 6.0f); }
    float break_threshold_ms() const { return baseline_ms + std::max(6.0f * sigma_ms, 18.0f); }
    float charge_rel() const { return (charge_threshold_ms() - baseline_ms) / std::max(baseline_ms, 1.0f); }
    float break_rel() const { return (break_threshold_ms() - baseline_ms) / std::max(baseline_ms, 1.0f); }
    void tick(float dt) { if (quarantine_rem > 0.0f) quarantine_rem = std::max(0.0f, quarantine_rem - dt); }

    float observe(float rtt_ms, bool is_timeout) {
        if (is_timeout || rtt_ms >= probe_timeout_ms) {
            ++consec_timeouts;
            if (consec_timeouts >= 2 && quarantine_rem <= 0.0f) {
                float mult = std::pow(2.0f, static_cast<float>(std::min(quarantine_hits, 2)));
                quarantine_rem = std::min(quarantine_base * mult, quarantine_cap);
                ++quarantine_hits;
            }
            return break_rel() * 1.25f;
        }
        consec_timeouts = 0;
        if (rtt_ms < break_threshold_ms()) {
            float dev = std::fabs(rtt_ms - baseline_ms);
            baseline_ms = ema_alpha * rtt_ms + (1.0f - ema_alpha) * baseline_ms;
            sigma_ms = std::max(sigma_min_ms, ema_alpha * (1.4826f * dev) + (1.0f - ema_alpha) * sigma_ms);
        }
        return std::max(0.0f, (rtt_ms - baseline_ms) / std::max(baseline_ms, 1.0f));
    }
};

struct Barrier {
    enum Phase { FREE = 0, CHARGE = 1, BREAK = 2, DISCHARGE = 3 };
    Phase phase = FREE;
    float q_crit = 0.85f, tau = 6.0f, q = 0.0f, t_accum = 0.0f;

    void step(float excess, float sigma_rel, float break_rel, float dt) {
        if (excess >= break_rel && (phase == FREE || phase == CHARGE)) { phase = BREAK; q = std::max(q, q_crit); return; }
        if (phase == FREE) {
            if (excess > sigma_rel) { phase = CHARGE; t_accum = 0.0f; }
        } else if (phase == CHARGE) {
            if (excess > sigma_rel) { q += (excess - sigma_rel) * dt; t_accum += dt; if (q >= q_crit) phase = BREAK; }
            else { q *= std::exp(-dt / tau); if (q < 0.01f) { q = 0.0f; phase = FREE; } }
        } else if (phase == BREAK) { phase = DISCHARGE; }
        else if (phase == DISCHARGE) { q -= 0.35f * dt; if (q <= 0.0f) { q = 0.0f; phase = FREE; } }
    }
};
struct ProbeHead {
    static constexpr int N = 16;
    float map[N] = {0.0f}, r_scan = 0.0f, tau_probe = 3.5f, hot_crit = 0.018f;
    void scan(float s, float dt) {
        float decay = std::exp(-dt / tau_probe);
        for (int i = 0; i < N; ++i) map[i] *= decay;
        int idx = std::clamp(static_cast<int>(r_scan * (N - 1)), 0, N - 1);
        map[idx] += std::max(0.0f, s) * dt;
        r_scan = std::fmod(r_scan + dt * 1.7f, 1.0f);
    }
    float hotness() const {
        float avg = 0.0f, dev = 0.0f;
        for (int i = 0; i < N; ++i) avg += map[i];
        avg /= N;
        for (int i = 0; i < N; ++i) { float d = map[i] - avg; dev += d * d; }
        return dev / N;
    }
    int hotspot_sector() const {
        int best = 0;
        for (int i = 1; i < N; ++i) if (map[i] > map[best]) best = i;
        return best;
    }
};

struct Commutator {
    int tap = 0, turn = 0, desired_tap = 0, last_sector = -1;
    bool pending = false;
    float t = 3.1415926f;
    void update(Barrier& b, const ProbeHead& probe, float excess, float dt) {
        bool spot = (probe.hotness() > probe.hot_crit);
        if ((b.phase == Barrier::BREAK || spot) && tap == 0) { desired_tap = 1; pending = true; last_sector = probe.hotspot_sector(); }
        else if (b.phase == Barrier::FREE && !spot && tap == 1 && excess < 0.03f) { desired_tap = 0; pending = true; }
        if (pending) {
            t += 9.0f * dt;
            if (desired_tap == 1 && t >= 6.2831853f) { t = 0.0f; tap = 1; pending = false; ++turn; }
            else if (desired_tap == 0 && t >= 3.1415926f) { t = 3.1415926f; tap = 0; pending = false; }
        }
    }
    float blend_weight() const { return 0.5f * (1.0f + std::cos(t)); }
};

void replay_real_ping_log(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) return;
    NodeProfile n1, n8; n1.init("1.1.1.1", 55.0f); n8.init("8.8.8.8", 43.0f);
    Barrier b1, b8;
    std::string line; std::getline(in, line);
    int total = 0, charge_cnt = 0, break_cnt = 0;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string idx_s, ts_s, target, lat_s, status;
        std::getline(ss, idx_s, ','); std::getline(ss, ts_s, ','); std::getline(ss, target, ',');
        std::getline(ss, lat_s, ','); std::getline(ss, status, ',');
        if (target.empty() || lat_s.empty()) continue;
        float rtt = std::stof(lat_s);
        bool is_to = (status.find("OK") == std::string::npos);
        n1.tick(1.0f); n8.tick(1.0f);
        NodeProfile& node = (target == "8.8.8.8") ? n8 : n1;
        Barrier& bar = (target == "8.8.8.8") ? b8 : b1;
        float ex = node.observe(rtt, is_to);
        bar.step(ex, node.charge_rel(), node.break_rel(), 1.0f);
        if (bar.phase == Barrier::CHARGE) ++charge_cnt;
        if (bar.phase == Barrier::BREAK || bar.phase == Barrier::DISCHARGE) ++break_cnt;
        ++total;
    }
    std::cout << "\n--- Real Ping Log Replay (" << path << ", N=" << total << ") ---\n" << std::fixed << std::setprecision(2);
    std::cout << "Node 8.8.8.8 -> EMA Base: " << n8.baseline_ms << " ms | CHARGE: " << n8.charge_threshold_ms() << " ms | BREAK: " << n8.break_threshold_ms() << " ms | Quarantines: " << n8.quarantine_hits << "\n";
    std::cout << "Node 1.1.1.1 -> EMA Base: " << n1.baseline_ms << " ms | CHARGE: " << n1.charge_threshold_ms() << " ms | BREAK: " << n1.break_threshold_ms() << " ms | Quarantines: " << n1.quarantine_hits << "\n";
    std::cout << "Governor Triggers -> CHARGE: " << charge_cnt << " | BREAK/DAMP: " << break_cnt << "\n";
}

int main() {
    NodeProfile active; active.init("1.1.1.1", 55.0f);
    Barrier bar; ProbeHead probe; Commutator com;
    std::mt19937 rng(42); std::normal_distribution<float> jitter(0.0f, 1.5f);
    std::ofstream csv("torustap_log.csv");
    csv << "time_s,base_ms,out_ms,excess,q,hotness,sector,phase,tap,turn\n";
    const float dt = 0.05f;
    int hotspot_triggers = 0; float max_hotness = 0.0f;
    for (int i = 0; i < 800; ++i) {
        float time_s = i * dt; active.tick(dt);
        float base_ms = 55.0f + jitter(rng) + ((std::fmod(time_s, 7.0f) < 0.25f) ? 16.0f : 0.0f) + ((time_s >= 22.0f && time_s <= 32.0f) ? 24.0f : 0.0f);
        float ex = active.observe(base_ms, false);
        probe.scan(ex, dt); bar.step(ex, active.charge_rel(), active.break_rel(), dt);
        int prev_tap = com.tap; com.update(bar, probe, ex, dt);
        if (prev_tap == 0 && com.tap == 1 && com.last_sector >= 0) ++hotspot_triggers;
        float hot = probe.hotness(); if (hot > max_hotness) max_hotness = hot;
        float damp = (com.tap == 1) ? (0.45f * com.blend_weight()) : 0.0f;
        float out_ms = base_ms - (base_ms - active.baseline_ms) * damp;
        csv << std::fixed << std::setprecision(3) << time_s << "," << base_ms << "," << out_ms << "," << ex << "," << bar.q << "," << hot << "," << probe.hotspot_sector() << "," << bar.phase << "," << com.tap << "," << com.turn << "\n";
    }
    csv.close();
    std::cout << "=== TorusTap v7.8 (Per-Node Calibrated Governor) ===\n";
    std::cout << "Full Torus Turns:      " << com.turn << "\n";
    std::cout << "Hotspot Detections:    " << hotspot_triggers << " (peak sector #" << probe.hotspot_sector() << ")\n";
    std::cout << "Max Spatial Hotness:   " << std::fixed << std::setprecision(5) << max_hotness << "\n";
    std::cout << "Final Charge q:        " << std::fixed << std::setprecision(3) << bar.q << "\n";
    replay_real_ping_log("ping_log.csv");
    return 0;
}
