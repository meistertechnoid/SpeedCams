// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: LayerManager text parsers (no I/O).
#include "lm_geometry.hpp"
#include <assert.h>
#include <stdio.h>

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
    puts("test_lm_geometry OK");
    return 0;
}
