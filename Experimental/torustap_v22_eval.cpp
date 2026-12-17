#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <cmath>
#include <iomanip>
#include <algorithm>

struct Pt { int idx; float raw, out, cx, cy, emf, radInert; int act; };

std::vector<Pt> run_inductive(const std::string& path, const std::string& label, bool verbose) {
    std::ifstream in(path);
    std::vector<Pt> pts;
    if (!in.is_open()) return pts;
    std::string line; std::getline(in, line);

    float b1 = 55.0f, b8 = 43.0f, p1 = 0, p2 = 0, pd = 0, prev_rE = 0, ind_flux = 0, fb = 0;
    int step = 0, breaches = 0;
    double sqR = 0, sqO = 0;

    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string s0, s1, tgt, s3, st;
        std::getline(ss, s0, ','); std::getline(ss, s1, ',');
        std::getline(ss, tgt, ','); std::getline(ss, s3, ','); std::getline(ss, st, ',');
        if (tgt.empty() || s3.empty()) continue;

        int idx = std::stoi(s0);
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
        float r2 = uX * uX + uY * uY + uZ * uZ;
        float rE = std::hypot(uX, uY);
        float drE = (step == 0) ? 0.0f : (rE - prev_rE);
        prev_rE = rE; ++step;

        float inert_radical = (std::fabs(uZ) + uX * uX + uY * uY) / std::pow(1.0f + r2 * r2, 0.25f);
        float strike = std::max(0.0f, drE) + 0.35f * std::max(0.0f, uX);
        ind_flux = 0.55f * ind_flux + strike;
        float back_emf = ind_flux * std::sqrt(1.0f + rE);

        float sc = 1.0f / std::sqrt(1.0f + 0.22f * rE * rE);
        float cx = uX * sc, cy = uY * sc;

        // Новая ось B: пересекает верхнюю полуось Y (uX=0, uY=+0.65) и идёт вниз-вправо к B(x)
        float line_BY = (uY + 0.85f * uX + 0.30f * uZ) - 0.65f;
        float radR = std::sqrt(r2);
        bool br = (uX > 0.20f && line_BY > 0.0f) || (uX > 0.30f && radR > 1.15f);
        float out = raw;

        if (br) {
            ++breaches;
            float ov = std::max(0.0f, line_BY) + 0.45f * std::max(0.0f, radR - 0.95f);
            float gain = std::tanh(0.45f * back_emf * (inert_radical + ov));
            float corr = gain * (raw - base) * 0.92f;
            fb = corr;
            out = std::max(base * 0.92f, raw - corr);
        } else {
            fb *= 0.30f; ind_flux *= 0.35f;
        }

        sqR += (raw - base) * (raw - base);
        sqO += (out - base) * (out - base);
        pts.push_back({idx, raw, out, cx, cy, back_emf, inert_radical, br ? 1 : 0});

        if (verbose && (idx == 495 || idx == 497)) {
            std::cout << "  -> Tick #" << idx << ": Raw=" << raw << " -> Out=" << out
                      << " ms | BackEMF=" << back_emf << " | InertRad=" << inert_radical << "\n";
        }
    }
    int N = (int)pts.size();
    std::cout << label << " (N=" << N << "): RMS " << std::sqrt(sqR / N) << " -> " << std::sqrt(sqO / N)
              << " ms (" << 100.0 * (1.0 - std::sqrt(sqO / sqR)) << "%) | Breaches: " << breaches << "/" << N << "\n";
    return pts;
}

