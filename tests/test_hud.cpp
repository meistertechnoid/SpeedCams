// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Host tests for the 6WA/HUD profile resolver, status snapshot and compact driver.
#include "pill.hpp"
#include "hud/hud_runtime.hpp"
#include "hud/hud_probe.hpp"
#include "hud/compact_display.hpp"
#include "hud_status.hpp"
#include "fake_dsi_client.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>

using namespace hud;
using hudstatus::Profile6WB;
using hudstatus::Profile6WA_F20F30;
using hudstatus::Profile6WA_F15;
using hudstatus::Profile82_00_F20F30_6WA;
using hudstatus::Profile82_00_F20F30_6WB;
using hudstatus::Profile82_02_HUD;
using hudstatus::Profile82_00_F15;

struct RecordingPort : public nbt::hudterm::Port {
    std::vector<nbt::hudterm::Batch> batches;
    nbt::hudterm::SubmitResult submit(const nbt::hudterm::Batch& b) {
        batches.push_back(b);
        return nbt::hudterm::kQueued;
    }
    nbt::hudterm::Status status() const { return nbt::hudterm::kReady; }
    uint32_t epoch() const { return 1; }
    bool waiting(int) const { return false; }
    void reset() {}
    bool waitIdle(uint32_t) { return true; }
};

static bool hasCall(const nbt::hudterm::Batch& b, uint16_t fkt, uint16_t handle, const char* text = 0) {
    for (size_t i = 0; i < b.calls.size(); ++i) {
        const nbt::hudterm::Call& c = b.calls[i];
        if (c.fkt != fkt) continue;
        if (c.payload.size() < 2 || nbt::hudterm::rdBe16(&c.payload[0]) != handle) continue;
        if (text) {
            if (c.fkt != nbt::hudterm::kTextareaSetText) continue;
            const nbt::hudterm::Call& cc = c;
            const std::string got = nbt::hudterm::decodeText(&cc.payload[0], cc.payload.size());
            if (got != text) continue;
        }
        return true;
    }
    return false;
}

static bool hasPolygonOn(const nbt::hudterm::Batch& b, uint16_t handle) {
    for (size_t i = 0; i < b.calls.size(); ++i)
        if (b.calls[i].fkt == nbt::hudterm::kAddPolygon && b.calls[i].handle() == handle) return true;
    return false;
}

static bool allHandlesAllowed(const nbt::hudterm::Batch& b, const nbt::hudterm::HandleSet& allowed) {
    for (size_t i = 0; i < b.calls.size(); ++i)
        if (!nbt::hudterm::callOk(b.calls[i], allowed)) return false;
    return true;
}

static void testStatus() {
    hudstatus::State s;
    s.stamp = 1000; s.generation = 7; s.panelEnabled = 1;
    s.selCluster = display::Cluster6WA; s.selProjection = display::ProjectionF10F15;
    s.clusterProfile = Profile6WA_F20F30; s.clusterState = hudstatus::StateManual; s.clusterReason = hudstatus::ReasonNone;
    s.clusterW = 199; s.clusterH = 129;
    s.hudProfile = Profile82_02_HUD; s.hudTerminal = hudstatus::Terminal82_02;
    s.hudState = hudstatus::StateDetected; s.hudReason = hudstatus::ReasonNone;
    s.hudW = 120; s.hudH = 72;
    char line[192];
    hudstatus::format(line, sizeof(line), s);
    hudstatus::State out;
    unsigned ver = 0;
    assert(hudstatus::parseLine(line, out, ver));
    assert(ver == hudstatus::version);
    assert(out.stamp == 1000 && out.generation == 7 && out.panelEnabled == 1);
    assert(out.selCluster == display::Cluster6WA && out.selProjection == display::ProjectionF10F15);
    assert(out.clusterProfile == Profile6WA_F20F30 && out.clusterState == hudstatus::StateManual);
    assert(out.hudProfile == Profile82_02_HUD && out.hudTerminal == hudstatus::Terminal82_02);
    assert(out.hudState == hudstatus::StateDetected && out.hudW == 120 && out.hudH == 72);
    // Version mismatch and truncated lines are rejected.
    char bad[192];
    strcpy(bad, line); bad[5] = '9';
    assert(!hudstatus::parseLine(bad, out, ver));
    strcpy(bad, line); const size_t n = strlen(bad); bad[n > 10 ? n - 10 : 0] = 0;
    assert(!hudstatus::parseLine(bad, out, ver));
    // Freshness and atomic file round-trip.
    const char* path = "build/test-hud-status.txt";
    remove(path);
    assert(!hudstatus::readFile(path, out, 1000));
    assert(hudstatus::writeFile(path, line));
    assert(hudstatus::readFile(path, out, 2000));
    assert(out.generation == 7);
    assert(!hudstatus::readFile(path, out, 1001 + hudstatus::maxAgeMs));
    remove(path);
    remove("build/test-hud-status.txt.new");
}

