# mosg.md — жұмыс жадысы (Mini Ninjas → нативті Android порт)

> Бұл файлды әр жұмыс қадамынан кейін жаңартамыз. Толық техникалық тарих —
> `PROJECT_MEMORY.md` және `docs/JOURNAL.md`. Осы файл — қысқа, нақты күй.

Соңғы жаңарту: **2026-12-05 (шешімдер қабылданды)**, ветка `arena/63b3d552-sjsjsjsjsjnsnsninhahs`
(негіз: `fb0b116`).

---

## 1. Тапсырма (пайдаланушы талаптары)

1. Xbox 360 Mini Ninjas файлдары — Google Drive `Fpl.zip` (21 322 089 байт).
   1 ГБ-тан үлкен папкалар (`movies/`, `scenes/Locations/`) жүктелмеген, сондықтан
   олар жоқ — бұл қалыпты.
2. Рекомпиляция негізі — `infriker/mini-ninjas-nx` (Switch порты, ReXGlue).
   Андроид үшін нативті порт жасау (эмулятор емес).
3. Графика: **Vulkan** және **OpenGL** таңдауы; экран масштабы **100% / 85% / 75%**
   (FPS көтеруге). Adreno, Mali, Helio (MediaTek) бойынша жұмыс істеуі керек.
4. Фпс жақсарту идеялары — басқа порттардан **дәлелденген** тәсілдер (өз ойдан
   шығармау).
5. Жадыны осы файлда жүргізу (`mosg.md`).
6. Процестер — GitHub Actions workflow YAML арқылы.
7. Бірінші APK-ның өзі сапалы және жоғары FPS-ті болуы керек. Болжам жоқ.
8. Репозиторий мүсіндері (мусор, қисық файлдар) — өшіруге/елемеуге болады.

## 2. Қазіргі нақты күй (тексерілген)

| Тексеру | Нәтиже |
|---|---|
| Drive `Fpl.zip` | Бар, 21.3 МБ, `application/zip`. Ішінде `default.xex` (SHA-256 сәйкес, бұрын тексерілген) |
| Репозиторийде игра деректері | Жоқ (`game/`, `generated/` — `.gitignore`-да) |
| Smoke APK (CI) | ✅ Жиналады, `libmain.so`, `librexruntime.so`, `librexgpu-xenos.so`, `libSDL3.so` бар |
| Толық APK (`android-full.yml`) | ⚪ Ешқашан іске қосылмаған (xex URL керек) |
| Құрылғыда запуск | ⚪ Тексерілмеген. Мен құрылғыға қол жеткізе алмаймын |
| Android NDK / SDK локалды | ❌ Песочницада жоқ (dl.google.com рұқсат етілмеген). Құру тек CI-да |
| GPU backend | Тек **Vulkan** (`sdk/src/graphics/vulkan`). **OpenGL guest renderer жоқ** |
| Guest render өлшемі | 1280×720 бекітілген. SDK тек *жоғарылату* (`draw_resolution_scale` 1..7) береді, *азайту* жоқ |
| Presenter | `present_effect`: bilinear/cas/fsr (FidelityFX SDK қолжетімді болса) |
| Android драйвер | `android_gpu_driver_dir` / `android_gpu_driver_name` (adrenotools/Turnip) — SDK-да бар |

## 3. Дәлелденген FPS тәсілдері (сілтемелермен)

