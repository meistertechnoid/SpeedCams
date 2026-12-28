// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Secondary navigation position sources and safety gate for camera tracking.
// The primary source remains the raw 0x52/00 fkt 0x440 fix. These processed
// navigation positions are used only while the primary fix is stale, and only
// after strict freshness, stability, continuity and agreement checks.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace nbt { namespace nav {

enum Source {
    SourceNone = 0,
    SourcePos243 = 1,   // 0x52/00 fkt 0x243 CPos_Position
    SourcePos20B = 2,   // 0xCD/xx fkt 0x20B CPositionHeadingSpeed
    SourcePos202 = 3    // 0x52/00 or 0xCD/xx fkt 0x202 CGPSPosition
};

enum Reject {
    RejectNone = 0,
    RejectPrimary = 1,
    RejectNoSource = 2,
    RejectWarmup = 3,
    RejectContinuity = 4,
    RejectConflict = 5
};

inline const char* sourceName(unsigned source) {
    switch (source) {
        case SourcePos243: return "243";
        case SourcePos20B: return "20B";
        case SourcePos202: return "202";
        default: return "-";
    }
}

inline const char* rejectName(unsigned reason) {
    switch (reason) {
        case RejectNone: return "none";
        case RejectPrimary: return "primary";
        case RejectNoSource: return "no-source";
        case RejectWarmup: return "warmup";
        case RejectContinuity: return "continuity";
        case RejectConflict: return "conflict";
        default: return "?";
    }
}

inline uint32_t be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

inline int32_t be32s(const uint8_t* p) { return (int32_t)be32(p); }

// 180/2^31 degree units -> 1e-7 degrees, rounded half away from zero.
inline bool semi180ToE7(int32_t raw, int32_t limitE7, int32_t& outE7) {
    double v = (double)raw * (1800000000.0 / 2147483648.0);
    long long r = (long long)(v < 0 ? v - 0.5 : v + 0.5);
    if (r < -(long long)limitE7 || r > (long long)limitE7) return false;
    outE7 = (int32_t)r;
    return true;
}

// 0x202 CGPSPosition: longitude/latitude in milliarcseconds, offset by 2^31.
inline bool milliArcToE7(uint32_t raw, int32_t limitE7, int32_t& outE7) {
    if (raw == 0xFFFFFFFFu) return false;
    const long long delta = (long long)raw - 2147483648LL;
    double v = (double)delta * (10000000.0 / 3600000.0);
    long long r = (long long)(v < 0 ? v - 0.5 : v + 0.5);
    if (r < -(long long)limitE7 || r > (long long)limitE7) return false;
    outE7 = (int32_t)r;
    return true;
}

inline bool validPair(uint32_t rawLat, uint32_t rawLon, int32_t latE7, int32_t lonE7) {
    if (rawLat == 0xFFFFFFFFu || rawLon == 0xFFFFFFFFu) return false;
    if (latE7 == 0 && lonE7 == 0) return false;
    return true;
}

inline unsigned sourceFor(unsigned fblock, unsigned inst, unsigned fkt) {
    if (fblock == 0x52 && inst == 0 && fkt == 0x243) return SourcePos243;
    if (fblock == 0xCD && fkt == 0x20B) return SourcePos20B;
    if (fkt == 0x202 && ((fblock == 0x52 && inst == 0) || fblock == 0xCD)) return SourcePos202;
    return SourceNone;
}

