#pragma once
#include "gps.hpp"
#include <process.h>
#include <errno.h>
#include <spawn.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>
namespace gps {
static Sample sample;
static bool alive;
static bool suspended;
static unsigned lastSpawn;
static unsigned stoppingPid;
static unsigned spawnedPid;
static bool stopDaemon() {
    if (suspended) return true;
    suspended=true;
    const unsigned pid=alive&&sample.daemonPid?sample.daemonPid:spawnedPid;
    bool killed=false;
    if (pid && pid!=unsigned(getpid()) && kill((pid_t)pid,SIGTERM)==0) killed=true;
    if (pid && pid!=unsigned(getpid())) {
        stoppingPid=pid;
        for (int i=0; i<150 && kill((pid_t)pid,0)==0; ++i) usleep(10000);
    }
    spawnedPid=0;
    alive=false;
    sample=Sample();
    lastSpawn=0;
    remove("/dev/shmem/SpeedCam.gps");
    scdiag::log("app stop pid=%u killed=%d",pid,killed?1:0);
    return true;
}
static void poll();
static bool startDaemon() {
    const bool was=suspended;
    if (stoppingPid) {
        for (int i=0; i<150 && kill((pid_t)stoppingPid,0)==0; ++i) usleep(10000);
        stoppingPid=0;
    }
    suspended=false;
    lastSpawn=0;
    spawnedPid=0;
    poll();
    scdiag::log("app start was_stopped=%d",was?1:0);
    return true;
}
static void poll() {
    static int prev=-1;
    static bool firstValid;
    static unsigned lastFixStamp;
    static unsigned latency[128];
    static unsigned latencyCount;
    if(suspended) {
        alive=false;
        sample=Sample();
        return;
    }
    unsigned now=scdiag::now();
    Sample s={};
    FILE *f=fopen(path,"rb");
    bool read=f && fread(&s,sizeof(s),1,f)==1;
    if(f) fclose(f);
    bool validRead=read && s.check==checksum(s);
    if(!validRead) s=sample;
    now=scdiag::now();
    // A full database reload can block the daemon main loop for several seconds
    // (especially on a slow USB or emulator); keep the service alive through it
    // so the plugin does not show "service unavailable" or spawn a duplicate.
    alive= s.version==version && now-s.heartbeat<12000;
    if(!alive && (!lastSpawn || now-lastSpawn>=15000)) {
        lastSpawn=now;
        char owner[24];
        sprintf(owner,"%d",int(getpid()));
        struct stat st;
        const char *exe="/opt/speedcam/nbt-speedcamsd";
        if(stat(exe,&st)) scdiag::log("daemon stat err=%d path=%s",errno,exe);
        else scdiag::log("daemon bytes=%ld mode=%o exec=%d",long(st.st_size),unsigned(st.st_mode&0777),access(exe,X_OK)==0);
        int fd=open("/dev/null",O_RDWR);
        int fds[]={fd,fd,fd};
        struct inheritance inh;
        memset(&inh,0,sizeof(inh));
        inh.flags=SPAWN_SETGROUP|SPAWN_SETSIGDEF|SPAWN_SETSIGMASK|SPAWN_NOZOMBIE;
        inh.pgroup=SPAWN_NEWPGROUP;
        sigfillset(&inh.sigdefault);
        sigemptyset(&inh.sigmask);
        char name[]="nbt-speedcamsd";
        char *args[]={name,owner,NULL};
        int pid=fd<0?-1:spawn(exe,3,fds,&inh,args,NULL);
        int error=errno;
        if(fd>=0) close(fd);
        if(pid>0) spawnedPid=(unsigned)pid;
        scdiag::log("spawn=%d err=%d",pid,pid<0?error:0);
    }
    if(alive && s.daemonPid) stoppingPid=0;
    if(!alive || now-s.stamp>3500) s.valid=0;
    if(!s.valid) {s.type=0;s.nearbyCount=0;s.nearbyTotal=0;}
    if(s.disabled) {s.nearbyCount=0;s.nearbyTotal=0;}
    if(!alive || now-s.speedStamp>2500) s.kmh=-1;
    if(!alive) {s.count=0;s.dbError=0;s.haveHeading=0;s.test=s.blocked=0;s.nearbyCount=0;s.nearbyTotal=0;}
    if(validRead && alive && s.valid && s.stamp!=lastFixStamp) {
        lastFixStamp=s.stamp;
        if(latencyCount<sizeof(latency)/sizeof(latency[0]))
            latency[latencyCount++]=now>=s.stamp?now-s.stamp:0;
    }
    static unsigned report;
    if(!report || now-report>=15000) {
        report=now;
        unsigned sorted[128];
        for(unsigned i=0;i<latencyCount;i++) sorted[i]=latency[i];
        for(unsigned i=1;i<latencyCount;i++) {
            unsigned v=sorted[i],j=i;
            while(j>0 && sorted[j-1]>v) { sorted[j]=sorted[j-1]; --j; }
            sorted[j]=v;
        }
        unsigned median=latencyCount?sorted[latencyCount/2]:0;
        unsigned p95=latencyCount?sorted[(latencyCount*95u)/100u>=latencyCount?latencyCount-1:(latencyCount*95u)/100u]:0;
        unsigned maximum=latencyCount?sorted[latencyCount-1]:0;
        scdiag::log("IPC read=%d valid=%d alive=%d packets=%u seq=%u latency_median=%u latency_p95=%u latency_max=%u samples=%u",
                    read?1:0,validRead?1:0,alive?1:0,s.packets,s.sequence,median,p95,maximum,latencyCount);
        latencyCount=0;
    }
    sample=s;
    int state=alive?1+!!s.valid:0;
    if(prev!=state) {
        scdiag::log("gps state=%d",state);
        prev=state;
    }
    if(validRead && alive && s.valid && !firstValid) {
        firstValid=true;
        scdiag::log("gps first valid seq=%u age_ms=%u",s.sequence,now>=s.stamp?now-s.stamp:0);
    }
}
}