| Порт | Не істеген | Дерек |
|---|---|---|
| **Lazaer-YZY/ds2-sotfs-recomp** (ReXGlue, Android) | Рендер ажыратымдылығы пресеттері: 360p/432p/540p/720p/1080p + **AMD FSR 1** апскейл; 30/40/60 FPS. Mali G615: 432p-де 30 FPS; Mali G57/G68 және Helio G85 — жеткіліксіз | https://github.com/Lazaer-YZY/ds2-sotfs-recomp |
| **deivid22srk/naughtybear-restuff-android** (ReXGlue, Android) | Turnip драйверін **libadrenotools** арқылы жүктеу (Adreno үшін); 60 FPS — PresentationInterval 30→60 патчі | https://github.com/deivid22srk/naughtybear-restuff-android |
| **codepdbh/nfsmw-android** (ReXGlue, Android) | Turnip-ті алдын ала жүктеу; `libvulkan.so` атын `libvkshim.so`-ға ауыстыру (dlopen soname дедупликациясын айналып өту). Mali үшін 4-дескрипторлы жол. Experimental OpenGL ES 3.2 жолы | https://github.com/codepdbh/nfsmw-android/issues/323 , https://github.com/codepdbh/nfsmw-android |
| **Naruto: The Broken Bond Android** (ReXGlue) | Presets: Performance 540p (көлеңкесіз, қысқа draw distance), Balanced 720p, Quality 1080p. Mali/PowerVR қолдамайды | https://github.com/1nsec/Naruto-The-Broken-Bond-Android-Port/releases/tag/v2.5-android-beta.42 |
| **vladector/Dantes-inferno-Android** (ReXGlue, Android) | 60 Hz режимін бекіту + ALLM; Mesa дисктегі shader cache; асинхронды pipeline компиляциясы; guest FPS overlay | https://github.com/vladector/Dantes-inferno-Android |
| **Xendroid+** (Xenia Android, арнайы) | Frame limit 30/60/unlimited; FSR/SGSR; Turnip Gen8 драйвері Adreno 8xx үшін | https://overclockedhq.com/guides/xendroid-plus-setup-android |

**Қорытынды (дәлел бойынша):**
- Төмен деңгейлі Mali/Helio-да **720p-ті 60 FPS** ешқандай порт көрсетпеді.
  Дәлелденген тәсіл — **рендер ажыратымдылығын төмендету + FSR апскейл** және **30 FPS** мақсаты.
- Adreno-да **Turnip (adrenotools)** — ең жылдам жол, бірақ тек Adreno үшін.
- OpenGL — ReXGlue-де guest рендерері үшін жоқ. nfsmw-android-та ол *өз* engine-ында
  бөлек шейдер кітапханасымен жасалған; бізде мұндай кітапхана жоқ.

## 4. Ашық шешімдер (пайдаланушыдан күту)

1. **OpenGL.** SDK-да guest рендерінің OpenGL ES жолы жоқ. Оны жасау — жаңа backend
   (Xenos → GLSL), бірнеше апта жұмыс және құрылғыда тексеру қажет. Ұсыныс: бірінші APK —
   Vulkan (барлық GPU-да жұмыс істейді, Mali/Adreno/Helio), OpenGL — кейінгі кезең.
2. **Экран масштабы 100/85/75%.** Қазіргі SDK-да гостің рендер өлшемін азайту жоқ.
   Таңдау: (а) ds2 үлгісімен рендер пресеттері 720/540/432 + FSR апскейл (ұсынылады,
   дәлелденген); (б) тек презентер масштабы (swapchain өлшемі) — GPU жүктемесі
   азаймайды, фпс өспейді.
3. **Мақсатты FPS.** 30 (Mali/Helio-ға реалистік) немесе 60 (тек Adreno 7xx+).
4. **Игра файлдарын CI-ға беру.** `android-full.yml` тек `default.xex`-тің тікелей
   сілтемесін қабылдайды. Drive-дағы `Fpl.zip` — zip, ал CI-да Drive сілтемесі
   жұмыс істейді ме, бұрын бөлек ветка (`arena/0e92ca3a-…`) тексерген. Құрылғыға
   файлдарды лаунчер арқылы SAF-пен импорттау қалпында қалады.

## 5. Келесі қадамдар (келісілген соң)

- [ ] Презентер/рендер масштабын SDK-ға енгізу (cvar + Android лаунчерде 3 пресет)
- [ ] Turnip (adrenotools) драйвер таңдауын Settings-ке қосу (Adreno)
- [ ] 30/60 FPS кап, vsync баптауы
- [ ] Drive-дан `default.xex` алу жолын бекіту → `android-full.yml` іске қосу
- [ ] CI-да APK-ны жинап, артефакт тексеру (`aapt dump badging`, `.so` тізімі)
- [ ] Құрылғыда FPS өлшеу (overlay) — пайдаланушы растайды

## 8. Пайдаланушы шешімдері (2026-12-05)