static void testProfiles() {
    const Profile& p = profile(Profile6WA_F20F30);
    assert(p.frame == 1 && p.street == 2 && p.distance == 3 && p.unit == 4 && p.bufA == 5 && p.bufB == 6);
    Profile fitted = fittedProfile(Profile6WA_F20F30, 126, 77);
    assert(fitted.canvas.x1 == 125 && fitted.canvas.y1 == 76);
    assert(fitted.glyph.x0 == 37 && fitted.glyph.y0 == 23 && fitted.glyph.x1 == 82 && fitted.glyph.y1 == 68);
    fitted = fittedProfile(Profile6WA_F20F30, 176, 126);
    assert(fitted.glyph.x0 == 52 && fitted.glyph.y0 == 38 && fitted.glyph.x1 == 115 && fitted.glyph.y1 == 111);
    const Profile& f15 = profile(Profile6WA_F15);
    assert(f15.frame == 0x01 && f15.street == 0x0c && f15.distance == 0x10 && f15.unit == 0x0d);
    assert(f15.bufA == 0x04 && f15.bufB == 0x05 && f15.singlePicture && f15.scaleHandle == 0x13);
    assert(f15.glyph.x0 == 35 && f15.glyph.y0 == 20 && f15.glyph.x1 == 136 && f15.glyph.y1 == 110);
    const Profile& hud = profile(Profile82_02_HUD);
    assert(hud.instance == 2 && hud.frame == 0x17 && hud.bufA == 0x1f && hud.bufB == 0x20);
    assert(hud.street == 0x1a && hud.distance == 0x1b && hud.unit == 0);
    const Profile& wb = profile(Profile82_00_F20F30_6WB);
    assert(wb.frame == 0x17 && wb.bufA == 0x1f && wb.bufB == 0x20 && wb.street == 0x1a);
    nbt::hudterm::Config c = configFor(p);
    assert(c.instance == 0 && c.handles.has(1) && c.handles.has(6) && !c.handles.has(0x35));
    c = configFor(hud);
    assert(c.instance == 2 && c.handles.has(0x17) && c.handles.has(0x1f) && c.handles.has(0x1b));
}

static Evidence baseEvidence() {
    Evidence e;
    e.panelEnabled = true;
    e.host8200 = true;
    e.clusterType = display::Cluster6WB;
    e.projection = display::ProjectionOff;
    return e;
}

