# SpeedCam 0.7.4 · обновление с 0.7.3 и откат

Выполняйте по SSH из root на стоянке на рабочей машине. Скачайте этот ZIP и рядом с ним прилагаемый файл или распакуйте ZIP с USB-флешки. В этом архиве есть штатные файлы только SpeedCam; штатные файлы NBT, HMI и nbt-aad не затрагиваются. Проверьте mount и ls /mnt, найдите свою флешку и путь U. Команды ниже меняют раздел /fs/sda0. Не запускайте их во время движения и не прерывайте запись. Если проверка не прошла, верните раздел в режим только чтения командой mount -ur /fs/sda0. Все операции выполняются только над файлами SpeedCam.

Обновляются шесть файлов плагина, демон, база и звук `bell.wav`. Включена проверенная база OpenSpeedcam от 13.12.2026 с камерой №590096. Если на NBT уже установлена более свежая база, сохраните её и пропустите замену `cameras.txt`. Настройки `/var/opt/SpeedCam/` сохраняются, в том числе оверлей, приоритет, пороги, звук и параметры 6WB. Версия IPC остаётся `0x53430706`; плагин и демон обновляйте только вместе. В меню вместо циклического выбора добавлены радиокнопки: дистанция оповещения (300/500/1000 м), порог (+1/+10/+20 км/ч), громкость (25/50/75/100 %), режим 6WB (свободные/адаптивный/приоритет), размер и непрозрачность оверлея, параметры теста (лимит, скорость, дистанция, тип). Фильтр камер теперь два чекбокса «Стационарные» и «Средняя скорость»; отдельного пункта «Все камеры» нет, а когда отмечены оба — показываются все камеры. Бинарные переключатели «Вкл./Выкл.» остались прежними. В 6WB `0x1A` по-прежнему выводится полное название типа камеры с прокруткой по опции «Прокрутка типа»; расстояние передаётся только парой `0x1B/0x1C`. Экран «Ближайшие камеры» — радар с полукругом ±90° до 1000 м. Для средней скорости сохранены точечные оповещения `TYPE=41` и `TYPE=42`; средняя скорость по участку не рассчитывается. В комплектной базе от 13.12.2026 записей `TYPE=4/41/42/43` нет, поэтому для проверки этих оповещений используйте подготовленную запись в своей базе `cameras.txt`.

## 1. Проверка дотей

~~~sh
U=/mnt/umass00100t7/SpeedCam-0.7.4
P=/opt/hmi/ID5/data/ro/Plugins/SpeedCam
D=/opt/speedcam
B=/opt/speedcam-backup/upgrade-074
ls -la "$U" "$U/plugin" "$P" "$D"
ls -ld "$B"
~~~

В P и D должны находиться файлы SpeedCam 0.7.3, а каталог B — отсутствовать. Если B уже существует, остановитесь и выберите новое имя резервного каталога. Если отсутствует D/cameras.txt или D/nbt-speedcamsd, сначала сохраните текущее состояние и не продолжайте обновление.

## 2. Резервирование и проверка комплекта

~~~sh
mount -uw /fs/sda0
mkdir -p /opt/speedcam-backup
mkdir "$B"
mkdir "$B/previous" "$B/new"
for f in SpeedCam.xml SpeedCam.manifest SpeedCam.pba SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip libSpeedCam.so; do cp -p "$P/$f" "$B/previous/$f" && cp "$U/plugin/$f" "$B/new/$f" || break; done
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

В каталоге `new` должен появиться комплект файлов. Команда проверки базы должна вернуть код 0. Сверьте суммы cksum с эталоном. Для проверки звука в комплекте также лежит `bell.wav`; если он отсутствует в `new`, остановитесь до установки.

~~~text
3302798444 135916 libSpeedCam.so
1998569907 37102 SpeedCam.xml
1889154949 557 SpeedCam.manifest
93808353 3231 SpeedCam.pba
3981594175 85642 SpeedCam_ALL_Images.zip
3918419138 5376 SpeedCam_ALL_Texts.zip
1190797049 445727 nbt-speedcamsd
4171825198 2972395 cameras.txt
506857742 71618 bell.wav
~~~

## 3. Установка

~~~sh
for f in SpeedCam.xml SpeedCam.manifest SpeedCam.pba SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip libSpeedCam.so; do mv -f "$B/new/$f" "$P/$f" || break; done
mv -f "$B/new/cameras.txt" "$D/cameras.txt"
mv -f "$B/new/nbt-speedcamsd" "$D/nbt-speedcamsd"
mv -f "$B/new/bell.wav" "$D/bell.wav"
sync
mount -ur /fs/sda0
mount
~~~

Перезапустите NBT штатным способом. Проверьте журнал и процесс.

~~~sh
pidin ar | grep nbt-speedcamsd
cat /dev/shmem/SpeedCam.log
~~~

Ожидаются строки `daemon 0.7.4`, `create version=0.7.4`, `build=<hash>`, `ipc=0x53430706`, `DB count=74096 error=0` для комплектной базы, `CDS driving.gear subscribed`, а также `SOUND ...` с путём `/opt/speedcam/bell.wav` при проверке звука. В меню «Предупреждения» проверьте радиокнопки дистанции 300/500/1000 м, порога +1/+10/+20 км/ч и два чекбокса фильтра «Стационарные» / «Средняя скорость»: при обоих отмеченных показываются все камеры, при снятии обоих — ни одной. В меню «Приборная панель», «Звук», «Оверлей» и «Параметры теста» проверьте соответствующие радиогруппы; бинарные «Вкл./Выкл.» остаются переключателями. В 6WB проверьте полное название типа в `0x1A` и прокрутку по опции «Прокрутка типа»; расстояние — только в `0x1B/0x1C`, `0x35` не используется. При наличии записей `TYPE=41` и `TYPE=42` проверьте оповещения средней скорости на CID, 6WB и в списке; после проверки звука и предупреждений убедитесь, что нет конфликтов с Android Auto, звонками, PDC и штатной навигацией.

## 4. Откат

После неудачного обновления по SSH снова задайте P, D и B из первого блока. Убедитесь, что в `B/previous` есть все семь прежних файлов плагина и демона, а также отметка о прежнем `bell.wav`. Откат возвращает плагин и демон 0.7.3, базу и `bell.wav`; настройки `/var/opt/SpeedCam/` остаются на месте. Не копируйте файлы из `B` вручную поверх P или D при движении и не используйте чужие файлы.

~~~sh
mount -uw /fs/sda0
for f in SpeedCam.xml SpeedCam.manifest SpeedCam.pba SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip libSpeedCam.so; do cp -p "$B/previous/$f" "$B/restore-$f" && mv -f "$B/restore-$f" "$P/$f" || break; done
for f in cameras.txt nbt-speedcamsd; do cp -p "$B/previous/$f" "$B/restore-$f" && mv -f "$B/restore-$f" "$D/$f" || break; done
if [ -f "$B/previous/bell.wav" ]; then cp -p "$B/previous/bell.wav" "$B/restore-bell.wav" && mv -f "$B/restore-bell.wav" "$D/bell.wav"; else rm -f "$D/bell.wav"; fi
sync
mount -ur /fs/sda0
mount
~~~

Перезапустите NBT и проверьте журнал и процесс. Файлы в nbt-aad не менялись, их отдельное обновление не требуется. После успешной проверки резервный каталог можно удалить штатными средствами, когда вы убедитесь, что откат больше не нужен.
