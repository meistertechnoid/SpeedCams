# SpeedCam

**SpeedCam** — приложение и фоновая служба для BMW NBT Evo (ID5/ID6 Light), которые предупреждают о камерах контроля скорости и дорожных опасностях по GPS.

SpeedCam показывает предупреждения в интерфейсе мультимедиа, на центральном дисплее, приборной панели 6WB/6WA и проекции HUD, а также строит радар ближайших камер.

Актуальная версия: **0.7.15**, встроенная база OpenSpeedcam от 21.12.2026 (208 190 записей).

> **Штатные файлы неприкосновенны.** SpeedCam не изменяет, не заменяет и не подменяет штатные файлы NBT: `HmiMain3D`, библиотеки, ресурсы, конфигурацию и образы. Штатные файлы можно только читать. Установка, обновление и откат работают только с собственными файлами и резервными копиями SpeedCam.

## Превью

| Плитка SpeedCam с предупреждением | Экран «Ближайшие камеры» |
| --- | --- |
| ![Плитка SpeedCam с предупреждением](previews/speedcam-tile.png) | ![Экран «Ближайшие камеры»](previews/nearest-cameras.png) |

## Что умеет SpeedCam

- **Предупреждения о камерах и опасностях по GPS** — учитывает направление движения, расстояние и ограничение скорости; предупреждает о приближении к камере, превышении порога и проезде камеры.
- **База камер OpenSpeedcam** — встроенная база от 21.12.2026 на 208 190 записей; поддержка стационарных камер, постов ДПС, контроля красного света, секционных и парных камер, мобильных камер и точечных предупреждений средней скорости.
- **Гибкие фильтры** — 13 категорий камер и опасностей, включая пешеходные переходы, знаки, лежачие полицейские, плохую дорогу, опасные повороты и перекрёстки.
- **Обновление базы с USB** — загрузка `cameras.txt` с флешки прямо из меню, выбор более свежей базы по дате, возврат встроенной базы и удаление пользовательской копии.
- **Экран «Ближайшие камеры»** — радар в переднем полукруге ±90° с радиусом 1000 м, кольцами 300/500/1000 м, группировкой камер и поддержкой до 50 целей.
- **Оверлей на центральном дисплее** — расстояние, ограничение, тип камеры и скорость; настраиваются положение, размер, прозрачность, показ только в SpeedCam или везде, отображение шкалы и включение только при превышении.
- **Приборная панель 6WB/6WA и HUD** — автоматическое или ручное определение приборки, проекции HUD F20/F30/F10/F15, чекбокс приоритета 6WB (снят — только свободные буферы, установлен — приоритет), знак ограничения, иконка камеры, тип камеры с прокруткой и расстояние. **ПРОТЕСТИРОВАНО ТОЛЬКО НА F30 6WB БЕЗ HUD**
- **Звуковое предупреждение** — сигнал `bell.wav` при превышении порога, включение/выключение и громкость 25/50/75/100 %.
- **Настройки и диагностика** — параметры сохраняются в `/var/opt/SpeedCam/`, журнал работы пишется в `/dev/shmem/SpeedCam.log`; меню доступно на русском, английском и немецком языках.
- **Резервный GPS** — при недоступности основного источника SpeedCam использует согласованные данные вторичных MOST-источников.

В меню SpeedCam доступны разделы: «Ближайшие камеры», «Движение и GPS», «Настройки» (внутри — «Предупреждения», «Приборная панель», «Оверлей», «Звук»), «База камер», «Диагностика» и «О приложении».