static void testResolver() {
    // Master switch off always disables both outputs.
    {
        Evidence e = baseEvidence(); e.panelEnabled = false;
        Decision d = resolve(e);
        assert(d.clusterState == hudstatus::StateOff && d.hudState == hudstatus::StateOff);
        assert(d.clusterReason == hudstatus::ReasonPanelOff && d.hudReason == hudstatus::ReasonPanelOff);
    }
    // Manual 6WB without projection keeps the 0.7.13 profile.
    {
        Evidence e = baseEvidence();
        Decision d = resolve(e);
        assert(d.clusterProfile == Profile6WB && d.clusterState == hudstatus::StateManual);
        assert(d.hudProfile == hudstatus::ProfileNone && d.hudState == hudstatus::StateOff);
    }
    // Auto cluster unknown is silent until confirmed.
    {
        Evidence e = baseEvidence(); e.clusterType = display::ClusterAuto;
        Decision d = resolve(e);
        assert(d.clusterProfile == hudstatus::ProfileNone && d.clusterState == hudstatus::StateSearching);
        e.probeTimeout = true;
        d = resolve(e);
        assert(d.clusterProfile == hudstatus::ProfileNone && d.clusterState == hudstatus::StateUnknown &&
               d.clusterReason == hudstatus::ReasonProbeTimeout);
        e.probeTimeout = false; e.cluster6wbConfirmed = true;
        d = resolve(e);
        assert(d.clusterProfile == Profile6WB && d.clusterState == hudstatus::StateDetected);
        e.cluster6wbConfirmed = false; e.cluster6waConfirmed = true;
        d = resolve(e);
        assert(d.clusterProfile == Profile6WA_F20F30 && d.clusterState == hudstatus::StateDetected);
    }
    // 6WB rule: separate 82/02 first, then shared 82/00, then error.
    {
        Evidence e = baseEvidence();
        e.projection = display::ProjectionF20F30;
        e.host8202 = true; e.hud8202Confirmed = true;
        Decision d = resolve(e);
        assert(d.hudProfile == Profile82_02_HUD && d.hudTerminal == hudstatus::Terminal82_02 &&
               d.hudState == hudstatus::StateManual);
        e.host8202 = false; e.hud8202Confirmed = false;
        e.host8200 = true; e.shared8200Confirmed = true;
        d = resolve(e);
        // Cluster 6WB is active on the same terminal and independence is unproven.
        assert(d.hudProfile == hudstatus::ProfileNone && d.hudState == hudstatus::StateUnavailable &&
               d.hudReason == hudstatus::ReasonConflict);
        e.independentShared = true;
        d = resolve(e);
        assert(d.hudProfile == Profile82_00_F20F30_6WB && d.hudState == hudstatus::StateManual);
        e.independentShared = false;
        e.hud8202Failed = true; e.shared8200Failed = true;
        d = resolve(e);
        assert(d.hudProfile == hudstatus::ProfileNone && d.hudState == hudstatus::StateError &&
               d.hudReason == hudstatus::ReasonTerminalFailed);
    }
    // 6WB + Auto projection probes 82/02 first, then falls back after failure.
    {
        Evidence e = baseEvidence();
        e.projection = display::ProjectionAuto;
        e.host8202 = true;
        Decision d = resolve(e);
        assert(d.hudState == hudstatus::StateSearching);
        e.hud8202Failed = true; e.shared8200Confirmed = true; e.independentShared = true;
        d = resolve(e);
        assert(d.hudProfile == Profile82_00_F20F30_6WB && d.hudState == hudstatus::StateDetected);
    }
    // Только HUD on confirmed 6WB: shared 82/00 allowed, F15 never used.
    {
        Evidence e = baseEvidence();
        e.clusterType = display::ClusterOff;
        e.lastConfirmed6WB = true;
        e.projection = display::ProjectionF10F15;
        e.host8202 = false;
        e.shared8200Confirmed = true;
        Decision d = resolve(e);
        assert(d.clusterProfile == hudstatus::ProfileNone && d.clusterState == hudstatus::StateOff);
        assert(d.hudProfile == Profile82_00_F20F30_6WB && d.hudTerminal == hudstatus::Terminal82_00);
    }
    // 6WA + manual F10/F15 without 82/02 switches to the F15-compatible layout.
    {
        Evidence e = baseEvidence();
        e.clusterType = display::Cluster6WA;
        e.projection = display::ProjectionF10F15;
        e.host8202 = false; e.host8200 = true;
        Decision d = resolve(e);
        assert(d.clusterProfile == Profile6WA_F15 && d.clusterState == hudstatus::StateManual);
        assert(d.hudProfile == Profile82_00_F15 && d.hudTerminal == hudstatus::Terminal82_00);
    }
    // 6WA + F10/F15 with 82/02 uses separate HUD in parallel.
    {
        Evidence e = baseEvidence();
        e.clusterType = display::Cluster6WA;
        e.projection = display::ProjectionF10F15;
        e.host8202 = true; e.hud8202Confirmed = true;
        Decision d = resolve(e);
        assert(d.clusterProfile == Profile6WA_F20F30 && d.hudProfile == Profile82_02_HUD &&
               d.hudTerminal == hudstatus::Terminal82_02);
    }
    // Common-terminal conflict preserves the cluster output.
    {
        Evidence e = baseEvidence();
        e.clusterType = display::Cluster6WA;
        e.projection = display::ProjectionF20F30;
        e.host8200 = true;
        Decision d = resolve(e);
        assert(d.clusterProfile == Profile6WA_F20F30 && d.hudState == hudstatus::StateUnavailable &&
               d.hudReason == hudstatus::ReasonConflict);
        e.clusterType = display::ClusterOff;
        d = resolve(e);
        assert(d.hudProfile == Profile82_00_F20F30_6WA && d.hudState == hudstatus::StateManual);
    }
    // 6WA Auto waits for confirmed separate HUD or confirmed shared roles.
    {
        Evidence e = baseEvidence();
        e.clusterType = display::Cluster6WA;
        e.projection = display::ProjectionAuto;
        e.host8202 = true;
        Decision d = resolve(e);
        assert(d.hudState == hudstatus::StateSearching);
        e.hud8202Confirmed = true;
        d = resolve(e);
        assert(d.hudProfile == Profile82_02_HUD && d.hudState == hudstatus::StateDetected);
        e.host8202 = false; e.hud8202Confirmed = false; e.hud8202Failed = true;
        e.shared8200Confirmed = true;
        d = resolve(e);
        assert(d.hudState == hudstatus::StateUnavailable && d.hudReason == hudstatus::ReasonConflict);
        e.clusterType = display::ClusterOff; e.lastConfirmed6WB = false;
        e.shared8200Confirmed = true; e.confirmedSharedProfile = Profile82_00_F20F30_6WA;
        d = resolve(e);
        assert(d.hudProfile == Profile82_00_F20F30_6WA && d.hudState == hudstatus::StateDetected);
    }
    // Off projection never creates a HUD output for any cluster choice.
    for (int ct = 0; ct <= 3; ++ct) {
        Evidence e = baseEvidence(); e.clusterType = ct; e.projection = display::ProjectionOff;
        Decision d = resolve(e);
        assert(d.hudProfile == hudstatus::ProfileNone && d.hudState == hudstatus::StateOff);
    }
}

