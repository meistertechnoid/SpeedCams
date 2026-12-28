// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Pure hardware evidence helpers and probe timing. No MOST calls.
#pragma once
#include "hud_resolve.hpp"

namespace hud {

enum ProbeKind {
    ProbeUnknown = 0,
    Probe6WB = 1,
    Probe6WA = 2,
    Probe6WAF15 = 3
};

// 6WB is identified by its 221x158 picture plane even when handle 5 answers
// anything else (F10 anomaly 126x126). 6WA/F30 answers on handle 5.
inline int classify8200(int w, int h, bool handle1F) {
    if (w <= 0 || h <= 0) return ProbeUnknown;
    if (handle1F && w == 221 && h == 158) return Probe6WB;
    if (handle1F && w >= 200 && h >= 140 && w != 176 && h != 126) return Probe6WB;
    if (!handle1F && ((w == 126 && h == 77) || (w == 176 && h == 126) ||
                      (w == 199 && h == 129) || (w == 120 && h == 72) ||
                      (w == 184 && h == 17))) return Probe6WA;
    return ProbeUnknown;
}

// Separate 82/02 acceptance: positive, plausible HUD buffer size. Registry
// presence alone is not proof (82/02 may be a kombi terminal).
inline bool classify8202(int w, int h) {
    return w >= 24 && w <= 1023 && h >= 24 && h <= 1023;
}

struct ProbeTiming {
    enum { kPrimaryMs = 10000, kCopyMs = 1500, kReplyMs = 10000, kNavQuietMs = 5000 };
    static unsigned backoffMs(unsigned attempt) {
        static const unsigned kBackoffMs[] = {1000, 2000, 5000, 10000, 30000};
        return kBackoffMs[attempt < 5 ? attempt : 4];
    }
};

// Sequential probe state: 0 = 0x1F on 82/00, 1 = 0x05 on 82/00,
// 2 = buffer on 82/02, 3 = done (confirmed or timed out).
struct ProbeState {
    int phase;
    unsigned phaseStart;
    bool host0;
    bool host2;
    int lastSize0W, lastSize0H;
    bool lastHandle1F;
    int lastSize2W, lastSize2H;
    bool failed2;
    bool timeout;
    unsigned timeoutMs;
    ProbeState()
        : phase(0), phaseStart(0), host0(false), host2(false), lastSize0W(0), lastSize0H(0),
          lastHandle1F(false), lastSize2W(0), lastSize2H(0), failed2(false), timeout(false),
          timeoutMs(ProbeTiming::kPrimaryMs) {}
    void reset(unsigned now) {
        phase = 0; phaseStart = now; lastSize0W = lastSize0H = 0; lastSize2W = lastSize2H = 0;
        lastHandle1F = false; failed2 = false; timeout = false;
    }
    void setHosts(bool h0, bool h2, unsigned now) {
        if (h0 != host0 || h2 != host2) {
            host0 = h0; host2 = h2;
            reset(now);
        }
    }
    // Feed a confirmed measurement and return true when it resolves 6WB/6WA.
    bool onMeasure0(int w, int h, bool handle1F) {
        if (w <= 0 || h <= 0) return false;
        lastSize0W = w; lastSize0H = h; lastHandle1F = handle1F;
        const int kind = classify8200(w, h, handle1F);
        if (kind == Probe6WB) { phase = 3; timeout = false; return true; }
        if (kind == Probe6WA) { phase = 3; timeout = false; return true; }
        return false;
    }
    bool onMeasure2(int w, int h) {
        if (!classify8202(w, h)) return false;
        lastSize2W = w; lastSize2H = h; failed2 = false;
        return true;
    }
    bool onFailed2() { failed2 = true; return true; }
    void tick(unsigned now) {
        if (phase >= 3 || timeout || !host0) return;
        if (now >= phaseStart + timeoutMs) advance(now);
    }
    // Move to the next probe phase early: 0 -> 1 (handle 0x05), 1 -> done
    // with a timeout. Used when the current handle was answered with an
    // unknown size or all of its request forms were explicitly refused.
    void advance(unsigned now) {
        if (phase >= 3 || timeout) return;
        if (phase == 0) { phase = 1; phaseStart = now; }
        else if (phase == 1) { phase = 3; timeout = true; }
    }
    void fail(unsigned now) {
        if (phase >= 3) return;
        phase = 3; timeout = true; phaseStart = now;
    }
    void nextBackoff(unsigned attempt) {
        timeoutMs = ProbeTiming::backoffMs(attempt);
    }
    bool cluster6wbConfirmed() const { return classify8200(lastSize0W, lastSize0H, lastHandle1F) == Probe6WB; }
    bool cluster6waConfirmed() const { return classify8200(lastSize0W, lastSize0H, lastHandle1F) == Probe6WA; }
    bool hud8202Confirmed() const { return classify8202(lastSize2W, lastSize2H); }
    Evidence evidence(bool panel, int clusterType, int projection, bool last6wb) const {
        Evidence e;
        e.panelEnabled = panel; e.clusterType = clusterType; e.projection = projection;
        e.host8200 = host0; e.host8202 = host2;
        e.cluster6wbConfirmed = classify8200(lastSize0W, lastSize0H, lastHandle1F) == Probe6WB;
        e.cluster6waConfirmed = classify8200(lastSize0W, lastSize0H, lastHandle1F) == Probe6WA;
        e.hud8202Confirmed = classify8202(lastSize2W, lastSize2H);
        e.hud8202Failed = failed2;
        e.shared8200Confirmed = e.cluster6wbConfirmed || e.cluster6waConfirmed;
        if (e.cluster6wbConfirmed) e.confirmedSharedProfile = hudstatus::Profile82_00_F20F30_6WB;
        else if (e.cluster6waConfirmed) e.confirmedSharedProfile = hudstatus::Profile82_00_F20F30_6WA;
        e.probeTimeout = timeout;
        e.lastConfirmed6WB = last6wb || e.cluster6wbConfirmed;
        return e;
    }
};

} // namespace hud
