#include "nav_fallback.hpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>
using namespace nbt::nav;

static void putBe32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

static uint32_t semi180(int32_t e7) {
    return (uint32_t)(int32_t)((double)e7 * (2147483648.0 / 1800000000.0));
}
static uint32_t milliArc(int32_t e7) {
    return (uint32_t)(2147483648.0 + (double)e7 * (3600000.0 / 10000000.0));
}

static void testDecode() {
    int32_t lat = 0, lon = 0;
    // 0x243: u16 | s32 lat | s32 lon | u8 | s16 (13 bytes)
    uint8_t p243[13] = {};
    putBe32(p243 + 2, semi180(557550000));
    putBe32(p243 + 6, semi180(376150000));
    assert(sourceFor(0x52, 0, 0x243) == SourcePos243);
    assert(decodeSource(SourcePos243, p243, sizeof(p243), lat, lon));
    assert(lat > 557549990 && lat < 557550010 && lon > 376149990 && lon < 376150010);
    assert(!decodeSource(SourcePos243, p243, 12, lat, lon));

    // 0x20B: selector=0 | u8 | u16 | s32 lat | s32 lon | u8 | s16 (15 bytes)
    uint8_t p20B[15] = {};
    putBe32(p20B + 4, semi180(557550000));
    putBe32(p20B + 8, semi180(376150000));
    assert(sourceFor(0xCD, 1, 0x20B) == SourcePos20B);
    assert(sourceFor(0xCD, 3, 0x20B) == SourcePos20B);
    assert(decodeSource(SourcePos20B, p20B, sizeof(p20B), lat, lon));
    assert(lat > 557549990 && lat < 557550010 && lon > 376149990 && lon < 376150010);
    assert(!decodeSource(SourcePos20B, p20B, 14, lat, lon));
    p20B[0] = 1;
    assert(!decodeSource(SourcePos20B, p20B, sizeof(p20B), lat, lon));

    // 0x202: u32 lon | u32 lat in milliarcseconds offset by 2^31 (8 bytes)
    uint8_t p202[8] = {};
    putBe32(p202, milliArc(376150000));
    putBe32(p202 + 4, milliArc(557550000));
    assert(sourceFor(0x52, 0, 0x202) == SourcePos202);
    assert(sourceFor(0xCD, 3, 0x202) == SourcePos202);
    assert(decodeSource(SourcePos202, p202, sizeof(p202), lat, lon));
    assert(lat > 557549000 && lat < 557551000 && lon > 376149000 && lon < 376151000);
    assert(!decodeSource(SourcePos202, p202, 7, lat, lon));
    putBe32(p202 + 4, 0xFFFFFFFFu);
    assert(!decodeSource(SourcePos202, p202, sizeof(p202), lat, lon));

    // Zero coordinates and sentinels are rejected.
    uint8_t zero243[13] = {};
    assert(!decodeSource(SourcePos243, zero243, sizeof(zero243), lat, lon));
    memset(p243, 0xFF, sizeof(p243));
    assert(!decodeSource(SourcePos243, p243, sizeof(p243), lat, lon));
    memset(p20B, 0xFF, sizeof(p20B));
    assert(!decodeSource(SourcePos20B, p20B, sizeof(p20B), lat, lon));
    // Out-of-range latitude.
    uint8_t badLat[13] = {};
    putBe32(badLat + 2, 0x7FFFFFFFu);
    putBe32(badLat + 6, semi180(376150000));
    assert(!decodeSource(SourcePos243, badLat, sizeof(badLat), lat, lon));
}

