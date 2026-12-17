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
class Cluster {
    HudTerminal port;
    Panel panel;
    unsigned epoch;
    int previous;
    bool started;
    bool borrowed;
public:
    Cluster():port(config()),epoch(0),previous(-1),started(false),borrowed(false){}
    bool attach(nbt::most::Client &c) {return port.attach(c);}
    void start() {started=port.start();scdiag::log("6WB thread=%d",started);}
    void update(const Alert &a,int mask,bool priority) {
#ifdef SC_ROUTE_TEST
        Panel next=panel;
        Batch b("test");
        next.render(b,a,mask);
        if(!b.calls.empty()) scdiag::log("6WB simulated mask=%d calls=%u segments=%d",mask,unsigned(b.calls.size()),next.count);
        panel=next;
#else
        if(!started) return;
        Status state=port.status();
        if(state==kNavActive && mask && priority && port.claim()) state=port.status();
        unsigned fields=0;
        if(state==kNavActive || borrowed) {
            unsigned wanted=mask;
            if(panel.sign) wanted|=1;
            if(!panel.text.empty()) wanted|=2;
            if(panel.icon) wanted|=4;
            if(panel.bars) wanted|=8;
            fields=port.borrow(wanted);
            state=port.status();
            if(fields) mask&=fields;
            if(borrowed && !fields && state==kReady) panel=Panel();
            borrowed=fields!=0;
        }
        int key=state*64+mask*4+(priority?2:0)+borrowed;
        if(previous!=key) {
            scdiag::log("6WB state=%s mask=%d priority=%d shared=%u",statusName(state),mask,priority,fields);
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
