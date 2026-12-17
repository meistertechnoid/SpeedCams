#pragma once
#include <stdio.h>
#include <pthread.h>
#include <sys/stat.h>
#include "diagnostics.hpp"
namespace prefs {
static const unsigned defaults=2u<<4;
static unsigned bits=defaults;
static const int thresholds[]={1,10,20};
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static void store(unsigned v) {
    pthread_mutex_lock(&lock);
    bits=v;
    pthread_mutex_unlock(&lock);
}
static const unsigned sizes[]={2,3,3,3,2,2,4};
static const char file[]="/var/opt/SpeedCam/options";
static const char ram[]="/dev/shmem/SpeedCam.options";
static bool temporary;
static unsigned get(unsigned i) {
    pthread_mutex_lock(&lock);
    unsigned value=(bits>>(2*i))&3u;
    pthread_mutex_unlock(&lock);
    return value;
}
static void load() {
    unsigned v=defaults;
    FILE *f=fopen(ram,"r");
    temporary=f!=0;
    if (!f) f=fopen(file,"r");
    if (f) {
        unsigned version=0;
        if (fscanf(f,"SC%u %u",&version,&v)!=2 || v>=16384 || (version!=1 && version!=2)) v=defaults;
        else if(version==1) {
            unsigned old=(v>>4)&3;
            v=(v & ~(3u<<4)) | ((old==2?1u:2u)<<4);
        }
        fclose(f);
        for(unsigned i=0;i<7;++i) if (((v>>(2*i))&3u)>=sizes[i]) v=defaults;
    }
    store(v);
    #ifndef SC_DAEMON
    scdiag::log("options load=%u ram=%d",v,temporary);
    #endif
}
static bool save(unsigned v) {
    mkdir("/var/opt/SpeedCam",0755);
    const char *tmp="/var/opt/SpeedCam/options.new";
    FILE *f=fopen(tmp,"w");
    if (f) {
        bool ok=fprintf(f,"SC2 %u\n",v)>0;
        if (fclose(f)==0 && ok && rename(tmp,file)==0) {
            remove(ram);
            return true;
        }
    }
    f=fopen(ram,"w");
    if (f) { fprintf(f,"SC2 %u\n",v); fclose(f); }
    return false;
}
static void cycle(unsigned i) {
    unsigned value=get(i)+1;
    if (value==sizes[i]) value=0;
    unsigned v=(bits & ~(3u<<(2*i))) | (value<<(2*i));
    store(v);
    temporary=!save(v);
    scdiag::log("option %u=%u ram=%d",i,value,temporary);
}
}
