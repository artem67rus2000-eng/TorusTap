# TorusTap v4.1


Lightweight, zero-VRAM post-processing shaders for ReShade (DX11) and an adaptive network telemetry governor built and validated on legacy low-end hardware (**AMD Radeon R7 250 2 GB GDDR3**, `1680×1050`, 8 Mbit ADSL).

## 1. Graphics Stack (ReShade, DX11)

Two single-pass, **0.000 MiB VRAM** shaders designed to stay well under 1 ms on 2014-era GDDR3 hardware (alongside the 2-pass `TorusTap_Unified.fx` temporal profile):

- **`TorusTap_TransistorLayers.fx`** — Edge-preserving "coronagraph" contrast pass with adjustable bright-UI protection (`uiGuardLow` / `uiGuardHigh`).
  - *Pathfinder: Wrath of the Righteous* (`1680×1050`, DX11): **`0.314 ms GPU`**, `0.000 MiB` VRAM.
  - *Deep Rock Galactic* (`1680×1050`, DX11): **`0.714 ms GPU`** (`MainPass`) vs **`2.905 ms GPU`** for legacy `TorusTap_GFX` (**4× faster** on the same scene).
- **`TorusTap_OrigamiSphere.fx`** — Isometric mountain/valley crease filter (`k / (1 + |k|)`) with zero global luminance drift (`0.000000` conservation drift): **`0.545 ms GPU`**, `0.000 MiB` VRAM.

## 2. Network Governor (`Experimental/torustap_p2d_circle.cpp`)

An adaptive display-signal smoothing and gating loop (`Back-EMF` induction + 2D Perelman functional inscribed in a Euclidean circle + `B × Y` barrier).

> **Important honesty note:** The network governor **smooths the displayed signal — it does not reduce physical packet RTT**. All barrier decisions (`B × Y`) are evaluated strictly on **raw probes** (logged alongside the smoothed output so real channel degradation is never masked).

### Validation Results (`N=600` per log, `1 Hz` polling, `probe_timeout = 400 ms`)

| Dataset | Role | Raw RMS Jitter | After (`torustap_p2d_circle`) | Reduction | Barrier Activity |
|---|---|---|---|---|---|
| `ping_log.csv` (Calm morning) | Design / iteration | `28.13 ms` | **`2.68 ms`** | **`−90.47%`** | `70 / 600` (`11.7%` — sleeps in quiet windows) |
| `ping_log_holdout.csv` (Evening + YouTube) | Design / iteration | `102.78 ms` | **`10.23 ms`** | **`−90.05%`** | `297 / 600` (`49.5%`) |
| `ping_log_fresh.csv` (Dec 16 holdout) | Design / iteration | `86.86 ms` | **`9.10 ms`** | **`−89.52%`** | `298 / 600` (`49.7%`) |
| **`ping_log_v22_holdout.csv` (Dec 17)** | **Zero-tuning independent holdout** | `83.02 ms` | **`9.28 ms`** | **`−88.82%`** | `194 / 600` (`32.3%`) |

*(Note: logs 1–3 were used during architectural exploration; log 4 was collected after freezing all parameters in `torustap_p2d_circle.cpp`.)*

## 3. Design Notes & Ablation Results

- **Three-tier probe classification (`probe_timeout = 400 ms`):** replies `<= 400 ms` are classified as *live samples*; replies in `400–4000 ms` as *spikes (`TIMEOUT_SPIKE`)*; replies `> 4000 ms` or losses as *timeouts (`TIMEOUT`)*. Both spikes and timeouts are clamped to `250.00 ms` in the display smoothing loop.
- **Convergence plateau (`~88.8%–90.5%`):** Replacing the 2D Perelman bracket with counter-rotating infinity lobes (`torustap_infinity_loop.cpp`: `88.84%` on log 4) or Neumann–Seeliger exponential screening + Charlier density (`torustap_seeliger.cpp`: `88.82%` on log 4) yields identical results within `0.02–0.09` percentage points. At peak deviations `tanh` saturates (`gain ≈ 1.0`), confirming we have reached the structural ceiling of a 1 Hz discrete barrier filter. `torustap_p2d_circle.cpp` is kept as the canonical `v2.2` baseline.
- **Negative result — 1D origami tile collapse (`torustap_origami_infinity.cpp`):** Porting 2D spatial origami collapse (`iso_fold >= 0.22`) into 1D ping telemetry dropped suppression to `76.02%–86.08%` because sustained timeout plateaus (`uX ≈ uY`) close the crease prematurely. Origami folding belongs strictly in 2D/3D spatial shaders (`TorusTap_OrigamiSphere.fx`), not 1D time series.
- **Negative result — Piecewise `sincos` approximation (`TorusTap_Unified_Piecewise.fx`):** Replacing `sincos` with 4 linear segments in HLSL (`1.069 ms GPU`) yielded no speedup over hardware `MUFU` (`0.674–1.062 ms`), proving GDDR3 is bottlenecked by `6× tex2D` memory bandwidth.

See [VALIDATION.md](VALIDATION.md) for the full reproducibility checklist and raw CSV logs.

## 4. Roadmap (`v3.0` Architecture Blueprint)

All research blueprints for the next major version (`v3.0` — live background Windows QoS/packet governor) are preserved in [`v3_0_Prototype/`](v3_0_Prototype/):
- **Counter-Rotating Coils (`A1+` / `A2−`) & Golden Ratio Coupling ($\varphi \approx 1.618$):** Incommensurate coil speeds (`1 : φ⁻¹`) and golden flux split (`61.8%` core damping / `38.2%` bottom return arc to `B1` rotor) eliminate manual decay constants (`torustap_golden_v3.cpp`).
- **Four Circulation Flows & Willmore / Möbius Intersection:** Laminar `Node 0` bypass, opposing vortex streams, one-way `L+ / L−` core channels, and bottom rotor drainage (`DESIGN_V3.md`).
- **Gardner Fibonacci Diagonal Shear (`3/8` vs `2/5`):** Cassini parity slit (`torustap_gardner_shear.cpp`).

## Architecture v4.1 — Symmetric Keel Roll Bridge $(P, P^{-1})$ & ALU Micro-Optimizations
- **Closed Symmetric Predicate Pair $(P, P^{-1})$:**
  - **Direct Upper Rim Predicate $P(L_{\max}, L_{\min})$:** Attenuates positive gain as luminance approaches clipping (`fHighlightProtect`), preventing bloom and washout on bright white backgrounds.
  - **Inverse Lower Keel Predicate $P^{-1}(L_{\max}, L_{\min}) \equiv P(L_{\min}, L_{\max})$ & `shadowGuard`:** Swaps the shadow/highlight roles on the lower keel rails to stabilize exposure roll and preserve stone/armor detail in deep dark scenes without crushing shadows into pure black.
- **Branchless Quadratic Gradient Rotor ($\Delta^2$):** Aligns secondary golden-ratio taps along diagonal edges proportionally to squared gradient energy while collapsing to zero ($\Delta^2 \to 0$) on flat textures for zero idle shimmer.
- **GCN 1.0 / Low-End ALU Micro-Optimizations (`0.000 MiB VRAM`):** Uses fused multiply-rsqrt (`x * t * rsqrt(t * t + x * x)`), hardware `sincos()`, and fast reciprocal depth weighting (`rcp()`) instead of transcendental `exp()`.
