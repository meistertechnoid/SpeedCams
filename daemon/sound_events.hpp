// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Pure sound event helpers shared by the daemon and host tests.
#pragma once
#include <stdint.h>
#include <vector>

namespace soundtest {

// Preference values for prefs::get(6) keep the existing menu order: 50 / 75 / 100 / 25 %.
inline unsigned volumePercent(unsigned preference) {
    static const unsigned values[4] = {50, 75, 100, 25};
    return values[preference < 4 ? preference : 0];
}

// Scales signed 16-bit little-endian mono PCM in place. Percent 100 leaves samples unchanged.
inline bool scalePcm16(std::vector<uint8_t>& pcm, unsigned percent) {
    if (pcm.size() & 1u) return false;
    if (percent > 100) percent = 100;
    for (size_t i = 0; i + 1 < pcm.size(); i += 2) {
        const int16_t sample = int16_t(uint16_t(pcm[i]) | (uint16_t(pcm[i + 1]) << 8));
        const int scaled = int(sample) * int(percent) / 100;
        const uint16_t out = uint16_t(int16_t(scaled));
        pcm[i] = uint8_t(out & 0xffu);
        pcm[i + 1] = uint8_t((out >> 8) & 0xffu);
    }
    return true;
}

// One notification on entering a shown over-speed warning and a bounded repeat while it stays shown.
struct OverspeedGate {
    bool latched;
    unsigned lastMs;
    unsigned repeatMs;
    explicit OverspeedGate(unsigned repeat = 15000u) : latched(false), lastMs(0), repeatMs(repeat) {}
    void reset() { latched = false; lastMs = 0; }
    bool due(bool enabled, bool shownOverspeed, unsigned now) {
        if (!enabled || !shownOverspeed) {
            latched = false;
            return false;
        }
        if (!latched || now - lastMs >= repeatMs) {
            latched = true;
            lastMs = now;
            return true;
        }
        return false;
    }
};

} // namespace soundtest
