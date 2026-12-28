// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Versioned projection/cluster output status shared by the daemon (writer) and
// the RHMI plugin (reader). Keeps the gps::Sample ABI untouched.
#pragma once
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

namespace hudstatus {

static const char file[] = "/dev/shmem/SpeedCam.hud";
static const unsigned maxAgeMs = 3000;
static const unsigned version = 1;

enum Profile {
    ProfileNone = 0,
    Profile6WB = 1,
    Profile6WA_F20F30 = 2,
    Profile6WA_F15 = 3,
    Profile82_00_F20F30_6WA = 4,
    Profile82_00_F20F30_6WB = 5,
    Profile82_02_HUD = 6,
    Profile82_00_F15 = 7
};

enum StateKind {
    StateOff = 0,
    StateSearching = 1,
    StateDetected = 2,
    StateManual = 3,
    StateUnavailable = 4,
    StateUnknown = 5,
    StateError = 6
};

enum Reason {
    ReasonNone = 0,
    ReasonPanelOff = 1,
    ReasonUserOff = 2,
    ReasonNoHost = 3,
    ReasonProbePending = 4,
    ReasonProbeUnknown = 5,
    ReasonProbeTimeout = 6,
    ReasonIncompatible = 7,
    ReasonConflict = 8,
    ReasonTerminalFailed = 9,
    ReasonWaitingSelection = 10
};

enum Terminal {
    TerminalNone = 0,
    Terminal82_00 = 1,
    Terminal82_02 = 2
};

struct State {
    unsigned stamp;
    unsigned generation;
    int panelEnabled;
    int selCluster;
    int selProjection;
    int clusterProfile;
    int clusterState;
    int clusterReason;
    int clusterW;
    int clusterH;
    int hudProfile;
    int hudTerminal;
    int hudState;
    int hudReason;
    int hudW;
    int hudH;
    State() : stamp(0), generation(0), panelEnabled(0), selCluster(0), selProjection(0),
              clusterProfile(ProfileNone), clusterState(StateOff), clusterReason(ReasonNone),
              clusterW(0), clusterH(0), hudProfile(ProfileNone), hudTerminal(TerminalNone),
              hudState(StateOff), hudReason(ReasonNone), hudW(0), hudH(0) {}
};

inline bool parseLine(const char* line, State& s, unsigned& ver) {
    if (!line) return false;
    unsigned stamp = 0, generation = 0;
    int panel = 0, sc = 0, sp = 0, cp = 0, cs = 0, cr = 0, cw = 0, ch = 0;
    int hp = 0, ht = 0, hs = 0, hr = 0, hw = 0, hh = 0;
    ver = 0;
    const int got = sscanf(line, "SCHUD%u %u %u %d %d %d %d %d %d %d %d %d %d %d %d %d %d",
                           &ver, &stamp, &generation, &panel, &sc, &sp, &cp, &cs, &cr, &cw, &ch,
                           &hp, &ht, &hs, &hr, &hw, &hh);
    if (got != 17 || ver != version) return false;
    if (sc < 0 || sp < 0 || cp < 0 || hp < 0 || ht < 0) return false;
    s.stamp = stamp; s.generation = generation; s.panelEnabled = panel != 0;
    s.selCluster = sc; s.selProjection = sp;
    s.clusterProfile = cp; s.clusterState = cs; s.clusterReason = cr;
    s.clusterW = cw; s.clusterH = ch;
    s.hudProfile = hp; s.hudTerminal = ht; s.hudState = hs; s.hudReason = hr;
    s.hudW = hw; s.hudH = hh;
    return true;
}

inline void format(char* out, size_t n, const State& s) {
    if (!out || !n) return;
    snprintf(out, n, "SCHUD%u %u %u %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n",
             version, s.stamp, s.generation, s.panelEnabled ? 1 : 0,
             s.selCluster, s.selProjection,
             s.clusterProfile, s.clusterState, s.clusterReason, s.clusterW, s.clusterH,
             s.hudProfile, s.hudTerminal, s.hudState, s.hudReason, s.hudW, s.hudH);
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
    char line[192] = {0};
    bool got = fgets(line, sizeof(line), f) != 0;
    fclose(f);
    unsigned ver = 0;
    if (!got || !parseLine(line, s, ver)) return false;
    if (s.stamp == 0 || now < s.stamp || now - s.stamp >= maxAgeMs) return false;
    return true;
}

inline bool read(State& s, unsigned now) { return readFile(file, s, now); }

inline const char* profileName(int p) {
    switch (p) {
        case Profile6WB: return "6WB";
        case Profile6WA_F20F30: return "6WA F20/F30";
        case Profile6WA_F15: return "6WA F15";
        case Profile82_00_F20F30_6WA: return "HUD 82/00 6WA";
        case Profile82_00_F20F30_6WB: return "HUD 82/00 6WB";
        case Profile82_02_HUD: return "HUD 82/02";
        case Profile82_00_F15: return "HUD 82/00 F15";
        default: return "off";
    }
}

inline const char* stateName(int st) {
    switch (st) {
        case StateSearching: return "searching";
        case StateDetected: return "detected";
        case StateManual: return "manual";
        case StateUnavailable: return "unavailable";
        case StateUnknown: return "unknown";
        case StateError: return "error";
        default: return "off";
    }
}

inline const char* reasonName(int r) {
    switch (r) {
        case ReasonPanelOff: return "panel-off";
        case ReasonUserOff: return "user-off";
        case ReasonNoHost: return "no-host";
        case ReasonProbePending: return "probe-pending";
        case ReasonProbeUnknown: return "probe-unknown";
        case ReasonProbeTimeout: return "probe-timeout";
        case ReasonIncompatible: return "incompatible";
        case ReasonConflict: return "conflict";
        case ReasonTerminalFailed: return "terminal-failed";
        case ReasonWaitingSelection: return "waiting-selection";
        default: return "none";
    }
}

} // namespace hudstatus
