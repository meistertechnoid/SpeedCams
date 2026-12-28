// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Pure output/profile resolution (no MOST calls). Tested on the host matrix.
#pragma once
#include "hud_profiles.hpp"

namespace hud {

struct Evidence {
    bool panelEnabled;
    int clusterType;          // display::Cluster* values
    int projection;           // display::Projection* values
    bool host8200;
    bool host8202;
    bool cluster6wbConfirmed; // probe/passive confirmation
    bool cluster6waConfirmed;
    bool clusterF15Confirmed;
    bool lastConfirmed6WB;    // remembered for "Только HUD" / cluster Off
    bool hud8202Confirmed;    // 82/02 confirmed as HUD (roles/size)
    bool hud8202Failed;       // explicit refusal / failed attempt
    bool shared8200Confirmed; // common 82/00 HUD confirmed
    bool shared8200Failed;
    int confirmedSharedProfile; // hudstatus::Profile id or None
    bool independentShared;   // both surfaces on 82/00 independently addressable
    bool probeTimeout;
    Evidence()
        : panelEnabled(true), clusterType(display::ClusterAuto), projection(display::ProjectionOff),
          host8200(false), host8202(false), cluster6wbConfirmed(false), cluster6waConfirmed(false),
          clusterF15Confirmed(false), lastConfirmed6WB(false), hud8202Confirmed(false),
          hud8202Failed(false), shared8200Confirmed(false), shared8200Failed(false),
          confirmedSharedProfile(hudstatus::ProfileNone), independentShared(false), probeTimeout(false) {}
};

struct Decision {
    int clusterProfile;
    int clusterState;
    int clusterReason;
    int hudProfile;
    int hudTerminal;
    int hudState;
    int hudReason;
    Decision()
        : clusterProfile(hudstatus::ProfileNone), clusterState(hudstatus::StateOff),
          clusterReason(hudstatus::ReasonNone), hudProfile(hudstatus::ProfileNone),
          hudTerminal(hudstatus::TerminalNone), hudState(hudstatus::StateOff),
          hudReason(hudstatus::ReasonNone) {}
};

inline void setCluster(Decision& d, int profile, int state, int reason = hudstatus::ReasonNone) {
    d.clusterProfile = profile; d.clusterState = state; d.clusterReason = reason;
}
inline void setHud(Decision& d, int profile, int terminal, int state, int reason = hudstatus::ReasonNone) {
    d.hudProfile = profile; d.hudTerminal = terminal; d.hudState = state; d.hudReason = reason;
}
inline int terminalOf(int profile) {
    if (profile == hudstatus::Profile82_02_HUD) return hudstatus::Terminal82_02;
    if (profile == hudstatus::Profile82_00_F20F30_6WA || profile == hudstatus::Profile82_00_F20F30_6WB ||
        profile == hudstatus::Profile82_00_F15) return hudstatus::Terminal82_00;
    return hudstatus::TerminalNone;
}

// Resolve the requested outputs according to the agreed matrix and the 6WB
// priority rule 82/02 -> shared 82/00 -> error. Pure and deterministic.
inline Decision resolve(const Evidence& e) {
    Decision d;
    if (!e.panelEnabled) {
        setCluster(d, hudstatus::ProfileNone, hudstatus::StateOff, hudstatus::ReasonPanelOff);
        setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateOff, hudstatus::ReasonPanelOff);
        return d;
    }

    // ---- cluster output ----
    if (e.clusterType == display::ClusterOff) {
        setCluster(d, hudstatus::ProfileNone, hudstatus::StateOff, hudstatus::ReasonUserOff);
    } else if (e.clusterType == display::Cluster6WB) {
        if (e.host8200) setCluster(d, hudstatus::Profile6WB, hudstatus::StateManual);
        else setCluster(d, hudstatus::Profile6WB, hudstatus::StateUnavailable, hudstatus::ReasonNoHost);
    } else if (e.clusterType == display::Cluster6WA) {
        if (!e.host8200) {
            setCluster(d, hudstatus::Profile6WA_F20F30, hudstatus::StateUnavailable, hudstatus::ReasonNoHost);
        } else if (e.clusterF15Confirmed) {
            setCluster(d, hudstatus::Profile6WA_F15, hudstatus::StateManual);
        } else {
            setCluster(d, hudstatus::Profile6WA_F20F30, hudstatus::StateManual);
        }
    } else { // Auto
        if (!e.host8200) {
            setCluster(d, hudstatus::ProfileNone, hudstatus::StateUnknown, hudstatus::ReasonNoHost);
        } else if (e.cluster6wbConfirmed) {
            setCluster(d, hudstatus::Profile6WB, hudstatus::StateDetected);
        } else if (e.clusterF15Confirmed) {
            setCluster(d, hudstatus::Profile6WA_F15, hudstatus::StateDetected);
        } else if (e.cluster6waConfirmed) {
            setCluster(d, hudstatus::Profile6WA_F20F30, hudstatus::StateDetected);
        } else if (e.probeTimeout) {
            setCluster(d, hudstatus::ProfileNone, hudstatus::StateUnknown, hudstatus::ReasonProbeTimeout);
        } else {
            setCluster(d, hudstatus::ProfileNone, hudstatus::StateSearching, hudstatus::ReasonProbePending);
        }
    }