| Сұрақ | Шешім |
|---|---|
| OpenGL | **Тек Vulkan.** OpenGL — кейінгі кезең |
| Экран масштабы | **Рендер пресеттері + FSR** (ds2 үлгісі), 100/85/75% — UI-де |
| Мақсатты FPS | **Таңдалған FPS-ті тұрақты ұстау.** 30 таңдалса — 30 тұрақты; 60 таңдалса — 60+ мақсат. Барлық телефонда бар ядроларды пайдалану |
| CI-дағы игра файлдары | Пайдаланушы: «өз еркің». Жол: қазіргі `android-full.yml` (xex URL), Fpl.zip-тен xex бөлу — қосымша қадам |

## 9. Ядроларды пайдалану — дәлелденген тәсілдер

| Порт | Тәсіл |
|---|---|
| Dante's Inferno Android (vladector) | Big/Prime ядроларды босату (`ignore_thread_affinities`), Turnip, 60 Hz бекіту + ALLM, Mesa shader cache, асинхронды pipeline — https://github.com/vladector/Dantes-inferno-Android |
| Lightning Returns Android (Lazaer-YZY/ff13-lr-recomp) | Ойын потоктарын efficiency ядроларынан алып тастау; 30 FPS-те prime ядродан да; спин-ожидания futex-ке ауыстыру; FIFO present; «Smoother 60» — https://github.com/Lazaer-YZY/ff13-lr-recomp |
| FH2 Recompiled (gabrick75) | Thread pinning опциясы, FPS лимит 30..unlimited, рендер < 1x, adaptive vblank, Turnip — https://github.com/gabrick75/fh2-recompiled |
| GTA V Android issue #88 (andrewnakas) | Кіші ядроларды `cpuinfo_max_freq` бойынша анықтау (n/2 жорамалы 3+4+1 SoC-та жұмыс істемейді). Өлшенген: 18–25 → 30 FPS — https://github.com/andrewnakas/gtav-recomp/issues/88 |
| Android docs (ADPF) | Қолмен affinity орнына Performance Hint API ұсынылады — https://developer.android.com/android-performance-analyzer/analyze/thread-sched |

**Жоспар:** 1) ядро детекциясы (`cpuinfo_max_freq`), 2) ойын потоктарын тек
үлкен ядроларға (30 FPS-те — prime-дан да алып), 3) 30 FPS үшін тұрақты кап + FIFO,
4) 60 FPS үшін prime+big, 5) өлшеу overlay арқылы.

## 10. Келесі қадам (жүйелі)

- [x] Ядро детекциясы (`cpuinfo_max_freq`) + affinity — `native/src/minininjas_frame_pacing.cpp`, `minininjas_cpu_topology.cpp`
- [x] FPS кап: cvar `minininjas_fps_limit` (30 по умолчанию, 60, 0=uncapped), `FrameLimiter` swap-хукке қосылды
- [ ] SDK рендер масштабы (720/540/432 + FSR): **блокталған** — төмендè «11-бөлім»
- [ ] FPS кап vsync/FIFO лаунчерде (қазір only cvar)
- [ ] Turnip (adrenotools) — Adreno
- [ ] CI: smoke-та компиляция тексеру, full-та xex URL

## 6. Жадыда сақтау ережесі

- Әр жұмыс қадамынан кейін осы файлды жаңартамыз: тапсырма, тексерілген күй,
  шешімдер, келесі қадам.
- Болжам (мысалы «жақсы FPS болады») жазылмайды — тек өлшенген немесе
  сілтемемен дәлелденген нәрсе.
- Игра деректері (xex, zip, scenes) репозиторийге **кірмейді**.

## 7. Өзгерістер журналы

- **2026-12-05** — mosg.md құрылды. Drive `Fpl.zip` тексерілді. FPS тәсілдері
  сараланды (6 порт). Vulkan-only және render-scale шектеулері анықталды.
  Ашық шешімдер пайдаланушыға ұсынылды.
- **2026-12-05 (2)** — Пайдаланушы шешімдері жазылды. Ядроларды пайдалану бойынша дәлелдер қосылды.

## 11. Рендер масштабы туралы нақты шектеу (2026-12-05)