static void testProbe() {
    assert(classify8200(221, 158, true) == Probe6WB);
    assert(classify8200(221, 158, false) == ProbeUnknown);
    assert(classify8200(126, 126, true) == ProbeUnknown); // F10 anomaly is not 6WA
    assert(classify8200(126, 77, false) == Probe6WA);
    assert(classify8200(176, 126, false) == Probe6WA);
    assert(classify8200(199, 129, false) == Probe6WA);
    assert(classify8202(120, 72) && !classify8202(0, 0));
    ProbeState p;
    p.setHosts(true, false, 100);
    assert(!p.timeout && p.phase == 0);
    p.tick(100 + ProbeTiming::kPrimaryMs);
    assert(p.phase == 1);
    assert(p.onMeasure0(126, 77, false) && p.cluster6waConfirmed());
    // Reset and resolve 6WB.
    p.reset(200);
    assert(p.onMeasure0(221, 158, true) && p.cluster6wbConfirmed());
    p.timeout = false;
    ProbeState q;
    q.setHosts(true, true, 0);
    q.reset(10);
    q.tick(10 + ProbeTiming::kPrimaryMs);
    q.tick(10 + 2 * ProbeTiming::kPrimaryMs);
    assert(q.timeout);
    assert(q.onMeasure2(120, 72) && q.hud8202Confirmed());
    q.onFailed2();
    assert(q.failed2);
    // Early phase transitions on a refused/unknown handle answer.
    ProbeState r;
    r.setHosts(true, false, 0);
    r.advance(50);
    assert(r.phase == 1 && !r.timeout);
    r.fail(60);
    assert(r.phase == 3 && r.timeout);
    r.reset(100);
    assert(r.phase == 0 && !r.timeout);
}

// ---- Runtime probe integration over a real most::Client and the fake DSI ----

struct ProbeCapture : public std::vector<std::string> {};
static void captureProbeLine(const char* line, void* user) {
    if (line) static_cast<ProbeCapture*>(user)->push_back(line);
}
static bool probeLogged(const ProbeCapture& cap, const char* part) {
    for (size_t i = 0; i < cap.size(); ++i)
        if (cap[i].find(part) != std::string::npos) return true;
    return false;
}

static void deliverFakeMessage(const nbt::most::Msg& m) {
    std::vector<uint8_t> f = nbt::most::buildMessage(m);
    fake_dsi::data(nbt::most::kInfoMessage, &f[0], (uint32_t)f.size());
}

static void setupProbeClient(nbt::most::Client& client, hud::Runtime& rt, uint16_t host, uint16_t self) {
    fake_dsi::reset();
    assert(rt.attach(client));
    assert(client.start("T"));
    assert(rt.start());
    fake_dsi::attach();
    std::vector<uint8_t> resp;
    nbt::most::putLe32(resp, 77);
    nbt::most::putLe16(resp, self);
    fake_dsi::data(nbt::most::kInfoClientResponse, &resp[0], (uint32_t)resp.size());
    std::vector<uint8_t> reg;
    nbt::most::putLe32(reg, 1);
    nbt::most::putLe16(reg, host);
    nbt::most::putLe16(reg, nbt::most::registryKey(0x82, 0));
    fake_dsi::data(nbt::most::kAttrRegistry, &reg[0], (uint32_t)reg.size());
    assert(rt.term0().status() == nbt::hudterm::kReady);
}

