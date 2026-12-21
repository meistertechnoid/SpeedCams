# SpeedCam 0.6.4 · обновление с 0.6.3 и откат

Выполняйте по SSH от root на стоянке при устойчивом питании. Распакуйте внешний ZIP в корень флешки. Внутренние ZIP не распаковывайте. Проверьте mount и ls /mnt, подставьте имя своей флешки в U. Команды рассчитаны на /fs/sda0 в режиме чтения. Выполняйте блоки по порядку, команды по одной. При ошибке остановитесь. Если запись открыта, верните mount -ur /fs/sda0. До перезапуска при частичной установке восстановите комплект из резервной копии.

Обновляются шесть файлов плагина, демон и база. Включена предоставленная база от 13.12.2026 с камерой №590096. Если на NBT уже стоит более свежая база, сохраните её и пропустите замену cameras.txt. Настройки /var/opt/SpeedCam/ сохраняются, в том числе размер и положение оверлея и приоритет камер. Старый плагин и новый демон используют разные версии IPC, поэтому обновляйте их вместе.

## 1. Проверка путей

~~~sh
U=/mnt/umass00100t7/SpeedCam-0.6.4
P=/opt/hmi/ID5/data/ro/Plugins/SpeedCam
D=/opt/speedcam
B=/opt/speedcam-backup/upgrade-064
ls -la "$U" "$U/plugin" "$P" "$D"
ls -ld "$B"
~~~

В P и D должен находиться полный комплект SpeedCam 0.6.3. Каталог B должен отсутствовать. При повторном обновлении выберите новое имя и запомните его для отката.

## 2. Сохранение и проверка комплекта

~~~sh
mount -uw /fs/sda0
mkdir -p /opt/speedcam-backup
mkdir "$B"
mkdir "$B/previous" "$B/new"
for f in SpeedCam.xml SpeedCam.manifest SpeedCam.pba SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip libSpeedCam.so; do cp -p "$P/$f" "$B/previous/$f" && cp "$U/plugin/$f" "$B/new/$f" || break; done
cp -p "$D/nbt-speedcamsd" "$B/previous/nbt-speedcamsd"
cp -p "$D/cameras.txt" "$B/previous/cameras.txt"
sync
cp "$U/nbt-speedcamsd" "$B/new/nbt-speedcamsd"
cp "$U/cameras.txt" "$B/new/cameras.txt"
chmod 644 "$B/new/"*
chmod 755 "$B/new/nbt-speedcamsd" "$B/new/libSpeedCam.so"
ls -l "$B/previous" "$B/new"
cksum "$B/new/"*
"$B/new/nbt-speedcamsd" --check "$B/new/cameras.txt"
echo $?
~~~

В каждом каталоге должно быть восемь файлов. Продолжайте только при коде 0 и совпадении всех сумм cksum и размеров.

~~~text
1385584932 94668 libSpeedCam.so
3931874349 278269 nbt-speedcamsd
1889154949 557 SpeedCam.manifest
93808353 3231 SpeedCam.pba
2881386334 12964 SpeedCam.xml
4192194501 20748 SpeedCam_ALL_Images.zip
1732794167 4879 SpeedCam_ALL_Texts.zip
4171825198 2972395 cameras.txt
~~~

## 3. Установка

~~~sh
for f in SpeedCam.xml SpeedCam.manifest SpeedCam.pba SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip libSpeedCam.so; do mv -f "$B/new/$f" "$P/$f" || break; done
mv -f "$B/new/cameras.txt" "$D/cameras.txt"
mv -f "$B/new/nbt-speedcamsd" "$D/nbt-speedcamsd"
sync
mount -ur /fs/sda0
mount
~~~

Перезапустите NBT штатным способом. Проверьте журнал.

~~~sh
pidin ar | grep nbt-speedcamsd
cat /dev/shmem/SpeedCam.log
~~~

Ожидаются daemon 0.6.4, DB count=74096 error=0 для комплектной базы, CDS driving.gear subscribed и при тесте `test=N result=allowed` без условий по P, скорости, передачам, GPS, MOST и CDS. Оверлей CID теперь создаёт собственную поверхность 1380 на весь экран CID, но рисует компактную полупрозрачную плашку сверху или снизу по центру; вне плашки экран прозрачен. В журнале открытия/скрытия ищите строки `CID open`, `CID reuse`, `CID hide` с разрешением, source/destination, native surface ID и порядком слоёв. На 6WB при включённой галке приоритета камер SpeedCam забирает терминал 82/00 на время предупреждения и удерживает его до конца, в том числе при непрерывных обновлениях музыки и навигации; после проезда управление возвращается. В журнале ищите `6WB priority takeover`, `6WB state=ready mask=...`, `6WB tx ...`, `6WB stats ...`, `6WB overwrite ...` и `6WB release ...`.

## 4. Откат

После повторного подключения по SSH снова задайте P, D и B из первого блока. Убедитесь, что в B/previous есть все восемь файлов. При ошибке любой команды прервите процедуру и не перезапускайте NBT с частично заменёнными файлами. Восстанавливается в том числе прежняя база. Копии сохраняются.

~~~sh
mount -uw /fs/sda0
for f in SpeedCam.xml SpeedCam.manifest SpeedCam.pba SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip libSpeedCam.so; do cp -p "$B/previous/$f" "$B/restore-$f" && mv -f "$B/restore-$f" "$P/$f" || break; done
for f in cameras.txt nbt-speedcamsd; do cp -p "$B/previous/$f" "$B/restore-$f" && mv -f "$B/restore-$f" "$D/$f" || break; done
sync
mount -ur /fs/sda0
mount
~~~

Перезапустите NBT и проверьте запуск прежней версии. Штатные файлы и nbt-aad во всех шагах остаются без изменений.
