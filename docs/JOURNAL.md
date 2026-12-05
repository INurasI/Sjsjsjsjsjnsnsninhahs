# JOURNAL — хронология

Формат записи:
```
## YYYY-MM-DD — Короткое название
### Сделано
### Результат
### Дальше
```
Новые записи — **сверху**.

## 2026-12-05 — Этап 3: аудит качества порта

### Метод
Не «на глаз», а проверками: компиляция каждого сгенерированного файла,
сверка объявлений с реализациями, сверка Java ↔ JNI, сверка вызовов CMake с
реальным API SDK, сверка каждого включённого заголовка с содержимым SDK.

### Результаты проверок
| Проверка | Итог |
|---|---|
| 98 `.cpp` из `generated/` | **0 ошибок** |
| `minininjas_native/worker_barrier/coroutines.cpp` | **0 ошибок** |
| `main.cpp` с заглушкой `jni.h` | **0 ошибок** |
| Java native (3) ↔ JNI экспорт (3) | совпадают |
| `rexglue_configure_target`, `rexglue_apply_target_settings` | есть в SDK |
| 3 подменяемые функции (`sub_82*`) | есть в `generated/` |
| 5 «мёртвых» заголовков | не подключены, статус задокументирован |

### Найдено и исправлено
1. **`EnableBuiltinOverlays()` — метода нет в SDK.** Класс с `override` не
   скомпилировался бы: ошибка «marked override, but does not override».
   Заменено на `CreateAchievementsOverlay()` → `nullptr` (штатный механизм SDK).
2. **`chrono.h`: условие по платформе не покрывало libstdc++.** Условие было
   `__APPLE__ || __ANDROID__ || _LIBCPP_VERSION`. У libstdc++ 12
   `__cpp_lib_chrono == 201611L`, `clock_time_conversion` нет — падение.
   Заменено на `#if !defined(__cpp_lib_chrono) || __cpp_lib_chrono < 201907L`,
   то есть на проверку наличия API, а не платформы.
3. **`ldbrx` не была реализована.** `REX_UNIMPLEMENTED` — это `throw`, значит
   падение при первом вызове; все 7 мест внутри `sub_82261480`, и она вызывается.
   Реализована в `sdk/src/codegen/builders/memory.cpp` по образцу `build_lwbrx`.
   После перегенерации — **0 предупреждений** (было 7).
4. **`ffmpeg-overlay/parser_list.c` и `bsf_list.c` отсутствовали** — мой
   `.gitignore` (убрал `!FFmpeg/`) заодно выкинул два файла overlay, из-за чего
   CMake не конфигурировался. Восстановлены по паттерну `codec_list.c`.
5. Устаревший комментарий в `main.cpp` («which shader library to use») — код
   удалён ещё в ADR-014.

### Известный долг
5 заголовков из Switch-порта не подключены. У `minininjas_spirv_input.h` и
`shader_microcode_match.h` зависимость `rex/x360/shader_entry.h`, которой в
SDK v0.10.0 нет — как есть они не соберутся. Это зафиксировано пометками в
самих файлах и таблицей в `docs/ANALYSIS.md`, а не спрятано.

## 2026-12-05 — Этап 2: кодоген прошёл на реальном default.xex

### Главное
`scripts/generate.sh` отработал до конца на настоящем образе игры: 99 единиц
трансляции (102 МБ C++), `patch_coroutines.py` нашёл все сайты.

### Проверка файла игры
Пользователь прислал `Fpl.zip` (21 322 089 байт) с распакованными файлами:

| Файл | Размер | Результат |
|---|---|---|
| `default.xex` | 7 712 768 | **SHA-256 совпал полностью** |
| `scenes/*.zip` | 4.0 МБ `frontend` + экраны | на месте |
| `$SystemUpdate/` | 7.9 МБ | системное обновление, не нужно |
| `movies/`, `scenes/Locations/` | пусто | пользователь предупредил |

Хэш `2747afb1…bdce6` подтвердился на реальном файле — раньше он был только
записан в документации.

### Что пришлось починить, чтобы кодоген заработал
Среда — контейнер без X11/Wayland/ALSA/dbus и без root. Семь настоящих
препятствий, все закрыты по существу, а не обходом:

1. **Нет Clang.** SDK требует LLVM Clang, в контейнере только GCC, apt без root.
   `pip install ziglang`: `zig c++` — это clang 22.1.8. Обёртки
   `/tmp/clangwrap/{clang,clang++}`, чтобы CMake определил ID как Clang.