    if (e.projection == display::ProjectionOff) {
        setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateOff, hudstatus::ReasonUserOff);
        return d;
    }

    const bool clusterActive = d.clusterProfile != hudstatus::ProfileNone &&
        d.clusterState != hudstatus::StateUnavailable && d.clusterState != hudstatus::StateUnknown;
    const bool clusterIs6wb = (e.clusterType == display::Cluster6WB) ||
        (e.clusterType == display::ClusterAuto && e.cluster6wbConfirmed) ||
        (e.clusterType == display::ClusterOff && e.lastConfirmed6WB &&
         !e.cluster6waConfirmed && !e.clusterF15Confirmed);
    const bool autoProjection = e.projection == display::ProjectionAuto;

    // F10/F15 manual on a 6WA/unknown cluster without a confirmed 82/02:
    // use the F15-compatible shared 82/00 layout.
    if (!clusterIs6wb && e.projection == display::ProjectionF10F15 &&
        !e.host8202 && d.clusterProfile == hudstatus::Profile6WA_F20F30 &&
        e.clusterType == display::Cluster6WA) {
        if (e.host8200 && !e.shared8200Failed) {
            setCluster(d, hudstatus::Profile6WA_F15, hudstatus::StateManual);
            setHud(d, hudstatus::Profile82_00_F15, hudstatus::Terminal82_00, hudstatus::StateManual);
        } else if (!e.host8200) {
            setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateUnavailable, hudstatus::ReasonNoHost);
        } else {
            setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateError, hudstatus::ReasonTerminalFailed);
        }
        return d;
    }

    // ---- 6WB projection rule ----
    if (clusterIs6wb) {
        int chosenProfile = hudstatus::ProfileNone;
        int chosenTerminal = hudstatus::TerminalNone;
        int state = autoProjection ? hudstatus::StateDetected : hudstatus::StateManual;
        bool haveChoice = false;

        // 1) separate 82/02 HUD (preferred)
        if (e.host8202 && !e.hud8202Failed) {
            if (e.hud8202Confirmed) {
                chosenProfile = hudstatus::Profile82_02_HUD;
                chosenTerminal = hudstatus::Terminal82_02;
                state = autoProjection ? hudstatus::StateDetected : hudstatus::StateManual;
                haveChoice = true;
            } else if (!autoProjection) {
                // Manual selection allows the base F10/F11 layout with a host present.
                chosenProfile = hudstatus::Profile82_02_HUD;
                chosenTerminal = hudstatus::Terminal82_02;
                state = hudstatus::StateManual;
                haveChoice = true;
            } else if (!e.probeTimeout) {
                setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateSearching, hudstatus::ReasonProbePending);
                return d;
            }
        }

        // 2) shared 82/00 fallback (F20/F30, 6WB handle map)
        if (!haveChoice) {
            const bool sharedUsable = e.host8200 && !e.shared8200Failed;
            if (sharedUsable && (e.shared8200Confirmed || !autoProjection)) {
                chosenProfile = hudstatus::Profile82_00_F20F30_6WB;
                chosenTerminal = hudstatus::Terminal82_00;
                state = (autoProjection && e.shared8200Confirmed) ? hudstatus::StateDetected : hudstatus::StateManual;
                haveChoice = true;
            }
        }

        if (!haveChoice) {
            if (e.hud8202Failed || e.shared8200Failed)
                setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateError, hudstatus::ReasonTerminalFailed);
            else if (autoProjection && e.host8200 && !e.probeTimeout)
                setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateSearching, hudstatus::ReasonProbePending);
            else
                setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateError, hudstatus::ReasonTerminalFailed);
            return d;
        }

        // Conflict on the common 82/00 terminal: cluster has priority unless both
        // surfaces are proven independently addressable.
        if (chosenTerminal == hudstatus::Terminal82_00 && clusterActive && !e.independentShared) {
            setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateUnavailable, hudstatus::ReasonConflict);
            return d;
        }
        setHud(d, chosenProfile, chosenTerminal, state);
        return d;
    }

    // ---- 6WA / unknown / cluster off projection ----
    if (e.projection == display::ProjectionF20F30) {
        if (!e.host8200) {
            setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateUnavailable, hudstatus::ReasonNoHost);
            return d;
        }
        if (d.clusterProfile == hudstatus::Profile6WA_F15) {
            setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateUnavailable, hudstatus::ReasonIncompatible);
            return d;
        }
        if (clusterActive && !e.independentShared) {
            setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateUnavailable, hudstatus::ReasonConflict);
            return d;
        }
        setHud(d, hudstatus::Profile82_00_F20F30_6WA, hudstatus::Terminal82_00, hudstatus::StateManual);
        return d;
    }

    if (e.projection == display::ProjectionF10F15) {
        if (e.host8202 && !e.hud8202Failed) {
            // Manual selection: the base F10/F11 layout is allowed with a host present.
            setHud(d, hudstatus::Profile82_02_HUD, hudstatus::Terminal82_02, hudstatus::StateManual);
            return d;
        }
        // No separate HUD: F15 layout on shared 82/00 (not with 6WB, not with
        // an incompatible active layout).
        if (!e.host8200) {
            setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateUnavailable, hudstatus::ReasonNoHost);
            return d;
        }
        if (d.clusterProfile == hudstatus::Profile6WA_F15) {
            // Same F15-compatible layout on 82/00.
            if (clusterActive && !e.independentShared) {
                setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateUnavailable, hudstatus::ReasonConflict);
            } else {
                setHud(d, hudstatus::Profile82_00_F15, hudstatus::Terminal82_00, hudstatus::StateManual);
            }
            return d;
        }
        if (clusterActive) {
            setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateUnavailable, hudstatus::ReasonConflict);
            return d;
        }
        setHud(d, hudstatus::Profile82_00_F15, hudstatus::Terminal82_00, hudstatus::StateManual);
        return d;
    }

    // Projection Auto on 6WA / unknown / cluster off.
    if (e.host8202 && e.hud8202Confirmed) {
        setHud(d, hudstatus::Profile82_02_HUD, hudstatus::Terminal82_02, hudstatus::StateDetected);
        return d;
    }
    if (e.host8202 && !e.hud8202Failed && !e.probeTimeout) {
        setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateSearching, hudstatus::ReasonProbePending);
        return d;
    }
    if (e.host8200 && !e.shared8200Failed && e.shared8200Confirmed) {
        int prof = e.confirmedSharedProfile;
        if (prof == hudstatus::ProfileNone) {
            if (d.clusterProfile == hudstatus::Profile6WA_F15) prof = hudstatus::Profile82_00_F15;
            else prof = hudstatus::Profile82_00_F20F30_6WA;
        }
        const int term = terminalOf(prof);
        if (term == hudstatus::Terminal82_00 && clusterActive && !e.independentShared) {
            setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateUnavailable, hudstatus::ReasonConflict);
        } else if (prof == hudstatus::Profile82_00_F15 && clusterActive &&
                   d.clusterProfile != hudstatus::Profile6WA_F15) {
            setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateUnavailable, hudstatus::ReasonIncompatible);
        } else {
            setHud(d, prof, term, hudstatus::StateDetected);
        }
        return d;
    }
    if (d.clusterProfile == hudstatus::Profile6WA_F20F30 || d.clusterProfile == hudstatus::Profile6WA_F15) {
        // Shared 82/00 is the cluster terminal here; the HUD cannot be added
        // without independent addressing evidence.
        if (e.host8200) {
            setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateUnavailable, hudstatus::ReasonConflict);
            return d;
        }
    }
    if (e.probeTimeout)
        setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateUnknown, hudstatus::ReasonProbeTimeout);
    else
        setHud(d, hudstatus::ProfileNone, hudstatus::TerminalNone, hudstatus::StateSearching, hudstatus::ReasonProbePending);
    return d;
}

} // namespace hud
