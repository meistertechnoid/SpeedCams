// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Host integration stand: ClusterT<FakePort> over the real Core with controlled time,
// scripted cluster answers and foreign navigation commands. No MOST server or IDEmu.
#include "pill.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <string.h>
using namespace display;
using namespace nbt::hudterm;

static const uint16_t kHost = 0x0102;
static const uint16_t kSelf = 0x2006;
static const uint16_t kNav  = 0x2021;

struct Wire {
    std::vector<uint8_t> data;
    nbt::most::View v;
    Wire(uint16_t src, uint16_t dst, uint16_t fkt, uint8_t op, const std::vector<uint8_t>& p) : data(p) {
        memset(&v, 0, sizeof(v));
        v.varTag = 2; v.src = src; v.dst = dst; v.fblock = kFBlock; v.inst = kInst;
        v.fkt = fkt; v.op = op; v.data = data.empty() ? NULL : &data[0]; v.len = data.size();
    }
};

struct FakePort : public Port {
    Config cfg;
    Core core;
    uint32_t now;
    std::vector<nbt::most::Msg> sent;
    FakePort(const Config& c) : cfg(c), core(c), now(0) {
        core.setLink(true, kSelf, 0);
        core.setHost(kHost, 0);
    }
    void setNow(uint32_t t) { now = t; }
    SubmitResult submit(const Batch& b) { return core.submit(b, now); }
    Status status() const { return core.status(); }
    uint32_t epoch() const { return core.epoch(); }
    bool waiting(int slot) const { return core.waiting(slot); }
    void reset() { core.reset(now); }
    bool waitIdle(uint32_t) { return !core.busy(); }
    TerminalSnapshot snapshot(uint32_t t) const { return core.snapshot(t); }
    FieldState fieldState(uint16_t h) const { return core.fieldState(h); }
    void setAlertId(uint32_t id, uint32_t t) { core.setAlertId(id, t); }
    void borrowAt(unsigned wanted, uint32_t t) { core.borrow(wanted, t); }
    unsigned takeoverMask(unsigned mask, uint32_t t) { return core.takeover(mask, t); }
    void releaseGroups(unsigned mask, uint32_t t) { core.releaseOwnership(mask, t); }
    void resetBackoff(uint32_t t) { core.resetBackoff(t); }
    uint32_t submitRelease(unsigned mask, const Batch& b, uint32_t t) { return core.submitRelease(mask, b, t); }
    bool releaseResult(uint32_t s, uint8_t& r, uint32_t& a) const { return core.releaseResult(s, r, a); }
    void cancelReleases(uint32_t t) { core.cancelReleases(t); }
    ForeignInfo foreign() const { return core.foreign(); }
    uint16_t listHost() const { return core.host(); }
    TerminalStats stats() const { return core.stats(); }
    unsigned takeOverwrites() { return core.takeOverwrites(); }
    bool owned() const { return core.owned(); }
    bool attach(nbt::most::Client&) { return true; }
    bool start() { return true; }
    void stop() {}

    void tick(uint32_t t) { core.tick(t); }
    void nav(uint16_t src, uint16_t dst, uint16_t fkt, uint8_t op, const std::vector<uint8_t>& p, uint32_t t) {
        core.onMessage(Wire(src, dst, fkt, op, p).v, t);
    }
    void navSet(uint16_t h, bool on, uint32_t t) {
        nav(kNav, kHost, kSetVisibility, nbt::most::kOpStartResultAck, setVisibility(h, on), t);
    }
    void navText(uint16_t h, const char* s, uint32_t t) {
        nav(kNav, kHost, kTextareaSetText, nbt::most::kOpStartResultAck, setText(h, s), t);
    }
    void answer(const nbt::most::Msg& m, uint32_t t, bool copy = false) {
        const std::vector<uint8_t> p = responsePayload(m.fkt, m.data);
        nav(kHost, kSelf, m.fkt, nbt::most::kOpResultAck, p, t);
        if (copy) nav(kHost, 0x2033, m.fkt, nbt::most::kOpResultAck, p, t);
    }
    // Like the real cluster, answers are copied to the second recipient by default;
    // classification tests can still disable copies explicitly when needed.
    int pump(uint32_t t, bool answers = true, bool copies = true) {
        now = t;
        core.tick(t);
        int n = 0;
        nbt::most::Msg m;
        while (core.next(t, m)) {
            nbt::most::Msg actual = m;
            actual.src = core.selfAddress();
            if (!core.sendAllowed(actual, t)) continue;
            sent.push_back(m);
            ++n;
            if (answers) answer(m, t, copies);
        }
        return n;
    }
    bool pausedValid;
    nbt::most::Msg paused;
    bool pauseNext(uint32_t t) {
        now = t;
        bool b0=core.busy();
        pausedValid = core.next(t, paused);
        return pausedValid;
    }
    bool releasePaused(uint32_t t) {
        now = t;
        if (!pausedValid) return false;
        pausedValid = false;
        nbt::most::Msg actual = paused;
        actual.src = core.selfAddress();
        if (!core.sendAllowed(actual, t)) return false;
        sent.push_back(paused);
        answer(paused, t);
        return true;
    }
    // Send a paused command through the guard but hold its ACK for a later step.
    bool pausedAckValid;
    nbt::most::Msg heldAck;
    bool sendPausedHoldAck(uint32_t t) {
        now = t;
        if (!pausedValid) return false;
        pausedValid = false;
        nbt::most::Msg actual = paused;
        actual.src = core.selfAddress();
        if (!core.sendAllowed(actual, t)) return false;
        sent.push_back(paused);
        heldAck = paused;
        pausedAckValid = true;
        return true;
    }
    void deliverHeldAck(uint32_t t, bool copy = false) {
        if (!pausedAckValid) return;
        answer(heldAck, t, copy);
        pausedAckValid = false;
    }
    void errorHeld(uint32_t t, uint8_t op = nbt::most::kOpErrorAck) {
        if (!pausedAckValid) return;
        std::vector<uint8_t> p;
        if (heldAck.data.size() >= 2) {
            p.push_back(heldAck.data[0]);
            p.push_back(heldAck.data[1]);
        }
        p.push_back(0x07);
        Wire w(kHost, kSelf, heldAck.fkt, op, p);
        core.onMessage(w.v, t);
        pausedAckValid = false;
    }
    int countSent(uint16_t fkt, int handle = -1) const {
        int n = 0;
        for (size_t i = 0; i < sent.size(); ++i) {
            if (sent[i].fkt != fkt) continue;
            if (handle >= 0 && (int)sent[i].data[0] << 8 | sent[i].data[1] ? false : false) {}
            if (handle >= 0 && (int)((sent[i].data[0] << 8) | sent[i].data[1]) != handle) continue;
            ++n;
        }
        return n;
    }
    bool sawFkt(uint16_t fkt) const {
        for (size_t i = 0; i < sent.size(); ++i) if (sent[i].fkt == fkt) return true;
        return false;
    }
    bool sawHandle(uint16_t fkt, uint16_t h) const {
        for (size_t i = 0; i < sent.size(); ++i) {
            if (sent[i].fkt == fkt && sent[i].data.size() >= 2 &&
                rdBe16(&sent[i].data[0]) == h) return true;
        }
        return false;
    }
    bool sawTextHandle(uint16_t h) const {
        for (size_t i = 0; i < sent.size(); ++i) {
            if (sent[i].fkt == kTextareaSetText && sent[i].data.size() >= 2 && rdBe16(&sent[i].data[0]) == h)
                return true;
        }
        return false;
    }
};

static Alert alert(unsigned id = 7, int type = 1, int limit = 60, int metres = 350, int range = 1000) {
    Alert a;
    a.id = id; a.type = type; a.limit = limit; a.metres = metres; a.range = range;
    return a;
}

static bool sawEvent(const TerminalSnapshot &s, uint32_t alertId, uint8_t result, unsigned group = 0) {
    for (size_t i = 0; i < s.events.size(); ++i) {
        const GroupEvent &e = s.events[i];
        if (alertId && e.alertId != alertId) continue;
        if (e.result != result) continue;
        if (group && e.group != group) continue;
        return true;
    }
    return false;
}

static uint8_t lastEventResult(const TerminalSnapshot &s, unsigned group) {
    uint32_t seq = 0;
    uint8_t result = kGroupResultNone;
    for (size_t i = 0; i < s.events.size(); ++i) {
        const GroupEvent &e = s.events[i];
        if (e.group != group) continue;
        if (e.seq >= seq) { seq = e.seq; result = e.result; }
    }
    return result;
}

static int countTypeText(const FakePort &fp, int type, uint16_t handle = 0x1a) {
    const std::vector<uint8_t> want = setText(handle, nbt::cameras::kindRu(type));
    int n = 0;
    for (size_t i = 0; i < fp.sent.size(); ++i) {
        const nbt::most::Msg &m = fp.sent[i];
        if (m.fkt == kTextareaSetText && m.data == want) ++n;
    }
    return n;
}

static int countAnyTypeText(const FakePort &fp, uint16_t handle = 0x1a) {
    int n = 0;
    for (size_t i = 0; i < fp.sent.size(); ++i) {
        const nbt::most::Msg &m = fp.sent[i];
        if (m.fkt == kTextareaSetText && m.data.size() >= 2 && rdBe16(&m.data[0]) == handle) ++n;
    }
    return n;
}

