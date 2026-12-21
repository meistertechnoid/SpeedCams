# SpeedCam 0.7.8 · обновление с 0.7.7 и откат

Выполняйте по SSH из root на стоянке на рабочей машине. Скачайте этот ZIP и рядом с ним прилагаемый файл или распакуйте ZIP с USB-флешки. В этом архиве есть штатные файлы только SpeedCam; штатные файлы NBT, HMI и nbt-aad не затрагиваются. Проверьте mount и ls /mnt, найдите свою флешку и путь U. Команды ниже меняют раздел /fs/sda0. Не запускайте их во время движения и не прерывайте запись. Если проверка не прошла, верните раздел в режим только чтения командой mount -ur /fs/sda0. Все операции выполняются только над файлами SpeedCam.

Обновляются шесть файлов плагина, демон, база и звук `bell.wav`. Включена проверенная база OpenSpeedcam от 13.12.2026 с камерой №590096. Если на NBT уже установлена более свежая база, не запускайте замену `cameras.txt` без отдельного сохранения: этот архив устанавливает свою базу, а откат возвращает прежнюю из резервной копии. Настройки `/var/opt/SpeedCam/` сохраняются, в том числе оверлей, пороги, звук и параметры 6WB. Версия IPC остаётся `0x53430706`; плагин и демон обновляйте только вместе.

В меню приложения удалены разделы «Тесты» и «Параметры теста», а также кнопка «Проверка звука». Автоматическое звуковое оповещение при превышении сохранено. Исправлен старт главного меню: новая плитка SpeedCam вставляется после текущей выбранной плитки, не сдвигая фокус, поэтому навигация и камеры больше не подсвечиваются одновременно. В «Предупреждениях» дистанция (300/500/1000 м) и порог (+1/+10/+20 км/ч) выбираются радиокнопками, фильтр камер — шестью чекбоксами: «Стационарные», «Пост ДПС», «Красный свет / СТОП-линия», «Секционные / парные», «Мобильные / треноги», «Средняя скорость». Если отмечены все шесть — показываются все камеры; снятая категория исключается; если сняты все — камеры не показываются. В «Приборной панели», «Звуке» и «Оверлее» остались радиогруппы режима 6WB, громкости, размера и непрозрачности, а бинарные переключатели «Вкл./Выкл.» остались прежними. В 6WB `0x1A` выводится полное название типа камеры с прокруткой по опции «Прокрутка типа»; расстояние передаётся только парой `0x1B/0x1C`. Экран «Ближайшие камеры» — радар с полукругом ±90° до 1000 м. Для средней скорости сохранены точечные оповещения `TYPE=41` и `TYPE=42`; средняя скорость по участку не рассчитывается. В комплектной базе от 13.12.2026 записей `TYPE=4/41/42/43` нет. В 0.7.8 обновлены только собственные иконки интерфейса SpeedCam в акценте BMW A17 Havanna Metallic; иконки камер, знаки ограничения и RadarBase-ассеты не менялись.

## 1. Проверка дотей

~~~sh
U=/mnt/umass00100t7/SpeedCam-0.7.8
P=/opt/hmi/ID5/data/ro/Plugins/SpeedCam
D=/opt/speedcam
B=/opt/speedcam-backup/upgrade-078
ls -la "$U" "$U/plugin" "$P" "$D"
ls -ld "$B"
~~~

В P и D должны находиться файлы SpeedCam 0.7.7, а каталог B — отсутствовать. Если B уже существует, остановитесь и выберите новое имя резервного каталога. Если отсутствует D/cameras.txt или D/nbt-speedcamsd, сначала сохраните текущее состояние и не продолжайте обновление.

## 2. Резервирование и проверка комплекта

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

В каталоге `new` должен появиться комплект файлов. Команда проверки базы должна вернуть код 0. Сверьте суммы cksum с эталоном. Для проверки звука в комплекте также лежит `bell.wav`; если он отсутствует в `new`, остановитесь до установки.

~~~text
782194107 114721 libSpeedCam.so
1343376027 30429 SpeedCam.xml
1889154949 557 SpeedCam.manifest
93808353 3231 SpeedCam.pba
2867915601 149174 SpeedCam_ALL_Images.zip
1448340390 4384 SpeedCam_ALL_Texts.zip
4066734890 443514 nbt-speedcamsd
4171825198 2972395 cameras.txt
506857742 71618 bell.wav
~~~

## 3. Установка

~~~sh
set -eu
for f in SpeedCam.xml SpeedCam.manifest SpeedCam.pba SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip libSpeedCam.so; do mv -f "$B/new/$f" "$P/$f"; done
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

Ожидаются строки `daemon 0.7.8`, `create version=0.7.8`, `build=<hash>`, `ipc=0x53430706`, `DB count=79714 error=0` для комплектной базы, `CDS driving.gear subscribed`, а также автоматические `SOUND warning ... start wav=/opt/speedcam/bell.wav` при реальном превышении. В главном меню не должно быть пунктов «Тесты» и «Параметры теста», а на странице «Звук» — кнопки «Проверка звука». В меню «Предупреждения» проверьте радиокнопки дистанции 300/500/1000 м, порога +1/+10/+20 км/ч и шесть чекбоксов фильтра: все отмечены — все камеры, снятая категория исключается, сняты все — камеры не показываются. В меню «Приборная панель», «Звук» и «Оверлей» проверьте соответствующие радиогруппы; бинарные «Вкл./Выкл.» остаются переключателями. В 6WB проверьте полное название типа в `0x1A` и прокрутку по опции «Прокрутка типа»; расстояние — только в `0x1B/0x1C`, `0x35` не используется. При наличии записей `TYPE=41` и `TYPE=42` проверьте оповещения средней скорости на CID, 6WB и в списке; после проверки предупреждений убедитесь, что нет конфликтов с Android Auto, звонками, PDC и штатной навигацией.

## 4. Откат

После неудачного обновления по SSH снова задайте P, D и B из первого блока. Убедитесь, что в `B/previous` есть все шесть прежних файлов плагина, демон, база и один из файлов `bell.wav` или `bell.wav.absent`. Откат возвращает плагин и демон 0.7.7, базу и `bell.wav`; настройки `/var/opt/SpeedCam/` остаются на месте. Не копируйте файлы из `B` вручную поверх P или D при движении и не используйте чужие файлы.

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
