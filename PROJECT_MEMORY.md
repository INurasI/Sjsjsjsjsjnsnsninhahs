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
| Наш репозиторий | `INurasI/Sjsjsjsjsjnsnsninhahs` |
| Ветка текущей сессии | `arena/3645f069-sjsjsjsjsjnsnsninhahs` (от `main` = `e3644a5`) |
| Уже влиты и ЗАКРЫТЫ | `arena/6c592a14-…` (PR #1, `9cdb810`), `arena/c6cf0742-…` (PR #2, `e3644a5`) |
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
7. **Файлы игры ЕСТЬ и проверены (2026-12-05).** Пользователь прислал `Fpl.zip`
   (21 322 089 байт) — распакованные файлы диска. `default.xex` = 7 712 768 байт,
   SHA-256 `2747afb17badc9832ca6fbc8d06ddb309b23205410902180b525a5373c8bdce6` —
   **совпал полностью**. На месте `scenes/` (frontend 4 МБ + загрузочные экраны),
   `$SystemUpdate/`. Пусто: `movies/`, `scenes/Locations/` — пользователь
   предупредил, что папки больше 1 ГБ он не загружал.
   **Следствие:** `scripts/generate.sh` прошёл до конца, `generated/` содержит
   99 единиц трансляции. Это снимает BLOCKER из `docs/STATUS.md`.
   Файлы лежат в `game/` и в git НЕ попадают (`.gitignore`).
8. **Артефакты релиза MNX v1.0.8** (`mini-ninjas.nro`, 42 МБ) содержат рекомпилированный
   код игры и под GPL-3.0 не переиспользуются.
   Шейдерный пакет `minininjas_shaders.dslib` лежит в `mini-ninjas-runtime.zip` того же
   релиза (1.2 МБ), но **Android-порту он не нужен** — см. ADR-014: файл читается
   только под `#if MINININJAS_DEKO3D`, а `rexgpu-xenos` транслирует микрокод в SPIR-V
   в рантайме. Скачать zip из песочницы всё равно нельзя
   (`release-assets.githubusercontent.com` не в списке разрешённых хостов).

9. **Кодоген собран и работает в headless-контейнере (2026-12-05).**
   В песочнице нет Clang, X11, Wayland, ALSA, dbus и root. Решения:
   `pip install ziglang` даёт `zig c++` = **clang 22.1.8**; опция
   `REXGLUE_HOST_TOOLS_ONLY` (ADR-015) переводит SDL в консольный режим и делает
   `rexruntime` статической. Без неё было `double free or corruption`: у exe и
   SHARED-библиотеки оказывалось по копии libc++, то есть два аллокатора на один heap.
   **Инструмент:** `sdk/out/linux-amd64/rexglue` (88 МБ).
10. **`ldbrx` реализована нами в кодогене SDK (2026-12-05).**
    Её не было в upstream: кодоген писал `REX_UNIMPLEMENTED(..., "ldbrx")`, а это
    `throw`, то есть игра упала бы при первом вызове. Все 7 мест были внутри одной
    функции `sub_82261480`, и она вызывается. Добавлено в
    `sdk/src/codegen/builders/memory.cpp` по образцу `build_lwbrx`:
    `__builtin_bswap64(REX_LOAD_U64(...))`, плюс объявление в `builders.h` и
    запись в `instruction_dispatch.cpp`. После перегенерации **0 предупреждений**.
11. **Адреса порта сверены с реальным бинарником.** Образ занимает
    `0x82000000`..`0x82EE0000` (`REX_IMAGE_SIZE = 0xEE0000`, 14.88 МБ);
    внутри него `0x820D0000`..`0x82D9ECE0` — код. Все 76 адресов манифеста —
    точные начала функций с непустыми телами (76/76), 4 адреса корутин и
    `kSchedulerBuffer = 0x82E5C8A0` тоже внутри образа, с запасом 525.8 КБ до
    его конца — это область под стек, а не код.
    **Ранее здесь было написано, что 0x82758000 — конец образа, и что
    kSchedulerBuffer лежит выше него. Это неверно**, см. `docs/JOURNAL.md`.
    `patch_coroutines.py` находит все 4 сайта — независимое подтверждение.


## 3.1. Сравнение с работающими портами (2026-12-05) — что чинить первым

Пользователь сообщил: **два APK, ни один не работает.** Один — «Приложение
удалено», другой — «две кнопки не нажимаются», и заметил, что «у нормальных
портов два .so, а у тебя слишком много». Проверка по эталонным портам
(клонены реально, не по README) дала следующее.

### Эталон: что лежит в APK, который ЗАПУСКАЕТСЯ

`RaymanOrigins-0.5.0.apk` из Google Drive пользователя, распакован `zipfile`:

| Библиотека | Размер |
|---|---|
| `librayman.so` | 40 410 760 |
| `librexruntime.so` | 9 165 584 |
| `librexgpu-xenos.so` | 4 672 424 |
| `librexgpu-null.so` | 2 525 456 |
| `libc++_shared.so` | 1 253 544 |

**Итого 5.** То есть «два .so» — неверное ожидание: у ReXGlue-портов на
upstream SDK их минимум четыре, обычно пять. Два бывает у портов на **другой**
архитектуре (Renut/nfsmw), где runtime статически влит в игровую библиотеку.
Меньше файлов ≠ лучше; каждый из них — отдельная зависимость, которую loader
требует по имени.

### Эталон: `getLibraries()` (Dantes-inferno-Android)

```java
// Load order matters. The SDK runtime (rexruntimerd) must be loaded before
// the game library (dantes_inferno) which depends on it.
// librexgpu-xenosrd.so is dlopen'd internally by rex::runtime at startup —
// it must be present in the APK (ensured via CMake rex::gpu-xenos link) but
// must NOT be listed here; System.loadLibrary() uses a different class-loader
// namespace and will fail to find it, breaking the JNI resolver.
return new String[] { "c++_shared", "rexruntimerd", "dantes_inferno" };
```

Наш порт был `{"SDL3", "main"}` — **rexruntime не грузился явно**. Это и есть
«чёрный экран / зависло»: `libmain.so` имеет `librexruntime.so` в `DT_NEEDED`,
и bionic резолвит имя только из namespace, созданного `System.loadLibrary`.

### Эталон: сборка (F1 2012 — самый зрелый порт)

F1 собирает **через `externalNativeBuild` в Gradle**, а не отдельным shell-
скриптом:

```gradle
externalNativeBuild { cmake { path file('src/main/cpp/CMakeLists.txt') } }
defaultConfig { externalNativeBuild { cmake { arguments '-DANDROID_STL=c++_shared' } } }
```

CMakeLists F1 делает `add_subdirectory(sdk)`, `add_subdirectory(app)`, задаёт
`SDL_SHARED ON`, и AGP сам упаковывает все `.so`, которые произвёл CMake.
**Следствие:** переход на `externalNativeBuild` убирает целый класс ошибок
(ручной `cp` цикл, `CMAKE_LIBRARY_OUTPUT_DIRECTORY` в `sdk/out/`, забытый
`.so`). Это следующий крупный шаг, если понадобится.

### Что уже исправлено в этой ветке (798af22)

1. Добавлена проверка `librexruntime.so` в verify-шаги обоих workflow.
2. Новый шаг `Check every DT_NEEDED library is packaged` — читает реальную
   таблицу зависимостей каждого `.so` через `llvm-readelf` и падает, если
   чего-то нет в APK. Не даёт зелёному прогону ручаться за неработающий APK.
3. `getLibraries()` → `{"SDL3", "rexruntime", "main"}`; то же в
   `MiniNinjasNative.load()`.
4. Подпись: один **закоммиченный** ключ `android/minininjas-debug.p12`
   (PKCS12, пароль `minininjas`, alias `minininjas`, сделан `openssl`).
   Раньше каждый runner генерил свой `debug.keystore` → второй APK не
   ставился поверх первого («Приложение не установлено»).
   `versionCode` теперь = `github.run_number` (был жёстко 1, хотя комментарий
   утверждал, что CI его переопределяет — не переопределял).
5. `android-full.yml`: `default.xex` ищется где угодно под `game/` и
   линкуется в `game/default.xex` (манифест резолвит `../game` от `native/`).

### «Две кнопки не нажимаются» — это НЕ баг

`LauncherActivity`: `playButton.setEnabled(full && imported)`,
`selectButton.setEnabled(full)`, где `full = isFullBuild()`. В smoke-сборке
(без `generated/`) `isFullBuild()` = false → **обе кнопки выключены намеренно**,
на экране надпись «This APK was built without the game (smoke build)». Полный
APK собирается только `android-full.yml` с `default.xex`.

### Что нужно от пользователя

`default.xex` есть и проверен (см. п.7). Но `movies/` и `scenes/Locations/`
**пусты** — пользователь не загружал файлы >1 ГБ. Игра может не пройти дальше
заставки; это выяснится только на устройстве.

### Состояние на 2026-12-05 (после мержа PR #2)

| Что | Значение |
|---|---|
| `main` | `e3644a5` — merge PR #2 |
| PR #1 | влит (`9cdb810`) |
| PR #2 | влит (`e3644a5`) |
| CI на `main` | прогон `47523264249` — success |

**Ветки `arena/6c592a14-…` и `arena/c6cf0742-…` закрыты**, коммитить в них
нельзя. Новая работа — новая ветка от `main`.

### Три дефекта лаунчера (найдены 2026-12-05, чинятся в ветке 3645f069)

Пользователь трижды сообщал одно и то же: «на рабочем столе два APK, один
пишет *Приложение удалено*, у второго две кнопки не нажимаются». Разбор:

**Дефект 1 — один APK ставил ДВА ярлыка.** `AndroidManifest.xml` содержал
`MAIN/LAUNCHER` у *обеих* activity: у `LauncherActivity` и у `GameActivity`.
Ярлык `GameActivity` открывал игру напрямую, минуя лаунчер; если данные не
импортированы, нативная часть падала на старте, и Android показывал
«Приложение удалено» (это его общее сообщение о падении, пакет остаётся
установленным). Лечение: у `GameActivity` **нет** `intent-filter`.

**Дефект 2 — `GameActivity` не проверяла данные.** Теперь в начале
`onCreate`:

```java
if (!GameData.isImported(this)) {
    startActivity(new Intent(this, LauncherActivity.class));
    finish();
    return;
}
```

Старые ярлыки от прежних установок и `adb shell am start` теперь ведут в
лаунчер, а не в тихий краш.

**Дефект 3 — две серые кнопки без объяснения.** В smoke-сборке
`isFullBuild()` = false, и обе кнопки были `setEnabled(false)` —
тупик, из которого непонятно, что делать. Теперь в smoke-сборке кнопки
**скрыты**, а вместо них текст: этот APK собран без кода игры, играбельный
собирается через «Android full build» из своего `default.xex`.

## 4. Выбранная архитектура (кратко)

```
Android APK (Java, framework-only launcher; без AndroidX, без Compose)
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

### Журнал аудита качества (2026-12-05)

Проверено, а не заявлено:

| Проверка | Результат |
|---|---|
| `default.xex` размер и SHA-256 | сходится с документацией |
| 76 адресов манифеста внутри образа | 76/76 |
| 4 адреса корутин внутри образа | 4/4 |
| `patch_coroutines.py` | находит все 4 сайта |
| Все 98 `.cpp` из `generated/` | компилируются, 0 ошибок |
| `minininjas_native.cpp`, `worker_barrier.cpp`, `coroutines.cpp` | компилируются |
| `main.cpp` (с заглушкой jni.h) | компилируется |
| Java ↔ JNI | 3 native метода ↔ 3 экспорта, совпадают |
| `rexglue_*` функции CMake | обе существуют в SDK |
| `ldbrx` | реализована нами, 0 предупреждений кодогена |

**Найдено и исправлено в ходе аудита:**
1. `EnableBuiltinOverlays()` в `minininjas_app.h` — такого метода в SDK нет,
   код с `override` **не скомпилировался бы**. Заменён на реальный механизм
   SDK: `CreateAchievementsOverlay()` → `nullptr`.
2. Условие в `chrono.h` было по платформе (`__APPLE__`/`__ANDROID__`/`_LIBCPP_VERSION`)
   и **не покрывало libstdc++ ≤ 12**. Заменено на проверку feature-макроса
   `__cpp_lib_chrono >= 201907L` — правильный признак наличия API.
3. `ldbrx` не была реализована в кодогене: `REX_UNIMPLEMENTED` — это `throw`,
   то есть падение при первом вызове. Реализована по образцу `lwbrx`.
4. Из `ffmpeg-overlay/` пропали `parser_list.c` и `bsf_list.c` (мой `.gitignore`
   их не пропустил) — из-за этого не проходила конфигурация CMake. Восстановлены
   по тому же паттерну, что `codec_list.c`.
5. Устаревший комментарий в `main.cpp` про «shader library» (код удалён в ADR-014).
6. **`generate.sh` не находил собранный инструмент.** SDK ставит его в
   `sdk/out/linux-amd64/rexglue`, а скрипт искал только в `build/host-codegen`.
   То есть инструмент собирался и объявлялся отсутствующим — сборка с нуля
   всегда падала на этом шаге. Исправлено: поиск в обоих местах.
7. **Определение headless-режима было неверным для CI.** Проверялся только
   `/usr/include/X11`, но на GitHub-раннере X11 есть, а `wayland-client` и
   `dbus` нет. Теперь проверяются все четыре заголовка, нужных десктопной ветке.

### Репозиторий чист — игровых данных нет (проверено)

| Что | Результат |
|---|---|
| Файлов под контролем версий | 1173 |
| Общий размер | 26 МБ |
| Крупнейший файл | 0.6 МБ (исходник spirv_glsl.cpp) |
| `.xex`, `.iso`, `.7z`, `Fpl` в git | **0** |
| `.zip` в git | **0** |
| `game/`, `generated/`, `build/`, `jniLibs/`, `google_drive/` | в `.gitignore` |

Требование «репо публичное и без игровых данных» выполнено фактически, а не на
словах: в индексе нет ни одного файла игры или производного от него.

### Геймпад и FPS (2026-12-05)

**Главное открытие:** SDK уже содержал половину механизма. На Android его
SDL-драйвер сам регистрирует синтетический «touch»-контроллер и читает его из
`rex_sdl_set_touch_gamepad_state()`. Не хватало только того, что в этот хук
пишет — то есть Java-оверлея и моста.

| Что | Где | Статус |
|---|---|---|
| Раскладка кнопок на экране | `TouchControlsView.java` | написан |
| Мост в хук SDK | `minininjas_gamepad.cpp` | написан, компилируется |
| JNI (7 методов) | `main.cpp`, `MiniNinjasNative.java` | совпадают 8/8 |
| Счётчик FPS | `minininjas_fps_counter.cpp` | ImGui-диалог, одна строка |
| Точный счётчик кадров | `minininjas_frame_clock.cpp` + слабый хук в `command_processor.cpp` | проверен |

**Про FPS:** считать перерисовки UI было бы неверно — это частота окна, а не
игры. Поэтому в `VulkanCommandProcessor::IssueSwap` добавлен **слабый** символ
`rex_guest_frame_presented_hook`, а порт его реализует. Слабость проверена
сборкой двух программ: без провайдера хук пропускается и ссылка проходит, с
провайдером — вызывается.

**Раскладка проверена логикой, а не на глаз.** Воспроизвёл `layout()` на 10
размерах экрана (480x800 … 3120x1440) и нашёл **два настоящих дефекта**:
кнопка B уезжала за экран на всех размерах, а D-pad пересекался с левым стиком
на 4px. Оба исправлены, теперь все 10 проходят, включая проверку пересечений и
досягаемость большим пальцем.

### CI: что было не так (2026-12-05)

`workflow_dispatch` из песочницы вернул **403** (токен без прав actions:write),
но выяснилось, что CI **и так запускается на PR** — 20 прогонов. Первые
падали на моём новом шаге javac. Цепочка из четырёх ошибок, каждая настоящая:

1. `SDLActivity` не найден → javac выдавал «does not override» на наших файлах.
2. Добавил SDL в `-sourcepath` → `SDLGenericMotionListener_API14` не найден:
   он объявлен **внутри** `SDLControllerManager.java`, а javac не ищет в
   sourcepath класс из явно указанного файла. Решение — перечислить все
   исходники SDL.
3. `R` не существует → пишу генератор по `strings.xml`.
4. Генератор писал в `-d`-каталог, который javac считает своим → вынес в
   отдельный `/tmp/javac-gen` и добавил в sourcepath.

**Полезный приём:** логи Actions лежат на `blob.core.windows.net`, недоступном
отсюда. Поэтому шаг печатает ошибки как `::error::`-аннотации — они приходят
через API вместе с прогоном.

Сверено отдельно: в `strings.xml` 13 строк, Java использует ровно эти 13,
лишних и отсутствующих нет.

### GPU-путь проверен по коду (Android → Vulkan)

| Звено | Что проверено | Итог |
|---|---|---|
| Бэкенд | `sdk/CMakeLists.txt:42-48`: на не-Windows `REXGLUE_USE_VULKAN=ON`, `D3D12=OFF` | ✅ на Android будет Vulkan, как требует задача |
| Плагин | `rexglue_configure_target(main GPU_PLUGINS xenos)` → цель `rexgpu-xenos` существует (`sdk/src/graphics/CMakeLists.txt:107`) | ✅ |
| В APK | `android/app/src/main/cpp/CMakeLists.txt:51` — `add_dependencies(main rexgpu-xenos)`; Gradle пакует `jniLibs` | ✅ |
| Загрузка | `gpu_plugin_loader.cpp:95-103` — на Android грузится по soname `librexgpu-xenos.so` без пути, потому что `/proc/self/exe` = `/system/bin/app_process64` | ✅ в SDK это учтено явно |
| 16 КБ страницы | `sdk/CMakeLists.txt:161` `add_link_options(...max-page-size=16384)` стоит **до** всех `add_subdirectory` (313+), поэтому наследуется всеми целями SDK (SDL3, hooks); `main` и плагин получают флаг ещё и явно | ✅ |

Это отвечает на требование «GPU — трансляция Xbox 360 в Vulkan через rexglue-xenos»:
цепочка не декларативная, а проверена по каждому звену.

### Кодоген детерминирован (проверено)

Два независимых прогона `codegen --force` + `patch_coroutines.py` дают
**одинаковый SHA-256 по всем 98 файлам**: `4314b59c…a8d2b`.

Важно понимать формат вывода: «4 written» при `--force` — это **перезапись без
изменений** (`recomp.13`, `.28`, `.31`, `.44`); сравнение `cmp` подтвердило
идентичность. То есть сборка воспроизводима, а не «каждый раз новое».

После всех прогонов: **0 `UNIMPLEMENTED`**, **0 `assert(false)`**, **0 `abort()`**.
Это значит, что во всей игре не осталось ни одной нереализованной инструкции —
`ldbrx` была последней.

### Семантический аудит: 76 адресов манифеста

Проверено против `generated/` (24 665 функций):

| Проверка | Результат |
|---|---|
| Адрес = начало существующей функции | **76/76** |
| Тело не пустое (минимум 4 строки кода) | **76/76** |
| Медиана размера тела | 7 строк (макс. 47) |

То есть в манифесте нет ни одного опечатанного или «висящего» адреса.

### Семантический аудит: корутины подтверждены по коду

Раньше `kSchedulerBuffer` был помечен «это стек» **без доказательства**. Теперь
проверено арифметикой по рекомпилированному коду:

| Константа | Как игра её вычисляет | Совпадает |
|---|---|---|
| `kSchedulerBuffer = 0x82E5C8A0` | `lis r6,-32026` (`0x82E60000`) + `addi r3,r6,-14176` | ✅ |
| `kGuestYieldReturn = 0x824026E4` | `lr` после `bl sub_8241CA80` в `sub_82402628` | ✅ |
| `kGuestResumeReturn = 0x824023D8` | `lr` после `bl sub_8241CA80` в `sub_82402148` | ✅ |
| `kGuestLaunchReturn = 0x82402430` | `lr` после `bl sub_824027A8` в `sub_82402148` | ✅ |
| `kGuestFinishReturn = 0x82402868` | `lr` после `bl sub_8241CA80` в `sub_824027A8` | ✅ |

То есть значения не выдуманы, а следуют из кода игры. `Jump()` сверяет `ctx.lr`
с этими адресами и падает при несовпадении — защита рабочая.

**Барьер воркеров:** `sub_824F9340` сверен построчно с рекомпилированным телом.
Маска из слов `+328,+324,+320,+316,+312,+308` собирается в `r10`; реализация
строит то же значение и в том же порядке. Сверка подтвердила совпадение.

**`generate.sh` проверен от начала до конца:** 99 единиц трансляции,
4 сайта корутин — одной командой, без ручных шагов.

**Известный долг (задокументирован, не скрыт):**
- 5 заголовков из Switch-порта не подключены к сборке; у двух из них
  (`minininjas_spirv_input.h`, `shader_microcode_match.h`) зависимость
  `rex/x360/shader_entry.h`, которой в SDK нет — они не соберутся как есть.
  Пометки о статусе стоят в самих файлах, разбор — в `docs/ANALYSIS.md`.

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

1. `git log --oneline -5` — последние коммиты ветки.
2. `PROJECT_MEMORY.md` (этот файл) — факты, не перепроверять заново.
3. `docs/STATUS.md` — где мы и что осталось.
4. `docs/JOURNAL.md` — что делалось по этапам (1а…1д, 2, 3).
5. `docs/DECISIONS.md` — 15 ADR, включая запрет эмулятора (013), ненужность
   dslib (014) и headless-сборку кодогена (015).
6. `docs/BUILD.md` — как собирать. `docs/IMPORT_GAME.md` — как готовить файлы игры.

**Состояние на 2026-12-05 (конец этапа 3):**

- Ветка `arena/6c592a14-sjsjsjsjsjnsnsninhahs`, вершина `4a448b9`, 17 коммитов
  поверх `main`, всё запушено, рабочее дерево чистое. PR #1 открыт.
- Файлы игры проверены, кодоген проходит и **детерминирован**.
- **118 файлов компилируются с 0 ошибок** (98 сгенерированных + ручные).
- Нереализованных инструкций **0**.
- Репозиторий чист: 1173 файла, 26 МБ, игровых данных **0**.
- **Не проверено:** сборка APK (нужен NDK, его в песочнице нет) и запуск на
  устройстве. Это следующий шаг, и он делается только в CI/на машине с NDK.

**Что делать дальше (по порядку):**

1. Смержить PR #1 в `main` — без этого `workflow_dispatch` не виден.
2. Запустить *Android smoke build* — первый настоящий тест сборки APK.
3. Если smoke зелёный — запустить *Android full build* со своим `default.xex`.
4. Поставить APK на устройство, импортировать файлы через лаунчер, смотреть
   `adb logcat -s MiniNinjas ReXGlue SDL`.

**Известный долг** (подробно в `docs/STATUS.md`): 5 заголовков из Switch-порта
не подключены, два из них требуют несуществующего `rex/x360/shader_entry.h`;
`movies/` и `scenes/Locations/` в данных пользователя пустые.
