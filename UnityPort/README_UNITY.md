# TorusTap-GFX — Нативный порт для Unity (Built-in Render Pipeline)

Лёгкий пост-процессинг резкости и микроконтраста с защитой интерфейса и лучей от ореолов (`L1: CORONA`) и межкадровой стабилизацией (`R8` half-res, `0.421 MiB` VRAM при `1680x1050`).

## Быстрая установка в проект Unity
1. Скопируйте `TorusTapGFX.shader` и `TorusTapGFX.cs` в папку `Assets/TorusTapGFX/` вашего проекта.
2. Выберите основную камеру (`Main Camera`) → **Add Component** → **`TorusTapGFX`**.
