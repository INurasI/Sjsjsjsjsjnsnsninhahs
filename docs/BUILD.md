# BUILD — как собрать APK

Две независимые стадии. Первую делает **компьютер**, вторую — **компьютер с Android SDK**.

```
default.xex  ──[scripts/generate.sh]──▶  generated/*.cpp  ──[scripts/build_android_native.sh]──▶  app-release.apk
             (хост, кодоген)                                (NDK, arm64-v8a)
```

Причина разделения: `rexglue` — это **хост-программа**, которая читает `.xex` и пишет
C++. Внутри Android-сборки её запустить нельзя. Зато второй шаг уже не нуждается в
`.xex` вообще: он компилирует то, что лежит в `generated/`.

---

## 1. Что нужно

| Инструмент | Версия | Зачем |
|---|---|---|
| Linux / macOS / Windows+WSL | — | хост-стадия |
| Python | 3.8+ | `fetch_thirdparty.py` |
| Git | любая | тянет SDK |
| Clang / GCC / MSVC | C++23 | сборка кодогена |
| CMake | 3.25+ | всё |
| Ninja | любая | быстрее |
| **JDK** | **17+** | Gradle |
| **Android SDK** | platform 35, build-tools 35.0.0 | APK |
| **Android NDK** | **27.2.12479018** | нативная часть |

```bash
# Android-часть
sdkmanager 'platforms;android-35' 'build-tools;35.0.0' \
           'ndk;27.2.12479018' 'cmake;3.30.5'
```

`ANDROID_HOME` (или `ANDROID_SDK_ROOT`) должен быть выставлен.
NDK ищется в `$ANDROID_HOME/ndk/27.2.12479018`, либо задайте `ANDROID_NDK_HOME`.

---

## 2. Стадия 1 — кодоген (нужен ваш диск)

Импорт файлов игры из архива разобран отдельно: **[IMPORT_GAME.md](IMPORT_GAME.md)**.

```bash
# Из архива (в том числе многотомного .7z.001): см. docs/IMPORT_GAME.md
scripts/import_game.sh ~/Downloads/Данные.7z.001

scripts/generate.sh
```

Если архив не открывается — сначала прочитайте **[IMPORT_GAME.md](IMPORT_GAME.md)**:
самые частые причины — многотомный `.7z.001/.002` и отсутствие 7-Zip.

Скрипт:

1. Проверяет **размер** (7 712 768 байт) и **SHA-256**
   (`2747afb1…bdce6`) — порт собран под одну конкретную ревизию исполняемого файла
   (Title ID `534307E4`). Другой диск → другой код → другой порт.
2. Тянет `sdk/thirdparty`, если его нет (19 992 файла, ~1 ГБ, один раз).
3. Собирает хост-`rexglue` (первый раз 10–20 минут).
4. Запускает `rexglue codegen native/minininjas.toml` → `generated/`.
5. Прогоняет `native/tools/patch_coroutines.py` — вставляет мост корутин в шесть
   проверенных мест. Скрипт **падает**, если сгенерированный код изменился: значит
   другая ревизия `.xex` или другая версия кодогена, и патчить наугад нельзя.

Уже собранный `rexglue` можно переиспользовать: `REXGLUE_BIN=/path/to/rexglue scripts/generate.sh`.

**Как понять, что получилось:** в `generated/` появились `sources.cmake`,
`minininjas_pch.h`, `minininjas_init.h` и десятки `minininjas_recomp.*.cpp`.

---

## 3. Стадия 2 — APK

```bash
scripts/build_android_native.sh              # release
scripts/build_android_native.sh --debug      # debug
scripts/build_android_native.sh --native-only # только .so, без Gradle
```

Результат: `android/app/build/outputs/apk/release/app-release.apk`.

Скрипт:

- определяет режим по наличию `generated/sources.cmake` (**FULL** / **SMOKE**) и
  печатает его крупно;
- конфигурирует CMake с NDK-тулчейном (`arm64-v8a`, `android-26`, `c++_shared`);
- собирает `libmain.so`, `libSDL3.so`, `librexgpu-xenos.so`, `libc++_shared.so`;
- раскладывает их в `android/app/src/main/jniLibs/arm64-v8a/`;
- запускает `./gradlew assembleRelease`.

