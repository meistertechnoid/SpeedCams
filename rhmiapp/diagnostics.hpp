#pragma once
#include <time.h>
#include <stdio.h>
#include <stdarg.h>
#include <unistd.h>
#include <sys/stat.h>
namespace scdiag {
enum CidReason {
    CID_NONE = 0,
    CID_HIDDEN = 1,
    CID_SHOWN = 2,
    CID_UNKNOWN_ORDER = 3,
    CID_ID_OCCUPIED = 4,
    CID_SURFACE_MISSING = 5,
    CID_SCREEN = 6,
    CID_ORDER = 7,
    CID_POST = 8,
    CID_BLOCKED = 9
};
inline const char* cidReasonName(unsigned r) {
    switch (r) {
        case CID_NONE: return "none";
        case CID_HIDDEN: return "hidden";
        case CID_SHOWN: return "shown";
        case CID_UNKNOWN_ORDER: return "unknown_order";
        case CID_ID_OCCUPIED: return "id_occupied";
        case CID_SURFACE_MISSING: return "surface_missing";
        case CID_SCREEN: return "screen_unavailable";
        case CID_ORDER: return "order_failed";
        case CID_POST: return "post_failed";
        case CID_BLOCKED: return "blocked";
        default: return "?";
    }
}
enum FallbackReject {
    FALLBACK_NONE = 0,
    FALLBACK_HDOP = 1,
    FALLBACK_FIX = 2,
    FALLBACK_EXT = 3
};
inline const char* fallbackRejectName(unsigned r) {
    switch (r) {
        case FALLBACK_NONE: return "none";
        case FALLBACK_HDOP: return "hdop";
        case FALLBACK_FIX: return "fixcode";
        case FALLBACK_EXT: return "ext";
        default: return "?";
    }
}
static unsigned now() {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) return 0;
    return unsigned(t.tv_sec)*1000u + t.tv_nsec/1000000;
}
static void log(const char *fmt, ...) {
    const char *path="/dev/shmem/SpeedCam.log";
    struct stat s;
    FILE *f=fopen(path, !stat(path,&s) && s.st_size>=65536 ? "w" : "a");
    if (!f) return;
#if defined(SC_LIVE) || defined(SC_DAEMON)
    fprintf(f,"SC050 %u pid=%d ",now(),int(getpid()));
#else
    fprintf(f,"SC030 %u pid=%d ",now(),int(getpid()));
#endif
    va_list ap;
    va_start(ap,fmt);
    vfprintf(f,fmt,ap);
    va_end(ap);
    fputc('\n',f);
    fclose(f);
}
}
