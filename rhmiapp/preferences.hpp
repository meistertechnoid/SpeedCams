#pragma once
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <sys/stat.h>
#include "diagnostics.hpp"
namespace prefs {
static const unsigned defaults=2u<<4;
static unsigned bits=defaults;
// Original six camera-filter checkboxes stay enabled; the seven new hazard
// filter checkboxes (bits 6..12) are off by default.
static unsigned filterMaskValue=0x3Fu;
static const unsigned filterMaskLimit=1u<<13;
static const int thresholds[]={1,10,20};
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static const unsigned sizes[]={2,3,3,4,2,2,4};

// Camera filter bits: stationary, DPS post, red light/STOP, section/paired,
// mobile/tripod, average speed (41/42/43), then the seven OpenSpeedcam hazard
// categories. The old six-bit mask remains valid; new bits default to zero.
static unsigned legacyMaskFromValue(unsigned value) {
    switch(value&3u) {
        case 0: return 0x3Fu;                  // old "all cameras"
        case 1: return 1u<<0;                  // old fixed cameras
        case 2: return (1u<<3)|(1u<<5);        // old average-speed filter kept section too
        default: return 0u;                    // old "none" / explicit empty mask
    }
}
static unsigned legacyValueFromMask(unsigned mask) {
    if(mask==0x3Fu) return 0;
    if(mask==(1u<<0)) return 1;
    if(mask==((1u<<3)|(1u<<5))) return 2;
    if(mask==0u) return 3;
    return 0;                                  // custom/new masks: older binaries fall back to all cameras
}
static const char file[]="/var/opt/SpeedCam/options";
static const char ram[]="/dev/shmem/SpeedCam.options";
static bool temporary;
static unsigned get(unsigned i) {
    pthread_mutex_lock(&lock);
    unsigned value=(bits>>(2*i))&3u;
    pthread_mutex_unlock(&lock);
    return value;
}
static unsigned filterMask() {
    pthread_mutex_lock(&lock);
    unsigned value=filterMaskValue;
    pthread_mutex_unlock(&lock);
    return value;
}
static void load() {
    unsigned v=defaults;
    unsigned mask=0x3Fu;
    FILE *f=fopen(ram,"r");
    temporary=f!=0;
    if (!f) f=fopen(file,"r");
    if (f) {
        unsigned version=0;
        bool valid=true;
        if (fscanf(f,"SC%u %u",&version,&v)!=2 || v>=16384 || (version!=1 && version!=2)) {
            v=defaults; valid=false;
        } else if(version==1) {
            unsigned old=(v>>4)&3;
            v=(v & ~(3u<<4)) | ((old==2?1u:2u)<<4);
        }
        if(valid) {
            for(unsigned i=0;i<7;++i) if (((v>>(2*i))&3u)>=sizes[i]) { v=defaults; valid=false; break; }
        }
        if(valid) {
            unsigned fileMask=0;
            char tag[4]={0};
            if (version==2 && fscanf(f," %3s %u",tag,&fileMask)==2 && !strcmp(tag,"F") && fileMask<filterMaskLimit) {
                mask=fileMask;
            } else {
                mask=legacyMaskFromValue((v>>6)&3u);
            }
        } else {
            mask=0x3Fu;
        }
        fclose(f);
    }
    v=(v & ~(3u<<6)) | (legacyValueFromMask(mask)<<6);
    pthread_mutex_lock(&lock);
    bits=v;
    filterMaskValue=mask;
    pthread_mutex_unlock(&lock);
    #ifndef SC_DAEMON
    scdiag::log("options load=%u filter=%u ram=%d",v,mask,temporary);
    #endif
}
static bool save(unsigned v,unsigned mask) {
    v=(v & ~(3u<<6)) | (legacyValueFromMask(mask)<<6);
    mkdir("/var/opt/SpeedCam",0755);
    const char *tmp="/var/opt/SpeedCam/options.new";
    FILE *f=fopen(tmp,"w");
    if (f) {
        bool ok=fprintf(f,"SC2 %u\nF %u\n",v,mask)>0;
        if (fclose(f)==0 && ok && rename(tmp,file)==0) {
            remove(ram);
            return true;
        }
    }
    f=fopen(ram,"w");
    if (f) { fprintf(f,"SC2 %u\nF %u\n",v,mask); fclose(f); }
    return false;
}
static void set(unsigned i,unsigned value) {
    if (i>=7 || value>=sizes[i]) return;
    unsigned v, mask;
    pthread_mutex_lock(&lock);
    if (i==3) {
        mask=legacyMaskFromValue(value);
        v=(bits & ~(3u<<6)) | (value<<6);
        if (filterMaskValue==mask && ((bits>>6)&3u)==value) { pthread_mutex_unlock(&lock); return; }
        bits=v; filterMaskValue=mask;
    } else {
        if (((bits>>(2*i))&3u)==value) { pthread_mutex_unlock(&lock); return; }
        v=(bits & ~(3u<<(2*i))) | (value<<(2*i));
        mask=filterMaskValue;
        bits=v;
    }
    pthread_mutex_unlock(&lock);
    temporary=!save(v,mask);
    scdiag::log("option %u=%u ram=%d",i,value,temporary);
}
static void cycle(unsigned i) {
    unsigned value=get(i)+1;
    if (value==sizes[i]) value=0;
    set(i,value);
}
static void setFilterMask(unsigned mask) {
    mask&=filterMaskLimit-1u;
    unsigned v;
    pthread_mutex_lock(&lock);
    if (filterMaskValue==mask) { pthread_mutex_unlock(&lock); return; }
    filterMaskValue=mask;
    v=(bits & ~(3u<<6)) | (legacyValueFromMask(mask)<<6);
    bits=v;
    pthread_mutex_unlock(&lock);
    temporary=!save(v,mask);
    scdiag::log("filter mask=%u ram=%d",mask,temporary);
}
static void toggleFilter(unsigned bit) {
    if (bit<13) setFilterMask(filterMask() ^ (1u<<bit));
}
}
