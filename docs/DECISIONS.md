# DECISIONS — ADR (Architecture Decision Records)

Формат: **ADR-NNN — заголовок**. Статус: `Принято` / `Отклонено` / `Пересмотрено`.

---

## ADR-001 — Целевой SDK: upstream `rexglue/rexglue-sdk` v0.10.0, не `nx-mod` форк

**Дата:** 2026-12-04 · **Статус:** Принято

**Контекст.**
Mini Ninjas NX собран на `nx-mod/rexglue-sdk-nx@678f3ff`. Форк добавляет Switch и
deko3d, но:
- `src/x360/deko/*` (9 258 строк) и `src/ui/deko3d/*` (2 737 строк) — API deko3d,
  которого на Android **нет**;
- форк отстаёт от upstream (у upstream v0.10.0 тот же базовый коммит плюс изменения);
- сборка форка требует Switch-тулчейн для deko3d-пути.

**Решение.**
Берём **upstream v0.10.0**. Рендер — `rexgpu-xenos` Vulkan-бэкенд
(`rex::graphics::vulkan::VulkanGraphicsSystem`). Switch-код (deko3d) не переносим.

**Почему.**
- Vulkan-бэкенд upstream **уже** транслирует микрокод Xenos → SPIR-V
  (`src/graphics/pipeline/shader/spirv_translator*.cpp`) — то, что на Switch приходилось
  делать через `uam` + `.dslib`.
- `REX_PLATFORM_ANDROID` в platform.h upstream есть.
- `#ifdef VK_USE_PLATFORM_ANDROID_KHR` уже используется в `vulkan_instance.cpp`.
- Самый зрелый Android-порт (`naughtybear-restuff-android`) собран именно на v0.10.0 —
  значит путь проверен.

**Последствия.**
- Нужен Android-оверлей (поверхность + JNI + AdrenoTools) — берём из Naughty Bear.
- Нужно переписать верхний слой `minininjas_gpu.cpp` (см. ADR-003).

---

## ADR-002 — Способ интеграции SDK: overlay-файлы + внешний CMake, без `git patch`

**Дата:** 2026-12-04 · **Статус:** Принято

**Контекст.**
SDK — внешний репозиторий (submodule/клон). Варианты:
(a) `git apply` патчи (как MNX), (b) полная замена файлов overlay-копиями (как Naughty
Bear), (c) свой форк SDK в этом же репозитории.

**Решение.**
**(b) overlay** для Android-слоя + **(a) патчи только для аудио-исправлений**,
если overlay-копии их не покрывают.

**Почему.**
- (c) быстро устаревает и раздувает репозиторий.
- (a) ломается при любом изменении SDK; у MNX 21 патч — это хрупко.
- (b) — 45 файлов, детерминированно (`apply_overlays.sh` идемпотентен), SDK-версия
  пинится тегом.

**Последствия.**
- Свои варианты файлов живут в `native/overlay/rexglue-sdk/`.
- При обновлении SDK — сверять и обновлять оверлеи; скрипт `scripts/apply_overlays.sh`
  падает, если исходник оверлея отсутствует.

---

## ADR-003 — Не портировать deko3d-рендерер; переписать GPU-слой на Vulkan

**Дата:** 2026-12-04 · **Статус:** Принято

**Контекст.**
`minininjas_gpu.cpp` (1053 строки) — подмена GPU: чтение PM4-кольца, MMIO, прерывания,
GPU-запись в память, плюс трансляция в deko3d-вызовы.

**Решение.**
Слой «чтения» (≈45 % файла) переносим; слой «deko3d» — удаляем; `CreateGraphicsSystem()`
возвращает Vulkan-бэкенд SDK.

**Почему.**
- Перенос deko3d на Vulkan = переписать 12k+ строк и поддерживать свой 3D-бэкенд.
- Vulkan-бэкенд SDK уже делает то же самое на `VkRenderPass`/`VkPipelineCache`.

**Последствия.**
- Специфика игры (full-frame режим, MSAA-extents, depth-bias) должна быть
  воспроизведена **на стороне Vulkan-бэкенда** — как опции/патчи.
- Это точка риска №1. Проверка — по этапам 5–6 (см. `ROADMAP.md`).

---

## ADR-004 — Игровые файлы: никогда в Git; лаунчер забирает их через SAF

**Дата:** 2026-12-04 · **Статус:** Принято

**Контекст.**
Игра — коммерческая. Репозиторий публичный. Codegen требует `default.xex`.