inline bool decodeSource(unsigned source, const uint8_t* p, size_t n, int32_t& latE7, int32_t& lonE7) {
    if (!p) return false;
    if (source == SourcePos243) {
        // u16 | s32 lat | s32 lon | u8 heading | s16 speed
        if (n < 13) return false;
        const uint32_t rawLat = be32(p + 2), rawLon = be32(p + 6);
        if (!semi180ToE7((int32_t)rawLat, 900000000, latE7) ||
            !semi180ToE7((int32_t)rawLon, 1800000000, lonE7) ||
            !validPair(rawLat, rawLon, latE7, lonE7)) return false;
        return true;
    }
    if (source == SourcePos20B) {
        // selector=0 | u8 | u16 | s32 lat | s32 lon | u8 heading | s16 speed
        if (n < 15 || p[0] != 0) return false;
        const uint32_t rawLat = be32(p + 4), rawLon = be32(p + 8);
        if (!semi180ToE7((int32_t)rawLat, 900000000, latE7) ||
            !semi180ToE7((int32_t)rawLon, 1800000000, lonE7) ||
            !validPair(rawLat, rawLon, latE7, lonE7)) return false;
        return true;
    }
    if (source == SourcePos202) {
        // u32 lon | u32 lat in milliarcseconds, offset by 2^31
        if (n < 8) return false;
        const uint32_t rawLon = be32(p), rawLat = be32(p + 4);
        if (!milliArcToE7(rawLat, 900000000, latE7) ||
            !milliArcToE7(rawLon, 1800000000, lonE7) ||
            !validPair(rawLat, rawLon, latE7, lonE7)) return false;
        return true;
    }
    return false;
}

// Conservative distance test: the longitude scale assumes cos(latitude)=1,
// which only overestimates distance and therefore never weakens a limit.
inline bool fartherThan(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2, double maxMetres) {
    double dlon = (double)(lon2 - lon1);
    if (dlon > 1800000000.0) dlon -= 3600000000.0;
    else if (dlon < -1800000000.0) dlon += 3600000000.0;
    const double dy = (double)(lat2 - lat1) * 1e-7 * 111195.0;
    const double dx = dlon * 1e-7 * 111195.0;
    return dx * dx + dy * dy > maxMetres * maxMetres;
}

class FallbackGate {
public:
    enum {
        kFreshMs = 3000,
        kPrimaryHoldMs = 3500,
        kCopyWindowMs = 200,
        kMinStableMs = 2500,
        kMinStreak = 3,
        kColdStableMs = 5000,
        kColdStreak = 5,
        kMaxSpeedMps = 75,
        kContinuitySlackM = 120,
        kConflictM = 200,
        kSourceJumpSlackM = 200,
        kMoveStaleMs = 5000
    };

    struct Decision {
        bool use, newSample;
        unsigned source, reject;
        int32_t lat_e7, lon_e7;
        uint32_t rx_ms;
        // Diagnostics only (no coordinates): candidate sources and conflicting pairs.
        // Pair bits: 1=243/20B, 2=243/202, 4=20B/202.
        unsigned candidates, conflict_pairs;
        Decision() : use(false), newSample(false), source(SourceNone), reject(RejectNoSource),
                     lat_e7(0), lon_e7(0), rx_ms(0), candidates(0), conflict_pairs(0) {}
    };

    FallbackGate() { reset(); }

    void reset() {
        memset(tracks_, 0, sizeof(tracks_));
        have_primary_ = false;
        primary_rx_ms_ = 0;
        primary_lat_e7_ = primary_lon_e7_ = 0;
        have_good_ = false;
        last_lat_e7_ = last_lon_e7_ = 0;
        last_good_rx_ms_ = 0;
        last_used_source_ = SourceNone;
        last_used_rx_ms_ = 0;
    }

