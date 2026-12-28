# SpeedCam 0.7.15 · обновление с 0.7.14 и откат

Выполняйте по SSH из root на стоянке на рабочей машине. Скачайте этот ZIP и рядом с ним прилагаемый файл или распакуйте ZIP с USB-флешки. В этом архиве есть штатные файлы только SpeedCam; штатные файлы NBT, HMI и nbt-aad не затрагиваются. Проверьте mount и ls /mnt, найдите свою флешку и путь U. Команды ниже меняют раздел /fs/sda0. Не запускайте их во время движения и не прерывайте запись. Если проверка не прошла, верните раздел в режим только чтения командой mount -ur /fs/sda0. Все операции выполняются только над файлами SpeedCam.

Обновляются шесть файлов плагина, демон, база и звук `bell.wav`. Включена база OpenSpeedcam от 21.12.2026 16:50 (208 190 уникальных валидных записей; 560 некорректных строк и 254 дубликата пропускаются загрузчиком). Если на NBT уже установлена более свежая база, не заменяйте `cameras.txt` без отдельного сохранения: этот архив устанавливает свою базу, а откат возвращает прежнюю из резервной копии. Настройки `/var/opt/SpeedCam/` сохраняются, в том числе оверлей, пороги, звук и параметры 6WB. Версия IPC — `0x53430707`; плагин и демон обновляйте только вместе.

В 0.7.15 исправлено автоопределение приборки 6WB/6WA на общем терминале 82/00: запрос ImageGetSize теперь действительно проходит через MOST-клиент, перебирает формы `[handle]` и `[handle][01]` с типом передачи 0/4 и принимает шести- и семибайтные ответы; в журнал добавлены строки `HUD probe ...` (включая первые байты ответа `data=...` для неизвестных/отклонённых форм). Ручной выбор 6WB работает как прежде. Возможности 0.7.14 сохранены: выбор типа приборки (Авто/6WB/6WA/Выкл.) и проекции HUD (Авто/F20/F30/F10/F15/Выкл.), компактный вывод 6WA и проекции, скрытие строк выбора при выключенной «Приборной панели», временная строка состояния выходов и правило 6WB 82/02 → 82/00 → ошибка. День/ночь и аппаратная приёмка новых профилей в этот релиз не входят; перед проверкой на автомобиле сохраните резервную копию. Все прежние возможности 0.7.13 сохранены.

**Важно:** обновление только `plugin/` и `nbt-speedcamsd` без `cameras.txt` оставляет старую встроенную базу. Используйте скрипт установки или проверяйте `cksum` и `--check` после установки.

## 1. Проверка дотей

~~~sh
U=/mnt/umass00100t7/SpeedCam-0.7.15
P=/opt/hmi/ID5/data/ro/Plugins/SpeedCam
D=/opt/speedcam
B=/opt/speedcam-backup/upgrade-0715
ls -la "$U" "$U/plugin" "$P" "$D"
ls -ld "$B"
~~~

В P и D должны находиться файлы SpeedCam 0.7.14, а каталог B — отсутствовать. Если B уже существует, остановитесь и выберите новое имя резервного каталога. Если отсутствует D/cameras.txt или D/nbt-speedcamsd, сначала сохраните текущее состояние и не продолжайте обновление. В `U` должны быть `speedcam-install.sh`, `plugin/`, `cameras.txt`, `nbt-speedcamsd` и `bell.wav`.

## 2. Рекомендуемая установка скриптом

~~~sh
sh "$U/speedcam-install.sh" check
sh "$U/speedcam-install.sh" install
~~~

Скрипт проверяет контрольные суммы всех файлов комплекта, требует отсутствия каталога B, создаёт резервную копию в `B/previous`, проверяет базу парсером, атомарно заменяет файлы в P и D, повторно проверяет установленные файлы и возвращает `/fs/sda0` в режим только чтения. При ошибке он выводит `STOP:` и не должен оставлять раздел в режиме записи. Для отката используйте `sh "$U/speedcam-install.sh" rollback`.