// R17: the acceptance example from the plan. Navigation keeps its street and frame;
// adaptive output starts with sign+scale, adds type after the street is freed, and
// never sends frame commands or repeats unchanged elements.
static void testAdaptiveExample() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navText(0x1a, "Street", 10);
    fp.navSet(0x18, false, 10); fp.navSet(0x19, false, 10);
    fp.navSet(0x23, false, 10); fp.navSet(0x24, false, 10);
    Alert a = alert();
    cl.updateAt(a, ElemSign | ElemType | ElemScale, ModeAdaptive, 20);
    assert(cl.diagnostics().chosen == (ElemSign | ElemScale));
    fp.pump(20);
    assert(fp.sent.size() > 0);
    for (size_t i = 0; i < fp.sent.size(); ++i) {
        assert(fp.sent[i].fkt != kSetVisibility || rdBe16(&fp.sent[i].data[0]) != 0x17);
        assert(fp.sent[i].fkt != kTextareaSetText || rdBe16(&fp.sent[i].data[0]) != 0x1a);
    }
    assert(fp.sawFkt(kAddBitmap));
    assert(fp.sawHandle(kSetVisibility, 0x23));
    // Street released: only the type text/show is added; sign and scale stay untouched.
    fp.sent.clear();
    fp.navSet(0x1a, false, 100);
    cl.updateAt(a, ElemSign | ElemType | ElemScale, ModeAdaptive, 100);
    assert(cl.diagnostics().chosen == (ElemSign | ElemType | ElemScale));
    fp.pump(100);
    assert(fp.sawTextHandle(0x1a));
    assert(!fp.sawFkt(kAddBitmap));
    assert(!fp.sawHandle(kSetVisibility, 0x23));
    for (size_t i = 0; i < fp.sent.size(); ++i)
        if (fp.sent[i].fkt == kSetVisibility) assert(rdBe16(&fp.sent[i].data[0]) != 0x17);
    // Navigation resumes its street: type is yielded, no command is sent to 0x1A,
    // and the unchanged sign/scale are not resent.
    fp.sent.clear();
    fp.navSet(0x1a, true, 200);
    cl.updateAt(a, ElemSign | ElemType | ElemScale, ModeAdaptive, 200);
    assert(cl.diagnostics().chosen == (ElemSign | ElemScale));
    fp.pump(200);
    for (size_t i = 0; i < fp.sent.size(); ++i) {
        if (fp.sent[i].fkt == kSetVisibility || fp.sent[i].fkt == kTextareaSetText) {
            assert(rdBe16(&fp.sent[i].data[0]) != 0x1a);
        }
    }
    assert(!fp.sawFkt(kAddPolygon));
    assert(!fp.sawFkt(kAddBitmap));
    puts("  adaptive example R17 OK");
}

// R13: priority for sign only captures only the sign; navigation frame, street,
// distance, icon and scale are untouched and 0x17 receives zero commands.
static void testPrioritySignOnly() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navText(0x1a, "Street", 10);
    Alert a = alert();
    cl.updateAt(a, ElemSign, ModePriority, 20);
    assert(cl.diagnostics().chosen == ElemSign);
    assert(fp.core.fieldState(0x1a).owner == kOwnerFactoryNav);
    assert(fp.core.fieldState(0x17).owner == kOwnerFactoryNav);
    fp.pump(20);
    for (size_t i = 0; i < fp.sent.size(); ++i) {
        const uint16_t h = fp.sent[i].data.size() >= 2 ? (uint16_t)rdBe16(&fp.sent[i].data[0]) : 0;
        if (fp.sent[i].fkt == kSetVisibility || fp.sent[i].fkt == kTextareaSetText)
            assert(h == 0x18);
        if (fp.sent[i].fkt == kAddPolygon) assert(h == 0x18 || h < 0x17);
    }
    assert(fp.sawFkt(kAddBitmap));
    assert(!fp.sawFkt(kAddPolygon));
    assert(!fp.sawFkt(kSwitchVisibility));
    assert(!fp.sawTextHandle(0x1a) && !fp.sawHandle(kSetVisibility, 0x17));
    puts("  priority sign only R13 OK");
}

// ModeFree uses confirmed free main fields while navigation is active.
static void testModeFreeNavActive() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navText(0x1a, "Street", 10);
    fp.navSet(0x18, false, 10); fp.navSet(0x19, false, 10);
    Alert a = alert();
    cl.updateAt(a, ElemSign, ModeFree, 20);
    assert(cl.diagnostics().chosen == ElemSign);
    fp.pump(20);
    assert(fp.sawFkt(kAddBitmap));
    assert(!fp.sawTextHandle(0x1a));
    puts("  ModeFree nav-active OK");
}

// R15: after link down/up fields are unknown; no writes until explicit release,
// then only the released group returns without a restart.
static void testWakeRequiresEvidence() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    Alert a = alert();
    cl.updateAt(a, ElemSign, ModeAdaptive, 10);
    assert(cl.diagnostics().chosen == ElemSign);
    fp.pump(10);
    assert(fp.sawFkt(kAddBitmap));
    fp.sent.clear();
    // Sleep/wake: same connection addresses reappear, but no field state is confirmed.
    fp.core.setLink(false, 0, 100);
    fp.core.setLink(true, kSelf, 100);
    cl.updateAt(a, ElemSign, ModeAdaptive, 110);
    assert(cl.diagnostics().chosen == 0);
    fp.pump(110);
    assert(fp.sent.empty());
    // Later explicit navigation release: frame + sign pair hidden.
    fp.navSet(0x17, true, 200);
    fp.navSet(0x18, false, 200);
    fp.navSet(0x19, false, 200);
    cl.updateAt(a, ElemSign, ModeAdaptive, 210);
    assert(cl.diagnostics().chosen == ElemSign);
    fp.pump(210);
    assert(fp.sawFkt(kAddBitmap));
    for (size_t i = 0; i < fp.sent.size(); ++i)
        if (fp.sent[i].fkt == kSetVisibility) assert(rdBe16(&fp.sent[i].data[0]) != 0x17);
    puts("  wake/R15 evidence OK");
}

// R10/R12: pause between Core::next() and the guard. A foreign write revokes the
// group; the stale command is not sent, provisional fields are not overwritten,
// an independent group still proceeds, no terminal failure.
static void testGuardAfterNext() {
    Config cfg = config();
    FakePort fp(cfg);
    Batch b("SpeedCam");
    b.add(kSetVisibility, setVisibility(0x1a, true));
    b.add(kSetVisibility, setVisibility(0x18, true));
    // Seed both fields as owned by SpeedCam before the batch.
    fp.core.takeover(ElemType | ElemSign, 1);
    // Provisional ownership via submitted operations does not need prior fields;
    // queue the batch and pause on the first command.
    assert(fp.core.submit(b, 2) == kQueued);
    assert(fp.pauseNext(3));
    const nbt::most::Msg first = fp.paused;
    assert(first.fkt == kSetVisibility && rdBe16(&first.data[0]) == 0x1a);
    // While paused, navigation writes the type field; guard must refuse the stale command.
    fp.navSet(0x1a, true, 4);
    assert(fp.core.fieldState(0x1a).owner == kOwnerFactoryNav);
    const unsigned before = (unsigned)fp.sent.size();
    assert(!fp.releasePaused(5));
    assert((unsigned)fp.sent.size() == before);
    assert(fp.core.status() != kFailed);
    assert(fp.core.stats().accessRefused >= 1);
    assert(fp.core.fieldState(0x1a).owner == kOwnerFactoryNav);
    // The independent sign call from the same batch continues.
    fp.pump(6);
    assert(fp.sawHandle(kSetVisibility, 0x18));
    puts("  guard after next R10/R12 OK");
}

// R20/R7: when navigation takes one half of the distance pair, only SpeedCam's
// remaining half is cleared (raw text and visibility); the navigation field is untouched.
static void testDistancePartialCleanup() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navSet(0x1b, false, 10);
    fp.navSet(0x1c, false, 10);
    Alert a = alert();
    cl.updateAt(a, ElemDistance, ModeAdaptive, 20);
    assert(cl.diagnostics().chosen == ElemDistance);
    fp.pump(20);
    assert(fp.sawTextHandle(0x1b) && fp.sawTextHandle(0x1c));
    assert(fp.core.fieldState(0x1b).owner == kOwnerSpeedCam && fp.core.fieldState(0x1c).owner == kOwnerSpeedCam);
    fp.sent.clear();
    fp.navSet(0x1b, true, 100);
    cl.updateAt(a, ElemDistance, ModeAdaptive, 100);
    assert(cl.diagnostics().chosen == 0);
    fp.pump(100);
    for (size_t i = 0; i < fp.sent.size(); ++i) {
        const uint16_t h = fp.sent[i].data.size() >= 2 ? (uint16_t)rdBe16(&fp.sent[i].data[0]) : 0;
        assert(h != 0x1b);
    }
    assert(fp.sawHandle(kSetVisibility, 0x1c) || fp.sawTextHandle(0x1c));
    assert(fp.core.fieldState(0x1b).owner == kOwnerFactoryNav);
    assert(fp.core.fieldState(0x1b).visible == 2);
    puts("  distance partial cleanup R20/R7 OK");
}