    // Returns true when a new decoded sample was stored (copies return false).
    bool feed(unsigned source, int32_t latE7, int32_t lonE7, uint32_t rxMs) {
        if (source < SourcePos243 || source > SourcePos202) return false;
        Track& t = tracks_[source - 1];
        if (t.have) {
            const uint32_t age = rxMs - t.last_rx_ms;
            const bool same = t.lat_e7 == latE7 && t.lon_e7 == lonE7;
            if (age < (uint32_t)kCopyWindowMs && same) {
                t.last_rx_ms = rxMs;      // a repeated copy keeps the source fresh
                return false;
            }
            if (age <= 10000u) {
                const double maxM = (double)kMaxSpeedMps * ((double)age / 1000.0) +
                                    (double)kSourceJumpSlackM;
                if (fartherThan(t.lat_e7, t.lon_e7, latE7, lonE7, maxM)) {
                    // A jump is not trusted immediately: restart the stability window.
                    t.last_rx_ms = rxMs;
                    t.last_change_ms = rxMs;
                    t.lat_e7 = latE7;
                    t.lon_e7 = lonE7;
                    t.streak_start_ms = rxMs;
                    t.streak = 1;
                    return true;
                }
            }
            if (age <= (uint32_t)kFreshMs && age >= (uint32_t)kCopyWindowMs) {
                if (t.streak < 1000000u) ++t.streak;
            } else {
                t.streak_start_ms = rxMs;
                t.streak = 1;
            }
            if (!same) t.last_change_ms = rxMs;
            t.last_rx_ms = rxMs;
            t.lat_e7 = latE7;
            t.lon_e7 = lonE7;
            return true;
        }
        t.have = true;
        t.last_rx_ms = rxMs;
        t.last_change_ms = rxMs;
        t.lat_e7 = latE7;
        t.lon_e7 = lonE7;
        t.streak_start_ms = rxMs;
        t.streak = 1;
        return true;
    }

    void notePrimary(uint32_t rxMs, int32_t latE7, int32_t lonE7) {
        have_primary_ = true;
        primary_rx_ms_ = rxMs;
        primary_lat_e7_ = latE7;
        primary_lon_e7_ = lonE7;
        have_good_ = true;
        last_lat_e7_ = latE7;
        last_lon_e7_ = lonE7;
        last_good_rx_ms_ = rxMs;
        last_used_source_ = SourceNone;
        last_used_rx_ms_ = 0;
    }

    unsigned freshMask(uint32_t nowMs) const {
        unsigned mask = 0;
        for (int i = 0; i < 3; ++i) {
            if (tracks_[i].have &&
                (uint32_t)(nowMs - tracks_[i].last_rx_ms) <= (uint32_t)kFreshMs)
                mask |= 1u << i;
        }
        return mask;
    }

