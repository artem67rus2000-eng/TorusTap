# Mathematical Operator Comparison: TorusTap (2D Hyperbolic Projection) vs. NVIDIA Image Scaling (NIS Sharpen)

This document provides a formal mathematical comparison between the single-pass spatial sharpening operator of **NVIDIA Image Scaling (NIS)** and the **TorusTap (`TorusTap_Hyperbolic2D`)** operator.

---

## 1. Formal Operator Definitions

### A. NVIDIA Image Scaling (NIS Sharpen)
In the open NIS specification (`NVScaler` / `NVSharpen`), the spatial sharpening operator is formulated as a piecewise-linear directional filter across four fixed axes ($0^\circ, 90^\circ, +45^\circ, -45^\circ$) bounded by a hard clamping interval:

1. **Directional Gradients and Laplacians:**
   $$g_h = |I_R - I_L|, \quad g_v = |I_D - I_U|, \quad g_{d1} = |I_{UR} - I_{DL}|, \quad g_{d2} = |I_{UL} - I_{DR}|$$
   $$L_h = I_0 - \frac{I_R + I_L}{2}, \quad L_v = I_0 - \frac{I_D + I_U}{2}, \quad L_{d1} = I_0 - \frac{I_{UR} + I_{DL}}{2}, \quad L_{d2} = I_0 - \frac{I_{UL} + I_{DR}}{2}$$

2. **Contrast-Adaptive Linear Weighting:**
   $$w_k = \frac{1}{1 + \alpha_{\text{nis}} \cdot g_k^2}, \quad \Delta_{\text{NIS}} = k_{\text{sharp}} \cdot \frac{\sum_{k \in \{h, v, d1, d2\}} w_k \cdot L_k}{\sum_{k} w_k}$$

3. **Piecewise-Linear Output Clamping:**
   $$I_{\text{out}} = \text{clamp}\left(I_0 + \Delta_{\text{NIS}}, \; I_{\min}, \; I_{\max}\right)$$

---

### B. TorusTap 2D Hyperbolic Operator (`TorusTap_Hyperbolic2D`)
**TorusTap** constructs a non-linear projection in a 2D hyperbolic metric with gradient-adaptive tap rotation, depth-discontinuity decoupling, and an explicit odd-fraction response kernel:

1. **Depth-Weighted Inner Cross Average ($M_1$):**
   $$w_i = \frac{1}{1 + \lambda_z |Z_0 - Z_i|}, \quad M_1 = \frac{\sum_{i=1}^{4} w_i I_i}{\sum_{i=1}^{4} w_i}$$

2. **Gradient-Adaptive Tap Rotation & Golden-Ratio Ring ($\phi = \frac{1+\sqrt{5}}{2} \approx 1.618034$):**
   $$\theta = \frac{\pi}{4} \cdot \text{sat}\left(18 \cdot |\nabla I|^2\right), \quad \vec{r}_2 = \phi \begin{pmatrix} \cos\theta & -\sin\theta \\ \sin\theta & \cos\theta \end{pmatrix} \vec{e}_1 \odot \vec{s}_{\text{px}}, \quad M_2 = \frac{1}{4}\sum_{j=1}^{4} I(\vec{x}_0 \pm \vec{r}_{2,j})$$
   where $\vec{s}_{\text{px}}$ denotes screen-space texel size (`ReShade::PixelSize`).

3. **$C^1$-Smooth Dipole Noise Gate ($\Gamma$):**
   $$x_0 = (I_0 - M_1) + \phi^{-1}(M_1 - M_2), \quad \Gamma(x_0) = \text{smoothstep}^2\left(f_0, 2.5 f_0, \max(|d_0|, |d_1|)\right), \quad x = x_0 \cdot \Gamma(x_0)$$

