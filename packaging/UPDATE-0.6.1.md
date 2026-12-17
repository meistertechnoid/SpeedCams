# SpeedCam 0.6.1 · переход с 0.6.0 и откат

Демон и база находятся в /opt/speedcam/ строго в нижнем регистре. Прежний каталог /opt/SpeedCam/ оставляем без изменений. Настройки остаются в /var/opt/SpeedCam/. Штатные файлы не заменяются. Изменение путей не подтверждает работу GPS, приборки или оверлея на автомобиле.

## Обновление по SSH с USB

На стоянке при стабильном питании распакуйте ZIP в корень флешки. Внутренние архивы ресурсов оставьте целыми. Подключитесь по SSH от root. Проверьте mount и ls /mnt. Замените имя накопителя в U. Команды рассчитаны на раздел /fs/sda0, исходно доступный только для чтения. Выполняйте по одной. При ошибке остановитесь и верните режим чтения командой mount -ur /fs/sda0, если открывали запись.

~~~sh
U=/mnt/umass00100t7/SpeedCam-0.6.1
P=/opt/hmi/ID5/data/ro/Plugins/SpeedCam
D=/opt/speedcam
B=/opt/speedcam-backup/upgrade-061
ls -la "$U" "$U/plugin" "$P"
ls -ld /opt/SpeedCam "$D" "$B"
~~~

В P должен быть плагин 0.6.0. Для обновления требуются отсутствующие D и B. Если D уже существует, в том числе как ссылка или как тот же каталог, что /opt/SpeedCam, остановитесь, чтобы не перезаписать данные. База из архива совпадает с проверенной F:/SpeedCam/cameras.txt. Если на NBT есть более новая база, вместо копирования базы с USB скопируйте её из старого каталога и проверьте отдельно.

~~~sh
mount -uw /fs/sda0
mkdir -p /opt/speedcam-backup
mkdir "$B"
mkdir "$D"
cp "$U/nbt-speedcamsd" "$D/"
cp "$U/cameras.txt" "$D/"
chmod 755 "$D" "$D/nbt-speedcamsd"
chmod 644 "$D/cameras.txt"
cp "$U/plugin/libSpeedCam.so" "$B/new.so"
chmod 755 "$B/new.so"
cksum "$D/nbt-speedcamsd" "$D/cameras.txt" "$B/new.so"
"$D/nbt-speedcamsd" --check "$D/cameras.txt"
echo $?
~~~

Требуется код 0. Сверьте контрольные суммы и размеры, new.so соответствует libSpeedCam.so.

~~~text
1402270988 70821 libSpeedCam.so
1747770811 254212 nbt-speedcamsd
1889154949 557 SpeedCam.manifest
93808353 3231 SpeedCam.pba
3248879115 11904 SpeedCam.xml
1188205938 1006 SpeedCam_ALL_Images.zip
945110293 5544 SpeedCam_ALL_Texts.zip
1074319257 408372 cameras.txt
~~~

~~~sh
cp -p "$P/libSpeedCam.so" "$B/previous.so"
mv -f "$B/new.so" "$P/libSpeedCam.so"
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

Ожидаются create version=0.6.1, положительный spawn, daemon started, MOST link=up и DB count=11757 error=0 для комплектной базы. При отсутствии демона в журнале теперь указывается путь. Запись SpeedCam.log на USB сохранена. Проверку экранов выполняйте на стоянке.

## Откат

Снова задайте P, D и B из первого блока. Убедитесь в наличии B/previous.so и отсутствии B/restore.so и B/disabled. Откат возвращает старую версию с прежним поиском демона в /var/opt/SpeedCam/.

~~~sh
mount -uw /fs/sda0
cp -p "$B/previous.so" "$B/restore.so"
mv -f "$B/restore.so" "$P/libSpeedCam.so"
mv "$D" "$B/disabled"
sync
mount -ur /fs/sda0
mount
~~~

Перезапустите NBT. Предыдущий каталог /opt/SpeedCam/ и настройки остаются на месте.