    Decision evaluate(uint32_t nowMs, bool moving = false) {
        Decision d;
        if (have_primary_ && (uint32_t)(nowMs - primary_rx_ms_) <= (uint32_t)kPrimaryHoldMs) {
            d.reject = RejectPrimary;
            last_used_source_ = SourceNone;
            last_used_rx_ms_ = 0;
            return d;
        }
        const unsigned fresh = freshMask(nowMs);
        if (!fresh) {
            d.reject = RejectNoSource;
            last_used_source_ = SourceNone;
            last_used_rx_ms_ = 0;
            return d;
        }
        unsigned candidates = 0;
        for (int i = 0; i < 3; ++i) {
            const Track& t = tracks_[i];
            if (!(fresh & (1u << i))) continue;
            // Re-sent identical coordinates keep a stationary source valid, but
            // a frozen source must not block the fallback while the car moves.
            if (moving && (uint32_t)(nowMs - t.last_change_ms) > (uint32_t)kMoveStaleMs) continue;
            if (t.streak < (unsigned)kMinStreak ||
                (uint32_t)(nowMs - t.streak_start_ms) < (uint32_t)kMinStableMs) continue;
            candidates |= 1u << i;
        }
        if (!have_good_) {
            unsigned cold = 0;
            for (int i = 0; i < 3; ++i) {
                if (!(candidates & (1u << i))) continue;
                const Track& t = tracks_[i];
                if (t.streak >= (unsigned)kColdStreak &&
                    (uint32_t)(nowMs - t.streak_start_ms) >= (uint32_t)kColdStableMs)
                    cold |= 1u << i;
            }
            candidates = cold;
        }
        if (!candidates) {
            d.reject = RejectWarmup;
            last_used_source_ = SourceNone;
            last_used_rx_ms_ = 0;
            return d;
        }
        d.candidates = candidates;
        unsigned conflictPairs = 0;
        for (int i = 0; i < 3; ++i) {
            if (!(candidates & (1u << i))) continue;
            for (int j = i + 1; j < 3; ++j) {
                if (!(candidates & (1u << j))) continue;
                const Track& a = tracks_[i];
                const Track& b = tracks_[j];
                if (fartherThan(a.lat_e7, a.lon_e7, b.lat_e7, b.lon_e7, (double)kConflictM)) {
                    conflictPairs |= pairBit(i, j);
                }
            }
        }
        d.conflict_pairs = conflictPairs;
        unsigned candidateCount = 0;
        for (int i = 0; i < 3; ++i) if (candidates & (1u << i)) ++candidateCount;
        static const unsigned order[3] = { SourcePos202, SourcePos20B, SourcePos243 };
        int chosen = -1;
        if (candidateCount == 1) {
            for (int i = 0; i < 3; ++i)
                if (candidates & (1u << i)) { chosen = i; break; }
        } else {
            // A single outlier must not veto the fallback when the other sources
            // agree. Prefer the highest-priority source that has an agreeing peer.
            for (int i = 0; i < 3; ++i) {
                const int idx = (int)order[i] - 1;
                if (!(candidates & (1u << idx))) continue;
                bool agrees = false;
                for (int j = 0; j < 3; ++j) {
                    if (j == idx || !(candidates & (1u << j))) continue;
                    if (!(conflictPairs & pairBit(idx < j ? idx : j, idx < j ? j : idx))) {
                        agrees = true;
                        break;
                    }
                }
                if (agrees) { chosen = idx; break; }
            }
            if (chosen < 0) {
                d.reject = RejectConflict;
                last_used_source_ = SourceNone;
                last_used_rx_ms_ = 0;
                return d;
            }
        }
        if (chosen < 0) {
            d.reject = RejectConflict;
            last_used_source_ = SourceNone;
            last_used_rx_ms_ = 0;
            return d;
        }
        const Track& t = tracks_[chosen];
        if (have_good_) {
            const int32_t delta = (int32_t)(t.last_rx_ms - last_good_rx_ms_);
            const uint32_t dt = delta > 0 ? (uint32_t)delta : 0u;
            const double maxM = (double)kMaxSpeedMps * ((double)dt / 1000.0) +
                                (double)kContinuitySlackM;
            if (fartherThan(last_lat_e7_, last_lon_e7_, t.lat_e7, t.lon_e7, maxM)) {
                d.reject = RejectContinuity;
                last_used_source_ = SourceNone;
                last_used_rx_ms_ = 0;
                return d;
            }
        }
        d.use = true;
        d.source = (unsigned)(chosen + 1);
        d.lat_e7 = t.lat_e7;
        d.lon_e7 = t.lon_e7;
        d.rx_ms = t.last_rx_ms;
        d.reject = RejectNone;
        d.newSample = d.source != last_used_source_ || d.rx_ms != last_used_rx_ms_;
        if (d.newSample) {
            last_used_source_ = d.source;
            last_used_rx_ms_ = d.rx_ms;
            have_good_ = true;
            last_lat_e7_ = t.lat_e7;
            last_lon_e7_ = t.lon_e7;
            last_good_rx_ms_ = t.last_rx_ms;
        }
        return d;
    }

private:
    struct Track {
        bool have;
        int32_t lat_e7, lon_e7;
        uint32_t last_rx_ms, last_change_ms, streak_start_ms;
        unsigned streak;
    };
    Track tracks_[3];
    bool have_primary_;
    uint32_t primary_rx_ms_;
    int32_t primary_lat_e7_, primary_lon_e7_;
    bool have_good_;
    int32_t last_lat_e7_, last_lon_e7_;
    uint32_t last_good_rx_ms_;
    unsigned last_used_source_;
    uint32_t last_used_rx_ms_;

    static unsigned pairBit(int i, int j) {
        if (i == 0 && j == 1) return 1u;
        if (i == 0 && j == 2) return 2u;
        if (i == 1 && j == 2) return 4u;
        return 0;
    }
};

} }