Актуальную выгрузку базы камер можно скачать на [openspeedcam.net/export](https://openspeedcam.net/export) — для этого нужна регистрация на сайте. Сохраните файл как `cameras.txt` и загрузите его через меню «База камер» → «Загрузить с USB».

## Установка и обновление

> **Важно:** устанавливайте и обновляйте SpeedCam только на стоянке, по SSH с правами root. Не прерывайте запись и заранее сохраните резервную копию. SpeedCam рассчитан на NBT Evo ID5/ID6 Light (эталон HMI F30 007_051_002). Часть возможностей проверена в IDEmu и хостовых тестах; перед использованием на автомобиле проверяйте совместимость.

Краткая инструкция по установке: [`install.md`](install.md).

Пакет `SpeedCam-0.7.15-USB.zip` предназначен для обновления уже установленной SpeedCam. Распакуйте архив на USB-флешку. На NBT найдите имя флешки в `/mnt` и выполните команды по одной:

```sh
U=/mnt/umass00100t7/SpeedCam-0.7.15
sh "$U/speedcam-install.sh" check
sh "$U/speedcam-install.sh" install
```

- `check` проверяет контрольные суммы комплекта, текущую установку и базу камер.
- `install` создаёт резервную копию в `/opt/speedcam-backup/upgrade-0715/previous`, заменяет только файлы SpeedCam и возвращает `/fs/sda0` в режим только чтения.
- Настройки в `/var/opt/SpeedCam/` сохраняются.
- Штатные файлы NBT, HMI и `nbt-aad` не затрагиваются.

После успешной установки штатно перезапустите NBT и проверьте работу:

```sh
pidin ar | grep nbt-speedcamsd
cat /dev/shmem/SpeedCam.log
```

Ожидаются строки `daemon 0.7.15`, `create version=0.7.15`, `DB count=208190 error=0` и `CDS driving.gear subscribed`.

### Откат

```sh
U=/mnt/umass00100t7/SpeedCam-0.7.15
sh "$U/speedcam-install.sh" rollback
```

После отката перезапустите NBT. Резервная копия и настройки SpeedCam остаются на месте.

Подробные шаги, ручная установка, контрольные суммы и проверка после перезагрузки описаны в [`packaging/UPDATE-0.7.15.md`](packaging/UPDATE-0.7.15.md). Первичная установка и старые варианты SSH/USB — в [`packaging/INSTALL.md`](packaging/INSTALL.md) и [`packaging/INSTALL-USB.md`](packaging/INSTALL-USB.md).

## Сборка из исходников

Для сборки нужны:

- Windows и Python 3.10+;
- QNX SDP 6.5 с `qcc` в `PATH`, настроенными `QNX_HOST`, `QNX_TARGET` и лицензией;
- локальные QNX-библиотеки `rhmiapp/lib/libAppFramework.A.so` и `libCoreFramework.A.so` из комплекта HMI (они не входят в Git).

Сборка production-пакета и хостовые тесты:

```powershell
python -B tools/build/build.py
python -B tests/run_all.py
```

Результат сборки — `build/SpeedCam`: плагин, демон, база камер, `bell.wav`, ресурсы, `BUILD.txt` и `SHA256SUMS`. Для сборки USB-архива обновления используется:

```powershell
python -B packaging/usb0715.py
```

Проверка на IDEmu с виртуальным автомобилем:

```powershell
python -X utf8 -B tools/emulator/gps_scenario.py
```

## Благодарности

Спасибо авторам и проектам, чьи материалы помогли сделать SpeedCam:

- **[Sq00ky/Supra-iDrive6-Android-Auto](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)** (NBT-AAD) — спасибо за исследование ABI и загрузки плагинов NBT; часть ABI-кода адаптирована из этого проекта.
- **[wyzowl/sfx-kit](https://github.com/wyzowl/sfx-kit)** — спасибо за звуковые материалы; `bell.wav` подготовлен из `sounds/tones/tone-ding-high.wav` (CC0 1.0).
- **[st1ng/nbtevo-carplay-advanced](https://github.com/st1ng/nbtevo-carplay-advanced)** — спасибо за справочные материалы по палитре 6WB/HUD (`HUD_COLOURS.md`).

Отдельная благодарность:

- участникам **OpenSpeedcam** и **OpenStreetMap** за данные о камерах;
- **RadarBase** за справочник типов камер и исходные значки.

## Лицензия и сторонние материалы

Код SpeedCam распространяется по лицензии **PolyForm Noncommercial 1.0.0** — см. [`LICENSE.md`](LICENSE.md).

Required Notice:

> Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)

Сведения о базе камер и лицензии данных: [`packaging/DATABASE-NOTICE.md`](packaging/DATABASE-NOTICE.md), [`assets/database/NOTICE.md`](assets/database/NOTICE.md).

Сведения о звуке: [`packaging/SOUND-NOTICE.md`](packaging/SOUND-NOTICE.md).

Сведения об иконках камер: [`assets/radarbase/README.md`](assets/radarbase/README.md).

Права на внешние библиотеки, образы и сторонние материалы в проект не входят.

---

## English

**SpeedCam** is an application and background service for BMW NBT Evo (ID5/ID6 Light) that warns about speed cameras and road hazards using GPS.

SpeedCam shows warnings in the media interface, on the central display, in the 6WB/6WA instrument cluster and HUD projection, and provides a nearest-camera radar.

Current version: **0.7.15**, built-in OpenSpeedcam database dated 21.12.2026 (208,190 entries).

> **Stock files are untouchable.** SpeedCam does not modify, replace, or substitute stock NBT files: `HmiMain3D`, libraries, resources, configuration, or images. Stock files are read-only. Installation, update, and rollback work only with SpeedCam's own files and backups.

### Preview

| SpeedCam tile with warning | Nearest cameras screen |
| --- | --- |
| ![SpeedCam tile with warning](previews/speedcam-tile.png) | ![Nearest cameras screen](previews/nearest-cameras.png) |

### What SpeedCam can do

- **GPS camera and hazard warnings** — takes direction, distance, and speed limit into account; warns on approaching a camera, exceeding the threshold, and passing the camera.
- **OpenSpeedcam database** — built-in database dated 21.12.2026 with 208,190 entries; supports fixed cameras, DPS posts, red-light cameras, section/paired cameras, mobile cameras, and point average-speed warnings.
- **Flexible filters** — 13 camera and hazard categories, including pedestrian crossings, signs, speed bumps, bad road, dangerous turns, and intersections.
- **USB database updates** — load `cameras.txt` from a flash drive directly from the menu, select the newer database by date, restore the built-in database, or delete the user copy.
- **Nearest cameras screen** — ±90° forward radar with a 1000 m range, 300/500/1000 m rings, camera grouping, and support for up to 50 targets.
- **Central display overlay** — distance, limit, camera type, and speed; configurable position, size, opacity, SpeedCam-only or everywhere display, scale display, and over-speed-only mode.
- **6WB/6WA instrument cluster and HUD** — automatic or manual cluster detection, HUD profiles F20/F30/F10/F15, 6WB priority checkbox (unchecked: free buffers only; checked: priority), speed-limit sign, camera icon, camera type with scrolling, and distance. **TESTED ONLY ON F30 6WB WITHOUT HUD**
- **Sound warning** — `bell.wav` signal when the threshold is exceeded, on/off control, and 25/50/75/100 % volume.
- **Settings and diagnostics** — settings are stored in `/var/opt/SpeedCam/`, the log is written to `/dev/shmem/SpeedCam.log`; the menu is available in Russian, English, and German.
- **GPS fallback** — when the primary source is unavailable, SpeedCam uses consistent data from secondary MOST sources.

SpeedCam menu sections: **Nearest cameras**, **Motion and GPS**, **Settings** (Warnings, Instrument cluster, Overlay, Sound), **Camera database**, **Diagnostics**, and **About**.

The latest camera database export can be downloaded from [openspeedcam.net/export](https://openspeedcam.net/export) — registration on the site is required. Save it as `cameras.txt` and load it via **Camera database** → **Load from USB**.

### Installation and update

> **Important:** install and update SpeedCam only while parked, via SSH as root. Do not interrupt writes and keep a backup. SpeedCam targets NBT Evo ID5/ID6 Light (HMI F30 007_051_002 reference). Some features have been verified in IDEmu and host tests; verify compatibility before using in a car.

Quick installation guide: [`install.md`](install.md).

`SpeedCam-0.7.15-USB.zip` is intended for updating an existing SpeedCam installation. Extract the archive to a USB flash drive. On the NBT, find the flash drive name in `/mnt` and run the commands one by one:

```sh
U=/mnt/umass00100t7/SpeedCam-0.7.15
sh "$U/speedcam-install.sh" check
sh "$U/speedcam-install.sh" install
```

- `check` verifies package checksums, the current installation, and the camera database.
- `install` creates a backup in `/opt/speedcam-backup/upgrade-0715/previous`, replaces only SpeedCam files, and returns `/fs/sda0` to read-only mode.
- Settings in `/var/opt/SpeedCam/` are preserved.
- Stock NBT, HMI, and `nbt-aad` files are not touched.

After a successful installation, restart the NBT normally and check:

```sh
pidin ar | grep nbt-speedcamsd
cat /dev/shmem/SpeedCam.log
```

Expected lines: `daemon 0.7.15`, `create version=0.7.15`, `DB count=208190 error=0`, and `CDS driving.gear subscribed`.

#### Rollback

```sh
U=/mnt/umass00100t7/SpeedCam-0.7.15
sh "$U/speedcam-install.sh" rollback
```

Restart the NBT after rollback. The SpeedCam backup and settings remain in place.

Detailed steps, manual installation, checksums, and post-reboot verification are described in [`packaging/UPDATE-0.7.15.md`](packaging/UPDATE-0.7.15.md). Initial installation and legacy SSH/USB options are in [`packaging/INSTALL.md`](packaging/INSTALL.md) and [`packaging/INSTALL-USB.md`](packaging/INSTALL-USB.md).

### Building from source

Requirements:

- Windows and Python 3.10+;
- QNX SDP 6.5 with `qcc` in `PATH`, configured `QNX_HOST`, `QNX_TARGET`, and a license;
- local QNX libraries `rhmiapp/lib/libAppFramework.A.so` and `libCoreFramework.A.so` from the HMI kit (not tracked in Git).

Production bundle and host tests:

```powershell
python -B tools/build/build.py
python -B tests/run_all.py
```

Build output is `build/SpeedCam`: plugin, daemon, camera database, `bell.wav`, resources, `BUILD.txt`, and `SHA256SUMS`. To build the USB update archive:

```powershell
python -B packaging/usb0715.py
```

IDEmu virtual-car check:

```powershell
python -X utf8 -B tools/emulator/gps_scenario.py
```

### Credits

Thanks to the authors and projects whose materials helped build SpeedCam:

- **[Sq00ky/Supra-iDrive6-Android-Auto](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)** (NBT-AAD) — thanks for researching NBT ABI and plugin loading; part of the ABI code is adapted from this project.
- **[wyzowl/sfx-kit](https://github.com/wyzowl/sfx-kit)** — thanks for audio assets; `bell.wav` is derived from `sounds/tones/tone-ding-high.wav` (CC0 1.0).
- **[st1ng/nbtevo-carplay-advanced](https://github.com/st1ng/nbtevo-carplay-advanced)** — thanks for 6WB/HUD palette reference materials (`HUD_COLOURS.md`).

Additional thanks:

- **OpenSpeedcam** and **OpenStreetMap** contributors for camera data;
- **RadarBase** for the camera type reference and source icons.

### License and third-party materials

SpeedCam code is distributed under **PolyForm Noncommercial 1.0.0** — see [`LICENSE.md`](LICENSE.md).

Required Notice:

> Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)

Camera database and data license information: [`packaging/DATABASE-NOTICE.md`](packaging/DATABASE-NOTICE.md), [`assets/database/NOTICE.md`](assets/database/NOTICE.md).

Sound information: [`packaging/SOUND-NOTICE.md`](packaging/SOUND-NOTICE.md).

Camera icon information: [`assets/radarbase/README.md`](assets/radarbase/README.md).

Rights to external libraries, images, and third-party materials are not part of this project.
