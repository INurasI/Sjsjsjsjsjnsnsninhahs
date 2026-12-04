# PROJECT MEMORY — Mini Ninjas Android (ReXGlue)

> **ЧИТАЙ МЕНЯ ПЕРВЫМ.** Этот файл — «память» проекта. Если ты агент/разработчик и не
> помнишь, что происходит — прочитай этот файл целиком, затем `docs/STATUS.md` (текущее
> состояние), `docs/ROADMAP.md` (план) и `docs/DECISIONS.md` (почему так решено).
> Каждый законченный шаг обязан оставлять запись в `docs/JOURNAL.md` и обновлять
> `docs/STATUS.md`. Это правило нельзя нарушать.

---

## 1. Что мы делаем (одна фраза)

Делаем **нативный Android-порт (arm64-v8a) игры Mini Ninjas (Xbox 360)** на основе уже
существующего Switch-порта **ReXGlue**: `infriker/mini-ninjas-nx`
(<https://github.com/infriker/mini-ninjas-nx>).

### 1.1 Эмулятор запрещён (ADR-013)

Порт **нативный**. В сборке нет интерпретатора и нет JIT PowerPC: гостевой код
существует только как AArch64-код, сгенерированный `rexglue codegen` **до** сборки
APK. GPU: `rexgpu-xenos` разбирает ring команд игры и транслирует микрокод шейдеров
Xenos в SPIR-V → Vulkan. HLE ядра — прямые вызовы, не эмуляция.

Следствие: **`default.xex` нужен на этапе сборки**, а не в рантайме. Поэтому его нет в
репозитории, а полная сборка идёт через `workflow_dispatch` с вашим файлом.

## 2. Главный репозиторий работы

| Что | Где |
|---|---|
| Наш репозиторий (ветка сессии) | `INurasI/Sjsjsjsjsjnsnsninhahs`, ветка `arena/6c592a14-sjsjsjsjsjnsnsninhahs` |
| База (Switch-порт) | `infriker/mini-ninjas-nx` v1.0.8 |
| SDK (upstream, с Android-поддержкой) | `rexglue/rexglue-sdk` **v0.10.0** (тег, коммит `f5337cd`) |
| SDK, который реально вендорен | `Gl1ch5555/f1-2012-android` → `sdk/` (GPL-3.0, ADR-011) |
| SDK (Switch-форк, на нём собран MNX) | `nx-mod/rexglue-sdk-nx` коммит `678f3ff20ef4229b2653410da7e8328973b2f081` |

## 3. Железные факты, которые НЕ надо перепроверять заново

1. **Готового Android-порта Mini Ninjas не существует** (проверено поиском по GitHub,
   2026-12-04). Мы делаем первый.
2. **Mini Ninjas NX = `nx-mod/rexglue-sdk-nx` @`678f3ff` + патчи + deko3d-рендерер.**
   `deko3d` — это API Nintendo Switch. На Android его нет. Значит рендерер
   `src/x360/deko/*` и `src/ui/deko3d/*` (≈12 000 строк) **непригодны** для Android.
3. **`nx-mod/rexglue-sdk-nx` @`678f3ff` содержит `#define REX_PLATFORM_ANDROID 1`** и
   Android-специфичный код в `include/rex/platform.h`. То есть Android-слой в форке уже
   есть на уровне core.
4. **Upstream `rexglue/rexglue-sdk` v0.10.0 — это тот же коммит `c94f5eb` = "Release
   v0.10.0"**, а nx-mod-форк отстаёт от него (это отдельная ветка разработки). У upstream
   есть:
   - `src/ui/vulkan/*` — полноценный Vulkan-рендерер Xenos (`rex::graphics::vulkan`),
     который является **GPU-плагином**: `rexgpu-xenos` (см. `src/graphics/plugin_main.cpp`,
     `rex_gpu_create(...backend="vulkan")`).
   - `#ifdef VK_USE_PLATFORM_ANDROID_KHR` уже встречается в
     `src/ui/vulkan/vulkan_instance.cpp` (строки ~153 и ~426).
   - `REX_PLATFORM_ANDROID` в platform.h.
5. **Минимальный объём правок, чтобы «оживить» Mini Ninjas на upstream SDK**, мал и
   известен (см. `docs/ANALYSIS.md`, раздел «Перенос»): `minininjas_gpu.cpp` — это
   обвязка над `IGraphicsSystem`, а не над deko3d. Она вынесена в отдельный файл именно
   «чтобы потом положить в SDK» (цитата из шапки файла).
6. **Референсы Android-обвязки на ReXGlue** (проверены, живы, 2026-12):
   - `deivid22srk/naughtybear-restuff-android` — **самый зрелый**: SDL3 + Vulkan +
     libadrenotools + JNI `main_android.cpp` + оверлеи SDK. Именно на **upstream v0.10.0**.
   - `vladector/Dantes-inferno-Android` — тот же автор-линия, что и Mini Ninjas NX
     (Dante's Inferno → NFSMW → Mini Ninjas), но сдаёт `generated/` (118 МБ) в git.
   - `Gl1ch5555/f1-2012-android` — показывает **smoke-режим CI без игровых файлов**
     (сборка оболочки + SDK с заглушкой `PPCImageConfig`).
7. **Игровых файлов у нас НЕТ.** `default.xex` (SHA-256
   `2747afb17badc9832ca6fbc8d06ddb309b23205410902180b525a5373c8bdce6`, 7 712 768 байт)
   пользователь должен дать сам (легальная копия). Проверено: в Google Drive пользователя
   `default.xex` **нет** (есть только TMNT.zip, это не то). Без `.xex` нельзя запустить
   `rexglue codegen`, значит нельзя собрать финальный рабочий APK — **только smoke-сборку**
   оболочки. Это записано в `docs/STATUS.md` как BLOCKER.
8. **Артефакты релиза MNX v1.0.8** (`mini-ninjas.nro`, 42 МБ) содержат рекомпилированный
   код игры и под GPL-3.0 не переиспользуются.
   Шейдерный пакет `minininjas_shaders.dslib` лежит в `mini-ninjas-runtime.zip` того же
   релиза (1.2 МБ), но **Android-порту он не нужен** — см. ADR-014: файл читается
   только под `#if MINININJAS_DEKO3D`, а `rexgpu-xenos` транслирует микрокод в SPIR-V
   в рантайме. Скачать zip из песочницы всё равно нельзя
   (`release-assets.githubusercontent.com` не в списке разрешённых хостов).

## 4. Выбранная архитектура (кратко)

```
Android APK (Kotlin + Compose launcher)
  └─ libmain.so  (JNI, SDL3, arm64-v8a)
       ├─ librexruntime.so   ← upstream rexglue-sdk v0.10.0 (+ наш Android-оверлей)
       ├─ librexgpu-xenos.so ← Vulkan-бэкенд Xenos (GPU-плагин SDK)
       ├─ recompiled MiniNinjas (codegen из default.xex, генерируется и НЕ коммитится)
       └─ port-код (src/* из mini-ninjas-nx, адаптированный: deko3d → Vulkan)
```

Подробности и обоснование — `docs/DECISIONS.md` (ADR-001 … ADR-00N).

**Render path = вариант B+:** SDL3-окно → `AndroidNativeWindowSurface` (VK_KHR_android_surface)
→ upstream Vulkan-рендерер Xenos (`rex::graphics::vulkan`) → системный Vulkan / Mesa Turnip
через AdrenoTools.

## 5. Структура репозитория (целевая)

```
PROJECT_MEMORY.md          ← этот файл
docs/
  STATUS.md                ← ЧТО СДЕЛАНО / В РАБОТЕ / ДАЛЬШЕ / БЛОКЕРЫ
  ROADMAP.md               ← этапы, критерии готовности
  DECISIONS.md             ← ADR: почему выбрано именно это
  JOURNAL.md               ← хронологический журнал всех шагов (дата → что → результат)
  ANALYSIS.md              ← технический разбор исходников MNX и SDK
  BUILD.md                 ← как собрать локально и в CI
  TESTING.md               ← как тестировать (пока не создан)
android/                   ← Gradle-проект APK (лаунчер + GameActivity)
native/                    ← CMake: libmain.so, JNI, исходники порта
scripts/                   ← generate.sh (кодоген), build_android_native.sh (APK)
sdk/                       ← ВЕНДОРЕН (ADR-011); thirdparty — скриптом (ADR-012)
game/                      ← игровые файлы пользователя (git-ignored)
generated/                 ← результат codegen (git-ignored)
```

## 6. Правила работы

1. **Каждый шаг → запись в `docs/JOURNAL.md`** с датой, что сделано, где, результат
   (успех/провал), что дальше. Формат:
   `## YYYY-MM-DD — <короткое название>` + `### Сделано / ### Результат / ### Дальше`.
2. **`docs/STATUS.md` обновляется в том же шаге**, где меняется состояние.
3. **Не коммитить**: игровые файлы (`game/`, `*.xex`, `*.dslib`), `generated/`,
   `build/`, `*.apk`, бинарники. **`sdk/` наоборот коммитится** — это вендоренный
   SDK (ADR-011), кроме `sdk/thirdparty/`, где в git только дельта из 74 файлов,
   остальное тянет `tools/fetch_thirdparty.py` (ADR-012). См. `.gitignore`.
4. **Код пишем только тот, который нужен порту**: рекомпиляция — через upstream
   `rexglue codegen`; обвязка — лаунчер + минимум правок SDK.
5. **Не «улучшать» игру и не выдумывать фичи.** Порт должен запускать игру как есть.
6. **Совместимость**: API 26+ (Android 8.0), arm64-v8a. 16 KB page size (Android 15+)
   обязателен: `-Wl,-z,max-page-size=16384`.
7. **Качество > скорость.** Любая «оптимизация» должна быть проверяема и отключаема.

## 7. Как продолжить (чек-лист восстановления контекста)

1. Прочитать `docs/STATUS.md`, затем `docs/BUILD.md`, если речь о сборке.
2. Прочитать последние 5 записей `docs/JOURNAL.md`.
3. Открыть `docs/ROADMAP.md`, найти первый этап со статусом `⏳/🔵`.
4. Работать. Писать в журнал. Обновлять статус.
