# ANALYSIS — технический разбор базы и SDK

Дата: 2026-12-04. Источники изучены локально (клоны в `/tmp`), с проверкой файлов.

---

## 1. `infriker/mini-ninjas-nx` v1.0.8 (база)

Репозиторий: <https://github.com/infriker/mini-ninjas-nx>, коммит `7c83f00`.
Лицензия: GPL-3.0. В репозитории **нет** игровых файлов и **нет** сгенерированного кода.

### 1.1 Структура

```
CMakeLists.txt            сборка NRO (требует REXGLUE_PLATFORM_SWITCH + REXGLUE_SWITCH_DEKO3D)
minininjas.toml           входные данные для `rexglue codegen` (entrypoint + список функций)
src/                      3 212 строк собственного кода порта
  main.cpp                REX_DEFINE_APP + cvar'ы
  minininjas_app.h        ReXApp: пути, cvar'ы, патч full-frame режима
  minininjas_gpu.cpp      1053 строки — САМАЯ ВАЖНАЯ часть (см. 1.2)
  minininjas_coroutines.* мост корутин игры (setjmp/longjmp)
  minininjas_native.*     нативные замены горячих функций (ramp, worker_wait)
  minininjas_worker_barrier.cpp  барьеры аудио-воркеров
  minininjas_shaders.*    идентификация шейдеров по микрокоду, выбор вариантов
  minininjas_full_frame.h патч таблицы render-mode (0x826A3F60)
  minininjas_frame_limiter.h    ограничитель FPS на Swap
  shader_microcode_match.h      сопоставление микрокода
  minininjas_spirv_input.h / minininjas_water_spirv.h / minininjas_foliage_spirv.h
                          встроенные SPIR-V (вода, трава)
  switch_heap.cpp         куча Switch
shaders/
  ds_shader_library.{h,cpp}     загрузка .dslib, поиск шейдера по байтам
installer/                браузерный установщик (uPX-подобный), JS
patches/                  21 патч (4 704 строки) на SDK
tools/                    Dockerfile, patch_coroutines.py, perf/
docs/                     building / installing / performance / porting / RELINKING
```

### 1.2 `minininjas_gpu.cpp` — что это на самом деле

Шапка файла (цитата):
> *"Copied from halo3/src/halo3_gpu.cpp: nothing in it is about Halo 3. Once a
> second game uses it, it belongs in sdk/."*

Это **подмена Xbox 360 GPU**: подставляет `IGraphicsSystem`, читает PM4-кольцо игры,
обрабатывает MMIO по `0x7FC80000`, пишет обратно read-pointer кольца, шлёт прерывания
(vblank, `PM4_INTERRUPT`), делает GPU-записи в память (MEM_WRITE, COND_WRITE,
REG_TO_MEM, EVENT_WRITE, scratch), отвечает на occlusion queries.

Структура:
- `~470` строк — чтение кольца/регистров/сравнений: **переносимо целиком**.
- `~100` строк — создание `ProveedorDeko3d` + `Presentador` (deko3d-специфика).
- `~500` строк — трансляция в `PeticionDibujo` → `RenderDk` (deko3d-специфика).

**Вывод:** ~45 % файла переносится в upstream SDK **без изменений**, остальное — это
«рендер-бэкенд», который на Android заменяется на `rex::graphics::vulkan`
(`VulkanGraphicsSystem` из `rexgpu-xenos`).

### 1.3 Патчи (21 файл, 4 704 строки) — что из них нужно на Android