static void testGate() {
    const int32_t lat0 = 557550000, lon0 = 376150000;
    const int32_t lat1 = 557577000; // ~300 m north (above the jump/conflict limits)
    const int32_t lat2 = 557560900; // ~120 m north
    const int32_t latFar = 557800000; // ~2.8 km north
    FallbackGate g;
    FallbackGate::Decision d;

    // Primary fresh: no secondary use.
    g.notePrimary(1000, lat0, lon0);
    g.feed(SourcePos202, lat0, lon0, 1000);
    d = g.evaluate(1500);
    assert(!d.use && d.reject == RejectPrimary);

    // Source must be fresh and stable; copies do not increase the streak.
    g.feed(SourcePos202, lat0, lon0, 1200);
    g.feed(SourcePos202, lat0, lon0, 1202); // copy within copy window
    g.feed(SourcePos202, lat0, lon0, 2200);
    d = g.evaluate(4600); // primary expired; elapsed since first valid 3600 ms, streak 3
    assert(d.use && d.source == SourcePos202 && d.newSample && d.reject == RejectNone);
    assert(d.lat_e7 == lat0 && d.lon_e7 == lon0);
    d = g.evaluate(4700);
    assert(d.use && !d.newSample);

    // Primary returns: secondary stops immediately.
    g.notePrimary(4800, lat0, lon0);
    d = g.evaluate(5000);
    assert(!d.use && d.reject == RejectPrimary);

    // A jump resets the stability window, then the source becomes usable again.
    FallbackGate jump;
    jump.notePrimary(1000, lat0, lon0);
    for (uint32_t t = 1200; t <= 3200; t += 1000)
        jump.feed(SourcePos202, lat0, lon0, t);
    jump.feed(SourcePos202, lat1, lon0, 3600);
    d = jump.evaluate(4600);
    assert(!d.use && d.reject == RejectWarmup);
    jump.feed(SourcePos202, lat1, lon0, 4600);
    jump.feed(SourcePos202, lat1, lon0, 5600);
    d = jump.evaluate(6200);
    assert(d.use && d.source == SourcePos202);
    assert(d.lat_e7 == lat1);

    // Conflict between two fresh stable sources rejects the fallback.
    FallbackGate conflict;
    conflict.notePrimary(1000, lat0, lon0);
    for (uint32_t t = 1200; t <= 4200; t += 1000) {
        conflict.feed(SourcePos202, lat0, lon0, t);
        conflict.feed(SourcePos20B, lat1, lon0, t);
    }
    d = conflict.evaluate(4600);
    assert(!d.use && d.reject == RejectConflict);

    // Agreement picks the preferred source (202 over 20B/243).
    FallbackGate agree;
    agree.notePrimary(1000, lat0, lon0);
    for (uint32_t t = 1200; t <= 4200; t += 1000) {
        agree.feed(SourcePos243, lat2, lon0, t);
        agree.feed(SourcePos20B, lat2, lon0, t);
        agree.feed(SourcePos202, lat0, lon0, t);
    }
    d = agree.evaluate(4600);
    assert(d.use && d.source == SourcePos202);

    // One outlier does not veto the agreeing pair; 20B is preferred over 243.
    FallbackGate cluster;
    cluster.notePrimary(1000, lat0, lon0);
    for (uint32_t t = 1200; t <= 4200; t += 1000) {
        cluster.feed(SourcePos243, lat0, lon0, t);
        cluster.feed(SourcePos20B, lat0, lon0, t);
        cluster.feed(SourcePos202, lat1, lon0, t);
    }
    d = cluster.evaluate(4600);
    assert(d.use && d.source == SourcePos20B && d.reject == RejectNone);
    assert(d.candidates == 7 && d.conflict_pairs == 6);

    // Three mutually conflicting sources are still rejected.
    FallbackGate split;
    split.notePrimary(1000, lat0, lon0);
    for (uint32_t t = 1200; t <= 4200; t += 1000) {
        split.feed(SourcePos243, lat0, lon0, t);
        split.feed(SourcePos20B, lat1, lon0, t);
        split.feed(SourcePos202, latFar, lon0, t);
    }
    d = split.evaluate(4600);
    assert(!d.use && d.reject == RejectConflict);
    assert(d.candidates == 7 && d.conflict_pairs == 7);

    // While moving, a frozen source is excluded instead of blocking the live one.
    FallbackGate frozen;
    frozen.notePrimary(1000, lat0, lon0);
    for (uint32_t t = 1200; t <= 9000; t += 1000) {
        frozen.feed(SourcePos202, lat0, lon0, t);
        const int32_t step = lat0 + (int32_t)((t - 1000) / 1000) * 3370;
        frozen.feed(SourcePos20B, step, lon0, t);
    }
    d = frozen.evaluate(9000, false);
    assert(!d.use && d.reject == RejectConflict);
    d = frozen.evaluate(9000, true);
    assert(d.use && d.source == SourcePos20B && d.reject == RejectNone);
    assert(d.candidates == 2 && d.conflict_pairs == 0);

    // Continuity from the last primary position rejects an impossible jump.
    FallbackGate farGate;
    farGate.notePrimary(1000, lat0, lon0);
    for (uint32_t t = 1200; t <= 4200; t += 1000)
        farGate.feed(SourcePos202, latFar, lon0, t);
    d = farGate.evaluate(4600);
    assert(!d.use && d.reject == RejectContinuity);

    // Cold start (no primary ever) needs the longer stability window.
    FallbackGate cold;
    for (uint32_t t = 1000; t <= 3500; t += 500)
        cold.feed(SourcePos243, lat0, lon0, t);
    d = cold.evaluate(3600);
    assert(!d.use && d.reject == RejectWarmup);
    for (uint32_t t = 4000; t <= 6500; t += 500)
        cold.feed(SourcePos243, lat0, lon0, t);
    d = cold.evaluate(6600);
    assert(d.use && d.source == SourcePos243);

    // No source at all.
    FallbackGate none;
    none.notePrimary(1000, lat0, lon0);
    d = none.evaluate(5000);
    assert(!d.use && d.reject == RejectNoSource);
}

int main() {
    testDecode();
    testGate();
    puts("test_nav_fallback OK");
    return 0;
}
