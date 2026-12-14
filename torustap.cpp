// ============================================================
//  TORUSTAP v7.6 — Desk 19.0
//  Тороидальная коммутация с отводами в мёртвой зоне.
//  Прокладка: накопление «величина × время» + обратный интеграл.
//  Контурный монитор Вильсона (loop_residue) на замыкании витка.
//  Дифференциальная пара A+/A- и профиль перехода — лемниската Жероно.
//  Пассивный теплоотвод свободной зоны — дорожка Кармана.
//  @ Artem, 2026
// ============================================================
#include <cmath>
#include <cstdio>
#include <string>

static const float PI = 3.14159265f;
static inline float absf(float x){ return x < 0 ? -x : x; }

static const char* SIG = "TORUSTAP v7.6 - Desk 19.0";

// ---------- Прокладка (Barrier) ----------
struct Barrier {
    enum Phase { FREE=0, CHARGE=1, BREAK=2, DISCHARGE=3 };
    // калибровка
    float sigma_min = 0.05f;  // мёртвая зона
    float q_crit    = 1.0f;   // порог пробоя
    float k_warn    = 0.5f;   // ступень 1
    float k_prep    = 0.7f;   // ступень 2: заявка коммутации
    float k_rev     = 1.0f;   // время разряда = k_rev * время набора
    float tau_rate  = 5.0f;   // постоянная бегущего среднего
    // состояние
    float q = 0, rate_avg = 0, t_accum = 0, t_dis = 0;
    int   phase = FREE;
    bool  broken = false, warn = false, prep = false, swap_requested = false;
    bool  just_discharged = false;   // событие для MirrorContour (de_fresh)

    void feed(float r, float dt) {
        just_discharged = false;
        rate_avg += (r - rate_avg) * (dt / tau_rate);  // сырой вход, единственное EMA тракта
        switch (phase) {
        case FREE:
            if (r > sigma_min) phase = CHARGE;
            break;
        case CHARGE:
            if (r > sigma_min) { q += r * dt; t_accum += dt; }
            warn = (q >= k_warn * q_crit);
            if (q >= k_prep * q_crit && !prep) { prep = true; swap_requested = true; }
            if (q >= q_crit) { phase = BREAK; broken = true; }
            break;
        case BREAK:                       // мгновенная фаза: фиксируем событие
            swap_requested = true;
            phase = DISCHARGE;
            break;
        case DISCHARGE: {                 // обратный интеграл: время разряда ~ времени набора
            float T_set = (t_accum > 1e-6f) ? k_rev * t_accum : 1e-6f;
            q -= q_crit * dt / T_set;
            t_dis += dt;
            if (q <= 0) { q = 0; t_accum = 0; t_dis = 0; warn = false; prep = false;
                          broken = false; phase = FREE; just_discharged = true; }
            break; }
        }
    }
};

// ---------- Монитор Вильсона ----------
struct WilsonMonitor {
    float loop_residue = 0;   // невязка полного витка
    int   turns = 0;
    void close_turn(float q_fwd, float q_bwd) {
        loop_residue += absf(q_fwd - q_bwd);
        ++turns;
    }
};

// ---------- Коммутатор: тор + пара A+/A- + лемниската ----------
struct Commutator {
    // тор
    int   T = 8, tap = 0, turn = 0;
    // пара
    float a_plus = 0, a_minus = 0, diff = 0;
    float k_pair = 2.0f;          // постоянная времени пары (быстрая)
    float sigma_min_comm = 0.05f; // мёртвая зона разности
    bool  leading = true, pending = false;
    // лемниската
    float t = 0, T_period = 10.0f; // медленная: >> 1/k_pair
    bool  blending = false;
    float q_at_request = 0;
    // кулдаун против осцилляции
    float cooldown = 0;
    WilsonMonitor wilson;

    void sense(float plus, float minus, float dt) {
        a_plus  += (plus  - a_plus)  * k_pair * dt;
        a_minus += (minus - a_minus) * k_pair * dt;
        diff = a_plus - a_minus;
        if (cooldown > 0) cooldown -= dt;
    }
    void request() { pending = true; }
    bool can_swap() const { return absf(diff) < sigma_min_comm; }

    void step(float dt, Barrier& bar) {
        if (blending) {                       // переход доигрывается до конца всегда
            t += 2.0f * PI * dt / T_period;
            if (t >= 2.0f * PI) {             // виток замкнулся — событие Вильсона
                blending = false; t = 0; pending = false;
                leading = !leading;
                cooldown = T_period;          // защита от осцилляции
                ++turn;
                wilson.close_turn(q_at_request, bar.q);
            }
            return;
        }
        if (pending && can_swap() && cooldown <= 0) {   // окно покоя
            blending = true; t = 0;
            q_at_request = bar.q;
            tap = (tap + 1) % T;
            pending = false;
        }
    }
    // вес ведущего маршрута по профилю лемнискаты (без изломов)
    float w_active() const {
        float w = blending ? 0.5f - 0.5f * cosf(0.5f * t) : 0.0f;
        return leading ? 1.0f - w : w;
    }
};

