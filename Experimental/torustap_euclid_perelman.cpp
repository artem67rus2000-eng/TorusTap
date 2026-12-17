#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

struct PointEP {
    int idx;
    float raw_ms;
    float out_ms;
    float uX;
    float uY;
    float inv_euclid;
    float perelman_F;
    bool  active;
};

struct EuclidPerelmanEngine {
    float prev_raw = 0.0f, prev2_raw = 0.0f, prev_delta = 0.0f;
    float prev_uX = 0.0f, prev_uY = 0.0f, prev_uZ = 0.0f;
    float euclid_arc_int = 0.0f;
    float feedback_B = 0.0f;
    int   step = 0, active_cnt = 0;

    PointEP step_process(int idx, float raw, float& base, bool is_to) {
        if (!is_to && raw < base + 18.0f) base = 0.02f * raw + 0.98f * base;

        if (step == 0) { prev_raw = prev2_raw = raw; }
        else if (step == 1) { prev2_raw = prev_raw; prev_raw = raw; }
        float d1 = raw - prev_raw;
        float d2 = raw - 2.0f * prev_raw + prev2_raw;
        if (step >= 2) { prev2_raw = prev_raw; prev_raw = raw; }

        feedback_B *= (d1 * prev_delta < 0.0f) ? 0.15f : 0.45f;
        prev_delta = d1;

        float uX = (raw - base - 0.25f * feedback_B) / 18.0f;
        float uY = d1 / 22.0f;
        float uZ = d2 / 22.0f;

        float ds = (step == 0) ? 0.0f : std::sqrt(
            (uX - prev_uX) * (uX - prev_uX) +
            (uY - prev_uY) * (uY - prev_uY) +
            (uZ - prev_uZ) * (uZ - prev_uZ)
        );
        prev_uX = uX; prev_uY = uY; prev_uZ = uZ;
        ++step;

        // Обратный интеграл Евклида: I_Euclid^(-1) = 1 / (1 + integral(ds))
        euclid_arc_int = 0.65f * euclid_arc_int + ds;
        float inv_euclid = 1.0f / (1.0f + euclid_arc_int);

        // Внутри скобок — функционал Перельмана: (R + |grad f|^2) * exp(-f)
        float f_pot = 0.5f * (uX * uX + uY * uY + uZ * uZ);
        float perelman_bracket = (std::fabs(uZ) + (uX * uX + uY * uY)) * std::exp(-0.35f * f_pot);

        float line_CB = (uX - 0.65f * uY + 0.35f * uZ) - 0.65f;
        float rad_R   = std::sqrt(2.0f * f_pot);

        bool peak_breach = (uX > 0.35f && line_CB > 0.0f) || (uX > 0.25f && rad_R > 1.15f);
        float out = raw;

        if (peak_breach) {
            ++active_cnt;
            float breach = std::max(0.0f, line_CB) + 0.45f * std::max(0.0f, rad_R - 0.95f);
            float gain = std::tanh((1.0f - inv_euclid) * (perelman_bracket + 1.35f * breach) * 1.45f);
            float corr = gain * (raw - base) * 0.90f;
            feedback_B = corr;
            out = std::max(base * 0.92f, raw - corr);
        } else {
            feedback_B *= 0.30f;
            euclid_arc_int *= 0.40f;
        }

        return {idx, raw, out, uX, uY, inv_euclid, perelman_bracket, peak_breach};
    }
};

std::vector<PointEP> run_file(const std::string& path, const std::string& label, bool verbose_ticks) {
    std::ifstream in(path);
    std::vector<PointEP> pts;
    if (!in.is_open()) return pts;
    std::string line; std::getline(in, line);

    float base1 = 55.0f, base8 = 43.0f;
    EuclidPerelmanEngine eng1, eng8;
    double sq_raw = 0.0, sq_out = 0.0;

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
        EuclidPerelmanEngine& eng = (target == "8.8.8.8") ? eng8 : eng1;

        PointEP p = eng.step_process(idx, raw, base, is_to);
        sq_raw += (raw - base) * (raw - base);
        sq_out += (p.out_ms - base) * (p.out_ms - base);
        pts.push_back(p);

        if (verbose_ticks && (idx == 471 || idx == 473)) {
            std::cout << "  -> Tick #" << idx << ": Raw=" << raw << " ms -> Out=" << p.out_ms
                      << " ms | InvEuclid=" << p.inv_euclid << " | Perelman(F)=" << p.perelman_F << "\n";
        }
    }

    int N = (int)pts.size();
    double rms_raw = std::sqrt(sq_raw / std::max(1, N));
    double rms_out = std::sqrt(sq_out / std::max(1, N));
    std::cout << label << " (N=" << N << "): RMS " << rms_raw << " -> " << rms_out
              << " ms (" << (100.0 * (1.0 - rms_out / rms_raw)) << "%) | Breaches: "
              << (eng1.active_cnt + eng8.active_cnt) << "/" << N << "\n";
    return pts;
}

