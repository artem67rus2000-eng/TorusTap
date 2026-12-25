# TorusTap

Single-pass adaptive sharpening shader for ReShade, written and tuned for older/low-end GPUs (tested on an AMD Radeon R7 250 2GB DDR3 at 1680x1050).

The main goal was to clean up TAA/upscaling blur without triggering VRAM allocation spikes, dark halos around character silhouettes, or sharpening grain on flat surfaces.

## How it works

- **Zero extra VRAM (`0.000 MiB`):** Everything runs in a single pass directly into the backbuffer without intermediate render targets.
- **2D hyperbolic response (`rsqrt`):** Instead of hard clamping (`clamp`) or heavy `pow()` calls, contrast peaks are compressed smoothly via `(x * tau) / sqrt(tau^2 + x^2 + epsDelta^2)`.
- **Gradient-rotated golden ring:** Uses an inner cross (`1.0 px`) and a rotated outer ring (`1.618 px` via `sincos`) aligned to the local gradient to avoid stair-stepping on diagonal edges and thin UI fonts.
- **Depth-aware edge guard:** Samples linearized depth across the inner cross to break the filter across object silhouettes and prevent dark outlines.
- **Noise gate & highlight/shadow protection:** Suppresses low-amplitude sub-threshold noise (`smoothstep^2`) and rolls off response near pure black and bright highlights.

## Performance

Tested in *Deep Rock Galactic* and *Pathfinder: Wrath of the Righteous* (`1680x1050`, 10-bit buffer, Radeon R7 250):
- **GPU time:** `~1.19 ms`
- **VRAM usage:** `0.000 MiB`

## Installation

1. Copy `TorusTap_Hyperbolic2D.fx` into your game's `reshade-shaders\Shaders` folder.
2. Reload ReShade in-game and enable `TorusTap_Hyperbolic2D`.
3. Make sure your depth buffer is properly configured in ReShade's **Add-ons / Generic Depth** tab so the silhouette guard works as intended.
## Screenshots

### Deep Rock Galactic (1680x1050, 10-bit buffer)
<img width="1024" height="640" alt="image(5)" src="https://github.com/user-attachments/assets/14371c9b-616b-4d14-9234-2ab1cfe44331" />
### ReShade Statistics (`1.198 ms GPU`, `0.000 MiB VRAM`)
![ReShade Stats](shot_stats.jpg)