// R3/R22: own frame is shown for content, children are cleared first, then the
// own now-empty 0x17 is hidden exactly once. A foreign frame is never hidden.
static void testFrameHideAfterCleanup() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    Alert a = alert();
    cl.updateAt(a, ElemSign, ModeAdaptive, 10);
    fp.pump(10);
    assert(fp.core.fieldState(0x17).owner == kOwnerSpeedCam && fp.core.fieldState(0x17).visible == 2);
    assert(fp.sawHandle(kSetVisibility, 0x17));
    assert(fp.sawFkt(kAddBitmap));
    fp.sent.clear();
    cl.updateAt(a, 0, ModeAdaptive, 100);
    assert(cl.diagnostics().chosen == 0);
    fp.pump(100);
    cl.updateAt(a, 0, ModeAdaptive, 101);
    fp.pump(101);
    assert(fp.sawHandle(kSetVisibility, 0x17));
    bool hid = false;
    for (size_t i = 0; i < fp.sent.size(); ++i)
        if (fp.sent[i].fkt == kSetVisibility && rdBe16(&fp.sent[i].data[0]) == 0x17 && fp.sent[i].data[2] == 0)
            hid = true;
    assert(hid);
    assert(fp.core.fieldState(0x17).visible == 1);
    fp.sent.clear();
    cl.updateAt(a, 0, ModeAdaptive, 102);
    fp.pump(102);
    assert(fp.sent.empty());
    puts("  frame hide after cleanup R3/R22 OK");
}

// R16: after a priority conflict the group is paused; no retry before 300 ms,
// then one fresh attempt is allowed and redraws the overwritten group.
static void testPriorityBackoffRetry() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navText(0x1a, "Street", 10);
    Alert a = alert();
    cl.updateAt(a, ElemSign, ModePriority, 20);
    assert(cl.diagnostics().chosen == ElemSign);
    fp.pump(20);
    assert(fp.sawFkt(kAddBitmap));
    fp.sent.clear();
    fp.navSet(0x18, true, 30);                   // foreign overwrite revokes sign
    cl.updateAt(a, ElemSign, ModePriority, 100);
    assert(cl.diagnostics().chosen == 0);
    fp.pump(100);
    assert(fp.sent.empty());
    cl.updateAt(a, ElemSign, ModePriority, 329);
    assert(cl.diagnostics().chosen == 0);
    fp.tick(330);                                // 300 ms backoff expires
    cl.updateAt(a, ElemSign, ModePriority, 330);
    assert(cl.diagnostics().chosen == ElemSign);
    fp.pump(330);
    assert(fp.sawFkt(kAddBitmap));               // cache invalidated, sign redrawn
    puts("  priority backoff retry R16 OK");
}

// R6/R4: sign without a speed limit never opens an empty 0x17; after a warning
// ends and a new camera starts, the frame/sign are drawn again without restart.
static void testEmptyFrameAndNextCamera() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    Alert a = alert();
    a.limit = 0;
    cl.updateAt(a, ElemSign, ModeAdaptive, 10);
    assert(cl.diagnostics().chosen == 0);
    fp.pump(10);
    assert(fp.sent.empty());
    a.limit = 60;
    cl.updateAt(a, ElemSign, ModeAdaptive, 20);
    assert(cl.diagnostics().chosen == ElemSign);
    fp.pump(20);
    assert(fp.sawFkt(kAddBitmap) && fp.sawHandle(kSetVisibility, 0x17));
    cl.updateAt(a, 0, ModeAdaptive, 30);
    fp.pump(30);
    cl.updateAt(a, 0, ModeAdaptive, 31);
    fp.pump(31);
    fp.sent.clear();
    Alert b = alert(8, 1, 80, 300, 1000);
    cl.updateAt(b, ElemSign, ModeAdaptive, 40);
    assert(cl.diagnostics().chosen == ElemSign);
    fp.pump(40);
    assert(fp.sawFkt(kAddBitmap));
    puts("  empty frame and next camera R6/R4 OK");
}

// R24: priority-release and silence must not turn foreign fields into SpeedCam's.
static void testReleaseOwnershipKeepsRoute() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navText(0x1a, "Street", 10);
    Alert a = alert(11, 1, 60, 350, 1000);
    cl.updateAt(a, ElemSign, ModePriority, 20);
    assert(cl.diagnostics().chosen == ElemSign);
    fp.pump(20);
    assert(fp.sawFkt(kAddBitmap));
    assert(fp.core.fieldState(0x1a).owner == kOwnerFactoryNav);
    assert(fp.core.fieldState(0x17).owner == kOwnerFactoryNav);
    fp.sent.clear();
    cl.updateAt(Alert(), 0, ModeAdaptive, 100);
    fp.pump(100);
    cl.updateAt(Alert(), 0, ModeAdaptive, 101);
    fp.pump(101);
    TerminalSnapshot s = fp.core.snapshot(101);
    assert(s.navActive);
    assert(fp.core.fieldState(0x1a).owner == kOwnerFactoryNav);
    assert(fp.core.fieldState(0x17).owner == kOwnerFactoryNav);
    assert((s.sharedMask & ElemType) == 0);
    // Repeated release is a no-op for route state and for fields not owned.
    fp.core.releaseOwnership();
    fp.core.releaseOwnership(ElemSign, 102);
    assert(fp.core.snapshot(102).navActive);
    // The shown navigation frame keeps the route observation active after the
    // quiet interval; foreign ownership and lack of rights remain.
    fp.core.tick(10 + cfg.navQuietMs + 1);
    s = fp.core.snapshot(10 + cfg.navQuietMs + 1);
    assert(s.navActive);
    assert(fp.core.fieldState(0x1a).owner == kOwnerFactoryNav);
    assert(fp.core.fieldState(0x17).owner == kOwnerFactoryNav);
    assert((s.sharedMask & ElemType) == 0);
    // Next camera in adaptive mode cannot write the street or touch the frame.
    fp.sent.clear();
    Alert b = alert(12, 1, 60, 350, 1000);
    cl.updateAt(b, ElemType, ModeAdaptive, 5030);
    assert(cl.diagnostics().chosen == 0);
    assert(fp.core.fieldState(0x1a).owner == kOwnerFactoryNav);
    fp.pump(5030);
    assert(fp.sent.empty());
    // Explicit street release while the frame is shown returns exactly the type.
    fp.navSet(0x1a, false, 5100);
    cl.updateAt(b, ElemType, ModeAdaptive, 5110);
    assert(cl.diagnostics().chosen == ElemType);
    fp.pump(5110);
    int typeTexts = 0;
    for (size_t i = 0; i < fp.sent.size(); ++i) {
        const nbt::most::Msg &m = fp.sent[i];
        assert(m.data.size() >= 2);
        const uint16_t h = (uint16_t)rdBe16(&m.data[0]);
        assert(h == 0x1a);
        if (m.fkt == kTextareaSetText) ++typeTexts;
    }
    assert(typeTexts == 1);
    assert(fp.core.fieldState(0x1a).owner == kOwnerSpeedCam);
    assert(fp.core.fieldState(0x17).owner == kOwnerFactoryNav);
    puts("  release ownership keeps route R24 OK");
}