2. **`pkg-config` отсутствует** — временная заглушка для запросов CMake.
3. **SDL3 требует dbus/xcb/wayland/alsa/pulse/pipewire.** Опция
   `REXGLUE_HOST_TOOLS_ONLY=ON` переводит SDL в консольный режим.
4. **`rexui` тянет `surface_gnulinux.cpp` и `vulkan/api.h` с `wayland-client.h`.**
   Под опцией эти файлы и XCB/Wayland surface-расширения исключены.
5. **`chrono.h` падал на libc++.** Условие было только для `__APPLE__`/`__ANDROID__`;
   добавлен `_LIBCPP_VERSION` — в libc++ нет `clock_time_conversion`/`clock_cast`.
6. **`double free or corruption` на старте.** `rexruntime` — SHARED, поэтому
   исполняемый файл и библиотека несли по своей копии libc++. Два аллокатора,
   один heap. Под опцией `rexruntime` стал STATIC, экспорт установки пропущен.
7. **`ldbrx` не реализована** (7 мест, 0x822613DC…). Это предупреждение, не
   ошибка: кодоген завершил запись.

### Результат
```
Analyze: Raw pointer scan in data sections found 3406 new functions
Codegen summary: 201 written, 0 unchanged, 0 deleted
Done in 20.8s.
Patched 4 units: 2 saves, 3 jumps, 1 launch, 1 unsupported-jump guard
```
`generated/`: 204 файла, 102 МБ, 99 `.cpp` в `sources.cmake`.

### Проверка адресов на реальном бинарнике
| Что | Результат |
|---|---|
| 76 адресов из `minininjas.toml` | все 76 внутри образа и не пустые |
| 4 адреса корутин | все внутри образа |
| `kSchedulerBuffer = 0x82E5C8A0` | **внутри образа**, с запасом 526 КБ до конца |

> **Исправление (2026-12-05).** Здесь раньше было написано, что
> `kSchedulerBuffer` лежит «выше конца образа, потому что 0x82758000 — конец».
> Это неверно: `0x82758000` — конец **загруженного кода**, а размер образа в
> манифесте `REX_IMAGE_SIZE = 0xEE0000`, то есть образ кончается на `0x82EE0000`.
> `0x82E5C8A0` внутри и до конца остаётся 525.8 КБ — как раз под стек.
> Вывод «это стек» угадан верно, но обоснование было неверным.

### Дальше
`generated/` существует, поэтому CI переключится на FULL-сборку. NDK в этой
среде нет — APK собирается только в CI.

## 2026-12-04 — Этап 1д: проверка ревизии игры

### Сделано
1. **`scripts/inspect_xex.py`** — читает заголовок XEX2 (без зависимостей) и
   отвечает на вопрос «подойдёт ли моя копия»: размер, SHA-256, PE-имя, база,
   размер образа, точка входа, опциональные заголовки. Три исхода:
   `MATCH`, «другой executable» с объяснением последствий, «это ISO/не XEX».
   Распознаёт `.iso` и GOD-контейнеры и говорит, что с ними делать.
2. **`docs/IMPORT_GAME.md` §1.5** — прямой ответ на вопрос про русский патч:
   решает не название патча, а хэш `default.xex`. Патч, меняющий только
   ресурсы, оставляет файл идентичным (работает); патч, изменивший
   executable, или другой регион — нет. Причина конкретная: в
   `minininjas.toml` и `minininjas_coroutines.cpp` зашиты адреса функций.

### Важно
Проверено на синтетических XEX2-файлах (свой/чужой хэш), случайных данных,
700-МБ образе и битом архиве. **Настоящий `default.xex` не проверялся** —
ни один реальный образ игры в песочницу не попадал, и упоминания о файлах из
Google Drive в предыдущих записях были ошибочными.

### Дальше
- Пользователь: `scripts/inspect_xex.py <свой default.xex>` → результат решает,
  подходит ли копия.

## 2026-12-04 — Этап 1г: импорт игровых файлов из архива

### Сделано
1. **`scripts/import_game.sh`** — импорт ойын файлдары из `.7z`, `.zip`, `.rar` или папки.
   Умеет: многотомные архивы (`.7z.001/.002…`, открывает только `.001`), пароль
   (`--password`), `--dry-run` (проверить, не копируя). Проверяет размер (7 712 768)
   и SHA-256 `default.xex`; при несовпадении `game/` **не трогает**.
   Если внутри архив — `.iso`, объясняет, что XDVDFS-образ 7-Zip не читает, и
   подсказывает `extract-xiso`.