| Патч | Суть | Нужен на Android? |
|---|---|---|
| `rexglue-nx.patch` | база Switch (codegen, filesystem, cvar, вход, окно) | ❌ почти весь Switch-only |
| `rexglue-nx-new.patch` | MSAA-extents, binding cache, horizontal resolve, full-frame | 🟡 **логика полезна**, реализация deko3d |
| `runtime-logging.patch` | логи | 🟡 частично (лог-файлы полезны) |
| `audio-client-lifetime.patch` | не убивать аудио-клиент в teardown | ✅ **да** (баг рантайма) |
| `audio-playback.patch` | XMA loop endpoints, позиции буферов | ✅ **да** |
| `audio-no-profiling.patch` | убрать профилировщик из аудио | ❌ |
| `gameplay-no-profiler.patch` | убрать профилировщик из игры | ❌ |
| `minininjas-depth-bias.patch` | depth bias для главной сцены | 🟡 нужно проверить на Vulkan-бэкенде |
| `partial-submit.patch` | частичная отправка команд | 🟡 оптимизация, не нужна сначала |
| `gpu-msaa-extents.patch` | размеры MSAA-таргетов | 🟡 нужно проверить |
| `gpu-target-bandwidth.patch` | меньше bandwidth | 🟡 оптимизация |
| `stack-sampler.patch` | профайлер | ❌ |

**Вывод:** обязательных для Android — 2 (аудио). Остальное — оптимизации, которые
переносятся только если нужны и проверены.

### 1.4 `minininjas_full_frame.h` — что именно делает upstream и что добавили мы

Сверено с оригиналом (`codeload`, ветка `main`, 2026-12-05). Upstream правит
**два** слова таблицы режима рендера:

```cpp
WriteWord(bytes, 3, 1);      // count: четыре полосы -> одна
WriteWord(bytes, 6, 1280);   // правый край первого прямоугольника
```

Остальное он не трогает: ширина 1280 и высота 720 остаются, остальные три
прямоугольника остаются на месте (но при `count = 1` не используются), MSAA
не меняется. То есть upstream переводит игру с «четыре полосы 320x720» на
«один регион 1280x720» — **без изменения разрешения**.

У нас сделано больше: `PatchMode()` принимает ширину и высоту и пишет

```
width, height, MSAA, 1,  0, 0, width, height
```

то есть меняются ещё и слова 0 и 1 (размер поверхности) и прямоугольник
становится нужного размера. Это и есть механизм разрешения 85% (1088x608) и
75% (960x544). Проверка «а это вообще тот образ?» сохранена: таблица
переписывается, только если совпадает с известной — иначе отказ, а не порча
(ADR-018).

Почему нельзя просто использовать штатный `resolution_scale` SDK: это
**целочисленный делитель** (`TextureCache::GetConfigDrawResolutionScale`,
`resolution_scale` / `draw_resolution_scale_x|y`, диапазон 1..7), то есть
уменьшить можно только в целое число раз. 85% и 75% через него не выразить
(ADR-018).

### 1.5 Что нельзя переносить вообще

- `src/x360/deko/*` (9 258 строк) и `include/rex/x360/deko/render.h` (917 строк) —
  deko3d API. На Android его нет.
- `src/ui/deko3d/*` (2 737 строк) — deko3d-презентер.
- `shaders/ds_shader_library.cpp` — читает `.dslib` (Switch-формат кэша) и компилирует
  через `uam` (Switch-компилятор шейдеров). Нужен **эквивалент** для Vulkan.
- `switch_heap.cpp`, `src/ui/switch_*.cpp`, `src/input/switch/*` — Switch-only.

---

## 2. `nx-mod/rexglue-sdk-nx` @`678f3ff`

- Форк upstream с добавлением Switch.
- `include/rex/platform.h` **содержит `#define REX_PLATFORM_ANDROID 1`** — то есть core
  слоя (память, потоки, файлы, логирование) уже знает про Android.
- `CMakeLists.txt` жёстко требует `REXGLUE_PLATFORM_SWITCH` для deko3d-сборки; для
  обычной сборки (non-Switch) — нужен Vulkan/D3D12.
- `src/ui/deko3d/*` и `src/x360/deko/*` есть только в этом форке (не в upstream).

## 3. `rexglue/rexglue-sdk` v0.10.0 (upstream) — целевой SDK

