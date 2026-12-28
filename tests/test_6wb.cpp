// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Camera signs, bitmap limits and panel batches for the 6WB cluster.
#include "pill.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace display;
int main() {
    HandleSet rasterHandles;
    rasterHandles.allowBitmap(0x1d);
    for (int limit = 1; limit <= 250; ++limit) {
        const Picture sign = wb::cameraSignPicture(limit);
        for (size_t i = 0; i < sign.size(); ++i)
            for (size_t j = 0; j < sign[i].poly.pts.size(); ++j) {
                const Point& pt = sign[i].poly.pts[j];
                assert(pt.x >= 0 && pt.x < 40 && pt.y >= 0 && pt.y < 40);
            }
        Batch raster;
        wb::addCameraSignBitmap(raster, 0x1d, limit);
        assert(raster.calls.size() == 1);
        assert(raster.calls[0].fkt == kAddBitmap);
        assert(raster.calls[0].payload.size() <= 10 + kBitmapDataLimit);
        assert(callOk(raster.calls[0], rasterHandles));
        const Raster bmp = wb::cameraSignBitmap(limit, 42);
        assert(bmp.width == 42 && bmp.height == 42);
    }
    const int types[] = {1, 2, 3, 4, 5, 7, 62, 64, 200, 201, 202, 203};
    for (unsigned ti = 0; ti < sizeof(types) / sizeof(types[0]); ++ti) for (int rear = 0; rear <= 1; ++rear) {
        const bool legacy = types[ti] >= 1 && types[ti] <= 5;
        const int boxSize = legacy ? wb::LegacyClusterIconSize : wb::ClusterIconSize;
        const int boxX = legacy ? wb::LegacyClusterIconX : wb::ClusterIconX;
        const int boxY = legacy ? wb::LegacyClusterIconY : wb::ClusterIconY;
        const Picture p = wb::cameraPicture(types[ti], rear != 0);
        assert(!p.empty());
        for (size_t i = 0; i < p.size(); ++i) assert(p[i].poly.pts.size() >= 3);
        Picture icon;
        assert(wb::clusterIcon(types[ti], icon));
        assert(!icon.empty());
        int minX = 9999, maxX = -1, minY = 9999, maxY = -1;
        bool ink[16] = {};
        unsigned inkCount = 0;
        for (size_t i = 0; i < icon.size(); ++i) {
            assert(icon[i].poly.type == kPolygon);
            assert(icon[i].poly.pts.size() >= 3 && icon[i].poly.pts.size() <= kMaxPoints);
            const uint8_t colour = icon[i].colour;
            // Verified 6WB palette roles: 11 accent, 4 light, 9 black (cut-outs/legacy backplate), 2 secondary.
            assert(colour == 2 || colour == 4 || colour == 9 || colour == 11);
            assert(colour != 0); // transparent index cannot erase
            if (colour != 9 && !ink[colour]) { ink[colour] = true; ++inkCount; }
            int pMinX = 9999, pMaxX = -1, pMinY = 9999, pMaxY = -1;
            for (size_t j = 0; j < icon[i].poly.pts.size(); ++j) {
                const Point& pt = icon[i].poly.pts[j];
                assert(pt.x >= boxX && pt.x <= boxX + boxSize);
                assert(pt.y >= boxY && pt.y <= boxY + boxSize);
                if (pt.x < minX) minX = pt.x;
                if (pt.x > maxX) maxX = pt.x;
                if (pt.y < minY) minY = pt.y;
                if (pt.y > maxY) maxY = pt.y;
                if (pt.x < pMinX) pMinX = pt.x;
                if (pt.x > pMaxX) pMaxX = pt.x;
                if (pt.y < pMinY) pMinY = pt.y;
                if (pt.y > pMaxY) pMaxY = pt.y;
            }
            // The clean 128px icons have no opaque background backplate; the legacy
            // 150px kinds 1-5 keep the original black backplate.
            if (colour == 9 && !legacy) {
                const long long w = pMaxX - pMinX + 1, h = pMaxY - pMinY + 1;
                assert(w * h < (long long)wb::ClusterIconSize * wb::ClusterIconSize * 3 / 4);
            }
        }
        assert(wb::ClusterIconSize == 128 && wb::ClusterIconX == 46 && wb::ClusterIconY == 15);
        assert(wb::LegacyClusterIconSize == 150 && wb::LegacyClusterIconX == 35 && wb::LegacyClusterIconY == 4);
        assert(minX >= boxX && maxX <= boxX + boxSize && minY >= boxY && maxY <= boxY + boxSize);
        assert((maxX - minX >= 100 || maxY - minY >= 100) && maxX - minX >= 24 && maxY - minY >= 24);
        assert(inkCount >= 1 && inkCount <= 3);
    }
    Picture noIcon;
    assert(!wb::clusterIcon(999, noIcon));
    assert(!wb::clusterIcon(106, noIcon));
    // New OpenSpeedcam hazard categories have vector cluster icons.
    const int newTypes[] = {7, 62, 64, 200, 201, 202, 203};
    for (unsigned ti = 0; ti < sizeof(newTypes) / sizeof(newTypes[0]); ++ti) {
        Picture icon;
        assert(wb::clusterIcon(newTypes[ti], icon));
        assert(!icon.empty());
        assert(std::strcmp(nbt::cameras::kindRu(newTypes[ti]), "Камера") != 0);
    }
    Config cfg = config();
    // New average-speed kinds write the full type name into 0x1A, show the known
    // limit sign and reuse the existing average-speed section vector icon.
    {
        Alert avg; avg.type = 41; avg.limit = 80; avg.metres = 350; avg.range = 1000;
        Panel p;
        Batch b("avg");
        p.render(b, avg, ElemAll);
        bool sign = false, text1a = false, icon = false, distancePair = false;
        bool typeMatches = false;
        const std::vector<uint8_t> expected = setText(0x1a, nbt::cameras::kindRu(avg.type));
        for (size_t i = 0; i < b.calls.size(); ++i) {
            const Call& c = b.calls[i];
            if (c.fkt == kAddBitmap && c.handle() == 0x18) sign = true;
            if (c.fkt == kTextareaSetText && c.handle() == 0x1a) {
                text1a = true;
                typeMatches = (c.payload == expected);
            }
            if (c.fkt == kTextareaSetText && c.handle() == 0x1b) {
                distancePair = true;
            }
            if (c.fkt == kAddPolygon && (c.handle() == 0x1f || c.handle() == 0x20)) icon = true;
        }
        assert(sign && text1a && typeMatches && distancePair && icon);
        avg.type = 42;
        Batch exit("exit");
        p.render(exit, avg, ElemAll);
        bool exitType = false;
        const std::vector<uint8_t> expectedExit = setText(0x1a, nbt::cameras::kindRu(avg.type));
        for (size_t i = 0; i < exit.calls.size(); ++i) {
            const Call& c = exit.calls[i];
            if (c.fkt == kTextareaSetText && c.handle() == 0x1a) {
                exitType = (c.payload == expectedExit);
            }
            assert(!(c.fkt == kTextareaSetText && (c.handle() == 0x1b || c.handle() == 0x1c || c.handle() == 0x35)));
        }
        assert(exitType);
        assert(std::strcmp(nbt::cameras::kindRu(41), "Камера расчёта средней скорости") == 0);
        assert(std::strcmp(nbt::cameras::kindRu(42), "Камера съезда с участка ограничения средней скорости") == 0);
        assert(std::strcmp(nbt::cameras::kindShortRu(41), "Расчёт") == 0);
        assert(std::strcmp(nbt::cameras::kindShortRu(42), "Съезд") == 0);
    }
    unsigned maxCalls = 0, maxBitmap = 0;
    const int limits[] = {0, 1, 2, 3, 4, 9, 10, 11, 99, 100, 101, 110, 150, 200, 249, 250};
    for (unsigned ti = 0; ti < sizeof(types) / sizeof(types[0]); ++ti) for (unsigned li = 0; li < sizeof(limits) / sizeof(limits[0]); ++li) {
        const int type = types[ti];
        Alert a;
        a.type = type; a.limit = limits[li]; a.metres = 500;
        Panel p;
        for (int i = 20; i >= -1; --i) {
            Batch b("test");
            a.metres = i * 25;
            p.render(b, a, i < 0 ? 0 : ElemAll);
            assert(b.calls.size() <= cfg.maxBatch);
            maxCalls = std::max(maxCalls, (unsigned)b.calls.size());
            bool bitmap = false;
            bool iconPolygons = false;
            bool text1a = false, text35 = false, text1c = false, text1b = false;
            for (size_t j = 0; j < b.calls.size(); ++j) {
                const Call& c = b.calls[j];
                assert(callOk(c, cfg.handles));
                assert(c.handle() != 0x19);
                if (c.fkt == kTextareaSetText) {
                    if (c.handle() == 0x1a) text1a = true;
                    if (c.handle() == 0x35) text35 = true;
                    if (c.handle() == 0x1c) text1c = true;
                    if (c.handle() == 0x1b) text1b = true;
                }
                if (c.fkt == kAddBitmap) {
                    assert(c.handle() == 0x18);
                    assert(c.payload.size() <= 10 + kBitmapDataLimit);
                    maxBitmap = std::max(maxBitmap, (unsigned)(c.payload.size() - 10));
                    bitmap = true;
                }
                if (c.fkt == kAddPolygon && (c.handle() == 0x1f || c.handle() == 0x20)) iconPolygons = true;
            }
            assert(bitmap == (limits[li] > 0 && i == 20));
            assert(iconPolygons == (i == 20));
            if (i == 20) {
                assert(text1a && text1b && text1c);
                assert(!text35);
            }
            Batch same("same");
            p.render(same, a, i < 0 ? 0 : ElemAll);
            assert(same.calls.empty());
        }
        assert(!p.active());
    }
    // 0x1A carries only the type; distance changes touch only 0x1B, unit stays in 0x1C.
    {
        Alert a; a.type = 1; a.limit = 60; a.metres = 350; a.range = 1000;
        Panel p;
        Batch first("first");
        p.render(first, a, ElemAll);
        int h1a = 0, h1b = 0, h1c = 0, h35 = 0;
        for (size_t i = 0; i < first.calls.size(); ++i) {
            const Call& c = first.calls[i];
            if (c.fkt != kTextareaSetText) continue;
            if (c.handle() == 0x1a) ++h1a;
            if (c.handle() == 0x1b) ++h1b;
            if (c.handle() == 0x1c) ++h1c;
            if (c.handle() == 0x35) ++h35;
        }
        assert(h1a == 1 && h1b == 1 && h1c == 1 && h35 == 0);
        a.metres = 340;
        Batch distance("distance");
        p.render(distance, a, ElemAll);
        assert(distance.calls.size() == 1);
        assert(distance.calls[0].fkt == kTextareaSetText && distance.calls[0].handle() == 0x1b);
        p.invalidate(32);
        Batch repair("repair");
        p.render(repair, a, ElemAll);
        int r1b = 0, r1c = 0;
        for (size_t i = 0; i < repair.calls.size(); ++i)
            if (repair.calls[i].fkt == kTextareaSetText) {
                if (repair.calls[i].handle() == 0x1b) ++r1b;
                if (repair.calls[i].handle() == 0x1c) ++r1c;
            }
        assert(r1b == 1 && r1c == 1);
        p.invalidate(2);
        Batch typeRepair("typeRepair");
        p.render(typeRepair, a, ElemAll);
        int t1a = 0;
        for (size_t i = 0; i < typeRepair.calls.size(); ++i)
            if (typeRepair.calls[i].fkt == kTextareaSetText && typeRepair.calls[i].handle() == 0x1a) ++t1a;
        assert(t1a == 1);
        // Type change rewrites 0x1A, never the distance pair.
        a.type = 3;
        Batch typeChange("typeChange");
        p.render(typeChange, a, ElemAll);
        int c1a = 0;
        for (size_t i = 0; i < typeChange.calls.size(); ++i) {
            if (typeChange.calls[i].fkt == kTextareaSetText) {
                assert(typeChange.calls[i].handle() != 0x1b && typeChange.calls[i].handle() != 0x1c);
                if (typeChange.calls[i].handle() == 0x1a) ++c1a;
            }
        }
        assert(c1a == 1);
        Batch hide("hide");
        p.render(hide, a, 0);
        bool hide1a = false, hide1b = false, hide1c = false;
        for (size_t i = 0; i < hide.calls.size(); ++i) {
            const Call& c = hide.calls[i];
            if (c.fkt == kSetVisibility) {
                if (c.handle() == 0x1a) hide1a = true;
                if (c.handle() == 0x1b) hide1b = true;
                if (c.handle() == 0x1c) hide1c = true;
            }
        }
        assert(hide1a && hide1b && hide1c);
    }
    // Element masks: 0x1A (type) is independent from the 0x1B/0x1C distance pair.
    {
        Alert a; a.type = 1; a.limit = 60; a.metres = 350; a.range = 1000;
        Panel p;
        Batch typeOnly("typeOnly");
        p.render(typeOnly, a, ElemType);
        bool saw1a = false;
        for (size_t i = 0; i < typeOnly.calls.size(); ++i) {
            const Call& c = typeOnly.calls[i];
            if (c.fkt == kTextareaSetText) {
                assert(c.handle() == 0x1a);
                saw1a = true;
            }
        }
        assert(saw1a);
        a.metres = 900;
        Batch noDistance("noDistance");
        p.render(noDistance, a, ElemType);
        assert(noDistance.calls.empty()); // distance changes never touch 0x1A
        Batch hideType("hideType");
        p.render(hideType, a, 0);
        bool hid1a = false;
        for (size_t i = 0; i < hideType.calls.size(); ++i)
            if (hideType.calls[i].fkt == kSetVisibility && hideType.calls[i].handle() == 0x1a) hid1a = true;
        assert(hid1a);
        a.type = 5;
        Batch typeAgain("typeAgain");
        p.render(typeAgain, a, ElemType);
        int again1a = 0;
        for (size_t i = 0; i < typeAgain.calls.size(); ++i)
            if (typeAgain.calls[i].fkt == kTextareaSetText && typeAgain.calls[i].handle() == 0x1a) ++again1a;
        assert(again1a == 1);
        Batch clear("clear");
        p.render(clear, a, 0);
        Panel d;
        Batch distOnly("distOnly");
        d.render(distOnly, a, ElemDistance);
        bool d1b = false, d1c = false;
        for (size_t i = 0; i < distOnly.calls.size(); ++i) {
            const Call& c = distOnly.calls[i];
            if (c.fkt == kTextareaSetText) {
                assert(c.handle() != 0x1a && c.handle() != 0x35);
                if (c.handle() == 0x1b) d1b = true;
                if (c.handle() == 0x1c) d1c = true;
            }
        }
        assert(d1b && d1c);
    }
    // 0x1A scrolling writes the full type name through the scrolling window;
    // with scrolling off it sends the full name unchanged, and never writes 0x35.
    {
        Alert a; a.type = 42; a.limit = 80; a.metres = 350; a.range = 1000;
        Panel p;
        Batch first("typeScrollFirst");
        p.render(first, a, ElemType, false, true, 0.0);
        std::vector<uint8_t> firstText;
        for (size_t i = 0; i < first.calls.size(); ++i) {
            const Call& c = first.calls[i];
            assert(callOk(c, cfg.handles));
            if (c.fkt == kTextareaSetText && c.handle() == 0x1a) firstText = c.payload;
            assert(!(c.fkt == kTextareaSetText && (c.handle() == 0x1b || c.handle() == 0x1c || c.handle() == 0x35)));
        }
        assert(!firstText.empty());
        assert(firstText != setText(0x1a, nbt::cameras::kindRu(a.type)));
        Batch same("typeScrollSame");
        p.render(same, a, ElemType, false, true, 0.25);
        assert(same.calls.empty());
        Batch moved("typeScrollMoved");
        p.render(moved, a, ElemType, false, true, 1.5);
        bool movedType = false;
        for (size_t i = 0; i < moved.calls.size(); ++i) {
            const Call& c = moved.calls[i];
            if (c.fkt == kTextareaSetText && c.handle() == 0x1a) {
                movedType = (c.payload != firstText);
            }
        }
        assert(movedType);
        // Turning scrolling off restores the full name on the next render.
        Batch off("typeScrollOff");
        p.render(off, a, ElemType, false, false, 2.0);
        bool full = false;
        for (size_t i = 0; i < off.calls.size(); ++i) {
            const Call& c = off.calls[i];
            if (c.fkt == kTextareaSetText && c.handle() == 0x1a)
                full = (c.payload == setText(0x1a, nbt::cameras::kindRu(a.type)));
        }
        assert(full);
    }
    printf("test_6wb OK calls=%u bitmap=%u\n", maxCalls, maxBitmap);
    return 0;
}
