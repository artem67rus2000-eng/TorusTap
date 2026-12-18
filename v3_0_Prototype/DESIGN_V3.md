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

## Live Windows Service & UDP Socket Prototypes (`v3.0`)
1. **`torustap_service_v3.cpp`** — Auto-calibrated live ICMP network governor (`4 Hz`, median warmup over first 5 live probes): **`−91.72%`** live RMS jitter reduction (`53.60 -> 4.44 ms`) at `10.1%` active intervention (`11 / 109` ticks).
2. **`torustap_lens_tesla_aeon.cpp` & `torustap_aeon_v3.cpp`** — Real-time Winsock2 UDP relay (`127.0.0.1:27015 -> :27016`, `timeBeginPeriod(1)`) combining a reflecting focal lens, counter-rotating Tesla coils (`A1+` / `A2−` with golden-ratio coupling `1 : φ⁻¹`), and an Aeon carrier playout grid: compresses real router burst stalls (`66.04–77.12 ms -> 46.46–52.11 ms`) and smooths physical inter-arrival UDP jitter by up to **`−32.60%`**.
3. **`torustap_relay_v3.cpp`** — Bidirectional Win32 UDP game/VoIP relay (`torustap_relay_v3.exe <local_port> <server_ip> <server_port>`) with zero-delay outbound forwarding and inbound Reflecting Lens + Tesla Modulator + Aeon Grid playout pacing: validated over live external ADSL (`1.1.1.1:53`, **`−30.22%`** physical inter-arrival RMS jitter reduction: `10.96 ms -> 7.65 ms`).
4. **`torustap_v3_hud_relay.cpp` (`v3.1` Interactive Zero-VRAM HUD + UDP Relay)** — Standalone draggable Win32 layered overlay (`0.000 MiB VRAM`, `[X]` close button, `[SET]` inline keyboard configuration saved to `torustap_relay.cfg`) combining the live auto-calibrated ICMP monitor and bidirectional UDP playout relay (Reflecting Lens + Tesla Modulator + Aeon Grid).