// R25: route timer/claim does not grant rights; only the explicitly freed group returns.
static void testTickClaimDoesNotGrantRights() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navText(0x1a, "Street", 10);
    fp.navSet(0x17, false, 10);
    Alert a = alert(21, 1, 60, 350, 1000);
    fp.core.tick(10 + cfg.navQuietMs - 1);
    TerminalSnapshot s = fp.core.snapshot(10 + cfg.navQuietMs - 1);
    assert(s.navActive);
    assert((s.sharedMask & (ElemType | ElemScale | ElemDistance)) == 0);
    assert(fp.core.borrow(ElemType | ElemScale, 10 + cfg.navQuietMs - 1) == 0);
    fp.core.tick(10 + cfg.navQuietMs);
    s = fp.core.snapshot(10 + cfg.navQuietMs);
    assert(!s.navActive);
    assert((s.sharedMask & (ElemType | ElemScale | ElemDistance)) == 0);
    assert(fp.core.fieldState(0x1a).owner == kOwnerFactoryNav);
    fp.core.tick(10 + cfg.navQuietMs + 1);
    cl.updateAt(a, ElemType | ElemScale, ModeAdaptive, 10 + cfg.navQuietMs + 2);
    assert(cl.diagnostics().chosen == 0);
    fp.sent.clear();
    fp.pump(10 + cfg.navQuietMs + 2);
    assert(fp.sent.empty());
    cl.updateAt(a, ElemType | ElemScale, ModeFree, 10 + cfg.navQuietMs + 3);
    assert(cl.diagnostics().chosen == 0);
    fp.pump(10 + cfg.navQuietMs + 3);
    assert(fp.sent.empty());
    // Show the frame again: street still is not granted.
    fp.navSet(0x17, true, 5200);
    cl.updateAt(a, ElemType | ElemScale, ModeAdaptive, 5210);
    assert(cl.diagnostics().chosen == 0);
    fp.sent.clear();
    fp.pump(5210);
    assert(fp.sent.empty());
    // Explicitly free only scale: only scale becomes available.
    fp.navSet(0x23, false, 5300);
    fp.navSet(0x24, false, 5300);
    cl.updateAt(a, ElemType | ElemScale, ModeAdaptive, 5310);
    assert(cl.diagnostics().chosen == ElemScale);
    fp.pump(5310);
    for (size_t i = 0; i < fp.sent.size(); ++i) {
        const nbt::most::Msg &m = fp.sent[i];
        const uint16_t h = m.data.size() >= 2 ? (uint16_t)rdBe16(&m.data[0]) : 0;
        if (m.fkt == kSwitchVisibility || m.fkt == kSetVisibility || m.fkt == kTextareaSetText)
            assert(h == 0x23 || h == 0x24);
        assert(m.fkt != kAddBitmap || h != 0x18);
    }
    assert(!fp.sawTextHandle(0x1a));
    // A pair with only one half released stays unavailable.
    fp.navSet(0x1b, false, 5400);
    cl.updateAt(a, ElemType | ElemDistance, ModeAdaptive, 5410);
    assert((cl.diagnostics().chosen & ElemDistance) == 0);
    // claim() ends observation only, never grants foreign field rights.
    Core c(cfg); c.setLink(true, kSelf, 0); c.setHost(kHost, 0);
    Wire frameOn(kNav, kHost, kSetVisibility, nbt::most::kOpStartResultAck, setVisibility(0x17, true));
    Wire street(kNav, kHost, kTextareaSetText, nbt::most::kOpStartResultAck, setText(0x1a, "Street"));
    Wire frameOff(kNav, kHost, kSetVisibility, nbt::most::kOpStartResultAck, setVisibility(0x17, false));
    c.onMessage(frameOn.v, 10); c.onMessage(street.v, 10); c.onMessage(frameOff.v, 10);
    assert(c.claim(10 + cfg.navQuietMs));
    s = c.snapshot(10 + cfg.navQuietMs);
    assert((s.sharedMask & (ElemType | ElemScale)) == 0);
    assert(c.fieldState(0x1a).owner == kOwnerFactoryNav);
    assert(c.borrow(ElemType | ElemScale, 10 + cfg.navQuietMs) == 0);
    puts("  tick/claim do not grant foreign rights R25 OK");
}

// R29: changing camera before guard rejection sends only the new camera type.
static void testCameraSwitchSameTypeBeforeGuard() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navText(0x1a, "Street", 10);
    fp.navSet(0x1a, false, 10);
    Alert a = alert(31, 1, 60, 350, 1000);
    cl.updateAt(a, ElemType, ModeAdaptive, 20);
    assert(cl.diagnostics().chosen == ElemType);
    assert(fp.pauseNext(20));
    assert(fp.paused.fkt == kTextareaSetText && rdBe16(&fp.paused.data[0]) == 0x1a);
    fp.sent.clear();
    Alert b = alert(32, 1, 60, 350, 1000);      // same type text, different camera id
    cl.updateAt(b, ElemType, ModeAdaptive, 21);
    assert(!fp.sendPausedHoldAck(22));           // old A guard refused; B preserved
    fp.pump(23);
    assert(!fp.sent.empty());
    assert(countTypeText(fp, 1) == 1);
    assert(countAnyTypeText(fp) == 1);
    bool sawTypeShow = false;
    for (size_t i = 0; i < fp.sent.size(); ++i) {
        const nbt::most::Msg &m = fp.sent[i];
        assert(m.data.size() >= 2 && rdBe16(&m.data[0]) == 0x1a);
        if (m.fkt == kTextareaSetText)
            assert(m.data == setText(0x1a, nbt::cameras::kindRu(1)));
        else if (m.fkt == kSetVisibility && m.data.size() >= 3 && m.data[2] != 0)
            sawTypeShow = true;
        else
            assert(false);
    }
    assert(sawTypeShow);
    TerminalSnapshot snap = fp.snapshot(23);
    assert(sawEvent(snap, 32, kGroupResultConfirmed, ElemType));
    assert(!sawEvent(snap, 31, kGroupResultConfirmed, ElemType));
    assert(sawEvent(snap, 31, kGroupResultCancelled, ElemType));
    assert(fp.core.fieldState(0x1a).stage == kStageAck);
    assert(cl.diagnostics().chosen == ElemType);
    // ACKed B is not repeated on the next update or a later update with the same content.
    fp.sent.clear();
    fp.pump(24);
    cl.updateAt(b, ElemType, ModeAdaptive, 25);
    fp.pump(25);
    cl.updateAt(b, ElemType, ModeAdaptive, 26);
    fp.pump(26);
    assert(fp.sent.empty());
    assert(cl.diagnostics().chosen == ElemType);
    puts("  camera switch before guard R29 OK");
}

// R30a: different types, stale ACK of already sent A after switch to B, and an
// independent confirmed sign that is never redrawn.
static void testCameraSwitchDifferentTypesAndStaleAck() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navSet(0x18, false, 10);
    fp.navSet(0x19, false, 10);
    fp.navSet(0x1a, false, 10);
    // Confirm only the sign first; it becomes the independent confirmed panel.
    Alert signOnly = alert(40, 1, 60, 350, 1000);
    cl.updateAt(signOnly, ElemSign, ModeAdaptive, 20);
    assert(cl.diagnostics().chosen == ElemSign);
    fp.pump(20);
    assert(fp.sent.size() > 0);
    assert(sawEvent(fp.snapshot(20), 40, kGroupResultConfirmed, ElemSign));
    assert(fp.core.fieldState(0x18).owner == kOwnerSpeedCam);
    fp.sent.clear();
    // A (type 1) is queued and paused after next(); B (type 2) replaces it.
    Alert a = alert(42, 1, 60, 350, 1000);
    Alert b = alert(43, 2, 60, 350, 1000);
    cl.updateAt(a, ElemSign | ElemType, ModeAdaptive, 100);
    assert(cl.diagnostics().chosen == (ElemSign | ElemType));
    assert(fp.pauseNext(100));
    assert(fp.paused.fkt == kTextareaSetText && rdBe16(&fp.paused.data[0]) == 0x1a);
    cl.updateAt(b, ElemSign | ElemType, ModeAdaptive, 101);
    assert(!fp.sendPausedHoldAck(102));          // A's stale call refused by guard
    fp.pump(103);
    assert(countTypeText(fp, 1) == 0);           // nothing for A
    assert(countTypeText(fp, 2) == 1);           // exactly one B type
    assert(countAnyTypeText(fp) == 1);
    assert(!fp.sawFkt(kAddBitmap));              // independent sign not redrawn
    TerminalSnapshot snap = fp.snapshot(103);
    assert(sawEvent(snap, 43, kGroupResultConfirmed, ElemType));
    assert(!sawEvent(snap, 42, kGroupResultConfirmed, ElemType));
    assert(sawEvent(snap, 42, kGroupResultCancelled, ElemType));
    // Already sent A: its ACK arrives after switch to B and must not confirm B.
    fp.sent.clear();
    Alert sentA = alert(44, 3, 60, 350, 1000);
    Alert nextB = alert(45, 4, 60, 350, 1000);
    cl.updateAt(sentA, ElemSign | ElemType, ModeAdaptive, 200);
    assert(fp.pauseNext(200));
    assert(fp.paused.fkt == kTextareaSetText && rdBe16(&fp.paused.data[0]) == 0x1a);
    assert(fp.sendPausedHoldAck(201));           // A is sent; ACK held
    cl.updateAt(nextB, ElemSign | ElemType, ModeAdaptive, 202);
    assert(fp.sawTextHandle(0x1a));              // A was really on the wire
    assert(countTypeText(fp, 3) == 1);
    uint32_t confirmsBefore = fp.stats().answers;
    fp.deliverHeldAck(203);                      // stale ACK for A after B switch
    TerminalSnapshot afterLate = fp.snapshot(203);
    assert(!sawEvent(afterLate, 44, kGroupResultConfirmed, ElemType));
    assert(!sawEvent(afterLate, 45, kGroupResultConfirmed, ElemType));
    assert(fp.core.fieldState(0x1a).stage != kStageAck);
    (void)confirmsBefore;
    fp.pump(204);
    assert(countTypeText(fp, 4) == 1);           // B sent and confirmed
    assert(countAnyTypeText(fp) == 2);           // A once, B once; no extra type
    assert(!fp.sawFkt(kAddBitmap));              // sign still not resent
    snap = fp.snapshot(204);
    assert(sawEvent(snap, 45, kGroupResultConfirmed, ElemType));
    assert(!sawEvent(snap, 44, kGroupResultConfirmed, ElemType));
    assert(fp.core.fieldState(0x1a).stage == kStageAck);
    // Next identical B update produces nothing.
    fp.sent.clear();
    cl.updateAt(nextB, ElemSign | ElemType, ModeAdaptive, 205);
    fp.pump(205);
    assert(fp.sent.empty());
    puts("  camera switch types and stale ACK R30 OK");
}

