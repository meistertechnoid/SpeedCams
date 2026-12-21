#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Minimal RIFF/WAVE PCM parser for the isolated sound test. Host-testable.
namespace soundtest {

struct WavPcm {
    const uint8_t* pcm;
    size_t bytes;
    uint32_t rate;
    uint16_t channels;
    uint16_t bits;
};

inline uint16_t read16(const uint8_t* p) {
    return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}

inline uint32_t read32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

inline bool parseWav(const uint8_t* data, size_t size, WavPcm& out) {
    out.pcm = NULL;
    out.bytes = 0;
    out.rate = 0;
    out.channels = 0;
    out.bits = 0;
    if (!data || size < 44 || memcmp(data, "RIFF", 4) || memcmp(data + 8, "WAVE", 4)) return false;
    bool haveFmt = false;
    uint16_t format = 0, channels = 0, bits = 0;
    uint32_t rate = 0;
    size_t pos = 12;
    while (pos + 8 <= size) {
        const uint8_t* id = data + pos;
        const uint32_t len = read32(data + pos + 4);
        pos += 8;
        if (len > size - pos) return false;
        if (!memcmp(id, "fmt ", 4)) {
            if (len < 16) return false;
            format = read16(data + pos);
            channels = read16(data + pos + 2);
            rate = read32(data + pos + 4);
            bits = read16(data + pos + 14);
            haveFmt = true;
        } else if (!memcmp(id, "data", 4)) {
            if (!haveFmt || format != 1 || channels == 0 || rate == 0) return false;
            if (bits != 8 && bits != 16 && bits != 24 && bits != 32) return false;
            if (len == 0) return false;
            out.pcm = data + pos;
            out.bytes = len;
            out.rate = rate;
            out.channels = channels;
            out.bits = bits;
            return true;
        }
        const size_t next = pos + len + (len & 1u);
        if (next > size) return false;
        pos = next;
    }
    return false;
}

} // namespace soundtest
