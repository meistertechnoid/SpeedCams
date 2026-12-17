// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Pure parsers for LayerManagerControl text output (host-tested in tests/test_lm_geometry.cpp).
#pragma once
#include <stdio.h>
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
        int base = 10;
        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) base = 16;
        long v = strtol(p, &end, base);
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

struct LmOrderPlan {
    int base[2], baseCount;
    int own[3], ownCount;
    int surfaces[2], surfaceCount;
    LmOrderPlan() : baseCount(0), ownCount(0), surfaceCount(0) {
        base[0] = base[1] = 0;
        own[0] = own[1] = own[2] = 0;
        surfaces[0] = surfaces[1] = 0;
    }
};

inline bool lmOrderSame(const int* a, int an, const int* b, int bn) {
    if (!a || !b || an != bn) return false;
    for (int i = 0; i < an; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

// Accepts only the known stable orders:
//   256, 1280, 1282, 1281+1280, 1281+1282.
// own=false parses the order before SpeedCam inserts 1380; own=true parses the order with 1380.
inline bool lmPlanOrder(const int* ids, int n, bool own, LmOrderPlan& out) {
    out = LmOrderPlan();
    if (!ids || n < 1 || n > 3) return false;
    if (!own) {
        if (n == 1 && (ids[0] == 256 || ids[0] == 1280 || ids[0] == 1282)) {
            out.baseCount = 1;
            out.base[0] = ids[0];
            out.ownCount = 2;
            out.own[0] = 1380;
            out.own[1] = ids[0];
            out.surfaceCount = 1;
            out.surfaces[0] = ids[0];
            return true;
        }
        if (n == 2 && ids[0] == 1281 && (ids[1] == 1280 || ids[1] == 1282)) {
            out.baseCount = 2;
            out.base[0] = 1281;
            out.base[1] = ids[1];
            out.ownCount = 3;
            out.own[0] = 1281;
            out.own[1] = 1380;
            out.own[2] = ids[1];
            out.surfaceCount = 2;
            out.surfaces[0] = 1281;
            out.surfaces[1] = ids[1];
            return true;
        }
        return false;
    }
    if (n == 2 && ids[0] == 1380 && (ids[1] == 256 || ids[1] == 1280 || ids[1] == 1282)) {
        out.baseCount = 1;
        out.base[0] = ids[1];
        out.ownCount = 2;
        out.own[0] = 1380;
        out.own[1] = ids[1];
        out.surfaceCount = 1;
        out.surfaces[0] = ids[1];
        return true;
    }
    if (n == 3 && ids[0] == 1281 && ids[1] == 1380 && (ids[2] == 1280 || ids[2] == 1282)) {
        out.baseCount = 2;
        out.base[0] = 1281;
        out.base[1] = ids[2];
        out.ownCount = 3;
        out.own[0] = 1281;
        out.own[1] = 1380;
        out.own[2] = ids[2];
        out.surfaceCount = 2;
        out.surfaces[0] = 1281;
        out.surfaces[1] = ids[2];
        return true;
    }
    return false;
}

inline bool lmFormatOrder(const int* ids, int n, char* out, size_t size) {
    if (!ids || n <= 0 || !out || size < 4) return false;
    out[0] = 0;
    size_t used = 0;
    for (int i = 0; i < n; ++i) {
        char token[24];
        int len = snprintf(token, sizeof(token), "%s0x%x", i ? "," : "", (unsigned)ids[i]);
        if (len <= 0 || used + (size_t)len >= size) {
            out[0] = 0;
            return false;
        }
        memcpy(out + used, token, (size_t)len);
        used += (size_t)len;
        out[used] = 0;
    }
    return true;
}

} // namespace display
