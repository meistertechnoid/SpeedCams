// Host test for pure SpeedCam interface icon selection.
#include "interface_icons.hpp"
#include <assert.h>
#include <stdio.h>

using namespace ui::icons;

int main() {
    assert(speedLimit(20) == 55003);
    assert(speedLimit(60) == 55007);
    assert(speedLimit(130) == 55014);
    assert(speedLimit(0) == 55002);
    assert(speedLimit(15) == 55002);
    assert(speedLimit(150) == 55002);

    assert(cameraType(1) == 55020);
    assert(cameraType(2) == 55021);   // DPS post
    assert(cameraType(3) == 55022);
    assert(cameraType(4) == 55023);
    assert(cameraType(5) == 55024);
    // Average-speed start/end/mid reuse the existing section icon; no new icon assets.
    assert(cameraType(41) == 55023);
    assert(cameraType(42) == 55023);
    assert(cameraType(43) == 55023);
    // OpenSpeedcam hazard categories (coarse export codes 100..106).
    assert(cameraType(7) == 55044);
    assert(cameraType(200) == 55045);
    assert(cameraType(64) == 55046);
    assert(cameraType(62) == 55047);
    assert(cameraType(201) == 55048);
    assert(cameraType(202) == 55049);
    assert(cameraType(203) == 55050);
    assert(nearbyIcon(7, 0) == 55044 && nearbyIcon(7, 60) == speedLimit(60));
    assert(nearbyIcon(200, 0) == 55045 && nearbyIcon(64, 0) == 55046);
    assert(nearbyIcon(62, 0) == 55047 && nearbyIcon(201, 0) == 55048);
    assert(nearbyIcon(202, 0) == 55049 && nearbyIcon(203, 0) == 55050);
    assert(showSpeedSign(true, true, false, 7));
    assert(showSpeedSign(true, true, false, 203));
    assert(cameraState(true, true, false, false, 203, 12, false) == 55050);
    // Other catalog kinds still have no dedicated camera icon.
    assert(cameraType(10) == 0 && cameraType(106) == 0 && cameraType(701) == 0);
    assert(cameraType(0) == 0 && cameraType(6) == 0 && cameraType(999) == 0);
    assert(Blank == 55000);
    assert(nearbyIcon(1, 60) == speedLimit(60));
    assert(nearbyIcon(4, 110) == speedLimit(110));
    assert(nearbyIcon(1, 0) == cameraType(1));
    assert(nearbyIcon(2, 0) == cameraType(2));
    assert(nearbyIcon(5, 0) == cameraType(5));
    assert(nearbyIcon(106, 0) == Blank);
    assert(nearbyIcon(4, 0) == cameraType(4));
    assert(nearbyIcon(41, 80) == speedLimit(80));
    assert(nearbyIcon(42, 60) == speedLimit(60));
    assert(nearbyIcon(41, 0) == cameraType(4));
    assert(nearbyIcon(42, 0) == cameraType(4));
    assert(nearbyIcon(0, 0) == Blank);

    // The old limit sign must disappear without a valid, active, enabled target.
    assert(showSpeedSign(true, true, false, 1));
    assert(showSpeedSign(true, true, false, 41));
    assert(showSpeedSign(true, true, false, 42));
    assert(!showSpeedSign(false, true, false, 1));   // daemon stopped
    assert(!showSpeedSign(true, false, false, 1));   // GPS lost / stale
    assert(!showSpeedSign(true, true, true, 1));     // warnings disabled
    assert(!showSpeedSign(true, true, false, 0));    // target cleared
    assert(!showSpeedSign(true, true, false, 6));    // invalid type
    assert(!showSpeedSign(true, true, false, 106));  // unimplemented kind has no icon

    // GPS state must not turn into OFF when only warning display is disabled.
    assert(gpsState(true, true, true) == Normal);
    assert(gpsState(true, false, true) == GpsSearch);
    assert(gpsState(true, false, false) == GpsLost);
    assert(gpsState(false, true, true) == GpsLost);

    // Stopping the daemon makes the database state unknown, not "no base".
    assert(baseState(false, 0, false) == BaseUnknown);
    assert(baseState(true, 0, false) == BaseMissing);
    assert(baseState(true, 12, false) == BaseOk);
    assert(baseState(true, 12, true) == Warning);
    assert(baseState(true, 0, true) == Warning);

    assert(cameraState(false, true, false, false, 1, 12, false) == GpsLost);
    assert(cameraState(true, false, false, false, 1, 12, false) == GpsSearch);
    assert(cameraState(true, true, true, false, 1, 12, false) == Disabled);
    assert(cameraState(true, true, false, false, 1, 0, false) == BaseMissing);
    assert(cameraState(true, true, false, true, 1, 12, false) == Warning);
    assert(cameraState(true, true, false, false, 3, 12, false) == cameraType(3));
    assert(cameraState(true, true, false, false, 2, 12, false) == cameraType(2));
    assert(cameraState(true, true, false, false, 41, 12, false) == cameraType(4));
    assert(cameraState(true, true, false, false, 42, 12, false) == cameraType(4));
    assert(cameraState(true, true, false, false, 6, 12, false) == Normal);
    assert(cameraState(true, true, false, false, 6, 12, true) == Warning);

    puts("test_interface_icons OK");
    return 0;
}