// R30b: a waiting package A is replaced by B before any of A is sent.
static void testCameraPendingPackageReplaced() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navSet(0x18, false, 10);
    fp.navSet(0x19, false, 10);
    fp.navSet(0x1a, false, 10);
    Alert s0 = alert(60, 1, 60, 350, 1000);
    cl.updateAt(s0, ElemSign, ModeAdaptive, 20);
    fp.pump(20);
    assert(sawEvent(fp.snapshot(20), 60, kGroupResultConfirmed, ElemSign));
    assert(fp.sawFkt(kAddBitmap));
    fp.sent.clear();
    // Block the queue with a paused sign change (limit 80).
    Alert s1 = alert(61, 1, 80, 350, 1000);
    cl.updateAt(s1, ElemSign, ModeAdaptive, 100);
    assert(cl.diagnostics().chosen == ElemSign);
    assert(fp.pauseNext(100));
    // A is queued while S is current; then B replaces A in the waiting slot.
    Alert a = alert(62, 1, 80, 350, 1000);
    cl.updateAt(a, ElemSign | ElemType, ModeAdaptive, 101);
    Alert b = alert(63, 2, 80, 350, 1000);
    cl.updateAt(b, ElemSign | ElemType, ModeAdaptive, 102);
    assert(!fp.sendPausedHoldAck(103));          // stale sign call refused
    fp.pump(104);
    assert(countTypeText(fp, 1) == 0);           // waiting A never sent
    assert(countTypeText(fp, 2) == 1);           // B sent once
    TerminalSnapshot snap = fp.snapshot(104);
    assert(sawEvent(snap, 63, kGroupResultConfirmed, ElemType));
    assert(sawEvent(snap, 63, kGroupResultConfirmed, ElemSign));
    assert(!sawEvent(snap, 62, kGroupResultConfirmed, ElemType));
    assert(sawEvent(snap, 62, kGroupResultCancelled, ElemType));
    assert(!sawEvent(snap, 61, kGroupResultConfirmed, ElemSign));
    // Next update for B causes no replays.
    fp.sent.clear();
    cl.updateAt(b, ElemSign | ElemType, ModeAdaptive, 105);
    fp.pump(105);
    assert(fp.sent.empty());
    puts("  pending package replacement R30 OK");
}

// R30c: refusal and timeout roll the panel back, suppress an endless retry of
// the same failed content, and allow recovery after an external change.
static void testCameraUpdateRefusalTimeoutRecovery() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navText(0x1a, "Street", 10);
    fp.navSet(0x1a, false, 10);
    Alert c0 = alert(80, 1, 60, 350, 1000);
    cl.updateAt(c0, ElemType, ModeAdaptive, 20);
    assert(cl.diagnostics().chosen == ElemType);
    fp.pump(20);
    assert(sawEvent(fp.snapshot(20), 80, kGroupResultConfirmed, ElemType));
    fp.sent.clear();
    // Refused switch to camera r (type 2): only one text call because the field
    // is already visible.
    Alert r = alert(81, 2, 60, 350, 1000);
    cl.updateAt(r, ElemType, ModeAdaptive, 100);
    assert(fp.pauseNext(100));
    assert(fp.paused.fkt == kTextareaSetText && rdBe16(&fp.paused.data[0]) == 0x1a);
    assert(fp.sendPausedHoldAck(101));
    assert(countTypeText(fp, 2) == 1);
    fp.errorHeld(102);
    assert(fp.core.fieldState(0x1a).stage == kStageRefused);
    assert(!sawEvent(fp.snapshot(102), 81, kGroupResultConfirmed, ElemType));
    // Same failed alert repeated: event processed, panel rolls back, no resend.
    fp.sent.clear();
    cl.updateAt(r, ElemType, ModeAdaptive, 103);
    fp.pump(103);
    assert(fp.sent.empty());
    cl.updateAt(r, ElemType, ModeAdaptive, 104);
    fp.pump(104);
    assert(fp.sent.empty());
    assert(countAnyTypeText(fp) == 0);
    // External alert change permits recovery.
    Alert rec = alert(82, 3, 60, 350, 1000);
    cl.updateAt(rec, ElemType, ModeAdaptive, 105);
    fp.pump(105);
    assert(countTypeText(fp, 3) == 1);
    assert(sawEvent(fp.snapshot(105), 82, kGroupResultConfirmed, ElemType));
    assert(fp.core.fieldState(0x1a).stage == kStageAck);
    fp.sent.clear();
    // Timeout of camera t (type 4): the unacknowledged mandatory call fails the
    // terminal and the group update times out. No automatic repeat of type 4.
    Alert t = alert(83, 4, 60, 350, 1000);
    cl.updateAt(t, ElemType, ModeAdaptive, 200);
    assert(fp.pauseNext(200));
    assert(fp.paused.fkt == kTextareaSetText && rdBe16(&fp.paused.data[0]) == 0x1a);
    assert(fp.sendPausedHoldAck(201));
    assert(countTypeText(fp, 4) == 1);
    const uint32_t timeoutAt = 201 + cfg.replyMs;
    fp.setNow(timeoutAt);
    fp.tick(timeoutAt);
    assert(fp.core.status() == kFailed);
    assert(sawEvent(fp.snapshot(timeoutAt), 83, kGroupResultTimeout, ElemType));
    fp.pausedAckValid = false;
    fp.setNow(timeoutAt + 1);
    fp.reset();
    assert(fp.core.status() == kReady);
    fp.sent.clear();
    cl.updateAt(t, ElemType, ModeAdaptive, timeoutAt + 2);
    fp.pump(timeoutAt + 2);
    if (!fp.sent.empty()) fp.pump(timeoutAt + 3);
    assert(countAnyTypeText(fp) == 0);           // failed type 4 is not replayed
    // Recovery with new content (type 5) succeeds.
    Alert rec2 = alert(84, 5, 60, 350, 1000);
    cl.updateAt(rec2, ElemType, ModeAdaptive, timeoutAt + 10);
    fp.pump(timeoutAt + 10);
    if (fp.sent.empty()) fp.pump(timeoutAt + 11);
    assert(countTypeText(fp, 5) == 1);
    assert(countTypeText(fp, 4) == 0);
    assert(sawEvent(fp.snapshot(timeoutAt + 12), 84, kGroupResultConfirmed, ElemType));
    puts("  camera update refusal/timeout recovery R30 OK");
}

static int countHandle(const FakePort &fp, uint16_t h) {
    int n = 0;
    for (size_t i = 0; i < fp.sent.size(); ++i) {
        const nbt::most::Msg &m = fp.sent[i];
        if (m.data.size() >= 2 && rdBe16(&m.data[0]) == h) ++n;
    }
    return n;
}

