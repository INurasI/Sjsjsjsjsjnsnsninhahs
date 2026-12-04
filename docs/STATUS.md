# STATUS — текущее состояние

> Обновляется в том же шаге, где меняется состояние проекта.
> Последнее обновление: **2026-12-04** (этап 1б).

## Светофор проекта

| Область | Состояние |
|---|---|
| Стратегия / архитектура | ✅ Выбрана и записана (ADR) |
| Исходники-база MNX | ✅ Получены локально, проанализированы |
| SDK для Android | 🟢 Вендорен (f1, GPL-3.0), CMake проверен в обоих режимах |
| Android-обвязка (launcher + JNI) | 🟢 Написана: SAF-импорт, JNI-мост, SDL-активити |
| Нативный слой (libmain.so) | 🟢 Написан и конфигурируется; компиляция — в CI |
| Codegen игры | ⛔ **BLOCKER**: нет `default.xex` (нужен ваш диск) |
| CI (GitHub Actions) | 🟢 smoke + full workflow готовы, ждут первого прогона |
| Запуск на устройстве | ⛔ Зависит от codegen |

## ⛔ БЛОКЕРЫ (нужны от пользователя)

1. **`default.xex`** (Mini Ninjas, Xbox 360). Требования:
   - 7 712 768 байт, Title ID `534307E4`
   - SHA-256 `2747afb17badc9832ca6fbc8d06ddb309b23205410902180b525a5373c8bdce6`
   - Проверка версии: `scripts/inspect_xex.py default.xex` (MATCH или отчёт о том, чем файл отличается)
   Без него **нельзя** выполнить `rexglue codegen` → нельзя собрать рабочий APK
   (только «smoke»-сборка оболочки).
2. ~~`minininjas_shaders.dslib`~~ — **не нужен** на Android (проверено, ADR-014).
   Это артефакт Switch-порта: файл читается только внутри `#if MINININJAS_DEKO3D`
   (deko3d — API Nintendo Switch). Наш порт использует `rexgpu-xenos`, который
   транслирует микрокод шейдеров Xenos → SPIR-V **в рантайме** и не грузит
   предзапечённые шейдеры с диска. Убрано из требований.
3. **Файлы игры** — из вашего архива: `scripts/import_game.sh <архив>`.
   Не открывается `.7z` — см. **[IMPORT_GAME.md](IMPORT_GAME.md)**.
   ~~Остальные файлы игры~~ (`scenes/`, `movies/`, `audio/*.fsb`, `sounds/`, `art/`,
   `subtitle/`) — для запуска на устройстве. В рантайм их можно положить на телефон
   через лаунчер (SAF) вместо упаковки в APK.

## ✅ Сделано

- **2026-12-04** — Изучены: `infriker/mini-ninjas-nx` (v1.0.8, CMake, 3.2k строк своего
  кода + 21 патч на SDK), `nx-mod/rexglue-sdk-nx@678f3ff`, `rexglue/rexglue-sdk@v0.10.0`,
  а также Android-порты `naughtybear-restuff-android`, `dantes-inferno-Android`,
  `f1-2012-android`.
- **2026-12-04** — Зафиксирована архитектура: upstream SDK v0.10.0 + Vulkan-бэкенд
  (`rexgpu-xenos`) вместо deko3d. См. `docs/DECISIONS.md` ADR-001…ADR-004.
- **2026-12-04** — Созданы файлы памяти (`PROJECT_MEMORY.md`, `docs/*`).
- **2026-12-04** — Проверен Google Drive пользователя: `default.xex` **отсутствует**.

## 🔵 В работе

- Подготовка скелета репозитория (CMake, Gradle, CI).

## 📋 Дальше (ближайшие шаги)

1. Перенести исходники MNX в `native/` и адаптировать CMake под upstream SDK.
2. Написать Android-оверлей SDK (SDL3 + Android surface + JNI).
3. Gradle-проект + лаунчер (выбор папки игры через SAF).
4. GitHub Actions: smoke-сборка APK без игровых файлов.
5. Как только появится `default.xex` — codegen + полная сборка + тесты на устройстве.