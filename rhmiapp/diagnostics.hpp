#pragma once
#include <time.h>
#include <stdio.h>
#include <stdarg.h>
#include <unistd.h>
#include <sys/stat.h>
namespace scdiag {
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