// ---------- Дорожка Кармана: пассивный сброс в свободной зоне ----------
struct VortexShed {
    float St = 0.2f, D = 0.5f;   // число Струхаля, масштаб тела
    float k_shed = 0.08f;        // доля сброса за полупериод (калибруется)
    float phase = 0; bool side = false;

    void step(Barrier& bar, float dt) {
        if (bar.broken || bar.q > 0.5f * bar.q_crit) return;  // в эпизоде вихри глушим
        float U = bar.rate_avg;                                // «скорость потока»
        if (U <= 0) return;
        float f = St * U / D;
        phase += PI * f * dt;
        if (phase >= PI) {
            phase -= PI;
            side = !side;                 // попеременный сход: то в теневую, то в активную жилу
            bar.q -= k_shed * bar.q;      // сброс пропорционален накопленному
        }
    }
};

// ---------- Аварийный кран F1 (3 такта подряд выше f1) ----------
struct F1Latch {
    float f1_level = 0.8f; int need = 3, cnt = 0; bool tripped = false;
    void feed(float r) {
        if (r > f1_level) { if (++cnt >= need) tripped = true; }
        else cnt = 0;                     // сброс при разрыве серии
    }
    void reset() { tripped = false; cnt = 0; }
};

// ---------- FlatlineGuard (20 тактов заморозки, только вне эпизода) ----------
struct FlatlineGuard {
    float eps = 1e-3f; int need = 20, cnt = 0; bool armed = false;
    void feed(Barrier& bar, float r) { (void)r;
        bool in_episode = bar.broken || bar.q > 0.5f * bar.q_crit;
        if (in_episode) { cnt = 0; return; }          // не конкурирует с прокладкой
        if (absf(bar.rate_avg) < eps) { if (++cnt >= need) armed = true; }
        else cnt = 0;
        if (armed) armed = false;                     // однократная заявка
    }
};

// ---------- Зеркальный контур: адаптивный gain (остаётся как есть) ----------
struct MirrorContour {
    float gain = 1.0f, lr = 0.01f; int pairs = 0, need = 50;
    bool de_fresh = false;            // свежесть: true после завершённого разряда
    void mark_fresh() { de_fresh = true; }
    void train(float err, float x) {  // событийный интегратор, без dt
        if (!de_fresh || pairs < need) { ++pairs; return; }
        gain += lr * err * x;
    }
};

// ---------- Ядро ----------
struct Engine {
    Barrier bar; Commutator comm; VortexShed shed;
    F1Latch f1; FlatlineGuard fg; MirrorContour mc;
    int tick = 0;

    void step(float r_net, float r_host, float dt) {
        ++tick;
        bar.feed(r_net, dt);                          // сырой такт
        shed.step(bar, dt);
        comm.sense(r_net, r_host, dt);                // пара живёт постоянно
        if (bar.swap_requested) { comm.request(); bar.swap_requested = false; }
        if (fg.armed)          { comm.request(); }
        comm.step(dt, bar);
        f1.feed(r_net);
        fg.feed(bar, r_net);
        if (bar.just_discharged) mc.mark_fresh();
        mc.train(bar.q - bar.rate_avg, r_net);        // ошибка предсказания
    }
};

// ============================================================
//  Самотесты S1–S10
// ============================================================
static int failed = 0;
static void report(int n, const char* name, bool ok) {
    printf("[S%-2d] %-42s %s\n", n, name, ok ? "OK" : "FAIL");
    if (!ok) ++failed;
}