// R33: ambiguous-key overflow on one group does not block another group, the
// warning completes without hanging or a retry storm, a reused address without
// a proven new session keeps the block, and a proven boundary plus restored
// rights allows a new operation. (The exact 6WB exchange boundary is provisional.)
static void testAmbiguousOverflowParallelAndEnd() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navText(0x1a, "Street", 10);
    fp.navSet(0x18, false, 10); fp.navSet(0x19, false, 10);
    fp.navSet(0x23, false, 10); fp.navSet(0x24, false, 10);
    Alert a = alert(100, 1, 60, 350, 1000);
    cl.updateAt(a, ElemSign | ElemScale, ModeAdaptive, 20);
    assert(cl.diagnostics().chosen == (ElemSign | ElemScale));
    fp.pump(20);
    assert(sawEvent(fp.snapshot(20), 100, kGroupResultConfirmed, ElemSign));
    assert(sawEvent(fp.snapshot(20), 100, kGroupResultConfirmed, ElemScale));
    assert(fp.core.fieldState(0x23).owner == kOwnerSpeedCam);
    // Overflow the ambiguous table on ElemScale through real release sends and
    // managed reply loss (one distinct key per timed-out release call).
    uint32_t now = 100;
    for (int color = 1; color <= 65; ++color) {
        Batch rel("ambiguous");
        rel.add(kSetFillColor, setFillColor(0x23, (uint8_t)color));
        uint32_t serial = fp.submitRelease(ElemScale, rel, now);
        assert(serial != 0);
        nbt::most::Msg m;
        assert(fp.core.next(now, m));
        nbt::most::Msg actual = m;
        actual.src = fp.core.selfAddress();
        assert(fp.core.sendAllowed(actual, now));
        fp.tick(now + 700);
        uint8_t res = 0; uint32_t amb = 0;
        assert(fp.releaseResult(serial, res, amb));
        if (color < 65) assert(res == kClearTimeout);
        else assert(res == kClearAmbiguous && amb > 0);
        now += 701;
    }
    assert(fp.core.status() == kReady);
    assert(fp.core.stats().ambiguousOverflow > 0);
    TerminalSnapshot ov = fp.core.snapshot(now);
    assert((ov.overflowMask & ElemScale) != 0);
    assert((ov.blockedMask & ElemScale) != 0);
    // Another group (sign) still updates while scale is overflow-blocked and
    // no scale command is emitted.
    fp.sent.clear();
    Alert a2 = alert(100, 1, 80, 350, 1000);
    cl.updateAt(a2, ElemSign | ElemScale, ModeAdaptive, now + 10);
    assert(cl.diagnostics().chosen & ElemSign);
    assert((cl.diagnostics().chosen & ElemScale) == 0);
    fp.pump(now + 10);
    assert(fp.sawFkt(kAddBitmap));
    assert(countHandle(fp, 0x23) == 0 && countHandle(fp, 0x24) == 0);
    assert(lastEventResult(fp.snapshot(now + 10), ElemSign) == kGroupResultConfirmed);
    // Finish the warning without hang or repeats: only the sign cleanup is sent;
    // the blocked scale group is relinquished without retry.
    fp.sent.clear();
    const uint32_t endAt = now + 20;
    cl.updateAt(Alert(), 0, ModeAdaptive, endAt);
    assert(cl.diagnostics().chosen == 0);
    fp.pump(endAt);
    bool sawSignHide = false;
    for (size_t i = 0; i < fp.sent.size(); ++i) {
        const nbt::most::Msg &m = fp.sent[i];
        assert(m.data.size() >= 2 && rdBe16(&m.data[0]) == 0x18);
        if (m.fkt == kSetVisibility && m.data.size() >= 3 && m.data[2] == 0) sawSignHide = true;
    }
    assert(sawSignHide);
    assert(countHandle(fp, 0x23) == 0 && countHandle(fp, 0x24) == 0);
    fp.sent.clear();
    for (uint32_t t = endAt + 1; t <= endAt + 5; ++t) {
        cl.updateAt(Alert(), 0, ModeAdaptive, t);
        fp.pump(t);
    }
    assert(fp.sent.empty());                     // no retry storm after warning end
    assert(fp.core.status() != kFailed);         // yielding to route is fine, failure is not
    // Reusing the same addresses/session without a proven new boundary keeps
    // the overflow prohibition; another warning may update only the free group.
    const uint32_t reuseAt = endAt + 60000;
    fp.tick(reuseAt);
    fp.core.setLink(true, kSelf, reuseAt);
    fp.core.setHost(kHost, reuseAt);
    assert((fp.snapshot(reuseAt).overflowMask & ElemScale) != 0);
    fp.sent.clear();
    Alert again = alert(101, 1, 60, 350, 1000);
    cl.updateAt(again, ElemSign | ElemScale, ModeAdaptive, reuseAt + 1);
    assert(cl.diagnostics().chosen & ElemSign);
    assert((cl.diagnostics().chosen & ElemScale) == 0);
    fp.pump(reuseAt + 1);
    assert(countHandle(fp, 0x23) == 0 && countHandle(fp, 0x24) == 0);
    assert((fp.snapshot(reuseAt + 1).overflowMask & ElemScale) != 0);
    // Proven exchange boundary (link/session change) clears the table; after
    // fresh navigation evidence restores rights the scale is writable again.
    const uint32_t boundary = reuseAt + 100;
    fp.core.setLink(false, 0, boundary);
    fp.core.setLink(true, kSelf, boundary);
    assert((fp.snapshot(boundary).overflowMask & ElemScale) == 0);
    fp.navSet(0x17, true, boundary + 10);
    fp.navSet(0x18, false, boundary + 10);
    fp.navSet(0x19, false, boundary + 10);
    fp.navSet(0x23, false, boundary + 10);
    fp.navSet(0x24, false, boundary + 10);
    fp.sent.clear();
    Alert fresh = alert(102, 1, 70, 400, 1000);
    cl.updateAt(fresh, ElemSign | ElemScale, ModeAdaptive, boundary + 20);
    assert(cl.diagnostics().chosen == (ElemSign | ElemScale));
    fp.pump(boundary + 20);
    assert(countHandle(fp, 0x23) + countHandle(fp, 0x24) > 0);
    assert(sawEvent(fp.snapshot(boundary + 20), 102, kGroupResultConfirmed, ElemScale));
    assert(fp.snapshot(boundary + 20).overflowMask == 0);
    puts("  ambiguous overflow parallel/end R33 OK");
}

// Primary copy recognition must not self-block: with active navigation and all
// five groups, the first copy of our answer is only a provisional proof event;
// the following commands still go out, prove the recipient route and confirm
// every group. A second camera after 60 s must also be drawn and confirmed.
static void testCopiesDuringDrawDoNotSelfBlock() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navText(0x1a, "Street", 10);
    fp.navSet(0x18, false, 10); fp.navSet(0x19, false, 10);
    fp.navSet(0x1a, false, 10);
    fp.navSet(0x1b, false, 10); fp.navSet(0x1c, false, 10);
    fp.navSet(0x1f, false, 10); fp.navSet(0x20, false, 10);
    fp.navSet(0x23, false, 10); fp.navSet(0x24, false, 10);
    Alert a = alert(200, 1, 60, 350, 1000);
    cl.updateAt(a, ElemAll, ModeAdaptive, 20);
    assert(cl.diagnostics().chosen == ElemAll);
    fp.pump(20, true, true);
    assert(fp.sent.size() > 10);
    auto countHandles = [&](uint16_t h1, uint16_t h2) {
        int n = 0;
        for (size_t i = 0; i < fp.sent.size(); ++i) {
            const nbt::most::Msg &m = fp.sent[i];
            if (m.data.size() < 2) continue;
            const uint16_t h = rdBe16(&m.data[0]);
            if (h == h1 || (h2 && h == h2)) ++n;
        }
        return n;
    };
    assert(countHandles(0x18, 0x19) >= 3);
    assert(countHandles(0x1a, 0) >= 2);
    assert(countHandles(0x1b, 0x1c) >= 4);
    assert(countHandles(0x1f, 0x20) > 1);
    assert(countHandles(0x23, 0x24) > 1);
    TerminalSnapshot snap = fp.snapshot(20);
    assert(snap.blockedMask == 0);
    assert(snap.indirectBlockedMask == 0);
    const unsigned groups[5] = {ElemSign, ElemType, ElemDistance, ElemIcon, ElemScale};
    for (int i = 0; i < 5; ++i) {
        assert(lastEventResult(snap, groups[i]) == kGroupResultConfirmed);
        assert((fp.core.fieldState(groups[i] == ElemSign ? 0x18 :
                                   groups[i] == ElemType ? 0x1a :
                                   groups[i] == ElemDistance ? 0x1b :
                                   groups[i] == ElemIcon ? 0x1f : 0x23).owner) == kOwnerSpeedCam);
    }
    // Every answer had a copy; all of them count once the route is proven.
    assert(fp.core.stats().copies == (uint32_t)fp.sent.size());
    // 60 seconds later the next camera updates all five groups again.
    fp.tick(60020);
    fp.sent.clear();
    const uint32_t copiesBefore = fp.core.stats().copies;
    Alert b = alert(201, 2, 80, 250, 1000);
    cl.updateAt(b, ElemAll, ModeAdaptive, 60020);
    assert(cl.diagnostics().chosen == ElemAll);
    fp.pump(60020, true, true);
    assert(fp.sent.size() > 10);
    assert(countHandles(0x1a, 0) >= 1);
    assert(countHandles(0x1f, 0x20) > 1);
    assert(countHandles(0x23, 0x24) > 1);
    snap = fp.snapshot(60020);
    assert(snap.blockedMask == 0);
    assert(snap.indirectBlockedMask == 0);
    for (int i = 0; i < 5; ++i)
        assert(lastEventResult(snap, groups[i]) == kGroupResultConfirmed);
    assert(fp.core.stats().copies == copiesBefore + (uint32_t)fp.sent.size());
    // Warning end completes without a stale proof block or failure.
    fp.tick(60200);
    cl.updateAt(Alert(), 0, ModeAdaptive, 60200);
    fp.pump(60200, true, true);
    if (!fp.core.busy()) fp.pump(60201, true, true);
    assert(fp.core.status() != kFailed);
    assert((fp.snapshot(60202).blockedMask & ElemAll) == 0);
    puts("  copies during draw do not self-block OK");
}

// R35a: a refused switch commit after a confirmed redraw never starts/resets
// the 5000 ms stability timer; after more than 5000 ms without a full success
// the next conflict still counts as the second one (600 ms backoff).
static void testFullAckTimerSwitchRefusal() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    Alert a = alert(90, 1, 60, 350, 1000);
    cl.updateAt(a, ElemScale, ModePriority, 20);
    assert(cl.diagnostics().chosen & ElemScale);
    fp.pump(20);
    assert(sawEvent(fp.snapshot(20), 90, kGroupResultConfirmed, ElemScale));
    fp.sent.clear();
    // First conflict at 100: 300 ms backoff.
    fp.navSet(0x23, true, 100);
    fp.tick(399);
    cl.updateAt(a, ElemScale, ModePriority, 399);
    assert((cl.diagnostics().chosen & ElemScale) == 0);
    fp.pump(399);
    assert(fp.sent.empty());
    fp.tick(400);
    cl.updateAt(a, ElemScale, ModePriority, 400);
    assert(cl.diagnostics().chosen & ElemScale);
    fp.pump(400);                               // full success at T=400
    // Second scale content uses preparation on 0x24 and the switch commit.
    fp.sent.clear();
    Alert a2 = alert(90, 1, 60, 450, 1000);
    cl.updateAt(a2, ElemScale, ModePriority, 500);
    assert(cl.diagnostics().chosen & ElemScale);
    uint32_t t = 501;
    bool sawSwitch = false, refused = false;
    for (;;) {
        if (!fp.pauseNext(t)) break;
        nbt::most::Msg m = fp.paused;
        if (m.fkt == kSwitchVisibility) {
            sawSwitch = true;
            assert(fp.sendPausedHoldAck(t));
            fp.errorHeld(t + 1);
            refused = true;
            break;
        }
        assert(fp.sendPausedHoldAck(t));
        fp.deliverHeldAck(t + 1);
        t += 2;
    }
    assert(sawSwitch && refused);
    assert(lastEventResult(fp.snapshot(t + 2), ElemScale) == kGroupResultRefused);
    // More than 5000 ms passes without a complete successful update. The
    // conflict counter must not reset; the next conflict is the second one.
    uint32_t after = 5501;
    assert(t + 2 < after);
    fp.tick(after);
    fp.navSet(0x23, true, after);
    fp.tick(after + 599);
    cl.updateAt(a2, ElemScale, ModePriority, after + 599);
    assert((cl.diagnostics().chosen & ElemScale) == 0);
    fp.tick(after + 600);
    cl.updateAt(a2, ElemScale, ModePriority, after + 600);
    assert(cl.diagnostics().chosen & ElemScale);
    puts("  full ACK timer switch refusal R35 OK");
}