### Режимы сборки

| Режим | Когда | Что получается |
|---|---|---|
| **FULL** | есть `generated/` | Играбельный APK: лаунчер + игра |
| **SMOKE** | нет `generated/` | APK запускается, показывает лаунчер и честно сообщает, что данных игры нет |

SMOKE — это **не** фолбэк-эмулятор и не «игра с заглушкой». Это проверка
инфраструктуры: компилируется весь SDK, SDL3, Vulkan-бэкенд, JNI, Java и упаковка.
Именно её гоняет CI, потому что игра в репозитории не лежит.

---

## 4. CI (GitHub Actions)

| Workflow | Триггер | Нужен `.xex` | Что делает |
|---|---|---|---|
| `native-host-tests.yml` | push (`native/**`) | нет | Хостовые тесты настроек и ограничителя кадров. Секунды |
| `android-java-check.yml` | push (`android/**`, `native/**`) | нет | Компиляция Java-исходников лаунчера. Около минуты |
| `android-project-apk.yml` | push (`native/**`, `android/**`, `sdk/**`) | да (архив с Drive) | Кодоген + нативная сборка + полный APK |

### Полная сборка через CI

1. Положите архив с игрой (`Fpl.zip`) в **своё** приватное хранилище (например,
   Google Drive) и отдайте workflow ссылку на скачивание.
2. Workflow сам скачивает архив, сверяет SHA-256 `default.xex`, запускает
   кодоген, собирает нативный код под NDK arm64-v8a и пакует APK.
3. Через 30–60 минут скачайте APK из артефактов.

В конце job игровые файлы удаляются (`rm -rf game`), в артефакты попадает только APK.
Обратите внимание: APK **содержит** скомпилированный код игры. Не публикуйте его.

Кэшируются: `sdk/thirdparty` (~20 сек восстановления), `generated/` (пересборка после
правки кода порта занимает минуты, а не час), ccache.

---

## 5. Если что-то не собирается

| Симптом | Причина и что делать |
|---|---|
| `SDL3 is missing from .../sdk/thirdparty` | Не выполнен `python3 tools/fetch_thirdparty.py` |
| `default.xex has the wrong hash` | Другая ревизия игры. Порт рассчитан на одну: проверьте `scripts/inspect_xex.py default.xex` |
| `patch_coroutines.py: found 0 functions` | `generated/` от другой ревизии или не перегенерирован |
| `failed to load libmain.so` на устройстве | Убедитесь, что APK arm64-v8a и устройство 64-битное |
| Чёрный экран при старте | `adb logcat -s MiniNinjas ReXGlue SDL` — SDK пишет причину |
| `No windowed app registered as 'minininjas'` | `REX_ANDROID_APP_ID` в `native/CMakeLists.txt` не совпал с `REX_DEFINE_APP` в `main.cpp` |

---

## 6. Локальная проверка без устройства

```bash
# Хостовые тесты порта: модель настроек и ограничитель кадров.
# Не нужны ни NDK, ни Android SDK, ни файлы игры, ни устройство.
scripts/run_host_tests.sh
```

Что они проверяют:

| Тест | Что |
|---|---|
| `settings` | Разбор и проверку `settings.ini`: битые строки, неизвестные ключи, обрезанный файл, ограничения значений |
| `frame_limiter` | Темп кадров: 30/60/без ограничения, отсутствие дрейфа дедлайна, отсутствие пачки «догоняющих» кадров после долгого кадра |
| `frame_budget` | Правило бюджета кадра, которое порт сообщает системе |
| `full_frame` | Правку таблицы режима рендера: чужая таблица не переписывается, своя переписывается правильно |
| `gpu_classify` | Определение вендора по строке драйвера: Adreno, Mali, Immortalis, Helio, Kirin, Maleoon, PowerVR, программный растеризатор |
| `profiles` | Профили вендоров: режим показа, ожидание вертикальной пустоты, лимиты кэша текстур |

```bash
# Только конфигурация CMake, без компиляции:
cmake -S native -B /tmp/check \
      -DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake \
      -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26

# Проверить, что APK содержит нужные библиотеки:
unzip -l android/app/build/outputs/apk/release/app-release.apk | grep arm64
```