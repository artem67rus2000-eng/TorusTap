import math
import tkinter as tk

PHI = 1.61803398875
INV_PI_ALPHA = 1.0 / (math.pi * (PHI - 1.0))

class TorusTapRibbonSignals3D:
    def __init__(self, root):
        self.root = root
        self.root.title("TorusTap — Точная 3D-лента: внутренний (z=0) и внешние (+z / -z) сигналы")
        self.root.configure(bg="#0d0f14")

        self.yaw = 0.65
        self.pitch = 0.45
        self.last_x = 0
        self.last_y = 0
        self.phase_t = 0.0

        self.tau_var = tk.DoubleVar(value=0.07)
        self.twist_var = tk.DoubleVar(value=0.50)
        self.env_var = tk.DoubleVar(value=0.85)
        self.speed_var = tk.DoubleVar(value=1.00)

        self.canvas = tk.Canvas(root, width=1020, height=660, bg="#0d0f14", highlightthickness=0)
        self.canvas.pack(fill=tk.BOTH, expand=True)

        self.canvas.bind("<ButtonPress-1>", self.on_press)
        self.canvas.bind("<B1-Motion>", self.on_drag)

        ctrl = tk.Frame(root, bg="#161922", pady=8)
        ctrl.pack(fill=tk.X)

        self._add_slider(ctrl, "Кривизна гиперболы (Tau):", self.tau_var, 0.02, 0.30, 0.01)
        self._add_slider(ctrl, "Скручивание (0.5 = Мёбиус):", self.twist_var, 0.0, 1.0, 0.05)
        self._add_slider(ctrl, "Защитная огибающая B(L):", self.env_var, 0.20, 1.0, 0.05)
        self._add_slider(ctrl, "Скорость сигналов:", self.speed_var, 0.0, 3.0, 0.1)

        self.animate()

    def _add_slider(self, parent, label, var, frm, to, res):
        box = tk.Frame(parent, bg="#161922", padx=10)
        box.pack(side=tk.LEFT, expand=True, fill=tk.X)
        tk.Label(box, text=label, fg="#d0d6e2", bg="#161922", font=("Segoe UI", 9)).pack(anchor="w")
        s = tk.Scale(
            box, variable=var, from_=frm, to=to, resolution=res,
            orient=tk.HORIZONTAL, bg="#161922", fg="#64b5f6",
            troughcolor="#262b36", highlightthickness=0
        )
        s.pack(fill=tk.X)

    def on_press(self, event):
        self.last_x = event.x
        self.last_y = event.y

    def on_drag(self, event):
        dx = event.x - self.last_x
        dy = event.y - self.last_y
        self.yaw += dx * 0.008
        self.pitch = max(-1.45, min(1.45, self.pitch + dy * 0.008))
        self.last_x = event.x
        self.last_y = event.y

    def eval_point(self, u, v, tau, twist, env_b, z_boost=0.0):
        R_major = 2.15
        grad_mod = 0.25 * (1.0 + math.sin(3.0 * v) * 0.5)
        z_val = (u * tau * INV_PI_ALPHA / math.sqrt(tau * tau + u * u + grad_mod * grad_mod)) * env_b * 2.3 + z_boost

        angle_twist = v * twist
        r_local = u * 0.88 * math.cos(angle_twist) - z_val * math.sin(angle_twist)
        y_local = u * 0.88 * math.sin(angle_twist) + z_val * math.cos(angle_twist)

        rad = R_major + r_local
        x3 = rad * math.cos(v)
        z3 = rad * math.sin(v)
        y3 = y_local
        return x3, y3, z3

    def project(self, x, y, z, w, h):
        cy, sy = math.cos(self.yaw), math.sin(self.yaw)
        cp, sp = math.cos(self.pitch), math.sin(self.pitch)

        x1 = x * cy - z * sy
        z1 = x * sy + z * cy
        y2 = y * cp - z1 * sp
        z2 = y * sp + z1 * cp + 6.3

        fov = 530.0 / max(z2, 0.5)
        sx = w * 0.5 + x1 * fov
        sy_scr = h * 0.48 - y2 * fov
        return sx, sy_scr, z2

    def animate(self):
        # Полный цикл 4*pi нужен для бесшовного прохода по листу Мёбиуса (twist=0.5)
        self.phase_t = (self.phase_t + 0.032 * self.speed_var.get()) % (4.0 * math.pi)
        self.render()
        self.root.after(28, self.animate)

    def render(self):
        self.canvas.delete("all")
        w = self.canvas.winfo_width() or 1020
        h = self.canvas.winfo_height() or 660

        tau = self.tau_var.get()
        twist = self.twist_var.get()
        env_b = self.env_var.get()

        nu, nv = 14, 90
        grid = []
        for i in range(nu + 1):
            u = -1.0 + 2.0 * (i / nu)
            row = []
            for j in range(nv + 1):
                v = 2.0 * math.pi * (j / nv)
                x3, y3, z3 = self.eval_point(u, v, tau, twist, env_b)
                sx, sy, depth = self.project(x3, y3, z3, w, h)
                row.append((sx, sy, depth, u))
            grid.append(row)

        render_items = []

        # 1. Каркас сплошной 3D-ленты
        for i in range(nu):
            for j in range(nv):
                p00 = grid[i][j]
                p10 = grid[i + 1][j]
                p11 = grid[i + 1][j + 1]
                p01 = grid[i][j + 1]
                avg_d = 0.25 * (p00[2] + p10[2] + p11[2] + p01[2])
                u_mid = 0.5 * (p00[3] + p10[3])
                render_items.append((avg_d, "poly", u_mid, p00, p10, p11, p01))

        # 2. Дорожки сигналов:
        # - Внутренняя (u = 0.0): биссектриса z(0) = 0 (3 золотых импульса)
        # - Внешняя положительная (u = +0.68): ветвь +z (3 бирюзовых импульса)
        # - Внешняя отрицательная (u = -0.68): ветвь -z (3 пурпурных импульса)
        tracks = [
            (0.68, "#00f5ff", "#006c75", 1.0),
            (0.00, "#ffe600", "#7a6a00", 1.0),
            (-0.68, "#ff3df0", "#701469", -1.0),
        ]

        for u_track, head_col, tail_col, direction in tracks:
            for pulse_idx in range(3):
                base_v = (direction * self.phase_t + pulse_idx * (4.0 * math.pi / 3.0)) % (4.0 * math.pi)
                for step in range(6, -1, -1):
                    v_pos = (base_v - direction * step * 0.05) % (4.0 * math.pi)
                    pulse_amp = (1.0 - step / 7.0) * 0.14 * (1.0 if u_track >= 0 else -1.0)
                    x3, y3, z3 = self.eval_point(u_track, v_pos, tau, twist, env_b, z_boost=pulse_amp)
                    sx, sy, depth = self.project(x3, y3, z3, w, h)
                    radius = 2.3 + (1.0 - step / 7.0) * 4.2
                    col = "#ffffff" if step == 0 else (head_col if step <= 3 else tail_col)
                    render_items.append((depth - 0.04, "pulse", sx, sy, radius, col, step == 0))

        render_items.sort(key=lambda item: item[0], reverse=True)

        for item in render_items:
            if item[1] == "poly":
                _, _, u_mid, p00, p10, p11, p01 = item
                if abs(u_mid) < 0.15:
                    fill = "#3b3214"
                    outline = "#7a6824"
                elif u_mid > 0:
                    fill = "#112f40"
                    outline = "#1b4b66"
                else:
                    fill = "#311338"
                    outline = "#592066"
                self.canvas.create_polygon(
                    p00[0], p00[1], p10[0], p10[1], p11[0], p11[1], p01[0], p01[1],
                    fill=fill, outline=outline, width=1
                )
            else:
                _, _, sx, sy, r, col, is_head = item
                self.canvas.create_oval(
                    sx - r, sy - r, sx + r, sy + r,
                    fill=col, outline="#ffffff" if is_head else col, width=1
                )

        self.canvas.create_text(
            16, 16, anchor="nw", fill="#e0e6f0", font=("Segoe UI", 10, "bold"),
            text="Точная 3D-лента TorusTap: внутренний сигнал (золотая биссектриса z=0) и внешние (+z / -z)"
        )

if __name__ == "__main__":
    root = tk.Tk()
    app = TorusTapRibbonSignals3D(root)
    root.mainloop()
