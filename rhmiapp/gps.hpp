#pragma once
#include "diagnostics.hpp"
namespace gps {
const char path[]="/dev/shmem/SpeedCam.gps";
const unsigned nearbyCapacity=64;
struct Sample {
    unsigned version, heartbeat, stamp;
    int lat, lon, kmh, course, valid;
    unsigned count,id;
    int dbError,type,limit,metres,warning,disabled;
    char date[40];
    unsigned packets,accepted,linkUp;
    unsigned statusPackets,headingPackets,badData,statusStamp,headingStamp;
    int mode,haveStatus,haveHeading,sats,receiver,compass,fixCode,hdop,rawHdop;
    unsigned test,blocked;
    // Diagnostics shared by the daemon and the RHMI plugin (never coordinates).
    unsigned rejectStamp,rejectHdop,rejectFix,rejectReason;
    int cidResult; unsigned cidReason,cidOrderCount,cidOrder[3],cidBlock,cidBlockContext;
    unsigned cwbState,cwbWanted,cwbMask,cwbPriority,cwbShared,cwbBorrowed,cwbResult;
    unsigned cwbFree,cwbOccupied,cwbUnknown;
    unsigned cwbBatches,cwbAnswers,cwbErrors,cwbTimeouts,cwbRefused;
    // Adaptive layout decisions and per-field state map (sign,type,distance,icon,scale,frame).
    unsigned cwbMode,cwbAvailable,cwbChosen,cwbSkip,cwbReason;
    unsigned cwbField[6];
    unsigned sequence,badFormat,badNoFix,speedStamp;
    struct Nearby {
        unsigned id;
        int type,limit,metres,group,limit2,warning,excess,rear,current;
        int distance,angle;
    };
    unsigned nearbyCount,nearbyTotal;
    Nearby nearby[nearbyCapacity];
    // Last WAV playback attempt (automatic over-speed signal; no coordinates or media content).
    unsigned soundState, soundStamp, soundWrites, soundMs, soundEvent, soundVolume;
    // Camera database management state (source and last add/update/delete operation).
    unsigned dbSource, dbOp, dbOpStamp, dbOpResult;
    unsigned daemonPid;
    unsigned check;
};
enum SoundState {
    SOUND_NONE = 0,
    SOUND_RUNNING = 1,
    SOUND_OK = 2,
    SOUND_UNAVAILABLE = 3,
    SOUND_FAILED = 4
};
enum SoundEvent {
    SOUND_EVENT_NONE = 0,
    SOUND_EVENT_OVERSPEED = 2
};
enum DbSource {
    DB_SOURCE_NONE = 0,
    DB_SOURCE_BUILTIN = 1,
    DB_SOURCE_USER = 2
};
enum DbAction {
    DB_ACTION_NONE = 0,
    DB_ACTION_ADD = 1,
    DB_ACTION_UPDATE = 2,
    DB_ACTION_DELETE = 3
};
enum DbResult {
    DB_RESULT_NONE = 0,
    DB_RESULT_RUNNING = 1,
    DB_RESULT_OK = 2,
    DB_RESULT_ALREADY = 3,
    DB_RESULT_NOT_FOUND = 4,
    DB_RESULT_INVALID = 5,
    DB_RESULT_ERROR = 6,
    DB_RESULT_BUSY = 7,
    DB_RESULT_RELOADED = 8
};
inline unsigned checksum(const Sample &s) {
    const unsigned char *p=reinterpret_cast<const unsigned char*>(&s);
    unsigned h=2166136261u;
    for(unsigned i=0;i<sizeof(s)-sizeof(s.check);++i) h=(h^p[i])*16777619u;
    return h;
}
const unsigned version=0x53430706;
// Content hash supplied by tools/build/build.py; a local/test build without it
// still has an explicit, reproducible marker.
#ifndef SC_BUILD_ID
#define SC_BUILD_ID "0.7.10-dev"
#endif
const char buildId[]=SC_BUILD_ID;
}
