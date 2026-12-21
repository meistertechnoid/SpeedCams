// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once
#include "../../rhmiapp/camera_kinds.hpp"
namespace nbt { namespace cameras {
enum Type { Stationary=KindStationary, DpsPost=KindDpsPost, RedLight=KindRedLight, Section=KindSection, Mobile=KindMobile };
struct Camera {
    double lat, lon;
    unsigned id;
    unsigned short direction;
    unsigned char type, limit, dirType;
};
struct Fix {
    double lat, lon, time;
    int bearing;
    Fix() : lat(0), lon(0), time(-1), bearing(-1) {}
};
struct Alert {
    unsigned id;
    int type, metres, limit, range;
    bool rear;
    Alert() : id(0), type(0), metres(0), limit(0), range(500), rear(false) {}
    bool active() const { return type != 0; }
};
// One row of the nearest-camera list. Intersection cameras close together are grouped in one entry.
struct Target {
    unsigned id;
    int type, metres, limit, group, limit2;
    int distance, angle;
    bool rear, current;
    Target() : id(0), type(0), metres(0), limit(0), group(1), limit2(0), distance(0), angle(0), rear(false), current(false) {}
};
} }
