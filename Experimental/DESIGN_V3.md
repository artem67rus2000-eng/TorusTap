# TorusTap v3.0 Architecture Notes — Counter-Rotating Coils (`A1+` / `A2−`)

**Status:** Architectural blueprint for `v3.0` (live background Windows daemon / real-time packet governor, deferred until after `v2.2` public release and user feedback).

## Core Topology

1. **Counter-Rotating Coils (`A1+` and `A2−`):**
   - Upper coil `A1 (+)` rotates at `+ω`, intersecting both the purple Willmore curvature loop ($W \propto H^2$) and the green `4π` Möbius strip to feed the upper diode gate `L+` into the central core (`ЯДРО`).
   - Lower coil `A2 (−)` rotates in the opposite direction (`−ω`), intersecting the lower loop/strip crossing to feed `L−` and close the red return arc (`B1`) via the bottom rotor.
2. **Differential Flux Cancellation at `Node 0`:**
   - Under steady-state conditions, the counter-rotating fluxes (`+Φ` and `−Φ`) cancel out at the central balance node (`0`), keeping the governor completely idle (`zero intervention`).
   - Asymmetric spikes or drops break flux symmetry and induce differential EMF proportional to the loop/strip intersection rate, routing correction directly through `L+` / `L−` without relying on a 1 Hz discrete CSV replay.

## Golden Ratio Anti-Resonance Coupling (φ ≈ 1.618034)

To prevent standing-wave beating between the counter-rotating coils (`A1+` / `A2−`) and the four circulation flows:
- **Incommensurate Coil Frequencies:** Upper coil `A1 (+)` runs at `+ω` while lower coil `A2 (−)` runs at `−ω / φ` (`≈ −0.618034 ω`), preventing phase lock on periodic packet bursts.
- **Golden Flux Split:** Core energy splits by `φ⁻¹` (`61.8%`) for immediate peak damping and `φ⁻²` (`38.2%`) into the bottom return current (red arc to `B1` rotor) for smooth drainage.
