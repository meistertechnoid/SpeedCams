// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "cluster/hud_terminal.hpp"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <algorithm>
#include <string.h>
#include <time.h>

namespace nbt {
namespace hudterm {

namespace {

uint32_t nowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec / 1000000);
}

// ms left of a span that started at `from`, 0 once it has passed.
uint32_t left(uint32_t from, uint32_t span, uint32_t now) {
    uint32_t gone = now - from;
    return gone >= span ? 0 : span - gone;
}

struct MeasureFormSpec {
    bool marked;      // [handle][01] instead of bare [handle]
    uint8_t txType;   // 0 or 4
    const char* name; // "marked" / "bare"
};

// The ImageGetSize request forms. 6WA answers the bare form on handle 5; a
// 6WB may answer only the marked form, and on transmission type 4. The F31
// capture used the marked form; the F54/6WA form is bare.
int measureFormList(uint8_t instance, uint16_t handle, MeasureFormSpec* out) {
    static const MeasureFormSpec kHud6wb[4] = {
        {true, 4, "marked"}, {true, 0, "marked"}, {false, 4, "bare"}, {false, 0, "bare"}
    };
    static const MeasureFormSpec kCluster6wa[4] = {
        {false, 0, "bare"}, {true, 0, "marked"}, {false, 4, "bare"}, {true, 4, "marked"}
    };
    static const MeasureFormSpec kHud8202[4] = {
        {true, 4, "marked"}, {false, 0, "bare"}, {true, 0, "marked"}, {false, 4, "bare"}
    };
    const MeasureFormSpec* list = kHud6wb;
    if (instance == 2) list = kHud8202;
    else if (handle == 0x05) list = kCluster6wa;
    for (int i = 0; i < 4; ++i) out[i] = list[i];
    return 4;
}

MeasureFormSpec measureFormAt(uint8_t instance, uint16_t handle, int idx) {
    MeasureFormSpec list[4];
    const int n = measureFormList(instance, handle, list);
    MeasureFormSpec none = {false, 0, "none"};
    if (idx < 0 || idx >= n) return none;
    return list[idx];
}

// A six-byte [handle][w][h] answer, or the seven-byte marked form
// [handle][01][w][h]. The F31 hardware capture returns the six-byte form;
// the seven-byte form has the selector byte before the dimensions.
// First bytes of an unexpected reply for the log: "00 1F 01 ...".
std::string hexBytes(const uint8_t* data, size_t len, size_t max = 12) {
    static const char kHex[] = "0123456789ABCDEF";
    std::string out;
    if (!data) len = 0;
    for (size_t i = 0; i < len && i < max; ++i) {
        if (i) out.push_back(' ');
        out.push_back(kHex[(data[i] >> 4) & 0x0f]);
        out.push_back(kHex[data[i] & 0x0f]);
    }
    if (len > max) out += " ...";
    return out;
}

bool sizeAnswerValues(const most::View& m, uint16_t handle, int& w, int& h) {
    if (m.fkt != kGetSize) return false;
    if (m.op != most::kOpResultAck && m.op != most::kOpStatus) return false;
    if (m.len == 6) {
        if (rdBe16(m.data) != handle) return false;
        w = rdBe16(m.data + 2);
        h = rdBe16(m.data + 4);
        return true;
    }
    if (m.len == 7 && m.data[2] == 1) {
        if (rdBe16(m.data) != handle) return false;
        w = rdBe16(m.data + 3);
        h = rdBe16(m.data + 5);
        return true;
    }
    return false;
}

} // namespace

static bool draws(const most::View& m);
static unsigned field(unsigned h);
static unsigned bitFor(unsigned h);
static unsigned overwriteBits(unsigned h);
static bool isWriteFkt(uint16_t fkt);

const char* statusName(Status s) {
    switch (s) {
        case kOffline: return "offline";
        case kReady: return "ready";
        case kNavActive: return "factory-nav";
        case kFailed: return "failed";
    }
    return "?";
}

const char* submitResultName(SubmitResult r) {
    switch (r) {
        case kQueued: return "queued";
        case kReplaced: return "replaced";
        case kMerged: return "merged";
        case kNotReady: return "not-ready";
        case kRefused: return "refused";
    }
    return "?";
}

// ---- Core ----------------------------------------------------------------------------------------------------------

const char* clearResultName(ClearResult r) {
    switch (r) {
        case kClearAck: return "ConfirmAck";
        case kClearQueueEmpty: return "QueueEmpty";
        case kClearRefused: return "Refused";
        case kClearLinkLost: return "LinkLost";
        case kClearTimeout: return "Timeout";
        case kClearCancelled: return "Cancelled";
        case kClearAmbiguous: return "Ambiguous";
        case kClearNone: return "Pending";
    }
    return "?";
}

Core::Core(const Config& cfg)
    : cfg_(cfg), linkUp_(false), everUp_(false), hostSeen_(false), self_(0), host_(0), failed_(false), navActive_(false), routeOn_(false),
      frameOff_(false), ownedMask_(0), overwrites_(0),
      lastNavMs_(0), hidden_(0), shared_(0), unknownMask_(0), baselineFree_(0x1Fu), indirectBlocked_(0),
      indirectPersistentMask_(0), foreignPreparingMask_(0),
      backoffMask_(0), connectionEpoch_(0), alertId_(0),
      status_(kOffline), changed_(false), haveCurrent_(false),
      nextCall_(0), testErrors_(0), testSent_(0), batchStartMs_(0), recent_(cfg.copyMs), tag_(1), epoch_(0),
      releaseSerial_(0), haveCurrentRelease_(false), currentReleaseSerial_(0),
      measureDue_(false), measureInFlight_(false), measureLate_(false), measureUnsent_(false),
      measureListening_(false), measureExhausted_(false), measureRefused_(false), measureAnyTimeout_(false),
      measureForm_(0), measureTag_(0), lastNextWasMeasure_(false), measureSentMs_(0),
      haveSize_(false), sizeW_(0), sizeH_(0),
      haveMovedTo_(false), compactSize_(false), proofPending_(false), currentNative_(false), ownFrameOn_(false),
      barsHidden_(false), sendingRestore_(false), frameOffSeen_(false), sendingHide_(false), restoreDue_(false),
      nativeGeneration_(0),
      textRefusals_(0), lastRefusedText_(0), bitmapFailures_(0) {
    if (cfg_.maxInFlight == 0) cfg_.maxInFlight = 1;
    memset(&stats_, 0, sizeof(stats_));
    nextIndirectId_ = 1;
    nextCopyId_ = 1;
    confirmedHandles_ = 0;
    nextEventSeq_ = 1;
    nextUpdateAutoId_ = 1;
    ambiguousOverflowMask_ = 0;
    overflowLogMs_ = 0;
    for (int i = 0; i < 6; ++i) groupEpoch_[i] = 0;
    for (int i = 0; i < 5; ++i) {
        conflictCount_[i] = 0; backoffUntilMs_[i] = 0; stabilityUntilMs_[i] = 0;
        backoffPaused_[i] = false; confirmTracking_[i] = false; confirmStartMs_[i] = 0;
        groupPrepConfirmed_[i] = false;
    }
}

bool Core::measuredSize(int& w, int& h) const {
    if (!haveSize_) return false;
    w = sizeW_;
    h = sizeH_;
    return true;
}