- Коммит `f5337cd` = `Release v0.10.0`. Тот же, на котором основан `naughtybear-restuff-android`.
- `REX_PLATFORM_ANDROID` — есть в `include/rex/platform.h`.
- **GPU-плагин `rexgpu-xenos`** (`src/graphics/plugin_main.cpp`):
  ```cpp
  extern "C" REX_GPU_PLUGIN_EXPORT rex::system::IGraphicsSystem* rex_gpu_create(
      uint32_t abi_version, const rex::system::GpuCreateInfo* info);
  // backend == "vulkan" → new rex::graphics::vulkan::VulkanGraphicsSystem();
  ```
- `src/graphics/vulkan/*` — Vulkan-бэкенд Xenos (command processor, render target
  cache, pipeline cache, texture cache, shader cache).
- `src/graphics/pipeline/shader/*` — трансляция **микрокода Xenos → SPIR-V** встроена
  (`spirv_translator*.cpp`), то есть на Android **не нужен** Switch-овский `uam`:
  транслируем в SPIR-V и компилируем на месте (или кэшируем).
- `#ifdef VK_USE_PLATFORM_ANDROID_KHR` уже есть в `src/ui/vulkan/vulkan_instance.cpp`.
- `src/ui/surface_*.cpp`: win / mac / gnulinux. **Android-поверхности нет** — это
  единственная принципиальная брешь (закрывается оверлеем из Naughty Bear).
- CMake требует **Clang 18+** и **C++23** — NDK r26+ даёт clang 17, NDK r27/28 — 18/19.
  Значит **NDK ≥ r27**.
- `CMakeLists.txt` форсирует `REX_IMAGE_BASE`/`REX_CODE_BASE` через generated PCH.

### 3.1 Ключевой вывод по SDK

На upstream SDK **уже есть всё для рендера Mini Ninjas** без deko3d:
| Что нужно | Где в v0.10.0 |
|---|---|
| PM4 command processor | `src/graphics/command_processor.cpp` |
| Render target cache (MSAA, resolve) | `src/graphics/vulkan/render_target_cache.cpp` |
| Texture cache (untile, форматы) | `src/graphics/vulkan/texture_cache.cpp` |
| Шейдеры Xenos → SPIR-V | `src/graphics/pipeline/shader/spirv_translator*.cpp` |
| Vulkan pipeline cache | `src/graphics/vulkan/pipeline_cache.cpp` |
| Выбор бэкенда (`backend="vulkan"`) | `src/graphics/plugin_main.cpp` |

---

## 4. Android-референсы — что берём

### 4.1 `deivid22srk/naughtybear-restuff-android` (главный референс)

- **Тот же SDK v0.10.0** (submodule `c94f5eb`).
- Архитектура:
  ```
  app/                    Kotlin + Compose лаунчер + GameActivity (наследник SDLActivity)
  native/CMakeLists.txt   librestuff.so = codegen + restuff + SDK + JNI
  native/jni/android_main.cpp   SDL_main → cvar::Init → SDLWindowedAppContext → app loop
  native/overlay/rexglue-sdk/   45 файлов оверлея SDK (Android-поддержка)
  scripts/apply_overlays.sh     идемпотентно копирует оверлеи поверх субмодуля
  scripts/build_android_native.sh   shaderc + NDK + adrenotools
  ```
- Оверлеи SDK (главное): `surface_android.{h,cpp}`, `window_sdl.cpp` (ветка Android),
  `vulkan_instance.cpp` (AdrenoTools), `vulkan_device.cpp`, `vulkan_presenter.cpp`,
  `main_android.{h,cpp}` (JavaVM + SAF), `fiber_android.cpp`, `filesystem_posix.cpp`
  (SAF), `disc_image_device.cpp` (ISO in-place), `audio/xma_decoder.cpp`.
- Подход: **полная замена файлов** (overlay), а не патчи. Это устойчивее к обновлениям
  SDK, но требует держать копии.
- Их сборка: CMake + NDK **напрямую** (не Gradle CMake), затем `jniLibs.srcDir`
  (**не** `externalNativeBuild`) — Gradle только упаковывает `.so`. Это удобнее для
  тяжёлого рендера и воспроизводимо в CI.
- `useLegacyPackaging = true` — обязательно для AdrenoTools (хуки должны быть файлами).

