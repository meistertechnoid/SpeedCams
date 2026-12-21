# SpeedCam 0.6.2 · обновление с 0.6.1 и откат

Демон и база находятся в `/opt/speedcam/` строго в нижнем регистре. Настройки и `display` остаются в `/var/opt/SpeedCam/`. Штатные файлы не заменяются. Обновление меняет только `libSpeedCam.so` и `nbt-speedcamsd`; существующие `cameras.txt`, настройки и `display` сохраняются.

## Обновление по SSH с USB

На стоянке при стабильном питании распакуйте ZIP в корень флешки. Внутренние архивы ресурсов оставьте целыми. Подключитесь по SSH от root. Проверьте `mount` и `ls /mnt`. Замените имя накопителя в `U`. Команды рассчитаны на раздел `/fs/sda0`, исходно доступный только для чтения. Выполняйте по одной. При ошибке остановитесь и верните режим чтения командой `mount -ur /fs/sda0`, если открывали запись.

~~~sh
U=/mnt/umass00100t7/SpeedCam-0.6.2
P=/opt/hmi/ID5/data/ro/Plugins/SpeedCam
D=/opt/speedcam
B=/opt/speedcam-backup/upgrade-062
ls -la "$U" "$U/plugin" "$P" "$D"
ls -ld "$B"
~~~

В `P` должен быть плагин 0.6.1, в `D` — работающий демон и база 0.6.1 или более ранней версии. Резервный каталог `B` должен отсутствовать. Если `cameras.txt` на NBT новее комплектного, он останется на месте; проверка ниже проверит именно его. Если `D/cameras.txt` отсутствует, будет скопирована база из архива.

~~~sh
mount -uw /fs/sda0
mkdir -p /opt/speedcam-backup
mkdir "$B"
mkdir "$B/previous"
cp -p "$P/libSpeedCam.so" "$B/previous/libSpeedCam.so"
cp -p "$D/nbt-speedcamsd" "$B/previous/nbt-speedcamsd"
cp "$U/plugin/libSpeedCam.so" "$B/new.so"
chmod 755 "$B/new.so"
cp "$U/nbt-speedcamsd" "$B/new-daemon"
chmod 755 "$B/new-daemon"
if test ! -f "$D/cameras.txt"; then cp "$U/cameras.txt" "$D/cameras.txt"; chmod 644 "$D/cameras.txt"; fi
cksum "$B/new.so" "$B/new-daemon" "$D/cameras.txt"
"$B/new-daemon" --check "$D/cameras.txt"
echo $?
~~~

Требуется код 0. Сверьте контрольные суммы и размеры: `new.so` соответствует `libSpeedCam.so`, `new-daemon` — `nbt-speedcamsd`.

~~~text
2100246488 75567 libSpeedCam.so
2884586967 259276 nbt-speedcamsd
1889154949 557 SpeedCam.manifest
93808353 3231 SpeedCam.pba
2881386334 12964 SpeedCam.xml
1028408905 20748 SpeedCam_ALL_Images.zip
575885702 5578 SpeedCam_ALL_Texts.zip
1074319257 408372 cameras.txt
~~~

~~~sh
mv -f "$B/new.so" "$P/libSpeedCam.so"
mv -f "$B/new-daemon" "$D/nbt-speedcamsd"
chmod 755 "$D/nbt-speedcamsd"
sync
mount -ur /fs/sda0
mount
~~~

Перезапустите NBT штатным способом. После перезапуска проверьте запуск и загрузку базы.

~~~sh
ls -l /opt/speedcam/
pidin ar | grep nbt-speedcamsd
cat /dev/shmem/SpeedCam.log
~~~

Ожидаются `create version=0.6.2`, положительный `spawn`, `daemon started`, `MOST link=up` и `DB count=11757 error=0` для комплектной базы. При отсутствии демона в журнале указывается путь. Запись `SpeedCam.log` на USB сохранена. Проверку экранов выполняйте на стоянке.

## Откат

Снова задайте `P`, `D` и `B` из первого блока. Убедитесь в наличии `B/previous/libSpeedCam.so` и `B/previous/nbt-speedcamsd`. Откат возвращает плагин и демон 0.6.1; база, настройки и `display` остаются на месте.

~~~sh
mount -uw /fs/sda0
cp -p "$B/previous/libSpeedCam.so" "$P/libSpeedCam.so"
cp -p "$B/previous/nbt-speedcamsd" "$D/nbt-speedcamsd"
chmod 755 "$D/nbt-speedcamsd"
sync
mount -ur /fs/sda0
mount
~~~

Перезапустите NBT. Проверьте `cat /dev/shmem/SpeedCam.log` и `pidin ar | grep nbt-speedcamsd`.
