# Experimental Prototypes

**v2.1 candidate status:** `validated` (see [../VALIDATION.md](../VALIDATION.md) and `../ping_log_fresh.csv`).  
**v2.2 candidate status:** `in progress` (`torustap_willmore_mobius.cpp` & `TorusTap_Willmore.fx` — awaiting fourth independent holdout run).

## Validated in `v2.1`
1. **`torustap_full_dual.cpp`** — Dual-loop network stabilizer (`4π` Möbius envelope + 4-valve differential core `A1+`, `A2−`, `L+`, `L−`, `Node 0` deadzone, anti-sawtooth detector): **`−84.14%`** (morning), **`−83.29%`** (evening), **`−83.05%`** (fresh holdout).
2. **`TorusTap_TransistorLayers.fx`** — Single-pass lightweight profile (`0.314 ms GPU` in *Pathfinder*, `0.714 ms GPU` in *Deep Rock Galactic*, `0.000 MiB` VRAM).
3. **`TorusTap_OrigamiSphere.fx`** — Isometric mountain/valley crease shader (`0.545 ms GPU`, `0.000 MiB` VRAM, zero global drift).

## `v2.2` Prototypes (Bending Energy / Willmore Curvature)
4. **`torustap_willmore_mobius.cpp`** — Minimizes second-difference bending curvature ($W \propto H^2$) inside the `4π` Möbius phase loop: **`−85.78%`** (morning), **`−84.90%`** (evening), **`−85.40%`** (fresh holdout, smoothed peak `106.52 ms`).
5. **`TorusTap_Willmore.fx`** — Single-pass GPU shader minimizing directional mean curvature $H^2 = H_x^2 + H_y^2$ with `Node 0` deadzone and `uiGuard`.

## v3.0 Blueprint & Golden Ratio Check
7. **`DESIGN_V3.md` & `torustap_golden_v3.cpp`** — Counter-rotating coils (`A1+` / `A2−`) with incommensurate golden-ratio speeds (`1 : φ⁻¹`) and golden flux split (`61.8%` core / `38.2%` bottom return arc): **`90.43% / 90.03% / 89.48% / 88.71%`** without manual decay constants (reserved for `v3.0` live background service).