### 4.2 `vladector/Dantes-inferno-Android`

- Тот же автор-линия, что MNX (Dante's Inferno NX → Mini Ninjas NX).
- Использует **Gradle externalNativeBuild** + отдельный CMakeLists.
- Есть `patches/generated/apply_generated_patches.py` (пост-обработка codegen).
- Сдаёт `generated/` в git (118 МБ) — **мы так делать не будем** (GPL + размер).
- Полезен: список обязательных hooks, `touch_overlay.h`, `Activity`-логика, стейт-машина
  первого запуска.

### 4.3 `Gl1ch5555/f1-2012-android`

- Показывает **«smoke-режим»**: сборка всего, кроме рекомпиляции игры (заглушка
  `PPCImageConfig`-стаб). Это ровно то, что нам нужно для CI без `default.xex`.
- Структура: `sdk/` (вендоренный SDK), `app/` (манифест + CMake), `android/` (Gradle),
  `.github/workflows/android.yml`.

### 4.4 `SansNope/MarathonRecomp-Android` (референс пользователя, 2026-12-05)

Разобран целиком (`codeload`, ветка `main`). Это другой рекомпилятор, но
Android-обвязка сделана со знанием дела, и три вещи из неё перенесены.

| Что | Где у них | Что сделано у нас |
|---|---|---|
| Определение железа: SoC, GPU, **топология big/little**, RAM, частота панели | `DeviceHardwareProfile.java` | Определение GPU через EGL/GLES3 в `minininjas_gpu.cpp`; версии GPU (номер Adreno) и SoC не берём — они не влияют на настройки |
| **ADPF**: `APerformanceHint_*` через `dlopen("libandroid.so")`, сессия на потоки гостя и показа, `updateTargetWorkDuration` + `reportActualWorkDuration` | `MarathonRecomp/os/android/performance_hint_android.cpp` | `native/src/minininjas_performance_hint.cpp` — тот же подход, тот же graceful degrade |
| Привязка потоков к большим ядрам через `cpufreq/cpu_capacity` | `MarathonRecomp/os/android/thread_hints_android.cpp` | **Не перенесено**: SDK по умолчанию не прибивает гостевые потоки (`ignore_thread_affinities = true`), и прибивка к «фейковым» CPU 0..5 была бы хуже, чем планировщик Android |
| Ключи настроек как маркеры в файлах (`thread_affinity.disabled`) | там же | У нас единый `settings.ini` — читать его проще, а не размазывать по файлам-маркерам |

Полезное оттуда же: `DeviceHardwareProfile` классифицирует GPU как `ADRENO`,
`MALI`, `XCLIPSE` (MediaTek), `POWERVR` — наш список уже идёт по GPU, а не по
SoC, и это правильнее: профиль выбирается по драйверу, а не по производителю
чипа.

---

## 5. Выводы и перенос (что делаем)

### 5.1 Что переносим без изменений

| Файл MNX | Куда | Комментарий |
|---|---|---|
| `src/minininjas_coroutines.{h,cpp}` | `native/src/` | мост корутин, не зависит от рендера |
| `src/minininjas_native.{h,cpp}` | `native/src/` | нативные замены |
| `src/minininjas_worker_barrier.cpp` | `native/src/` | барьеры |
| `src/patch_coroutines.py` | `native/tools/` | пост-обработка codegen |
| `src/minininjas_full_frame.h` | `native/src/` | патч режима (чистая логика) |
| `src/minininjas_frame_limiter.h` | `native/src/` | лимитер FPS |
| `src/shader_microcode_match.h` | `native/src/` | сопоставление микрокода |
| `minininjas.toml` | `native/` (манифест) | без изменений |
| `patches/audio-*.patch` | `patches/` | обязательно, проверить аппликацию |

### 5.2 Что адаптируем

| Файл MNX | Решение |
|---|---|
| `src/minininjas_app.h` | убрать `switch_heap`, deko3d-условия; путь игры — из JNI |
| `src/minininjas_gpu.cpp` | **переписать верхний слой** (см. 5.3) |
| `src/minininjas_shaders.{h,cpp}` | оставить логику выбора шейдера; заменить загрузку `.dslib` на SPIR-V-кэш |
| `shaders/ds_shader_library.{h,cpp}` | заменить на загрузку SPIR-V из `shadercache_*.bin` |
| `src/minininjas_spirv_input.h` и т.п. | **не подключены** (см. примечание ниже) |

### 5.3 `minininjas_gpu.cpp` — план переписывания

Файл делится на 3 слоя:

1. **Слой «графическая система»** (`CreateGraphicsSystem`, конструктор, тик, MMIO,
   ring-read, interrupts, GPU memory writes) — переносится.
2. **Слой «деко3д-провайдер»** (`ProveedorDeko3d`, `Presentador`, `destinos_`,
   `RenderDk`) — **удаляется**; вместо него создаётся `VulkanGraphicsSystem` из SDK
   (или `rex_gpu_create(abi, {backend="vulkan"})`).
3. **Слой «трансляция в draw»** (`PeticionDibujo`, `Copiar`, `LeerRegistrosCopia`) —
   **удаляется**; Vulkan-бэкенд SDK сам разбирает PM4 из кольца.

То есть на Android `CreateGraphicsSystem()` возвращает
`std::make_unique<rex::graphics::vulkan::VulkanGraphicsSystem>()`, а не наш
`MiniNinjasGpu`. Вся специфика MNX (распознавание шейдеров, full-frame) переезжает
в **хуки на Vulkan-бэкенде** (или в `docs/` как «то, что делал switch-рендер, и что
нужно проверить на Vulkan»).

### 5.4 Риск и его проверка

Единственный настоящий риск архитектуры: **Vulkan-бэкенд upstream может не вытянуть
конкретные конструкции Mini Ninjas** (нестандартных draw/format'ов в игре много).
Митигация:
- На этапе 1 собрать upstream SDK + `rexgpu-xenos` под NDK, прогнать `parity`-тест
  на любом другом XEX (например, `f1-2012` может дойти до меню — это проверка
  работоспособности бэкенда, не нашей игры).
- Логи `Partial Submit`, `Draw called with unsupported ...` есть в бэкенде.
- Если бэкенд не справится — **fallback**: портировать `RenderDk` на Vulkan
  (это отдельный, большой путь; не начинать, пока не доказано, что нельзя иначе).
  Регистрируем как ADR-005 только при необходимости.

---

## 6. Что уже проверено инструментами

- `gh` авторизован (`INurasI`), репозиторий наш, мы ADMIN.
- У репозитория **нет** включённых workflows (0) — значит Actions добавляем с нуля.
- `gh` не имеет права читать `actions/permissions` (403) — но workflows запускать
  сможем, проверим первым push.
- Google Drive пользователя: `default.xex` отсутствует; `mini-ninjas-runtime.zip`
  скачать нельзя (release-assets host не в allowlist песочницы).

### Статус пяти заголовков из Switch-порта (проверено 2026-12-05)

Ни один `.cpp` их не включает, поэтому в сборку они не попадают. Проверено
автоматически (поиск `#include` по всем исходникам) и вручную:

| Файл | Собирается? | Почему не подключён |
|---|---|---|
| `minininjas_frame_limiter.h` | да | в порте кадры ограничивает SDL/Vulkan present |
| `minininjas_water_spirv.h` | да (нужен xxHash, он в SDK) | правка воды нужна только при расхождении с оригиналом |
| `minininjas_foliage_spirv.h` | да (нужен xxHash) | оптимизация растительности, требует проверки на устройстве |
| `minininjas_spirv_input.h` | **нет** | включает `rex/x360/shader_entry.h`, которого в SDK v0.10.0 не существует |
| `shader_microcode_match.h` | **нет** | тот же отсутствующий заголовок (`ElementoVertice`) |

Два последних — заготовки, перенесённые из Switch-порта без эквивалента API в
SDK. Чтобы их включить, сначала нужен тип элементов вершины из SDK. Пометки
о статусе добавлены в сами файлы.

