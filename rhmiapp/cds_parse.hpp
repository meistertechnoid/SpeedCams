// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Minimal readers for CDS property texts (JSON-like, UTF-8/UTF-16), adapted from nbt-aad's cds_parse.hpp.
#ifndef SPEEDCAM_CDS_PARSE_HPP
#define SPEEDCAM_CDS_PARSE_HPP

#include <stdlib.h>
#include <string.h>
#include <string>

namespace cds {

static const size_t kMaxChars = 192;

inline const char* valueAt(const char* text, const char* key) {
    if (!text || !key) return 0;
    char pat[48];
    const size_t kl = strlen(key);
    if (kl + 3 > sizeof(pat)) return 0;
    pat[0] = '"';
    memcpy(pat + 1, key, kl);
    pat[kl + 1] = '"';
    pat[kl + 2] = 0;
    for (const char* p = strstr(text, pat); p; p = strstr(p + 1, pat)) {
        const char* v = p + kl + 2;
        while (*v == ' ') ++v;
        if (*v != ':') continue;
        for (++v; *v == ' '; ++v) {}
        return v;
    }
    return 0;
}

inline int intField(const char* text, const char* key, int def) {
    const char* p = valueAt(text, key);
    if (!p || !(*p == '-' || (*p >= '0' && *p <= '9'))) return def;
    return atoi(p);
}

inline std::string strField(const char* text, const char* key) {
    std::string out;
    const char* p = valueAt(text, key);
    if (!p || *p != '"') return out;
    for (++p; *p && *p != '"' && out.size() < kMaxChars; ++p) {
        if (*p == '\\' && p[1]) ++p;
        out += *p;
    }
    return out;
}

// UTF-16 (BMP) to UTF-8; control characters become spaces, surrogate units '?'.
inline std::string utf8(const unsigned short* text, size_t maxChars = 0) {
    std::string out;
    if (!text) return out;
    const size_t cap = maxChars ? maxChars : kMaxChars;
    for (size_t i = 0; i < cap && text[i]; ++i) {
        unsigned c = text[i];
        if (c < 0x20) out += ' ';
        else if (c >= 0xD800 && c <= 0xDFFF) out += '?';
        else if (c < 0x80) out += (char)c;
        else if (c < 0x800) {
            out += (char)(0xC0 | (c >> 6));
            out += (char)(0x80 | (c & 0x3F));
        } else {
            out += (char)(0xE0 | (c >> 12));
            out += (char)(0x80 | ((c >> 6) & 0x3F));
            out += (char)(0x80 | (c & 0x3F));
        }
    }
    return out;
}

inline bool callActive(const char* text) { return intField(text, "state", 0) != 0; }

} // namespace cds

#endif
