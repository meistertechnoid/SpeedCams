// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Pure parsers for LayerManagerControl text output (host-tested in tests/test_lm_geometry.cpp).
#pragma once
#include <stdlib.h>
#include <string.h>

namespace display {

struct LmRect {
    int x, y, w, h;
    bool valid;
    LmRect() : x(0), y(0), w(0), h(0), valid(false) {}
};

struct LmGeometry {
    LmRect src, dst;
    LmGeometry() {}
};

// Accepts both "region: x=0, y=0, w=1280, h=480" and "region 0 0 1280 480".
inline bool lmParseRegion(const char* p, const char* key, LmRect& out) {
    out = LmRect();
    if (!p || !key) return false;
    const char* k = strstr(p, key);
    if (!k) return false;
    k += strlen(key);
    if (*k == ':') ++k;
    if (*k == ' ' || *k == '\t') ++k;
    int values[4] = {0, 0, 0, 0};
    if (strchr(k, 'x') && strchr(k, 'y') && strchr(k, 'w') && strchr(k, 'h')) {
        const char* xmlabels[4] = {"x=", "y=", "w=", "h="};
        for (int i = 0; i < 4; ++i) {
            const char* q = strstr(k, xmlabels[i]);
            if (!q) return false;
            char* end = 0;
            long v = strtol(q + 2, &end, 10);
            if (end == q + 2 || v < -100000 || v > 100000) return false;
            values[i] = (int)v;
        }
    } else {
        for (int i = 0; i < 4; ++i) {
            while (*k == ' ' || *k == '\t' || *k == ',') ++k;
            if (!*k || *k == '\n' || *k == '\r') return false;
            char* end = 0;
            long v = strtol(k, &end, 10);
            if (end == k || v < -100000 || v > 100000) return false;
            values[i] = (int)v;
            k = end;
        }
    }
    if (values[2] <= 0 || values[3] <= 0) return false;
    out.x = values[0]; out.y = values[1]; out.w = values[2]; out.h = values[3]; out.valid = true;
    return true;
}

inline LmGeometry lmParseSurface(const char* out) {
    LmGeometry g;
    lmParseRegion(out, "source region", g.src);
    lmParseRegion(out, "destination region", g.dst);
    return g;
}

// Parses "surface render order: 1281(0x501), 1280(0x500)". Returns the count, or -1 if the
// marker is missing or any token is malformed.
inline int lmParseRenderOrder(const char* dump, int* ids, int max) {
    if (!dump || !ids || max <= 0) return -1;
    const char* p = strstr(dump, "surface render order:");
    if (!p) return -1;
    p += strlen("surface render order:");
    int n = 0;
    for (;;) {
        while (*p == ' ' || *p == '\t' || *p == ',') ++p;
        if (!*p || *p == '\n' || *p == '\r') break;
        if (n >= max) return -1;
        char* end = 0;
        long v = strtol(p, &end, 10);
        if (end == p || v < 0 || v > 0x7fffffffL) return -1;
        p = end;
        if (*p == '(') {
            const char* close = strchr(p, ')');
            if (!close) return -1;
            char* check = 0;
            const char* q = p + 1;
            if (q + 2 <= close && q[0] == '0' && (q[1] == 'x' || q[1] == 'X')) {
                strtol(q, &check, 16);
            } else {
                strtol(q, &check, 10);
            }
            if (check != close) return -1;
            p = close + 1;
        }
        ids[n++] = (int)v;
    }
    return n;
}

// True when text contains a standalone decimal or 0x-hex token equal to id.
inline bool lmHasSurfaceId(const char* text, int id) {
    if (!text || id < 0) return false;
    for (const char* p = text; *p;) {
        bool hex = p[0] == '0' && (p[1] == 'x' || p[1] == 'X');
        const char* start = hex ? p + 2 : p;
        if ((*start >= '0' && *start <= '9') || (hex && *start >= 'a' && *start <= 'f') ||
            (hex && *start >= 'A' && *start <= 'F')) {
            char* end = 0;
            long v = strtol(p, &end, hex ? 16 : 10);
            bool boundary = end == p || !((*end >= '0' && *end <= '9') || (*end >= 'a' && *end <= 'f') ||
                                          (*end >= 'A' && *end <= 'F') || *end == '.');
            if (v == id && boundary) return true;
            p = end;
            continue;
        }
        ++p;
    }
    return false;
}

inline long long lmNativeSurfaceId(const char* info) {
    if (!info) return -1;
    const char* k = strstr(info, "native surface:");
    if (!k) return -1;
    char* end = 0;
    long long v = strtoll(k + 15, &end, 10);
    return end == k + 15 ? -1 : v;
}

} // namespace display