## 3. Ручная установка

Если скрипт запустить нельзя, выполните шаги ниже.

~~~sh
set -eu
mount -uw /fs/sda0
mkdir -p /opt/speedcam-backup
mkdir "$B"
mkdir "$B/previous" "$B/new"
for f in SpeedCam.xml SpeedCam.manifest SpeedCam.pba SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip libSpeedCam.so; do cp -p "$P/$f" "$B/previous/$f"; cp "$U/plugin/$f" "$B/new/$f"; done
cp -p "$D/nbt-speedcamsd" "$B/previous/nbt-speedcamsd"
cp -p "$D/cameras.txt" "$B/previous/cameras.txt"
if [ -f "$D/bell.wav" ]; then cp -p "$D/bell.wav" "$B/previous/bell.wav"; else : > "$B/previous/bell.wav.absent"; fi
sync
cp "$U/nbt-speedcamsd" "$B/new/nbt-speedcamsd"
cp "$U/cameras.txt" "$B/new/cameras.txt"
cp "$U/bell.wav" "$B/new/bell.wav"
chmod 644 "$B/new/"*
chmod 755 "$B/new/nbt-speedcamsd" "$B/new/libSpeedCam.so"
ls -l "$B/previous" "$B/new"
cksum "$B/new/"*
"$B/new/nbt-speedcamsd" --check "$B/new/cameras.txt"
echo $?
~~~

В каталоге `new` должен появиться комплект файлов. Команда проверки базы должна вернуть код 0 и строку с `loaded=208190`. Сверьте суммы cksum с эталоном. Для проверки звука в комплекте также лежит `bell.wav`; если он отсутствует в `new`, остановитесь до установки.

~~~text
2685549997 125652 libSpeedCam.so
2683694792 32221 SpeedCam.xml
1889154949 557 SpeedCam.manifest
93808353 3231 SpeedCam.pba
1737348913 177044 SpeedCam_ALL_Images.zip
2958981688 5131 SpeedCam_ALL_Texts.zip
1101848524 506991 nbt-speedcamsd
207481732 7911740 cameras.txt
506857742 71618 bell.wav
622185827 6755 speedcam-install.sh
696557213 1381 DATABASE-NOTICE.md
2002422760 865 SOUND-NOTICE.md
2095719095 7049 CC0-1.0.txt
3418279358 4682 LICENSE.md
~~~

~~~sh
set -eu
for f in SpeedCam.xml SpeedCam.manifest SpeedCam.pba SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip libSpeedCam.so; do mv -f "$B/new/$f" "$P/$f"; done
mv -f "$B/new/cameras.txt" "$D/cameras.txt"
mv -f "$B/new/nbt-speedcamsd" "$D/nbt-speedcamsd"
mv -f "$B/new/bell.wav" "$D/bell.wav"
sync
cksum "$P/libSpeedCam.so" "$D/nbt-speedcamsd" "$D/cameras.txt" "$D/bell.wav"
"$D/nbt-speedcamsd" --check "$D/cameras.txt"
sync
mount -ur /fs/sda0
mount
ls -l "$D/cameras.txt" "$D/nbt-speedcamsd"
~~~

Перед перезагрузкой убедитесь, что суммы установленных `libSpeedCam.so`, `nbt-speedcamsd`, `cameras.txt` и `bell.wav` совпали с таблицей выше, а `--check` вернул код 0 и `loaded=208190`. Только после этого перезапускайте NBT.

## 4. Проверка после перезагрузки

Перезапустите NBT штатным способом. Проверьте журнал и процесс.

~~~sh
pidin ar | grep nbt-speedcamsd
cat /dev/shmem/SpeedCam.log
~~~

