#include <cassert>
#include <cstdio>
#include <vector>
#include "sound_wav.hpp"
#include "sound_events.hpp"

int main() {
    // Volume presets keep the existing preferences order 50 / 75 / 100 / 25 %.
    assert(soundtest::volumePercent(0) == 50);
    assert(soundtest::volumePercent(1) == 75);
    assert(soundtest::volumePercent(2) == 100);
    assert(soundtest::volumePercent(3) == 25);
    assert(soundtest::volumePercent(9) == 50);
    // Signed 16-bit attenuation scales both polarities without clipping.
    std::vector<uint8_t> pcm = {0x00, 0x40, 0x00, 0xc0, 0xff, 0x7f}; // 16384, -16384, 32767
    std::vector<uint8_t> half = pcm;
    assert(soundtest::scalePcm16(half, 50));
    assert((short)(half[0] | (half[1] << 8)) == 8192);
    assert((short)(half[2] | (half[3] << 8)) == -8192);
    assert((short)(half[4] | (half[5] << 8)) == 16383);
    std::vector<uint8_t> full = pcm;
    assert(soundtest::scalePcm16(full, 100) && full == pcm);
    std::vector<uint8_t> quarter = pcm;
    assert(soundtest::scalePcm16(quarter, 25));
    assert((short)(quarter[0] | (quarter[1] << 8)) == 4096);
    // Over-speed notification: one shot on the rising edge, repeat after the interval,
    // reset when the condition disappears, and silent while sound is disabled.
    soundtest::OverspeedGate gate(15000);
    assert(!gate.due(false, true, 100));
    assert(gate.due(true, true, 200));
    assert(!gate.due(true, true, 4000));
    assert(!gate.due(true, true, 15199));
    assert(gate.due(true, true, 15200));
    assert(!gate.due(true, false, 16000));
    assert(gate.due(true, true, 16100));
    // Unsigned clock wrap does not fire early.
    soundtest::OverspeedGate wrap(15000);
    assert(wrap.due(true, true, 0xfffffff0u));
    assert(!wrap.due(true, true, 1000u));
    // The daemon copies this file to /opt/speedcam/bell.wav next to the daemon/database.
    FILE* f = fopen("assets/sounds/bell.wav", "rb");
    assert(f != NULL);
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    assert(len > 60000 && len < 80000);
    std::vector<unsigned char> file((size_t)len);
    assert(fread(&file[0], 1, file.size(), f) == file.size());
    fclose(f);

    soundtest::WavPcm wav;
    assert(soundtest::parseWav(&file[0], file.size(), wav));
    assert(wav.rate == 44100 && wav.channels == 1 && wav.bits == 16);
    assert(wav.bytes > 60000 && wav.bytes < 80000);
    int peak = 0;
    for (size_t i = 0; i + 1 < wav.bytes; i += 2) {
        int v = (int)(short)(wav.pcm[i] | (wav.pcm[i + 1] << 8));
        if (v < 0) v = -v;
        if (v > peak) peak = v;
    }
    assert(peak > 15000 && peak < 30000);

    file[0] = 'X';
    assert(!soundtest::parseWav(&file[0], file.size(), wav));
    assert(!soundtest::parseWav(&file[0], 20, wav));
    fputs("test_sound_wav OK\n", stdout);
    return 0;
}