**Решение.**
- `.gitignore`: `game/`, `generated/`, `sdk/`, `*.xex`, `*.iso`, `*.dslib`, `*.bin`.
- В APK **не** кладём ни игру, ни рекомпилированный код, собранный из чужих файлов.
- Пользователь на первом запуске указывает папку игры (или ISO). Лаунчер копирует/
  монтирует её в приватное хранилище приложения.
- Для CI без `.xex` — **smoke-режим** (сборка оболочки со stub, см. ADR-007).

**Почему.**
- Легальность и GPL-совместимость.
- `default.xex` — производная от игры, распространять нельзя.

**Последствия.**
- APK из CI без игровых файлов **не играет** сам по себе: нужен `default.xex`,
  сгенерированный код и data-файлы. Это нормальная модель (так делают Naughty Bear,
  LibertyRecomp, gtav-recomp).

---

## ADR-005 — Сборка нативного слоя: CMake + NDK напрямую, Gradle только упаковывает

**Дата:** 2026-12-04 · **Статус:** Принято

**Контекст.**
У `Dantes-inferno-Android` — `externalNativeBuild` (Gradle сам зовёт CMake). У
`naughtybear-restuff-android` — CMake от внешнего скрипта, потом `jniLibs.srcDir`.

**Решение.**
Как у Naughty Bear: `scripts/build_android_native.sh` → `app/src/main/jniLibs/arm64-v8a/*.so`
→ Gradle только упаковывает.

**Почему.**
- Codegen игры и сборка SDK для Android — тяжёлые и с параметрами окружения; их место
  в bash-скрипте CI, а не в Gradle.
- Gradle не пересобирает 200+ TU рекомпиляции при каждом `assemble` — можно кэшировать.

**Последствия.**
- `./gradlew assembleRelease` **требует** предварительно собранных `.so`. Скрипт
  `scripts/build_apk.sh` делает всё подряд.

---

## ADR-006 — Оверлей поверхности: `AndroidNativeWindowSurface` (VK_KHR_android_surface)

**Дата:** 2026-12-04 · **Статус:** Принято

**Контекст.**
Upstream `window_sdl.cpp::CreateSurfaceImpl` поддерживает Win32 / Metal / Wayland / XCB.
Android-ветки нет. SDL3 даёт `ANativeWindow*` через
`SDL_GetPointerProperty(SDL_GetWindowProperties(w), SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, nullptr)`.

**Решение.**
Порт-оверлей добавляет:
- `include/rex/ui/surface_android.h` — `AndroidNativeWindowSurface : Surface`
  (TypeIndex `kTypeIndex_AndroidNativeWindow`, `ANativeWindow_acquire/release`);
- `src/ui/surface_android.cpp`;
- ветку `#elif REX_PLATFORM_ANDROID` в `window_sdl.cpp::CreateSurfaceImpl`;
- `Surface::TypeFlags::kTypeFlag_AndroidNativeWindow`.

**Почему.**
Это ровно то, что делает Naughty Bear, и ровно то, что поддерживает Vulkan-презентер
SDK (`VkAndroidSurfaceCreateInfoKHR`).

**Последствия.**
`vulkan_instance.cpp` обязан включать `VK_KHR_android_surface` при создании instance.

---

## ADR-007 — CI: две сборки — smoke (без игры) и full (с `.xex`)

**Дата:** 2026-12-04 · **Статус:** Принято

**Контекст.**
Мы не можем положить `default.xex` в репозиторий (см. ADR-004), но CI должен собирать
APK, чтобы ловить регрессии.

**Решение.**
1. `.github/workflows/android-smoke.yml` — собирает весь Android-слой с **заглушкой**
   `PPCImageConfig` (как `f1-2012-android`). Проверяет, что SDK + оболочка собираются.
2. `.github/workflows/android-full.yml` — `workflow_dispatch` с **secret** (base64
   `default.xex`) или URL: делает codegen + полный APK. Секреты не печатаются.

**Почему.**
- Smoke ловит 90 % регрессий (линковка, API NDK, Gradle).
- Full держим вне публичного потока, чтобы не нарушать ADR-004.

**Последствия.**
- Smoke обязан быть **зелёным** всегда.
- Артефакты smoke — `app-debug.apk` (не играбельный без game-данных; в описании явно
  писать «ТРЕБУЕТСЯ DEFAULT.XEX»).

---

## ADR-008 — Минимальная версия: Android 8.0 (API 26), arm64-v8a, 16 KB pages

**Дата:** 2026-12-04 · **Статус:** Принято

**Основание.**
- SDL3 + Vulkan 1.1 → API 26 покрывает подавляющее большинство Adreno 6xx+.
- `useLegacyPackaging = true` нужен для AdrenoTools (доп. API 28 для linkernsbypass —
  на API < 28 драйвер не загрузится, но игра запустится на системном Vulkan).
