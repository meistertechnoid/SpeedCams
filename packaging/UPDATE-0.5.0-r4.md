# Обновление SpeedCam 0.5.0, r2 или r3 до 0.5.0-r4

Выполняйте по SSH от root на стоянке при стабильном питании. При ошибке остановитесь. В /opt ожидается исходный режим чтения. Проверьте mount и имя накопителя в /mnt. Для перехода с 0.4.0 есть отдельная инструкция. При обновлении с 0.5.0 база остаётся на месте. Порог по умолчанию +20, прежние +10 и +20 сохраняются, +0 и +5 заменяются на +20. При изменении настроек запись переходит в формат SC2.

~~~sh
U=/mnt/umass01200t7
P=/opt/hmi/ID5/data/ro/Plugins/SpeedCam
D=/var/opt/SpeedCam
B=/opt/speedcam-backup/upgrade-050-r4
ls -la "$P"
ls -la "$D"
~~~

Убедитесь, что B, D/previous-r4 и D/nbt-speedcamsd.new отсутствуют. Проверьте наличие прежнего демона в D. Не продолжайте при наличии ссылок вместо каталогов. Замените U на путь к распакованному архиву.

~~~sh
mkdir "$D/previous-r4"
cp "$D/nbt-speedcamsd" "$D/previous-r4/"
if test -f "$D/options"; then cp "$D/options" "$D/previous-r4/"; fi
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

Сверьте суммы с таблицей в MANUAL-0.5.0-r4.md. При ошибке верните режим чтения командой mount -ur /fs/sda0.

~~~sh
cd /
mv "$P" "$B/previous"
test ! -e "$P" && mv "$B/new" "$P"
mv -f "$D/nbt-speedcamsd.new" "$D/nbt-speedcamsd"
sync
mount -ur /fs/sda0
~~~

Если перенос папки не удался и P отсутствует, верните её командой mv "$B/previous" "$P" до возврата в режим чтения. Проверьте mount и перезапустите NBT.

## Откат к предыдущей версии

Снова задайте P, D, B. Проверьте наличие резервных копий в B/previous и D/previous-r4 и отсутствие B/revision и D/options.r4.

~~~sh
mount -uw /fs/sda0
mv "$P" "$B/revision"
test ! -e "$P" && mv "$B/previous" "$P"
mv "$D/nbt-speedcamsd" "$D/previous-r4/revision"
mv "$D/previous-r4/nbt-speedcamsd" "$D/"
chmod 755 "$D/nbt-speedcamsd"
if test -f "$D/options"; then mv "$D/options" "$D/options.r4"; fi
if test -f "$D/previous-r4/options"; then cp "$D/previous-r4/options" "$D/"; fi
sync
mount -ur /fs/sda0
~~~

Проверьте mount и перезапустите NBT.

## Диагностика r4

Плагин и демон нужно обновить вместе. Изменился формат данных в памяти. В разделе GPS отображаются источник MOST, режим, спутники и HDOP. Курс с компаса при отсутствии направления движения используется только для отображения.

После установки и штатного перезапуска NBT оставьте одну доступную для записи флешку подключённой. В корне появится SpeedCam.log. Если накопитель подключён позже, плагин перенесёт доступную историю из /dev/shmem/SpeedCam.log (примерно 64 КиБ). Проверка USB выполняется каждые две секунды. При достижении 4 МиБ предыдущий журнал переименовывается в SpeedCam.old.log. После повторного подключения записи могут повторяться. На флешку попадают события работы приложения, ID камер, параметры GPS и время по монотонным часам без широты и долготы.

1. В меню «О приложении» проверьте 0.5.0-r4. В «Диагностике» появится USB или RAM и число принятых пригодных GPS-пакетов из общего числа.
2. Проверьте под открытым небом 1–2 минуты, сначала без активной проекции, затем с Android Auto. Сохраните журнал перед перезапуском. Если файла на флешке нет, проверьте cat /dev/shmem/SpeedCam.log по SSH.
3. Для разбора нужны SpeedCam.log и, если есть, SpeedCam.old.log вместе с nbt-aad.log той же поездки.

| Запись | Что проверить |
|---|---|
| create version=0.5.0-r4 | Запущена новая версия плагина |
| daemon stat err, mode, exec, spawn | Путь, права и запуск. При spawn=-1 смотрите err |
| daemon 0.5.0-r4, daemon started | Вход в main и регистрация экземпляра |
| DsiClient, MOST registered, MOST link | Библиотека, клиент и состояние MOST |
| GPS rx=0 | В обработчик не пришли сообщения GPS |
| rx, C00, 203 | Счётчики сообщений позиции 440, состояния приёмника и компаса до фильтрации копий |
| mode=3D | Позиция принята при receiver=1 и возрасте статуса до 5 с, в том числе при fixCode=3 |
| mode=fallback | Нет свежего подтверждения 3D, позиция принята по fixCode=4 и сырому HDOP от 1 до 25 |
| mode=none | Пригодных координат ещё нет или они старше 3,5 с |
| receiver, sats, compass | Состояние, спутники и компас. Значение -1 означает отсутствие свежих данных |
| badData, fixCode, hdop | Число ошибок разбора позиции, код и сырой HDOP последнего пакета (в десятых) |
| accepted, IPC, gps state=2 | Достоверные данные и получение их плагином |
| DB count, error | Число камер и ошибка загрузки |

USB-журнал работает независимо от запуска демона, пока загружен плагин. Реальную доступность USB и приём GPS подтвердить на машине.

Сохраняйте файл целиком. В этой диагностической сборке префикс SC030 у строк [DsiClient] и [MOST] задаётся общим заголовком библиотечных модулей. Сопоставляйте их по PID с записями SC050 демона. Версия указана в строках create version и daemon 0.5.0-r4.
