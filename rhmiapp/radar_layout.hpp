// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Pure radar-field geometry shared by the plugin and host tests.
#pragma once
#include <math.h>
#include <string.h>

namespace radar {
enum {
    FieldW = 638,
    FieldH = 452,
    CenterX = 319,
    CenterY = 394,
    OuterRadius = 280,
    OuterMetres = 1000,
    // RHMI maps at most 60 components per hmiState; with 6 labels, background,
    // selection ring, caption plaque and caption text this leaves 50 markers.
    MaxTargets = 50,
    MarkerSize = 48,
    SelectionSize = 64,
    CaptionW = 190,
    // The HMI label font has a 49 px line box; a shorter plaque makes the
    // renderer assert and clip the text.
    CaptionH = 49,
    // Component coordinate offset inside the RHMI content area. The background
    // PNG and every dynamic marker use the same base, so they stay aligned.
    BaseX = 0,
    BaseY = 0
};
// Model/component ids used by rhmiapp/SpeedCam030.xml. Model ids are kept
// above the component ids so they cannot collide in the shared RHMI id space.
enum {
    MarkerModelFirst = 3000,
    SelectionModel = 3050,
    BackgroundModel = 3051,
    CaptionBadgeModel = 3052,
    MarkerComponentFirst = 1000,
    SelectionComponent = 1050,
    BackgroundComponent = 1051,
    CaptionModel = 227,
    CaptionComponent = 930,
    CaptionBadgeComponent = 951
};

struct Point { int x, y; Point() : x(0), y(0) {} Point(int px, int py) : x(px), y(py) {} };

inline int roundInt(double value) {
    return value >= 0.0 ? int(floor(value + 0.5)) : -int(floor(-value + 0.5));
}

// Projects a camera in the forward semicircle to the field centre coordinates.
// angle is relative to the current course: negative left, positive right.
inline bool project(int metres, int angle, Point& center) {
    if (metres <= 0 || metres > OuterMetres || angle < -90 || angle > 90) return false;
    const double rad = angle * 0.017453292519943295;
    const double radius = double(OuterRadius) * double(metres) / double(OuterMetres);
    center.x = CenterX + roundInt(radius * sin(rad));
    center.y = CenterY - roundInt(radius * cos(rad));
    return true;
}

inline Point markerOrigin(const Point& center) {
    return Point(BaseX + center.x - MarkerSize / 2, BaseY + center.y - MarkerSize / 2);
}
inline Point selectionOrigin(const Point& center) {
    return Point(BaseX + center.x - SelectionSize / 2, BaseY + center.y - SelectionSize / 2);
}
// Caption only for the primary (nearest/current) target. Near the base it sits
// above the marker so it does not share space with the car and nearby markers.
inline Point captionOrigin(const Point& center) {
    int x = BaseX + center.x - CaptionW / 2;
    if (x < BaseX + 4) x = BaseX + 4;
    if (x + CaptionW > BaseX + FieldW - 4) x = BaseX + FieldW - 4 - CaptionW;
    const int above = BaseY + center.y - MarkerSize / 2 - CaptionH - 2;
    const int below = BaseY + center.y + MarkerSize / 2 + 2;
    int y;
    if (center.y > CenterY - 130 && above >= BaseY + 4) y = above;
    else if (below + CaptionH <= BaseY + FieldH - 4) y = below;
    else y = above;
    if (y < BaseY + 4) y = BaseY + 4;
    if (y + CaptionH > BaseY + FieldH - 4) y = BaseY + FieldH - 4 - CaptionH;
    return Point(x, y);
}
inline bool validTarget(int type, int distance, int angle) {
    return type != 0 && distance > 0 && distance <= OuterMetres && angle >= -90 && angle <= 90;
}
}