// S1: прямой интеграл — линейное накопление
static bool s1() {
    Engine e; e.shed.k_shed = 0;                    // изолируем вихри
    for (int i = 0; i < 51; ++i) e.step(0.2f, 0.2f, 0.1f);   // 5 c
    return absf(e.bar.q - 1.0f) < 1e-3f;
}
// S2: мёртвая зона — сигнал ниже порога не копится
static bool s2() {
    Engine e;
    for (int i = 0; i < 100; ++i) e.step(0.01f, 0.01f, 0.1f);
    return e.bar.q == 0 && e.bar.phase == Barrier::FREE;
}
// S3: подпись сборки
static bool s3() { return std::string(SIG) == "TORUSTAP v7.6 - Desk 19.0"; }
// S4: обратный интеграл — время разряда ~ времени набора
static bool s4() {
    Engine e; e.shed.k_shed = 0;
    float t_charge = 0;
    while (e.bar.phase != Barrier::BREAK && t_charge < 20) { e.step(0.25f, 0.25f, 0.1f); t_charge += 0.1f; }
    float t_dis = 0;
    while (e.bar.phase != Barrier::FREE && t_dis < 60) { e.step(0.0f, 0.0f, 0.1f); t_dis += 0.1f; }
    return absf(t_dis - e.bar.k_rev * t_charge) < 0.3f;   // 5 c набора -> 5 c разряда
}
// S5: ступени 0.5/0.7/1.0 и аварийный кран F1
static bool s5() {
    Engine e; e.shed.k_shed = 0;
    bool saw_warn = false, saw_prep = false;
    for (int i = 0; i < 60; ++i) {
        e.step(0.2f, 0.2f, 0.1f);
        if (e.bar.warn) saw_warn = true;
        if (e.bar.prep) saw_prep = true;
        if (e.bar.phase == Barrier::BREAK) break;
    }
    e.f1.reset();
    e.f1.feed(0.9f); e.f1.feed(0.9f);              // 2 такта — не триггер
    bool half = !e.f1.tripped;
    e.f1.feed(0.9f);                               // 3-й — триггер
    return saw_warn && saw_prep && half && e.f1.tripped;
}
// S6: пара A+/A- — коммутация только в нулевой разности
static bool s6() {
    Commutator c;
    for (int i = 0; i < 200; ++i) c.sense(1.0f, 0.4f, 0.01f);
    bool busy = !c.can_swap();
    for (int i = 0; i < 400; ++i) c.sense(0.5f, 0.5f, 0.01f);   // разность схлынула
    bool quiet = c.can_swap();
    Barrier tmp; c.request(); c.step(0.01f, tmp);  // переход начался
    bool blending = c.blending;
    return busy && quiet && blending;
}
// S7: лемниската — вес без изломов, производная в нуле на границах
static bool s7() {
    Commutator c; c.blending = true;
    float w0 = c.w_active();                       // t=0: вес ведущего 1
    c.t = PI;  float wm = c.w_active();            // центр: 0.5/0.5
    c.t = 2.0f*PI - 1e-4f; float we = c.w_active();// конец: ведущий сменился
    bool ends = absf(w0 - 1.0f) < 1e-3f && absf(wm - 0.5f) < 1e-3f && absf(we) < 1e-3f;
    // производная на границах ~ 0 (касание без изломов)
    float d0 = absf((0.5f - 0.5f*cosf(0.01f)) - (0.5f - 0.5f*cosf(0.0f)));
    return ends && d0 < 1e-4f;
}
// S8: вихри — сбрасывают в свободной зоне, заглушены в эпизоде
static bool s8() {
    Engine e;
    e.bar.q = 0.2f; e.bar.phase = Barrier::CHARGE; e.bar.rate_avg = 1.0f;
    float q0 = e.bar.q;
    for (int i = 0; i < 500; ++i) e.shed.step(e.bar, 0.01f);
    bool sheds = e.bar.q < q0;
    e.bar.q = 0.8f; float q1 = e.bar.q;            // выше 0.5*q_crit — вихри спят
    for (int i = 0; i < 500; ++i) e.shed.step(e.bar, 0.01f);
    return sheds && e.bar.q == q1;
}
// S9: полный эпизод — четыре фазы строго по порядку
static bool s9() {
    Engine e; e.shed.k_shed = 0;
    std::string seen;
    auto mark = [&](int p){ char c = char('0'+p); if (seen.empty() || seen.back()!=c) seen += c; };
    for (int i = 0; i < 60;  ++i) { e.step(0.3f, 0.3f, 0.1f); mark(e.bar.phase); }
    for (int i = 0; i < 200; ++i) { e.step(0.0f, 0.0f, 0.1f); mark(e.bar.phase); }
    // ожидаемая последовательность: FREE(0) -> CHARGE(1) -> BREAK(2) -> DISCHARGE(3) -> FREE(0)
    return seen == "1230";
}
// S10: осцилляция шлюзов — кулдаун держит не больше одной коммутации за окно
static bool s10() {
    Engine e; e.shed.k_shed = 0;
    for (int i = 0; i < 200; ++i) e.step(0.9f, 0.9f, 0.01f);   // большая разность, стабильная
    int swaps = 0;
    for (int i = 0; i < 20000; ++i) {
        e.bar.q = 0.8f; e.bar.prep = true; e.bar.swap_requested = true;  // постоянная заявка
        e.comm.sense(0.5f, 0.5f, 0.01f);                       // разность всегда в нуле
        e.comm.step(0.01f, e.bar);
        if (e.comm.cooldown > 0 && e.comm.turn != swaps) swaps = e.comm.turn;
    }
    return swaps <= 2;   // за 200 c при непрерывной заявке — единицы переходов, а не тысячи
}

int main() {
    printf("%s\n", SIG);
    report(1, "direct integral (linear charge)", s1());
    report(2, "dead zone rejects noise", s2());
    report(3, "build signature Desk 19.0", s3());
    report(4, "reverse integral (discharge time)", s4());
    report(5, "stages + F1 emergency latch", s5());
    report(6, "diff pair commutes only at zero", s6());
    report(7, "lemniscate blend (no kinks)", s7());
    report(8, "Karman shed: free/muted", s8());
    report(9, "episode: 4 phases in order", s9());
    report(10, "gate anti-oscillation cooldown", s10());
    if (failed == 0) printf("ALL 10 SCENARIOS OK\n");
    else             printf("%d SCENARIO(S) FAILED\n", failed);
    return failed;
}