4. **Canonical Odd-Fraction 2D Hyperbolic Response ($z(x)$):**
   $$z(x) = \left( \frac{x \cdot \tau}{\pi\alpha \sqrt{\tau^2 + x^2 + (\varepsilon \Delta_\theta)^2}} \right) \cdot B(L)$$

   where:
   - $\varepsilon = 1 - \frac{1}{\sqrt{1 + |\nabla I|^2}}$ is the phase defect and $\Delta_\theta = |\nabla_{\vec{r}_2} I|$ is the rotated gradient magnitude;
   - $B(L) = \left(1 - \text{smoothstep}(f_{\text{hi}}, 0.88, L_{\max})\right) \cdot \text{smoothstep}(0.03, 0.18, L_{\min}) \cdot \text{clamp}\left(1 + \beta\left[L_{\max}(1 - L_{\min}) - \frac{L_{\max} - L_{\min}}{2}\right], 0.75, 1.35\right)$ is the local luminance envelope.

   **Key Algebraic & Engineering Properties:**
   - **Singularity-Free Origin ($z(0) = 0$):** Because the fraction inside parentheses has a strictly positive denominator ($\tau > 0$) and linear numerator $x$, $z(0) = 0$ without $\frac{0}{0}$ singularities or sign ambiguity.
   - **Odd Contrast Symmetry for Fixed Envelope:** For a given local luminance envelope $B(L)$, the kernel is strictly odd with respect to contrast deviation $x$: $z(-x) = -z(x)$, preventing artificial mid-tone bias on symmetric edges.
   - **Design Trade-off of $B(L)$:** Because $B(L)$ multiplies both shadow and highlight guards, extreme dual-bound transitions ($L_{\min} < 0.03$ adjacent to $L_{\max} > 0.88$) smoothly attenuate to zero to prevent clipping and ringing.
   - **Direct GPU Mapping:** Maps 1-to-1 to a single `rsqrt` hardware instruction (`(x * tau * invPiAlpha) * rsqrt(tau*tau + x*x + epsDelta*epsDelta)`).

---

## 2. Analytical Comparison of Operator Properties

| Mathematical Property | NVIDIA NIS Sharpen | TorusTap (`TorusTap_Hyperbolic2D`) | Practical Impact on Rendering |
| :--- | :--- | :--- | :--- |
| **Continuity & Smoothness** | **$C^0$ (Piecewise-Linear):** Derivative discontinuities at the `clamp(I_min, I_max)` bounds. | **$C^\infty$ in $x$ (Fixed Window) / $C^1$ Bounds:** Infinitely differentiable odd-fraction kernel in $x$ + Hermite polynomials (`smoothstep`), with piecewise-smooth $\text{sat}(\cdot)$ in $\theta$. | NIS hits a hard saturation wall; TorusTap asymptotically compresses high-contrast peaks along $x$. |
| **Behavior Near Zero ($x \to 0$)** | **Linear:** $\Delta_{\text{NIS}} \sim c \cdot x$ (amplifies arbitrarily small sub-threshold noise). | **Super-Linear Decay:** $x \sim x_0^5$ via $\text{smoothstep}^2$ in $\Gamma(x_0)$, yielding $\frac{\partial z}{\partial x_0}\big|_0 = 0$. | Zero first-order derivative at the origin suppresses flat-surface grain and upscaler noise. |
| **Contrast Symmetry** | Asymmetric window clamping (`I_min`, `I_max`) shifts local mid-tones on skewed histograms. | Odd contrast response $z(-x) = -z(x)$ for a fixed local envelope $B(L)$. | Preserves natural exposure on symmetric transitions without hard clipping. |
| **Sampling Isotropy** | **Discrete (4 fixed axes):** $0^\circ, 45^\circ, 90^\circ, 135^\circ$. | **Gradient-Adaptive Rotation:** Continuous angle $\theta \in [0, \frac{\pi}{4}]$ rotates tap offsets along local contour orientation. | Reduces staircase aliasing on oblique edges ($22.5^\circ$, $60^\circ$) and preserves 1px UI fonts. |
| **Domain Manifold** | Scalar luminance field $I: \mathbb{R}^2 \to \mathbb{R}$ only. | Fibered space $(I, Z): \mathbb{R}^2 \to \mathbb{R}^2$ with depth-jump metric $|Z_0 - Z_i|$. | When $|Z_0 - Z_i| \gg \lambda_z^{-1}$, $w_i \to 0$, decoupling convolution across object silhouettes (eliminates Gibbs halos). |
