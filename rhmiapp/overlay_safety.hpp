// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Safety state shared by the RHMI plugin (CDS context/PDC/call) and the daemon (CID overlay).
// The plugin writes a small versioned record to /dev/shmem/SpeedCam.safety; the daemon
// refuses to draw the overlay when the state is unavailable/stale or reports a blocker.
#pragma once
#include "overlay_watch.hpp"
#include "diagnostics.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace safety {

static const char file[] = "/dev/shmem/SpeedCam.safety";
static const unsigned maxAgeMs = 5000;

struct State {
    unsigned stamp;
    int blocked;
    int context;
    int camera;
    int pdc;
    int call;
    int critical;
    int ready;
    int gear; // CDS event value, 0 when unknown
};

// Parse/format one line: "SCSAFE2 <stamp> <blocked> <context> <camera> <pdc> <call> <critical> <ready> <gear>".
inline bool parseLine(const char* line, State& s, unsigned& version) {
    if (!line) return false;
    unsigned stamp = 0;
    int b = 0, vc = 0, cam = 0, pdc = 0, call = 0, critical = 0, ready = 0;
    if (sscanf(line, "SCSAFE%u %u %d %d %d %d %d %d %d %d", &version, &stamp, &b, &vc, &cam, &pdc, &call,
               &critical, &ready, &s.gear) != 10) return false;
    if (version != 2) return false;
    s.stamp = stamp; s.blocked = b != 0; s.context = vc; s.camera = cam != 0; s.pdc = pdc != 0;
    s.call = call != 0; s.critical = critical != 0; s.ready = ready != 0;
    return true;
}

inline void format(char* out, size_t n, const State& s) {
    snprintf(out, n, "SCSAFE2 %u %d %d %d %d %d %d %d %d\n", s.stamp, s.blocked ? 1 : 0, s.context,
             s.camera ? 1 : 0, s.pdc ? 1 : 0, s.call ? 1 : 0, s.critical ? 1 : 0, s.ready ? 1 : 0, s.gear);
}

inline bool writeFile(const char* path, const char* line) {
    char tmp[160];
    snprintf(tmp, sizeof(tmp), "%s.new", path);
    FILE* f = fopen(tmp, "w");
    if (f) {
        bool ok = fputs(line, f) >= 0;
        bool closed = fclose(f) == 0;
        if (ok && closed && rename(tmp, path) == 0) return true;
        remove(tmp);
    }
    // Filesystems without an atomic rename (and the IDEmu shim) still get the record.
    f = fopen(path, "w");
    if (!f) return false;
    bool ok = fputs(line, f) >= 0;
    return fclose(f) == 0 && ok;
}

inline bool readFile(const char* path, State& s, unsigned now) {
    s = State();
    FILE* f = fopen(path, "r");
    if (!f) return false;
    char line[160] = {0};
    bool got = fgets(line, sizeof(line), f) != 0;
    fclose(f);
    unsigned version = 0;
    if (!got || !parseLine(line, s, version)) return false;
    return (unsigned)(now - s.stamp) < maxAgeMs;
}

inline bool read(State& s, unsigned now) { return readFile(file, s, now); }

// Camera contexts are the same defaults proven in nbt-aad; a car-specific list can be added later.
inline bool isCamera(int vc) {
    static int list[16];
    static int count = -1;
    if (count < 0) count = nbt::parseCameraContexts(0, list, 16);
    return vc > 0 && nbt::isCameraContext(vc, list, count);
}

// Critical iDrive screens known from nbt-aad captures: Check Control is context 681 and
// LT_ScrollLabel_CCM_Details. Titled unknown screens are still logged by the caller.
inline bool isCritical(int vc, const char* widget, const char* title) {
    if (vc == 681) return true;
    if (widget && strstr(widget, "CCM")) return true;
    if (title && strstr(title, "Check Control")) return true;
    return false;
}

inline bool blockedByContext(int vc, const char* widget, const char* title) {
    return isCamera(vc) || isCritical(vc, widget, title);
}

} // namespace safety
