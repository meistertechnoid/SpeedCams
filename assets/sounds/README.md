# SpeedCam test sound

`bell.wav` is a short bell/ding test signal derived from:

- Repository: https://github.com/wyzowl/sfx-kit (commit from `main` archive downloaded 2026-12-18)
- Source file: `sounds/tones/tone-ding-high.wav`
- License: CC0 1.0 Universal (public domain dedication), see `CC0-1.0.txt` and https://creativecommons.org/publicdomain/zero/1.0/
- Changes for SpeedCam: normalized peak level, resampled from 48 kHz 24-bit mono to 44.1 kHz 16-bit mono PCM, 5 ms fade-in and 30 ms fade-out.

The file is installed next to the daemon and database as `/opt/speedcam/bell.wav` and is read by the isolated WAV playback test (WAV sound on the Tests page). No stock NBT files are used or changed.