struct HudRequest {
    bool found;
    uint32_t tag;
    uint32_t txType;
    uint16_t src, dst;
    std::vector<uint8_t> data;
    HudRequest() : found(false), tag(0), txType(0), src(0), dst(0) {}
};

static HudRequest waitHudRequest(size_t& from, uint16_t handle, uint8_t inst = 0) {
    HudRequest out;
    for (int tries = 0; tries < 500 && !out.found; ++tries) {
        std::vector<fake_dsi::Call> calls = fake_dsi::snapshot();
        for (size_t i = from; i < calls.size(); ++i) {
            if (calls[i].kind != fake_dsi::Call::kRequest || calls[i].id != nbt::most::kReqProcessMessage ||
                calls[i].payload.size() <= 4) continue;
            nbt::most::View v;
            if (!nbt::most::parseView(&calls[i].payload[4], calls[i].payload.size() - 4, v)) continue;
            if (v.fblock != 0x82 || v.inst != inst || v.fkt != nbt::hudterm::kGetSize || v.len < 2) continue;
            if ((uint16_t)((v.data[0] << 8) | v.data[1]) != handle) continue;
            out.found = true;
            out.tag = v.hdrTag;
            out.txType = v.txType;
            out.src = v.src;
            out.dst = v.dst;
            out.data.assign(v.data, v.data + v.len);
            from = i + 1;
            break;
        }
        if (!out.found) usleep(10 * 1000);
    }
    return out;
}

static std::vector<uint8_t> measureErrorPayload(uint16_t handle) {
    std::vector<uint8_t> p;
    p.push_back((uint8_t)(handle >> 8));
    p.push_back((uint8_t)handle);
    return p;
}

static std::vector<uint8_t> measureSizePayload(uint16_t handle, int w, int h) {
    std::vector<uint8_t> p;
    p.push_back((uint8_t)(handle >> 8));
    p.push_back((uint8_t)handle);
    p.push_back((uint8_t)(w >> 8));
    p.push_back((uint8_t)w);
    p.push_back((uint8_t)(h >> 8));
    p.push_back((uint8_t)h);
    return p;
}

static void replyToHudRequest(const HudRequest& req, uint16_t host, uint16_t self, uint8_t inst,
                              uint8_t op, const std::vector<uint8_t>& payload) {
    nbt::most::Msg m;
    m.txType = 0;
    m.varTag = 2;
    m.varVal = 0;
    m.dst = self;
    m.src = host;
    m.fblock = 0x82;
    m.inst = inst;
    m.fkt = nbt::hudterm::kGetSize;
    m.opType = op;
    m.hdrTag = req.tag;
    m.data = payload;
    deliverFakeMessage(m);
}

static bool waitMeasuredSize(nbt::hudterm::HudTerminal& t, int& w, int& h) {
    for (int tries = 0; tries < 500; ++tries) {
        if (t.measuredSize(w, h) && w > 0 && h > 0) return true;
        usleep(10 * 1000);
    }
    return false;
}

