import math

W, H = 256, 256
# Генерируем тестовый Z-буфер: плоские стены + острые рёбра геометрии + узкие стыки (долины)
z_buf = [[0.5 for _ in range(W)] for _ in range(H)]
for y in range(H):
    for x in range(W):
        # Ступенька-стена (гора)
        if 60 <= x <= 140 and 50 <= y <= 180:
            z_buf[y][x] = 0.85
        # Узкий стык-канавка (долина)
        if 175 <= x <= 178 and 30 <= y <= 220:
            z_buf[y][x] = 0.15
        # Диагональное ребро
        if abs((x - 40) - (y - 40)) <= 1 and 40 <= x <= 120:
            z_buf[y][x] = 0.95

thresh = 0.04
folded_nodes = 0
flat_nodes = 0
sum_orig = 0.0
sum_folded = 0.0
max_edge_err = 0.0

for y in range(1, H - 1):
    for x in range(1, W - 1):
        z0 = z_buf[y][x]
        zN, zS = z_buf[y - 1][x], z_buf[y + 1][x]
        zW, zE = z_buf[y][x - 1], z_buf[y][x + 1]

        # Дискретная кривизна перегиба (гора + / долина -)
        k_fold = (zN + zS) - (zW + zE)
        z_avg4 = 0.25 * (zN + zS + zW + zE)

        if abs(k_fold) <= thresh:
            flat_nodes += 1
            z_out = z0  # плоский лист: сгиб закрыт, узел схлопывается в крупный тайл
        else:
            folded_nodes += 1
            # Изометрическая проекция в сферу S2 без растяжения площади
            z_out = z_avg4 + (k_fold / (1.0 + abs(k_fold)))

        sum_orig += z0
        sum_folded += z_out

total = (W - 2) * (H - 2)
mean_drift = abs(sum_orig - sum_folded) / total

print("=== ORIGAMI SPHERE Z-PYRAMID TEST (256x256) ===")
print(f"Flat nodes (collapsed tiles):   {flat_nodes} / {total} ({100.0 * flat_nodes / total:.2f}%)")
print(f"Folded nodes (active edges):    {folded_nodes} / {total} ({100.0 * folded_nodes / total:.2f}%)")
print(f"Global conservation drift:      {mean_drift:.6f} (ideal = 0.000000)")