int main() {
    std::cout << std::fixed << std::setprecision(2) << "\n=== AXIS B INTERSECTING UPPER Y + BACK-INDUCTION ===\n";
    run_inductive("C:\\Users\\Artem\\TorusTap\\ping_log.csv",         "[1] Morning Calm Log", false);
    run_inductive("C:\\Users\\Artem\\TorusTap\\ping_log_holdout.csv", "[2] Evening Holdout Log", false);
    run_inductive("C:\\Users\\Artem\\TorusTap\\ping_log_fresh.csv", "[3] Previous Holdout (Dec 16)", false); auto pts = run_inductive("C:\\Users\\Artem\\TorusTap\\ping_log_v22_holdout.csv", "[4] NEW v2.2 HOLDOUT (Dec 17)", false);
    int N = (int)pts.size();
    std::ofstream h("C:\\Users\\Artem\\TorusTap\\Experimental\\back_induction_plot.html");
    h << "<!DOCTYPE html><html><meta charset='utf-8'><body style='background:#0f111a;color:#e2e8f0;font-family:sans-serif;margin:16px'>"
      << "<h3>Ось B пересекает верхнюю Y + Обратная индукция (Back-EMF)</h3>"
      << "<button id='b'>Пауза/Старт</button> <input id='s' type='range' min='0' max='" << N-1 << "' value='494' style='width:380px'> <span id='t'></span>"
      << "<div style='display:flex;gap:14px;margin-top:10px'><canvas id='c1' width='430' height='430'></canvas><canvas id='c2' width='430' height='430'></canvas></div><script>\nconst P=[";
    for (int i = 0; i < N; ++i)
        h << "[" << pts[i].idx << "," << pts[i].raw << "," << pts[i].out << "," << pts[i].cx << "," << pts[i].cy << "," << pts[i].act << "," << pts[i].emf << "," << pts[i].radInert << "]" << (i+1<N?",":"");
    h << "];let k=494,run=0;const s=document.getElementById('s'),t=document.getElementById('t');document.getElementById('b').onclick=()=>run=!run;s.oninput=()=>{run=0;k=+s.value;draw();};\n"
      << "function draw(){const d=P[k];s.value=k;t.innerHTML=`#${d[0]} | ${d[1].toFixed(0)}&rarr;<b style='color:#10b981'>${d[2].toFixed(1)}ms</b> | BackEMF:<b>${d[6].toFixed(2)}</b> | InertRad:<b>${d[7].toFixed(2)}</b>`;\n"
      << "const a=c1.getContext('2d'),b=c2.getContext('2d'),cx=215,cy=215,R=190;a.clearRect(0,0,430,430);b.clearRect(0,0,430,430);\n"
      << "[a,b].forEach(g=>{g.strokeStyle='#38bdf8';g.lineWidth=2;g.beginPath();g.arc(cx,cy,R,0,6.283);g.stroke();});\n"
      << "a.fillStyle='rgba(16,185,129,0.1)';a.beginPath();a.arc(cx,cy,R*0.42,0,6.283);a.fill();a.strokeStyle='#64748b';a.lineWidth=1.5;\n"
      << "a.beginPath();a.moveTo(cx-R,cy-9);a.lineTo(cx+R,cy-9);a.moveTo(cx-R,cy+9);a.lineTo(cx+R,cy+9);a.moveTo(cx,cy-R);a.lineTo(cx,cy+R);a.moveTo(cx-134,cy+134);a.lineTo(cx+134,cy-134);a.stroke();\n"
      << "a.strokeStyle=d[5]?'#f59e0b':'#38bdf8';a.lineWidth=2.5;a.beginPath();a.moveTo(cx-115,cy-151);a.lineTo(cx+152,cy+114);a.stroke();\n"
      << "a.fillStyle='#e2e8f0';a.fillText('A(+)',cx-R+10,cy-14);a.fillText('R',cx+R-20,cy-14);a.fillText('Y',cx+6,cy-R+16);a.fillText('C(0)',cx-32,cy-14);a.fillText('B(×)',cx+118,cy+112);\n"
      << "for(let j=Math.max(0,k-18);j<=k;j++){a.fillStyle=j==k?(P[j][5]?'#f59e0b':'#10b981'):'rgba(168,85,247,0.4)';a.beginPath();a.arc(cx+P[j][3]*R*0.48,cy-P[j][4]*R*0.48,j==k?6:3,0,6.283);a.fill();}\n"
      << "b.strokeStyle='#334155';b.beginPath();b.arc(cx,cy,R*0.25,0,6.283);b.stroke();\n"
      << "[[1,'#ef4444',1.1],[2,'#10b981',1.8]].forEach(([idx,col,w])=>{b.strokeStyle=col;b.lineWidth=w;b.beginPath();P.forEach((p,i)=>{let ang=i/P.length*6.283-1.571,r=R*Math.tanh(p[idx]/210);let x=cx+r*Math.cos(ang),y=cy+r*Math.sin(ang);i?b.lineTo(x,y):b.moveTo(x,y);});b.closePath();b.stroke();});\n"
      << "let ac=k/P.length*6.283-1.571;b.strokeStyle='#f59e0b';b.beginPath();b.moveTo(cx,cy);b.lineTo(cx+R*Math.cos(ac),cy+R*Math.sin(ac));b.stroke();}\n"
      << "setInterval(()=>{if(run){k=(k+1)%P.length;draw();}},60);draw();</script></body></html>";
    return 0;
}

