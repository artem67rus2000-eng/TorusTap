# Experimental Prototypes (`v2.1` Candidates)

**Candidate status:** `awaiting fresh-holdout run` (see [../VALIDATION.md](../VALIDATION.md)).  
All parameters in `torustap_full_dual.cpp` and `TorusTap_TransistorLayers.fx` are **frozen** prior to collecting the independent third log (`N=600`).

## Contents

1. **`torustap_full_dual.cpp`** — Dual-loop network stabilizer combining the outer `4π` Möbius envelope with the inner 4-valve differential core (`A1+`, `A2−`, `L+`, `L−`), `Node 0` deadzone, and anti-sawtooth direction-change detector (`feedback_red`).
   - *Calibration / previous logs (`N=600` each):* **`−84.14%`** RMS reduction on calm morning log (`28.13 -> 4.46 ms`), **`−83.29%`** on evening YouTube log (`102.78 -> 17.17 ms`, smoothed peak `725.00 -> 150.84 ms`).
2. **`TorusTap_TransistorLayers.fx`** — Single-pass lightweight profile (`0.314 ms GPU`, `0.000 MiB` VRAM on AMD Radeon R7 250 @ `1680×1050`, DX11) using algebraic transistor contrast gating (`Node 0` deadzone) and `uiGuardLow`/`uiGuardHigh` uniforms (zero light-UI darkening or flicker). Designed to sit alongside `TorusTap_Unified.fx` (full 2-pass temporal profile).
3. **`TorusTap_Unified_Piecewise.fx` & `torustap_lattice.cpp`** — Negative/ablation results: replacing `sincos` with 4 linear segments in pixel shader yielded `1.069 ms GPU` (no gain over `0.674–1.062 ms` because the bottleneck on GDDR3 is `6x tex2D` memory bandwidth, not `MUFU` math).