void Core::note(const char* fmt, ...) {
    if (!cfg_.logLine) return;
    char line[192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    cfg_.logLine(line, cfg_.logUser);
}

void Core::beginMeasure() {
    cancelMeasure();
    if (!cfg_.measureHandle) return;
    measureDue_ = true;
    measureListening_ = true;
}

void Core::cancelMeasure() {
    measureDue_ = false;
    measureInFlight_ = false;
    measureLate_ = false;
    measureUnsent_ = false;
    measureListening_ = false;
    measureExhausted_ = false;
    measureRefused_ = false;
    measureAnyTimeout_ = false;
    measureForm_ = 0;
    measureTag_ = 0;
}

// The current form got no size: try the next form. Once all forms are done,
// an explicit refusal on every form ends the session; otherwise keep listening
// for a late answer while the defaults stand.
void Core::nextMeasureForm(uint32_t now, bool refused, const char* why) {
    (void)now;
    (void)why;
    measureDue_ = false;
    measureInFlight_ = false;
    measureLate_ = false;
    measureUnsent_ = false;
    if (!refused) measureAnyTimeout_ = true;
    const int count = cfg_.measureForms ? 4 : 1;
    ++measureForm_;
    if (measureForm_ < count) {
        measureListening_ = true;
        measureExhausted_ = false;
        measureRefused_ = false;
        measureDue_ = true;
        return;
    }
    if (!measureAnyTimeout_ && refused) {
        measureListening_ = false;
        measureExhausted_ = false;
        measureRefused_ = true;
        note("refused-all inst=%u handle=0x%02X forms=%d",
             (unsigned)cfg_.instance, cfg_.measureHandle, count);
    } else {
        measureListening_ = true;
        measureExhausted_ = true;
        measureRefused_ = false;
        note("exhausted inst=%u handle=0x%02X forms=%d timeout=1",
             (unsigned)cfg_.instance, cfg_.measureHandle, count);
    }
}

void Core::noteField(uint16_t h, uint8_t role, uint8_t owner, uint16_t fkt, uint32_t now,
                     int visible, int preparing, uint8_t stage) {
    if (h == 0 || h > kMaxHandle) return;
    FieldState& f = fields_[h];
    if (role) f.role = role;
    if (owner) f.owner = owner;
    f.lastFkt = fkt;
    f.stamp = now;
    if (visible >= 0) f.visible = (uint8_t)visible;
    if (preparing >= 0) {
        f.preparing = (uint8_t)preparing;
        if (preparing == 0) f.preparingOwner = kPrepareNone;
    }
    if (stage) f.stage = stage;
    if (visible == 2) { f.preparing = 0; f.preparingOwner = kPrepareNone; }
}

FieldState Core::fieldState(uint16_t h) const {
    if (h == 0 || h > kMaxHandle) return FieldState();
    return fields_[h];
}

bool Core::fieldOwnedBySpeedCam(uint16_t h) const {
    return h != 0 && h <= kMaxHandle && fields_[h].owner == kOwnerSpeedCam;
}

bool Core::okLinkState() const {
    return linkUp_ && self_ && host_ && !failed_;
}

// Per-address evidence of an ordinary write right, independent of navActive_ and
// the route timer. Initial cold-start free evidence lasts until the first
// navigation command; after that only explicit hidden permission or our own
// confirmed content opens a field/group.
unsigned Core::evidenceRights() const {
    unsigned mask = baselineFree_ & 0x1Fu;
    const uint16_t pair[5][2] = {{0x18,0x19},{0x1a,0x1a},{0x1b,0x1c},{0x1f,0x20},{0x23,0x24}};
    for (unsigned i = 0; i < 5; ++i) {
        const unsigned bit = 1u << i;
        bool anyOwn = false;
        for (unsigned k = 0; k < 2; ++k) {
            const uint16_t h = pair[i][k];
            if (k == 1 && h == pair[i][0]) break;
            if (fields_[h].owner == kOwnerSpeedCam) anyOwn = true;
        }
        bool ok = true;
        for (unsigned k = 0; k < 2 && ok; ++k) {
            const uint16_t h = pair[i][k];
            if (k == 1 && h == pair[i][0]) break;
            const FieldState& f = fields_[h];
            if (f.preparingOwner == kPrepareForeign || f.preparingOwner == kPrepareUnknown) { ok = false; break; }
            if (f.owner == kOwnerSpeedCam) continue;
            if (f.owner == kOwnerFactoryNav) {
                if (!(f.permission && f.visible == 1)) ok = false;
                continue;
            }
            // owner None / unknown: free with explicit hidden permission, after
            // our own confirmed cleanup of a released group, or as the passive
            // half of a group we already own (except sign 0x19 when navigation
            // explicitly took it, handled by owner above).
            if ((f.permission || f.releaseConfirmed) && f.visible == 1) continue;
            if (anyOwn) {
                // Passive halves (0x19, or hidden buffer not yet written) do not
                // block an active own group. For distance require both halves.
                if (i == 2) { ok = false; break; }
                continue;
            }
            ok = false;
        }
        if (ok) mask |= bit;
    }
    return mask & 0x1Fu;
}

unsigned Core::ordinaryRights() const {
    if (!okLinkState()) return 0;
    if (status_ != kReady && status_ != kNavActive) return 0;
    return (evidenceRights() | ownedMask_) & 0x1Fu;
}

unsigned Core::allowedGroupBits() const {
    return ordinaryRights() & ~(indirectBlocked_ | unknownMask_ | foreignPreparingMask_ | backoffMask_ |
                                ambiguousOverflowMask_) & (0x1Fu | 32u);
}

bool Core::isBlockedGroup(unsigned groupBits) const {
    const unsigned block = (indirectBlocked_ | unknownMask_ | foreignPreparingMask_ | backoffMask_) & 0x1Fu;
    return (groupBits & 0x1Fu & block) != 0;
}

void Core::bumpGroupEpoch(unsigned groupBits) {
    for (int i = 0; i < 5; ++i)
        if (groupBits & (1u << i)) ++groupEpoch_[i];
    if (groupBits & 32u) ++groupEpoch_[5];
}

void Core::clearUnknownBits(unsigned groupBits) {
    const unsigned keep = ~(groupBits & 0x1Fu);
    unknownMask_ &= keep;
}

void Core::clearIndirect(unsigned groupBits) {
    const unsigned clear = groupBits;
    if (indirectBlocked_ & clear) {
        indirectBlocked_ &= ~clear;
        bumpGroupEpoch(clear);
    }
}

void Core::recomputeForeignPreparing() {
    unsigned mask = 0;
    for (uint16_t h = 0x18; h <= 0x24; ++h) {
        if (fields_[h].preparingOwner == kPrepareForeign) mask |= elementBitForHandle(h);
        if (fields_[h].preparingOwner == kPrepareUnknown) mask |= elementBitForHandle(h);
    }
    foreignPreparingMask_ = mask & 0x1Fu;
}

void Core::resetTimers(unsigned groupMask, uint32_t now) {
    (void)now;
    for (int i = 0; i < 5; ++i) {
        if (!(groupMask & (1u << i))) continue;
        conflictCount_[i] = 0;
        backoffUntilMs_[i] = 0;
        stabilityUntilMs_[i] = 0;
        backoffPaused_[i] = false;
        confirmTracking_[i] = false;
        confirmStartMs_[i] = 0;
    }
    backoffMask_ &= ~(groupMask & 0x1Fu);
}

void Core::noteConflict(unsigned groupBits, uint32_t now) {
    for (int i = 0; i < 5; ++i) {
        if (!(groupBits & (1u << i))) continue;
        ++conflictCount_[i];
        confirmTracking_[i] = false;
        confirmStartMs_[i] = 0;
        if (conflictCount_[i] >= 4) {
            backoffPaused_[i] = true;
            stabilityUntilMs_[i] = now + 2000;
            backoffUntilMs_[i] = stabilityUntilMs_[i];
        } else {
            const uint32_t wait = conflictCount_[i] == 1 ? 300 : conflictCount_[i] == 2 ? 600 : 1200;
            backoffPaused_[i] = false;
            stabilityUntilMs_[i] = 0;
            backoffUntilMs_[i] = now + wait;
        }
        backoffMask_ |= (1u << i);
    }
}

void Core::noteGroupSuccess(unsigned groupBits, uint32_t now) {
    for (int i = 0; i < 5; ++i) {
        if (!(groupBits & (1u << i))) continue;
        if (backoffMask_ & (1u << i)) continue;
        if (!(ownedMask_ & (1u << i))) continue;
        if (!confirmTracking_[i]) {
            confirmTracking_[i] = true;
            confirmStartMs_[i] = now;
        }
    }
}

void Core::setAlertId(uint32_t id, uint32_t now) {
    if (alertId_ == id) return;
    alertId_ = id;
    cancelReleases(now);
    cancelGroupUpdates(0x1Fu, kGroupResultCancelled, now, true);
    resetTimers(0x1Fu, now);
}

void Core::resetBackoff(uint32_t now) {
    resetTimers(0x1Fu, now);
}

// Geometry remains usable while the optional destructive hide capability waits for fresh evidence.
void Core::identityChanged(bool initial) {
    shared_=hidden_=0;
    ownedMask_=0;overwrites_=0;
    unknownMask_=initial?0:0x1Fu; baselineFree_=initial?0x1Fu:0;
    indirectBlocked_=0; indirectPersistentMask_=0; foreignPreparingMask_=0; backoffMask_=0;
    indirectEvents_.clear(); copyCandidates_.clear(); peerRoutes_.clear();
    ambiguousOverflowMask_=0; overflowLogMs_=0;
    for (int i=0;i<6;++i) groupEpoch_[i]=0;
    confirmedHandles_=0;
    for (int i=0;i<5;++i) groupUpdates_[i]=GroupUpdate();
    ++connectionEpoch_;
    for (int i=0;i<5;++i) {
        conflictCount_[i]=0; backoffUntilMs_[i]=0; stabilityUntilMs_[i]=0;
        backoffPaused_[i]=false; confirmTracking_[i]=false; confirmStartMs_[i]=0;
        groupPrepConfirmed_[i]=false;
    }
    groupEvents_.clear();
    for (unsigned i=0;i<=kMaxHandle;++i) fields_[i]=FieldState();
    foreignCmds_.clear();
    ambiguousKeys_.clear();
    for (size_t i=0;i<releases_.size();++i)
        if (!releases_[i].finished) { releases_[i].result=kClearLinkLost; releases_[i].finished=true; ++stats_.releaseLinkLost; }
    compactSize_ = proofPending_ = ownFrameOn_ = false;
    ++nativeGeneration_;
    cancelMeasure();
    if (cfg_.measureHandle && !haveSize_) beginMeasure();
}

bool Core::nativeReady() const {
    return cfg_.nativeBars && cfg_.maxBatch >= 2 && cfg_.navFrame == 1 && cfg_.measureHandle == 5 && compactSize_ && ownFrameOn_ && status_ == kReady;
}

// The bars we hid, back on show: the cluster's own strips belong to the cluster whenever we are not drawing over them.
// Only the handles we actually hid and that the profile does not pin itself (a manual NBT_HUD_HIDE keeps its own path).
// Built as a native batch, so every call is re-validated under MOST's send lock like the hides, and answer timeouts are
// skipped instead of failing the terminal.
bool Core::installNativeRestore() {
    if (!barsHidden_ || !host_ || !linkUp_ || !self_) return false;
    restoreDue_ = false;
    Batch b("native bars back");
    for (int h = 21; h <= 22; ++h)
        if (!cfg_.handles.has(h)) b.add(kSetVisibility, setVisibility(h, true), false, true);
    if (b.calls.empty()) {                 // both pinned by hand: nothing of ours to put back
        barsHidden_ = false;
        return false;
    }
    current_ = b;
    currentNative_ = true;
    sendingRestore_ = true;
    barsHidden_ = false;
    haveCurrent_ = true;
    nextCall_ = 0;
    batchStartMs_ = 0;
    ++stats_.batches;
    return true;
}

void Core::requestNativeRestore(uint32_t now) {
    if (!barsHidden_) return;
    restoreDue_ = true;
    if (!haveCurrent_ && inFlight_.empty() && pending_.empty()) installNativeRestore();
}

// Reads the batch that just finished: was our panel switched on (hide the strips again) and was it switched off (give
// them back -- #346 review). The two are separate facts: an identity change also clears ownFrameOn_, and that alone is
// not our frame going off.
bool Core::wantsNativeBars() {
    bool refresh = false;
    frameOffSeen_ = false;
    for (size_t i = 0; i < current_.calls.size(); ++i) {
        const Call& c = current_.calls[i];
        if (c.fkt == kSetVisibility && c.handle() == cfg_.navFrame) {
            ownFrameOn_ = c.payload[2] != 0;
            frameOffSeen_ = !ownFrameOn_;
            refresh = true;
        }
        if (c.fkt == kTextareaSetText && (c.handle() == 3 || c.handle() == 4)) refresh = true;
    }
    return ownFrameOn_ && refresh;
}

bool Core::nativeSendAllowed(const most::Msg& m, uint32_t generation, uint32_t now) {
    bool payload = m.data == setVisibility(21,false) || m.data == setVisibility(22,false) ||
                   (sendingRestore_ && (m.data == setVisibility(21,true) || m.data == setVisibility(22,true)));
    if (!currentNative_ || !(sendingRestore_ || nativeReady()) || generation != nativeGeneration_ || m.src != self_ ||
        m.dst != host_ || m.fblock != kFBlock || m.inst != cfg_.instance || m.fkt != kSetVisibility || !payload) return false;
    bool pending = false;
    for (size_t i = 0; i < inFlight_.size(); ++i)
        if (inFlight_[i].fkt == m.fkt && inFlight_[i].handle == rdBe16(&m.data[0])) {
            inFlight_[i].sentMs = now; // reply timeout starts after waiting for the physical send lock
            pending = true;
        }
    if (!pending) return false;
    if (sendingHide_) barsHidden_ = true;   // the hide is going out now: the strips are ours to put back
    recent_.add(m.fkt,rdBe16(&m.data[0]),now);
    return true;
}

void Core::nativeNotSent(const most::Msg& m, uint32_t stamp, uint32_t now) {
    const uint16_t h = rdBe16(&m.data[0]);
    recent_.remove(m.fkt,h,stamp);
    for (size_t i = 0; i < inFlight_.size(); ++i)
        if (inFlight_[i].fkt == m.fkt && inFlight_[i].handle == h) { inFlight_.erase(inFlight_.begin()+i); break; }
    if (currentNative_) nextCall_ = current_.calls.size();
    finishIfDone(now);
}

uint32_t Core::textRefusals(uint16_t* lastHandle) const {
    if (lastHandle) *lastHandle = lastRefusedText_;
    return textRefusals_;
}

void Core::dropWork(uint32_t now) {
    cancelGroupUpdates(0x1Fu, kGroupResultCancelled, now, true);
    const bool lost = !linkUp_ || failed_ || !self_ || !host_;
    if (lost) {
        for (size_t i = 0; i < releases_.size(); ++i)
            if (!releases_[i].finished) {
                releases_[i].result = kClearLinkLost; releases_[i].finished = true; ++stats_.releaseLinkLost;
            }
        haveCurrentRelease_ = false; currentReleaseSerial_ = 0;
    }
    // Release cleanup keeps going across a navigation status change, but not across a lost session.
    Batch keptCurrent;
    bool keepCurrent = false;
    std::vector<Batch> keepPending;
    if (!lost) {
        if (haveCurrent_ && current_.isRelease) { keptCurrent = current_; keepCurrent = true; }
        else if (haveCurrent_) { stats_.batchesDropped++; if (haveCurrent_) ++epoch_; }
        for (size_t i = 0; i < pending_.size(); ++i) {
            if (pending_[i].isRelease) keepPending.push_back(pending_[i]);
            else { stats_.batchesDropped++; ++epoch_; }
        }
    } else {
        stats_.batchesDropped += (haveCurrent_ ? 1 : 0) + (uint32_t)pending_.size();
        if (haveCurrent_ || !pending_.empty()) ++epoch_;
    }
    if (sendingRestore_) restoreDue_ = true;   // the bars are still ours to put back
    if (sendingHide_) barsHidden_ = true;      // some of the hides may have gone out before the drop
    sendingHide_ = false;
    haveCurrent_ = false;
    current_ = Batch();
    currentNative_ = false;
    sendingRestore_ = false;
    ownFrameOn_ = false;
    pending_.clear();
    nextCall_ = 0;
    if (keepCurrent) {
        current_ = keptCurrent; haveCurrent_ = true; nextCall_ = 0;
        haveCurrentRelease_ = true; currentReleaseSerial_ = current_.releaseSerial;
    }
    pending_.swap(keepPending);
    for (size_t i = 0; i < inFlight_.size(); ++i) {
        if (!lost && inFlight_[i].releaseSerial) continue; // keep release calls in flight across nav status
        InFlight f = inFlight_[i];
        f.sentMs = now;
        if (!lost && f.group && f.sent)
            addAmbiguousKey(f.fkt, f.handle, f.handle2, f.group, f.payload, false, now);
        dropped_.push_back(f);
    }
    if (lost) inFlight_.clear();
    else {
        size_t k = 0;
        for (size_t i = 0; i < inFlight_.size(); ++i)
            if (inFlight_[i].releaseSerial) inFlight_[k++] = inFlight_[i];
        inFlight_.resize(k);
    }
}

void Core::expireDropped(uint32_t now) {
    size_t k = 0;
    for (size_t i = 0; i < dropped_.size(); ++i)
        if (left(dropped_[i].sentMs, cfg_.replyMs, now) > 0) dropped_[k++] = dropped_[i];
    dropped_.resize(k);
}

// An answer to a call dropped within replyMs: taken off the list. Older entries are let go.
bool Core::takeDropped(uint16_t fkt, bool byHandle, uint16_t handle, uint32_t now) {
    expireDropped(now);
    for (size_t i = 0; i < dropped_.size(); ++i) {
        if (dropped_[i].fkt != fkt || (byHandle && dropped_[i].handle != handle)) continue;
        dropped_.erase(dropped_.begin() + i);
        return true;
    }
    return false;
}

// A call of ours still waiting for this function and handle, or dropped within replyMs: a message from the host to
// another address is its copy. A cold cluster sends the copy late, and before our answer.
bool Core::awaited(const most::View& m, uint32_t now) const {
    // Error(F) carries no handle. Match a pending function or a recent direct error.
    // У Error(F) нет адреса буфера. Сверяем функцию в очереди или недавний прямой отказ.
    const bool bare = m.op == most::kOpError;
    if (!bare && m.len < 2) return false;
    for (size_t i = 0; i < inFlight_.size(); ++i) {
        const InFlight& f = inFlight_[i];
        if (bare) { if (f.fkt == m.fkt) return true; continue; }
        if (f.fkt == m.fkt && responseMatches(f, m)) return true;
    }
    for (size_t i = 0; i < dropped_.size(); ++i) {
        const InFlight& f = dropped_[i];
        if (left(f.sentMs, cfg_.replyMs, now) == 0) continue;
        if (bare) { if (f.fkt == m.fkt) return true; continue; }
        if (f.fkt == m.fkt && responseMatches(f, m)) return true;
    }
    return false;
}

void Core::refresh(const char* why, uint32_t now) {
    Status s = (!linkUp_ || !self_ || !host_) ? kOffline : failed_ ? kFailed
             : (navActive_ && !shared_ && !ownedMask_) ? kNavActive : kReady;
    if (s == kFailed || s == kOffline) { ownedMask_ = 0; overwrites_ = 0; }
    if (s == status_) return;
    printf("[HudTerm] %s -> %s (%s)\n", statusName(status_), statusName(s), why);
    if (status_ == kReady) ++epoch_;          // what we drew may be gone or overdrawn: the driver redraws
    if (s != kReady) dropWork(now);
    if (s == kReady && cfg_.measureHandle && !haveSize_ && !measureListening_)
        beginMeasure();                        // ask the buffer size once we can send
    if (status_ == kReady && s != kReady) {
        cancelMeasure();                       // a pending measure is dropped; re-ask later
        if (barsHidden_ && s != kFailed) restoreDue_ = true;   // leaving ready with the strips hidden: give them back
    }
    status_ = s;
    changed_ = true;
}

void Core::fail(const char* why, uint32_t now) {
    printf("[HudTerm] FAILED: %s\n", why);
    failed_ = true;
    refresh(why, now);
    // A failed terminal has stopped talking to the cluster, and nothing proves a hide of ours went out: no restore
    // is sent to it (the cluster repaints its own strips when it drops us). Best effort, never a failure (#346).
    barsHidden_ = restoreDue_ = sendingRestore_ = false;
}

// The navigation state is kept across a link change: a route that ends while the link is down leaves us yielded until
// the navigation's next route ends, which is the safe side.
void Core::setLink(bool up, uint16_t self, uint32_t now) {
    if (!up) {
        if (!linkUp_) return;
        identityChanged();
        linkUp_ = false;          // self_ stays, so late answers to our old address are not taken for the navigation
        refresh("link down", now);
        return;
    }
    if (!isAppAddress(self)) {
        printf("[HudTerm] link up but address %04X is not an app address: nothing will be sent\n", self);
        linkUp_ = false;
        refresh("no usable address", now);
        return;
    }
    if (linkUp_ && self == self_) return;
    const bool reconnected = everUp_;
    identityChanged(!reconnected);
    linkUp_ = true;
    self_ = self;
    failed_ = false;
    everUp_ = true;
    dropWork(now);
    char why[48];
    snprintf(why, sizeof(why), "link up, address %04X", self);
    refresh(why, now);
}

void Core::setHost(uint16_t host, uint32_t now) {
    if (!isRingNode(host)) host = 0;
    if (host == host_) return;
    const bool changed = hostSeen_ && host != host_;
    char why[64];
    if (host) snprintf(why, sizeof(why), "82/%02X host %04X%s", cfg_.instance, host, host_ && hostSeen_ ? " (changed)" : "");
    else snprintf(why, sizeof(why), "no 82/%02X host on a ring node in the registry", cfg_.instance);
    identityChanged(!changed);
    host_ = host;
    if (host) hostSeen_ = true;
    failed_ = false;
    navActive_ = false;
    routeOn_ = false;
    frameOff_ = false;
    ownedMask_ = 0;
    overwrites_ = 0;
    recent_.clear();
    dropWork(now);
    dropped_.clear();                          // answers from the old host are not ours to match
    haveSize_ = false;                         // a new host's buffer is measured afresh
    cancelMeasure();
    if (cfg_.measureHandle) beginMeasure();    // also a ready-to-ready host change needs a fresh answer
    refresh(why, now);
}

void Core::reset(uint32_t now) {
    if (!failed_) return;
    failed_ = false;
    refresh("reset", now);
}

bool Core::callIsCleanup(const Call& c) const {
    const uint16_t h = c.handle();
    if (!h || h > kMaxHandle) return false;
    const FieldState& f = fields_[h];
    // Cleanup must still be allowed after releaseOwnership() handed the group
    // back, and after the ordinary write right was lost.
    const bool released = f.owner == kOwnerNone && f.stage == kStageReleased;
    if (f.owner != kOwnerSpeedCam && !released) return false;
    if (c.fkt == kSetVisibility && c.payload.size() >= 3) return c.payload[2] == 0;
    if (c.fkt == kTextareaSetText)
        return c.payload.size() == 5 && c.payload[2] == 0 && c.payload[3] == 0 && c.payload[4] == 0;
    return false;
}

bool Core::callAllowed(const Call& c) const {
    unsigned group = elementBitForHandle(c.handle());
    if (c.fkt == kSwitchVisibility) group |= elementBitForHandle(c.handle2());
    if (!group) return true;                 // non-6WB/profile handles keep their legacy transport rules
    if (group & 64u) return false;           // 0x1D/0x1E/0x35 are unconfirmed reserves
    if (group & ambiguousOverflowMask_) return false;
    if (ambiguousKeyMatches(c.fkt, c.handle(), responsePayload(c.fkt, c.payload))) return false;
    const bool cleanup = callIsCleanup(c);
    if (cleanup) {
        // Cleanup may finish after the ordinary right was lost, but never touches
        // an indirect conflict, foreign preparation or an ambiguous key.
        if ((group & (indirectBlocked_ | foreignPreparingMask_ | unknownMask_)) != 0) return false;
        return true;
    }
    if (group & 32u) {
        if (indirectBlocked_ & 32u) return false;
        if (fields_[0x17].owner == kOwnerFactoryNav) return false;   // R13: never touch the navigation frame
        return okLinkState() && (status_ == kReady || ownedMask_ != 0 || fields_[0x17].owner == kOwnerSpeedCam);
    }
    if ((group & (0x1Fu)) == 0) return true;
    if ((group & allowedGroupBits()) != group) return false;
    return true;
}

static unsigned field(unsigned h);
SubmitResult Core::submit(const Batch& b, uint32_t now) {
    if (b.calls.empty() || b.calls.size() > cfg_.maxBatch) {
        ++stats_.refused;
        printf("[HudTerm] batch '%s' refused: %u calls (1..%u)\n", b.label.c_str(), (unsigned)b.calls.size(), cfg_.maxBatch);
        return kRefused;
    }
    // Shape/handle limits are transport refusals; check them before access rights so
    // a malformed call is never reported as merely "not ready" for a group.
    for (size_t i = 0; i < b.calls.size(); ++i) {
        const Call& c = b.calls[i];
        if (c.fkt == kAnimationSetGuidingStep && b.slot != kSlotBufferTest) return kRefused;
        HandleSet allowed = cfg_.handles;
        if (b.slot == kSlotBufferTest) {
            const unsigned h = c.handle();
            if (cfg_.instance || cfg_.navFrame != 0x17 || !h || h > 0x37) return kRefused;
            if (((h >= 0x26 && h <= 0x2E) || h == 0x36) && c.fkt != kGetSize && c.fkt != kSetVisibility) {
                const bool graphics = h == 0x27 || h == 0x28 || h == 0x2C || h == 0x2D;
                if (!(graphics && (c.fkt == kRemoveAllItems || c.fkt == kSetFillColor ||
                                   c.fkt == kAddPolygon)) &&
                    !(h >= 0x29 && h <= 0x2B && c.fkt == kTextareaSetText) &&
                    !(h == 0x26 && c.fkt == kAnimationSetGuidingStep) &&
                    !(h == 0x2E && c.fkt == 0xC06) &&
                    !(h == 0x36 && c.fkt == kPotentiometerSetValue)) return kRefused;
            }
            if (c.fkt == kSetLineColor) return kRefused;
            if ((h <= 8 || h == 0x30) && c.fkt == kAddBitmap) allowed.allowBitmap(h);
            else allowed.allow(h);
        }
        if (callOk(c, allowed)) continue;
        ++stats_.refused;
        printf("[HudTerm] batch '%s' refused: call %u, %03X %s handle %u, %u bytes, breaks a limit\n", b.label.c_str(),
               (unsigned)i, c.fkt, fktName(c.fkt), c.handle(), (unsigned)c.payload.size());
        return kRefused;
    }
    Batch nb = b;                                   // attach group/epoch/alert metadata to every call
    uint32_t autoIds[5] = {0, 0, 0, 0, 0};
    for (size_t i = 0; i < nb.calls.size(); ++i) {
        Call& c = nb.calls[i];
        unsigned group = elementBitForHandle(c.handle());
        if (c.fkt == kSwitchVisibility) group |= elementBitForHandle(c.handle2());
        c.group = (uint8_t)group;
        int gi = fieldGroupIndex(group);
        if (group & 32u) gi = 5;
        c.groupEpoch = (group && gi >= 0 && gi < 6) ? groupEpoch_[gi] : 0;
        c.alertId = alertId_;
        if ((group & 0x1Fu) && !c.updateId && b.slot != kSlotBufferTest) {
            int ugi = fieldGroupIndex(group & 0x1Fu);
            if (ugi >= 0) {
                if (!autoIds[ugi]) autoIds[ugi] = nextUpdateAutoId_++;
                c.updateId = autoIds[ugi];
            }
        }
        if (b.slot != kSlotBufferTest && !callAllowed(c)) {
            if (c.handle() <= kMaxHandle) fields_[c.handle()].stage = kStageRefused;
            return kNotReady;
        }
    }
    if (status_ != kReady) return kNotReady;
    for (size_t i = 0; i < nb.calls.size(); ++i) {
        const uint16_t h = nb.calls[i].handle();
        if (h && h <= kMaxHandle) fields_[h].stage = kStageQueued;
    }
    if (!haveCurrent_) {
        ++stats_.batches;
        current_ = nb;
        haveCurrent_ = true;
        nextCall_ = 0;
        batchStartMs_ = 0;
        registerBatchCalls(nb);
        return kQueued;
    }
    // Stop sending obsolete test polygons before cleanup.
    if (nb.slot == kSlotBufferTest && nb.label == "6wb buffer test clear" &&
        current_.slot == kSlotBufferTest && current_.label == "6wb buffer test" && !inFlight_.empty())
        nextCall_ = current_.calls.size();
    if (nb.slot == kSlotAll) {                        // a clear: nothing waiting is wanted any more (keep releases)
        bool any = false;
        unsigned removed = 0;
        std::vector<Batch> keep;
        for (size_t i = 0; i < pending_.size(); ++i) {
            if (pending_[i].isRelease) keep.push_back(pending_[i]);
            else {
                any = true;
                for (size_t j = 0; j < pending_[i].calls.size(); ++j) removed |= pending_[i].calls[j].group & 0x1Fu;
            }
        }
        if (removed) cancelGroupUpdates(removed, kGroupResultReplaced, now, false);
        ++stats_.batches;
        if (any) ++stats_.replaced;
        pending_.swap(keep);
        pending_.push_back(nb);
        registerBatchCalls(nb);
        return any ? kReplaced : kQueued;
    }
    size_t k = 0;
    while (k < pending_.size() && pending_[k].slot != nb.slot) ++k;
    if (k == pending_.size()) {
        ++stats_.batches;
        pending_.push_back(nb);
        registerBatchCalls(nb);
        return kQueued;
    }
    if (nb.full) {                                    // to the back: what it is drawn on goes out first
        ++stats_.batches;
        ++stats_.replaced;
        unsigned removed = 0;
        for (size_t j = 0; j < pending_[k].calls.size(); ++j) removed |= pending_[k].calls[j].group & 0x1Fu;
        if (removed) cancelGroupUpdates(removed, kGroupResultReplaced, now, false);
        pending_.erase(pending_.begin() + k);
        pending_.push_back(nb);
        registerBatchCalls(nb);
        return kReplaced;
    }
    if (!merge(pending_[k], nb)) {
        ++stats_.refused;
        printf("[HudTerm] batch '%s' refused: merged into '%s' it would be over %u calls\n", nb.label.c_str(),
               pending_[k].label.c_str(), cfg_.maxBatch);
        return kRefused;
    }
    ++stats_.merged;
    registerBatchCalls(nb);
    return kMerged;
}

bool Core::waiting(int slot) const {
    for (size_t i = 0; i < pending_.size(); ++i)
        if (pending_[i].slot == slot || pending_[i].slot == kSlotAll) return true;
    return false;
}

// A partial batch into its slot's waiting one: a text for a handle it already sets replaces that payload where it
// stands (the newest text wins, in the waiting batch's order), anything else is appended. Nothing changes if the result
// would be too long.
bool Core::merge(Batch& into, const Batch& b) {
    Batch m = into;
    for (size_t i = 0; i < b.calls.size(); ++i) {
        const Call& c = b.calls[i];
        size_t k = 0;
        if (c.fkt == kTextareaSetText || c.fkt == kPotentiometerSetValue)
            while (k < m.calls.size() && !(m.calls[k].fkt == c.fkt && m.calls[k].handle() == c.handle())) ++k;
        else
            k = m.calls.size();
        if (k < m.calls.size()) {
            m.calls[k].payload = c.payload;
            m.calls[k].afterReplies = m.calls[k].afterReplies || c.afterReplies;
            m.calls[k].allowTimeout = c.allowTimeout;
            m.calls[k].group = c.group;
            m.calls[k].groupEpoch = c.groupEpoch;
            m.calls[k].alertId = c.alertId;
            m.calls[k].updateId = c.updateId;
        } else m.calls.push_back(c);
    }
    if (m.calls.size() > cfg_.maxBatch) return false;
    into = m;
    return true;
}

bool Core::next(uint32_t now, most::Msg& out, bool* native) {
    if (native) *native = false;
    lastNextWasMeasure_ = false;
    // A restore we owe (a frame-off, a detach, stop()) is the one batch that also goes out while the terminal is not
    // ready. It never displaces drawing or the buffer measurement, is never waited for, and a refused send is not a
    // failure (#346 review).
    if (status_ != kReady && restoreDue_ && !haveCurrent_ && inFlight_.empty()) installNativeRestore();
    const bool restoring = currentNative_ && sendingRestore_;
    // Start queued work when nothing is current. A release may start while status is kNavActive.
    if (!haveCurrent_) {
        for (size_t i = 0; i < pending_.size(); ++i) {
            const bool canStart = pending_[i].isRelease || status_ == kReady;
            if (!canStart) continue;
            current_ = pending_[i];
            pending_.erase(pending_.begin() + i);
            haveCurrent_ = true; nextCall_ = 0; batchStartMs_ = 0;
            haveCurrentRelease_ = current_.isRelease;
            currentReleaseSerial_ = current_.isRelease ? current_.releaseSerial : 0;
            if (current_.isRelease) {
                if (ReleaseRec* rr = findRelease(current_.releaseSerial))
                    if (!rr->startMs) rr->startMs = now;
            }
            break;
        }
    }
    const bool sendingRelease = haveCurrent_ && current_.isRelease;
    if (status_ != kReady && !restoring && !sendingRelease) return false;
    if (inFlight_.size() >= cfg_.maxInFlight) return false;
    // The one-shot buffer measurement goes first, ahead of any drawing and outside inFlight_: its answer is captured in
    // onAnswer, also a late one (tick() only notes the timeout), and no answer never fails the terminal. recent_.add so
    // the cluster's copy to the navigation is known as ours.
    if (status_ == kReady && !restoring && !sendingRelease && cfg_.measureHandle &&
        measureDue_ && !measureInFlight_ && !measureUnsent_) {
        const int count = cfg_.measureForms ? 4 : 1;
        if (measureForm_ < 0 || measureForm_ >= count) {
            // Should not happen: an out-of-range index ends this session.
            measureDue_ = false;
            measureListening_ = false;
            measureExhausted_ = false;
            measureRefused_ = true;
        } else {
            const MeasureFormSpec spec = measureFormAt(cfg_.instance, cfg_.measureHandle, measureForm_);
            Call mc(kGetSize, getSize(cfg_.measureHandle, spec.marked));
            mc.txType = spec.txType;
            if (buildCall(host_, mc, tag_, cfg_.handles, out)) {
                out.inst = cfg_.instance;
                measureTag_ = tag_;
                ++tag_;
                measureDue_ = false;
                measureInFlight_ = true;
                measureUnsent_ = true;
                measureLate_ = false;
                lastNextWasMeasure_ = true;
                proofPending_ = cfg_.nativeBars;
                measureSentMs_ = now;
                recent_.add(kGetSize, cfg_.measureHandle, now);
                ++stats_.calls;
                return true;
            }
            note("build-failed inst=%u handle=0x%02X form=%s tx=%u",
                 (unsigned)cfg_.instance, cfg_.measureHandle, spec.name, (unsigned)spec.txType);
            nextMeasureForm(now, false, "build");   // cannot build (host or handle): keep the defaults
        }
    }
    if (currentNative_ && !sendingRestore_ && !nativeReady()) {
        nextCall_ = current_.calls.size();
        finishIfDone(now);
    }
    if (!haveCurrent_ || nextCall_ >= current_.calls.size()) {
        // Nothing else to send: the restore owed, last (the measurement above goes first).
        if (status_ == kReady && restoreDue_ && installNativeRestore()) {
            // its two calls go out below
        } else return false;
    }
    // Drop unsent work on a rejected optional bitmap surface, except hides.
    while (bitmapFailures_ && current_.slot != kSlotBufferTest && haveCurrent_ && nextCall_ < current_.calls.size()) {
        const Call& c = current_.calls[nextCall_];
        if (!c.allowTimeout || !cfg_.handles.hasBitmap(c.handle()) ||
            (c.fkt == kSetVisibility && c.payload[2] == 0)) break;
        if (!current_.isRelease)
            failUpdateCallData(c.updateId, c.group, c.alertId, c.groupEpoch, kGroupResultRefused, now);
        ++nextCall_;
        finishIfDone(now);
    }
    if (!haveCurrent_ || nextCall_ >= current_.calls.size()) return false;
    // Skip stale or no-longer-permitted calls of a 6WB group before building them.
    if (!currentNative_ && current_.slot != kSlotBufferTest) {
        for (;;) {
            if (!haveCurrent_ || nextCall_ >= current_.calls.size()) return false;
            const Call& cur = current_.calls[nextCall_];
            if (!cur.group) break;
            int gi = fieldGroupIndex(cur.group);
            if (cur.group & 32u) gi = 5;
            const bool epochOk = gi < 0 || cur.groupEpoch == groupEpoch_[gi];
            const bool alertOk = cur.alertId == alertId_;
            bool updateOk = true;
            if (!current_.isRelease && cur.updateId) {
                int ugi = fieldGroupIndex(cur.group & 0x1Fu);
                updateOk = ugi >= 0 && groupUpdates_[ugi].active && groupUpdates_[ugi].id == cur.updateId;
            }
            if (epochOk && alertOk && updateOk && callAllowed(cur)) break;
            printf("[6WB Fields] skip queued group=0x%02X handle=0x%02X fkt=%03X reason=%s\n",
                   (unsigned)cur.group, cur.handle(), cur.fkt,
                   !epochOk ? "epoch" : !alertOk ? "alert" : !updateOk ? "update" : "access");
            if (fieldOwnedBySpeedCam(cur.handle())) fields_[cur.handle()].stage = kStageRefused;
            if (current_.isRelease) {
                const bool ambKey = ambiguousKeyMatches(cur.fkt, cur.handle(), responsePayload(cur.fkt, cur.payload));
                markReleaseCall(current_.releaseSerial, cur.fkt, cur.handle(), ambKey ? 2 : 0, now);
            } else {
                const bool ambKey = ambiguousKeyMatches(cur.fkt, cur.handle(), responsePayload(cur.fkt, cur.payload)) ||
                                    (cur.group & ambiguousOverflowMask_);
                uint8_t result = kGroupResultRefused;
                if (!epochOk || !alertOk || !updateOk) result = kGroupResultCancelled;
                else if (ambKey) result = kGroupResultAmbiguous;
                failUpdateCallData(cur.updateId, cur.group, cur.alertId, cur.groupEpoch, result, now);
            }
            ++stats_.skipped;
            ++nextCall_;
            if (nextCall_ >= current_.calls.size()) finishIfDone(now);
        }
    }
    if (!haveCurrent_ || nextCall_ >= current_.calls.size()) return false;
    const Call& c = current_.calls[nextCall_];
    if (c.afterReplies && !inFlight_.empty()) return false;
    HandleSet allowed = cfg_.handles;
    if (current_.slot == kSlotBufferTest) {
        if ((c.handle() <= 8 || c.handle() == 0x30) && c.fkt == kAddBitmap) allowed.allowBitmap(c.handle());
        else allowed.allow(c.handle());
    }
    if (currentNative_) { allowed.allow(21); allowed.allow(22); }
    if (!buildCall(host_, c, tag_, allowed, out)) {   // checked at submit: only a host change could do this
        fail("a queued call no longer builds", now);
        return false;
    }
    out.inst = cfg_.instance;
    if (nextCall_ == 0) batchStartMs_ = now;
    if (current_.slot == kSlotBufferTest) {
        if (!nextCall_) testErrors_ = testSent_ = 0;
        ++testSent_;
        if (c.fkt == kAnimationSetGuidingStep) printf("[6WB Test] C07 payload=00 26 00 17 02\n");
        printf("[6WB Test] 82/00 tx seq=%u handle=0x%02X bytes=%u %s\n", (unsigned)tag_, c.handle(), (unsigned)c.payload.size(), describeCall(c).c_str());
    }
    if (current_.slot != kSlotBufferTest && cfg_.handles.hasBitmap(c.handle()))
        printf("[6WB Row] tx seq=%u batch='%s' handle=0x%02X fkt=%03X bytes=%u %s item=%d\n",
               (unsigned)tag_,current_.label.c_str(),c.handle(),c.fkt,(unsigned)c.payload.size(),
               describeCall(c).c_str(),c.fkt==kAddBitmap ? (int)c.payload[9] : -1);
    ++tag_;
    ++nextCall_;
    InFlight f;
    f.testTag = tag_-1;
    f.fkt = c.fkt;
    f.handle = c.handle();
    f.handle2 = c.handle2();
    f.sentMs = now;
    f.allowTimeout = c.allowTimeout;
    f.group = c.group;
    f.groupEpoch = c.groupEpoch;
    f.alertId = c.alertId;
    f.updateId = c.updateId;
    f.releaseSerial = current_.isRelease ? current_.releaseSerial : 0;
    f.recentId = 0;
    f.raw = c.payload;
    f.payload = responsePayload(c.fkt, c.payload);
    if (!currentNative_) noteCallSent(c, f, now);
    inFlight_.push_back(f);
    if (!currentNative_) inFlight_.back().recentId = recent_.addCall(c.fkt, c.payload, now);
    if (native) *native = currentNative_;
    ++stats_.calls;
    return true;
}

void Core::sendFailed(uint32_t now) {
    if (lastNextWasMeasure_) {
        lastNextWasMeasure_ = false;
        const MeasureFormSpec spec = measureFormAt(cfg_.instance, cfg_.measureHandle, measureForm_);
        measureUnsent_ = false;
        measureInFlight_ = false;
        measureLate_ = false;
        note("send-failed inst=%u handle=0x%02X form=%s tx=%u",
             (unsigned)cfg_.instance, cfg_.measureHandle, spec.name, (unsigned)spec.txType);
        nextMeasureForm(now, false, "send-failed");
        return;
    }
    if (sendingRestore_) {                      // a restore the client refused: give up on it, never fail the terminal
        currentNative_ = false;
        sendingRestore_ = false;
        nextCall_ = current_.calls.size();
        finishIfDone(now);
        return;
    }
    if (!inFlight_.empty() && inFlight_.back().releaseSerial) {
        InFlight f = inFlight_.back();
        inFlight_.pop_back();
        recent_.removeCall(f.fkt, f.raw);
        revertProvisional(f, true);
        markReleaseCall(f.releaseSerial, f.fkt, f.handle, 0, now);
        nextCall_ = current_.calls.size();
        finishIfDone(now);
        return;
    }
    if (current_.slot == kSlotBufferTest && !inFlight_.empty()) {
        if (testSent_) --testSent_;
        printf("[6WB Test] send failed seq=%u handle=0x%02X fkt=%03X\n", inFlight_.back().testTag,inFlight_.back().handle,inFlight_.back().fkt);
    }
    if (!inFlight_.empty() && inFlight_.back().fkt == kAddBitmap &&
        cfg_.handles.hasOverlayBitmap(inFlight_.back().handle)) {
        printf("[HudTerm] camera bitmap handle=0x%02X send failed, keeping vector sign\n", inFlight_.back().handle);
        if (current_.slot == kSlotBufferTest) ++testErrors_;
        inFlight_.pop_back();
        finishIfDone(now);
        return;
    }
    if (current_.slot == kSlotBufferTest && !inFlight_.empty()) {
        ++testErrors_;
        inFlight_.pop_back();
        if (current_.label == "6wb buffer test") nextCall_ = current_.calls.size();
        finishIfDone(now);
        return;
    }
    if (current_.slot == kSlotThen && !inFlight_.empty()) {
        printf("[HudTerm] following maneuver send failed\n");
        inFlight_.pop_back();
        nextCall_ = current_.calls.size();
        finishIfDone(now);
        return;
    }
    if (!inFlight_.empty() && inFlight_.back().allowTimeout && cfg_.handles.hasBitmap(inFlight_.back().handle)) {
        ++bitmapFailures_;
        printf("[6WB Row] send-failed seq=%u handle=0x%02X fkt=%03X\n",inFlight_.back().testTag,
               inFlight_.back().handle,inFlight_.back().fkt);
        inFlight_.pop_back();
        finishIfDone(now);
        return;
    }
    fail("the MOST client did not send a call", now);
}

void Core::finishIfDone(uint32_t now) {
    if (!haveCurrent_ || nextCall_ < current_.calls.size() || !inFlight_.empty()) return;
    if (current_.slot == kSlotBufferTest)
        printf("[6WB Test] %s sent=%u planned=%u errors=%u elapsed=%ums\n",
               current_.label.c_str(), testSent_, (unsigned)current_.calls.size(), testErrors_, now-batchStartMs_);
    ++stats_.batchesDone;
    if (cfg_.logBatches)
        printf("[HudTerm] batch '%s': %u calls answered in %u ms\n", current_.label.c_str(),
               (unsigned)current_.calls.size(), now - batchStartMs_);
    if (cfg_.traceProjection)
        printf("[HudTerm] 82/%02X batch '%s' complete, errors_total=%u\n",
               cfg_.instance, current_.label.c_str(), stats_.errors);
    const bool wasRestore = sendingRestore_;
    sendingHide_ = false;
    bool wantsBars = !currentNative_ && !wasRestore && wantsNativeBars();
    bool bars = nativeReady() && wantsBars;
    currentNative_ = false;
    sendingRestore_ = false;
    // Our own frame went off in the batch that just finished: the cluster's strips are its own again (#346 review).
    if (!wasRestore && barsHidden_ && frameOffSeen_) restoreDue_ = true;
    if (bars) {
        Batch b("native bars");
        // Manual hide permissions retain their original path; do not duplicate them.
        for (int h = 21; h <= 22; ++h)
            if (!cfg_.handles.has(h)) b.add(kSetVisibility,setVisibility(h,false));
        if (!b.calls.empty()) {
            current_ = b; currentNative_ = true; sendingHide_ = true; nextCall_ = 0; batchStartMs_ = 0;
            ++stats_.batches;
            return;
        }
    }
    if (current_.isRelease) {
        if (ReleaseRec* rr = findRelease(current_.releaseSerial)) {
            if (!rr->finished) {
                for (size_t i = 0; i < rr->calls.size(); ++i) {
                    if (!rr->calls[i].acked && !rr->calls[i].refused && !rr->calls[i].ambiguous)
                        rr->calls[i].refused = true;
                }
                finishRelease(*rr, now, false);
            }
        }
        haveCurrentRelease_ = false;
        currentReleaseSerial_ = 0;
    }
    haveCurrent_ = false;
    if (pending_.empty()) {
        if (!restoreDue_ || !installNativeRestore()) current_ = Batch();
        return;
    }
    current_ = pending_.front();
    pending_.erase(pending_.begin());
    haveCurrent_ = true;
    nextCall_ = 0;
    batchStartMs_ = 0;
    haveCurrentRelease_ = current_.isRelease;
    currentReleaseSerial_ = current_.isRelease ? current_.releaseSerial : 0;
    if (current_.isRelease) {
        if (ReleaseRec* rr = findRelease(current_.releaseSerial)) {
            if (!rr->startMs) rr->startMs = now;
        }
    }
}

void Core::onMessage(const most::View& m, uint32_t now) {
    if (m.fblock != kFBlock || m.inst != cfg_.instance || !host_) return;
    if (self_ && m.src == self_) return;                      // our own, if the server shows them to us
    if (self_ && m.dst == self_) {
        if (m.src == host_) onAnswer(m, now);
        return;
    }
    if (m.src != host_ && m.dst != host_) return;             // not this terminal
    if (m.op == most::kOpProcessingAck || m.op == most::kOpProcessing) return;
    const uint16_t h = m.len >= 2 ? rdBe16(m.data) : 0;
    if (m.src == host_) {
        // host -> another client: a copy of our own answer/measurement, a query/error
        // (diagnostics only), a response to a known foreign command, or an indirect
        // indication of a foreign write. None of these changes navActive or timers.
        observePeer(m.dst, now);
        const PeerRoute* dstRoute = findPeer(m.dst);
        const bool dstConfirmed = dstRoute && dstRoute->confirmed;
        const bool measureCopy = dstConfirmed && (measureInFlight_ || measureExhausted_ || proofPending_) &&
                                 m.fkt == kGetSize && m.len >= 2 && rdBe16(m.data) == cfg_.measureHandle;
        if (measureCopy) {
            if (h) noteField(h, kFieldCopy, 0, m.fkt, now);
            ++stats_.copies;
            return;
        }
        if (isErrorOp(m.op)) {
            if (h) noteField(h, kFieldError, 0, m.fkt, now);
            return;
        }
        if (isQueryFkt(m.fkt)) {
            if (h) noteField(h, kFieldQuery, 0, m.fkt, now);
            ++stats_.queries;
            ++stats_.navQueries;
            return;
        }
        // A response to a foreign command already observed on the wire: one reaction per command.
        bool known = false, conflictingForeign = false;
        uint32_t knownStamp = 0, conflictStamp = 0;
        if (h) {
            const std::vector<uint8_t> norm = responsePayload(m.fkt, std::vector<uint8_t>(m.data, m.data + m.len));
            for (size_t i = 0; i < foreignCmds_.size(); ++i) {
                const ForeignCmd& fc = foreignCmds_[i];
                if (left(fc.stamp, cfg_.replyMs, now) == 0) continue;
                if (fc.fkt != m.fkt || fc.handle != h) continue;
                if (fc.payload != norm) continue;
                if (fc.src == m.dst) {
                    if ((int32_t)(now - fc.stamp) >= 0) {
                        known = true;
                        if (!knownStamp || (int32_t)(fc.stamp - knownStamp) > 0) knownStamp = fc.stamp;
                    }
                } else {
                    conflictingForeign = true;
                    if (!conflictStamp || (int32_t)(fc.stamp - conflictStamp) > 0) conflictStamp = fc.stamp;
                }
            }
        }
        RecentCalls::Match cm;
        bool ownMatch = recent_.matchOp(m.fkt, m.data, m.len, now, cm);
        if (!ownMatch) {
            // A late copy may arrive while the call is still awaited even after
            // the short copy window of its recent slot expired.
            for (size_t i = 0; i < inFlight_.size() && !ownMatch; ++i) {
                const InFlight& f = inFlight_[i];
                if (!responseMatches(f, m) || !f.recentId) continue;
                cm.opId = f.recentId; cm.stamp = f.sentMs; cm.direct = false; ownMatch = true;
            }
            for (size_t i = 0; i < dropped_.size() && !ownMatch; ++i) {
                const InFlight& f = dropped_[i];
                if (left(f.sentMs, cfg_.replyMs, now) == 0) continue;
                if (!responseMatches(f, m) || !f.recentId) continue;
                cm.opId = f.recentId; cm.stamp = f.sentMs; cm.direct = false; ownMatch = true;
            }
        }
        if (ownMatch) {
            // Only a matching foreign command observed after our own call can be
            // a competing write of the same key/echo. An older command belongs to
            // its earlier exchange: in particular navigation's permission hide
            // (SetVisibility false) precedes our identical buffer-hide command.
            const bool competing = (known && (int32_t)(knownStamp - cm.stamp) > 0) ||
                                   (conflictingForeign && (int32_t)(conflictStamp - cm.stamp) > 0);
            if (competing) {
                handlePendingCopy(m, now, cm, true);
                return;
            }
            if (dstConfirmed) {
                if (h) noteField(h, kFieldCopy, 0, m.fkt, now);
                ++stats_.copies;
                return;
            }
            // Before a recipient route is proven, a matching response is only a
            // provisional copy candidate. It does not block the group, otherwise
            // the next command could never provide the second proof pair.
            handlePendingCopy(m, now, cm, false);
            return;
        }
        if (known || conflictingForeign) {
            (void)conflictStamp;
            if (h) noteField(h, kFieldCopy, 0, m.fkt, now);
            ++stats_.foreignCopies;
            return;
        }
        onIndirect(m, now);
        return;
    }
    // peer -> host
    if (isErrorOp(m.op)) {
        if (h) noteField(h, kFieldError, 0, m.fkt, now);
        ++stats_.errors;
        return;
    }
    if (isQueryFkt(m.fkt)) {
        if (h) noteField(h, kFieldQuery, 0, m.fkt, now);
        ++stats_.queries;
        ++stats_.navQueries;
        return;
    }
    onCommand(m, now);
}

void Core::recomputeIndirectMask() {
    unsigned mask = indirectPersistentMask_ & (0x1Fu | 32u);
    for (size_t i = 0; i < indirectEvents_.size(); ++i) {
        const IndirectEvent& ev = indirectEvents_[i];
        if (ev.active && !ev.pendingCopy) mask |= ev.group;
    }
    indirectBlocked_ = mask;
    for (uint16_t h = 0x17; h <= 0x35; ++h) {
        if (h > kMaxHandle) break;
        fields_[h].indirectBlocked = (elementBitForHandle(h) & mask) ? 1 : 0;
    }
}

void Core::invalidatePeerFirst(uint16_t peer, uint32_t opId) {
    if (!peer || !opId) return;
    for (size_t i = 0; i < peerRoutes_.size(); ++i) {
        PeerRoute& pr = peerRoutes_[i];
        if (pr.addr != peer || pr.confirmed) continue;
        if (pr.pairs > 0 && pr.firstOpId == opId) {
            pr.pairs = 0;
            pr.firstOpId = 0;
            pr.firstFkt = pr.firstHandle = 0;
            pr.firstPayload.clear();
        }
    }
}

void Core::deactivateCandidates(uint32_t eventId) {
    if (!eventId) return;
    for (size_t c = 0; c < copyCandidates_.size(); ++c) {
        CopyCandidate& cc = copyCandidates_[c];
        if (cc.indirectId != eventId) continue;
        if (cc.active) invalidatePeerFirst(cc.peer, cc.opId);
        cc.active = false;
    }
}

uint32_t Core::addIndirectEvent(unsigned group, uint16_t handle, uint16_t handle2, uint16_t fkt,
                                uint16_t peer, bool provisional, uint32_t now) {
    group &= (0x1Fu | 32u);
    if (!group) return 0;
    // Reuse inactive slots: processed restrictions must not consume capacity.
    size_t slot = indirectEvents_.size();
    for (size_t i = 0; i < indirectEvents_.size(); ++i)
        if (!indirectEvents_[i].active) { slot = i; break; }
    if (slot == indirectEvents_.size() && indirectEvents_.size() >= 64) {
        // Prefer evicting an old provisional (non-blocking) proof event. Active
        // blocking/ambiguous events stay protected.
        int victim = -1;
        for (size_t i = 0; i < indirectEvents_.size(); ++i) {
            const IndirectEvent& ev = indirectEvents_[i];
            if (!ev.active || !ev.pendingCopy) continue;
            if (victim < 0 || (int32_t)(ev.stamp - indirectEvents_[victim].stamp) < 0)
                victim = (int)i;
        }
        if (victim >= 0) {
            const uint32_t oldId = indirectEvents_[victim].id;
            deactivateCandidates(oldId);
            slot = (size_t)victim;
        } else if (provisional) {
            printf("[HudTerm] indirect/proof table full: provisional copy proof dropped for group 0x%02X\n", group);
            return 0;
        } else {
            const unsigned newly = group & ~indirectPersistentMask_;
            indirectPersistentMask_ |= group;
            if (newly) bumpGroupEpoch(newly);
            printf("[HudTerm] indirect event table full: group 0x%02X blocked until exchange boundary\n", group);
            recomputeIndirectMask();
            return 0;
        }
    }
    if (slot < indirectEvents_.size()) deactivateCandidates(indirectEvents_[slot].id);
    const unsigned old = indirectBlocked_;
    IndirectEvent ev;
    ev.id = nextIndirectId_++;
    ev.stamp = now;
    ev.handle = handle;
    ev.handle2 = handle2;
    ev.fkt = fkt;
    ev.peer = peer;
    ev.group = (uint8_t)group;
    ev.pendingCopy = provisional;
    ev.active = true;
    if (slot < indirectEvents_.size()) indirectEvents_[slot] = ev;
    else indirectEvents_.push_back(ev);
    recomputeIndirectMask();
    const unsigned newly = indirectBlocked_ & ~old;
    if (newly) bumpGroupEpoch(newly);
    return ev.id;
}

void Core::markIndirectBlocking(uint32_t id) {
    if (!id) return;
    const unsigned old = indirectBlocked_;
    bool changed = false;
    for (size_t i = 0; i < indirectEvents_.size(); ++i) {
        IndirectEvent& ev = indirectEvents_[i];
        if (!ev.active || ev.id != id || !ev.pendingCopy) continue;
        ev.pendingCopy = false;
        changed = true;
    }
    if (!changed) return;
    recomputeIndirectMask();
    const unsigned newly = indirectBlocked_ & ~old;
    if (newly) bumpGroupEpoch(newly);
}

void Core::removeIndirectEvent(uint32_t id) {
    if (!id) return;
    const unsigned old = indirectBlocked_;
    bool changed = false;
    for (size_t i = 0; i < indirectEvents_.size(); ++i) {
        IndirectEvent& ev = indirectEvents_[i];
        if (ev.id != id || !ev.active) continue;
        ev.active = false;
        changed = true;
        deactivateCandidates(id);
    }
    if (!changed) return;
    recomputeIndirectMask();
    const unsigned cleared = old & ~indirectBlocked_;
    if (cleared) bumpGroupEpoch(cleared);
}

void Core::removeIndirectForHandles(uint16_t h, uint16_t h2, uint32_t now) {
    (void)now;
    const unsigned old = indirectBlocked_;
    bool changed = false;
    for (size_t i = 0; i < indirectEvents_.size(); ++i) {
        IndirectEvent& ev = indirectEvents_[i];
        if (!ev.active) continue;
        const bool hit = ev.handle == h || (h2 && ev.handle == h2) ||
                         (ev.handle2 && (ev.handle2 == h || (h2 && ev.handle2 == h2)));
        if (!hit) continue;
        const uint32_t id = ev.id;
        ev.active = false;
        changed = true;
        deactivateCandidates(id);
    }
    if (!changed) return;
    recomputeIndirectMask();
    const unsigned cleared = old & ~indirectBlocked_;
    if (cleared) bumpGroupEpoch(cleared);
}

void Core::observePeer(uint16_t addr, uint32_t now) {
    if (!isAppAddress(addr) || addr == self_ || addr == host_) return;
    PeerRoute* p = findPeer(addr);
    if (p) { p->stamp = now; return; }
    if (peerRoutes_.size() >= 16) return;
    PeerRoute r;
    r.addr = addr;
    r.stamp = now;
    peerRoutes_.push_back(r);
}

Core::PeerRoute* Core::findPeer(uint16_t addr) {
    for (size_t i = 0; i < peerRoutes_.size(); ++i)
        if (peerRoutes_[i].addr == addr) return &peerRoutes_[i];
    return NULL;
}
const Core::PeerRoute* Core::findPeer(uint16_t addr) const {
    for (size_t i = 0; i < peerRoutes_.size(); ++i)
        if (peerRoutes_[i].addr == addr) return &peerRoutes_[i];
    return NULL;
}

void Core::noteDirectOp(uint32_t opId, uint32_t now) {
    if (!opId) return;
    for (size_t i = 0; i < copyCandidates_.size(); ++i) {
        CopyCandidate& c = copyCandidates_[i];
        if (!c.active || c.opId != opId) continue;
        c.directSeen = true;
        tryConfirmPeer(c.peer, now);
    }
}

void Core::tryConfirmPeer(uint16_t peer, uint32_t now) {
    PeerRoute* pr = findPeer(peer);
    if (!pr || pr->confirmed) return;
    for (size_t i = 0; i < copyCandidates_.size(); ++i) {
        CopyCandidate& c = copyCandidates_[i];
        if (!c.active || c.peer != peer || !c.directSeen || c.ambiguous) continue;
        if (pr->pairs == 0) {
            pr->pairs = 1;
            pr->firstOpId = c.opId;
            pr->firstFkt = c.fkt;
            pr->firstHandle = c.handle;
            pr->firstPayload = c.payload;
            pr->stamp = now;
            continue;
        }
        if (c.opId == pr->firstOpId) continue;
        const bool distinct = c.fkt != pr->firstFkt || c.handle != pr->firstHandle ||
                              c.payload != pr->firstPayload;
        if (!distinct) continue;
        pr->pairs = 2;
        pr->confirmed = true;
        pr->stamp = now;
        printf("[HudTerm] copy route confirmed peer=%04X op=%u fkt=%03X handle=0x%02X pairs=2 distinct-echo\n",
               peer, (unsigned)c.opId, c.fkt, c.handle);
        // Reclassify only pending proof events for this proven peer; other
        // indirect reasons remain active.
        for (size_t k = 0; k < copyCandidates_.size(); ++k) {
            CopyCandidate& cc = copyCandidates_[k];
            if (!cc.active || cc.peer != peer) continue;
            if (cc.ambiguous) { cc.active = false; continue; }
            const uint32_t ind = cc.indirectId;
            cc.active = false;
            if (cc.handle) noteField(cc.handle, kFieldCopy, 0, cc.fkt, now);
            ++stats_.copies;
            if (ind) removeIndirectEvent(ind);
        }
        return;
    }
}

void Core::handlePendingCopy(const most::View& m, uint32_t now,
                             const nbt::hudterm::RecentCalls::Match& match,
                             bool competingForeign) {
    const uint16_t h = m.len >= 2 ? rdBe16(m.data) : 0;
    const uint16_t h2 = m.fkt == kSwitchVisibility && m.len >= 4 ? rdBe16(m.data + 2) : 0;
    unsigned group = h ? elementBitForHandle(h) : 0;
    if (h2) group |= elementBitForHandle(h2);
    observePeer(m.dst, now);
    // Duplicate candidate for the same operation and peer is one event.
    for (size_t i = 0; i < copyCandidates_.size(); ++i) {
        CopyCandidate& c = copyCandidates_[i];
        if (!c.active || c.opId != match.opId || c.peer != m.dst) continue;
        if (competingForeign && !c.ambiguous) {
            c.ambiguous = true;
            invalidatePeerFirst(c.peer, c.opId);
            markIndirectBlocking(c.indirectId);
            printf("[HudTerm] copy candidate ambiguous peer=%04X op=%u fkt=%03X handle=0x%02X reason=competing-foreign-command\n",
                   c.peer, (unsigned)c.opId, c.fkt, c.handle);
        }
        if (match.direct && !c.ambiguous) { c.directSeen = true; tryConfirmPeer(c.peer, now); }
        return;
    }
    bool multipleForeign = false;
    if (!group) {
        // generic calls without a mapped group are still tracked for route proof
    }
    const std::vector<uint8_t> norm = responsePayload(m.fkt, std::vector<uint8_t>(m.data, m.data + m.len));
    {
        uint16_t firstSrc = 0;
        for (size_t i = 0; i < foreignCmds_.size(); ++i) {
            const ForeignCmd& fc = foreignCmds_[i];
            if (left(fc.stamp, cfg_.replyMs, now) == 0) continue;
            if (fc.fkt != m.fkt || fc.handle != h || fc.payload != norm) continue;
            if (!firstSrc) firstSrc = fc.src;
            else if (firstSrc != fc.src) { multipleForeign = true; break; }
        }
    }
    CopyCandidate cc;
    cc.id = nextCopyId_++;
    cc.opId = match.opId;
    cc.peer = m.dst;
    cc.fkt = m.fkt;
    cc.handle = h;
    cc.handle2 = h2;
    cc.group = (uint8_t)(group & (0x1Fu | 32u));
    cc.payload = norm;
    cc.stamp = now;
    cc.directSeen = match.direct;
    cc.ambiguous = multipleForeign || competingForeign;
    cc.active = true;
    ++stats_.foreignResponses;
    // Multiple candidate peers for the same sent operation make the copy ambiguous.
    bool multiplePeers = false;
    for (size_t i = 0; i < copyCandidates_.size(); ++i) {
        CopyCandidate& old = copyCandidates_[i];
        if (!old.active || old.opId != cc.opId) continue;
        if (old.peer != cc.peer) {
            if (!old.ambiguous) {
                old.ambiguous = true;
                invalidatePeerFirst(old.peer, old.opId);
                markIndirectBlocking(old.indirectId);
            }
            cc.ambiguous = true;
            multiplePeers = true;
            printf("[HudTerm] copy candidate ambiguous op=%u peers=%04X/%04X\n",
                   (unsigned)cc.opId, old.peer, cc.peer);
        }
    }
    // Reuse inactive candidate slots; evict only a non-ambiguous provisional
    // candidate if all 64 entries are active. Active ambiguous candidates stay.
    size_t slot = copyCandidates_.size();
    for (size_t i = 0; i < copyCandidates_.size(); ++i)
        if (!copyCandidates_[i].active) { slot = i; break; }
    if (slot == copyCandidates_.size() && copyCandidates_.size() >= 64) {
        int victim = -1;
        for (size_t i = 0; i < copyCandidates_.size(); ++i) {
            const CopyCandidate& old = copyCandidates_[i];
            if (!old.active || old.ambiguous) continue;
            if (victim < 0 || (int32_t)(old.stamp - copyCandidates_[victim].stamp) < 0)
                victim = (int)i;
        }
        if (victim >= 0) {
            CopyCandidate& old = copyCandidates_[victim];
            const uint32_t oldInd = old.indirectId;
            const uint16_t oldPeer = old.peer;
            const uint32_t oldOp = old.opId;
            old.active = false;
            invalidatePeerFirst(oldPeer, oldOp);
            if (oldInd) removeIndirectEvent(oldInd);
            slot = (size_t)victim;
        } else {
            cc.ambiguous = true;
            printf("[HudTerm] copy candidate table full: keeping group blocked\n");
            if (group) cc.indirectId = addIndirectEvent(group, h, h2, m.fkt, m.dst, false, now);
            printf("[HudTerm] copy candidate ambiguous peer=%04X op=%u fkt=%03X handle=0x%02X reason=%s\n",
                   cc.peer, (unsigned)cc.opId, cc.fkt, cc.handle,
                   multiplePeers ? "multiple-peers" :
                   competingForeign ? "competing-foreign-command" :
                   multipleForeign ? "multiple-foreign-clients" : "table-full");
            return;
        }
    }
    if (group) {
        if (cc.ambiguous) {
            // An ambiguous candidate blocks the affected group immediately.
            cc.indirectId = addIndirectEvent(group, h, h2, m.fkt, m.dst, false, now);
        } else {
            // A provisional proof event does not block the group; it is removed
            // when the two-pair route confirmation reclassifies the copy.
            cc.indirectId = addIndirectEvent(group, h, h2, m.fkt, m.dst, true, now);
            if (!cc.indirectId) return;           // table full of active blocking events
            ++stats_.indirects;
        }
    }
    if (slot < copyCandidates_.size()) copyCandidates_[slot] = cc;
    else copyCandidates_.push_back(cc);
    if (cc.ambiguous) {
        printf("[HudTerm] copy candidate ambiguous peer=%04X op=%u fkt=%03X handle=0x%02X reason=%s\n",
               cc.peer, (unsigned)cc.opId, cc.fkt, cc.handle,
               multiplePeers ? "multiple-peers" :
               competingForeign ? "competing-foreign-command" : "multiple-foreign-clients");
    } else {
        printf("[HudTerm] copy candidate provisional peer=%04X op=%u fkt=%03X handle=0x%02X direct=%d\n",
               cc.peer, (unsigned)cc.opId, cc.fkt, cc.handle, cc.directSeen ? 1 : 0);
    }
    if (cc.directSeen && !cc.ambiguous) tryConfirmPeer(cc.peer, now);
}

unsigned Core::groupOfCall(const Call& c) const {
    unsigned g = elementBitForHandle(c.handle());
    if (c.fkt == kSwitchVisibility) g |= elementBitForHandle(c.handle2());
    return g & 0x1Fu;
}

void Core::emitGroupEvent(uint8_t group, uint8_t result, uint32_t updateId, uint32_t alertId, uint32_t groupEpoch) {
    if (!group || !result) return;
    GroupEvent ev;
    ev.seq = nextEventSeq_++;
    ev.updateId = updateId;
    ev.alertId = alertId;
    ev.groupEpoch = groupEpoch;
    ev.group = group;
    ev.result = result;
    groupEvents_.push_back(ev);
    if (groupEvents_.size() > 16) groupEvents_.erase(groupEvents_.begin());
    printf("[6WB Update] event seq=%u group=0x%02X update=%u result=%u alert=%u\n",
           (unsigned)ev.seq, group, (unsigned)updateId, (unsigned)result, (unsigned)alertId);
}

void Core::interruptGroup(unsigned groupMask, bool clearContent) {
    const uint16_t pair[5][2] = {{0x18,0x19},{0x1a,0x1a},{0x1b,0x1c},{0x1f,0x20},{0x23,0x24}};
    for (int i = 0; i < 5; ++i) {
        const unsigned bit = 1u << i;
        if (!(groupMask & bit)) continue;
        confirmTracking_[i] = false;
        confirmStartMs_[i] = 0;
        if (!clearContent) continue;
        groupPrepConfirmed_[i] = false;
        for (unsigned k = 0; k < 2; ++k) {
            const uint16_t h = pair[i][k];
            if (k == 1 && h == pair[i][0]) break;
            confirmedHandles_ &= ~bitFor(h);
        }
    }
}

void Core::registerBatchCalls(const Batch& b) {
    for (size_t i = 0; i < b.calls.size(); ++i) registerUpdateCall(b.calls[i]);
}

void Core::registerUpdateCall(const Call& c) {
    const unsigned group = groupOfCall(c);
    if (!group) return;
    int gi = -1;
    for (int i = 0; i < 5; ++i) if (group & (1u << i)) { gi = i; break; }
    if (gi < 0) return;
    const unsigned bit = 1u << gi;
    GroupUpdate& gu = groupUpdates_[gi];
    if (gu.active && gu.id != c.updateId) {
        emitGroupEvent(gu.group, kGroupResultReplaced, gu.id, gu.alertId, gu.groupEpoch);
        gu.active = false;
        interruptGroup(bit, false);
    }
    if (!gu.active) {
        gu = GroupUpdate();
        gu.active = true;
        gu.id = c.updateId;
        gu.alertId = c.alertId;
        gu.groupEpoch = c.groupEpoch;
        gu.group = (uint8_t)bit;
    }
    if (gu.id != c.updateId) return;
    ++gu.mandatoryTotal;
    ++gu.mandatoryRemaining;
    if (bit & (8u | 16u)) {
        const bool commit = c.fkt == kSwitchVisibility ||
            (c.fkt == kSetVisibility && c.payload.size() >= 3 && c.payload[2] != 0);
        const bool prep = !commit && c.fkt != kSetVisibility && isWriteFkt(c.fkt);
        if (commit) gu.hasCommitCall = true;
        if (prep) gu.hasPrepCall = true;
    }
}

bool Core::updateIsCurrent(const InFlight& f) const {
    if (!f.updateId) return false;
    const unsigned group = f.group & 0x1Fu;
    const int gi = fieldGroupIndex(group);
    if (gi < 0) return false;
    const GroupUpdate& gu = groupUpdates_[gi];
    return gu.active && gu.id == f.updateId;
}

void Core::failUpdateCallData(uint32_t updateId, uint8_t group, uint32_t alertId, uint32_t groupEpoch,
                              uint8_t result, uint32_t now) {
    (void)alertId; (void)groupEpoch; (void)now;
    if (!updateId) return;
    const unsigned low = unsigned(group) & 0x1Fu;
    const int gi = fieldGroupIndex(low);
    if (gi < 0) return;
    GroupUpdate& gu = groupUpdates_[gi];
    if (!gu.active || gu.id != updateId) return;
    gu.active = false;
    emitGroupEvent(gu.group, result, gu.id, gu.alertId, gu.groupEpoch);
    interruptGroup(gu.group, true);
}

void Core::failUpdateCall(const InFlight& f, uint8_t result, uint32_t now) {
    failUpdateCallData(f.updateId, f.group, f.alertId, f.groupEpoch, result, now);
}

void Core::cancelGroupUpdates(unsigned groupMask, uint8_t result, uint32_t now, bool clearContent) {
    groupMask &= 0x1Fu;
    for (int gi = 0; gi < 5; ++gi) {
        const unsigned bit = 1u << gi;
        if (!(groupMask & bit)) continue;
        GroupUpdate& gu = groupUpdates_[gi];
        if (gu.active) {
            gu.active = false;
            emitGroupEvent(gu.group, result, gu.id, gu.alertId, gu.groupEpoch);
        }
        if (clearContent) interruptGroup(bit, true);
    }
    (void)now;
}

void Core::noteUpdateAck(const InFlight& f, uint32_t now) {
    if (!f.updateId) return;
    const unsigned group = f.group & 0x1Fu;
    const int gi = fieldGroupIndex(group);
    if (gi < 0) return;
    GroupUpdate& gu = groupUpdates_[gi];
    if (!gu.active || gu.id != f.updateId) return;
    if (gu.mandatoryRemaining > 0) --gu.mandatoryRemaining;
    gu.lastAckMs = now;
    const unsigned bit = 1u << gi;
    const bool isHide = f.fkt == kSetVisibility && f.raw.size() >= 3 && f.raw[2] == 0;
    if (f.fkt == kSwitchVisibility) {
        if (f.handle2 >= 0x18 && f.handle2 <= 0x35) confirmedHandles_ |= bitFor(f.handle2);
    } else if (!isHide) {
        if (f.handle >= 0x18 && f.handle <= 0x35) confirmedHandles_ |= bitFor(f.handle);
    }
    if (bit & (8u | 16u)) {
        const bool commit = f.fkt == kSwitchVisibility ||
            (f.fkt == kSetVisibility && f.raw.size() >= 3 && f.raw[2] != 0);
        const bool prep = !commit && f.fkt != kSetVisibility && isWriteFkt(f.fkt);
        if (prep) groupPrepConfirmed_[gi] = true;
    }
    if (gu.mandatoryRemaining > 0) return;
    bool full = false;
    if (bit & (8u | 16u)) {
        full = gu.hasCommitCall && (!gu.hasPrepCall || groupPrepConfirmed_[gi]);
    } else if (bit == 4u) {
        full = (confirmedHandles_ & (bitFor(0x1b) | bitFor(0x1c))) == (bitFor(0x1b) | bitFor(0x1c));
    } else {
        full = true;
    }
    if (!full) return;
    gu.active = false;
    emitGroupEvent(gu.group, kGroupResultConfirmed, gu.id, gu.alertId, gu.groupEpoch);
    noteGroupSuccess(gu.group, now);
}

void Core::blockOverflowGroups(unsigned mask, uint32_t now) {
    const unsigned low = mask & 0x1Fu;
    if (low) {
        cancelGroupUpdates(low, kGroupResultAmbiguous, now, true);
        for (size_t i = inFlight_.size(); i > 0; --i) {
            InFlight& f = inFlight_[i - 1];
            if (!(unsigned(f.group) & low)) continue;
            InFlight dead = f;
            recent_.removeCall(dead.fkt, dead.raw);
            revertProvisional(dead, true);
            if (dead.handle && dead.handle <= kMaxHandle && fields_[dead.handle].owner == kOwnerSpeedCam)
                fields_[dead.handle].stage = kStageRefused;
            if (dead.releaseSerial) markReleaseCall(dead.releaseSerial, dead.fkt, dead.handle, 2, now);
            inFlight_.erase(inFlight_.begin() + (i - 1));
        }
        if (haveCurrent_ && !current_.isRelease) {
            for (size_t i = current_.calls.size(); i > nextCall_;) {
                --i;
                if (current_.calls[i].group & low) current_.calls.erase(current_.calls.begin() + i);
            }
        }
        for (size_t b = pending_.size(); b > 0; --b) {
            Batch& pb = pending_[b - 1];
            for (size_t i = pb.calls.size(); i > 0; --i)
                if (pb.calls[i - 1].group & low) pb.calls.erase(pb.calls.begin() + (i - 1));
            if (pb.calls.empty()) pending_.erase(pending_.begin() + (b - 1));
        }
    }
    finishIfDone(now);
}

void Core::onIndirect(const most::View& m, uint32_t now) {
    const uint16_t h = m.len >= 2 ? rdBe16(m.data) : 0;
    const uint16_t h2 = m.fkt == kSwitchVisibility && m.len >= 4 ? rdBe16(m.data + 2) : 0;
    unsigned group = h ? elementBitForHandle(h) : 0;
    if (h2) group |= elementBitForHandle(h2);
    ++stats_.foreignResponses;
    ++stats_.indirects;
    if (h) noteField(h, kFieldIndirect, 0, m.fkt, now);
    foreign_.src = m.src; foreign_.dst = m.dst; foreign_.fkt = m.fkt; foreign_.handle = h;
    if (!group) return;
    if (group & 32u) {
        // The shared frame is not an exclusive group: a foreign answer for it
        // must not block panel updates forever. Remember its obvious visibility
        // so SpeedCam can draw inside a frame another app keeps open, or open
        // its own once that app hides it.
        if (m.fkt == kSetVisibility && m.len >= 3 && cfg_.navFrame > 0 && h == (uint16_t)cfg_.navFrame) {
            const bool on = m.data[2] != 0;
            clearUnknownBits(32u);
            fields_[0x17].owner = on ? kOwnerFactoryNav : kOwnerNone;
            fields_[0x17].visible = on ? 2 : 1;
            fields_[0x17].stage = kStageAck;
            fields_[0x17].permission = on ? 0 : 1;
            fields_[0x17].preparingOwner = kPrepareNone;
            fields_[0x17].preparing = 0;
        }
        return;
    }
    const unsigned low = group & 0x1Fu;
    if (!low) return;
    if ((low & ownedMask_) && alertId_) {
        // Priority ownership holds the warning for its whole lifetime. On real
        // DSI transport another client's outgoing command is not delivered,
        // only the host's answer to it; treat that as an overwrite of our field
        // and redraw instead of blocking the owned group forever.
        overwrites_ |= low;
        if (h && h <= kMaxHandle) { fields_[h].conflict = 1; fields_[h].stage = kStageOverwrite; }
        if (h2 && h2 <= kMaxHandle) { fields_[h2].conflict = 1; fields_[h2].stage = kStageOverwrite; }
        bool cleared = false;
        for (size_t i = 0; i < indirectEvents_.size(); ++i) {
            IndirectEvent& ev = indirectEvents_[i];
            if (!ev.active || !(ev.group & low)) continue;
            ev.active = false;
            deactivateCandidates(ev.id);
            cleared = true;
        }
        if (indirectPersistentMask_ & low) { indirectPersistentMask_ &= ~low; cleared = true; }
        if (cleared) recomputeIndirectMask();
        bumpGroupEpoch(low);
        return;
    }
    // Foreign evidence withdraws the passive free baseline for this group so a
    // priority mode asks for a takeover instead of treating the field as shared.
    baselineFree_ &= ~low;
    shared_ &= ~low;
    const unsigned old = indirectBlocked_;
    addIndirectEvent(group, h, h2, m.fkt, m.dst, false, now);
    if ((indirectBlocked_ & ~old) != 0 || !(old & group))
        printf("[6WB Fields] indirect block group=0x%02X fkt=%03X handle=0x%02X src=%04X->%04X\n",
               group, m.fkt, h, m.src, m.dst);
}

void Core::onCommand(const most::View& m, uint32_t now) {
    ++stats_.navCommands;
    ++stats_.navMsgs;
    lastNavMs_ = now;
    const uint16_t h = m.len >= 2 ? rdBe16(m.data) : 0;
    const uint16_t h2 = m.fkt == kSwitchVisibility && m.len >= 4 ? rdBe16(m.data + 2) : 0;
    foreign_.src = m.src; foreign_.dst = m.dst; foreign_.fkt = m.fkt; foreign_.handle = h;
    if (!isWriteFkt(m.fkt) || !h) {
        if (h) noteField(h, kFieldFactoryNav, 0, m.fkt, now);
        return;
    }
    observePeer(m.src, now);
    // A verified command supplies fresh state for its handles; it removes only
    // indirect reasons attached to those handles, never unrelated reasons.
    removeIndirectForHandles(h, h2, now);
    // Remember the foreign command so its ResultAck copy is not mistaken for a new write.
    {
        ForeignCmd fc;
        fc.src = m.src; fc.dst = m.dst; fc.fkt = m.fkt; fc.handle = h; fc.handle2 = h2;
        fc.op = m.op; fc.stamp = now;
        fc.payload.assign(m.data, m.data + m.len);
        fc.payload = responsePayload(m.fkt, fc.payload);
        foreignCmds_.push_back(fc);
        if (foreignCmds_.size() > 32) foreignCmds_.erase(foreignCmds_.begin());
    }
    unsigned group = elementBitForHandle(h);
    if (h2) group |= elementBitForHandle(h2);
    baselineFree_ = 0;                         // navigation evidence has begun; no global free baseline
    if (group & 0x1Fu) cancelGroupUpdates(group & 0x1Fu, kGroupResultCancelled, now, true);
    const bool frameCmd = m.fkt == kSetVisibility && m.len >= 3 && cfg_.navFrame > 0 && h == unsigned(cfg_.navFrame);
    if (frameCmd) {
        const bool on = m.data[2] != 0;
        routeOn_ = on;
        frameOff_ = !on;
        clearUnknownBits(32u);
        noteField(h, kFieldFactoryNav, kOwnerFactoryNav, m.fkt, now, on ? 2 : 1, 0);
        fields_[h].permission = on ? 0 : 1;
        fields_[h].preparingOwner = kPrepareNone;
    } else if (group && (group & 64u)) {
        noteField(h, kFieldFactoryNav, kOwnerFactoryNav, m.fkt, now, -1, (hidden_ & bitFor(h)) ? 1 : -1);
        if (ownedMask_ || overwrites_) {
            if (!(overwrites_ & 64u)) overwrites_ |= 64u;
            if (h <= kMaxHandle) { fields_[h].conflict = 1; fields_[h].stage = kStageOverwrite; }
        }
        if (!frameOff_ && draws(m)) routeOn_ = true;
        if (!navActive_) {
            navActive_ = true;
            char why[96];
            snprintf(why, sizeof(why), "factory navigation: %04X->%04X %03X %s %s(%X) len %u", m.src, m.dst, m.fkt,
                     fktName(m.fkt), most::opName(m.op), m.op, (unsigned)m.len);
            refresh(why, now);
        }
        return;
    } else if (group) {
        clearUnknownBits(group & 0x1Fu);
        // While paused after repeated priority conflicts, every new foreign write
        // restarts the stability window; it does not add another attempt.
        for (int i = 0; i < 5; ++i) {
            if (!(group & (1u << i))) continue;
            if (backoffPaused_[i]) {
                stabilityUntilMs_[i] = now + 2000;
                backoffUntilMs_[i] = now + 2000;
                backoffMask_ |= (1u << i);
            }
        }
        if (m.fkt == kSetVisibility && m.len >= 3) {
            const bool on = m.data[2] != 0;
            hidden_ = on ? (hidden_ & ~bitFor(h)) : (hidden_ | bitFor(h));
            noteField(h, kFieldFactoryNav, kOwnerFactoryNav, m.fkt, now, on ? 2 : 1, 0);
            fields_[h].permission = on ? 0 : 1;
            fields_[h].preparingOwner = kPrepareNone;
            fields_[h].releaseConfirmed = on ? 0 : 1;
            recomputeForeignPreparing();
        } else if (m.fkt == kSwitchVisibility && m.len >= 4) {
            hidden_ |= bitFor(h);
            hidden_ &= ~bitFor(h2);
            noteField(h, kFieldFactoryNav, kOwnerFactoryNav, m.fkt, now, 1, 0);
            noteField(h2, kFieldFactoryNav, kOwnerFactoryNav, m.fkt, now, 2, 0);
            fields_[h].permission = 1;
            fields_[h].preparingOwner = kPrepareNone;
            fields_[h].releaseConfirmed = 1;
            fields_[h2].permission = 0;
            fields_[h2].preparingOwner = kPrepareNone;
            fields_[h2].releaseConfirmed = 0;
            recomputeForeignPreparing();
        } else {
            const bool wasHidden = (hidden_ & bitFor(h)) != 0 || fields_[h].visible == 1;
            if (wasHidden) hidden_ &= ~bitFor(h);
            fields_[h].permission = 0;
            noteField(h, kFieldFactoryNav, kOwnerFactoryNav, m.fkt, now, -1, wasHidden ? 1 : 0);
            if (wasHidden) {
                fields_[h].preparingOwner = kPrepareForeign;
                fields_[h].preparing = 1;
            }
            recomputeForeignPreparing();
        }
        if (!frameCmd && draws(m) && !frameOff_) routeOn_ = true;
        const unsigned revokeShared = group & shared_;
        const unsigned revokeOwned = group & ownedMask_;
        if (revokeShared) shared_ &= ~revokeShared;
        if (revokeOwned) {
            ownedMask_ &= ~revokeOwned;
            overwrites_ |= revokeOwned;
            if (h <= kMaxHandle) { fields_[h].conflict = 1; fields_[h].stage = kStageOverwrite; }
            if (h2 && h2 <= kMaxHandle) { fields_[h2].conflict = 1; fields_[h2].stage = kStageOverwrite; }
            noteConflict(revokeOwned, now);
        }
        if (revokeShared || revokeOwned) {
            bumpGroupEpoch(group);
            printf("[6WB Fields] yield group=0x%02X shared=%X owned=%X h=0x%02X src=%04X->%04X\n",
                   group, shared_, ownedMask_, h, m.src, m.dst);
        }
        if (group & 32u) {
            // Frame handle through SwitchVisibility or other write.
            if ((ownedMask_ || overwrites_) && !(overwrites_ & 32u)) overwrites_ |= 32;
            noteField(h, kFieldFactoryNav, kOwnerFactoryNav, m.fkt, now);
        }
        const bool wasActive = navActive_;
        if (!navActive_) navActive_ = true;
        if ((!wasActive || revokeShared || revokeOwned) && (shared_ | ownedMask_) == 0) {
            refresh("navigation resumed drawing", now);
        }
        return;
    } else {
        // Unmapped/hidden foreign field (0x1D/0x1E/0x35 etc.).
        noteField(h, kFieldFactoryNav, kOwnerFactoryNav, m.fkt, now, -1, (hidden_ & bitFor(h)) ? 1 : -1);
        if (ownedMask_ || overwrites_) {
            const unsigned bits = overwriteBits(h);
            if (bits && !(overwrites_ & bits)) overwrites_ |= bits;
            if (h <= kMaxHandle) { fields_[h].conflict = 1; fields_[h].stage = kStageOverwrite; }
        }
        if (!frameOff_ && draws(m)) routeOn_ = true;
        if (!navActive_) {
            navActive_ = true;
            char why[96];
            snprintf(why, sizeof(why), "factory navigation: %04X->%04X %03X %s %s(%X) len %u", m.src, m.dst, m.fkt,
                     fktName(m.fkt), most::opName(m.op), m.op, (unsigned)m.len);
            refresh(why, now);
        }
        return;
    }
    if (ownedMask_ || overwrites_) {
        const unsigned bits = frameCmd ? 32u : overwriteBits(h);
        if (bits) {
            overwrites_ |= bits;
            if (h <= kMaxHandle) { fields_[h].conflict = 1; fields_[h].stage = kStageOverwrite; }
        }
    }
    if (!navActive_) {
        navActive_ = true;
        char why[96];
        snprintf(why, sizeof(why), "factory navigation: %04X->%04X %03X %s %s(%X) len %u", m.src, m.dst, m.fkt,
                 fktName(m.fkt), most::opName(m.op), m.op, (unsigned)m.len);
        refresh(why, now);
    }
}

// ErrorAck (9) carries the handle first, like every answer to an Ack method; Error (F) does not, so it matches on the
// function alone. A refusal fails the terminal unless it belongs to a dropped call or the optional size measurement.
void Core::onAnswer(const most::View& m, uint32_t now) {
    const bool error = m.op != most::kOpResultAck && m.op != most::kOpStatus;
    const bool query = isQueryFkt(m.fkt);
    if (m.op == most::kOpProcessingAck || m.op == most::kOpProcessing) {
        if (haveCurrent_ && current_.slot == kSlotBufferTest)
            printf("[6WB Test] 82/00 fkt=%03X interim=%s len=%u\n",m.fkt,most::opName(m.op),(unsigned)m.len);
        return;
    }
    if (m.op != most::kOpError && m.len >= 2)
        noteField(rdBe16(m.data), query ? kFieldQuery : kFieldResponse, 0, m.fkt, now);
    // The legacy fitter accepts additional replies. Only a solicited current-primary ResultAck is hide proof.
    if (proofPending_ && most::classify(m) == most::kNormal && m.fkt == kGetSize && m.op == most::kOpResultAck &&
        (m.len == 6 || (m.len == 7 && m.data[2] == 1)) && rdBe16(m.data) == cfg_.measureHandle) {
        const uint8_t* a = m.data + (m.len == 7 ? 3 : 2);
        int w = rdBe16(a), h = rdBe16(a+2);
        if (w >= 24 && h >= 24 && w <= 1023 && h <= 1023) {
            compactSize_ = w == 126 && h == 77;
            proofPending_ = false;
            if (compactSize_) ++epoch_; // late evidence redraws the same view even with pinned/equal geometry
        }
    }
    if (m.fkt == kGetSize && (m.op == most::kOpError ||
        (m.op == most::kOpErrorAck && m.len >= 2 && rdBe16(m.data) == cfg_.measureHandle))) proofPending_ = false;
    const bool sized = (m.op == most::kOpResultAck || m.op == most::kOpStatus) &&
                       (m.len == 6 || (m.len == 7 && m.data[2] == 1));
    if (m.fkt == kGetSize && cfg_.measureHandle) {
        const bool errorOp = m.op == most::kOpError || m.op == most::kOpErrorAck;
        const bool resultOp = m.op == most::kOpResultAck || m.op == most::kOpStatus;
        const bool hasHandle = m.op != most::kOpError && m.len >= 2;
        const uint16_t mh = hasHandle ? rdBe16(m.data) : 0;
        const bool ourHandle = hasHandle && mh == cfg_.measureHandle;
        // next() counts the request as in flight; measureUnsent_ only tracks
        // the short window before the send guard accepts the message.
        const bool awaiting = measureInFlight_;
        // A result for the measured handle while a measurement is listening,
        // including a late one after all forms were tried.
        if (measureListening_ && ourHandle && resultOp) {
            int w = 0, h = 0;
            if (sizeAnswerValues(m, cfg_.measureHandle, w, h)) {
                if (w > 0 && h > 0) {
                    const bool late = measureLate_ || measureExhausted_ || measureAnyTimeout_ ||
                                      (measureInFlight_ && left(measureSentMs_, cfg_.copyMs, now) == 0);
                    if (late)
                        printf("[HudTerm] ImageGetSize answered late, after %u ms: %dx%d\n",
                               (unsigned)(now - measureSentMs_), w, h);
                    const MeasureFormSpec spec = measureFormAt(cfg_.instance, cfg_.measureHandle, measureForm_);
                    note("answer inst=%u handle=0x%02X size=%dx%d len=%u late=%u form=%s tx=%u data=%s",
                         (unsigned)cfg_.instance, cfg_.measureHandle, w, h, (unsigned)m.len,
                         late ? 1u : 0u, spec.name, (unsigned)spec.txType,
                         hexBytes(m.data, m.len).c_str());
                    sizeW_ = w; sizeH_ = h; haveSize_ = true;
                    cancelMeasure();
                    recent_.addResponse(kGetSize, m.data, m.len, now);
                    ++stats_.answers;
                    return;
                }
                if (awaiting) {
                    const MeasureFormSpec spec = measureFormAt(cfg_.instance, cfg_.measureHandle, measureForm_);
                    note("refused-zero inst=%u handle=0x%02X form=%s tx=%u size=%dx%d data=%s",
                         (unsigned)cfg_.instance, cfg_.measureHandle, spec.name, (unsigned)spec.txType, w, h,
                         hexBytes(m.data, m.len).c_str());
                    recent_.addResponse(kGetSize, m.data, m.len, now);
                    ++stats_.answers;
                    nextMeasureForm(now, true, "zero");
                    return;
                }
            } else if (awaiting) {
                const MeasureFormSpec spec = measureFormAt(cfg_.instance, cfg_.measureHandle, measureForm_);
                note("refused-shape inst=%u handle=0x%02X form=%s tx=%u len=%u data=%s",
                     (unsigned)cfg_.instance, cfg_.measureHandle, spec.name, (unsigned)spec.txType,
                     (unsigned)m.len, hexBytes(m.data, m.len).c_str());
                recent_.addResponse(kGetSize, m.data, m.len, now);
                ++stats_.answers;
                nextMeasureForm(now, true, "shape");
                return;
            }
        }
        if (errorOp && awaiting && (ourHandle || m.op == most::kOpError)) {
            const MeasureFormSpec spec = measureFormAt(cfg_.instance, cfg_.measureHandle, measureForm_);
            note("refused inst=%u handle=0x%02X form=%s tx=%u op=%s len=%u data=%s",
                 (unsigned)cfg_.instance, cfg_.measureHandle, spec.name, (unsigned)spec.txType,
                 most::opName(m.op), (unsigned)m.len, hexBytes(m.data, m.len).c_str());
            recent_.addResponse(kGetSize, m.data, m.len, now);
            ++stats_.answers;
            nextMeasureForm(now, true, "error");
            return;
        }
    }
    if (query && !error) {
        // IsVisible/GetSize queries never confirm a field write or change navigation state.
        ++stats_.queries;
        return;
    }
    const bool byHandle = m.op != most::kOpError && m.len >= 2;
    const uint16_t h = byHandle ? rdBe16(m.data) : 0;
    const std::vector<uint8_t> answerNorm = m.len ? responsePayload(m.fkt, std::vector<uint8_t>(m.data, m.data + m.len))
                                                 : std::vector<uint8_t>();
    if (ambiguousOverflowMask_) {
        unsigned group = h ? elementBitForHandle(h) : 0;
        if (m.fkt == kSwitchVisibility && m.len >= 4) group |= elementBitForHandle(rdBe16(m.data + 2));
        if (!byHandle) {
            // Bare Error has no address: cover every group compatible with this function.
            for (size_t i = 0; i < inFlight_.size(); ++i)
                if (inFlight_[i].fkt == m.fkt) group |= inFlight_[i].group & 0x1Fu;
            for (size_t i = 0; i < dropped_.size(); ++i)
                if (dropped_[i].fkt == m.fkt) group |= dropped_[i].group & 0x1Fu;
            for (size_t i = 0; i < ambiguousKeys_.size(); ++i)
                if (ambiguousKeys_[i].fkt == m.fkt) {
                    group |= ambiguousKeys_[i].group & 0x1Fu;
                    if (ambiguousKeys_[i].handle) group |= elementBitForHandle(ambiguousKeys_[i].handle);
                }
            if (haveCurrent_) for (size_t i = 0; i < current_.calls.size(); ++i)
                if (current_.calls[i].fkt == m.fkt) group |= current_.calls[i].group & 0x1Fu;
            for (size_t b = 0; b < pending_.size(); ++b)
                for (size_t i = 0; i < pending_[b].calls.size(); ++i)
                    if (pending_[b].calls[i].fkt == m.fkt) group |= pending_[b].calls[i].group & 0x1Fu;
            if (!group && isWriteFkt(m.fkt)) group = 0x1Fu;
        }
        if (group & ambiguousOverflowMask_) {
            ++stats_.ambiguous;
            printf("[HudTerm] reply ignored: ambiguous-overflow block group=0x%02X fkt=%03X\n", group, m.fkt);
            return;
        }
    }
    // A key blocked as ambiguous must be checked before matching the current inFlight_.
    for (size_t k = 0; k < ambiguousKeys_.size(); ++k) {
        const AmbiguousKey& ak = ambiguousKeys_[k];
        if (ak.fkt != m.fkt) continue;
        if (ak.broad) {
            if (byHandle && ak.handle != h) continue;
        } else {
            if (!byHandle || ak.handle != h) continue;
            if (!error && ak.payload != answerNorm) continue;
            if (ak.handle2 && m.fkt == kSwitchVisibility && m.len >= 4 && rdBe16(m.data + 2) != ak.handle2) continue;
        }
        ++stats_.ambiguous;
        printf("[HudTerm] reply for blocked/ambiguous key fkt=%03X handle=0x%02X op=%s: ignored\n",
               m.fkt, h, most::opName(m.op));
        return;
    }
    // Find exact in-flight candidates. Error(F) has no handle and matches on the function.
    size_t match = inFlight_.size();
    int count = 0;
    for (size_t i = 0; i < inFlight_.size(); ++i) {
        const InFlight& f = inFlight_[i];
        bool ok = false;
        if (error) {
            ok = f.fkt == m.fkt && (!byHandle || f.handle == h);
        } else {
            ok = responseMatches(f, m);
        }
        if (ok) { if (!count) match = i; ++count; }
    }
    // A short/prefix reply cannot distinguish two operations sharing fkt+handle.
    bool shortAmbiguous = false;
    if (!error && m.len >= 2) {
        const std::vector<uint8_t> observed(m.data, m.data + m.len);
        for (size_t i = 0; i < inFlight_.size() && !shortAmbiguous; ++i) {
            const InFlight& f = inFlight_[i];
            if (f.fkt != m.fkt || f.handle != h) continue;
            if (isShortTextAck(m.fkt, f.payload, m.data, m.len)) continue;
            if (m.fkt == kAddBitmap && isBitmapAck(f.raw, m.data, m.len)) continue;
            if (f.payload.size() > observed.size() &&
                std::equal(observed.begin(), observed.end(), f.payload.begin())) shortAmbiguous = true;
        }
        for (size_t i = 0; i < dropped_.size() && !shortAmbiguous; ++i) {
            const InFlight& f = dropped_[i];
            if (f.fkt != m.fkt || f.handle != h) continue;
            if (isShortTextAck(m.fkt, f.payload, m.data, m.len)) continue;
            if (m.fkt == kAddBitmap && isBitmapAck(f.raw, m.data, m.len)) continue;
            if (f.payload.size() > observed.size() &&
                std::equal(observed.begin(), observed.end(), f.payload.begin())) shortAmbiguous = true;
        }
    }
    if (shortAmbiguous) {
        std::vector<size_t> victims;
        for (size_t i = 0; i < inFlight_.size(); ++i)
            if (inFlight_[i].fkt == m.fkt && inFlight_[i].handle == h) victims.push_back(i);
        if (victims.empty()) {
            addAmbiguousKey(m.fkt, h, 0, 0, std::vector<uint8_t>(), true, now);
            ++stats_.ambiguous;
            return;
        }
        for (size_t v = victims.size(); v > 0; --v) {
            InFlight f = inFlight_[victims[v - 1]];
            inFlight_.erase(inFlight_.begin() + victims[v - 1]);
            addAmbiguousKey(f.fkt, f.handle, f.handle2, f.group, std::vector<uint8_t>(), true, now);
            failUpdateCall(f, kGroupResultAmbiguous, now);
            revertProvisional(f, true);
            if (f.handle && f.handle <= kMaxHandle && fields_[f.handle].owner == kOwnerSpeedCam)
                fields_[f.handle].stage = kStageRefused;
            if (f.releaseSerial) markReleaseCall(f.releaseSerial, f.fkt, f.handle, 2, now);
            if (f.group) skipGroupCalls(f.group, now, f.updateId, f.releaseSerial);
        }
        ++stats_.ambiguous;
        printf("[HudTerm] short/ambiguous reply fkt=%03X handle=0x%02X: write key blocked\n", m.fkt, h);
        finishIfDone(now);
        return;
    }
    if (count > 1) {
        // Identical idempotent calls (for example the same ImageSetFillColor
        // repeated within one vector icon) are answered by identical echoes;
        // match them in FIFO order instead of treating them as ambiguous.
        // Distinct operations sharing fkt+handle remain ambiguous.
        bool identical = !error && match < inFlight_.size();
        if (identical) {
            const InFlight& first = inFlight_[match];
            for (size_t i = 0; i < inFlight_.size(); ++i) {
                const InFlight& f = inFlight_[i];
                if (!responseMatches(f, m)) continue;
                if (f.fkt != first.fkt || f.handle != first.handle || f.raw != first.raw) {
                    identical = false;
                    break;
                }
            }
        }
        if (!identical) {
            // Duplicate distinct operations in flight: no reply can identify one of them.
            std::vector<size_t> victims;
            for (size_t i = 0; i < inFlight_.size(); ++i)
                if (inFlight_[i].fkt == m.fkt && (error ? (!byHandle || inFlight_[i].handle == h) : responseMatches(inFlight_[i], m)))
                    victims.push_back(i);
            for (size_t v = victims.size(); v > 0; --v) {
                InFlight f = inFlight_[victims[v - 1]];
                inFlight_.erase(inFlight_.begin() + victims[v - 1]);
                addAmbiguousKey(f.fkt, f.handle, f.handle2, f.group, f.payload, false, now);
                failUpdateCall(f, kGroupResultAmbiguous, now);
                revertProvisional(f, true);
                if (f.handle && f.handle <= kMaxHandle && fields_[f.handle].owner == kOwnerSpeedCam)
                    fields_[f.handle].stage = kStageRefused;
                if (f.releaseSerial) markReleaseCall(f.releaseSerial, f.fkt, f.handle, 2, now);
                if (f.group) skipGroupCalls(f.group, now, f.updateId, f.releaseSerial);
            }
            ++stats_.ambiguous;
            finishIfDone(now);
            return;
        }
        // Keep `match` (the oldest identical call) and handle one answer below.
    }
    bool matched = match < inFlight_.size();
    InFlight fi;
    if (matched) fi = inFlight_[match];
    size_t i = match;
    bool rowReply = matched && current_.slot != kSlotBufferTest && cfg_.handles.hasOverlayBitmap(inFlight_[i].handle);
    if (matched && (current_.slot == kSlotBufferTest || rowReply)) {
        for (size_t off = 0; off == 0 || off < m.len; off += 32) {
            char data[97] = {0};
            for (size_t j = 0; off + j < m.len && j < 32; ++j)
                snprintf(data + 3 * j, 4, "%02X ", (unsigned)m.data[off + j]);
            printf("[%s] 82/00 seq=%u handle=0x%02X fkt=%03X reply=%s op=%X elapsed=%ums len=%u offset=%u data=%s\n",
                   rowReply ? "6WB Row" : "6WB Test",
                   inFlight_[i].testTag, inFlight_[i].handle, m.fkt, most::opName(m.op), m.op,
                   now - inFlight_[i].sentMs, (unsigned)m.len, (unsigned)off, data);
        }
        if (!rowReply && m.fkt == kGetSize && sized) {
            const uint8_t* a = m.data + m.len - 4;
            int w = rdBe16(a), hgt = rdBe16(a + 2);
            printf("[6WB Test] handle=0x%02X size=%dx%d expected=%dx%d\n", h, w, hgt, current_.testWidth, current_.testHeight);
            if (current_.testWidth && (w != current_.testWidth || hgt != current_.testHeight)) {
                ++testErrors_;
                printf("[6WB Test] unexpected size, skip drawing\n");
                nextCall_ = current_.calls.size();
            }
        }
    }
    if (matched && current_.label.compare(0, 10, "6wb camera") == 0 &&
        (error || m.fkt == kSetVisibility || m.fkt == kSwitchVisibility ||
         m.fkt == kTextareaSetText || m.fkt == kPotentiometerSetValue))
        printf("[HudTerm] %s handle=0x%02X fkt=%03X reply=%s\n", current_.label.c_str(),
               inFlight_[i].handle, m.fkt, most::opName(m.op));
    if (cfg_.traceProjection && matched && inFlight_[i].handle == 0x1A &&
        (m.fkt == kTextareaSetText || m.fkt == kSetVisibility) &&
        (current_.label.compare(0, 11, "6wb street ") == 0 || current_.label == "6wb clear"))
        printf("[HudTerm] 82/%02X street field=0x1A fkt=%03X reply=%s epoch=%u\n",
               cfg_.instance, m.fkt, most::opName(m.op), (unsigned)epoch_);
    const bool overlay = matched && m.fkt == kAddBitmap && cfg_.handles.hasOverlayBitmap(inFlight_[i].handle);
    if (overlay)
        printf("[HudTerm] camera bitmap handle=0x%02X fkt=C05 reply=%s elapsed=%ums\n",
               inFlight_[i].handle, most::opName(m.op), now - inFlight_[i].sentMs);
    const bool bitmapCall = matched && inFlight_[i].allowTimeout && cfg_.handles.hasBitmap(inFlight_[i].handle);
    if (matched) {
        if (now - inFlight_[i].sentMs > cfg_.copyMs) ++stats_.slow;
        const bool stale = fi.updateId && !updateIsCurrent(fi);
        if (error) {
            revertProvisional(fi, true);
            if (!stale) {
                if (h && h <= kMaxHandle) fields_[h].stage = kStageRefused;
                if (fi.handle2 && fi.handle2 <= kMaxHandle) fields_[fi.handle2].stage = kStageRefused;
                if (fi.updateId) failUpdateCall(fi, kGroupResultRefused, now);
            }
        } else {
            uint32_t opId = fi.recentId;
            if (opId) recent_.markDirect(opId, now);
            else recent_.markDirectPayload(m.fkt, m.data, m.len, now, &opId);
            if (opId) noteDirectOp(opId, now);
            if (!stale) {
                if (h && h <= kMaxHandle && fields_[h].owner == kOwnerSpeedCam) fields_[h].stage = kStageAck;
                if (fi.handle2 && fi.handle2 <= kMaxHandle && fields_[fi.handle2].owner == kOwnerSpeedCam)
                    fields_[fi.handle2].stage = kStageAck;
                if (fi.updateId) noteUpdateAck(fi, now);
                if (fi.releaseSerial) markReleaseCall(fi.releaseSerial, fi.fkt, fi.handle, 1, now);
            }
        }
        inFlight_.erase(inFlight_.begin() + i);
    }
    if (matched && error && fi.releaseSerial) markReleaseCall(fi.releaseSerial, fi.fkt, fi.handle, 0, now);
    if (matched && error) recent_.addResponse(m.fkt, m.data, m.len, now);
    if (error && !matched && takeDropped(m.fkt, byHandle, h, now)) {
        ++stats_.lateErrors;
        printf("[HudTerm] %s(%X) to %03X %s handle %u, a call dropped when the terminal left ready: not a failure\n",
               most::opName(m.op), m.op, m.fkt, fktName(m.fkt), h);
        return;
    }
    if (!matched && m.op == most::kOpErrorAck && m.fkt == kGetSize && cfg_.measureHandle && h == cfg_.measureHandle) {
        ++stats_.lateErrors;
        printf("[HudTerm] late ImageGetSize refusal ignored; keeping the current bounds\n");
        return;
    }
    if (error) {
        ++stats_.errors;
        char why[160];
        int n = snprintf(why, sizeof(why), "%s(%X) to %03X %s%s, payload", most::opName(m.op), m.op, m.fkt, fktName(m.fkt),
                         matched ? "" : " (matches no call in flight)");
        for (size_t k = 0; k < m.len && k < 12 && n < (int)sizeof(why) - 4; ++k)
            n += snprintf(why + n, sizeof(why) - n, " %02x", m.data[k]);
        if (overlay) {
            if (current_.slot == kSlotBufferTest) ++testErrors_;
            printf("[HudTerm] %s: keeping vector sign\n", why);
            finishIfDone(now);
            return;
        }
        if (matched && current_.slot == kSlotBufferTest) {
            ++testErrors_;
            printf("[6WB Test] %s\n", why);
            if (current_.label == "6wb buffer test") nextCall_ = current_.calls.size();
            finishIfDone(now);
            return;
        }
        if (matched && current_.slot == kSlotThen) {
            printf("[HudTerm] %s: following maneuver refused\n", why);
            nextCall_ = current_.calls.size();
            finishIfDone(now);
            return;
        }
        if (bitmapCall) {
            ++bitmapFailures_;
            printf("[HudTerm] %s: optional bitmap surface refused\n", why);
            finishIfDone(now);
            return;
        }
        if (matched && (m.fkt == kTextareaSetText || m.fkt == kPotentiometerSetValue)) {
            printf("[HudTerm] %s: %s refused, guidance kept\n", why,
                   m.fkt == kTextareaSetText ? "text" : "distance bar");
            if (m.fkt == kTextareaSetText) {
                ++textRefusals_;
                lastRefusedText_ = h;
            }
            finishIfDone(now);
            return;
        }
        if (matched && (fi.updateId || fi.releaseSerial)) {
            printf("[HudTerm] %s: group update or release refused, terminal kept\n", why);
            finishIfDone(now);
            return;
        }
        fail(why, now);
        return;
    }
    if (!matched) {
        takeDropped(m.fkt, byHandle, h, now);
        ++stats_.strays;
        return;
    }
    ++stats_.answers;
    finishIfDone(now);
}

// Whether a navigation message draws: a route is on screen.
// Clearing up (RemoveAllItems, empty texts, other instances switched off) is not drawing.
static bool draws(const most::View& m) {
    switch (m.fkt) {
        case kSwitchVisibility: case kAddPolygon: case kAddCircle: case kAddCircleDiameter: case kAddBitmap:
            return true;
        case kTextareaSetText:                    // handle, encoding byte, then the text
            for (size_t i = 3; i < m.len; ++i)
                if (m.data[i]) return true;
            return false;
        default:
            return false;
    }
}

// Logical element bits match display::LayoutElement: 1 sign, 2 type, 4 distance pair,
// 8 icon, 16 scale.
static unsigned field(unsigned h) { return elementBitForHandle((uint16_t)h) & 0x1Fu; }
static unsigned bitFor(unsigned h) {
    return (h >= 0x18 && h <= 0x35) ? (1u << (h - 0x18)) : 0;
}
static unsigned overwriteBits(unsigned h) {
    if (h == 0x17) return 32;
    const unsigned group = field(h);
    if (group) return group;
    if (h == 0x1d || h == 0x1e || h == 0x35) return 64;
    return 0;
}
static bool isWriteFkt(uint16_t fkt) {
    return fkt != kGetSize && fkt != kIsVisible;
}

bool Core::responseMatches(const InFlight& f, const most::View& m) const {
    if (f.fkt != m.fkt) return false;
    if (isErrorOp(m.op)) {
        if (m.op == most::kOpError) return true;
        return m.len >= 2 && rdBe16(m.data) == f.handle;
    }
    if (m.op != most::kOpResultAck && m.op != most::kOpStatus) return false;
    if (m.len < 2 || rdBe16(m.data) != f.handle) return false;
    if (f.fkt == kSwitchVisibility && f.handle2 && m.len >= 4 && rdBe16(m.data + 2) != f.handle2) return false;
    return responsePayloadMatches(f.fkt, f.raw, f.payload, m.data, m.len);
}

void Core::addAmbiguousKey(uint16_t fkt, uint16_t handle, uint16_t handle2, uint8_t group,
                           const std::vector<uint8_t>& payload, bool broad, uint32_t now) {
    if (broad) handle2 = 0;
    for (size_t i = 0; i < ambiguousKeys_.size(); ++i) {
        const AmbiguousKey& k = ambiguousKeys_[i];
        if (k.fkt == fkt && k.handle == handle && k.handle2 == handle2 && k.broad == broad &&
            (broad || k.payload == payload)) return;
    }
    if (ambiguousKeys_.size() >= 64) {
        unsigned affected = group & (0x1Fu | 32u);
        if (!affected && handle) affected = elementBitForHandle(handle);
        if (!affected) {
            for (size_t i = 0; i < inFlight_.size(); ++i)
                if (inFlight_[i].fkt == fkt) affected |= inFlight_[i].group & (0x1Fu | 32u);
            for (size_t i = 0; i < dropped_.size(); ++i)
                if (dropped_[i].fkt == fkt) affected |= dropped_[i].group & (0x1Fu | 32u);
            for (size_t i = 0; i < ambiguousKeys_.size(); ++i)
                if (ambiguousKeys_[i].fkt == fkt) {
                    affected |= ambiguousKeys_[i].group & (0x1Fu | 32u);
                    if (ambiguousKeys_[i].handle) affected |= elementBitForHandle(ambiguousKeys_[i].handle);
                }
            if (!affected && isWriteFkt(fkt)) affected = 0x1Fu;
        }
        if (affected) {
            const unsigned newly = affected & ~ambiguousOverflowMask_;
            ambiguousOverflowMask_ |= affected;
            ++stats_.ambiguousOverflow;
            if (newly) blockOverflowGroups(newly, now);
            if (!overflowLogMs_ || (int32_t)(now - overflowLogMs_) >= 1000) {
                overflowLogMs_ = now;
                printf("[HudTerm] ambiguous key table full: overflow block group=0x%02X mask=0x%02X\n",
                       affected, ambiguousOverflowMask_);
            }
        }
        return;
    }
    AmbiguousKey k;
    k.fkt = fkt; k.handle = handle; k.handle2 = handle2; k.group = group;
    k.broad = broad; k.stamp = now; k.payload = payload;
    ambiguousKeys_.push_back(k);
}

bool Core::ambiguousKeyMatches(uint16_t fkt, uint16_t handle, const std::vector<uint8_t>& payload) const {
    if (handle) {
        const unsigned g = elementBitForHandle(handle);
        if (g & ambiguousOverflowMask_) return true;
    }
    for (size_t i = 0; i < ambiguousKeys_.size(); ++i) {
        const AmbiguousKey& k = ambiguousKeys_[i];
        if (k.fkt != fkt || k.handle != handle) continue;
        if (k.broad) return true;
        if (k.payload == payload) return true;
    }
    return false;
}

bool Core::responseKeyAmbiguous(const most::View& m, uint16_t handle, bool success) const {
    if (m.len < 2 && success) return false;
    return ambiguousKeyMatches(m.fkt, handle, std::vector<uint8_t>());
}

void Core::noteCallSent(const Call& c, InFlight& f, uint32_t now) {
    const uint16_t h = c.handle();
    if (!h) return;
    if (c.fkt == kSwitchVisibility && c.payload.size() >= 4) {
        const uint16_t show = rdBe16(&c.payload[2]);
        f.beforeHandle[0] = h; f.touched[0] = h != 0;
        if (h <= kMaxHandle) f.before[0] = fields_[h];
        if (show != h) { f.beforeHandle[1] = show; f.touched[1] = 1; if (show <= kMaxHandle) f.before[1] = fields_[show]; }
        noteField(h, kFieldSpeedCam, kOwnerSpeedCam, c.fkt, now, 1, 0, kStageSent);
        if (h <= kMaxHandle) {
            fields_[h].preparingOwner = kPrepareNone; fields_[h].preparing = 0;
            fields_[h].prepareId = f.testTag; fields_[h].prepareEpoch = f.groupEpoch;
            fields_[h].prepareAlertId = f.alertId; fields_[h].releaseConfirmed = 1;
            f.after[0] = fields_[h];
        }
        noteField(show, kFieldSpeedCam, kOwnerSpeedCam, c.fkt, now, 2, 0, kStageSent);
        if (show <= kMaxHandle) {
            fields_[show].preparingOwner = kPrepareNone; fields_[show].preparing = 0;
            fields_[show].prepareId = f.testTag; fields_[show].prepareEpoch = f.groupEpoch;
            fields_[show].prepareAlertId = f.alertId; fields_[show].releaseConfirmed = 0;
            f.after[1] = fields_[show];
        }
        return;
    }
    f.beforeHandle[0] = h; f.touched[0] = 1;
    if (h <= kMaxHandle) f.before[0] = fields_[h];
    int visible = -1, preparing = -1;
    uint8_t prepOwner = kPrepareNone;
    if (c.fkt == kSetVisibility && c.payload.size() >= 3) {
        visible = c.payload[2] ? 2 : 1;
        preparing = 0;
    } else if (isWriteFkt(c.fkt)) {
        const bool hiddenHalf = h <= kMaxHandle &&
            (fields_[h].visible == 1 || (hidden_ & bitFor(h)) != 0);
        if (hiddenHalf) { preparing = 1; prepOwner = kPrepareSpeedCam; }
    }
    noteField(h, kFieldSpeedCam, kOwnerSpeedCam, c.fkt, now, visible, preparing, kStageSent);
    if (h <= kMaxHandle) {
        fields_[h].preparingOwner = prepOwner;
        fields_[h].prepareId = f.testTag;
        fields_[h].prepareEpoch = f.groupEpoch;
        fields_[h].prepareAlertId = f.alertId;
        fields_[h].releaseConfirmed = 0;
        f.after[0] = fields_[h];
    }
}

void Core::revertProvisional(InFlight& f, bool overwrittenOnly) {
    for (int i = 0; i < 2; ++i) {
        const uint16_t h = f.beforeHandle[i];
        if (!f.touched[i] || !h || h > kMaxHandle) continue;
        if (overwrittenOnly && memcmp(&fields_[h], &f.after[i], sizeof(FieldState)) != 0) continue;
        fields_[h] = f.before[i];
    }
}

void Core::skipGroupCalls(uint8_t group, uint32_t now, uint32_t updateId, uint32_t releaseSerial) {
    if (!group) return;
    if (haveCurrent_ && !currentNative_ && current_.slot != kSlotBufferTest) {
        const bool scopeOk = !releaseSerial || (current_.isRelease && current_.releaseSerial == releaseSerial);
        if (scopeOk) {
            for (size_t i = current_.calls.size(); i > nextCall_;) {
                --i;
                const Call& c = current_.calls[i];
                if (!(c.group & group)) continue;
                if (!current_.isRelease && updateId && c.updateId != updateId) continue;
                if (c.handle() && c.handle() <= kMaxHandle && fields_[c.handle()].owner == kOwnerSpeedCam)
                    fields_[c.handle()].stage = kStageRefused;
                if (current_.isRelease) markReleaseCall(current_.releaseSerial, c.fkt, c.handle(), 0, now);
                current_.calls.erase(current_.calls.begin() + i);
            }
        }
    }
    for (size_t b = pending_.size(); b > 0; --b) {
        Batch& pb = pending_[b - 1];
        if (releaseSerial && (!pb.isRelease || pb.releaseSerial != releaseSerial)) continue;
        for (size_t i = pb.calls.size(); i > 0; --i) {
            const Call& c = pb.calls[i - 1];
            if (!(c.group & group)) continue;
            if (!pb.isRelease && updateId && c.updateId != updateId) continue;
            if (pb.isRelease) markReleaseCall(pb.releaseSerial, c.fkt, c.handle(), 0, now);
            pb.calls.erase(pb.calls.begin() + (i - 1));
        }
        if (pb.calls.empty()) pending_.erase(pending_.begin() + (b - 1));
    }
    if (haveCurrent_ && nextCall_ >= current_.calls.size()) finishIfDone(now);
}

unsigned Core::takeover(unsigned mask, uint32_t now) {
    if (!okLinkState() || (status_ != kReady && status_ != kNavActive)) return 0;
    mask &= 0x1Fu;
    unsigned granted = mask & ~backoffMask_;
    if (!granted) return 0;
    for (int i = 0; i < 5; ++i) {
        const unsigned bit = 1u << i;
        if (!(granted & bit)) continue;
        if (!(ownedMask_ & bit)) { ownedMask_ |= bit; ++groupEpoch_[i]; }
        shared_ &= ~bit;
        if (unknownMask_ & bit) { unknownMask_ &= ~bit; ++groupEpoch_[i]; }
        for (uint16_t h = 0x18; h <= 0x24; ++h) {
            if (elementBitForHandle(h) != bit) continue;
            if (fields_[h].preparingOwner == kPrepareForeign || fields_[h].preparingOwner == kPrepareUnknown) {
                fields_[h].preparingOwner = kPrepareNone;
                fields_[h].preparing = 0;
            }
        }
    }
    recomputeForeignPreparing();
    // A successful takeover lifts the soft indirect blocks for its groups.
    bool indirectCleared = false;
    for (size_t i = 0; i < indirectEvents_.size(); ++i) {
        IndirectEvent& ev = indirectEvents_[i];
        if (!ev.active || !(ev.group & granted)) continue;
        ev.active = false;
        deactivateCandidates(ev.id);
        indirectCleared = true;
    }
    if (indirectPersistentMask_ & granted) {
        indirectPersistentMask_ &= ~granted;
        indirectCleared = true;
    }
    if (indirectCleared) {
        recomputeIndirectMask();
        for (int i = 0; i < 5; ++i)
            if (granted & (1u << i) && !(ownedMask_ & (1u << i))) ++groupEpoch_[i];
    }
    if (granted & 0x1Fu) cancelGroupUpdates(granted & 0x1Fu, kGroupResultCancelled, now, true);
    refresh("SpeedCam priority takeover", now);
    printf("[6WB Fields] takeover mask=%X granted=%X owned=%X\n", mask, granted, ownedMask_);
    return granted;
}

bool Core::takeover(uint32_t now) {
    const unsigned granted = takeover(0x1Fu, now);
    return granted != 0 && status_ == kReady;
}

void Core::releaseOwnership(unsigned mask, uint32_t now) {
    mask &= 0x1Fu;
    if (!mask) return;
    // Release only groups actually owned by SpeedCam and only their own
    // content/timers. Route observation and frame ownership are decided elsewhere.
    const unsigned rel = ownedMask_ & mask;
    if (!rel) return;
    cancelGroupUpdates(rel, kGroupResultCancelled, now, true);
    ownedMask_ &= ~rel;
    overwrites_ &= ~rel;
    for (uint16_t h = 0; h <= kMaxHandle; ++h) {
        const unsigned g = elementBitForHandle(h) & 0x1Fu;
        if (!(g & rel)) continue;
        if (fields_[h].owner == kOwnerSpeedCam) {
            const bool confirmedHidden = fields_[h].visible == 1 && fields_[h].releaseConfirmed != 0;
            fields_[h].owner = kOwnerNone;
            fields_[h].stage = kStageReleased;
            fields_[h].preparing = 0;
            fields_[h].preparingOwner = kPrepareNone;
            fields_[h].releaseConfirmed = confirmedHidden ? 1 : 0;
        }
        fields_[h].conflict = 0;
    }
    resetTimers(rel, now);
    recomputeForeignPreparing();
    printf("[6WB Fields] release ownership mask=%X owned=%X\n", rel, ownedMask_);
    refresh("release ownership", now);
}

void Core::releaseOwnership() { releaseOwnership(0x1Fu, 0); }

unsigned Core::takeOverwrites() {
    const unsigned result = overwrites_;
    overwrites_ = 0;
    return result;
}

ForeignInfo HudTerminal::foreign() const {
    pthread_mutex_lock(&lock_);
    ForeignInfo f = core_.foreign();
    pthread_mutex_unlock(&lock_);
    return f;
}
unsigned HudTerminal::takeOverwrites() {
    pthread_mutex_lock(&lock_);
    unsigned result = core_.takeOverwrites();
    pthread_mutex_unlock(&lock_);
    return result;
}
FieldState HudTerminal::fieldState(uint16_t handle) const {
    pthread_mutex_lock(&lock_);
    FieldState state = core_.fieldState(handle);
    pthread_mutex_unlock(&lock_);
    return state;
}
bool HudTerminal::takeover() {
    pthread_mutex_lock(&lock_);
    bool ready = core_.takeover(nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
    return ready;
}
unsigned HudTerminal::takeover(unsigned mask) {
    pthread_mutex_lock(&lock_);
    unsigned granted = core_.takeover(mask, nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
    return granted;
}
void HudTerminal::releaseOwnership() {
    pthread_mutex_lock(&lock_);
    core_.releaseOwnership();
    pthread_mutex_unlock(&lock_);
}
void HudTerminal::releaseOwnership(unsigned mask) {
    pthread_mutex_lock(&lock_);
    core_.releaseOwnership(mask, nowMs());
    pthread_mutex_unlock(&lock_);
}
bool HudTerminal::owned() const {
    pthread_mutex_lock(&lock_);
    bool result = core_.owned();
    pthread_mutex_unlock(&lock_);
    return result;
}
TerminalSnapshot HudTerminal::snapshot(uint32_t now) const {
    pthread_mutex_lock(&lock_);
    TerminalSnapshot s = core_.snapshot(now);
    pthread_mutex_unlock(&lock_);
    return s;
}
void HudTerminal::setAlertId(uint32_t id, uint32_t now) {
    pthread_mutex_lock(&lock_);
    core_.setAlertId(id, now);
    pthread_mutex_unlock(&lock_);
}
void HudTerminal::resetBackoff(uint32_t now) {
    pthread_mutex_lock(&lock_);
    core_.resetBackoff(now);
    pthread_mutex_unlock(&lock_);
}
void HudTerminal::releaseGroups(unsigned mask, uint32_t now) {
    pthread_mutex_lock(&lock_);
    core_.releaseOwnership(mask, now);
    pthread_mutex_unlock(&lock_);
}

unsigned Core::borrow(unsigned wanted, uint32_t now) {
    if (!okLinkState() || status_ == kFailed || status_ == kOffline) {
        const unsigned old = shared_;
        shared_ = 0;
        if (old) { bumpGroupEpoch(old); refresh("shared rights dropped", now); }
        return 0;
    }
    const unsigned block = (indirectBlocked_ | unknownMask_ | foreignPreparingMask_ | backoffMask_ |
                            ambiguousOverflowMask_) & 0x1Fu;
    const unsigned free = evidenceRights() & ~block & ~ownedMask_;
    const unsigned next = wanted & free & 0x1Fu;
    if (next != shared_) {
        const unsigned removed = shared_ & ~next;
        shared_ = next;
        if (removed) bumpGroupEpoch(removed);
        printf("[6WB Fields] borrow wanted=%X free=%X shared=%X\n", wanted, free, next);
        refresh("SpeedCam shared fields", now);
    }
    return shared_;
}
unsigned HudTerminal::borrow(unsigned wanted) {
    pthread_mutex_lock(&lock_);
    unsigned result = core_.borrow(wanted, nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
    return result;
}
void HudTerminal::borrowAt(unsigned wanted, uint32_t now) {
    pthread_mutex_lock(&lock_);
    core_.borrow(wanted, now);
    wake();
    pthread_mutex_unlock(&lock_);
}

TerminalSnapshot Core::snapshot(uint32_t now) const {
    TerminalSnapshot s;
    s.status = status_;
    s.linkUp = linkUp_;
    s.failed = failed_;
    s.navActive = navActive_;
    s.connectionEpoch = connectionEpoch_;
    s.alertId = alertId_;
    for (int i = 0; i < 5; ++i) s.groupEpoch[i] = groupEpoch_[i];
    const bool live = okLinkState() && status_ != kFailed && status_ != kOffline;
    s.ownedMask = live ? (ownedMask_ & 0x1Fu) : 0;
    s.sharedMask = live ? (ordinaryRights() & 0x1Fu & ~s.ownedMask) : 0;
    s.unknownMask = unknownMask_ & 0x1Fu;
    s.indirectBlockedMask = indirectBlocked_ & 0x1Fu;
    s.foreignPreparingMask = foreignPreparingMask_ & 0x1Fu;
    s.overflowMask = ambiguousOverflowMask_ & 0x1Fu;
    unsigned backoff = backoffMask_ & 0x1Fu;
    for (int i = 0; i < 5; ++i) {
        if (!(backoff & (1u << i))) continue;
        if (backoffUntilMs_[i] && (int32_t)(now - backoffUntilMs_[i]) >= 0) backoff &= ~(1u << i);
    }
    s.backoffMask = backoff;
    s.blockedMask = (s.unknownMask | s.indirectBlockedMask | s.foreignPreparingMask | backoff | s.overflowMask) & 0x1Fu;
    for (int i = 0; i < 5; ++i) {
        const unsigned bit = 1u << i;
        unsigned r = 0;
        if (s.unknownMask & bit) r |= 1u;
        if (s.indirectBlockedMask & bit) r |= 2u;
        if (s.foreignPreparingMask & bit) r |= 4u;
        if (s.backoffMask & bit) r |= 8u;
        if (s.overflowMask & bit) r |= 16u;
        s.blockReasons[i] = r;
    }
    unsigned pending = 0, confirmed = 0;
    for (size_t i = 0; i < inFlight_.size(); ++i) pending |= inFlight_[i].group & 0x1Fu;
    if (haveCurrent_) for (size_t i = nextCall_; i < current_.calls.size(); ++i) pending |= current_.calls[i].group & 0x1Fu;
    for (size_t b = 0; b < pending_.size(); ++b)
        for (size_t i = 0; i < pending_[b].calls.size(); ++i) pending |= pending_[b].calls[i].group & 0x1Fu;
    s.pendingMask = pending;
    for (uint16_t h = 0x18; h <= 0x24; ++h) {
        const unsigned g = elementBitForHandle(h) & 0x1Fu;
        if (!g || !(fields_[h].owner == kOwnerSpeedCam)) continue;
        if (fields_[h].visible == 2 || (fields_[h].stage == kStageAck && fields_[h].visible != 0)) confirmed |= g;
    }
    s.confirmedMask = confirmed & 0x1Fu;
    s.frame = (0x17 <= kMaxHandle) ? fields_[0x17] : FieldState();
    s.events = groupEvents_;
    return s;
}

Core::ReleaseRec* Core::findRelease(uint32_t serial) {
    for (size_t i = 0; i < releases_.size(); ++i)
        if (releases_[i].serial == serial) return &releases_[i];
    return NULL;
}
const Core::ReleaseRec* Core::findRelease(uint32_t serial) const {
    for (size_t i = 0; i < releases_.size(); ++i)
        if (releases_[i].serial == serial) return &releases_[i];
    return NULL;
}

void Core::finishRelease(ReleaseRec& r, uint32_t now, bool timeout) {
    if (r.finished) return;
    if (timeout) {
        r.finished = true;
        r.result = kClearTimeout;
        ++stats_.releaseTimeout;
        printf("[6WB Fields] clear serial=%u gen=%u result=Timeout ambiguous=%u\n",
               r.serial, r.generation, r.ambiguous);
        return;
    }
    bool pending = false, anyAmb = false, anyRef = false, anyAck = false;
    for (size_t i = 0; i < r.calls.size(); ++i) {
        const ReleaseCall& c = r.calls[i];
        if (c.ambiguous) anyAmb = true;
        else if (c.refused) anyRef = true;
        else if (c.acked) anyAck = true;
        else pending = true;
    }
    if (pending) return;
    r.finished = true;
    if (anyAmb) { r.result = kClearAmbiguous; ++stats_.releaseAmbiguous; }
    else if (anyRef) { r.result = kClearRefused; ++stats_.releaseRefused; }
    else if (anyAck) { r.result = kClearAck; ++stats_.releaseAck; }
    else { r.result = kClearQueueEmpty; }
    if (r.result == kClearAck) markReleasedHidden(r.mask);
    printf("[6WB Fields] clear serial=%u gen=%u result=%s ambiguous=%u elapsed=%u\n",
           r.serial, r.generation, clearResultName((ClearResult)r.result), r.ambiguous, now - r.startMs);
}

void Core::markReleasedHidden(unsigned groupMask) {
    static const uint16_t pairs[5][2] = {
        {0x18,0x19}, {0x1a,0x1a}, {0x1b,0x1c}, {0x1f,0x20}, {0x23,0x24}
    };
    for (unsigned i = 0; i < 5; ++i) {
        const unsigned bit = 1u << i;
        if (!(groupMask & bit)) continue;
        for (unsigned k = 0; k < 2; ++k) {
            const uint16_t h = pairs[i][k];
            if (k == 1 && h == pairs[i][0]) break;
            if (h > kMaxHandle) continue;
            FieldState& f = fields_[h];
            if (f.owner != kOwnerNone && f.owner != kOwnerSpeedCam) continue;
            f.visible = 1;
            f.releaseConfirmed = 1;
            f.preparing = 0;
            f.preparingOwner = kPrepareNone;
            f.conflict = 0;
        }
    }
}

void Core::markReleaseCall(uint32_t serial, uint16_t fkt, uint16_t handle, uint8_t outcome, uint32_t now) {
    if (!serial) return;
    ReleaseRec* r = findRelease(serial);
    if (!r || r->finished) return;
    for (size_t i = 0; i < r->calls.size(); ++i) {
        ReleaseCall& c = r->calls[i];
        if (c.fkt != fkt || c.handle != handle) continue;
        if (outcome == 1) { c.sent = true; c.acked = true; }
        else if (outcome == 0) { c.refused = true; }
        else if (outcome == 2) { c.ambiguous = true; ++r->ambiguous; }
        break;
    }
    finishRelease(*r, now, false);
}

uint32_t Core::submitRelease(unsigned mask, const Batch& b, uint32_t now) {
    if (mask & 0x1Fu) cancelGroupUpdates(mask & 0x1Fu, kGroupResultCancelled, now, true);
    ReleaseRec r;
    r.serial = ++releaseSerial_;
    r.generation = connectionEpoch_;
    r.mask = mask & 0x1Fu;
    r.result = kClearNone;
    r.finished = false;
    r.startMs = 0;
    const bool live = okLinkState() && status_ != kOffline && status_ != kFailed;
    if (!live) {
        r.result = kClearLinkLost;
        r.finished = true;
        ++stats_.releaseLinkLost;
        releases_.push_back(r);
        return r.serial;
    }
    Batch out;
    out.label = b.label.empty() ? "SpeedCam clear" : b.label;
    out.full = false;
    out.slot = kSlotRelease;
    out.isRelease = true;
    out.releaseSerial = r.serial;
    for (size_t i = 0; i < b.calls.size(); ++i) {
        const Call& src = b.calls[i];
        const uint16_t h = src.handle();
        const uint16_t h2 = src.handle2();
        unsigned group = elementBitForHandle(h);
        if (src.fkt == kSwitchVisibility) group |= elementBitForHandle(h2);
        if (!(group & r.mask & 0x1Fu)) continue;
        bool own = h != 0;
        if (!h || h > kMaxHandle) {
            own = false;
        } else {
            const unsigned g = elementBitForHandle(h) & 0x1Fu;
            const FieldState& f = fields_[h];
            const bool releasedCleanup = f.owner == kOwnerNone && f.stage == kStageReleased &&
                ((src.fkt == kSetVisibility && src.payload.size() >= 3 && src.payload[2] == 0) ||
                 (src.fkt == kTextareaSetText && src.payload.size() == 5 &&
                  src.payload[2] == 0 && src.payload[3] == 0 && src.payload[4] == 0));
            if (g & (indirectBlocked_ | foreignPreparingMask_ | unknownMask_)) own = false;
            else if (f.owner != kOwnerSpeedCam && !releasedCleanup) own = false;
            else if (ambiguousKeyMatches(src.fkt, h, responsePayload(src.fkt, src.payload))) own = false;
        }
        if (own && src.fkt == kSwitchVisibility && h2) {
            if (h2 > kMaxHandle) own = false;
            else {
                const unsigned g2 = elementBitForHandle(h2) & 0x1Fu;
                if (g2 & (indirectBlocked_ | foreignPreparingMask_ | unknownMask_)) own = false;
                else if (fields_[h2].owner != kOwnerSpeedCam) own = false;
                else if (ambiguousKeyMatches(src.fkt, h2, responsePayload(src.fkt, src.payload))) own = false;
            }
        }
        if (!own) continue;
        Call cc = src;
        cc.group = (uint8_t)group;
        int gi = fieldGroupIndex(group);
        if (group & 32u) gi = 5;
        cc.groupEpoch = gi >= 0 && gi < 6 ? groupEpoch_[gi] : 0;
        cc.alertId = alertId_;
        HandleSet allowed = cfg_.handles;
        if (!callOk(cc, allowed)) {
            r.result = kClearRefused;
            r.finished = true;
            ++stats_.releaseRefused;
            releases_.push_back(r);
            return r.serial;
        }
        out.calls.push_back(cc);
        ReleaseCall rc;
        rc.fkt = cc.fkt; rc.handle = cc.handle(); rc.handle2 = cc.handle2();
        rc.group = (uint8_t)group;
        rc.payload = responsePayload(cc.fkt, cc.payload);
        r.calls.push_back(rc);
    }
    if (out.calls.empty()) {
        r.result = kClearQueueEmpty;
        r.finished = true;
        releases_.push_back(r);
        return r.serial;
    }
    if (out.calls.size() > cfg_.maxBatch) {
        r.result = kClearRefused;
        r.finished = true;
        ++stats_.releaseRefused;
        releases_.push_back(r);
        return r.serial;
    }
    releases_.push_back(r);
    ++stats_.batches;
    if (!haveCurrent_) {
        current_ = out;
        haveCurrent_ = true;
        nextCall_ = 0;
        batchStartMs_ = now;
        haveCurrentRelease_ = true;
        currentReleaseSerial_ = r.serial;
        if (ReleaseRec* rr = findRelease(r.serial)) rr->startMs = now;
    } else {
        pending_.push_back(out);
    }
    while (releases_.size() > 32) {
        size_t old = 0;
        while (old < releases_.size() &&
               (!releases_[old].finished || releases_[old].serial == currentReleaseSerial_)) ++old;
        if (old >= releases_.size()) break;
        releases_.erase(releases_.begin() + old);
    }
    return r.serial;
}

bool Core::releaseResult(uint32_t serial, uint8_t& result, uint32_t& ambiguous) const {
    const ReleaseRec* r = findRelease(serial);
    if (!r) { result = kClearRefused; ambiguous = 0; return true; }
    result = r->result;
    ambiguous = r->ambiguous;
    return r->finished;
}

void Core::cancelReleases(uint32_t now) {
    bool any = false;
    for (size_t ri = 0; ri < releases_.size(); ++ri) {
        ReleaseRec& r = releases_[ri];
        if (r.finished) continue;
        any = true;
        r.finished = true;
        r.result = kClearCancelled;
        ++stats_.releaseCancelled;
        for (size_t i = 0; i < r.calls.size(); ++i) {
            ReleaseCall& c = r.calls[i];
            if (c.acked || c.refused || c.ambiguous) continue;
            if (c.sent) addAmbiguousKey(c.fkt, c.handle, c.handle2, c.group, c.payload, false, now);
        }
        // Remove this release batch and its in-flight calls.
        if (haveCurrent_ && current_.isRelease && current_.releaseSerial == r.serial) {
            for (size_t i = inFlight_.size(); i > 0; --i) {
                if (inFlight_[i - 1].releaseSerial == r.serial) {
                    InFlight f = inFlight_[i - 1];
                    recent_.removeCall(f.fkt, f.raw);
                    revertProvisional(f, true);
                    inFlight_.erase(inFlight_.begin() + (i - 1));
                }
            }
            current_ = Batch();
            haveCurrent_ = false;
            haveCurrentRelease_ = false;
            currentReleaseSerial_ = 0;
            nextCall_ = 0;
        } else {
            for (size_t i = inFlight_.size(); i > 0; --i) {
                if (inFlight_[i - 1].releaseSerial == r.serial) {
                    InFlight f = inFlight_[i - 1];
                    recent_.removeCall(f.fkt, f.raw);
                    revertProvisional(f, true);
                    inFlight_.erase(inFlight_.begin() + (i - 1));
                }
            }
        }
        for (size_t pi = pending_.size(); pi > 0; --pi) {
            if (pending_[pi - 1].isRelease && pending_[pi - 1].releaseSerial == r.serial)
                pending_.erase(pending_.begin() + (pi - 1));
        }
        printf("[6WB Fields] clear serial=%u gen=%u result=Cancelled ambiguous=%u\n",
               r.serial, r.generation, r.ambiguous);
    }
    if (!haveCurrent_ && !pending_.empty()) {
        current_ = pending_.front();
        pending_.erase(pending_.begin());
        haveCurrent_ = true;
        nextCall_ = 0;
        batchStartMs_ = 0;
        haveCurrentRelease_ = current_.isRelease;
        currentReleaseSerial_ = current_.isRelease ? current_.releaseSerial : 0;
        if (current_.isRelease) {
            if (ReleaseRec* rr = findRelease(current_.releaseSerial)) rr->startMs = now;
        }
    }
    if (any) refresh("releases cancelled", now);
}

bool Core::sendAllowed(const most::Msg& actual, uint32_t now) {
    if (measureUnsent_ && actual.fkt == kGetSize && actual.hdrTag == measureTag_ && actual.inst == cfg_.instance) {
        const MeasureFormSpec spec = measureFormAt(cfg_.instance, cfg_.measureHandle, measureForm_);
        const std::vector<uint8_t> expected = getSize(cfg_.measureHandle, spec.marked);
        const std::vector<uint8_t> actualData(actual.data.begin(), actual.data.end());
        const bool ok = status_ == kReady && actual.fblock == kFBlock && actual.dst == host_ &&
                        actual.txType == spec.txType && actualData == expected;
        if (ok) {
            measureUnsent_ = false;
            measureSentMs_ = now;
            note("tx inst=%u handle=0x%02X form=%s tx=%u attempt=%d/%d",
                 (unsigned)cfg_.instance, cfg_.measureHandle, spec.name, (unsigned)spec.txType,
                 measureForm_ + 1, cfg_.measureForms ? 4 : 1);
            return true;
        }
        // The guard is the last point before the wire. If the terminal left
        // ready, retry this same form when it is ready again; otherwise the
        // form cannot go out and the next one is tried.
        measureUnsent_ = false;
        measureInFlight_ = false;
        measureLate_ = false;
        if (status_ != kReady) {
            measureDue_ = true;
        } else {
            note("not-sent inst=%u handle=0x%02X form=%s tx=%u",
                 (unsigned)cfg_.instance, cfg_.measureHandle, spec.name, (unsigned)spec.txType);
            nextMeasureForm(now, false, "guard");
        }
        return false;
    }
    size_t idx = inFlight_.size();
    for (size_t i = 0; i < inFlight_.size(); ++i)
        if (inFlight_[i].testTag == actual.hdrTag && inFlight_[i].fkt == actual.fkt) { idx = i; break; }
    if (idx == inFlight_.size()) {
        // A status change between next() and the guard may have moved this
        // not-yet-sent call to dropped_. It is an access refusal, not a timeout.
        for (size_t i = 0; i < dropped_.size(); ++i) {
            if (dropped_[i].testTag != actual.hdrTag || dropped_[i].fkt != actual.fkt) continue;
            InFlight f = dropped_[i];
            dropped_.erase(dropped_.begin() + i);
            recent_.removeCall(f.fkt, f.raw);
            revertProvisional(f, true);
            ++stats_.accessRefused;
            ++stats_.skipped;
            printf("[6WB Fields] guard refused dropped hdr=%u handle=0x%02X fkt=%03X\n",
                   (unsigned)f.testTag, f.handle, f.fkt);
            if (f.group) skipGroupCalls(f.group, now, f.updateId, f.releaseSerial);
            finishIfDone(now);
            return false;
        }
        return false;
    }
    InFlight& f = inFlight_[idx];
    Call c(f.fkt, f.raw, false, f.allowTimeout);
    c.group = f.group;
    c.groupEpoch = f.groupEpoch;
    c.alertId = f.alertId;
    c.updateId = f.updateId;
    bool ok = actual.fblock == kFBlock && actual.inst == cfg_.instance && actual.fkt == f.fkt;
    if (ok && actual.dst != host_) ok = false;
    if (ok && actual.src != 0 && actual.src != self_) ok = false;
    if (ok) {
        const std::vector<uint8_t> data(actual.data.begin(), actual.data.end());
        if (data != f.raw) ok = false;
    }
    if (ok && f.alertId != alertId_) ok = false;
    int gi = fieldGroupIndex(f.group);
    if (f.group & 32u) gi = 5;
    if (ok && gi >= 0 && gi < 6 && f.groupEpoch != groupEpoch_[gi]) ok = false;
    if (ok && f.updateId && !updateIsCurrent(f)) ok = false;
    if (ok && f.group) ok = callAllowed(c);
    if (ok && f.releaseSerial) {
        const ReleaseRec* rr = findRelease(f.releaseSerial);
        if (!rr || rr->finished) ok = false;
    }
    if (ok && !f.group && status_ != kReady && !(haveCurrent_ && current_.isRelease)) ok = false;
    if (ok && (f.group & 32u)) {
        if (fields_[0x17].owner == kOwnerFactoryNav && fields_[0x17].visible == 2) ok = false;
    }
    if (!ok) {
        sendRefused(actual, now);
        return false;
    }
    inFlight_[idx].sentMs = now;
    inFlight_[idx].sent = true;
    recent_.removeCall(f.fkt, f.raw);
    inFlight_[idx].recentId = recent_.addCall(f.fkt, f.raw, now);
    if (f.releaseSerial) {
        ReleaseRec* rr = findRelease(f.releaseSerial);
        if (rr) {
            if (!rr->startMs) rr->startMs = now;
            for (size_t i = 0; i < rr->calls.size(); ++i) {
                if (rr->calls[i].fkt == f.fkt && rr->calls[i].handle == f.handle) {
                    rr->calls[i].sent = true;
                    break;
                }
            }
        }
    }
    return true;
}

void Core::sendRefused(const most::Msg& actual, uint32_t now) {
    size_t idx = inFlight_.size();
    for (size_t i = 0; i < inFlight_.size(); ++i)
        if (inFlight_[i].testTag == actual.hdrTag && inFlight_[i].fkt == actual.fkt) { idx = i; break; }
    if (idx == inFlight_.size()) return;
    InFlight f = inFlight_[idx];
    inFlight_.erase(inFlight_.begin() + idx);
    recent_.removeCall(f.fkt, f.raw);
    revertProvisional(f, true);
    for (int k = 0; k < 2; ++k) {
        const uint16_t h = f.beforeHandle[k];
        if (h && h <= kMaxHandle && fields_[h].owner == kOwnerSpeedCam) fields_[h].stage = kStageRefused;
    }
    if (f.handle && f.handle <= kMaxHandle && fields_[f.handle].owner == kOwnerSpeedCam)
        fields_[f.handle].stage = kStageRefused;
    if (f.releaseSerial) markReleaseCall(f.releaseSerial, f.fkt, f.handle, 0, now);
    else if (f.updateId) failUpdateCall(f, kGroupResultRefused, now);
    ++stats_.accessRefused;
    ++stats_.skipped;
    printf("[6WB Fields] guard refused hdr=%u handle=0x%02X fkt=%03X group=0x%02X\n",
           (unsigned)f.testTag, f.handle, f.fkt, (unsigned)f.group);
    if (f.group) skipGroupCalls(f.group, now, f.updateId, f.releaseSerial);
    finishIfDone(now);
}

uint32_t HudTerminal::submitRelease(unsigned mask, const Batch& b, uint32_t now) {
    pthread_mutex_lock(&lock_);
    uint32_t serial = core_.submitRelease(mask, b, now);
    wake();
    pthread_mutex_unlock(&lock_);
    return serial;
}
bool HudTerminal::releaseResult(uint32_t serial, uint8_t& result, uint32_t& ambiguous) const {
    pthread_mutex_lock(&lock_);
    bool done = core_.releaseResult(serial, result, ambiguous);
    pthread_mutex_unlock(&lock_);
    return done;
}
void HudTerminal::cancelReleases(uint32_t now) {
    pthread_mutex_lock(&lock_);
    core_.cancelReleases(now);
    wake();
    pthread_mutex_unlock(&lock_);
}
unsigned HudTerminal::takeoverMask(unsigned mask, uint32_t now) {
    pthread_mutex_lock(&lock_);
    unsigned granted = core_.takeover(mask, now);
    wake();
    pthread_mutex_unlock(&lock_);
    return granted;
}
void Core::queueReleaseBatch(const Batch& b, const std::vector<ReleaseCall>&, uint32_t) {
    if (!b.isRelease) return;
    if (!haveCurrent_) {
        current_ = b; haveCurrent_ = true; nextCall_ = 0; batchStartMs_ = 0;
        haveCurrentRelease_ = true; currentReleaseSerial_ = b.releaseSerial;
    } else pending_.push_back(b);
}

// The guidance moved between the HUD and the cluster, whose picture buffers differ: ask ImageGetSize again, ahead of
// the next drawing. The last size stands until the answer (a driver refits only on a change).
// Only the cluster's own message counts (an answer from the navigation would be on the same function), and only a
// place other than the last one: with the factory navigation coded in but not licensed, the function arrived many times
// a second from the start on (F30, #264), and asking on each one sent ImageGetSize at bus speed. The first one after a
// start asks once.
void Core::guidanceMoved(const most::View& m) {
    if (!cfg_.measureHandle || !host_ || m.src != host_) return;
    if (haveMovedTo_ && m.len == movedTo_.size() && (m.len == 0 || memcmp(m.data, &movedTo_[0], m.len) == 0)) return;
    // A guidance move changes geometry, not the connection or field ownership.
    compactSize_ = proofPending_ = ownFrameOn_ = false;
    ++nativeGeneration_;
    movedTo_.assign(m.data, m.data + m.len);
    haveMovedTo_ = true;
    beginMeasure();
    ++stats_.remeasures;
    if (cfg_.traceProjection)
        printf("[HudTerm] 82/%02X guidance moved (52/00 CFF), size query scheduled\n", cfg_.instance);
}

// A navigation we yield to holds the HUD until its frame goes off and it is quiet (tick): a parked route is quiet too,
// and is not to be drawn over. But a navigation that went without its frame-off would hold it for good: CarPlay
// Advanced on the same picture buffers, when the CarPlay session ended mid-route (F30, #264), left its last picture on
// show and our Android Auto guidance never drew until the daemon restarted. So a new guidance of ours, which has drawn
// nothing yet (the driver's call, Port::claim), takes the HUD over from a navigation quiet for navQuietMs, route on
// screen or not. One still drawing keeps it, and drawing again takes it back.
bool Core::claim(uint32_t now) {
    if (navActive_ && left(lastNavMs_, cfg_.navQuietMs, now) == 0) {
        // End observation only; per-address ownership/evidence stays intact.
        navActive_ = false;
        routeOn_ = false;
        frameOff_ = false;
        refresh("factory navigation quiet with its route on screen: our new guidance takes the HUD", now);
    }
    return status_ == kReady;
}

void Core::tick(uint32_t now) {
    // No answer to this ImageGetSize form in time. Try the next form (6WB
    // may only answer one), and after the last one keep listening for a late
    // answer (a cold cluster answers after an iDrive restart, #264); the
    // defaults stand meanwhile. Never a failure.
    if (measureInFlight_ && !measureLate_ && left(measureSentMs_, cfg_.copyMs, now) == 0) {
        measureLate_ = true;
        const MeasureFormSpec spec = measureFormAt(cfg_.instance, cfg_.measureHandle, measureForm_);
        printf("[HudTerm] no answer to ImageGetSize (form %s tx %u) in %u ms: next form, still listening\n",
               spec.name, (unsigned)spec.txType, (unsigned)cfg_.copyMs);
        note("timeout inst=%u handle=0x%02X form=%s tx=%u waited=%ums",
             (unsigned)cfg_.instance, cfg_.measureHandle, spec.name, (unsigned)spec.txType, (unsigned)cfg_.copyMs);
        nextMeasureForm(now, false, "timeout");
    }
    // Group backoff and confirmation timers (ModePriority).
    for (int i = 0; i < 5; ++i) {
        const unsigned bit = 1u << i;
        if (backoffMask_ & bit) {
            if (backoffPaused_[i]) {
                if (stabilityUntilMs_[i] && (int32_t)(now - stabilityUntilMs_[i]) >= 0) {
                    backoffPaused_[i] = false;
                    stabilityUntilMs_[i] = 0;
                    backoffUntilMs_[i] = 0;
                    backoffMask_ &= ~bit;
                    printf("[6WB Fields] backoff stable group=%u trial allowed\n", i);
                }
            } else if (backoffUntilMs_[i] && (int32_t)(now - backoffUntilMs_[i]) >= 0) {
                backoffUntilMs_[i] = 0;
                backoffMask_ &= ~bit;
            }
        }
        if (confirmTracking_[i]) {
            if (!(ownedMask_ & bit) || (backoffMask_ & bit)) {
                confirmTracking_[i] = false;
                confirmStartMs_[i] = 0;
            } else if ((int32_t)(now - confirmStartMs_[i]) >= 5000) {
                conflictCount_[i] = 0;
                backoffPaused_[i] = false;
                backoffUntilMs_[i] = 0;
                stabilityUntilMs_[i] = 0;
                confirmTracking_[i] = false;
                confirmStartMs_[i] = 0;
                printf("[6WB Fields] conflict counter reset group=%u after 5000 ms\n", i);
            }
        }
    }
    // Release batches have their own 700 ms local timeout and never fail the terminal.
    for (size_t ri = 0; ri < releases_.size(); ++ri) {
        ReleaseRec& rel = releases_[ri];
        if (rel.finished || !rel.startMs || (int32_t)(now - rel.startMs) < 700) continue;
        for (size_t i = 0; i < rel.calls.size(); ++i) {
            ReleaseCall& c = rel.calls[i];
            if (c.acked || c.refused || c.ambiguous) continue;
            if (c.sent) addAmbiguousKey(c.fkt, c.handle, c.handle2, c.group, c.payload, false, now);
        }
        finishRelease(rel, now, true);
        for (size_t i = inFlight_.size(); i > 0; --i) {
            if (inFlight_[i - 1].releaseSerial == rel.serial) {
                InFlight f = inFlight_[i - 1];
                recent_.removeCall(f.fkt, f.raw);
                revertProvisional(f, true);
                if (f.handle && f.handle <= kMaxHandle && fields_[f.handle].owner == kOwnerSpeedCam)
                    fields_[f.handle].stage = kStageRefused;
                inFlight_.erase(inFlight_.begin() + (i - 1));
            }
        }
        if (haveCurrent_ && current_.isRelease && current_.releaseSerial == rel.serial) {
            current_ = Batch();
            haveCurrent_ = false;
            haveCurrentRelease_ = false;
            currentReleaseSerial_ = 0;
            nextCall_ = 0;
        }
        for (size_t pi = pending_.size(); pi > 0; --pi) {
            if (pending_[pi - 1].isRelease && pending_[pi - 1].releaseSerial == rel.serial)
                pending_.erase(pending_.begin() + (pi - 1));
        }
    }
    while (status_ == kReady && !inFlight_.empty() && left(inFlight_[0].sentMs, replyLimit(inFlight_[0]), now) == 0) {
        InFlight f = inFlight_.front();
        ++stats_.timeouts;
        char why[96];
        snprintf(why, sizeof(why), "no answer to %03X %s handle %u in %u ms", f.fkt, fktName(f.fkt), f.handle, replyLimit(f));
        if (f.group && f.sent) addAmbiguousKey(f.fkt, f.handle, f.handle2, f.group, f.payload, false, now);
        if (f.releaseSerial) markReleaseCall(f.releaseSerial, f.fkt, f.handle, 2, now);
        else if (f.updateId) failUpdateCall(f, kGroupResultTimeout, now);
        if (!f.allowTimeout && !f.releaseSerial) {
            fail(why, now);
            break;
        }
        const bool overlay = f.fkt == kAddBitmap && cfg_.handles.hasOverlayBitmap(f.handle);
        if (overlay) printf("[HudTerm] camera bitmap handle=0x%02X timeout, keeping vector sign\n", f.handle);
        if (!overlay && current_.slot == kSlotThen) nextCall_ = current_.calls.size();
        if (current_.slot == kSlotBufferTest) {
            ++testErrors_;
            printf("[6WB Test] timeout seq=%u handle=0x%02X fkt=%03X elapsed=%ums\n", f.testTag,f.handle,f.fkt,now-f.sentMs);
            if (!overlay && current_.label == "6wb buffer test") nextCall_ = current_.calls.size();
        } else if (cfg_.handles.hasBitmap(f.handle)) {
            ++bitmapFailures_;
            printf("[6WB Row] timeout seq=%u handle=0x%02X fkt=%03X elapsed=%ums\n",
                   f.testTag,f.handle,f.fkt,now-f.sentMs);
        }
        printf("[HudTerm] %s, skipped optional call\n", why);
        inFlight_.erase(inFlight_.begin());
        if (f.releaseSerial) {
            if (f.handle && f.handle <= kMaxHandle && fields_[f.handle].owner == kOwnerSpeedCam)
                fields_[f.handle].stage = kStageRefused;
            finishIfDone(now);
            continue;
        }
        f.sentMs = now;
        expireDropped(now);
        dropped_.push_back(f);
        finishIfDone(now);
    }
    if (navActive_ && !routeOn_ && left(lastNavMs_, cfg_.navQuietMs, now) == 0) {
        // Route observation finished. Keep field owners, explicit hidden
        // permissions, indirect blocks and unknown marks: the timer must not
        // turn a foreign field into ours.
        navActive_ = false;
        routeOn_ = false;
        frameOff_ = false;
        refresh("factory navigation finished: no route on screen, then quiet", now);
    }
}

uint32_t Core::replyLimit(const InFlight& call) const {
    return call.allowTimeout && (current_.slot == kSlotThen || current_.slot == kSlotBufferTest || cfg_.handles.hasBitmap(call.handle)) && cfg_.replyMs > 2000 ? 2000 : cfg_.replyMs;
}

uint32_t Core::msUntilDeadline(uint32_t now) const {
    uint32_t d = 0xFFFFFFFFu;
    if (status_ == kReady && !inFlight_.empty()) {
        uint32_t t = left(inFlight_[0].sentMs, replyLimit(inFlight_[0]), now);
        if (t < d) d = t;
    }
    if (cfg_.measureHandle && measureInFlight_ && !measureLate_) {
        uint32_t t = left(measureSentMs_, cfg_.copyMs, now);
        if (t < d) d = t;
    }
    if (navActive_ && !routeOn_) {
        uint32_t t = left(lastNavMs_, cfg_.navQuietMs, now);
        if (t < d) d = t;
    }
    return d;
}

bool Core::takeStatusChange(Status& s) {
    if (!changed_) return false;
    changed_ = false;
    s = status_;
    return true;
}

// ---- HudTerminal ---------------------------------------------------------------------------------------------------

HudTerminal::HudTerminal(const Config& cfg)
    : instance_(cfg.instance), core_(cfg), client_(NULL), send_(NULL), sendUser_(NULL), statusCb_(NULL), statusUser_(NULL), running_(false),
      stop_(false), clientIdentity_(0), clientIdentitySeen_(false) {
    memset(&lastHealth_, 0, sizeof(lastHealth_));
    pthread_mutex_init(&lock_, NULL);
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(&cond_, &a);
    pthread_condattr_destroy(&a);
}

HudTerminal::~HudTerminal() {
    stop();
    pthread_cond_destroy(&cond_);
    pthread_mutex_destroy(&lock_);
}

bool HudTerminal::attach(most::Client& c, bool sending) {
    client_ = &c;
    if (!send_) {
        send_ = &HudTerminal::clientSend;
        sendUser_ = this;
    }
    if (sending && !c.allowSend(kFBlock, instance_)) return false;
    return c.addRoute(kFBlock, instance_, most::kAny, most::kAny, &HudTerminal::msgTramp, this) &&
           (instance_ != kInst || c.addRoute(kGuidanceFBlock, kGuidanceInst, kGuidanceMovedFkt, most::kAny, &HudTerminal::movedTramp, this)) &&
           c.addLinkListener(&HudTerminal::linkTramp, this) && c.addRegistryListener(&HudTerminal::regTramp, this);
}

bool HudTerminal::reconfigure(const Config& cfg) {
    if (cfg.instance != instance_) return false;
    uint16_t self = 0, host = 0;
    pthread_mutex_lock(&lock_);
    if (client_ && client_->state() == most::kUp) self = client_->selfAddress();
    host = terminalHost(lastReg_, instance_);
    core_ = Core(cfg);
    core_.setLink(self != 0, self, nowMs());
    core_.setHost(host, nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
    return true;
}

void HudTerminal::setSender(SendFn fn, void* user) {
    send_ = fn;
    sendUser_ = user;
}

void HudTerminal::setStatusListener(StatusCb cb, void* user) {
    statusCb_ = cb;
    statusUser_ = user;
}

bool HudTerminal::start() {
    if (running_) return false;
    stop_ = false;
    if (pthread_create(&thread_, NULL, &HudTerminal::threadMain, this) != 0) {
        printf("[HudTerm] could not start the send thread\n");
        return false;
    }
    running_ = true;
    return true;
}

void HudTerminal::stop() {
    if (!running_) return;
    // Put the native speed bars back before the thread goes, so a stopped daemon does not leave the compact F30 HUD
    // without its own strips (#346 review). Best effort: it goes out through the normal queue while the thread still
    // runs, and it is given a short window -- the terminal is never failed over it.
    pthread_mutex_lock(&lock_);
    core_.requestNativeRestore(nowMs());
    pthread_mutex_unlock(&lock_);
    wake();
    for (int i = 0; i < 20; ++i) {
        pthread_mutex_lock(&lock_);
        bool waiting = core_.nativeRestorePending() && core_.busy();
        pthread_mutex_unlock(&lock_);
        if (!waiting) break;
        struct timespec d = { 0, 10 * 1000000 };
        nanosleep(&d, NULL);
    }
    pthread_mutex_lock(&lock_);
    stop_ = true;
    pthread_cond_signal(&cond_);
    pthread_mutex_unlock(&lock_);
    pthread_join(thread_, NULL);
    running_ = false;
}

void HudTerminal::wake() { pthread_cond_signal(&cond_); }

SubmitResult HudTerminal::submit(const Batch& b) {
    pthread_mutex_lock(&lock_);
    SubmitResult r = core_.submit(b, nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
    return r;
}

void HudTerminal::reset() {
    pthread_mutex_lock(&lock_);
    core_.reset(nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
}

uint16_t HudTerminal::listHost() const {
    pthread_mutex_lock(&lock_);
    uint16_t host = core_.status()==kReady ? core_.host() : 0;
    pthread_mutex_unlock(&lock_);
    return host;
}

Status HudTerminal::status() const {
    pthread_mutex_lock(&lock_);
    Status s = core_.status();
    pthread_mutex_unlock(&lock_);
    return s;
}

uint32_t HudTerminal::epoch() const {
    pthread_mutex_lock(&lock_);
    uint32_t e = core_.epoch();
    pthread_mutex_unlock(&lock_);
    return e;
}

bool HudTerminal::waiting(int slot) const {
    pthread_mutex_lock(&lock_);
    bool w = core_.waiting(slot);
    pthread_mutex_unlock(&lock_);
    return w;
}

bool HudTerminal::measuredSize(int& w, int& h) const {
    pthread_mutex_lock(&lock_);
    bool ok = core_.measuredSize(w, h);
    pthread_mutex_unlock(&lock_);
    return ok;
}

bool HudTerminal::measureRefused() const {
    pthread_mutex_lock(&lock_);
    bool r = core_.measureRefused();
    pthread_mutex_unlock(&lock_);
    return r;
}

bool HudTerminal::measureExhausted() const {
    pthread_mutex_lock(&lock_);
    bool r = core_.measureExhausted();
    pthread_mutex_unlock(&lock_);
    return r;
}

uint32_t HudTerminal::textRefusals(uint16_t* lastHandle) const {
    pthread_mutex_lock(&lock_);
    uint32_t n = core_.textRefusals(lastHandle);
    pthread_mutex_unlock(&lock_);
    return n;
}

uint32_t HudTerminal::bitmapFailures() const {
    pthread_mutex_lock(&lock_);
    const uint32_t count = core_.bitmapFailures();
    pthread_mutex_unlock(&lock_);
    return count;
}

bool HudTerminal::measuring() const {
    pthread_mutex_lock(&lock_);
    bool m = core_.measuring();
    pthread_mutex_unlock(&lock_);
    return m;
}

// Polled: it is only used for a clear, where a short wait does not matter.
bool HudTerminal::waitIdle(uint32_t ms) {
    uint32_t t0 = nowMs();
    for (;;) {
        pthread_mutex_lock(&lock_);
        Status s = core_.status();
        bool busy = core_.busy();
        pthread_mutex_unlock(&lock_);
        if (s != kReady) return false;
        if (!busy) return true;
        if (nowMs() - t0 >= ms) return false;
        struct timespec d = { 0, 10 * 1000000 };
        nanosleep(&d, NULL);
    }
}

TerminalStats HudTerminal::stats() const {
    pthread_mutex_lock(&lock_);
    TerminalStats s = core_.stats();
    pthread_mutex_unlock(&lock_);
    return s;
}

void HudTerminal::logHealth() {
    pthread_mutex_lock(&lock_);
    TerminalStats t = core_.stats(), l = lastHealth_;
    lastHealth_ = t;
    Status s = core_.status();
    uint16_t host = core_.host();
    pthread_mutex_unlock(&lock_);
    printf("[HudTerm] %s, host %04X: batches %u (done %u, dropped %u, replaced %u, merged %u, refused %u), calls %u, "
           "answers %u, copies %u, strays %u, nav msgs %u (commands %u, queries %u), foreign responses %u (indirect %u, copies %u), "
           "timeouts %u, errors %u (late %u), ambiguous %u, accessRefused %u, skipped %u, remeasures %u, slow answers %u, "
           "clear ack %u refused %u ambiguous %u timeout %u linkLost %u cancelled %u\n",
           statusName(s), host, t.batches - l.batches, t.batchesDone - l.batchesDone, t.batchesDropped - l.batchesDropped,
           t.replaced - l.replaced, t.merged - l.merged, t.refused - l.refused, t.calls - l.calls, t.answers - l.answers, t.copies - l.copies,
           t.strays - l.strays, t.navMsgs - l.navMsgs, t.navCommands - l.navCommands, t.queries - l.queries,
           t.foreignResponses - l.foreignResponses, t.indirects - l.indirects, t.foreignCopies - l.foreignCopies,
           t.timeouts - l.timeouts, t.errors - l.errors, t.lateErrors - l.lateErrors,
           t.ambiguous - l.ambiguous, t.accessRefused - l.accessRefused, t.skipped - l.skipped,
           t.remeasures - l.remeasures, t.slow - l.slow,
           t.releaseAck - l.releaseAck, t.releaseRefused - l.releaseRefused, t.releaseAmbiguous - l.releaseAmbiguous,
           t.releaseTimeout - l.releaseTimeout, t.releaseLinkLost - l.releaseLinkLost, t.releaseCancelled - l.releaseCancelled);
}

void HudTerminal::onMessage(const most::View& m) {
    uint32_t identity = client_ ? client_->identityEpoch() : 0;
    uint16_t address = client_ ? client_->selfAddress() : 0;
    pthread_mutex_lock(&lock_);
    syncIdentity(identity,address);
    core_.onMessage(m, nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
}

bool HudTerminal::claim() {
    pthread_mutex_lock(&lock_);
    bool ready = core_.claim(nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
    return ready;
}

void HudTerminal::onGuidanceMoved(const most::View& m) {
    pthread_mutex_lock(&lock_);
    core_.guidanceMoved(m);
    wake();
    pthread_mutex_unlock(&lock_);
}

void HudTerminal::onLink(bool up, uint16_t self) {
    pthread_mutex_lock(&lock_);
    core_.setLink(up, self, nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
}

void HudTerminal::onRegistry(const std::vector<most::RegistryEntry>& reg) {
    uint16_t host = terminalHost(reg, instance_);
    pthread_mutex_lock(&lock_);
    lastReg_ = reg;
    if (instance_ != kInst && core_.host() != host)
        printf("[HudTerm] 82/%02X registry host=%04X\n", instance_, host);
    core_.setHost(host, nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
}

void HudTerminal::msgTramp(const most::View& m, void* self) { static_cast<HudTerminal*>(self)->onMessage(m); }
void HudTerminal::movedTramp(const most::View& m, void* self) { static_cast<HudTerminal*>(self)->onGuidanceMoved(m); }

// On the DSI callback thread, after the client released its lock, so selfAddress() is safe here.
void HudTerminal::linkTramp(most::LinkState s, void* self) {
    HudTerminal* t = static_cast<HudTerminal*>(self);
    bool up = s == most::kUp;
    t->onLink(up, up && t->client_ ? t->client_->selfAddress() : 0);
}

void HudTerminal::regTramp(const std::vector<most::RegistryEntry>& reg, void* self) {
    static_cast<HudTerminal*>(self)->onRegistry(reg);
}

bool HudTerminal::clientSend(const most::Msg& m, void* self) {
    HudTerminal* t = static_cast<HudTerminal*>(self);
    if (!t->client_) return false;
    const bool sent = t->client_->send(m);
    if (m.inst != 2 || m.fkt != kGetSize || m.data.size() != 2) return sent;
    // The 6WB windscreen HUD may only answer the marked request on transmission 4.
    // Проекция 6WB может отвечать только на запрос с маркером и типом передачи 4.
    most::Msg alternate = m;
    alternate.txType = 4;
    const bool bare = t->client_->send(alternate);
    alternate.data.push_back(1);
    const bool marked = t->client_->send(alternate);
    printf("[HudTerm] 82/02 ImageGetSize host=%04X handle=0x%02X sent=%d/%d/%d\n",
           m.dst, rdBe16(&m.data[0]), (int)sent, (int)bare, (int)marked);
    return sent || bare || marked;
}

void HudTerminal::syncIdentity(uint32_t identity, uint16_t address) {
    if (identity == clientIdentity_) return;
    const bool initial = !clientIdentitySeen_;
    clientIdentity_ = identity;
    if (identity != 0) clientIdentitySeen_ = true;
    core_.identityChanged(initial);
    if (address && core_.status() != kOffline) core_.setLink(true,address,nowMs());
}

bool HudTerminal::nativeGuard(const most::Msg& actual, void* user) {
    NativeSend* n = static_cast<NativeSend*>(user);
    HudTerminal* t = n->terminal;
    uint32_t identity = t->client_ ? t->client_->identityEpoch() : 0;
    pthread_mutex_lock(&t->lock_);
    t->syncIdentity(identity,actual.src);
    n->stamp = nowMs();
    n->allowed = !t->stop_ && t->core_.nativeSendAllowed(actual,n->generation,n->stamp);
    pthread_mutex_unlock(&t->lock_);
    return n->allowed;
}

bool HudTerminal::commandGuard(const most::Msg& actual, void* user) {
    CommandSend* c = static_cast<CommandSend*>(user);
    HudTerminal* t = c->terminal;
    uint32_t identity = t->client_ ? t->client_->identityEpoch() : 0;
    pthread_mutex_lock(&t->lock_);
    t->syncIdentity(identity, actual.src);
    c->stamp = nowMs();
    c->allowed = !t->stop_ && t->core_.sendAllowed(actual, c->stamp);
    c->refused = !c->allowed;
    c->release = false;
    pthread_mutex_unlock(&t->lock_);
    return c->allowed;
}

void* HudTerminal::threadMain(void* self) {
    static_cast<HudTerminal*>(self)->run();
    return NULL;
}

// Sends with the lock released, so the DSI callback thread never waits behind a send; the call is already in flight
// when its answer can arrive.
void HudTerminal::run() {
    pthread_mutex_lock(&lock_);
    while (!stop_) {
        pthread_mutex_unlock(&lock_);
        uint32_t identity = client_ ? client_->identityEpoch() : 0;
        uint16_t address = client_ ? client_->selfAddress() : 0;
        pthread_mutex_lock(&lock_);
        syncIdentity(identity,address);
        uint32_t now = nowMs();
        core_.tick(now);
        most::Msg m;
        bool native;
        while (!stop_ && core_.next(now, m, &native)) {
            NativeSend n = { this, core_.nativeGeneration(), 0, false };
            CommandSend cg = { this, 0, false, false, false };
            const uint16_t selfAddr = core_.selfAddress();
            if (native) m.src = selfAddr;
            SendFn fn = send_;
            void* user = sendUser_;
            const bool realClient = client_ && fn == &HudTerminal::clientSend && user == this;
            pthread_mutex_unlock(&lock_);
            bool ok = false;
            if (realClient) {
                if (native) ok = client_->sendGuarded(m, &HudTerminal::nativeGuard, &n);
                else ok = client_->sendGuarded(m, &HudTerminal::commandGuard, &cg);
            } else if (native) {
                // Scripted sender: the production path above checks after the real MOST send lock.
                most::Msg actual = m;
                ok = nativeGuard(actual, &n) && fn && fn(m, user);
            } else if (fn) {
                most::Msg actual = m;
                if (actual.src == 0) actual.src = selfAddr;
                const bool allowed = commandGuard(actual, &cg);
                ok = allowed && fn(m, user);
            }
            pthread_mutex_lock(&lock_);
            now = nowMs();
            bool restore = native && core_.wasRestore(m);
            if (!ok && native) core_.nativeNotSent(m, n.stamp, now);
            const bool guardRefused = !native && cg.refused;
            if (!ok && (!native || (n.allowed && !restore)) && !guardRefused) core_.sendFailed(now);
        }
        Status s;
        if (core_.takeStatusChange(s)) {
            StatusCb cb = statusCb_;
            void* user = statusUser_;
            pthread_mutex_unlock(&lock_);
            if (cb) cb(s, user);
            pthread_mutex_lock(&lock_);
            continue;
        }
        uint32_t wait = core_.msUntilDeadline(now);
        if (wait > 1000) wait = 1000;
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        uint64_t ns = (uint64_t)ts.tv_nsec + (uint64_t)(wait + 1) * 1000000ull;
        ts.tv_sec += (time_t)(ns / 1000000000ull);
        ts.tv_nsec = (long)(ns % 1000000000ull);
        int rc = pthread_cond_timedwait(&cond_, &lock_, &ts);
        (void)rc;
    }
    pthread_mutex_unlock(&lock_);
}

} // namespace hudterm
} // namespace nbt