- Android 15 требует 16 KB page size → `-Wl,-z,max-page-size=16384` обязательно.
- `abiFilters = arm64-v8a` — только ARM64.

---

## ADR-009 — Аудио: правки из MNX нужны и на Vulkan-пути

**Дата:** 2026-12-04 · **Статус:** Принято

**Контекст.**
MNX содержит два аудио-исправления, найденные на живом баге: (1) `audio_client_lifetime` —
нельзя убивать активный аудио-клиент при teardown, иначе падение при пропуске
вступительного ролика; (2) `audio_playback` — XMA loop endpoints и независимые позиции
буфера.

**Решение.**
Переносим оба на upstream SDK (патчами). Они не относятся к deko3d.

**Последствия.**
Нужно проверить, что патчи применяются на upstream v0.10.0 без конфликтов (в v0.10.0
`src/audio/` содержит те же имена файлов; см. `docs/JOURNAL.md`, запись о проверке).

---

## ADR-010 — Полное название и идентификаторы приложения

**Дата:** 2026-12-04 · **Статус:** Принято

| Параметр | Значение |
|---|---|
| Название | Mini Ninjas (Android) |
| `applicationId` | `com.minininjas.android` |
| `minSdk` / `targetSdk` / `compileSdk` | 26 / 35 / 35 |
| `ndkVersion` | 27.2.12479018 (clang 18+ — требование SDK) |
| `abiFilters` | `arm64-v8a` |
| Версия | `1.0.<run>` (CI), локально `1.0.0` |

**Почему `com.minininjas.android`:** не конфликтует с существующими приложениями;
neutrale, без притязаний на торговую марку IO Interactive.

---

## ADR-011 — База SDK: `Gl1ch5555/f1-2012-android` `sdk/` (GPL-3.0), а не upstream v0.10.0

**Дата:** 2026-12-04 · **Статус:** Принято (пересматривает ADR-001)

**Контекст.**
Первоначально (ADR-001) планировалось взять чистый upstream v0.10.0 + Android-оверлей.
Но проверка лицензий показала:
- `deivid22srk/naughtybear-restuff-android` — **нет файла лицензии** → копировать нельзя;
- `vladector/Dantes-inferno-Android` — **нет файла лицензии** → копировать нельзя;
- `Gl1ch5555/f1-2012-android` — **GPL-3.0**, совместим с базой Mini Ninjas NX (GPL-3.0).

При этом `f1-2012-android/sdk/` — это SDK, в котором **уже есть и Android, и Switch**
(`REX_PLATFORM_SWITCH`, `src/x360/*`, `switch_compat/`), то есть **тот же формат
исходников**, что ожидает Mini Ninjas NX (сгенерированный им код и `minininjas_*.h`).

**Решение.**
Берём `f1-2012-android/sdk/` как базу SDK и **вендорим его в наш репозиторий**
(каталог `sdk/`, 28 МБ исходников), с сохранением уведомлений об авторстве.
Switch-часть не удаляем (она не влияет на Android-сборку, но сохраняет совместимость
с исходниками MNX и позволяет в будущем собрать обратно Switch-версию).
Оверлей — **только наши** правки в `native/overlay/rexglue-sdk/`.

**Почему.**
- Лицензионная чистота (GPL-3.0 → GPL-3.0).
- Совпадение структуры (`src/x360`, `include/rex/x360`) → код `minininjas_shaders.cpp`
  и др. компилируется без переписывания.
- Есть готовые: `surface_android.cpp`, Android-ветка `window_sdl.cpp`, ветка
  `ANDROID` в `CMakeLists.txt`, `rex_android_gpu_driver` (AdrenoTools), GLES-бэкенд.
- Проверено: в `src/audio/`, `src/ui/vulkan/`, `src/ui/rex_app.cpp` уже есть
  `#ifdef __ANDROID__`-правки.

**Последствия.**
- Размер репозитория +28 МБ исходников (это нормально для SDK-вендоринга).
- Мы обязаны публиковать свои изменения под GPL-3.0 (уже так).
- При обновлении SDK — `git merge`/пере-вендоринг, а не патчи.

---

## ADR-012 — В репозиторий вендорим только «дельта»-файлы SDK; тяжёлые зависимости — скриптом

**Дата:** 2026-12-04 · **Статус:** Принято

**Контекст.**
Полный `sdk/thirdparty` после `fetch_thirdparty.py` — **415 МБ, 19 992 файла**.
Это превышает практичные лимиты репозитория и засорило бы историю.