// End-to-end probe orchestration with the real MOST client and guarded send:
// 82/00 answer -> 6WB detected; four refusals -> 0x05 -> 6WA detected;
// no answer -> timeout/unknown; status snapshot and HUD probe lines checked.
static void testRuntimeProbe() {
    const uint16_t host = 0x0123, self = 0x2077;
    const char* statusPath = "build/test-hud-runtime-status.txt";
    const char* statusTmp = "build/test-hud-runtime-status.txt.new";
    display::Settings o;
    o.v[display::ClusterType] = display::ClusterAuto;
    o.v[display::ProjectionProfile] = display::ProjectionOff;
    nbt::cameras::Alert none;

    {
        // 6WB detected on the first marked tx4 form, six-byte 221x158 answer.
        remove(statusPath); remove(statusTmp);
        nbt::most::Client client;
        hud::Runtime rt;
        ProbeCapture cap;
        rt.setLogHook(&captureProbeLine, &cap);
        rt.setStatusFile(statusPath);
        display::Cluster cluster(display::config(), &rt.term0());
        setupProbeClient(client, rt, host, self);
        {
            size_t initialFrom = 0;
            HudRequest initial = waitHudRequest(initialFrom, 0x1f);
            assert(initial.found);
        }
        size_t from = fake_dsi::snapshot().size();
        unsigned now = 1000;
        rt.update(none, 0, o, true, cluster, now, false);
        HudRequest req = waitHudRequest(from, 0x1f);
        assert(req.found && req.txType == 4 && req.data.size() == 3 && req.data[2] == 1);
        assert(req.src == self && req.dst == host);
        replyToHudRequest(req, host, self, 0, nbt::most::kOpResultAck, measureSizePayload(0x1f, 221, 158));
        int w = 0, h = 0;
        assert(waitMeasuredSize(rt.term0(), w, h) && w == 221 && h == 158);
        now += 100;
        rt.update(none, 0, o, true, cluster, now, false);
        assert(probeLogged(cap, "HUD probe start inst=0 handle=0x1F"));
        assert(probeLogged(cap, "HUD probe tx inst=0 handle=0x1F form=marked tx=4 attempt=1/4"));
        assert(probeLogged(cap, "HUD probe answer inst=0 handle=0x1F size=221x158 len=6 late=0 form=marked tx=4 data=00 1F 00 DD 00 9E"));
        assert(probeLogged(cap, "HUD probe answer inst=0 handle=0x1F size=221x158 kind=6WB"));
        assert(probeLogged(cap, "HUD decision cluster=6WB/detected"));
        hudstatus::State st;
        assert(hudstatus::readFile(statusPath, st, now));
        assert(st.selCluster == display::ClusterAuto && st.clusterProfile == hudstatus::Profile6WB &&
               st.clusterState == hudstatus::StateDetected && st.clusterW == 221 && st.clusterH == 158);
        rt.term0().stop();
        rt.term2().stop();
        fake_dsi::detach();
    }
    {
        // All four 0x1F forms refused: early 0x05 probe, bare 126x77 answer -> 6WA detected.
        remove(statusPath); remove(statusTmp);
        nbt::most::Client client;
        hud::Runtime rt;
        ProbeCapture cap;
        rt.setLogHook(&captureProbeLine, &cap);
        rt.setStatusFile(statusPath);
        display::Cluster cluster(display::config(), &rt.term0());
        setupProbeClient(client, rt, host, self);
        {
            size_t initialFrom = 0;
            HudRequest initial = waitHudRequest(initialFrom, 0x1f);
            assert(initial.found);
        }
        size_t from = fake_dsi::snapshot().size();
        unsigned now = 2000;
        rt.update(none, 0, o, true, cluster, now, false);
        for (int i = 0; i < 4; ++i) {
            HudRequest req = waitHudRequest(from, 0x1f);
            assert(req.found);
            const uint32_t expectedTx = (i % 2 == 0) ? 4 : 0;
            const size_t expectedLen = (i < 2) ? 3 : 2;
            assert(req.txType == expectedTx && req.data.size() == expectedLen);
            if (expectedLen == 3) assert(req.data[2] == 1);
            replyToHudRequest(req, host, self, 0, nbt::most::kOpErrorAck, measureErrorPayload(0x1f));
        }
        int w = 0, h = 0;
        assert(rt.term0().measureRefused() && !rt.term0().measuredSize(w, h));
        assert(probeLogged(cap, "HUD probe refused inst=0 handle=0x1F form=bare tx=0 op=ErrorAck len=2 data=00 1F"));
        now += 100;
        rt.update(none, 0, o, true, cluster, now, false);
        assert(probeLogged(cap, "HUD probe answer inst=0 handle=0x1F refused -> handle 0x05"));
        now += 100;
        from = fake_dsi::snapshot().size();
        rt.update(none, 0, o, true, cluster, now, false);
        HudRequest req5 = waitHudRequest(from, 0x05);
        assert(req5.found && req5.txType == 0 && req5.data.size() == 2);
        replyToHudRequest(req5, host, self, 0, nbt::most::kOpResultAck, measureSizePayload(0x05, 126, 77));
        assert(waitMeasuredSize(rt.term0(), w, h) && w == 126 && h == 77);
        now += 100;
        rt.update(none, 0, o, true, cluster, now, false);
        assert(probeLogged(cap, "HUD probe start inst=0 handle=0x05"));
        assert(probeLogged(cap, "HUD probe tx inst=0 handle=0x05 form=bare tx=0 attempt=1/4"));
        assert(probeLogged(cap, "HUD probe answer inst=0 handle=0x05 size=126x77 len=6 late=0 form=bare tx=0 data=00 05 00 7E 00 4D"));
        assert(probeLogged(cap, "HUD probe answer inst=0 handle=0x05 size=126x77 kind=6WA"));
        assert(probeLogged(cap, "HUD decision cluster=6WA F20/F30/detected"));
        hudstatus::State st;
        assert(hudstatus::readFile(statusPath, st, now));
        assert(st.clusterProfile == hudstatus::Profile6WA_F20F30 && st.clusterState == hudstatus::StateDetected &&
               st.clusterW == 126 && st.clusterH == 77);
        rt.term0().stop();
        rt.term2().stop();
        fake_dsi::detach();
    }
    {
        // No answer at either handle: phase timeouts -> unknown, probe-timeout status.
        remove(statusPath); remove(statusTmp);
        nbt::most::Client client;
        hud::Runtime rt;
        ProbeCapture cap;
        rt.setLogHook(&captureProbeLine, &cap);
        rt.setStatusFile(statusPath);
        display::Cluster cluster(display::config(), &rt.term0());
        setupProbeClient(client, rt, host, self);
        {
            size_t initialFrom = 0;
            HudRequest initial = waitHudRequest(initialFrom, 0x1f);
            assert(initial.found);
        }
        size_t from = fake_dsi::snapshot().size();
        unsigned now = 5000;
        rt.update(none, 0, o, true, cluster, now, false);
        HudRequest req = waitHudRequest(from, 0x1f);
        assert(req.found && req.txType == 4);
        assert(probeLogged(cap, "HUD probe start inst=0 handle=0x1F"));
        assert(probeLogged(cap, "HUD probe tx inst=0 handle=0x1F form=marked tx=4 attempt=1/4"));
        now += ProbeTiming::kPrimaryMs + 1;
        rt.update(none, 0, o, true, cluster, now, false);
        assert(probeLogged(cap, "HUD probe timeout inst=0 handle=0x1F -> handle 0x05"));
        now += 100;
        from = fake_dsi::snapshot().size();
        rt.update(none, 0, o, true, cluster, now, false);
        HudRequest req5 = waitHudRequest(from, 0x05);
        assert(req5.found && req5.txType == 0 && req5.data.size() == 2);
        assert(probeLogged(cap, "HUD probe start inst=0 handle=0x05"));
        assert(probeLogged(cap, "HUD probe tx inst=0 handle=0x05 form=bare tx=0 attempt=1/4"));
        now += ProbeTiming::kPrimaryMs + 1;
        rt.update(none, 0, o, true, cluster, now, false);
        assert(probeLogged(cap, "HUD probe timeout inst=0 handle=0x05"));
        assert(probeLogged(cap, "HUD decision cluster=off/unknown"));
        hudstatus::State st;
        assert(hudstatus::readFile(statusPath, st, now));
        assert(st.clusterProfile == hudstatus::ProfileNone && st.clusterState == hudstatus::StateUnknown &&
               st.clusterReason == hudstatus::ReasonProbeTimeout);
        rt.term0().stop();
        rt.term2().stop();
        fake_dsi::detach();
    }
    remove(statusPath);
    remove(statusTmp);
    puts("  runtime probe: 6WB detected, refusals fall back to 0x05 -> 6WA, timeouts -> unknown, status and probe log checked");
}

