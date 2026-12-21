#pragma once
#include "diagnostics.hpp"
#include "../daemon/cluster_layout.hpp"
namespace display {
enum { Priority, SignOff, TextOff, CameraOff, ScaleOff, OnlyOver, Overlay, Everywhere,
       SpeedOff, BarOff, Bottom, Size, Opacity, Limit, Speed, Distance, Type, Count };
static const unsigned sizes[Count]={2,2,2,2,2,2,2,2,2,2,2,3,3,4,4,4,5};
static const char file[]="/var/opt/SpeedCam/display";
static const char testPath[]="/dev/shmem/SpeedCam.test";
struct Settings {
    unsigned v[Count];
    void load() {
        FILE *f=fopen(file,"r");
        if(!f) return;
        Settings tmp={};
        bool ok=true;
        for(int i=0;i<Count;i++) if(fscanf(f,"%u",&tmp.v[i])!=1 || tmp.v[i]>=sizes[i]) ok=false;
        fclose(f);
        if(ok) *this=tmp;
    }
    bool cycle(unsigned i) {
        Settings tmp=*this;
        tmp.v[i]=(tmp.v[i]+1)%sizes[i];
        mkdir("/var/opt/SpeedCam",0755);
        const char *path="/var/opt/SpeedCam/display.new";
        FILE *f=fopen(path,"w");
        if(!f) return false;
        for(int j=0;j<Count;j++) fprintf(f,"%u ",tmp.v[j]);
        bool ok=!ferror(f);
        if(fclose(f) || !ok || rename(path,file)) return false;
        *this=tmp;
        return true;
    }
};
enum { Joint=1, Stop, Sign, Text, Camera, Scale, Approach, Full, Take, Release, Normal, Warning, Near, Cross };
struct Request {
    unsigned stamp,kind;
    bool send(unsigned k) {
        stamp=scdiag::now();kind=k;
        FILE *f=fopen(testPath,"wb");
        if(!f) return false;
        unsigned record[]={stamp,k,stamp^k^0x53430600u};
        bool ok=fwrite(record,sizeof(record),1,f)==1;
        return !fclose(f) && ok;
    }
    unsigned read(unsigned now) {
        FILE *f=fopen(testPath,"r");
        if(!f) return 0;
        unsigned record[3]={};
        bool ok=fread(record,sizeof(record),1,f)==1;
        stamp=record[0];kind=record[1];
        ok=ok && record[2]==(stamp^kind^0x53430600u);
        fclose(f);
        return ok && now-stamp<15000 && kind>=Joint && kind<=Cross && kind!=Stop && kind!=Release ? kind:0;
    }
};
}
