# TorusTap Validation Protocol

Reusable checklist for validating a release candidate. Every number in
release notes must be reproducible by following this document.

## 0. Reproducibility rules (read first)

- **Parameter freeze.** All thresholds and gains in `Experimental/torustap_p2d_circle.cpp` were frozen prior to collecting the independent fourth holdout log (`ping_log_v22_holdout.csv`).
- **Raw data, not curated.** Full logs (CSV) are committed alongside results.
- **No masking of raw telemetry.** The governor logs raw RTT alongside the smoothed output, and all barrier/gating decisions (`B x Y`) are evaluated strictly on raw probes rather than smoothed state.
- **Three-tier probe classification (`probe_timeout = 400 ms`):**
  - **Live sample:** reply returned within `<= 400 ms` (max live: `396.00 ms` in Dec 16 holdout, `398,00 ms` in Dec 17 holdout).
  - **Spike (`TIMEOUT_SPIKE`):** reply in `400–4000 ms` (clamped to `250.00 ms` in the display smoothing loop).
  - **Timeout (`TIMEOUT`):** `> 4000 ms` or packet loss (clamped to `250.00 ms`).

## 1. Environment

- [x] GPU: AMD Radeon R7 250 2 GB GDDR3 (reference low-end rig)
- [x] Resolution / API: `1680x1050`, DirectX 11
- [x] Primary game: *Pathfinder: Wrath of the Righteous*
- [x] Secondary game: *Deep Rock Galactic* (`FSD-Win64-Shipping.exe`)

## 2. Network governor (`Experimental/torustap_p2d_circle.cpp`)

- [x] **Calm morning (`ping_log.csv`, N=600):** `28.13 -> 2.68 ms` (**`-90.47%`**) | Barrier breaches: `70 / 600` (`11.7%` — sleeps in quiet windows).
- [x] **Evening prime-time (`ping_log_holdout.csv`, N=600):** `102.78 -> 10.23 ms` (**`-90.05%`**) | Barrier breaches: `297 / 600` (`49.5%`).
- [x] **Dec 16 holdout (`ping_log_fresh.csv`, N=600):** `86.86 -> 9.10 ms` (**`-89.52%`**) | Barrier breaches: `298 / 600` (`49.7%`).
- [x] **Independent fresh holdout (`ping_log_v22_holdout.csv`, Dec 17, N=600, frozen parameters):** `83.02 -> 9.28 ms` (**`-88.82%`**) | Barrier breaches: `194 / 600` (`32.3%`) | Max live RTT: `398,00 ms`, Spikes: `20`, Timeouts: `12` (`2,00%`).

## 3. Graphics (ReShade, DX11)

- [x] *Pathfinder: Wrath of the Righteous* (`1680x1050`): `TorusTap_TransistorLayers.fx` = **`0.314 ms GPU`**, `0.000 MiB` VRAM; `TorusTap_OrigamiSphere.fx` = **`0.545 ms GPU`**, `0.000 MiB` VRAM.
- [x] *Deep Rock Galactic* (`1680x1050`): `TorusTap_TransistorLayers.fx` (`MainPass`) = **`0.714 ms GPU`**, `0.000 MiB` VRAM vs **`2.905 ms GPU`** for legacy `TorusTap_GFX` (4x faster).

## 4. Known limitations

- Display-signal smoothing/gating layer: stabilizes control/UX, does not reduce physical packet RTT.
- Exposure thresholds (`uiGuardLow/High`) are exposed as ReShade uniforms for per-game tuning.
