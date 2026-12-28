// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Daemon-side orchestration: one HudTerminal per MOST instance, profile
// resolution, single-writer session switching and status publication.
#pragma once
#include "hud_profiles.hpp"
#include "hud_resolve.hpp"
#include "hud_probe.hpp"
#include "compact_display.hpp"
#include "cluster/hud_terminal.hpp"
#include "most/client.hpp"
#include "../../rhmiapp/hud_status.hpp"
#include "../../rhmiapp/diagnostics.hpp"
#include "../cluster.hpp"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace hud {

class Runtime {
    HudTerminal term0_;
    HudTerminal term2_;
    CompactDisplay display0_;
    CompactDisplay display2_;
    ProbeState probe_;
    unsigned lastUpdateMs_;
    unsigned lastStatusMs_;
    unsigned generation_;
    bool published_;
    unsigned publishedKey_;
    bool lastConfirmed6WB_;
    int lastClusterType_;
    int lastProjection_;
    bool lastPanelEnabled_;
    bool hostsKnown_;
    bool host0_;
    bool host2_;
    bool probeSkipLogged_;
    void (*logHook_)(const char* line, void* user);
    void* logHookUser_;
    const char* statusFile_;

    int term0Mode_; // -1 unconfigured, 0 probe 0x1F, 1 probe 0x05, 2 6WB, >=100 profile id
    int term2Mode_; // -1 unconfigured, 0 probe, >=100 profile id
    unsigned term2ProbeStart_;
    bool term2ProbeActive_;
    bool active6WB_;
    int activeCompact0_; // profile id currently drawn on term0 (0 none)
    int activeCompact2_;
    bool lastDecisionValid_;
    Decision lastDecision_;

    void emitLog(const char* line) {
        if (!line) return;
        if (logHook_) { logHook_(line, logHookUser_); return; }
        scdiag::log("%s", line);
    }

    void logf(const char* fmt, ...) {
        char line[256];
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(line, sizeof(line), fmt, ap);
        va_end(ap);
        emitLog(line);
    }

    static void probeLog(const char* line, void* user) {
        Runtime* r = static_cast<Runtime*>(user);
        char buf[256];
        snprintf(buf, sizeof(buf), "HUD probe %s", line ? line : "");
        if (r) r->emitLog(buf);
        else scdiag::log("%s", buf);
    }

    static Config probeConfig(int instance, uint16_t handle, Runtime* owner = 0) {
        Config c;
        c.instance = (uint8_t)instance;
        c.handles.allow(handle);
        c.measureHandle = handle;
        c.measureForms = true;
        c.logLine = &Runtime::probeLog;
        c.logUser = owner;
        c.navFrame = -1;
        c.maxBatch = 4;
        c.maxInFlight = 2;
        c.logBatches = false;
        c.nativeBars = false;
        return c;
    }

    bool setTerm0(int mode, const Config& cfg) {
        if (term0Mode_ == mode) return true;
        // Clear the previous driver before replacing the Core configuration.
        if (active6WB_) {
            // caller is responsible for clearing cluster.update(empty) first
            active6WB_ = false;
        }
        if (activeCompact0_) { display0_.clear(); activeCompact0_ = 0; }
        term0_.waitIdle(100);
        if (!term0_.reconfigure(cfg)) return false;
        term0Mode_ = mode;
        return true;
    }
    bool setTerm2(int mode, const Config& cfg) {
        if (term2Mode_ == mode) return true;
        if (activeCompact2_) { display2_.clear(); activeCompact2_ = 0; }
        term2_.waitIdle(100);
        if (!term2_.reconfigure(cfg)) return false;
        term2Mode_ = mode;
        return true;
    }

