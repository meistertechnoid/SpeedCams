# SpeedCam 0.5.0-r4 · USB, ручное обновление с 0.4.0 и откат

Работайте на стоящем автомобиле со стабильным питанием и независимым SSH root. Распакуйте архив в корень флешки. Два ZIP ресурсов оставьте целыми. Служба и база хранятся отдельно от шести файлов плагина. Установка проверена на тестовой файловой системе. На NBTEvo_Y23236I проверьте доступность /var/opt для записи и исполнения, сохранность после сна и наличие места. Не меняйте настройки монтирования /var ради запуска демона.

## 1. Проверка

Выполняйте блоки по порядку, команды по одной. При ошибке остановитесь. После открытия раздела для записи обязательно верните режим чтения. Сначала выполните ls /mnt и mount. Замените имя USB. Инструкция рассчитана на /fs/sda0 с исходным режимом только для чтения.

~~~sh
U=/mnt/umass01200t7
P=/opt/hmi/ID5/data/ro/Plugins/SpeedCam
D=/var/opt/SpeedCam
B=/opt/speedcam-backup/upgrade-050
ls -la "$U"
ls -la "$P"
df -k /var/opt /opt
~~~

В P ожидается комплект 0.4.0 из семи файлов. Резервный каталог B должен отсутствовать. В D допустимы прежние настройки options. Если D уже содержит nbt-speedcamsd, cameras.txt, их временные файлы или каталог rollback-050, остановитесь и сохраните их отдельно. Не продолжайте при наличии символических ссылок вместо каталогов.

## 2. Подготовка службы и данных

~~~sh
mkdir -p "$D"
cp "$U/nbt-speedcamsd" "$D/nbt-speedcamsd.new"
cp "$U/database/cameras.txt" "$D/cameras.txt.new"
chmod 755 "$D/nbt-speedcamsd.new"
chmod 644 "$D/cameras.txt.new"
cd "$D"
cksum nbt-speedcamsd.new cameras.txt.new
./nbt-speedcamsd.new --check cameras.txt.new
echo $?
~~~

Требуется код 0 и loaded=11757. Сравните размеры и cksum с таблицей ниже. При ошибке не переходите к замене плагина. Штатный запуск службы выполняет сам плагин.

## 3. Подготовка плагина

~~~sh
mount -uw /fs/sda0
mkdir -p /opt/speedcam-backup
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
cksum libSpeedCam.so SpeedCam.xml SpeedCam.manifest SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip SpeedCam.pba
~~~

Сверьте значения для всех восьми файлов.

~~~text
3628839388 47659 libSpeedCam.so
3435553464 5971 SpeedCam.xml
1889154949 557 SpeedCam.manifest
3535193046 1006 SpeedCam_ALL_Images.zip
187583231 2923 SpeedCam_ALL_Texts.zip
93808353 3231 SpeedCam.pba
164899506 79368 nbt-speedcamsd
1074319257 408372 cameras.txt
~~~

## 4. Активация

~~~sh
cd /
mv "$D/cameras.txt.new" "$D/cameras.txt"
mv "$D/nbt-speedcamsd.new" "$D/nbt-speedcamsd"
mv "$P" "$B/previous"
test ! -e "$P" && mv "$B/new" "$P"
ls -la "$P"
ls -la "$D"
~~~

Если перенос нового каталога не удался и P отсутствует, верните старый командой mv "$B/previous" "$P" до перезапуска.

~~~sh
sync
mount -ur /fs/sda0
mount
~~~

Убедитесь, что раздел снова доступен только для чтения. Перезапустите NBT штатным способом. Для проверки выполните pidin ar | grep nbt-speedcamsd и cat /dev/shmem/SpeedCam.log. Ищите MOST link=up, DB count=11757 error=0 и под открытым небом GPS fix=1. Проверьте раздел «База камер», плитку, сохранность настроек, сон и совместную работу с Android Auto. Проверку в движении поручите пассажиру. Сохраните журнал до перезапуска при сбое.

## 5. Откат к 0.4.0

В новой SSH-сессии снова задайте P, D, B из раздела 1. Сначала выполните ls -la "$B/previous" и проверьте все семь файлов, включая прежний демон. Каталоги failed и rollback-050 должны отсутствовать.

~~~sh
cd /
mount -uw /fs/sda0
mkdir "$D/rollback-050"
mv "$P" "$B/failed"
test ! -e "$P" && mv "$B/previous" "$P"
mv "$D/nbt-speedcamsd" "$D/rollback-050/"
mv "$D/cameras.txt" "$D/rollback-050/"
sync
mount -ur /fs/sda0
mount
~~~

Проверьте режим чтения и перезапустите NBT. Настройки options сохраняются. Резервную копию 0.5.0-r4 можно оставить.

## 6. Обновление только базы в 0.5.0-r4

Задайте U и D из раздела 1. Подготовьте OpenSpeedcam в database/cameras.txt на USB. Не перезаписывайте имеющуюся .bak или .new. При повторном обновлении выберите новое имя резервной копии. Проверяйте число точек и дату. При любой ошибке проверки остановитесь.

~~~sh
cd "$D"
cp "$U/database/cameras.txt" cameras.txt.new
chmod 644 cameras.txt.new
./nbt-speedcamsd --check cameras.txt.new
echo $?
~~~

Только при коде 0 и ожидаемом количестве записей выполните следующие команды.

~~~sh
cp cameras.txt cameras.txt.bak
mv -f cameras.txt.new cameras.txt
sync
~~~

Через 5–10 с проверьте журнал и меню базы. Для возврата при наличии исправной копии выполните следующие команды.

~~~sh
cd "$D"
./nbt-speedcamsd --check cameras.txt.bak
cp cameras.txt.bak cameras.txt.restore
mv -f cameras.txt.restore cameras.txt
sync
~~~

База РФ от 09.12.2026 получена переводом данных ExtendedHUD из OpenStreetMap в формат OpenSpeedcam. Это стационарные точки, покрытие и направления неполные. Для неизвестного лимита превышение не вычисляется. Участки типа 4 обрабатываются как одиночные точки. Звук и приборка пока не задействованы.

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