// R35b: an incomplete distance pair does not start the reset timer, while a
// complete success keeps its deadline across intermediate updates and each
// parallel group own timer.
static void testFullAckTimerDistanceAndParallel() {
    Config cfg = config();
    // Part 1: only the number half 0x1B is acknowledged; 0x1C stays unconfirmed.
    {
        ClusterT<FakePort> cl(cfg);
        FakePort &fp = cl.port;
        cl.start();
        fp.navSet(0x17, true, 10);
        Alert a = alert(91, 1, 60, 350, 1000);
        cl.updateAt(a, 0, ModePriority, 10);    // establish mode and alert id first
        assert(fp.core.takeover(ElemDistance, 10) != 0);
        fp.navSet(0x1b, true, 100);             // first conflict -> wait 300
        fp.tick(400);
        cl.updateAt(a, ElemDistance, ModePriority, 400);
        assert(cl.diagnostics().chosen & ElemDistance);
        uint32_t t = 401;
        for (int step = 0; step < 2; ++step) {
            assert(fp.pauseNext(t));
            assert(fp.paused.data.size() >= 2 && rdBe16(&fp.paused.data[0]) == 0x1b);
            assert(fp.sendPausedHoldAck(t));
            fp.deliverHeldAck(t + 1);
            t += 2;
        }
        assert(!sawEvent(fp.snapshot(t), 91, kGroupResultConfirmed, ElemDistance));
        // Advance over 5000 ms with only unsent 0x1C calls (no timeout yet).
        const uint32_t after = 5400;
        fp.setNow(after);
        fp.tick(after);
        fp.sent.clear();
        fp.navSet(0x1b, true, after);
        fp.tick(after + 599);
        cl.updateAt(a, ElemDistance, ModePriority, after + 599);
        assert((cl.diagnostics().chosen & ElemDistance) == 0);
        fp.tick(after + 600);
        cl.updateAt(a, ElemDistance, ModePriority, after + 600);
        assert(cl.diagnostics().chosen & ElemDistance);
        fp.pump(after + 600);
        if (fp.sent.empty()) fp.pump(after + 601);
        assert(fp.sawTextHandle(0x1b) && fp.sawTextHandle(0x1c));
        assert(sawEvent(fp.snapshot(after + 602), 91, kGroupResultConfirmed, ElemDistance));
    }
    // Part 2: complete sign and scale updates have separate deadlines; failed
    // intermediate updates do not move the 5000 ms reset of either group.
    {
        ClusterT<FakePort> cl(cfg);
        FakePort &fp = cl.port;
        cl.start();
        fp.navSet(0x17, true, 10);
        Alert base = alert(95, 1, 60, 350, 1000);
        cl.updateAt(base, ElemSign | ElemScale, ModePriority, 20);
        assert(cl.diagnostics().chosen == (ElemSign | ElemScale));
        fp.pump(20);
        assert(sawEvent(fp.snapshot(20), 95, kGroupResultConfirmed, ElemSign));
        assert(sawEvent(fp.snapshot(20), 95, kGroupResultConfirmed, ElemScale));
        fp.sent.clear();
        // Sign conflict at 100 -> 300 ms -> complete sign at 400 (deadline 5400).
        fp.navSet(0x18, true, 100);
        fp.tick(100);
        cl.updateAt(base, ElemSign | ElemScale, ModePriority, 100);
        assert((cl.diagnostics().chosen & ElemSign) == 0);
        assert(cl.diagnostics().chosen & ElemScale);
        fp.pump(100);
        fp.tick(400);
        cl.updateAt(base, ElemSign | ElemScale, ModePriority, 400);
        assert(cl.diagnostics().chosen == (ElemSign | ElemScale));
        fp.pump(400);
        assert(lastEventResult(fp.snapshot(400), ElemSign) == kGroupResultConfirmed);
        fp.sent.clear();
        // Scale conflict at 1000 -> 300 ms -> complete scale at 1300 (deadline 6300).
        fp.navSet(0x23, true, 1000);
        fp.tick(1000);
        cl.updateAt(base, ElemSign | ElemScale, ModePriority, 1000);
        assert((cl.diagnostics().chosen & ElemScale) == 0);
        assert(cl.diagnostics().chosen & ElemSign);
        fp.pump(1000);
        fp.tick(1300);
        cl.updateAt(base, ElemSign | ElemScale, ModePriority, 1300);
        assert(cl.diagnostics().chosen == (ElemSign | ElemScale));
        fp.pump(1300);
        assert(lastEventResult(fp.snapshot(1300), ElemScale) == kGroupResultConfirmed);
        fp.sent.clear();
        // Intermediate successful sign update at 2000 and scale update at 3000
        // must not move their reset deadlines.
        Alert signUpd = alert(95, 1, 70, 350, 1000);
        cl.updateAt(signUpd, ElemSign | ElemScale, ModePriority, 2000);
        assert(cl.diagnostics().chosen == (ElemSign | ElemScale));
        fp.pump(2000);
        assert(lastEventResult(fp.snapshot(2000), ElemSign) == kGroupResultConfirmed);
        fp.sent.clear();
        Alert bothUpd = alert(95, 1, 70, 450, 1000);
        cl.updateAt(bothUpd, ElemSign | ElemScale, ModePriority, 3000);
        assert(cl.diagnostics().chosen == (ElemSign | ElemScale));
        fp.pump(3000);
        assert(lastEventResult(fp.snapshot(3000), ElemScale) == kGroupResultConfirmed);
        fp.sent.clear();
        // Sign timer resets at its original 400+5000=5400 (not shifted by 2000).
        fp.tick(5400);
        fp.navSet(0x18, true, 5400);            // first conflict after reset -> 300
        fp.tick(5699);
        cl.updateAt(bothUpd, ElemSign | ElemScale, ModePriority, 5699);
        assert((cl.diagnostics().chosen & ElemSign) == 0);
        assert(cl.diagnostics().chosen & ElemScale);
        fp.tick(5700);
        cl.updateAt(bothUpd, ElemSign | ElemScale, ModePriority, 5700);
        assert(cl.diagnostics().chosen & ElemSign);
        fp.pump(5700);                          // redraw/confirm sign again
        fp.sent.clear();
        // Scale timer resets at its original 1300+5000=6300; sign events and its
        // 3000 update did not shift or reset the scale deadline.
        fp.tick(6300);
        fp.navSet(0x23, true, 6300);            // first conflict after reset -> 300
        fp.tick(6599);
        cl.updateAt(bothUpd, ElemSign | ElemScale, ModePriority, 6599);
        assert((cl.diagnostics().chosen & ElemScale) == 0);
        assert(cl.diagnostics().chosen & ElemSign);
        fp.tick(6600);
        cl.updateAt(bothUpd, ElemSign | ElemScale, ModePriority, 6600);
        assert(cl.diagnostics().chosen == (ElemSign | ElemScale));
    }
    puts("  full ACK timer distance/parallel R35 OK");
}