    void publish(const Decision& d, const display::Settings& o, bool panelEnabled, unsigned now, int meas0W, int meas0H, int meas2W, int meas2H) {
        hudstatus::State s;
        s.stamp = now;
        s.generation = generation_;
        s.panelEnabled = panelEnabled ? 1 : 0;
        s.selCluster = (int)o.v[display::ClusterType];
        s.selProjection = (int)o.v[display::ProjectionProfile];
        s.clusterProfile = d.clusterProfile;
        s.clusterState = d.clusterState;
        s.clusterReason = d.clusterReason;
        s.hudProfile = d.hudProfile;
        s.hudTerminal = d.hudTerminal;
        s.hudState = d.hudState;
        s.hudReason = d.hudReason;
        if (d.clusterProfile == hudstatus::Profile6WB) {
            s.clusterW = meas0W > 0 ? meas0W : 221;
            s.clusterH = meas0H > 0 ? meas0H : 158;
        } else if (isClusterProfile(d.clusterProfile)) {
            const Profile& p = fittedProfile(d.clusterProfile, meas0W, meas0H);
            s.clusterW = p.canvas.x1 - p.canvas.x0 + 1;
            s.clusterH = p.canvas.y1 - p.canvas.y0 + 1;
        }
        if (d.hudProfile != hudstatus::ProfileNone) {
            const Profile& p = fittedProfile(d.hudProfile, d.hudTerminal == hudstatus::Terminal82_02 ? meas2W : meas0W,
                                             d.hudTerminal == hudstatus::Terminal82_02 ? meas2H : meas0H);
            s.hudW = p.canvas.x1 - p.canvas.x0 + 1;
            s.hudH = p.canvas.y1 - p.canvas.y0 + 1;
        }
        const unsigned key = (unsigned)d.clusterProfile ^ ((unsigned)d.hudProfile << 8) ^
            ((unsigned)d.clusterState << 16) ^ ((unsigned)d.hudState << 20) ^
            ((unsigned)d.hudTerminal << 24) ^ ((unsigned)o.v[display::ClusterType] << 26) ^
            ((unsigned)o.v[display::ProjectionProfile] << 28) ^
            (panelEnabled ? 0x10000000u : 0u);
        if (published_ && key == publishedKey_ && now - lastStatusMs_ < 1000) return;
        published_ = true;
        publishedKey_ = key;
        lastStatusMs_ = now;
        char line[192];
        hudstatus::format(line, sizeof(line), s);
        hudstatus::writeFile(statusFile_, line);
    }

public:
    Runtime()
        : term0_(probeConfig(0, 0x1f, this)), term2_(probeConfig(2, 0x1f, this)),
          lastUpdateMs_(0), lastStatusMs_(0), generation_(1), published_(false), publishedKey_(0),
          lastConfirmed6WB_(false), lastClusterType_(-1), lastProjection_(-1), lastPanelEnabled_(false),
          hostsKnown_(false), host0_(false), host2_(false), probeSkipLogged_(false),
          logHook_(0), logHookUser_(0), statusFile_(hudstatus::file),
          term0Mode_(-1), term2Mode_(-1), term2ProbeStart_(0), term2ProbeActive_(false),
          active6WB_(false), activeCompact0_(0), activeCompact2_(0), lastDecisionValid_(false) {}

    HudTerminal& term0() { return term0_; }
    HudTerminal& term2() { return term2_; }
    void setLogHook(void (*hook)(const char* line, void* user), void* user) {
        logHook_ = hook;
        logHookUser_ = user;
    }
    void setStatusFile(const char* path) {
        statusFile_ = path ? path : hudstatus::file;
    }

    bool attach(nbt::most::Client& c) {
        const bool a = term0_.attach(c, true);
        const bool b = term2_.attach(c, true);
        return a && b;
    }
    bool start() {
        const bool a = term0_.start();
        const bool b = term2_.start();
        return a && b;
    }

    void clearAll(display::Cluster& cluster) {
        if (active6WB_) {
            cluster.update(nbt::cameras::Alert(), 0, display::ModeAdaptive);
            cluster.resetExternal();
            active6WB_ = false;
        }
        if (activeCompact0_) { display0_.clear(); activeCompact0_ = 0; }
        if (activeCompact2_) { display2_.clear(); activeCompact2_ = 0; }
    }

