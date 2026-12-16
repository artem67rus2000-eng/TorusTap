# TorusTap Validation Protocol

Reusable checklist for validating a release candidate. Every number in
release notes must be reproducible by following this document.

## 0. Reproducibility rules (read first)

- **Parameter freeze.** All thresholds and gains must be committed to the
  repo *before* running validation on a fresh log. Tuning on the same log
  you report results on makes it a training set, not a holdout.
- **Raw data, not curated.** Full logs (CSV) are committed alongside results.
- **Metric definitions.** To avoid cross-document discrepancies:
  - `RMS jitter` is computed on the *filtered* series minus its own
    baseline (median of the raw series), i.e.
    `RMS = sqrt(mean((x_i - median(x))^2))` over live samples only.
  - `Live sample` = probe that returned OK within the ping timeout window.
    Timeout handling must be documented (see 2.3) — a reply slower than the
    governor's `probe_timeout` is either a timeout or a live sample, never both.
- **Version pinning.** Every result row must carry: commit hash, shader
  file + SHA-256 (first 16 chars), exact game and resolution.

## 1. Environment

- GPU: AMD Radeon R7 250 2 GB GDDR3 (reference low-end rig)
- Resolution / API: 1680×1050, DirectX 11
- GPU timing: ReShade Statistics / PresentMon (or equivalent)
- Game: Pathfinder: Wrath of the Righteous (primary), second title optional

## 2. Network governor (`Experimental/torustap_full_dual.cpp`)

### 2.1 Fresh holdout log collection
- [ ] New log collected from scratch, N=600, 1 s interval
- [ ] A different time-of-day / background load than existing logs
- [ ] Background load documented (e.g. "1080p60 YouTube stream on same host")
- [ ] Log columns: timestamp, node, raw RTT (ms), status (OK/TIMEOUT)

### 2.2 Sanity checks (do before any processing)
- [ ] Recompute median / max / RMS from the raw CSV independently —
      values must match the report to two decimals
- [ ] Max live RTT vs `probe_timeout`: consistent (250.00 ms timeout substitution vs raw ICMP max)
- [ ] Timeout rate recorded for both logs

### 2.3 Runs
- [ ] Calm morning log (`ping_log.csv`): report RMS before/after, smoothed
      peak, pulse counts, **false-trigger count**
- [ ] Fresh evening/loaded holdout: RMS before/after, smoothed peak,
      pulse counts, Node 0 activity share
- [ ] Pass criteria: RMS reduction ≥ 40% on fresh holdout; 0 false
      triggers on calm log; no phase drift over the full window

### 2.4 Report wording
- [ ] Peaks described as **smoothed display signal**, not "network speedup"
      (an actual 725 ms packet still took 725 ms — the loop stabilizes
      control/UX, not physics)

## 3. Graphics (ReShade, DX11)

- [ ] Per-shader GPU time (ms) and VRAM (MiB) measured in the same session
- [ ] Visual soak ≥ 30 min per shader: no flicker, no dark halos on light
      UI, no vignette artifacts (e.g. inventory screens)
- [ ] `uiGuard` uniforms (`uiGuardLow/High`) exercised: default values +
      one alternate scene with different exposure; defaults documented
- [ ] Negative results recorded too (e.g. "piecewise envelope: no gain,
      bottleneck is tex2D count") — they save others the same dead end

## 4. Results table (append to release notes)

| Metric | v2.0 | Candidate (`v2.1-exp`) | Fresh holdout |
|---|---|---|---|
| RMS jitter (calm / loaded), ms | `8.81 / 58.55` | `4.46 / 17.17` | *awaiting run* |
| Reduction % | `−68.67% / −43.04%` | `−84.14% / −83.29%` | *awaiting run* |
| Smoothed peak (calm / loaded), ms | `— / 421.49` | `84.32 / 150.84` | *awaiting run* |
| Active pulses (calm / loaded) | `— / 235` | `96 / 346` | *awaiting run* |
| GPU time (1-pass / 2-pass), ms | `0.521 / 0.674–1.062` | `0.314 (1-pass)` | — |
| VRAM, MiB | `0.000 / 0.421` | `0.000` | — |

## 5. Known limitations (must ship in release notes)

- Temporal/dual loop is a smoothing/gating layer: it does not reduce real RTT
- Long-horizon phase accumulation (hours) untested; monitor the 4π cycle counter
- Heuristic thresholds (`uiGuard`, deadzone) are exposure-dependent —
  expose as uniforms, expect per-game tuning
