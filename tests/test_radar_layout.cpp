// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#include "radar_layout.hpp"
#include <cassert>
#include <cstdio>
using namespace radar;

int main() {
    Point p;
    assert(project(1000, 0, p) && p.x == 319 && p.y == 114);
    assert(project(500, 0, p) && p.x == 319 && p.y == 254);
    assert(project(300, 0, p) && p.x == 319 && p.y == 310);
    assert(project(1000, 90, p) && p.x == 599 && p.y == 394);
    assert(project(1000, -90, p) && p.x == 39 && p.y == 394);
    assert(project(1000, 45, p) && p.x > 500 && p.x < 520 && p.y > 190 && p.y < 210);
    assert(!project(0, 0, p));
    assert(!project(1001, 0, p));
    assert(!project(500, 91, p));
    assert(!project(500, -91, p));
    assert(!project(-1, 0, p));

    Point c(319, 394);
    Point mo = markerOrigin(c);
    assert(mo.x == 319 - MarkerSize / 2 && mo.y == 394 - MarkerSize / 2);
    Point so = selectionOrigin(c);
    assert(so.x == 319 - SelectionSize / 2 && so.y == 394 - SelectionSize / 2);
    // Near the base the caption goes above; near the top it goes below.
    Point nearCaption = captionOrigin(Point(319, 296));
    assert(nearCaption.x >= 4 && nearCaption.x + CaptionW <= FieldW - 4);
    assert(nearCaption.y + CaptionH <= 296 - MarkerSize / 2);
    assert(nearCaption.y >= 4);
    Point farCaption = captionOrigin(Point(319, 114));
    assert(farCaption.y >= 114 + MarkerSize / 2);
    assert(farCaption.y + CaptionH <= FieldH - 4);
    // Left/right captions are clamped inside the field.
    Point edge = captionOrigin(Point(39, 394));
    assert(edge.x == 4 && edge.y >= 4 && edge.y + CaptionH <= FieldH - 4);
    // The 49 px box must never overlap the marker it describes.
    for (int dy = 114; dy <= 394; dy += 40) {
        const Point c(319, dy);
        const Point cap = captionOrigin(c);
        const bool above = cap.y + CaptionH <= c.y - MarkerSize / 2;
        const bool below = cap.y >= c.y + MarkerSize / 2;
        assert(above || below);
    }

    assert(validTarget(1, 1000, -90));
    assert(validTarget(5, 1, 90));
    assert(!validTarget(0, 100, 0));
    assert(!validTarget(1, 0, 0));
    assert(!validTarget(1, 1001, 0));
    assert(!validTarget(1, 100, 91));

    // Component/model layout budget: 6 labels + background + 50 markers + ring
    // + caption plaque + caption label = 60, the RHMI per-state limit used by
    // IDEmu. The old empty-state icon component was repurposed as the plaque.
    assert(MaxTargets == 50);
    assert(CaptionH == 49);
    assert(MarkerComponentFirst + MaxTargets - 1 < SelectionComponent);
    assert(MarkerModelFirst + MaxTargets - 1 < SelectionModel);
    assert(SelectionComponent < BackgroundComponent);
    assert(CaptionBadgeComponent != CaptionComponent);
    assert(CaptionBadgeComponent != SelectionComponent);
    assert(CaptionBadgeComponent != BackgroundComponent);
    assert(CaptionComponent != SelectionComponent);
    assert(6 + 1 + MaxTargets + 1 + 1 + 1 == 60);
    puts("test_radar_layout OK");
    return 0;
}
