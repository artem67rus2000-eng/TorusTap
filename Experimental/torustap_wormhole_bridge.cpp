#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

struct SamplePoint {
    int idx;
    float raw_ms;
    float base_ms;
    float v_coord;
    float twist_angle;
    float out_ms;
    bool  wormhole_open;
};

int main() {
    std::ifstream in("C:\\Users\\Artem\\TorusTap\\ping_log_fresh.csv");
    if (!in.is_open()) { std::cout << "Файл ping_log_fresh.csv не найден!\n"; return 1; }
    std::string line; std::getline(in, line);

    float base1 = 55.0f, base8 = 43.0f;
    float prev_raw = 43.0f, v_lat = 0.0f, twist_phase = 0.0f;
    bool has_prev = false;

    std::vector<SamplePoint> trace;
    double sq_raw = 0.0, sq_out = 0.0;
    int wormhole_entries = 0;

    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string idx_s, ts_s, target, lat_s, status;
        std::getline(ss, idx_s, ','); std::getline(ss, ts_s, ',');
        std::getline(ss, target, ','); std::getline(ss, lat_s, ','); std::getline(ss, status, ',');
        if (target.empty() || lat_s.empty()) continue;

        int idx = std::stoi(idx_s);
        float lat = std::stof(lat_s);
        bool is_to = (status.find("OK") == std::string::npos);
        float raw = is_to ? 250.0f : lat;

        float& base = (target == "8.8.8.8") ? base8 : base1;
        if (!is_to && raw < base + 18.0f) base = 0.02f * raw + 0.98f * base;
        if (!has_prev) { prev_raw = raw; has_prev = true; }

        float dev = raw - base;
        float jump = raw - prev_raw;
        prev_raw = raw;

        bool trigger = (dev > 24.0f) || (std::fabs(jump) > 28.0f);
        float out = raw;

        if (trigger || std::fabs(v_lat) > 0.04f) {
            if (trigger) {
                ++wormhole_entries;
                float impulse = std::tanh(dev / 45.0f);
                v_lat = std::clamp(v_lat + 0.85f * impulse, -1.0f, 1.0f);
            }
            twist_phase += 1.5707963f;
            float mobius_flip = std::cos(twist_phase);
            float bridge_cut = std::fabs(v_lat) * dev * 0.84f;
            out = std::max(base * 0.92f, raw - bridge_cut);
            v_lat *= 0.42f * mobius_flip;
        } else {
            v_lat = 0.0f;
            twist_phase = 0.0f;
        }

        sq_raw += (raw - base) * (raw - base);
        sq_out += (out - base) * (out - base);
        trace.push_back({idx, raw, base, v_lat, twist_phase, out, (std::fabs(v_lat) > 0.04f || trigger)});
    }

    int N = (int)trace.size();
    double rms_raw = std::sqrt(sq_raw / std::max(1, N));
    double rms_out = std::sqrt(sq_out / std::max(1, N));

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "\n=== TOPOLOGICAL WORMHOLE BRIDGE (1D THREAD <-> 2D MOBIUS STRIP) ===\n";
    std::cout << "Samples (N):          " << N << "\n";
    std::cout << "Raw RMS Jitter:       " << rms_raw << " ms\n";
    std::cout << "Bridge Output RMS:    " << rms_out << " ms (" << (100.0 * (1.0 - rms_out / rms_raw)) << "% reduction)\n";
    std::cout << "Wormhole Transitions: " << wormhole_entries << " entries onto 2D strip\n";

    std::ofstream html("C:\\Users\\Artem\\TorusTap\\Experimental\\wormhole_bridge_plot.html");
    html << "<!DOCTYPE html><html><head><meta charset='utf-8'><title>TorusTap 1D->2D Mobius Bridge</title>"
         << "<style>body{background:#0f111a;color:#e2e8f0;font-family:Segoe UI,sans-serif;margin:20px}"
         << "canvas{background:#161925;border:1px solid #2d3748;border-radius:8px;display:block;margin-bottom:16px}</style></head><body>"
         << "<h2>Топологический мост: 1D-нить (v=0) &harr; 2D-лента Мёбиуса (v &isin; [-1, +1])</h2>"
         << "<p>Сырой RMS: <b>" << rms_raw << " ms</b> &rarr; После моста: <b>" << rms_out << " ms</b> (снижение <b>"
         << (100.0 * (1.0 - rms_out / rms_raw)) << "%</b>), переходов на ленту: <b>" << wormhole_entries << "</b></p>"
         << "<canvas id='c1' width='1200' height='320'></canvas>"
         << "<canvas id='c2' width='1200' height='220'></canvas>"
         << "<script>const data = [\n";
    for (int i = 0; i < N; ++i) {
        html << "[" << trace[i].idx << "," << trace[i].raw_ms << "," << trace[i].out_ms << "," << trace[i].v_coord << "]"
             << (i + 1 < N ? "," : "");
    }
    html << "];\n"
         << "function draw(){\n"
         << "  const c1=document.getElementById('c1').getContext('2d'), c2=document.getElementById('c2').getContext('2d');\n"
         << "  const W=1200, H1=320, H2=220, n=data.length;\n"
         << "  c1.strokeStyle='#ef4444'; c1.lineWidth=1.2; c1.beginPath();\n"
         << "  data.forEach((d,i)=>{let x=i/n*W, y=H1-Math.min(d[1],420)/430*(H1-30)-15; i?c1.lineTo(x,y):c1.moveTo(x,y);}); c1.stroke();\n"
         << "  c1.strokeStyle='#10b981'; c1.lineWidth=2.0; c1.beginPath();\n"
         << "  data.forEach((d,i)=>{let x=i/n*W, y=H1-Math.min(d[2],420)/430*(H1-30)-15; i?c1.lineTo(x,y):c1.moveTo(x,y);}); c1.stroke();\n"
         << "  c1.fillStyle='#ef4444'; c1.fillText('Красный: исходный сигнал на 1D-нити (ms)', 15, 20);\n"
         << "  c1.fillStyle='#10b981'; c1.fillText('Зелёный: выход после моста через 2D-ленту Мёбиуса (ms)', 320, 20);\n"
         << "  c2.strokeStyle='#475569'; c2.beginPath(); c2.moveTo(0,H2/2); c2.lineTo(W,H2/2); c2.stroke();\n"
         << "  c2.strokeStyle='#a855f7'; c2.lineWidth=1.6; c2.beginPath();\n"
         << "  data.forEach((d,i)=>{let x=i/n*W, y=H2/2 - d[3]*(H2/2-20); i?c2.lineTo(x,y):c2.moveTo(x,y);}); c2.stroke();\n"
         << "  c2.fillStyle='#a855f7'; c2.fillText('Фиолетовый: поперечная координата v на 2D-ленте Мёбиуса (серая линия v=0 — спокойная 1D-нить, выбросы уходят в горловину ±v)', 15, 20);\n"
         << "} draw();</script></body></html>";
    html.close();
    return 0;
}
