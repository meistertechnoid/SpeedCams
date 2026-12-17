#pragma once
#include "gps.hpp"
#include <process.h>
#include <errno.h>
#include <spawn.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
namespace gps {
static Sample sample;
static bool alive;
static void poll() {
    static unsigned last;
    static int prev=-1;
    unsigned now=scdiag::now();
    Sample s={};
    FILE *f=fopen(path,"rb");
    bool read=f && fread(&s,sizeof(s),1,f)==1;
    if(f) fclose(f);
    if(!read || s.check!=checksum(s)) s=sample;
    now=scdiag::now();
    alive= s.version==version && now-s.heartbeat<5000;
    if(!alive && (!last || now-last>=15000)) {
        last=now;
        char owner[24];
        sprintf(owner,"%d",int(getpid()));
        struct stat st;
        const char *exe="/var/opt/SpeedCam/nbt-speedcamsd";
        if(stat(exe,&st)) scdiag::log("daemon stat err=%d",errno);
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
        int pid=fd<0?-1:spawn("/var/opt/SpeedCam/nbt-speedcamsd",3,fds,&inh,args,NULL);
        int error=errno;
        if(fd>=0) close(fd);
        scdiag::log("spawn=%d err=%d",pid,pid<0?error:0);
    }
    if(!alive || now-s.stamp>3500) s.valid=0;
    if(!s.valid) s.type=0;
    if(!alive) {s.count=0;s.dbError=0;}
    static unsigned report;
    if(!report || now-report>=15000) {
        report=now;
        scdiag::log("IPC read=%d valid=%d alive=%d packets=%u",read,read && s.check==checksum(s),alive,s.packets);
    }
    sample=s;
    int state=alive?1+!!s.valid:0;
    if(prev!=state) {
        scdiag::log("gps state=%d",state);
        prev=state;
    }
}
}
