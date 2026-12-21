#pragma once
#include <stddef.h>

// Full UTF-8 (1..4 bytes) to UTF-16 converter for RHMI model strings.
// Invalid sequences become U+FFFD; the result is always NUL-terminated and
// never writes more than cap-1 UTF-16 code units (including surrogates).
namespace utf8 {
inline size_t toUtf16(const char* input, unsigned short* out, size_t cap) {
    if (!out || cap == 0) return 0;
    out[0] = 0;
    if (!input) return 0;
    const unsigned char* p = reinterpret_cast<const unsigned char*>(input);
    size_t n = 0;
    while (*p && n + 1 < cap) {
        unsigned cp = 0xFFFD;
        size_t len = 1;
        const unsigned c = *p;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
            cp = ((c & 0x1F) << 6) | (p[1] & 0x3F);
            len = 2;
            if (cp < 0x80) cp = 0xFFFD;
        } else if ((c & 0xF0) == 0xE0 &&
                   (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
            cp = ((c & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
            len = 3;
            if (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
        } else if ((c & 0xF8) == 0xF0 &&
                   (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) {
            cp = ((c & 0x07) << 18) | ((p[1] & 0x3F) << 12) |
                 ((p[2] & 0x3F) << 6) | (p[3] & 0x3F);
            len = 4;
            if (cp < 0x10000 || cp > 0x10FFFF) cp = 0xFFFD;
        }
        p += len;
        if (cp >= 0x10000 && cp <= 0x10FFFF) {
            if (n + 2 >= cap) break;
            cp -= 0x10000;
            out[n++] = (unsigned short)(0xD800 + (cp >> 10));
            out[n++] = (unsigned short)(0xDC00 + (cp & 0x3FF));
        } else {
            out[n++] = (unsigned short)cp;
        }
    }
    out[n] = 0;
    return n;
}
} // namespace utf8
