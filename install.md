# Установка SpeedCam с USB-флешки

Установку и обновление выполняйте на стоянке при стабильном питании, по SSH под `root`. Не прерывайте запись. Штатные файлы NBT, HMI и `nbt-aad` не изменяются.

Распакуйте архив `SpeedCam-0.7.15-USB.zip` на флешку. Внутренние ZIP-файлы ресурсов не распаковывайте. Имя флешки можно узнать командой:

```sh
ls /mnt
```

Замените `umass00100t7` в командах ниже на фактическое имя флешки.

## Автоматический способ

Подходит для обновления уже установленной SpeedCam. Скрипт проверит файлы, создаст резервную копию, заменит только файлы SpeedCam и вернёт раздел в режим чтения.

```sh
U=/mnt/umass00100t7/SpeedCam-0.7.15
sh "$U/speedcam-install.sh" check
sh "$U/speedcam-install.sh" install
```

Откат:

```sh
sh "$U/speedcam-install.sh" rollback
```

## Ручной способ

Если каталогов ещё нет, они будут созданы. Если раздел `/fs/sda0` смонтирован только для чтения, перед копированием выполните `mount -uw /fs/sda0`.

```sh
mkdir -p /opt/hmi/ID5/data/ro/Plugins/SpeedCam /opt/speedcam

cd /opt/hmi/ID5/data/ro/Plugins/SpeedCam
cp /mnt/umass00100t7/SpeedCam-0.7.15/plugin/* ./

cd /opt/speedcam
cp /mnt/umass00100t7/SpeedCam-0.7.15/nbt-speedcamsd ./
cp /mnt/umass00100t7/SpeedCam-0.7.15/cameras.txt ./
cp /mnt/umass00100t7/SpeedCam-0.7.15/bell.wav ./

chmod 755 /opt/hmi/ID5/data/ro/Plugins/SpeedCam/libSpeedCam.so
chmod 755 /opt/speedcam/nbt-speedcamsd
```

Если открывали запись на `/fs/sda0`:

```sh
sync
mount -ur /fs/sda0
```

## После установки

Перезапустите NBT штатным способом и проверьте:

```sh
pidin ar | grep nbt-speedcamsd
cat /dev/shmem/SpeedCam.log
```

Ожидаются строки `daemon 0.7.15`, `create version=0.7.15`, `DB count=208190 error=0`.

---

## English

### SpeedCam Installation from a USB Flash Drive

Install and update SpeedCam while parked with stable power, over SSH as `root`. Do not interrupt writes. Stock NBT, HMI, and `nbt-aad` files are not modified.

Extract `SpeedCam-0.7.15-USB.zip` to a USB flash drive. Do not extract the inner resource ZIP files. Find the flash drive name with:

```sh
ls /mnt
```

Replace `umass00100t7` in the commands below with the actual flash drive name.

### Automatic method

Suitable for updating an existing SpeedCam installation. The script validates the files, creates a backup, replaces only SpeedCam files, and returns the partition to read-only mode.

```sh
U=/mnt/umass00100t7/SpeedCam-0.7.15
sh "$U/speedcam-install.sh" check
sh "$U/speedcam-install.sh" install
```

Rollback:

```sh
sh "$U/speedcam-install.sh" rollback
```

### Manual method

Missing directories are created automatically. If `/fs/sda0` is mounted read-only, run `mount -uw /fs/sda0` before copying.

```sh
mkdir -p /opt/hmi/ID5/data/ro/Plugins/SpeedCam /opt/speedcam

cd /opt/hmi/ID5/data/ro/Plugins/SpeedCam
cp /mnt/umass00100t7/SpeedCam-0.7.15/plugin/* ./

cd /opt/speedcam
cp /mnt/umass00100t7/SpeedCam-0.7.15/nbt-speedcamsd ./
cp /mnt/umass00100t7/SpeedCam-0.7.15/cameras.txt ./
cp /mnt/umass00100t7/SpeedCam-0.7.15/bell.wav ./

chmod 755 /opt/hmi/ID5/data/ro/Plugins/SpeedCam/libSpeedCam.so
chmod 755 /opt/speedcam/nbt-speedcamsd
```

If you remounted `/fs/sda0` read-write:

```sh
sync
mount -ur /fs/sda0
```

### After installation

Restart the NBT normally and check:

```sh
pidin ar | grep nbt-speedcamsd
cat /dev/shmem/SpeedCam.log
```

Expected lines: `daemon 0.7.15`, `create version=0.7.15`, `DB count=208190 error=0`.
