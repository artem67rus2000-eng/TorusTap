# TorusTap v7.7 + TorusTap-GFX v1.5

- **torustap.cpp** — ядро тороидального коммутатора в окне покоя, барьерной прокладки и сканирующей головы ближнего поля (ProbeHead).
- **torustap_gfx.cpp** — графический контур реального времени (DirectX 11/12) с евклидовой конусной оптикой, косым срезом cos(theta), коронографом и анти-астигматизмом.

## Сборка
```powershell
g++ -O2 -std=c++14 -Wall -Wextra -o torustap.exe torustap.cpp
g++ -O2 -std=c++14 -Wall -Wextra -o torustap_gfx.exe torustap_gfx.cpp -ld3d11 -ldxgi -ld3dcompiler
```
