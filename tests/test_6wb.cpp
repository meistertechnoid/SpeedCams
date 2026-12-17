// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Camera signs, bitmap limits and panel batches for the 6WB cluster.
#include "pill.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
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
    for (int type = 1; type <= 5; ++type) for (int rear = 0; rear <= 1; ++rear) {
        const Picture p = wb::cameraPicture(type, rear != 0);
        assert(!p.empty());
        for (size_t i = 0; i < p.size(); ++i) assert(p[i].poly.pts.size() >= 3);
    }
    Config cfg = config();
    unsigned maxCalls = 0, maxBitmap = 0;
    const int limits[] = {0, 1, 2, 3, 4, 9, 10, 11, 99, 100, 101, 110, 150, 200, 249, 250};
    for (int type = 1; type <= 5; ++type) for (unsigned li = 0; li < sizeof(limits) / sizeof(limits[0]); ++li) {
        Alert a;
        a.type = type; a.limit = limits[li]; a.metres = 500;
        Panel p;
        for (int i = 20; i >= -1; --i) {
            Batch b("test");
            a.metres = i * 25;
            p.render(b, a, i < 0 ? 0 : 15);
            assert(b.calls.size() <= cfg.maxBatch);
            maxCalls = std::max(maxCalls, (unsigned)b.calls.size());
            bool bitmap = false;
            for (size_t j = 0; j < b.calls.size(); ++j) {
                const Call& c = b.calls[j];
                assert(callOk(c, cfg.handles));
                assert(c.handle() != 0x19 && c.handle() != 0x35);
                if (c.fkt == kAddBitmap) {
                    assert(c.handle() == 0x18);
                    assert(c.payload.size() <= 10 + kBitmapDataLimit);
                    maxBitmap = std::max(maxBitmap, (unsigned)(c.payload.size() - 10));
                    bitmap = true;
                }
            }
            assert(bitmap == (limits[li] > 0 && i == 20));
            Batch same("same");
            p.render(same, a, i < 0 ? 0 : 15);
            assert(same.calls.empty());
        }
        assert(!p.active());
    }
    printf("test_6wb OK calls=%u bitmap=%u\n", maxCalls, maxBitmap);
    return 0;
}
