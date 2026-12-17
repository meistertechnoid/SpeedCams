// SpeedCam 6WB drawing, based on nbt-aad 6wb_display.cpp.
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "cluster/6wb/6wb_camera_sign.hpp"
#include "cluster/6wb/6wb_camera_picture.hpp"
#include "../rhmiapp/display.hpp"
namespace display {
using namespace nbt::hudterm;
using nbt::cameras::Alert;
static Config config() {
    Config c;
    const int handles[]={0x17,0x1a,0x1f,0x20,0x23,0x24};
    for(unsigned i=0;i<6;i++) c.handles.allow(handles[i]);
    c.handles.allowBitmap(0x18);
    c.navFrame=0x17;
    c.maxBatch=128;
    return c;
}
static void visible(Batch &b,int id,bool on,bool wait=false) {
    b.add(kSetVisibility,setVisibility(id,on),wait);
}
static void layer(Batch &b,int &shown,int first,const Picture &p) {
    int id=shown==first?first+1:first;
    if(!shown) visible(b,id,false);
    b.add(kRemoveAllItems,removeAllItems(id));
    int color=-1;
    for(size_t i=0;i<p.size();i++) {
        const Item &e=p[i];
        if(color!=e.colour) {
            color=e.colour;
            b.add(kSetFillColor,setFillColor(id,color));
        }
        b.add(kAddPolygon,addPolygon(id,i,e.poly.type,e.poly.pts));
    }
    if(shown) b.add(kSwitchVisibility,switchVisibility(shown,id),true);
    else visible(b,id,true,true);
    shown=id;
}
static int segments(const Alert &a) {
    return a.range>0 && a.metres>0?std::min(20,1+(a.metres-1)*20/a.range):0;
}
static Picture scale(int n) {
    Picture p;
    int color=n<=4?6:n<=8?8:n<=12?11:4;
    for(int i=0;i<20;i++) wb::cameraRect(p,2+14*i,11,11,18,i<n?color:3);
    return p;
}
struct Panel {
    int sign,icon,bars,count,shape;
    std::string text;
    Panel():sign(0),icon(0),bars(0),count(-1),shape(0){}
    bool active() const { return sign || icon || bars || !text.empty(); }
    void render(Batch &b,const Alert &a,int mask,bool shared=false) {
        const bool was=active();
        int limit=(mask&1)?a.limit:0;
        if(sign!=limit) {
            if(sign) visible(b,0x18,false);
            if(limit) {
                b.add(kRemoveAllItems,removeAllItems(0x18),true,true);
                uint8_t id=0;
                wb::addShieldBitmap(b,0x18,wb::cameraSignBitmap(limit,42),0,42,id,0,2);
                visible(b,0x18,true,true);
            }
            sign=limit;
        }
        const char *names[]={"Камера","Стац.","Свет.","Красн.","Средн.","Моб."};
        char s[64]="";
        if(mask&2) snprintf(s,sizeof(s),"%s %d м",names[a.type>=1 && a.type<=5?a.type:0],a.metres);
        if(text!=s) {
            b.add(kTextareaSetText,setText(0x1a,s));
            if(text.empty() || !*s) visible(b,0x1a,*s!=0);
            text=s;
        }
        int type=(mask&4)?(a.rear?-a.type:a.type):0;
        if(type!=shape) {
            if(type) layer(b,icon,0x1f,wb::cameraPicture(a.type,a.rear));
            else {visible(b,icon,false);icon=0;}
            shape=type;
        }
        int n=(mask&8)?segments(a):-1;
        if(count!=n) {
            if(n>=0) layer(b,bars,0x23,scale(n));
            else {visible(b,bars,false);bars=0;}
            count=n;
        }
        if(!shared && was!=active()) visible(b,0x17,active(),true);
    }
};
struct ClusterDiag {
    unsigned state,wanted,mask,priority,shared,borrowed,result;
    unsigned freeMask,occupied,unknown;
    unsigned batchesDone,batchesDropped,calls,answers,timeouts,errors,refused;
    ClusterDiag():state(0),wanted(0),mask(0),priority(0),shared(0),borrowed(0),result(255),
        freeMask(0),occupied(0),unknown(0),batchesDone(0),batchesDropped(0),calls(0),answers(0),
        timeouts(0),errors(0),refused(0){}
};
class Cluster {
    HudTerminal port;
    Panel panel;
    unsigned epoch;
    int previous;
    bool started;
    bool borrowed;
    ClusterDiag diagState;
public:
    Cluster():port(config()),epoch(0),previous(-1),started(false),borrowed(false){}
    bool attach(nbt::most::Client &c) {return port.attach(c);}
    void start() {started=port.start();scdiag::log("6WB thread=%d",started);}
    ClusterDiag diagnostics() const {return diagState;}
    void update(const Alert &a,int mask,bool priority) {
#ifdef SC_ROUTE_TEST
        Panel next=panel;
        Batch b("test");
        next.render(b,a,mask);
        diagState.wanted=mask;
        diagState.mask=mask;
        diagState.priority=priority?1:0;
        diagState.freeMask=mask;
        diagState.occupied=0;
        diagState.unknown=0;
        diagState.result=b.calls.empty()?255:0;
        if(!b.calls.empty()) scdiag::log("6WB simulated mask=%d calls=%u segments=%d",mask,unsigned(b.calls.size()),next.count);
        panel=next;
#else
        unsigned wanted=mask;
        diagState.wanted=wanted;
        diagState.priority=priority?1:0;
        if(!started) {
            diagState.state=0;diagState.mask=0;diagState.shared=0;diagState.borrowed=0;
            diagState.freeMask=0;diagState.occupied=0;diagState.unknown=wanted;
            return;
        }
        Status state=port.status();
        if(state==kNavActive && mask && priority && port.claim()) state=port.status();
        unsigned fields=0;
        if(state==kNavActive || borrowed) {
            unsigned wantedBorrow=mask;
            if(panel.sign) wantedBorrow|=1;
            if(!panel.text.empty()) wantedBorrow|=2;
            if(panel.icon) wantedBorrow|=4;
            if(panel.bars) wantedBorrow|=8;
            fields=port.borrow(wantedBorrow);
            state=port.status();
            if(fields) mask&=fields;
            if(borrowed && !fields && state==kReady) panel=Panel();
            borrowed=fields!=0;
        }
        diagState.state=(unsigned)state;
        diagState.mask=(unsigned)mask;
        diagState.shared=fields;
        diagState.borrowed=borrowed?1:0;
        if(state==kReady) {
            diagState.freeMask=borrowed?fields:wanted;
            diagState.occupied=wanted & ~diagState.freeMask;
            diagState.unknown=0;
        } else if(state==kNavActive) {
            diagState.freeMask=fields;
            diagState.occupied=wanted & ~fields;
            diagState.unknown=0;
        } else {
            diagState.freeMask=0;
            diagState.occupied=0;
            diagState.unknown=wanted;
        }
        TerminalStats st=port.stats();
        diagState.batchesDone=st.batchesDone;
        diagState.batchesDropped=st.batchesDropped;
        diagState.calls=st.calls;
        diagState.answers=st.answers;
        diagState.timeouts=st.timeouts;
        diagState.errors=st.errors;
        diagState.refused=st.refused;
        int key=state*64+mask*4+(priority?2:0)+borrowed;
        if(previous!=key) {
            scdiag::log("6WB state=%s mask=%d priority=%d shared=%u free=%u occupied=%u unknown=%u",
                        statusName(state),mask,priority,fields,diagState.freeMask,diagState.occupied,diagState.unknown);
            previous=key;
        }
        if(state!=kReady || epoch!=port.epoch()) {
            panel=Panel();epoch=port.epoch();
            if(state!=kReady) return;
        }
        if(!panel.active() && !mask) return;
        if(!port.waitIdle(1)) return;
        Batch b("SpeedCam");
        Panel next=panel;
        next.render(b,a,mask,borrowed);
        if(b.calls.empty()) return;
        SubmitResult r=port.submit(b);
        diagState.result=(unsigned)r;
        if(r==kQueued || r==kMerged || r==kReplaced) panel=next;
        scdiag::log("6WB mask=%d calls=%u result=%s",mask,unsigned(b.calls.size()),submitResultName(r));
#endif
    }
    void close() {
        if(!started) return;
        port.waitIdle(1500);
        update(Alert(),0,false);
        port.waitIdle(1500);
        port.stop();
    }
};
}