**Решение.**
В git лежит `sdk/` **без** наполненного `thirdparty/` (только 5 файлов, которые
реально изменены этим портом: `FFmpeg/config*.h`, `ffmpeg-overlay`, `spirv-cross`,
`libadrenotools`). Остальные 18 895 файлов тянет `tools/fetch_thirdparty.py` из
upstream `rexglue/rexglue-sdk` @ `c94f5eb` (v0.10.0) и его submodule'ов.

**Почему.**
- 28 МБ / 1 097 файлов — воспроизводимо и обозримо.
- Обновление = смена одной константы `COMMIT` + повторный прогон скрипта.
- `thirdparty/` в git не нужен: это чужие исходники без наших правок.

**Последствия.**
- Перед сборкой обязателен `python3 tools/fetch_thirdparty.py` (или кэш CI).
- В `.gitignore` **не** добавлен `sdk/thirdparty/` как исключение — вместо этого
  `fetch_thirdparty.py` не трогает существующие файлы («5 files of this port kept»),
  но при коммите нужно явно следить, чтобы 18 895 файлов не попали в индекс.
  → Добавлен `sdk/thirdparty/` в `.gitignore` с force-add для 5 файлов дельты.

---

## ADR-013 — Порт нативный: статическая рекомпиляция, эмулятор запрещён

**Дата:** 2026-12-04 · **Статус:** Принято (жёсткое требование владельца проекта)

**Контекст.**
Mini Ninjas для Xbox 360 можно запустить на Android двумя принципиально разными
способами:
1. **Эмулятор** — приложение вроде Xenia/`xenia-android`: внутри работает
   интерпретатор/JIT PowerPC, эмулируется GPU, ядро, звук. Игра запускается
   «как есть», но на телефоне это единицы–десятки FPS, нагрев и расход батареи.
2. **Нативный порт** — код игры *до* сборки транслируется с PowerPC на AArch64
   (`rexglue codegen`), и на телефоне уже скомпилированные AArch64-функции
   вызываются напрямую. GPU-команды игры транслируются в Vulkan.

**Решение.**
Порт **нативный**. Эмулятор не используется и не будет использоваться:
- нет интерпретатора PowerPC, нет JIT — гостевой код существует только в виде
  AArch64, сгенерированного на этапе сборки (`generated/`);
- нет эмуляции видеокарты «в общем виде»: `rexgpu-xenos` разбирает ring
  команд игры и транслирует микрокод шейдеров Xenos в SPIR-V → Vulkan;
- HLE ядра Xbox 360 (`xboxkrnl`) — прямые вызовы, а не эмуляция привилегий.

**Почему.**
- Скорость: AArch64-код выполняется с нативной скоростью, а не через
  интерпретацию. Это единственный путь к играбельному FPS на телефоне.
- Энергия и нагрев: эмулятор на телефоне упирается в троттлинг.
- Качество: у нативного порта можно править конкретные функции игры
  (`minininjas_native.cpp`, `minininjas_coroutines.cpp`), а не «настраивать
  эмулятор».

**Последствия.**
- **Нужен `default.xex`** на этапе сборки — кодогенерация необратима без него.
  Поэтому в репозитории его нет, а сборка идёт через CI/локально с вашим диском
  (см. ADR-009, `.github/workflows/android-full.yml`).
- Сборка = два шага: `scripts/generate.sh` (хост, кодоген → `generated/`) и
  `scripts/build_android_native.sh` (NDK → APK).
- `generated/` в git не попадает: он производен от копирайтного `.xex`.
- Smoke-сборка (без `.xex`) существует только для проверки инфраструктуры; она
  **не запускает игру** и не является эмулятором-фолбэком.

---

## ADR-014 — `minininjas_shaders.dslib` для Android не нужен

**Дата:** 2026-12-04 · **Статус:** Принято (снимает пункт 2 из блокеров)

**Контекст.**
Switch-порт Mini Ninjas требует на SD-карте `minininjas_shaders.dslib` — пакет, где
для каждого оригинального контейнера шейдера Xenos лежит заранее собранный SPIR-V.
Без него NRO не рисует. Возник вопрос, нужен ли он Android-порту.

**Что проверено в исходниках.**

1. `mini-ninjas-nx/src/minininjas_gpu.cpp:274` — чтение файла:
   ```cpp
   #if MINININJAS_DEKO3D                     // ← строка 224 … #endif строка 275
     ...
     minininjas::shaders::Global().Cargar(shader_dir / "minininjas_shaders.dslib");
   #endif
   ```
   Вызов находится **внутри** деко3d-ветки. `MINININJAS_DEKO3D` — макрос Switch-сборки.