// R31: no repeated redraw of an unchanged priority sign after takeover.
static void testPrioritySignStableGeneration() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navText(0x1a, "Street", 10);
    Alert a = alert(51, 1, 60, 350, 1000);
    cl.updateAt(a, ElemSign, ModePriority, 20);
    assert(cl.diagnostics().chosen == ElemSign);
    fp.pump(20);
    int firstBitmaps = 0;
    for (size_t i = 0; i < fp.sent.size(); ++i) if (fp.sent[i].fkt == kAddBitmap) ++firstBitmaps;
    assert(firstBitmaps == 1);
    fp.sent.clear();
    cl.updateAt(a, ElemSign, ModePriority, 220);
    fp.pump(220);
    cl.updateAt(a, ElemSign, ModePriority, 420);
    fp.pump(420);
    assert(fp.sent.empty());
    // Limit change: exactly one new sign rendering.
    a.limit = 80;
    cl.updateAt(a, ElemSign, ModePriority, 520);
    fp.pump(520);
    int nextBitmaps = 0;
    for (size_t i = 0; i < fp.sent.size(); ++i) if (fp.sent[i].fkt == kAddBitmap) ++nextBitmaps;
    assert(nextBitmaps == 1);
    fp.sent.clear();
    // Real external overwrite and retake must still redraw after recovery.
    fp.navSet(0x18, true, 600);
    cl.updateAt(a, ElemSign, ModePriority, 610);
    assert(cl.diagnostics().chosen == 0);
    fp.tick(610 + 300);
    cl.updateAt(a, ElemSign, ModePriority, 610 + 300);
    assert(cl.diagnostics().chosen == ElemSign);
    fp.pump(610 + 300);
    int redrawBitmaps = 0;
    for (size_t i = 0; i < fp.sent.size(); ++i) if (fp.sent[i].fkt == kAddBitmap) ++redrawBitmaps;
    assert(redrawBitmaps == 1);
    fp.sent.clear();
    cl.updateAt(a, ElemSign, ModePriority, 610 + 301);
    fp.pump(610 + 301);
    assert(fp.sent.empty());
    puts("  priority sign stable generation R31 OK");
}

// Camera type text: full name in 0x1A, optional scrolling controlled by the
// setting, while distance stays only in 0x1B/0x1C and never moves to 0x1A.
static void testCameraTypeScroll() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navSet(0x1a, false, 10); fp.navSet(0x1b, false, 10); fp.navSet(0x1c, false, 10);
    Alert a = alert(77, 42, 80, 350, 1000);
    // Static mode sends the full name at once.
    cl.updateAt(a, ElemType, ModeAdaptive, 20, false);
    fp.pump(20);
    assert(countTypeText(fp, 42) == 1);
    assert(countAnyTypeText(fp, 0x1b) == 0);
    assert(countAnyTypeText(fp, 0x1c) == 0);
    fp.sent.clear();
    // Scrolling mode starts with a shorter window and advances after the pause.
    cl.updateAt(a, ElemType, ModeAdaptive, 1000, true);
    fp.pump(1000);
    std::vector<uint8_t> first;
    for (size_t i = 0; i < fp.sent.size(); ++i)
        if (fp.sent[i].fkt == kTextareaSetText && rdBe16(&fp.sent[i].data[0]) == 0x1a)
            first = fp.sent[i].data;
    assert(!first.empty());
    assert(first != setText(0x1a, nbt::cameras::kindRu(42)));
    fp.sent.clear();
    // No movement during the pause.
    cl.updateAt(a, ElemType, ModeAdaptive, 2000, true);
    fp.pump(2000);
    assert(countAnyTypeText(fp, 0x1a) == 0);
    cl.updateAt(a, ElemType, ModeAdaptive, 2500, true);
    fp.pump(2500);
    bool moved = false;
    for (size_t i = 0; i < fp.sent.size(); ++i)
        if (fp.sent[i].fkt == kTextareaSetText && rdBe16(&fp.sent[i].data[0]) == 0x1a &&
            fp.sent[i].data != first) moved = true;
    assert(moved);
    fp.sent.clear();
    // Switching the setting off sends the full name again.
    cl.updateAt(a, ElemType, ModeAdaptive, 2600, false);
    fp.pump(2600);
    assert(countTypeText(fp, 42) == 1);
    puts("  camera type full name and scroll OK");
}

// R36: continuous factory-navigation traffic during a priority-owned sign and
// coordinated hand-off after the warning; navigation keeps frame/text intact.
static void testPriorityContinuousNavHandoff() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navText(0x1a, "Street", 10);
    const Alert a = alert(91, 1, 60, 350, 1000);
    cl.updateAt(a, ElemSign, ModePriority, 20);
    assert(cl.diagnostics().chosen == ElemSign && cl.diagnostics().priority == 1);
    fp.pump(20);
    assert(fp.sawFkt(kAddBitmap));
    assert(!fp.sawTextHandle(0x1a));
    assert(!fp.sawHandle(kSetVisibility, 0x17));
    // 30 s of continuous navigation updates on its own fields must not break priority.
    for (uint32_t t = 300; t <= 30000; t += 300) {
        fp.navText(0x1a, (t / 300) % 2 ? "Street" : "Street ", t);
        fp.navSet(0x1c, false, t);
        cl.updateAt(a, ElemSign, ModePriority, t);
        assert(cl.diagnostics().chosen == ElemSign);
        fp.pump(t);
    }
    assert(fp.core.fieldState(0x18).owner == kOwnerSpeedCam);
    assert(fp.core.fieldState(0x1a).owner == kOwnerFactoryNav);
    // Warning ends: own sign is cleared, foreign frame/text stay untouched, and
    // navigation continues on the next update without SpeedCam sending anything.
    fp.sent.clear();
    cl.updateAt(Alert(), 0, ModePriority, 30310);
    fp.pump(30310);
    assert(fp.sawHandle(kSetVisibility, 0x18));
    assert(fp.core.fieldState(0x17).owner == kOwnerFactoryNav);
    assert(fp.core.fieldState(0x1a).owner == kOwnerFactoryNav);
    fp.sent.clear();
    fp.navText(0x1a, "Next", 30500);
    cl.updateAt(Alert(), 0, ModePriority, 30510);
    fp.pump(30510);
    assert(fp.sent.empty());
    assert(fp.core.fieldState(0x1a).owner == kOwnerFactoryNav);
    puts("  priority continuous nav handoff R36 OK");
}

// Switching away from priority must clear our fields and let free/adaptive
// reclaim them without restarting the daemon (using confirmed cleanup).
static void testModeSwitchRestoresAdaptive() {
    Config cfg = config();
    ClusterT<FakePort> cl(cfg);
    FakePort &fp = cl.port;
    cl.start();
    fp.navSet(0x17, true, 10);
    fp.navText(0x1a, "Street", 10);
    Alert a = alert();
    cl.updateAt(a, ElemSign, ModePriority, 20);
    fp.pump(20);
    assert(cl.diagnostics().chosen == ElemSign);
    assert(fp.core.fieldState(0x18).owner == kOwnerSpeedCam);
    assert(fp.sawFkt(kAddBitmap));
    fp.sent.clear();
    // Tap "Adaptive" in the menu while the same warning is active.
    cl.updateAt(a, ElemSign, ModeAdaptive, 100);
    assert(cl.diagnostics().chosen == 0);
    fp.pump(100);
    bool hidSign = false;
    for (size_t i = 0; i < fp.sent.size(); ++i)
        if (fp.sent[i].fkt == kSetVisibility && rdBe16(&fp.sent[i].data[0]) == 0x18 && fp.sent[i].data[2] == 0)
            hidSign = true;
    assert(hidSign);
    // After the confirmed cleanup and ownership handoff, adaptive re-borrows
    // the released field within the normal update loop (no restart).
    uint32_t t = 200;
    for (int i = 0; i < 5 && cl.diagnostics().chosen != ElemSign; ++i, t += 100) {
        cl.updateAt(a, ElemSign, ModeAdaptive, t);
        fp.pump(t);
    }
    assert(cl.diagnostics().chosen == ElemSign);
    assert(fp.core.fieldState(0x18).owner == kOwnerSpeedCam);
    // Same live switch back to free mode after another priority takeover.
    for (int i = 0; i < 5 && cl.diagnostics().chosen != ElemSign; ++i, t += 100) {
        cl.updateAt(a, ElemSign, ModePriority, t);
        fp.pump(t);
    }
    assert(cl.diagnostics().chosen == ElemSign);
    for (int i = 0; i < 8; ++i, t += 100) {
        cl.updateAt(a, ElemSign, ModeFree, t);
        fp.pump(t);
        if (cl.diagnostics().chosen == ElemSign && fp.core.fieldState(0x18).owner == kOwnerSpeedCam &&
            fp.core.fieldState(0x18).visible == 2)
            break;
    }
    assert(cl.diagnostics().chosen == ElemSign);
    assert(fp.core.fieldState(0x18).owner == kOwnerSpeedCam);
    puts("  mode switch restores adaptive/free live OK");
}

int main() {
    testAdaptiveExample();
    testCameraTypeScroll();
    testPrioritySignOnly();
    testModeFreeNavActive();
    testWakeRequiresEvidence();
    testGuardAfterNext();
    testDistancePartialCleanup();
    testFrameHideAfterCleanup();
    testPriorityBackoffRetry();
    testEmptyFrameAndNextCamera();
    testReleaseOwnershipKeepsRoute();
    testTickClaimDoesNotGrantRights();
    testCameraSwitchSameTypeBeforeGuard();
    testCameraSwitchDifferentTypesAndStaleAck();
    testCameraPendingPackageReplaced();
    testCameraUpdateRefusalTimeoutRecovery();
    testAmbiguousOverflowParallelAndEnd();
    testCopiesDuringDrawDoNotSelfBlock();
    testFullAckTimerSwitchRefusal();
    testFullAckTimerDistanceAndParallel();
    testPrioritySignStableGeneration();
    testPriorityContinuousNavHandoff();
    testModeSwitchRestoresAdaptive();
    puts("test_cluster_integration OK");
    return 0;
}