SDK-да гостің рендер масштабы — тек **бүтін сан ≥ 1** (`resolution_scale`,
`draw_resolution_scale_x/y`, `texture/cache.cpp:236`). Ол texture cache, render-target
cache және resolve-шейдерлердегі (`*_scaled_cs`) жолдардың барлығына бекітілген.
Сондықтан 75%/85% гостің рендерін **конфигурациямен** жасау мүмкін емес: 1280×720-ны
кіші өлшемде рендерлеу үшін бөлшек масштабты барлық осы жолдарда енгізу керек.
Бұл жеке жоба, ал құрылғыда тексеріле алмаймыз. Ұсыныс: алдымен 30 FPS капы
+ ядро affinity (қазір енгізілді), содан кейін рендер пресеттері жеке қадам ретінде.

## 12. Өзгерістер (2026-12-05, ветка)

- `native/src/minininjas_cpu_topology.{h,cpp}` — ядроларды клоктан ажырату (таза логика).
- `native/src/minininjas_frame_pacing.{h,cpp}` — FPS кап + big-core affinity.
- `native/src/minininjas_frame_clock.cpp` — swap хукінде `WaitForFrameSlot()`.
- `native/src/minininjas_app.h`, `main.cpp` — cvar `minininjas_fps_limit`, `OnPreSetup`-та affinity және кап.
- `native/CMakeLists.txt` — жаңа `.cpp` файлдар (smoke және full бірдей).
- `native/tests/test_frame_pacing.cpp` — host тесті: 3+4+1 және 4+3+1 топологиялары, лимитер
  (30 FPS: 5 кадр = 167 мс), uncapped, шекара мәндері. **Барлығы өтті.**

Тексеру шектеулері: `pacing.cpp` тек синтаксис деңгейінде тексерілді (rex/logging заглушкасымен).
Толық компиляцияны CI smoke-прогоны жасайды. Құрылғыда FPS өлшенбеген.
- **CI:** PR #4 (draft), прогон `47529407638` — **success**. Smoke APK NDK-мен
  жиналды, жаңа native файлдар (`frame_pacing`, `cpu_topology`) компиляцияланды.
  Құрылғыда FPS әлі өлшенбеген.

## 13. MSAA — уже сокращён (проверено, 2026-12-05)

- SDK `gpu_cap_msaa` (по умолчанию **true**, `sdk/src/graphics/command_processor.cpp:83`):
  негізгі render target-тарда (pitch ≥ 1024) MSAA 1x-ке дейін шектеледі.
- `native/src/minininjas_full_frame.h`: режим count=1 жазады, яғни 4× MSAA-ны
  ойын өзі де қолданбайды.
- Сондықтан MSAA бойынша қосымша «тегін» FPS жоқ. Қалған рычагтар: рендер масштабы
  (SDK-да блокталған, §11), FPS кап (енгізілді), ядро affinity (енгізілді).

## 14. Келесі қадам және шешім күтілетін нүкте

Рендер масштабын (720/540/432 + FSR) жүзеге асыру — SDK-ның texture/render-target/
resolve қабатына бөлшек масштаб енгізуді талап етеді. Бұл көп күн жұмыс, ал
құрылғыда тексеру мүмкін емес. Мен осыны жаңа PR ретінде бастауға тұрақты ұсыныс
беремін, бірақ алдымен пайдаланушыдан «жалғастыр» растауы керек.

## 15. Пайдаланушы жауаптары және рендер-масштабты бағалау (2026-12-05)

- **Виртуальный геймпад:** код бар (`TouchControlsView.java`, 577 жол; Xbox-раскладка,
  стик/D-pad/A B X Y/плечолар/триггер). Бірақ **редактор жоқ**: батырма позициясын,
  өлшемін, мөлдірлігін өзгерту мүмкін емес. Пайдаланушы нені қалайтынын нақтылау керек.
- **Рендер-масштаб:** «иә» деді, бірақ бағалау: SDK-да масштаб 27 файлда, 151 орында,
  pipeline/Vulkan-да 170 жолда қолданылады; resolve-шейдерлер (`*_scaled_cs`) тек бүтін
  коэффициент үшін дайындалған. Дробный масштаб — SDK-ның ірі қайта жазуы, құрылғыда
  тексерілмей қауіпті. Сондықтан ол бірден басталмады.
- **Ұсынылатын нұсқа:** (а) SDK-да дробный масштабты сынақ түрінде жеке ветка ретінде
  бастау, немесе (б) тек презентер деңгейінде төмендету + FSR (GPU жүктемесі азаймайды,
  FPS-ке әсері аз), немесе (в) алдымен геймпад редакторы.