2. **Баг исправлен (дважды):**
   - `check_multivolume` печатал `log`-сообщения в stdout, а вызывался через
     `$(...)` → путь склеивался с текстом, архив «не открывался». Сообщения
     переведены в stderr, функция переименована в `resolve_multivolume`.
   - `py7zr` **не умеет** многотомные архивы → добавлена явная ветка с инструкцией
     поставить 7-Zip вместо непонятной ошибки.
3. **Манифест был сломан:** `game_root`/`file_path` указывали на `assets/game/`
   (не существует), а `out_directory_path = "generated"` резолвится от `native/`,
   т.е. кодоген писал бы в `native/generated/`. CMake ищет `generated/` в корне →
   сборка **молча** ушла бы в smoke. Исправлено на `../game` и `../generated`.
4. **`docs/IMPORT_GAME.md`** — 5 причин, почему `.7z` не открывается, с командами
   для Windows/Linux/macOS, и что должно получиться в `game/`.
5. `generate.sh` теперь сам говорит, как импортировать, если `game/` пуст.

### Результат
✅ Проверено на реальных архивах: обычный `.7z` (находит xex и валит сборку при
неверном размере), битый архив (понятное сообщение вместо traceback), комплект
`.001+.002`, отсутствующая `.002`, архив с `.iso`.
✅ `game/` не изменяется, если проверка не прошла.
✅ `generate.sh` без `game/` печатает инструкцию.

### Дальше
- Пользователь импортирует свои файлы → `scripts/generate.sh` → `build_android_native.sh`.

## 2026-12-04 — Этап 1в: `.dslib` не нужен (ADR-014)

### Сделано
1. Проверено, зачем Switch-порту `minininjas_shaders.dslib`: чтение файла
   (`src/minininjas_gpu.cpp:274`) находится **внутри** `#if MINININJAS_DEKO3D` (строки
   224–275), а заголовок `shaders/ds_shader_library.h` говорит прямо — библиотека питает
   deko3d-рендерер.
2. Проверено, что делает наш бэкенд: `VulkanPipelineCache` вызывает
   `SpirvShaderTranslator`/`TranslateAnalyzedShader` и транслирует микрокод Xenos в SPIR-V
   **при создании пайплайна**. Загрузки предзапечённых SPIR-V с диска нет.
3. Наш `GetShaderLibrary()` не вызывался ниоткуда → мёртвая ветка.
4. **ADR-014**: `.dslib` для Android не нужен. Убран из блокеров в `STATUS.md`, из
   `README.md`, из `PROJECT_MEMORY.md`.
5. Удалён мёртвый код: `setShaderLibrary` (JNI + Java), `sShaderLibrary`,
   `g_shader_library`, `GetShaderLibrary`, `SetShaderLibrary`.
6. Убран неиспользуемый импорт `java.io.File` в `LauncherActivity`.

### Результат
✅ Требований к пользователю стало меньше: нужен только `default.xex` + файлы игры.
✅ JNI-сигнатуры сверены скриптом: 3 метода Java ↔ 3 экспорта C++, лишних нет.
✅ Неиспользуемых импортов в Java-файлах нет.

### Дальше
- Первый прогон `android-smoke.yml`.
- `default.xex` → кодоген → запуск на устройстве.

## 2026-12-04 — Этап 1б: сборка, Gradle, CI; порт объявлен нативным

### Сделано
1. **Найдена и исправлена архитектурная ошибка оверлея.** Overlay-копии
   `windowed_app_main_sdl.cpp`, `filesystem_posix.cpp`, `surface_android.*` лежали в
   `native/overlay/`, но SDK **не подключает** их: `REXGLUE_SHARE_DIR` жёстко указывает
   на `sdk/src/ui/`. Overlay удалён; правки внесены в вендоренный `sdk/` (GPL-3.0,
   ADR-011) — там они реально компилируются.
2. **ADR-013: порт нативный, эмулятор запрещён.** Нет интерпретатора/JIT PowerPC и нет
   общей эмуляции GPU: гостевой код существует только как AArch64 из codegen, а
   `rexgpu-xenos` транслирует ring команд и микрокод шейдеров в Vulkan.
