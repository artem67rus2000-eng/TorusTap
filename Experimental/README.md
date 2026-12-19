# TorusTap Experimental Lab (v3.2-exp)

Experimental single-pass HLSL shaders (`0.000 MiB VRAM`) and native Win32/GDI C++ geometric visualizers.

## Shaders (`Experimental/*.fx`)
- **`TorusTap_AdaptiveGPU.fx`**: Unified single-pass shader with `Lite (Radeon R7 250 / Low-End)` and `Ultra (Modern GPU)` profiles, golden-ratio nested fractal brackets (`1.0 -> 1.618 -> 2.618 -> 4.236`), Z-buffer silhouette occlusion guard, floating pivot auto-balance (`I-Z-Y` wedge), and `UI Guard`.
- **`TorusTap_DepthFractal.fx`**: Z-buffer silhouette-aware golden fractal pass.
- **`TorusTap_WheelerGolden.fx`**: Dual-ring (`1.0` / `1.618`) shader with C1 smootherstep bridge and noise floor suppression.

## Interactive C++ Geometry Visualizers (`Experimental/*.cpp`)
- **`twin_well_euclid_viewer.cpp`**: Twin-well (`Z-` / `Z`) symmetry around inflection node `R(0,0)` with free-floating pivot `I(t)` and active wedge `(I-Z-Y)` intersection solver.
- **`mobius_r2_r3_viewer.cpp`**: Co-rotating 3D ribbon (`C+` on edge <-> `C-` flat on plane) with golden ratio scaling (`R2 = 1.618 R1`) and seamless Wheeler bridge.
- **`nvidia_frame_warp_viewer.cpp`**: Reference visualization of projective homography + `1/Z` parallax + disocclusion hole for side-by-side mathematical comparison.
