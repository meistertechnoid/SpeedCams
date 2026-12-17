#pragma once
#include <dirent.h>
#include <pthread.h>
#include <string.h>
#include <errno.h>
#include "diagnostics.hpp"
namespace scusb {
#ifdef SC_USB_TEST
static const char root[]="/var/opt/SpeedCam";
#else
static const char root[]="/mnt";
#endif
static pthread_t worker;
static pthread_mutex_t guard=PTHREAD_MUTEX_INITIALIZER;
static bool started,quit,connected;
static bool ready() {
    pthread_mutex_lock(&guard);
    bool value=connected;
    pthread_mutex_unlock(&guard);
    return value;
}
static bool flushLog() {
    static char last[512],chunk[8192];
    static long offset;
    static off_t size;
    struct stat input;
    if(stat("/dev/shmem/SpeedCam.log",&input)) return false;
    DIR *dir=opendir(root);
    if(!dir) return false;
    bool ok=false;
    while(struct dirent *entry=readdir(dir)) {
        if(strncmp(entry->d_name,"umass",5)) continue;
        char path[512],backup[512];
        snprintf(path,sizeof(path),"%s/%s/SpeedCam.log",root,entry->d_name);
        snprintf(backup,sizeof(backup),"%s/%s/SpeedCam.old.log",root,entry->d_name);
        struct stat st;
        bool exists=lstat(path,&st)==0;
        if(exists && !S_ISREG(st.st_mode)) continue;
        if(!exists && errno!=ENOENT) continue;
        if(!exists || strcmp(path,last) || st.st_size!=size || input.st_size<offset) offset=0;
        if(input.st_size==offset && exists) {ok=true;break;}
        if(exists && st.st_size>=4*1024*1024) {
            if(rename(path,backup)) continue;
        }
        FILE *in=fopen("/dev/shmem/SpeedCam.log","rb");
        if(!in) break;
            long skip=offset;
        if(!fseek(in,offset,SEEK_SET)) skip=0;
        while(skip>0) {
            size_t n=fread(chunk,1,skip>long(sizeof(chunk))?sizeof(chunk):size_t(skip),in);
            if(!n) break;
            skip-=n;
        }
        FILE *out=skip?NULL:fopen(path,"ab");
        if(!out) {fclose(in);continue;}
        long copied=0;
        bool success=true;
        while(copied+offset<input.st_size) {
            size_t n=fread(chunk,1,sizeof(chunk),in);
            if(!n || fwrite(chunk,1,n,out)!=n) {success=false;break;}
            copied+=n;
        }
        fclose(in);
        if(fflush(out) || fsync(fileno(out))) success=false;
        if(fclose(out)) success=false;
        if(success && !stat(path,&st)) {
            strcpy(last,path);size=st.st_size;offset+=copied;
            ok=true;break;
        }
    }
    closedir(dir);
    if(!ok) last[0]=0;
    return ok;
}
static void *run(void*) {
    for(;;) {
        bool ok=flushLog();
        pthread_mutex_lock(&guard);
        bool done=quit;
        connected=ok;
        pthread_mutex_unlock(&guard);
        if(done) break;
        for(int i=0;i<20;++i) {
            usleep(100000);
            pthread_mutex_lock(&guard);
            done=quit;
            pthread_mutex_unlock(&guard);
            if(done) break;
        }
    }
    return NULL;
}
static void start() {
    if(started) return;
    quit=false;
    int error=pthread_create(&worker,NULL,run,NULL);
    started=!error;
    scdiag::log("USB logger start err=%d",error);
}
static void stop() {
    if(!started) return;
    pthread_mutex_lock(&guard);
    quit=true;
    pthread_mutex_unlock(&guard);
    pthread_join(worker,NULL);
    started=false;
}
}