3. **`native/CMakeLists.txt` перезаписан** (проверен конфигурированием в обоих режимах
   на стаб-SDK):
   - `rexglue_configure_target(main GPU_PLUGINS xenos)` — без него у `libmain.so` не
     было `SDL_main`, и SDLActivity не смогла бы запустить игру;
   - **только `rex::runtime`** в `target_link_libraries`: он уже содержит `rexui`,
     `rexcore` и др. как OBJECT-библиотеки; повторная линковка `rexui` дала бы
     дубликаты символов;
   - `MINININJAS_FULL_BUILD` передаётся в C++ дефайном (а не `#if 0`): smoke-сборка
     собирает оболочку без хуков/`minininjas_pch.h`;
   - `-Wl,-z,max-page-size=16384`, `-ffp-contract=off`, `--gc-sections --icf=safe`,
     ThinLTO только в Release.
4. **Удалён `minininjas_gpu.{h,cpp}`**: возвращал `nullptr` «на SDK-плагин». Теперь
   `config.gpu_plugin = "xenos"` ставится в `OnPreSetup` — это происходит **до** того,
   как `ReXApp` сам вызовет `LoadGpuPlugin`.
5. **JNI-мост** (`native/src/main.cpp`): `setGameRoot`, `setShaderLibrary`,
   `setAppFolder` (выставляет `REX_APP_FOLDER`/`REX_ANDROID_FILES_DIR` из нативного кода,
   чтобы не зависеть от `Os.setenv`), `isFullBuild`.
6. **`android/`**: Gradle 8.9 + AGP 8.7.3, `compileSdk 35`, `minSdk 26`, arm64-v8a;
   `LauncherActivity` (SAF-импорт + проверка SHA-256 `default.xex`), `GameActivity`
   (наследник `SDLActivity`, пути до `SDL_main`), `GameData` (импорт дерева, прогресс),
   `MiniNinjasNative` (единственная точка JNI).
7. **Сборка нативки вне Gradle** (`scripts/build_android_native.sh`): Gradle только
   упаковывает `.so` из `jniLibs`. Причина: CMake-дерево ReXGlue — это сотни целей;
   держать его внутри `externalNativeBuild` значит перезапускать конфигурацию на каждый
   `assemble`. `scripts/generate.sh` — отдельный хост-шаг кодогена с проверкой SHA-256.
8. **CI**: `.github/workflows/android-smoke.yml` (без `.xex`, обязателен к зелёному) и
   `.github/workflows/android-full.yml` (`workflow_dispatch`, `xex_url` + SHA-256,
   кэш `generated/`, удаление игровых файлов в конце).

### Результат
✅ CMake конфигурируется в SMOKE и FULL (проверено локально на стаб-SDK).
✅ Java: все `R.string` определены, неиспользуемых импортов нет, SDL3-Java без androidx.
✅ Workflow-файлы валидны (проверены парсером YAML).
⚠️ Полная сборка (NDK) в песочнице невозможна: нет Android SDK/NDK, 2 vCPU → CI.

### Дальше
- Первый прогон `android-smoke.yml` в GitHub Actions, починка ошибок компиляции SDK на
  NDK 27 (их не видно без реального тулчейна).
- `default.xex` от пользователя → `android-full.yml` → запуск на устройстве.
- Замерить FPS/нагрев, затем тюнинг (`minininjas_frame_limiter.h`, разрешение).

## 2026-12-04 — Этап 1: SDK вендорен, Android-оверлей начат

### Сделано
1. **Пересмотр ADR-001 → ADR-011.** Проверка лицензий референсов:
   - `naughtybear-restuff-android` — **нет лицензии** → код запрещён к копированию;
   - `Dantes-inferno-Android` — **нет лицензии** → то же;
   - `f1-2012-android` — **GPL-3.0**, совместим с базой (GPL-3.0), и в его `sdk/`
     уже есть **и Android, и Switch** (`REX_PLATFORM_SWITCH`, `src/x360/*`,
     `switch_compat/`), т.е. ровно тот формат, что ждёт код Mini Ninjas NX.
2. **Вендорен SDK**: `f1-2012-android/sdk` → `sdk/` (**28 МБ, 1 097 файлов**).
   `thirdparty/` в нём — только изменённые портом файлы; остальные 18 895 файлов
   тянутся `tools/fetch_thirdparty.py` (upstream rexglue-sdk v0.10.0, коммит
   `c94f5eb`). Так репозиторий остаётся лёгким (см. ADR-012).