Ожидаются строки `daemon 0.7.15`, `create version=0.7.15`, `build=<hash>`, `ipc=0x53430707`, `DB count=208190 error=0 source=1` с датой `21-12-2026 16:50` и путём `/opt/speedcam/cameras.txt`, `DB file=... loaded=208190` и `CDS driving.gear subscribed`, а также автоматические `SOUND warning ... start wav=/opt/speedcam/bell.wav` при реальном превышении. Если ранее в `/var/opt/SpeedCam/` уже была сохранена пользовательская база, при более свежей дате она может быть выбрана вместо встроенной (при равных датах — пользовательская); в разделе «База камер» нажмите «Вернуть встроенную базу», чтобы удалить пользовательскую копию и использовать встроенную. При `Тип приборки = Авто` ожидаются также строки `HUD probe start inst=0 handle=0x1F`, `HUD probe tx ...` (или `refused`/`timeout`), `HUD probe answer ...` и затем `HUD decision cluster=6WB/detected` либо `cluster=6WA F20/F30/detected`; ручной выбор 6WB по-прежнему даёт `cluster=6WB/manual`.

В меню «База камер» проверьте: активная база и дата, источник, строка USB с размером и датой файла, этапы копирования/проверки при нажатии «Загрузить с USB», итог «Готово: активна база ...», ошибки при отсутствии файла, кнопка «Вернуть встроенную базу» и подтверждение удаления. В меню «Предупреждения» проверьте тринадцать чекбоксов фильтра: семь новых («Пешеходные переходы», «Знаки и населённые пункты», «Лежачие полицейские», «Плохая дорога», «Опасные повороты», «Опасные перекрёстки», «Прочие опасности») по умолчанию сняты; отмеченные категории показываются, снятые исключаются. В 0.7.13 главное меню и страницы настроек используют широкий шаблон RHMI без правой панели предпросмотра; экран «Ближайшие камеры» остаётся прежним радаром. В 6WB проверьте полное название типа в `0x1A` и прокрутку по опции «Прокрутка типа»; расстояние — только в `0x1B/0x1C`, `0x35` не используется. После проверки предупреждений убедитесь, что нет конфликтов с Android Auto, звонками, PDC и штатной навигацией.

## 5. Откат

После неудачного обновления по SSH снова задайте P, D и B из первого блока. Убедитесь, что в `B/previous` есть все шесть прежних файлов плагина, демон, база и один из файлов `bell.wav` или `bell.wav.absent`. Откат возвращает плагин и демон 0.7.14, базу и `bell.wav`; настройки `/var/opt/SpeedCam/` остаются на месте. Не копируйте файлы из `B` вручную поверх P или D при движении и не используйте чужие файлы.

Скрипт отката (если устанавливали скриптом):

~~~sh
sh "$U/speedcam-install.sh" rollback
~~~

Ручной откат:

~~~sh
set -eu
mount -uw /fs/sda0
for f in SpeedCam.xml SpeedCam.manifest SpeedCam.pba SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip libSpeedCam.so; do cp -p "$B/previous/$f" "$B/restore-$f"; mv -f "$B/restore-$f" "$P/$f"; done
for f in cameras.txt nbt-speedcamsd; do cp -p "$B/previous/$f" "$B/restore-$f"; mv -f "$B/restore-$f" "$D/$f"; done
if [ -f "$B/previous/bell.wav" ]; then cp -p "$B/previous/bell.wav" "$B/restore-bell.wav"; mv -f "$B/restore-bell.wav" "$D/bell.wav"; elif [ -f "$B/previous/bell.wav.absent" ]; then rm -f "$D/bell.wav"; else echo "missing bell.wav backup" >&2; exit 1; fi
sync
mount -ur /fs/sda0
mount
~~~

Перезапустите NBT и проверьте журнал и процесс. Файлы в nbt-aad не менялись, их отдельное обновление не требуется. После успешной проверки резервный каталог можно удалить штатными средствами, когда вы убедитесь, что откат больше не нужен.