static void testCompact() {
    RecordingPort port;
    const nbt::hudterm::HandleSet allowed = handlesOf(profile(Profile6WA_F20F30));
    CompactDisplay d(port, Profile6WA_F20F30);
    nbt::cameras::Alert a;
    a.id = 1; a.type = nbt::cameras::KindStationary; a.limit = 80; a.metres = 350; a.range = 1000;
    assert(d.update(a, display::ElemAll, false));
    assert(port.batches.size() == 1);
    const nbt::hudterm::Batch& b = port.batches.back();
    assert(hasCall(b, nbt::hudterm::kSetVisibility, 0x01, 0));
    assert(hasPolygonOn(b, 0x05));
    assert(hasCall(b, nbt::hudterm::kTextareaSetText, 0x03, "350"));
    assert(hasCall(b, nbt::hudterm::kTextareaSetText, 0x04, 0));
    assert(allHandlesAllowed(b, allowed));
    // Identical update is cached.
    assert(d.update(a, display::ElemAll, false));
    assert(port.batches.size() == 1);
    // No limit: icon + distance, no sign text.
    a.limit = 0; a.metres = 90;
    assert(d.update(a, display::ElemAll, false));
    assert(port.batches.size() == 2 &&
           (hasPolygonOn(port.batches.back(), 0x05) || hasPolygonOn(port.batches.back(), 0x06)));
    assert(hasCall(port.batches.back(), nbt::hudterm::kTextareaSetText, 0x03, "90"));
    // Only distance: texts written, scale/icon omitted from mask.
    assert(d.update(a, display::ElemDistance, false));
    assert(hasCall(port.batches.back(), nbt::hudterm::kTextareaSetText, 0x03, "90"));
    // Disable -> clear all own handles once.
    nbt::cameras::Alert none;
    assert(d.update(none, display::ElemAll, false));
    assert(port.batches.size() == 4);
    const nbt::hudterm::Batch& c = port.batches.back();
    assert(hasCall(c, nbt::hudterm::kSetVisibility, 0x01, 0));
    assert(hasCall(c, nbt::hudterm::kSetVisibility, 0x05, 0));
    assert(hasCall(c, nbt::hudterm::kSetVisibility, 0x06, 0));
    assert(hasCall(c, nbt::hudterm::kTextareaSetText, 0x03, ""));
    assert(d.update(none, display::ElemAll, false));
    assert(port.batches.size() == 4);

    // F15 handles (single picture 0x05/0x04, texts 0x0c/0x10/0x0d, panel 0x01).
    RecordingPort p15;
    CompactDisplay f15(p15, Profile6WA_F15);
    a.limit = 60; a.type = nbt::cameras::KindMobile; a.metres = 1250; a.range = 1000;
    assert(f15.update(a, display::ElemAll, false));
    const nbt::hudterm::Batch& fb = p15.batches.back();
    assert(hasCall(fb, nbt::hudterm::kSetVisibility, 0x01, 0));
    assert(hasCall(fb, nbt::hudterm::kTextareaSetText, 0x0c, 0));
    assert(hasCall(fb, nbt::hudterm::kTextareaSetText, 0x10, "1250"));
    assert(hasCall(fb, nbt::hudterm::kTextareaSetText, 0x0d, 0));
    assert(hasPolygonOn(fb, 0x05));
    assert(allHandlesAllowed(fb, handlesOf(profile(Profile6WA_F15))));

    // 82/02 separate HUD: container 0x17, buffers 0x1f/0x20, text 0x1a/0x1b.
    RecordingPort p82;
    CompactDisplay h82(p82, Profile82_02_HUD);
    a.limit = 60; a.metres = 350;
    assert(h82.update(a, display::ElemAll, false));
    const nbt::hudterm::Batch& hb = p82.batches.back();
    assert(hasCall(hb, nbt::hudterm::kSetVisibility, 0x17, 0));
    assert(hasPolygonOn(hb, 0x1f));
    assert(hasCall(hb, nbt::hudterm::kTextareaSetText, 0x1b, "350 ?"));
    assert(allHandlesAllowed(hb, handlesOf(profile(Profile82_02_HUD))));

    // Shared 82/00 6WB profile uses 6WB handles through the same compact art.
    RecordingPort pwb;
    CompactDisplay hwb(pwb, Profile82_00_F20F30_6WB);
    assert(hwb.update(a, display::ElemAll, false));
    assert(hasPolygonOn(pwb.batches.back(), 0x1f));
    assert(allHandlesAllowed(pwb.batches.back(), handlesOf(profile(Profile82_00_F20F30_6WB))));

    // HudTerminal reconfigure accepts only the same instance and keeps route state.
    {
        nbt::hudterm::Config c0 = configFor(profile(Profile6WA_F20F30));
        nbt::hudterm::Config c2 = configFor(profile(Profile82_02_HUD));
        c2.instance = 0;
        nbt::hudterm::HudTerminal t(c0);
        assert(t.reconfigure(c2));
        c2.instance = 2;
        assert(!t.reconfigure(c2));
    }
}

int main() {
    testStatus();
    testProfiles();
    testResolver();
    testProbe();
    testRuntimeProbe();
    testCompact();
    puts("test_hud OK");
    return 0;
}
