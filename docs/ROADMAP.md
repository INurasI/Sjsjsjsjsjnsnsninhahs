# ROADMAP — этапы и критерии готовности

Статусы: ⛔ заблокировано · ⏳ не начато · 🔵 в работе · ✅ готово

---

## Этап 0 — Разведка и память проекта ✅
**Готово, если:** изучены база (MNX), SDK, референсы Android-портов; есть
`PROJECT_MEMORY.md`, `STATUS.md`, `DECISIONS.md`; архитектура зафиксирована.

**Результат 2026-12-04:** ✅. См. `docs/ANALYSIS.md`.

---

## Этап 1 — Скелет репозитория ⏳
- `native/` с исходниками порта (адаптированные из MNX: `minininjas_*`)
- `CMakeLists.txt` верхнего уровня, собирающий `libmain.so` под NDK
- `scripts/` идемпотентные
- `.gitignore`
**Готово, если:** `cmake -S native` конфигурируется (даже если codegen отсутствует —
должна быть ветка «stub»).

---

## Этап 2 — Android-оверлей SDK ⏳
- `surface_android.{h,cpp}` — `VK_KHR_android_surface` поверх `ANativeWindow` из SDL3
- ветка Android в `window_sdl.cpp` (`CreateSurfaceImpl`)
- JNI-мост (`main_android.h` / `main_android.cpp`): JavaVM, Activity Context, SAF
- `src/ui/CMakeLists.txt` для Android
- минимальный набор правок: см. `docs/ANALYSIS.md` § «Перенос»
**Готово, если:** SDK собирается NDK r26+ под arm64-v8a, линкуются
`librexruntime.so` и `librexgpu-xenos.so`.

---

## Этап 3 — Порт-код ⏳
- `minininjas_app.h` (ReXApp) — без deko3d
- `minininjas_gpu.cpp` — **переписать верхний слой** под `IGraphicsSystem` Vulkan
  (оставить чтение PM4/ring/MMIO — это переносимо)
- `minininjas_coroutines.*`, `minininjas_native.*`, `minininjas_worker_barrier.cpp` —
  переносятся как есть
- `minininjas_shaders.*`, `ds_shader_library.*` — переносятся, но требуют shaderc/SPIRV-Cross
**Готово, если:** `libmain.so` линкуется без codegen-файлов (stub) и с ними.

---

## Этап 4 — Лаунчер (Kotlin) ⏳
- Экран: выбор папки игры через SAF, кнопка «Играть», настройки (драйвер, FPS-оверлей)
- Передача пути в native
- Виртуальный геймпад + физические геймпады
- **Готово, если:** APK собирается и запускается на устройстве без игры (показывает экран).

---

## Этап 5 — Codegen и первая сборка игры ⛔ (нужен `default.xex`)
- `scripts/generate.sh` → `generated/`
- Патчи корутин (`tools/patch_coroutines.py` из MNX) — **перепроверить** на upstream
- Сборка APK с рекомпилированным кодом
**Готово, если:** APK запускает игру до главного меню.

---

## Этап 6 — Рендер ⏳
- PM4 → Vulkan-рендерер SDK
- Шейдерная библиотека (`ds_shader_library`) → SPIR-V → Vulkan
- Full-frame mode (1280×720, 1 регион вместо 4) — перенос `minininjas_full_frame.h`
**Готово, если:** картинка на экране, нет критичных артефактов.

---

## Этап 7 — Звук, ввод, сейвы ⏳
**Готово, если:** звук без щелчков, геймпад/тач работают, сейвы сохраняются.

---

## Этап 8 — Качество ⏳
- Стабильные 30 FPS на среднем Snapdragon
- Нет падений, лог-файлы, crash handler
- Профилирование и оптимизации (PGO аналог)
**Готово, если:** 30+ минут игры без падений.
