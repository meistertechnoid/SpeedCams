#pragma once
#include "osd.hpp"
#include "../rhmiapp/overlay_safety.hpp"
namespace display {
struct Drive {
    int gear,condition,raw;
    unsigned stamp;
    Drive():gear(-1),condition(-1),raw(-1),stamp(0){}
    bool parked() const {return gear!=2 && condition!=2 && (gear==3 || (condition==0 && raw==0));}
    bool forward(unsigned now) const {return condition==1 && gear!=2 && gear!=3 && raw>=640 && now-stamp<2500;}
};
static void demo(Alert &a,int &speed,const Settings &o,int test,int second,int threshold) {
    const int limits[]={60,40,80,110},speeds[]={83,55,70,130},dist[]={350,100,500,1000};
    a=Alert();a.type=1+o.v[Type];a.limit=limits[o.v[Limit]];
    speed=speeds[o.v[Speed]];a.metres=dist[o.v[Distance]];
    if(a.metres>a.range) a.range=a.metres;
    if(test==Joint || test==Approach || test==Near || test==Cross) {
        a.metres=a.range*(15-second)/15;
        if(test==Joint || test==Cross)
            speed=a.limit+(second<3?-5:second<6?threshold:second<12?threshold+3:0);
    }
    if(test==Normal) speed=a.limit;
    if(test==Warning) speed=a.limit+threshold+3;
}
static int mask(const Settings &o,bool enabled,int test,bool warning) {
    if(test) {
        if(test>=Normal) return 0;
        if(test>=Sign && test<=Scale) return 1<<(test-Sign);
        return test==Approach?8:15;
    }
    if(!enabled || (o.v[OnlyOver] && !warning)) return 0;
    int m=0;
    for(int i=0;i<4;i++) if(!o.v[SignOff+i]) m|=1<<i;
    return m;
}
struct Outputs {
    Cluster cluster;
    Worker window;
    int lastTest,lastShown,lastBlock,lastBlockContext;
    unsigned rejected;
    Outputs():lastTest(-1),lastShown(-1),lastBlock(0),lastBlockContext(0),rejected(0){}
    void update(gps::Sample &s,Alert a,const Drive &d) {
        unsigned now=scdiag::now();
        Settings o={};o.load();
        Request req={};
        int test=req.read(now);
#ifndef SC_ROUTE_TEST
        if(test && (!d.parked() || (s.valid && s.kmh>3) || !s.linkUp)) {
            if(rejected!=req.stamp) scdiag::log("test blocked: stop vehicle or select P");
            rejected=req.stamp;
        }
        if(test && rejected==req.stamp) {test=0;s.blocked=1;}
#endif
        if(test!=lastTest) {scdiag::log("display test=%d",test);lastTest=test;}
        int threshold=prefs::thresholds[prefs::get(2)];
        if(test) {
            demo(a,s.kmh,o,test,(now-req.stamp)/1000,threshold);
            s.test=test;s.valid=1;s.stamp=now;s.disabled=0;
            s.warning=s.kmh>a.limit+threshold;
            s.course=-1;s.haveHeading=s.haveStatus=s.mode=0;
        } else if(!s.valid || s.disabled) {a=Alert();s.warning=0;}
        s.type=a.type;s.limit=a.limit;s.id=a.id;s.metres=a.metres;
        int bits=a.active()?mask(o,prefs::get(4)!=0,test,s.warning):0;
        unsigned groups=(bits&1?ElemSign:0)|(bits&2?ElemType|ElemDistance:0)|
                        (bits&4?ElemIcon:0)|(bits&8?ElemScale:0);
        cluster.update(a,groups,(test==Take || o.v[Priority])?ModePriority:ModeAdaptive);
        ClusterDiag cd=cluster.diagnostics();
        s.cwbState=cd.state;s.cwbWanted=cd.wanted;s.cwbMask=cd.mask;s.cwbPriority=cd.priority;
        s.cwbShared=cd.shared;s.cwbBorrowed=cd.borrowed;s.cwbResult=cd.result;
        s.cwbFree=cd.freeMask;s.cwbOccupied=cd.occupied;s.cwbUnknown=cd.unknown;
        s.cwbBatches=cd.batchesDone;s.cwbAnswers=cd.answers;s.cwbErrors=cd.errors;
        s.cwbTimeouts=cd.timeouts;s.cwbRefused=cd.refused;
        bool want=test?(test==Joint || test>=Normal):
            (a.active() && o.v[Overlay] && (o.v[Everywhere] || s.warning) && d.forward(now) && s.linkUp);
#ifndef SC_ROUTE_TEST
        int block=0,blockContext=0;
        if(want) {
            safety::State safe;
            if(d.gear==2 || d.condition==2) block=1;           // reverse
            else if(!safety::read(safe,now)) block=3;          // plugin safety state unavailable/stale
            else if(safe.blocked) {block=2;blockContext=safe.context;}
        }
        if(block!=lastBlock || blockContext!=lastBlockContext) {
            if(block) scdiag::log("CID blocked reason=%d context=%d",block,blockContext);
            lastBlock=block;lastBlockContext=blockContext;
        }
        if(block) want=false;
#endif
#ifdef SC_ROUTE_TEST
        int shown=0;
        if(want) {
            Raster r=pill(a,s.kmh,s.warning,o);
            shown=2;
            if(test && lastShown!=2) {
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
    void close() {window.close();cluster.close();}
};
}