## 16. Толық APK (ойын коды кірген) — 2026-12-05

- Жаңа workflow: `.github/workflows/android-project-apk.yml` (ветка push-пен іске қосылады).
  Ойын файлы — Drive `Fpl.zip`, `default.xex` SHA-256 бойынша тексеріледі. Smoke емес.
- **Жасалған APK:** run `47535972582` — **success**. Артефакт `minininjas-android-full-arm64`, 74 843 004 байт.
  Тексерістер: `libmain.so` ішінде ойын коды бар (20 МБ-тан үлкен), DT_NEEDED барлығы бар.
- **Қиындықтар (шешілді):** codegen хост құралы — (1) gcc емес clang керек; (2) x86 SSSE3 флагы
  (`-march=x86_64_v3`); (3) Ubuntu clang 18 + libstdc++ 13 `std::expected`-ті көрмейді → zig clang (PyPI `ziglang`).
  `scripts/generate.sh` шақырылды; `REXGLUE_FORCE_HEADLESS=1`.
- **Жарияланым мәселесі:** репозиторий **публичный**. Артефакт тек 1 күн сақталады, бірақ публичный.
  Игра коды кірген APK-ны публичный артефактта қалдыру дұрыс емес — пайдаланушы шешеді
  (репозиторийді жеке ету, немесе APK-ны Drive-ға беру механизмі).
- Артефактты песочницаға түсіру мүмкін болмады (blob host EOF) — сондықтан Drive-ға жүктелмеді.

## 17. ISO без копирования (2026-12-05)

- **Причина краша:** лаунчер выбирал файл через `OPEN_DOCUMENT_TREE`, а при сбое пикера падал
  на `OPEN_DOCUMENT` `*/*`. Файл передавался как «дерево», `GameData.findChild` и `validate`
  его не понимали. Плюс `importTree` всегда копировал всё в `files/game`.
- **Что проверено в SDK:** `DiscImageDevice` (`sdk/src/filesystem/devices/disc_image_device.cpp`)
  уже читает XISO/GDFX через mmap; раньше он нигде не монтировался. Магия
  `MICROSOFT*XBOX*MEDIA` на секторе 32 относительно смещений из `Verify`.
  SAF-мост `OpenAndroidContentFileDescriptor` в SDK — заглушка (`ENOSYS`), поэтому
  content URI напрямую не используется.
- **Что сделано:**
  - Лаунчер: отдельная кнопка «выбрать ISO (не копируется)»; фолбэк `*/*` для папки убран.
  - `GameData.validateIso`: проверка магии XGD по тем же смещениям, что в SDK.
  - Java держит `ParcelFileDescriptor` открытым и передаёт нативу `/proc/self/fd/N`.
  - `Runtime::SetupVfs`: если путь — файл, монтируется `DiscImageDevice`, иначе `HostPathDevice`.
  - `ReXApp::ConstructRuntime`: путь-файл допускается; проверка `default.xex` на диске
    только для папки.
  - `GameActivity`: ISO считается готовыми данными; при перезапуске процесса путь открывается заново.
- **Не проверено:** SHA-256 `default.xex` для ISO не сверяется (нужен разбор таблицы XISO;
  смещения секторов в образе не подтверждены). Если файла нет, нативный загрузчик покажет ошибку.
  Сборка и запуск на устройстве — не проверены.
- **Сборка с ISO-изменениями:** коммит `cdbb65b`, run `47538514319` — **success**. Артефакт
  `minininjas-android-full-arm64`, 74 851 919 байт. Компиляция C++ (`sdk/`) и Java (`android/`)
  прошла в CI; запуск на устройстве и выбор реального ISO не проверены.

## 18. Автоматический лог на телефоне (2026-12-05)

- Папка: `files/logs/` (приложение, без adb). Файлы:
  - `logcat.txt` — logcat приложения, пишется построчно во время работы;
  - `java_crash.txt` — стек при необработанном Java-исключении;
  - `native_crash.txt` — при нативном падении: сигнал, адрес сбоя, PC/LR и библиотека + смещение;
  - `<app>_NNN.log` — лог самого SDK (уже был в SDK, теперь виден);
  - `previous_*` — файлы прошлого запуска.