2. `mini-ninjas-nx/shaders/ds_shader_library.h` — заголовок прямо пишет, что библиотека
   питает **deko3d-рендерер** (`rex::x360::EntradaShader` для deko3d).
3. В нашем порте `GetShaderLibrary()` **не вызывается ни из одного места** — цепочка
   «Java → JNI → `g_shader_library`» существует, но не подключена к рантайму.
4. `sdk/src/graphics/vulkan/pipeline_cache.cpp` вызывает
   `TranslateAnalyzedShader()` и `SpirvShaderTranslator` — трансляция микрокода в SPIR-V
   идёт **на лету**, при создании пайплайна. Загрузки предзапечённых SPIR-V с диска в
   Vulkan-бэкенде нет (`LoadPipelineCache` / `pipeline_cache.bin` — не встречаются).

**Решение.**
`minininjas_shaders.dslib` **не требуется**. Switch-версия и Android-версия используют
разные GPU-бэкенды с разными моделями загрузки шейдеров:

| | Switch (deko3d) | Android (Vulkan) |
|---|---|---|
| Шейдеры | предзапечены в `.dslib` на PC | транслируются из микрокода при рантайме |
| Кто читает | `minininjas::shaders::Global()` | `VulkanPipelineCache::TranslateAnalyzedShader` |
| Нужен файл на устройстве | **да** | **нет** |

**Последствия.**
- Из требований к пользователю убран пункт про `.dslib` и `shadercache_dksh.bin`.
- JNI-метод `setShaderLibrary` и поле `sShaderLibrary` **оставлены** как задел: если
  понадобится предзагрузка шейдеров ради устранения рывков в первых кадрах, это будет
  своя функция на стороне Vulkan-бэкенда, а не совместимость с `.dslib`.
- Первые кадры могут быть медленнее из-за компиляции пайплайнов. Если это станет
  проблемой — делать дисковый кэш **Vulkan**-пайплайнов (`VkPipelineCache`), а не
  читать Switch-формат.

---

## ADR-015 — Кодоген собирается в headless-режиме (`REXGLUE_HOST_TOOLS_ONLY`)

**Дата:** 2026-12-05
**Статус:** принято

### Контекст
Кодоген (`rexglue codegen`) — консольная программа, но собиралась как
полноценное десктопное приложение SDK: SDL с X11, Wayland, ALSA, PulseAudio,
PipeWire и D-Bus, плюс `rexui` с Vulkan-surface расширениями под эти системы.
На CI-раннере и в контейнере этих dev-пакетов нет, конфигурация не проходила.

Отдельная проблема: `rexruntime` — SHARED-библиотека, поэтому исполняемый файл
и библиотека несли каждая свою копию libc++. Два аллокатора на один heap давали
`double free or corruption` при инициализации runtime.

### Решение
Опция `REXGLUE_HOST_TOOLS_ONLY` (по умолчанию OFF; `scripts/generate.sh`
включает её, если нет `/usr/include/X11` или задан `REXGLUE_FORCE_HEADLESS=1`):

- SDL в консольном режиме: без X11/Wayland/ALSA/PulseAudio/PipeWire/D-Bus;
- `rexui` не компилирует `surface_gnulinux.cpp` и не тянет XCB/Wayland
  surface-расширения Vulkan;
- `rexruntime` — STATIC; установка и экспорт установки пропускаются.

Android-сборка (`native/`) не затронута: там `ANDROID`, опция не включается.

### Последствия
- Кодоген собирается на чистом раннере без графических пакетов.
- Один аллокатор вместо двух.
- Сборка на обычном десктопе с X11 идёт прежним путём.

## ADR-016: Не доверять локальной проверке, которая щедрее сборки

**Контекст.** Первая версия порта не собиралась в CI, при этом все локальные
проверки проходили: я компилировал каждый файл `-fsyntax-only` вручную и
перечислял include-пути сам. Ошибка `'imgui.h' file not found` в CI и её
отсутствие локально объяснялись ровно этим — в мою команду был добавлен
`-I sdk/thirdparty/imgui`, которого CMake цели не даёт.

**Решение.** Если компиляция файла проверяется вне сборки, набор `-I` должен
быть взят из `compile_commands.json`, а не составлен на глаз. При расхождении
верить сборке.

**Следствие.** Проверка самодостаточности заголовков (`#include <...>` в
одиночном TU) остаётся полезной и нашла два реальных дефекта, но она не
заменяет сборку цели: она отвечает на вопрос «парсится ли заголовок сам», а
не «видит ли его цель».
