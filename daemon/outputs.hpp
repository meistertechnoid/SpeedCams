#pragma once
#include "osd.hpp"
#include "../rhmiapp/overlay_safety.hpp"
#include "hud/hud_runtime.hpp"
namespace display {
struct Drive {
    int gear,condition,raw,brake;
    unsigned stamp,gearMs,conditionMs,brakeMs;
    bool fromCds,cdsPark,seenSpeed;
    Drive():gear(-1),condition(-1),raw(-1),brake(-1),stamp(0),gearMs(0),conditionMs(0),brakeMs(0),fromCds(false),cdsPark(false),seenSpeed(false){}
    void onStatus(unsigned fkt,const unsigned char *data,unsigned len,unsigned rxMs) {
        if(!data || !len) return;
        if(fkt==0x228) {gear=data[0];gearMs=rxMs;}
        else if(fkt==0x626) {condition=data[0];conditionMs=rxMs;}
        else if(fkt==0xCB5) {brake=data[0];brakeMs=rxMs;}          // parking brake: 2 on, 1 off (car capture)
        else if(fkt==0x621 && len>=2) {
            seenSpeed=true;
            int v=(data[0]<<8)|data[1];
            raw=v==65535?-1:v;                      // 1/64 km/h, 0xFFFF invalid
            stamp=rxMs;
        }
    }
    // Resolve only the snapshot. MOST events win until stale, CDS is change-driven
    // and published with the live HMI heartbeat. Conflicts never grant permission.
    void resolve(unsigned now,int cds) {
        cdsPark=cds==3;
        if(now-stamp>=2500) raw=-1;
        if(now-conditionMs>=2500) condition=-1;
        if(now-brakeMs>=5000) brake=-1;
        if(now-gearMs>=5000 || gear<1 || gear>12) gear=-1;
        if(cds<1 || cds>12) return;
        if(gear<0) { gear=cds;fromCds=true; }
        else if(gear!=cds && (gear<=3 || cds<=3)) gear=-2;
    }
    bool parked() const {
        if(raw>0 || gear==-2 || gear==2 || condition==2) return false;
        // Before the first 0x621, only an explicit live CDS Park indication can
        // confirm parking. An invalid/stale speed after reception is not zero.
        if(raw<0) return !seenSpeed && cdsPark && gear==3 && (condition<0 || condition==0);
        if(gear==3) return true;
        return (gear<0 || gear==1) && brake==2 && condition!=1 && condition!=3;
    }
    bool forward(unsigned now) const {
        return gear>=4 && gear<=12 && condition!=2 && brake!=2 &&
               raw>=640 && now-stamp<2500;
    }
    int kmhFromRaw() const { return raw>=0 ? (raw+32)/64 : -1; }   // 1/64 km/h, rounded
};
static int mask(const Settings &o,bool enabled,bool warning) {
    if(!enabled || (o.v[OnlyOver] && !warning)) return 0;
    int m=ElemAll;
    if(o.v[SignOff]) m&=~ElemSign;
    if(o.v[TypeOff]) m&=~ElemType;
    if(o.v[DistanceOff]) m&=~ElemDistance;
    if(o.v[CameraOff]) m&=~ElemIcon;
    if(o.v[ScaleOff]) m&=~ElemScale;
    return m;
}
struct Outputs {
    hud::Runtime hud;
    Cluster cluster;
    Worker window;
    int lastShown,lastBlock,lastBlockContext;
    Settings options;
    unsigned optionsStamp;
    bool optionsLoaded;
    bool warningOverlay_;
    Outputs():hud(),cluster(display::config(),&hud.term0()),lastShown(-1),lastBlock(0),lastBlockContext(0),
               optionsStamp(0),optionsLoaded(false),warningOverlay_(false){}
    bool attach(nbt::most::Client &c) { return hud.attach(c); }
    bool start() { const bool ok=hud.start(); cluster.start(); return ok; }
    bool warningOverlay() const { return warningOverlay_; }
    void update(gps::Sample &s,Alert a,const Drive &d) {
        unsigned now=scdiag::now();
        if(!optionsLoaded || now-optionsStamp>=1000) {
            options.load();
            optionsStamp=now;
            optionsLoaded=true;
        }
        const Settings &o=options;
        s.test=0;
#ifndef SC_ROUTE_TEST
        s.blocked=0;
#endif
        if(!s.valid || s.disabled) {a=Alert();s.warning=0;}
        s.type=a.type;s.limit=a.limit;s.id=a.id;s.metres=a.metres;
        int bits=a.active()?mask(o,prefs::get(4)!=0,s.warning):0;
        hud.update(a,bits,o,prefs::get(4)!=0,cluster,now,s.warning);
        ClusterDiag cd=cluster.diagnostics();
        s.cwbState=cd.state;s.cwbWanted=cd.wanted;s.cwbMask=cd.mask;s.cwbPriority=cd.priority;
        s.cwbMode=cd.mode;s.cwbAvailable=cd.available;s.cwbChosen=cd.chosen;s.cwbSkip=cd.skip;s.cwbReason=cd.reason;
        for(unsigned i=0;i<6;i++) s.cwbField[i]=cd.field[i];
        s.cwbShared=cd.shared;s.cwbBorrowed=cd.borrowed;s.cwbResult=cd.result;
        s.cwbFree=cd.freeMask;s.cwbOccupied=cd.occupied;s.cwbUnknown=cd.unknown;
        s.cwbBatches=cd.batchesDone;s.cwbAnswers=cd.answers;s.cwbErrors=cd.errors;
        s.cwbTimeouts=cd.timeouts;s.cwbRefused=cd.refused;
        bool want=a.active() && o.v[Overlay] && (o.v[Everywhere] || s.warning) &&
                   d.forward(now) && s.linkUp;
#ifndef SC_ROUTE_TEST
        int block=0,blockContext=0;
        if(want) {
            safety::State safe;
            const bool safeRead=safety::read(safe,now) || safety::read(safe,scdiag::now());
            if(d.gear==2 || d.condition==2) block=1;           // reverse
            else if(!safeRead || !safe.ready) block=3;         // unavailable/stale/not ready
            else if(safe.blocked) {block=2;blockContext=safe.context;}
        }
        if(block!=lastBlock || blockContext!=lastBlockContext) {
            if(block) scdiag::log("CID blocked reason=%d context=%d",block,blockContext);
            lastBlock=block;lastBlockContext=blockContext;
        }
        if(block) want=false;
#endif
        warningOverlay_ = want && s.warning;
#ifdef SC_ROUTE_TEST
        int shown=0;
        if(want) {
            Raster r=overlay(a,s.kmh,s.warning,o,1280,480);
            shown=2;
            if(lastShown!=2) {
                FILE *fp=fopen("/var/opt/SpeedCam/umassTest/pill.argb","wb");
                if(fp) {fwrite(&r.pixels[0],4,r.pixels.size(),fp);fclose(fp);}
            }
        }
        if(lastShown!=shown) {scdiag::log("CID result=%d",shown);lastShown=shown;}
        s.cidResult=shown?shown:0;s.cidReason=shown?scdiag::CID_SHOWN:scdiag::CID_HIDDEN;
        s.cidOrderCount=0;s.cidBlock=0;s.cidBlockContext=0;
#else
        window.push(want,a,s.kmh,s.warning,o);
        int cidResult=0;unsigned cidReason=scdiag::CID_HIDDEN,cidOrderCount=0;int cidOrder[4]={0,0,0,0};
        window.diagnostics(cidResult,cidReason,cidOrder,cidOrderCount);
        s.cidResult=cidResult;s.cidReason=cidReason;s.cidOrderCount=cidOrderCount;
        for(unsigned i=0;i<cidOrderCount && i<3;i++) s.cidOrder[i]=(unsigned)cidOrder[i];
        s.cidBlock=(unsigned)block;s.cidBlockContext=(unsigned)blockContext;
        if(block) {s.cidResult=0;s.cidReason=scdiag::CID_BLOCKED;}
#endif
    }
    void close() {cluster.close();hud.close(cluster);window.close();}
};
}