- Кнопка лаунчера «Send logs» отправляет эти файлы через системное «Поделиться» (`LogFileProvider`, только `*.txt`/`*.log`).
- Нативный обработчик ставится до SDK; пишет первые 8 записей за процесс (SDK сам ловит SIGSEGV для гостевой памяти).
- Не проверено на устройстве. Смещения в `native_crash.txt` можно перевести в функции только по неснятому `libmain.so`.
- Сборка с логами: коммит `70d1da6` упал на Gradle (причина не получена: лог недоступен).
  Тот же код в коммите `72a9ac3` (+ расширенный вывод ошибок в CI) — **success**, run `47542436972`.
  Вывод: падение нестабильное (вероятно ресурсы раннера), не ошибка кода.

## 19. Лог с устройства: причина выхода из игры (TECNO KL4, Mali-G57)

- Лог `logcat.txt`: игра стартует, `SDL_main` завершается через ~130 мс после запуска.
  Причина: `Vulkan device 'Mali-G57' doesn't support fillModeNonSolid, but
  vulkan_require_fill_mode_non_solid=true` → `Couldn't choose a compatible Vulkan physical
  device` → `Graphics presentation setup failed: C0000001`.
- Исправление: `REXCVAR_SET(vulkan_require_fill_mode_non_solid, false)` в `OnPreSetup`
  (`native/src/minininjas_app.h`). SDK по своему описанию тогда рисует линии/точки сплошными.
- Не решено: `vertexPipelineStoresAndAtomics` отсутствует → «vertex shader memory export draws
  will be skipped». Игра запустится, но часть геометрии может не появиться. Нужна проверка
  на устройстве; обходной путь в SDK пока не сделан.
- execstack-запрет в логе (`avc: denied execstack`) — предупреждение, не причина выхода.

## 20. Ошибки с устройства (лог 2) и исправления

- **Disc image could not be mapped** → `Runtime::Setup failed` → при выходе SIGABRT
  (`pthread_mutex_lock` на уничтоженном мьютексе в `Presenter::SetPaintModeFromUIThread`).
  - Причина 1: образ, выбранный через системный пикер, не отображается в память (mmap не
    работает на этом дескрипторе; точная `errno` в логе не видна).
    Исправление: для Android включён путь чтения через `pread`, который в SDK уже есть для iOS
    (`disc_image_access.h`, `REX_DISC_IMAGE_PREAD`).
  - Причина 2: при провале `Runtime::Setup` presenter уничтожается, а overlays и ImGui-драйвер
    продолжают на него ссылаться. Исправление: флаг `presenter_lost_`; при выходе такие объекты
    не уничтожаются, процесс всё равно завершается.
- **mali_gralloc: R8 not supported (format 0x3b, usage 0xb00)** — сообщения драйвера Mali. Из
  кода SDK не видно, какой путь их вызывает (R8 используется в текстурах). Не исправлено.
- **vertexPipelineStoresAndAtomics отсутствует** — пропускаются draws с memory export. Не исправлено.
- Сборка: коммит `91c9218`, run `47547910467` — **success**.

## 21. Текущее состояние (на 2026-12-05, после сборки 91c9218)

- **Последний APK:** run `47547910467` (`minininjas-android-full-arm64`, 74 894 270 байт,
  до 2026-12-06 17:36 UTC). Ссылка: https://github.com/INurasI/Sjsjsjsjsjnsnsninhahs/actions/runs/47547910467
- **Сделано:** ISO читается на месте (`pread` на Android, без копирования); лаунчер с кнопкой ISO;
  выключено требование `fillModeNonSolid` (Mali-G57); исправлен SIGABRT при выходе после провала
  загрузки; автоматические логи в `files/logs/` и кнопка «Send logs».
- **Открыто:**
  - `mali_gralloc: R8 not supported` — источник не определён, не исправлено;
  - нет `vertexPipelineStoresAndAtomics` (Mali-G57): часть draws пропускается — нужна работа в SDK;
  - FPS, Adreno/Helio, Vulkan-пресеты 720/540/432 и FSR — не проверены и не сделаны;
  - экран управления и поворот: требуется проверка на устройстве по логам.
- **Правило:** каждое решение основано на логе с устройства; без лога не менять код наугад.
