// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once
#include <stddef.h>

// Pure adaptive 6WB layout selection, shared by the daemon and host tests.
// It knows nothing of MOST: the caller passes the confirmed rights snapshot and
// gets the subset that may be drawn. Unconfirmed reserve areas (0x1D/0x1E, 0x35
// text) are never selected unless confirmedReserves explicitly lists them.
namespace display {

enum LayoutElement {
    ElemSign = 1,      // 0x18 / 0x19 speed-limit sign bitmap
    ElemType = 2,      // 0x1A camera type text only
    ElemDistance = 4,  // 0x1B number + 0x1C unit, always as a pair
    ElemIcon = 8,      // 0x1F / 0x20 vector camera icon
    ElemScale = 16,    // 0x23 / 0x24 approach scale
    ElemAll = 31
};

enum ClusterMode {
    ModeFree = 0,      // confirmed free main fields, also while navigation is active
    ModeAdaptive = 1,  // same as free plus only confirmed reserve fields
    ModePriority = 2   // priority takeover for the selected fields only
};

enum LayoutReason {
    ReasonNone = 0,
    ReasonInactive = 1u << 0,
    ReasonOffBySettings = 1u << 1,
    ReasonFreeOnly = 1u << 2,
    ReasonFieldBusy = 1u << 3,
    ReasonDistancePairBusy = 1u << 4,
    ReasonTakeover = 1u << 5,
    ReasonTakeoverFailed = 1u << 6,
    ReasonBackoff = 1u << 7
};

struct LayoutRequest {
    unsigned wanted;          // elements enabled by settings and current data
    int mode;                 // ClusterMode
    bool linkUp;
    bool navActive;           // factory navigation occupies the terminal
    unsigned sharedMask;      // confirmed ordinary right (including shared use with a route)
    unsigned ownedMask;       // confirmed priority right
    unsigned blockedMask;     // temporary prohibitions (indirect, preparing, unknown, backoff)
    unsigned backoffMask;     // groups paused by priority conflict backoff
    unsigned confirmedReserves; // verified reserve bits (0: none confirmed)
    bool takeoverOk;          // result of the last takeover request (diagnostic)
    LayoutRequest() : wanted(0), mode(ModeAdaptive), linkUp(false), navActive(false),
                      sharedMask(0), ownedMask(0), blockedMask(0), backoffMask(0),
                      confirmedReserves(0), takeoverOk(false) {}
};

struct LayoutResult {
    unsigned selected;
    unsigned skipped;
    unsigned reasons;
    unsigned needTakeover;
    LayoutResult() : selected(0), skipped(0), reasons(0), needTakeover(0) {}
};

inline LayoutResult chooseLayout(const LayoutRequest& r) {
    LayoutResult out;
    if (!r.linkUp) {
        out.skipped = r.wanted & ElemAll;
        out.reasons = ReasonInactive;
        return out;
    }
    const unsigned wanted = r.wanted & ElemAll;
    if (!wanted) {
        out.reasons = ReasonOffBySettings;
        return out;
    }
    // Unknown mode never claims reserved fields; behave as adaptive.
    const int mode = (r.mode == ModeFree || r.mode == ModePriority) ? r.mode : ModeAdaptive;
    const unsigned blocked = r.blockedMask & ElemAll;
    const unsigned backoff = r.backoffMask & ElemAll;
    unsigned rights = (r.sharedMask | r.ownedMask) & ElemAll;
    // Only the adaptive mode may use explicitly confirmed reserve bits; the
    // profile is 0 for 0.7.1, so these stay disabled by default.
    if (mode == ModeAdaptive)
        rights |= (r.confirmedReserves & ~blocked & ~r.ownedMask) & ElemAll;
    if (mode == ModePriority) {
        // Keep ordinary rights first; ask only for the missing unblocked groups.
        out.needTakeover = wanted & ~(rights | backoff) & ElemAll;
        // Soft blocks (unknown/indirect/foreign preparing) are cleared by a
        // successful takeover; backoff is not. needTakeover therefore excludes
        // all currently blocked bits, while a later snapshot can retry them.
    }
    out.selected = wanted & rights & ~blocked;
    out.skipped = wanted & ~out.selected;
    if (out.skipped & ElemDistance) {
        if (!(rights & ElemDistance) && !(blocked & ElemDistance))
            out.reasons |= ReasonDistancePairBusy;
        else
            out.reasons |= ReasonFieldBusy;
    }
    if (out.skipped & (ElemAll & ~ElemDistance)) out.reasons |= ReasonFieldBusy;
    if (out.needTakeover) out.reasons |= ReasonTakeover;
    if (out.skipped & backoff) out.reasons |= ReasonBackoff;
    if (mode == ModePriority && out.skipped && !out.needTakeover && r.takeoverOk == false)
        out.reasons |= ReasonTakeoverFailed;
    return out;
}

inline const char* clusterModeName(int mode) {
    switch (mode) {
        case ModeFree: return "free";
        case ModeAdaptive: return "adaptive";
        case ModePriority: return "priority";
        default: return "?";
    }
}

inline void formatElementMask(unsigned mask, char* out, size_t n) {
    if (!out || !n) return;
    size_t used = 0;
    const struct { unsigned bit; char ch; } items[] = {
        { ElemSign, 'S' }, { ElemType, 'T' }, { ElemDistance, 'D' },
        { ElemIcon, 'I' }, { ElemScale, 'B' }
    };
    for (unsigned i = 0; i < 5 && used + 1 < n; ++i)
        if (mask & items[i].bit) out[used++] = items[i].ch;
    out[used] = 0;
}

} // namespace display
