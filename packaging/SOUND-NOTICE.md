# Звук SpeedCam

`bell.wav` — короткий тестовый сигнал, производный от файла `sounds/tones/tone-ding-high.wav` из https://github.com/wyzowl/sfx-kit. Лицензия CC0 1.0 Universal (public domain dedication); полный текст в `CC0-1.0.txt` и https://creativecommons.org/publicdomain/zero/1.0/.

Изменения для SpeedCam: нормализована пиковая громкость, выполнено преобразование из 48 кГц 24 бит моно в 44,1 кГц 16 бит моно PCM, добавлены плавные фронты 5 мс и 30 мс. Файл устанавливается рядом с демоном и базой как `/opt/speedcam/bell.wav` и используется только SpeedCam; штатные звуки NBT не изменяются.