3. `.gitignore`: `sdk/` **включён** в репозиторий; игровые файлы и `generated/` — нет.
4. Перенесены без изменений (проверено: нет `switch/deko3d`-зависимостей):
   `minininjas_coroutines.{h,cpp}`, `minininjas_native.{h,cpp}`,
   `minininjas_worker_barrier.cpp`, `minininjas_full_frame.h`,
   `minininjas_frame_limiter.h`, `shader_microcode_match.h`, SPIR-V-хедеры,
   `tools/patch_coroutines.py`, `minininjas.toml`.
5. Написан Android-оверлей:
   - `include/rex/ui/surface_android.h` + `src/ui/surface_android.cpp` —
     `AndroidNativeWindowSurface` (`VK_KHR_android_surface`);
   - `src/ui/windowed_app_main_sdl.cpp` — **исправлен хардкод `f1_2012`/`nfsmw`**
     в поиске app creator (SDK искал только эти имена); теперь `REX_ANDROID_APP_ID`;
   - `src/core/filesystem_posix.cpp` — `GetExecutableFolder`/`GetUserFolder`:
     добавлен fallback `/proc/self/cmdline` и алиас `REX_ANDROID_FILES_DIR`.

### Результат
✅ SDK в репозитории (GPL-3.0-чистый). ✅ Проверено: `window_sdl.cpp` SDK **уже**
содержит Android-ветку `CreateSurfaceImpl` + жизненный цикл поверхности
(`HandleAndroidLifecycle`, `RefreshAndroidSurface`) — писать заново не нужно.
✅ Найден и обойдён реальный баг SDK: поиск app creator по имени `f1_2012`.

### Дальше
CMake (`native/CMakeLists.txt`), порт-код (`minininjas_app.h`, `main.cpp`),
Gradle-проект, CI smoke.

---

## 2026-12-04 — Этап 0: разведка, архитектура, память проекта

### Сделано
1. Клонированы и изучены:
   - `infriker/mini-ninjas-nx` @`7c83f00` (v1.0.8) — база порта;
   - `nx-mod/rexglue-sdk-nx` @`678f3ff` — SDK, на котором собран MNX;
   - `rexglue/rexglue-sdk` @`v0.10.0` (`f5337cd`) — upstream SDK;
   - `deivid22srk/naughtybear-restuff-android` — Android-порт на ReXGlue v0.10.0;
   - `vladector/Dantes-inferno-Android` — Android-порт той же линии, что MNX;
   - `Gl1ch5555/f1-2012-android` — пример smoke-CI без игровых файлов.
2. Проведён разбор состава MNX: 3 212 строк своего кода, 21 патч (4 704 строки).
   Определено, что переносится, что адаптируется, что выкидывается
   (см. `docs/ANALYSIS.md` §5).
3. Подтверждено, что готового Android-порта Mini Ninjas **не существует**.
4. Проверено, что у пользователя **нет** `default.xex` в Google Drive
   (найден только `Teenage Mutant Ninja Turtles.zip` — не подходит).
5. Проверено, что `mini-ninjas-runtime.zip` скачать в песочнице нельзя
   (`release-assets.githubusercontent.com` не в allowlist).
6. Проверено, что у репозитория `INurasI/Sjsjsjsjsjnsnsninhahs` нет workflows,
   `gh` авторизован как `INurasI`, права ADMIN.
7. Зафиксированы ADR-001…ADR-010 (`docs/DECISIONS.md`).
8. Созданы `PROJECT_MEMORY.md`, `docs/STATUS.md`, `docs/ROADMAP.md`,
   `docs/ANALYSIS.md`, `docs/DECISIONS.md`, `docs/JOURNAL.md`.

### Результат
✅ Архитектура выбрана: **upstream rexglue-sdk v0.10.0 + Vulkan-бэкенд `rexgpu-xenos`**
+ Android-оверлей (по образцу Naughty Bear) + перенос кода MNX с переписанным GPU-слоем.
⛔ Блокер зафиксирован: без `default.xex` невозможен codegen → только smoke-сборка.

### Дальше
Этап 1 — скелет репозитория: `native/`, CMake для `libmain.so`, `.gitignore`.

---

## 2026-12-05 — сборка APK доведена до зелёного

Прогон `47516463714` на `22e1809`: полностью зелёный, артефакт 41 838 774
байта. Четыре ошибки шли одна за другой, и каждая открывалась только после
исправления предыдущей — по этой причине сборка чинилась не за один заход.

