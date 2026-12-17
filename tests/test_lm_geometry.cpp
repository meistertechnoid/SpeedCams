// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: LayerManager text parsers (no I/O).
#include "lm_geometry.hpp"
#include <assert.h>
#include <stdio.h>
#include <string>

using namespace display;

int main() {
    const char* out =
        "surface 1280 (0x500)\n"
        "---------------------------------------\n"
        "- created by pid:       16838\n"
        "- original size:      x=1180, y=480\n"
        "- destination region: x=0, y=0, w=1180, h=480\n"
        "- source region:      x=0, y=0, w=1180, h=480\n"
        "- opacity:            1\n"
        "- visibility:         0\n";
    LmGeometry g = lmParseSurface(out);
    assert(g.src.valid && g.dst.valid);
    assert(g.src.w == 1180 && g.src.h == 480 && g.dst.x == 0 && g.dst.w == 1180);

    LmGeometry h = lmParseSurface("source region 0 0 1280 480\ndestination region 10 20 1440 540\n");
    assert(h.src.w == 1280 && h.src.h == 480 && h.dst.x == 10 && h.dst.y == 20 && h.dst.w == 1440 && h.dst.h == 540);

    LmGeometry e = lmParseSurface("Error: surface 1280 not found\n");
    assert(!e.src.valid && !e.dst.valid);
    assert(!lmParseSurface("source region: x=0, y=0\n").src.valid);
    assert(!lmParseSurface("source region 0 0 -1 480\n").src.valid);

    int ids[4] = {0, 0, 0, 0};
    assert(lmParseRenderOrder("surface render order: 256(0x100),\n", ids, 4) == 1 && ids[0] == 256);
    assert(lmParseRenderOrder("surface render order: 1281(0x501), 1280(0x500),\n", ids, 4) == 2 &&
           ids[0] == 1281 && ids[1] == 1280);
    assert(lmParseRenderOrder("surface render order: 1380(0x564), 1280(0x500), 100(0x64),\n", ids, 4) == 3 &&
           ids[0] == 1380 && ids[2] == 100);
    assert(lmParseRenderOrder("no marker", ids, 4) == -1);
    assert(lmParseRenderOrder("surface render order: 256(bad),\n", ids, 4) == -1);
    assert(lmParseRenderOrder("surface render order: 1,2,3,4,5\n", ids, 4) == -1);

    const char* surfaces = "256 1280 1380\n";
    assert(lmHasSurfaceId(surfaces, 256) && lmHasSurfaceId(surfaces, 1280) && lmHasSurfaceId(surfaces, 1380));
    assert(!lmHasSurfaceId("256 1256 0x564\n", 1240));
    assert(lmHasSurfaceId("256 0x564\n", 0x564));
    assert(!lmHasSurfaceId("surface 13801\n", 1380));

    assert(lmNativeSurfaceId("  native surface: 400\n") == 400);
    assert(lmNativeSurfaceId("  native surface: 4294967295\n") == 4294967295LL);
    assert(lmNativeSurfaceId("no native") == -1);
    assert(lmNativeSurfaceId("native surface: x") == -1);

    struct Case {
        int base[3], baseN;
        int own[3], ownN;
        int surfaces[2], surfaceN;
    };
    const Case cases[] = {
        {{256}, 1, {1380, 256}, 2, {256}, 1},
        {{1280}, 1, {1380, 1280}, 2, {1280}, 1},
        {{1282}, 1, {1380, 1282}, 2, {1282}, 1},
        {{1281, 1280}, 2, {1281, 1380, 1280}, 3, {1281, 1280}, 2},
        {{1281, 1282}, 2, {1281, 1380, 1282}, 3, {1281, 1282}, 2},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const Case& c = cases[i];
        LmOrderPlan p;
        assert(lmPlanOrder(c.base, c.baseN, false, p));
        assert(p.baseCount == c.baseN && lmOrderSame(p.base, p.baseCount, c.base, c.baseN));
        assert(p.ownCount == c.ownN && lmOrderSame(p.own, p.ownCount, c.own, c.ownN));
        assert(p.surfaceCount == c.surfaceN && lmOrderSame(p.surfaces, p.surfaceCount, c.surfaces, c.surfaceN));
        LmOrderPlan q;
        assert(lmPlanOrder(c.own, c.ownN, true, q));
        assert(q.baseCount == c.baseN && lmOrderSame(q.base, q.baseCount, c.base, c.baseN));
        assert(q.ownCount == c.ownN && lmOrderSame(q.own, q.ownCount, c.own, c.ownN));
        assert(q.surfaceCount == c.surfaceN && lmOrderSame(q.surfaces, q.surfaceCount, c.surfaces, c.surfaceN));
        char text[64];
        assert(lmFormatOrder(c.own, c.ownN, text, sizeof(text)));
        int back[4] = {0};
        assert(lmParseRenderOrder((std::string("surface render order: ") + text + "\n").c_str(), back, 4) == c.ownN);
        assert(lmOrderSame(back, c.ownN, c.own, c.ownN));
    }
    LmOrderPlan bad;
    const int unknown[] = {1281, 1283, 1280};
    assert(!lmPlanOrder(unknown, 3, false, bad));
    const int wrongOwn[] = {1380, 1281, 1280};
    assert(!lmPlanOrder(wrongOwn, 3, true, bad));
    const int baseAsOwn[] = {1281, 1282};
    assert(!lmPlanOrder(baseAsOwn, 2, true, bad));
    const int extra[] = {1281, 1380, 1280, 1282};
    assert(!lmPlanOrder(extra, 4, true, bad));
    puts("test_lm_geometry OK");
    return 0;
}
