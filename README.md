# Mini Ninjas — нативный Android-порт

Порт **Mini Ninjas** (Xbox 360, 2009) на Android, arm64-v8a, Android 8.0+.

Порт **нативный**: игра не эмулируется. Код PowerPC транслирован в AArch64 на этапе
сборки (`rexglue codegen`), графика — Xenos → SPIR-V → Vulkan. В APK нет ни
интерпретатора, ни JIT: на телефоне выполняются обычные AArch64-функции, поэтому
скорость нативная, а не «эмуляторные 10 FPS».

## Что нужно от вас

Порт не содержит и не может содержать игру: Mini Ninjas защищена авторским правом.
Нужны **ваши собственные** файлы с диска Xbox 360:

1. `default.xex` — 7 712 768 байт, SHA-256
   `2747afb17badc9832ca6fbc8d06ddb309b23205410902180b525a5373c8bdce6`
2. Остальные файлы игры: `scenes/`, `movies/`, `audio/`, `sounds/`, `art/`

Шейдерный пакет `minininjas_shaders.dslib` из Switch-релиза **не нужен**: он
существует только для deko3d (API Nintendo Switch). Android-порт транслирует
шейдеры Xenos в SPIR-V в рантайме, см. ADR-014.

Положите их в `game/` (каталог в `.gitignore`, в репозиторий ничего не попадёт).

## Сборка

```bash
scripts/import_game.sh ~/Downloads/Данные.7z.001   # .7z/.zip/.rar/папка
scripts/generate.sh                                # хост: .xex → C++ (10–20 мин)
scripts/build_android_native.sh  # NDK: C++ → APK
```

Архив не открывается (`.7z.001/.002`, нет 7-Zip, внутри `.iso`)? —
**[docs/IMPORT_GAME.md](docs/IMPORT_GAME.md)**.

Требования к инструментам и разбор ошибок сборки: **[docs/BUILD.md](docs/BUILD.md)**.

Без `default.xex` соберётся **smoke**-версия: APK запускается, показывает лаунчер и
честно сообщает, что данных игры нет. Это проверка инфраструктуры, а не игра.

## Как это работает

| Слой | Что делает |
|---|---|
| `rexglue codegen` | Разбирает `default.xex`, находит функции, генерирует AArch64-совместимый C++ |
| `sdk/` | ReXGlue SDK: HLE ядра Xbox 360, память, потоки, звук, ввод |
| `rexgpu-xenos` | Разбирает ring команд игры, транслирует микрокод шейдеров Xenos в SPIR-V и вызывает Vulkan |
| SDL3 | Окно, геймпад, звуковое устройство |
| `native/` | Класс приложения, JNI-мост, рукописные замены горячих функций, мост корутин |
| `android/` | Лаунчер (SAF-импорт диска) и `SDLActivity` как игровая активити |

## Структура

```
native/     CMake для libmain.so, исходники порта
android/    Gradle-проект, лаунчер, GameActivity
sdk/        вендоренный ReXGlue SDK (GPL-3.0); thirdparty — скриптом
scripts/    generate.sh, build_android_native.sh
docs/       STATUS, ROADMAP, BUILD, DECISIONS (ADR), JOURNAL, ANALYSIS
game/       ваши файлы игры (не коммитятся)
generated/  результат кодогена (не коммитится)
```

## Документация

- **[docs/STATUS.md](docs/STATUS.md)** — что сделано сейчас, что блокирует
- **[docs/IMPORT_GAME.md](docs/IMPORT_GAME.md)** — подготовка файлов игры из архива
- **[docs/BUILD.md](docs/BUILD.md)** — сборка шаг за шагом
- **[docs/DECISIONS.md](docs/DECISIONS.md)** — ADR: почему выбраны SDK, лицензии, архитектура
- **[docs/JOURNAL.md](docs/JOURNAL.md)** — хронология работы
- **[PROJECT_MEMORY.md](PROJECT_MEMORY.md)** — сводка для восстановления контекста

## CI

- `android-smoke.yml` — собирает APK-оболочку на каждый push. Игра не нужна.
- `android-full.yml` — запускается вручную, принимает ссылку на ваш `default.xex`,
  собирает играбельный APK. Игровые файлы удаляются из раннера в конце job.

## Лицензия и правовой статус

Код порта — **GPL-3.0** (`LICENSE`), совместимо с базой:
[infriker/mini-ninjas-nx](https://github.com/infriker/mini-ninjas-nx) и
[Gl1ch5555/f1-2012-android](https://github.com/Gl1ch5555/f1-2012-android), откуда
вендорен SDK.

Игра **не** входит в репозиторий и не распространяется. `default.xex`,
`scenes/`, `movies/` — собственность правообладателя; вы вправе использовать только
свою легально приобретённую копию. Собранный FULL-APK содержит скомпилированный код
игры — не публикуйте его.

См. `NOTICE`, `LICENSES/`, `THIRD_PARTY_NOTICES.md`.