1. **`imgui.h` не найден.** `sdk/src/kernel/CMakeLists.txt` линковал `imgui`
   PRIVATE. `xam_ui.cpp` включает `rex/ui/imgui_drawer.h` → `style.h` →
   `<imgui.h>`, а PRIVATE-зависимость не распространяет include-пути. Локально
   ошибка не воспроизводилась, потому что я вручную добавлял
   `-I sdk/thirdparty/imgui` в каждую проверку — то есть проверял не то, что
   собирает CMake. Исправлено на PUBLIC. Заодно так же вылечен `renderdoc`.
2. **`undefined symbol: PPCImageConfig`.** Компиляция прошла, упала линковка.
   Заглушка для smoke-сборки объявляла `const rex::PPCImageInfo PPCImageConfig`
   не включив заголовок, где она объявлена `extern`. По правилам C++
   namespace-scope `const` без предшествующего `extern` имеет внутреннее
   связывание: в объектном файле получался `_ZL14PPCImageConfig`, и все
   пользователи символа оставались неразрешёнными. Сгенерированный
   `minininjas_init.cpp` свой заголовок включает — поэтому ломалось только
   smoke-сборка. Проверено по `nm`: было `_ZL14PPCImageConfig`, стало `D`.
3. **`package org.libsdl.app does not exist`.** Нативная сборка прошла
   целиком, Gradle дошёл до javac и упал на всех семи обращениях к
   `SDLActivity`. `java.srcDirs` был записан как `../sdk/...`, но путь
   относителен каталога модуля `android/app`, то есть указывал на
   `android/sdk`, которого нет. Нужно `../../sdk`. Остальные шесть ошибок в
   этом файле были следствиями, а не отдельными дефектами.
4. **`missing libSDL3.so, libc++_shared.so`.** APK собрался, но проверка
   содержимого показала две недостающие библиотеки. `sdk/CMakeLists.txt`
   ставит `CMAKE_LIBRARY_OUTPUT_DIRECTORY` в `sdk/out/<platform>` изнутри
   своей области видимости, поэтому цели SDK пишутся вне build-дерева, а
   скрипт собирал `.so` только из `build/`. `libc++_shared.so` не собирается
   CMake вообще: при `-DANDROID_STL=c++_shared` его даёт NDK, и никто его не
   копировал. Gradle тоже не скопирует — в `build.gradle` нет
   `externalNativeBuild`, сборкой целиком управляет скрипт.

Попутно, той же природы: `rex/ui/image_decode.h` и `rex/literals.h`
использовали `size_t` без `<cstddef>` — компилировались только если нужный
заголовок случайно был включён раньше. Проверка самодостаточности всех
заголовков `rex/ui/` дала 39 из 42; оставшиеся три — Windows/X11/macOS,
к Android не относятся.

Урок про метод: три из четырёх ошибок я не видел локально, потому что мои
локальные проверки были щедрее настоящей сборки на include-пути. Проверка,
которая добавляет флаги руками, доказывает, что код корректен, но не что
соберётся проект.

## 2026-12-05 — три дефекта лаунчера

Пользователь трижды описал одно и то же: «на рабочем столе два APK, один
пишет *Приложение удалено*, у второго две кнопки не нажимаются». Это не было
повторением: каждый раз речь шла об одном и том же дефекте, который я не
находил, потому что искал в сборке, а не в манифесте.

**Один APK ставил два ярлыка.** В `AndroidManifest.xml` `MAIN/LAUNCHER` был
у *обеих* activity. Ярлык `GameActivity` открывал игру напрямую, минуя
лаунчер. Без импортированных данных нативная часть падала на старте, а
Android показывает любое падение как «Приложение удалено» — пакет при этом
остаётся установленным, что пользователь и заметил. Лечение: у
`GameActivity` нет `intent-filter`; проверить это можно на готовом APK через
`aapt dump badging` — там должна остаться одна `launchable-activity`.

**`GameActivity` не проверяла данные.** Добавлена проверка
`GameData.isImported()` в начале `onCreate` с переходом в лаунчер. Старые
ярлыки от предыдущих установок и `adb shell am start` теперь не приводят к
тихому краху.

**Две серые кнопки без объяснения.** smoke-сборка намеренно ставит
`isFullBuild()` = false, и обе кнопки были выключены — экран-тупик. Теперь
кнопки в этом состоянии скрыты, а вместо них сказано, что APK собран без
кода игры и где взять играбельный.

Урок: три отчёта пользователя об «одном и том же» означали, что я смотрел не
туда. Манифест — первое, что нужно читать, когда одно приложение ведёт себя
как два.