int main() {
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "\n=== INVERSE EUCLID INTEGRAL * [PERELMAN FUNCTIONAL] ===\n";
    run_file("C:\\Users\\Artem\\TorusTap\\ping_log.csv",         "[1] Morning Calm Log", false);
    run_file("C:\\Users\\Artem\\TorusTap\\ping_log_holdout.csv", "[2] Evening Holdout Log", false);
    auto pts = run_file("C:\\Users\\Artem\\TorusTap\\ping_log_fresh.csv", "[3] Fresh Independent Holdout", true);

    std::ofstream html("C:\\Users\\Artem\\TorusTap\\Experimental\\euclid_perelman_plot.html");
    html << "<!DOCTYPE html><html><head><meta charset='utf-8'><title>Euclid * Perelman</title>"
         << "<style>body{background:#0f111a;color:#e2e8f0;font-family:Segoe UI,sans-serif;margin:18px}"
         << ".row{display:flex;gap:16px}canvas{background:#161925;border:1px solid #2d3748;border-radius:8px}"
         << ".ctrl{margin:12px 0;display:flex;gap:12px;align-items:center}button{background:#2563eb;color:#fff;border:none;padding:6px 14px;border-radius:6px;cursor:pointer}"
         << "input[type=range]{width:420px}</style></head><body>"
         << "<h2>Обратный интеграл Евклида &times; [Функционал Перельмана] на чертеже A &mdash; C(0) &mdash; R &mdash; B</h2>"
         << "<div class='ctrl'><button id='btn'>Пауза / Старт</button>"
         << "<input id='sl' type='range' min='0' max='" << (pts.size() - 1) << "' value='470'>"
         << "<span id='info'></span></div>"
         << "<div class='row'><canvas id='diag' width='440' height='400'></canvas>"
         << "<canvas id='plot' width='760' height='400'></canvas></div><script>\nconst pts = [";
    for (size_t i = 0; i < pts.size(); ++i) {
        html << "[" << pts[i].idx << "," << pts[i].raw_ms << "," << pts[i].out_ms << ","
             << pts[i].uX << "," << pts[i].uY << "," << (pts[i].active ? 1 : 0) << ","
             << pts[i].inv_euclid << "," << pts[i].perelman_F << "]" << (i + 1 < pts.size() ? "," : "");
    }
    html << "];\nlet cur = 470, run = false; const sl = document.getElementById('sl'), info = document.getElementById('info');\n"
         << "document.getElementById('btn').onclick = ()=>{ run = !run; };\n"
         << "sl.oninput = ()=>{ run = false; cur = +sl.value; render(); };\n"
         << "function render(){\n"
         << "  const d = pts[cur]; sl.value = cur;\n"
         << "  info.innerHTML = `Такт #${d[0]} | Сырой: <b>${d[1].toFixed(1)} ms</b> &rarr; Выход: <b style='color:#10b981'>${d[2].toFixed(1)} ms</b> | I_Euclid<sup>-1</sup>: <b>${d[6].toFixed(3)}</b> | [Перельман F]: <b>${d[7].toFixed(3)}</b>`;\n"
         << "  const cD = document.getElementById('diag').getContext('2d'); cD.clearRect(0,0,440,400);\n"
         << "  const cx = 200, cy = 190, sc = 55;\n"
         << "  cD.fillStyle='rgba(16,185,129,0.08)'; cD.beginPath(); cD.arc(cx, cy, 1.15*sc, 0, 6.28); cD.fill();\n"
         << "  cD.strokeStyle='#64748b'; cD.lineWidth=2;\n"
         << "  cD.beginPath(); cD.moveTo(20,cy-12); cD.lineTo(420,cy-12); cD.moveTo(20,cy+12); cD.lineTo(420,cy+12); cD.stroke();\n"
         << "  cD.beginPath(); cD.moveTo(cx,20); cD.lineTo(cx,380); cD.stroke();\n"
         << "  cD.beginPath(); cD.moveTo(40,350); cD.lineTo(390,30); cD.stroke();\n"
         << "  cD.strokeStyle = d[5] ? '#f59e0b' : '#38bdf8'; cD.lineWidth=2.5;\n"
         << "  cD.beginPath(); cD.moveTo(cx+20, cy-25); cD.lineTo(cx+195, cy+165); cD.stroke();\n"
         << "  cD.fillStyle='#e2e8f0'; cD.fillText('A (+)', 24, cy-18); cD.fillText('R', 405, cy-18);\n"
         << "  cD.fillText('Y', cx+8, 30); cD.fillText('C (0)', cx-34, cy-18); cD.fillText('X*', cx+8, 370); cD.fillText('Z', 46, 335); cD.fillText('B (×)', cx+165, cy+155);\n"
         << "  for(let k=Math.max(0,cur-15); k<=cur; k++){\n"
         << "    let px = Math.max(20, Math.min(420, cx + pts[k][3]*sc));\n"
         << "    let py = Math.max(20, Math.min(380, cy - pts[k][4]*sc));\n"
         << "    cD.fillStyle = (k===cur) ? (pts[k][5]?'#f59e0b':'#10b981') : 'rgba(168,85,247,0.35)';\n"
         << "    cD.beginPath(); cD.arc(px, py, k===cur?6:3, 0, 6.28); cD.fill();\n"
         << "  }\n"
         << "  const cP = document.getElementById('plot').getContext('2d'); cP.clearRect(0,0,760,400);\n"
         << "  cP.strokeStyle='#ef4444'; cP.lineWidth=1.2; cP.beginPath();\n"
         << "  pts.forEach((p,i)=>{let x=i/pts.length*760, y=380-Math.min(p[1],410)/420*350; i?cP.lineTo(x,y):cP.moveTo(x,y);}); cP.stroke();\n"
         << "  cP.strokeStyle='#10b981'; cP.lineWidth=2.0; cP.beginPath();\n"
         << "  pts.forEach((p,i)=>{let x=i/pts.length*760, y=380-Math.min(p[2],410)/420*350; i?cP.lineTo(x,y):cP.moveTo(x,y);}); cP.stroke();\n"
         << "  let mx = cur/pts.length*760; cP.strokeStyle='#f59e0b'; cP.beginPath(); cP.moveTo(mx,10); cP.lineTo(mx,390); cP.stroke();\n"
         << "}\n"
         << "setInterval(()=>{ if(run){ cur = (cur + 1) % pts.length; render(); } }, 60); render();\n"
         << "</script></body></html>";
    html.close();
    return 0;
}
