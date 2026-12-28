#pragma once
// Pure RHMI image selection for the SpeedCam application screen.
// Kept free of HMI/plugin calls so host tests can verify stale-data handling.
#include "camera_kinds.hpp"
namespace ui {
namespace icons {

enum {
    Blank = 55000,
    Entry = 55001,
    LimitGeneric = 55002,
    LimitFirst = 55003,
    LimitLast = 55014,
    CameraFirst = 55020,
    CameraLast = 55024,
    WarningCrosswalk = 55044,
    WarningRoadSign = 55045,
    WarningSpeedBump = 55046,
    WarningBadRoad = 55047,
    WarningDangerTurn = 55048,
    WarningDangerIntersection = 55049,
    WarningOtherDanger = 55050,
    GpsSearch = 55030,
    GpsLost = 55031,
    BaseOk = 55032,
    Disabled = 55033,
    Warning = 55034,
    Normal = 55035,
    BaseMissing = 55036,
    BaseUnknown = 55037,
    RadarBackground = 55040,
    RadarSelection = 55041,
    RadarCaptionSingle = 55042,
    RadarCaptionGroup = 55043
};

enum {
    ModelNearbyFirst = 3000,
    ModelNearbyLast = 3049
};

// speed-limit.png IDs: 55003 is 20 km/h, then 10 km/h per image, 55014 is 130 km/h.
inline unsigned speedLimit(int limit) {
    static const int limits[] = {20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120, 130};
    for (unsigned i = 0; i < sizeof(limits) / sizeof(limits[0]); ++i)
        if (limit == limits[i]) return LimitFirst + i;
    return LimitGeneric;
}

// Icons exist for the original five camera kinds and the seven OpenSpeedcam
// hazard categories added for the 21.12.2026 database. Average-speed
// start/end/mid reuse the section icon.
inline unsigned cameraType(int type) {
    using namespace nbt::cameras;
    switch (type) {
        case KindStationary: return CameraFirst;
        case KindDpsPost: return CameraFirst + 1;
        case KindRedLight: return CameraFirst + 2;
        case KindSection:
        case KindPairStart:
        case KindPairEnd:
        case KindPairMid: return CameraFirst + 3;
        case KindMobile: return CameraFirst + 4;
        case KindDangerCrosswalk: return WarningCrosswalk;
        case KindRoadSign: return WarningRoadSign;
        case KindSpeedBump: return WarningSpeedBump;
        case KindBadRoad: return WarningBadRoad;
        case KindDangerTurn: return WarningDangerTurn;
        case KindDangerIntersection: return WarningDangerIntersection;
        case KindOtherDanger: return WarningOtherDanger;
        default: return 0u;
    }
}

// Row icon for the nearest-camera list: a real limit sign when known, otherwise the camera type.
// Never invent a limit number for a camera with limit 0.
inline unsigned nearbyIcon(int type, int limit) {
    if (limit > 0) return speedLimit(limit);
    unsigned id = cameraType(type);
    return id ? id : Blank;
}

// The sign belongs to a currently active, valid target only. After GPS loss,
// daemon loss, disabled warnings or a cleared target the old limit must not remain.
inline bool showSpeedSign(bool alive, bool valid, bool disabled, int type) {
    return alive && valid && !disabled && cameraType(type) != 0;
}

inline unsigned cameraState(bool alive, bool valid, bool disabled, bool warning,
                            int type, int count, bool dbError) {
    if (!alive) return GpsLost;
    if (!valid) return GpsSearch;
    if (disabled) return Disabled;
    if (!count) return BaseMissing;
    if (warning) return Warning;
    if (cameraType(type)) return cameraType(type);
    if (dbError) return Warning;
    return Normal;
}

// GPS indication depends only on GPS/daemon state, never on the warning switch.
inline unsigned gpsState(bool alive, bool valid, bool linkUp) {
    if (!alive) return GpsLost;
    if (valid) return Normal;
    return linkUp ? GpsSearch : GpsLost;
}

// When the daemon is gone, the database state is unknown; do not show "no base".
inline unsigned baseState(bool alive, int count, bool dbError) {
    if (!alive) return BaseUnknown;
    if (dbError) return Warning;
    if (!count) return BaseMissing;
    return BaseOk;
}

} // namespace icons
} // namespace ui
