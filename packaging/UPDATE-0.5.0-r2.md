# Обновление SpeedCam 0.5.0 до 0.5.0-r2

Выполняйте по SSH от root на стоянке при стабильном питании. При ошибке остановитесь. В /opt ожидается исходный режим чтения. Проверьте mount и имя накопителя в /mnt. Для перехода с 0.4.0 есть отдельная инструкция. При обновлении с 0.5.0 база остаётся на месте. Порог по умолчанию +20, прежние +10 и +20 сохраняются, +0 и +5 заменяются на +20. При изменении настроек запись переходит в формат SC2.

~~~sh
U=/mnt/umass01200t7
P=/opt/hmi/ID5/data/ro/Plugins/SpeedCam
D=/var/opt/SpeedCam
B=/opt/speedcam-backup/upgrade-050-r2
ls -la "$P"
ls -la "$D"
~~~

Убедитесь, что B, D/previous-r2 и D/nbt-speedcamsd.new отсутствуют. Проверьте наличие прежнего демона в D. Не продолжайте при наличии ссылок вместо каталогов. Замените U на путь к распакованному архиву.

~~~sh
mkdir "$D/previous-r2"
cp "$D/nbt-speedcamsd" "$D/previous-r2/"
if test -f "$D/options"; then cp "$D/options" "$D/previous-r2/"; fi
cp "$U/nbt-speedcamsd" "$D/nbt-speedcamsd.new"
chmod 755 "$D/nbt-speedcamsd.new"
"$D/nbt-speedcamsd.new" --check "$D/cameras.txt"
echo $?
~~~

Только при коде 0 подготовьте шесть файлов плагина.

~~~sh
mount -uw /fs/sda0
mkdir "$B"
mkdir "$B/new"
cd "$B/new"
cp "$U/libSpeedCam.so" .
cp "$U/SpeedCam.manifest" .
cp "$U/SpeedCam.xml" .
cp "$U/SpeedCam.pba" .
cp "$U/SpeedCam_ALL_Images.zip" .
cp "$U/SpeedCam_ALL_Texts.zip" .
chmod 755 . libSpeedCam.so
chmod 644 SpeedCam.manifest SpeedCam.xml SpeedCam.pba SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip
cksum libSpeedCam.so SpeedCam.xml SpeedCam.manifest SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip SpeedCam.pba "$D/nbt-speedcamsd.new"
~~~

Сверьте суммы с таблицей в MANUAL-0.5.0-r2.md. При ошибке верните режим чтения командой mount -ur /fs/sda0.

~~~sh
cd /
mv "$P" "$B/previous"
test ! -e "$P" && mv "$B/new" "$P"
mv -f "$D/nbt-speedcamsd.new" "$D/nbt-speedcamsd"
sync
mount -ur /fs/sda0
~~~

Если перенос папки не удался и P отсутствует, верните её командой mv "$B/previous" "$P" до возврата в режим чтения. Проверьте mount и перезапустите NBT.

## Откат к 0.5.0

Снова задайте P, D, B. Проверьте наличие резервных копий в B/previous и D/previous-r2 и отсутствие B/revision и D/options.r2.

~~~sh
mount -uw /fs/sda0
mv "$P" "$B/revision"
test ! -e "$P" && mv "$B/previous" "$P"
mv "$D/nbt-speedcamsd" "$D/previous-r2/revision"
mv "$D/previous-r2/nbt-speedcamsd" "$D/"
chmod 755 "$D/nbt-speedcamsd"
if test -f "$D/options"; then mv "$D/options" "$D/options.r2"; fi
if test -f "$D/previous-r2/options"; then cp "$D/previous-r2/options" "$D/"; fi
sync
mount -ur /fs/sda0
~~~

Проверьте mount и перезапустите NBT.