    void close(display::Cluster& cluster) {
        clearAll(cluster);
        term0_.waitIdle(200);
        term2_.waitIdle(200);
        term0_.stop();
        term2_.stop();
        remove(statusFile_);
    }

    // Drive both outputs for one daemon loop iteration.
    void update(nbt::cameras::Alert a, int bits, const display::Settings& o, bool panelEnabled,
                display::Cluster& cluster, unsigned now, bool warning) {
        (void)warning;
        lastUpdateMs_ = now;
        const bool h0 = term0_.listHost() != 0;
        const bool h2 = term2_.listHost() != 0;
        if (!hostsKnown_ || h0 != host0_ || h2 != host2_) {
            hostsKnown_ = true; host0_ = h0; host2_ = h2;
            probe_.setHosts(h0, h2, now);
            lastConfirmed6WB_ = false;
            term0Mode_ = -1; term2Mode_ = -1;
            term2ProbeActive_ = false;
            probeSkipLogged_ = false;
            generation_++;
        }
        if ((int)o.v[display::ClusterType] != lastClusterType_ ||
            (int)o.v[display::ProjectionProfile] != lastProjection_ ||
            panelEnabled != lastPanelEnabled_) {
            lastClusterType_ = (int)o.v[display::ClusterType];
            lastProjection_ = (int)o.v[display::ProjectionProfile];
            lastPanelEnabled_ = panelEnabled;
            probe_.reset(now);
            if (term0Mode_ == 0 || term0Mode_ == 1) term0Mode_ = -1;
            if (term2Mode_ == 0) term2Mode_ = -1;
            term2ProbeActive_ = false;
            probeSkipLogged_ = false;
            generation_++;
        }
        if (!panelEnabled) {
            // Master switch off: cancel both outputs, keep saved selections.
            if (active6WB_) { cluster.update(nbt::cameras::Alert(), 0, display::ModeAdaptive); cluster.resetExternal(); active6WB_ = false; }
            if (activeCompact0_) { display0_.clear(); activeCompact0_ = 0; }
            if (activeCompact2_) { display2_.clear(); activeCompact2_ = 0; }
            Decision d;
            d.clusterProfile = hudstatus::ProfileNone; d.clusterState = hudstatus::StateOff; d.clusterReason = hudstatus::ReasonPanelOff;
            d.hudProfile = hudstatus::ProfileNone; d.hudTerminal = hudstatus::TerminalNone; d.hudState = hudstatus::StateOff; d.hudReason = hudstatus::ReasonPanelOff;
            publish(d, o, false, now, 0, 0, 0, 0);
            lastDecision_ = d; lastDecisionValid_ = true;
            return;
        }

        // ---- passive/read-only profile probing (no drawing commands) ----
        const int clusterType = (int)o.v[display::ClusterType];
        const int projection = (int)o.v[display::ProjectionProfile];
        if (clusterType == display::ClusterAuto) {
            if (h0 && !probe_.timeout && probe_.phase < 3) {
                probeSkipLogged_ = false;
                if (probe_.phase == 0) {
                    if (term0Mode_ != 0) {
                        if (setTerm0(0, probeConfig(0, 0x1f, this)))
                            logf("HUD probe start inst=0 handle=0x1F host=%04X", term0_.listHost());
                    }
                    int w = 0, h = 0;
                    if (term0_.measuredSize(w, h) && w > 0 && h > 0) {
                        const int kind = classify8200(w, h, true);
                        if (probe_.onMeasure0(w, h, true)) {
                            if (kind == Probe6WB) lastConfirmed6WB_ = true;
                            logf("HUD probe answer inst=0 handle=0x1F size=%dx%d kind=%s",
                                        w, h, kind == Probe6WB ? "6WB" : "?");
                        } else {
                            logf("HUD probe answer inst=0 handle=0x1F size=%dx%d kind=unknown -> handle 0x05", w, h);
                            probe_.advance(now);
                        }
                    } else if (term0_.measureRefused()) {
                        logf("HUD probe answer inst=0 handle=0x1F refused -> handle 0x05");
                        probe_.advance(now);
                    }
                } else if (probe_.phase == 1) {
                    if (term0Mode_ != 1) {
                        if (setTerm0(1, probeConfig(0, 0x05, this)))
                            logf("HUD probe start inst=0 handle=0x05 host=%04X", term0_.listHost());
                    }
                    int w = 0, h = 0;
                    if (term0_.measuredSize(w, h) && w > 0 && h > 0) {
                        const int kind = classify8200(w, h, false);
                        if (probe_.onMeasure0(w, h, false)) {
                            logf("HUD probe answer inst=0 handle=0x05 size=%dx%d kind=%s",
                                        w, h, kind == Probe6WA ? "6WA" : "?");
                        } else {
                            logf("HUD probe answer inst=0 handle=0x05 size=%dx%d kind=unknown", w, h);
                            probe_.fail(now);
                        }
                    } else if (term0_.measureRefused()) {
                        logf("HUD probe answer inst=0 handle=0x05 refused");
                        probe_.fail(now);
                    }
                }
                const int beforePhase = probe_.phase;
                const bool beforeTimeout = probe_.timeout;
                if (probe_.phase < 3) probe_.tick(now);
                if (beforePhase == 0 && probe_.phase == 1 && !probe_.timeout)
                    logf("HUD probe timeout inst=0 handle=0x1F -> handle 0x05");
                if (!beforeTimeout && probe_.timeout)
                    logf("HUD probe timeout inst=0 handle=0x05");
            } else if (!h0 && term0_.status() == nbt::hudterm::kNavActive) {
                if (!probeSkipLogged_) {
                    logf("HUD probe skipped inst=0 reason=nav-active");
                    probeSkipLogged_ = true;
                }
            }
        } else if (clusterType == display::Cluster6WB && h0) {
            // Do not treat manual selection as probe confirmation.
            if (probe_.lastSize0W == 221 && probe_.lastSize0H == 158) lastConfirmed6WB_ = true;
        }

        // 82/02 is probed only when it may be a HUD (Auto projection or 6WB rule).
        const bool clusterIs6wb = clusterType == display::Cluster6WB ||
            (clusterType == display::ClusterAuto && probe_.cluster6wbConfirmed()) ||
            (clusterType == display::ClusterOff && lastConfirmed6WB_ && !probe_.cluster6waConfirmed());
        const bool need82Signal = projection != display::ProjectionOff && (projection == display::ProjectionAuto || clusterIs6wb);
        if (h2 && need82Signal && !probe_.hud8202Confirmed() && !probe_.failed2) {
            if (!term2ProbeActive_) {
                if (setTerm2(0, probeConfig(2, 0x1f, this))) {
                    term2ProbeStart_ = now;
                    term2ProbeActive_ = true;
                    logf("HUD probe start inst=2 handle=0x1F host=%04X", term2_.listHost());
                }
            }
            int w = 0, h = 0;
            if (term2_.measuredSize(w, h) && classify8202(w, h)) {
                probe_.onMeasure2(w, h);
                term2ProbeActive_ = false;
                logf("HUD probe answer inst=2 handle=0x1F size=%dx%d kind=82/02", w, h);
            } else if (term2ProbeActive_ && term2_.measureRefused()) {
                probe_.onFailed2();
                term2ProbeActive_ = false;
                logf("HUD probe refused inst=2 handle=0x1F");
            } else if (term2ProbeActive_ && now >= term2ProbeStart_ + ProbeTiming::kPrimaryMs) {
                probe_.onFailed2();
                term2ProbeActive_ = false;
                logf("HUD probe timeout inst=2 handle=0x1F");
            }
        }

        Evidence e = probe_.evidence(panelEnabled, clusterType, projection, lastConfirmed6WB_);
        e.host8200 = h0; e.host8202 = h2;
        if (clusterType == display::Cluster6WA) {
            e.host8200 = h0;
            e.cluster6waConfirmed = false;
        }
        // Manual 6WB/6WA projection layouts that do not need measurement:
        if (projection == display::ProjectionF10F15 && h2 && !probe_.failed2) e.host8202 = true;
        if (clusterType == display::Cluster6WA && h0) e.shared8200Confirmed = true;
        if (clusterType == display::Cluster6WB && h0) e.shared8200Confirmed = true;
        Decision d = resolve(e);

        // ---- apply cluster output ----
        const int cprof = d.clusterProfile;
        if (cprof == hudstatus::Profile6WB) {
            if (activeCompact0_) { display0_.clear(); activeCompact0_ = 0; }
            if (term0Mode_ != 2) {
                if (setTerm0(2, display::config())) {
                    cluster.resetExternal();
                    cluster.start();
                }
            }
            if (term0Mode_ == 2) {
                active6WB_ = true;
                cluster.update(a, bits, (int)o.v[display::Mode], o.v[display::TypeScroll] != 0);
            }
        } else if (isClusterProfile(cprof)) {
            if (active6WB_) {
                cluster.update(nbt::cameras::Alert(), 0, display::ModeAdaptive);
                cluster.resetExternal();
                active6WB_ = false;
            }
            // Reserve term0 for shared projection if it is the only output.
            int pId = cprof;
            int mode = 100 + pId;
            if (term0Mode_ != mode) {
                if (setTerm0(mode, configFor(profile(pId)))) {
                    display0_.setProfile(pId, probe_.lastSize0W, probe_.lastSize0H);
                }
            }
            if (term0Mode_ == mode) {
                display0_.update(a, (unsigned)bits, false);
                activeCompact0_ = pId;
            }
        } else if (d.hudTerminal == hudstatus::Terminal82_00 && d.hudProfile != hudstatus::ProfileNone) {
            if (active6WB_) {
                cluster.update(nbt::cameras::Alert(), 0, display::ModeAdaptive);
                cluster.resetExternal();
                active6WB_ = false;
            }
            const int pId = d.hudProfile;
            const int mode = 100 + pId;
            if (term0Mode_ != mode) {
                if (setTerm0(mode, configFor(profile(pId)))) {
                    display0_.setProfile(pId, probe_.lastSize0W, probe_.lastSize0H);
                }
            }
            if (term0Mode_ == mode) {
                display0_.update(a, (unsigned)bits, false);
                activeCompact0_ = pId;
            }
        } else {
            if (active6WB_) {
                cluster.update(nbt::cameras::Alert(), 0, display::ModeAdaptive);
                cluster.resetExternal();
                active6WB_ = false;
            }
            if (activeCompact0_) { display0_.clear(); activeCompact0_ = 0; }
        }

        // ---- apply 82/02 projection ----
        if (d.hudTerminal == hudstatus::Terminal82_02 && d.hudProfile == hudstatus::Profile82_02_HUD) {
            const int pId = d.hudProfile;
            const int mode = 100 + pId;
            if (term2Mode_ != mode) {
                if (setTerm2(mode, configFor(profile(pId)))) {
                    display2_.setProfile(pId, probe_.lastSize2W, probe_.lastSize2H);
                }
            }
            if (term2Mode_ == mode) {
                display2_.update(a, (unsigned)bits, false);
                activeCompact2_ = pId;
            }
        } else {
            if (activeCompact2_) { display2_.clear(); activeCompact2_ = 0; }
        }

        if (!lastDecisionValid_ || memcmp(&d, &lastDecision_, sizeof(Decision)) != 0) {
            lastDecision_ = d; lastDecisionValid_ = true; generation_++;
            logf("HUD decision cluster=%s/%s hud=%s/%s term=%d gen=%u",
                        hudstatus::profileName(d.clusterProfile), hudstatus::stateName(d.clusterState),
                        hudstatus::profileName(d.hudProfile), hudstatus::stateName(d.hudState),
                        d.hudTerminal, generation_);
        }
        publish(d, o, true, now, probe_.lastSize0W, probe_.lastSize0H, probe_.lastSize2W, probe_.lastSize2H);
    }
};

} // namespace hud
