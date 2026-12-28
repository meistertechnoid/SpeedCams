// SpeedCam 6WB drawing, based on nbt-aad 6wb_display.cpp.
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "cluster/6wb/6wb_camera_sign.hpp"
#include "cluster/6wb/6wb_camera_picture.hpp"
#include "cluster/6wb/6wb_camera_text.hpp"
#include "radarbase_cluster_icons.hpp"
#include "../rhmiapp/display.hpp"
#include <stdlib.h>
#include <vector>
namespace display {
using namespace nbt::hudterm;
using nbt::cameras::Alert;
static Config config() {
    Config c;
    // Fields SpeedCam draws plus the standard navigation fields hidden on a priority takeover.
    const int handles[]={0x17,0x1a,0x1b,0x1c,0x1d,0x1e,0x1f,0x20,0x23,0x24,0x35};
    for(unsigned i=0;i<sizeof(handles)/sizeof(handles[0]);i++) c.handles.allow(handles[i]);
    c.handles.allowBitmap(0x18);
    c.handles.allow(0x19);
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
static const int ScaleSegments=10;
static int segments(const Alert &a) {
    return a.range>0 && a.metres>0?std::min(ScaleSegments,1+(a.metres-1)*ScaleSegments/a.range):0;
}
static Picture scale(int n) {
    Picture p;
    for(int i=0;i<ScaleSegments;i++) wb::cameraRect(p,4+27*i,8,22,24,i<n?11:3);
    return p;
}
// Fallback for an unknown kind: fit the classic camera drawing into the same
// 150 x 150 centre square used by the RadarBase vector icons.
static Picture fittedCameraPicture(int type,bool rear) {
    Picture source=wb::cameraPicture(type,rear);
    Picture out;
    for(size_t i=0;i<source.size();++i) {
        Item item=source[i];
        for(size_t j=0;j<item.poly.pts.size();++j) {
            const Point src=item.poly.pts[j];
            item.poly.pts[j]=shapes::pt(62+int(src.x)*96/220,50+int(src.y)*57/130);
        }
        out.push_back(item);
    }
    return out;
}
struct TextField {
    std::string text;
    bool valid,shown;
    TextField():valid(false),shown(false){}
    void reset() {text.clear();valid=false;shown=false;}
    void apply(Batch &b,int handle,const char *value) {
        const bool want=value && *value;
        const char *next=want?value:"";
        if(!valid) {
            if(want) {b.add(kTextareaSetText,setText(handle,next));text=next;}
            valid=true;
        } else if(text!=next) {
            b.add(kTextareaSetText,setText(handle,next));
            text=next;
        }
        if(shown!=want) {
            visible(b,handle,want);
            shown=want;
        }
    }
};
struct Panel {
    int sign,icon,bars,count,shape;
    TextField typeText,distanceText,unitText;
    wb::CameraTypeText typeWindow;
    Panel():sign(0),icon(0),bars(0),count(-1),shape(0){}
    bool hasText() const {return !typeText.text.empty() || !distanceText.text.empty() || !unitText.text.empty();}
    bool active() const { return sign || icon || bars || hasText(); }
    static bool sameText(const TextField &a,const TextField &b) {
        return a.text==b.text && a.valid==b.valid && a.shown==b.shown;
    }
    void copyGroup(const Panel &src,unsigned fields) {
        if(fields&ElemSign) sign=src.sign;
        if(fields&ElemType) typeText=src.typeText;
        if(fields&ElemDistance) {distanceText=src.distanceText; unitText=src.unitText;}
        if(fields&ElemIcon) {icon=src.icon; shape=src.shape;}
        if(fields&ElemScale) {bars=src.bars; count=src.count;}
    }
    bool sameGroup(const Panel &o,unsigned fields) const {
        if((fields&ElemSign) && sign!=o.sign) return false;
        if((fields&ElemType) && !sameText(typeText,o.typeText)) return false;
        if((fields&ElemDistance) && (!sameText(distanceText,o.distanceText) || !sameText(unitText,o.unitText))) return false;
        if((fields&ElemIcon) && (icon!=o.icon || shape!=o.shape)) return false;
        if((fields&ElemScale) && (bars!=o.bars || count!=o.count)) return false;
        return true;
    }
    // Forget fields without touching the cluster (the field was yielded to
    // another sender or we no longer own it). Never erases foreign data.
    void relinquish(unsigned fields) {
        if(fields&ElemSign) sign=0;
        if(fields&ElemType) {typeText.reset();typeWindow.reset();}
        if(fields&ElemDistance) {distanceText.reset();unitText.reset();}
        if(fields&ElemIcon) {icon=0;shape=0;}
        if(fields&ElemScale) {bars=0;count=-1;}
    }
    void invalidate(unsigned fields) {
        if(fields&ElemSign) sign=0;
        if(fields&ElemType) {typeText.reset();typeWindow.reset();}
        if(fields&ElemIcon) {icon=0;shape=0;}
        if(fields&ElemScale) {bars=0;count=-1;}
        if(fields&(ElemDistance|32)) {distanceText.reset();unitText.reset();}
    }
    void render(Batch &b,const Alert &a,unsigned mask,bool shared=false,
                bool typeScroll=false,double nowSeconds=0.0) {
        (void)shared;
        const int limit=(mask&ElemSign && a.limit>0)?a.limit:0;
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
        // 0x1A carries only the full camera type name; optionally scrolled in
        // the native text field. The distance pair is 0x1B+0x1C; 0x35 is never
        // written as text and stays untouched/cleared only by an explicit
        // unconfirmed-reserve test.
        const char *fullType = (mask&ElemType)?nbt::cameras::kindRu(a.type):"";
        const std::string shownType = typeWindow.view(fullType, typeScroll && (mask&ElemType), nowSeconds);
        typeText.apply(b,0x1a,shownType.c_str());
        char distance[24]="";
        if(mask&ElemDistance) snprintf(distance,sizeof(distance),"%d",a.metres);
        distanceText.apply(b,0x1b,distance);
        unitText.apply(b,0x1c,(mask&ElemDistance)?"м":"");
        int type=(mask&ElemIcon)?(a.rear?-a.type:a.type):0;
        if(type!=shape) {
            if(type) {
                Picture picture;
                const int iconType=nbt::cameras::kindIsAverageGroup(a.type)?
                    nbt::cameras::KindSection:a.type;
                if(!wb::clusterIcon(iconType,picture)) picture=fittedCameraPicture(a.type,a.rear);
                layer(b,icon,0x1f,picture);
            } else {visible(b,icon,false);icon=0;}
            shape=type;
        }
        int n=(mask&ElemScale)?segments(a):-1;
        if(count!=n) {
            if(n>=0) layer(b,bars,0x23,scale(n));
            else {visible(b,bars,false);bars=0;}
            count=n;
        }
    }
};
struct ClusterDiag {
    unsigned state,wanted,mask,priority,shared,borrowed,result;
    unsigned freeMask,occupied,unknown;
    unsigned mode,available,chosen,skip,reason;
    unsigned field[6];
    unsigned batchesDone,batchesDropped,calls,answers,timeouts,errors,refused;
    ClusterDiag():state(0),wanted(0),mask(0),priority(0),shared(0),borrowed(0),result(255),
        freeMask(0),occupied(0),unknown(0),mode(ModeAdaptive),available(0),chosen(0),skip(0),reason(0),
        batchesDone(0),batchesDropped(0),calls(0),answers(0),timeouts(0),errors(0),refused(0){
        for(unsigned i=0;i<6;i++) field[i]=0;
    }
};
template<class PortT>
class ClusterT {
    struct PendingUpdate {
        bool active;
        uint32_t id, alertId, groupEpoch;
        Panel snapshot;
        PendingUpdate() : active(false), id(0), alertId(0), groupEpoch(0) {}
    };
    struct RetryBlock {
        bool active;
        Panel panel;
        uint32_t alertId, groupEpoch;
        int status;
        RetryBlock() : active(false), alertId(0), groupEpoch(0), status(0) {}
    };
    void processEvents(const TerminalSnapshot &snap) {
        for (size_t i=0;i<snap.events.size();++i) {
            const GroupEvent &ev=snap.events[i];
            if (ev.seq<=lastEventSeq) continue;
            lastEventSeq=ev.seq;
            int gi=fieldGroupIndex(ev.group&0x1Fu);
            if (gi<0) continue;
            const unsigned bit=1u<<gi;
            PendingUpdate &p=pending[gi];
            if (!p.active || p.id!=ev.updateId) continue;
            if (p.alertId!=ev.alertId) { p.active=false; continue; }
            p.active=false;
            if (ev.result==kGroupResultConfirmed) {
                confirmedPanel.copyGroup(p.snapshot,bit);
                retry[gi].active=false;
                scdiag::log("6WB confirm group=0x%02X update=%u alert=%u",bit,(unsigned)ev.updateId,(unsigned)ev.alertId);
            } else {
                panel.copyGroup(confirmedPanel,bit);
                retry[gi].active=true;
                retry[gi].panel=p.snapshot;
                retry[gi].alertId=p.alertId;
                retry[gi].groupEpoch=p.groupEpoch;
                retry[gi].status=(int)snap.status;
                scdiag::log("6WB update fail group=0x%02X update=%u result=%u alert=%u",
                            bit,(unsigned)ev.updateId,(unsigned)ev.result,(unsigned)ev.alertId);
            }
        }
    }
    static unsigned callGroup(const Call &c) {
        unsigned g=elementBitForHandle(c.handle());
        if(c.fkt==kSwitchVisibility) g|=elementBitForHandle(c.handle2());
        return g&0x1Fu;
    }
    bool assignUpdateIds(Batch &b,const Panel &desired,uint32_t alertId,const TerminalSnapshot &snap) {
        unsigned groups=0;
        for (size_t i=0;i<b.calls.size();++i) groups|=callGroup(b.calls[i]);
        bool any=false;
        for (unsigned bit=1;bit<=ElemScale;bit<<=1) {
            if (!(groups&bit)) continue;
            int gi=fieldGroupIndex(bit);
            if (gi<0) continue;
            const uint32_t id=++nextUpdateId;
            for (size_t i=0;i<b.calls.size();++i)
                if (callGroup(b.calls[i])&bit) b.calls[i].updateId=id;
            pending[gi].active=true;
            pending[gi].id=id;
            pending[gi].alertId=alertId;
            pending[gi].groupEpoch=snap.groupEpoch[gi];
            pending[gi].snapshot=desired;
            retry[gi].active=false;
            any=true;
        }
        return any;
    }
    void clearPendingGroups(unsigned groups) {
        for (int gi=0;gi<5;++gi) if (groups&(1u<<gi)) pending[gi].active=false;
    }
    void blockRetryGroups(unsigned groups,const Panel &desired,uint32_t alertId,const TerminalSnapshot &snap) {
        for (int gi=0;gi<5;++gi) {
            if (!(groups&(1u<<gi))) continue;
            retry[gi].active=true;
            retry[gi].panel=desired;
            retry[gi].alertId=alertId;
            retry[gi].groupEpoch=snap.groupEpoch[gi];
            retry[gi].status=(int)snap.status;
        }
    }
public:
    PortT port;
private:
    PortT* extPort;
    PortT& portRef() { return extPort ? *extPort : port; }
    const PortT& portRef() const { return extPort ? *extPort : port; }
    Panel panel;
    Panel confirmedPanel;
    unsigned epoch;
    int previous;
    bool started;
    bool frameRequested;
    bool frameConfirmed;
    unsigned lastNavMsgs;
    bool haveStats;
    unsigned lastBatchesDone,lastCalls,lastAnswers,lastErrors,lastTimeouts,lastRefused,lastDropped;
    unsigned lastOverwriteLogMs,lastOverwriteMask;
    uint32_t lastConnectionEpoch;
    uint32_t lastGroupEpoch[5];
    uint32_t lastAlertId;
    int lastMode;
    unsigned releaseAttempted;
    PendingUpdate pending[5];
    RetryBlock retry[5];
    uint32_t nextUpdateId;
    uint32_t lastEventSeq;
    bool haveGroupEpoch[5];
    struct ReleaseTask { uint32_t serial; unsigned group; };
    std::vector<ReleaseTask> tasks;
    ClusterDiag diagState;
    static unsigned panelElements(const Panel &p) {
        unsigned e=0;
        if(p.sign) e|=ElemSign;
        if(!p.typeText.text.empty()) e|=ElemType;
        if(!p.distanceText.text.empty() || !p.unitText.text.empty()) e|=ElemDistance;
        if(p.icon) e|=ElemIcon;
        if(p.bars) e|=ElemScale;
        return e;
    }
    static unsigned packField(const FieldState &f) {
        return (f.visible&3u)|((f.owner&3u)<<2)|((f.preparing&1u)<<4)|
               ((f.role&7u)<<5)|((f.stage&7u)<<8)|((f.conflict&1u)<<11)|
               ((f.preparingOwner&3u)<<12)|((f.indirectBlocked&1u)<<14);
    }
    void snapshotFields() {
        const FieldState sign=portRef().fieldState(0x18);
        diagState.field[0]=packField(sign.role||sign.owner||sign.visible?sign:portRef().fieldState(0x19));
        diagState.field[1]=packField(portRef().fieldState(0x1a));
        const FieldState d1=portRef().fieldState(0x1b);
        diagState.field[2]=packField(d1.role||d1.owner||d1.visible?d1:portRef().fieldState(0x1c));
        const FieldState i1=portRef().fieldState(0x1f), i2=portRef().fieldState(0x20);
        FieldState icon=i1;
        if((i2.owner==kOwnerSpeedCam || i2.preparing || i2.visible==2) &&
           !(i1.owner==kOwnerSpeedCam && i1.visible==2)) icon=i2;
        diagState.field[3]=packField(icon);
        const FieldState s1=portRef().fieldState(0x23), s2=portRef().fieldState(0x24);
        FieldState scale=s1;
        if((s2.owner==kOwnerSpeedCam || s2.preparing || s2.visible==2) &&
           !(s1.owner==kOwnerSpeedCam && s1.visible==2)) scale=s2;
        diagState.field[4]=packField(scale);
        diagState.field[5]=packField(portRef().fieldState(0x17));
    }
    void fillStats() {
        TerminalStats st=portRef().stats();
        diagState.batchesDone=st.batchesDone;
        diagState.batchesDropped=st.batchesDropped;
        diagState.calls=st.calls;
        diagState.answers=st.answers;
        diagState.timeouts=st.timeouts;
        diagState.errors=st.errors;
        diagState.refused=st.refused;
        if(!haveStats) {
            haveStats=true;
            lastBatchesDone=st.batchesDone;lastCalls=st.calls;lastAnswers=st.answers;
            lastErrors=st.errors;lastTimeouts=st.timeouts;lastRefused=st.refused;lastDropped=st.batchesDropped;
        } else if(st.batchesDone!=lastBatchesDone || st.errors!=lastErrors || st.timeouts!=lastTimeouts ||
                  st.refused!=lastRefused || st.batchesDropped!=lastDropped) {
            scdiag::log("6WB stats batches=%u done=%u dropped=%u calls=%u answers=%u errors=%u timeouts=%u refused=%u "
                        "conflicts=%u accessRefused=%u ambiguous=%u clear ack=%u refused=%u ambiguous=%u timeout=%u linkLost=%u cancelled=%u",
                        st.batches-st.batchesDone,st.batchesDone,st.batchesDropped,st.calls,st.answers,
                        st.errors,st.timeouts,st.refused,st.navCommands,st.accessRefused,st.ambiguous,
                        st.releaseAck,st.releaseRefused,st.releaseAmbiguous,st.releaseTimeout,
                        st.releaseLinkLost,st.releaseCancelled);
            lastBatchesDone=st.batchesDone;lastCalls=st.calls;lastAnswers=st.answers;
            lastErrors=st.errors;lastTimeouts=st.timeouts;lastRefused=st.refused;lastDropped=st.batchesDropped;
        }
    }
    static unsigned groupBit(unsigned index) { return 1u << index; }
    unsigned fieldOwnerMask(unsigned handles, unsigned *outMask=0) const {
        unsigned m=0;
        for (unsigned bit=1; bit<=ElemScale; bit<<=1) {
            const uint16_t pair[5][2]={{0x18,0x19},{0x1a,0x1a},{0x1b,0x1c},{0x1f,0x20},{0x23,0x24}};
            int idx=0; for (unsigned i=0;i<5;i++) if ((1u<<i)==bit) idx=(int)i;
            bool own=false;
            for (unsigned k=0;k<2;k++) {
                const uint16_t h=pair[idx][k];
                if (k==1 && h==pair[idx][0]) break;
                if (portRef().fieldState(h).owner==kOwnerSpeedCam) own=true;
            }
            if (own) m|=bit;
        }
        if (outMask) *outMask=m;
        return m;
    }
    void diagnosticsBase(Status state,unsigned wanted,int mode,unsigned available,unsigned chosen,
                         unsigned skipped,unsigned reasons,const TerminalSnapshot &snap) {
        diagState.state=(unsigned)state;
        diagState.wanted=wanted;
        diagState.mode=unsigned(mode);
        diagState.priority=mode==ModePriority?1:0;
        diagState.mask=chosen;
        diagState.chosen=chosen;
        diagState.skip=skipped;
        diagState.reason=reasons;
        diagState.available=available;
        diagState.shared=snap.sharedMask;
        diagState.borrowed=snap.sharedMask?1:0;
        diagState.freeMask=snap.sharedMask|snap.ownedMask;
        diagState.occupied=(wanted & ~(snap.sharedMask|snap.ownedMask)) & ElemAll;
        diagState.unknown=snap.unknownMask;
        fillStats();
        snapshotFields();
    }
    void logFrame(unsigned action) {
        (void)action;
    }
    void pollTasks(uint32_t now) {
        for (size_t i = tasks.size(); i > 0; --i) {
            ReleaseTask t = tasks[i-1];
            uint8_t result = kClearNone; uint32_t amb = 0;
            bool done = portRef().releaseResult(t.serial, result, amb);
            if (!done) continue;
            if (result != kClearQueueEmpty && result != kClearAck)
                scdiag::log("6WB clear group=0x%02X serial=%u result=%s ambiguous=%u",
                            t.group, t.serial, clearResultName((ClearResult)result), amb);
            tasks.erase(tasks.begin() + (i - 1));
        }
        (void)now;
    }
    bool taskActive(unsigned group) const {
        for (size_t i=0;i<tasks.size();++i) if (tasks[i].group & group) return true;
        return false;
    }
    // Build clear calls for every address SpeedCam still owns in one group.
    // The Core release filter checks ownership again before every send.
    Batch buildClear(unsigned group, const Alert &a, bool *any) {
        Batch b("SpeedCam clear");
        b.full = false;
        b.slot = kSlotMain;
        bool have=false;
        const uint16_t pair[5][2]={{0x18,0x19},{0x1a,0x1a},{0x1b,0x1c},{0x1f,0x20},{0x23,0x24}};
        int idx=0; for (unsigned i=0;i<5;i++) if ((1u<<i)==group) idx=(int)i;
        (void)a;
        if (group==ElemSign) {
            if (panel.sign || portRef().fieldState(0x18).owner==kOwnerSpeedCam) {
                visible(b,0x18,false); have=true;
            }
        } else if (group==ElemType) {
            const FieldState f=portRef().fieldState(0x1a);
            if (!panel.typeText.text.empty() || panel.typeText.shown || f.owner==kOwnerSpeedCam) {
                if (!panel.typeText.text.empty() || f.owner==kOwnerSpeedCam)
                    b.add(kTextareaSetText,setText(0x1a,""));
                if (panel.typeText.shown || f.owner==kOwnerSpeedCam)
                    visible(b,0x1a,false);
                have=true;
            }
        } else if (group==ElemDistance) {
            for (unsigned k=0;k<2;k++) {
                const uint16_t h=pair[idx][k];
                const FieldState f=portRef().fieldState(h);
                const bool cached = h==0x1b ? (!panel.distanceText.text.empty()||panel.distanceText.shown)
                                            : (!panel.unitText.text.empty()||panel.unitText.shown);
                if (cached || f.owner==kOwnerSpeedCam) {
                    if (cached && !(h==0x1b?panel.distanceText.text.empty():panel.unitText.text.empty()))
                        b.add(kTextareaSetText,setText(h,""));
                    else if (f.owner==kOwnerSpeedCam)
                        b.add(kTextareaSetText,setText(h,""));
                    if (cached || f.owner==kOwnerSpeedCam) visible(b,h,false);
                    have=true;
                }
            }
        } else if (group==ElemIcon) {
            for (unsigned k=0;k<2;k++) {
                const uint16_t h=pair[idx][k];
                const FieldState f=portRef().fieldState(h);
                if (panel.icon==h || f.owner==kOwnerSpeedCam) {
                    visible(b,h,false); have=true;
                }
            }
        } else if (group==ElemScale) {
            for (unsigned k=0;k<2;k++) {
                const uint16_t h=pair[idx][k];
                const FieldState f=portRef().fieldState(h);
                if (panel.bars==h || f.owner==kOwnerSpeedCam) {
                    visible(b,h,false); have=true;
                }
            }
        }
        if (any) *any=have;
        return b;
    }
    void releaseLost(unsigned chosen, unsigned blocked, const Alert &a, uint32_t now) {
        const unsigned cached = panelElements(panel);
        const unsigned owned = fieldOwnerMask(ElemAll);
        const unsigned candidates = (cached | owned) & ElemAll & ~chosen;
        for (unsigned bit=1; bit<=ElemScale; bit<<=1) {
            if (!(candidates & bit)) continue;
            if (blocked & bit) {
                // Keep the ownership for a later safe clear, but do not let the
                // normal display batch emit cleanup calls into a blocked group.
                panel.relinquish(bit);
                confirmedPanel.relinquish(bit);
                int gi=fieldGroupIndex(bit);
                if (gi>=0) { pending[gi].active=false; retry[gi].active=false; }
                continue;
            }
            if ((releaseAttempted & bit) || taskActive(bit)) continue;
            bool any=false;
            Batch b=buildClear(bit,a,&any);
            const uint32_t serial=portRef().submitRelease(bit,b,now);
            releaseAttempted |= bit;
            tasks.push_back(ReleaseTask());
            tasks.back().serial=serial;
            tasks.back().group=bit;
            panel.relinquish(bit);
            confirmedPanel.relinquish(bit);
            int gi=fieldGroupIndex(bit);
            if (gi>=0) { pending[gi].active=false; retry[gi].active=false; }
            (void)any;
        }
    }
    static unsigned drawableWanted(const Alert &a, unsigned wanted) {
        unsigned w = wanted & ElemAll;
        if (a.limit <= 0) w &= ~ElemSign;
        const char *kind = nbt::cameras::kindRu(a.type);
        if (!kind || !*kind) w &= ~ElemType;
        if (a.type <= 0) w &= ~ElemIcon;
        if (!(a.range > 0 && a.metres > 0)) w &= ~ElemScale;
        if (a.metres < 0) w &= ~ElemDistance;
        return w;
    }
    LayoutRequest makeReq(const TerminalSnapshot &snap,unsigned wanted,int mode) const {
        LayoutRequest req;
        req.wanted=wanted & ElemAll;
        req.mode=mode;
        req.linkUp=snap.linkUp && !snap.failed && snap.status != kOffline && snap.status != kFailed;
        req.navActive=snap.navActive;
        req.sharedMask=snap.sharedMask & ElemAll;
        req.ownedMask=(mode==ModePriority ? snap.ownedMask : 0) & ElemAll;
        req.blockedMask=snap.blockedMask & ElemAll;
        req.backoffMask=snap.backoffMask & ElemAll;
        req.confirmedReserves=0;          // no reserve area is confirmed for 0.7.1
        req.takeoverOk=false;
        return req;
    }
public:
    explicit ClusterT(const Config &cfg = config(), PortT* external = 0)
        : port(cfg), extPort(external), epoch(0), previous(-1), started(false), frameRequested(false),
          frameConfirmed(false), lastNavMsgs(0), haveStats(false), lastBatchesDone(0), lastCalls(0),
          lastAnswers(0), lastErrors(0), lastTimeouts(0), lastRefused(0), lastDropped(0),
          lastOverwriteLogMs(0), lastOverwriteMask(0), lastConnectionEpoch(0), lastAlertId(0),
          lastMode(-1), releaseAttempted(0), nextUpdateId(0), lastEventSeq(0) {
        for (int i=0;i<5;i++) { lastGroupEpoch[i]=0; haveGroupEpoch[i]=false; }
    }
    bool attach(nbt::most::Client &c) { return extPort ? true : port.attach(c); }
    void start() {
        if (extPort) { started=true; scdiag::log("6WB external port"); return; }
        started=port.start(); scdiag::log("6WB thread=%d",started);
    }
    // Reset the drawing cache when the shared transport is handed back to 6WB.
    void resetExternal() {
        panel=Panel(); confirmedPanel=Panel();
        epoch=0; previous=-1; frameRequested=false; frameConfirmed=false; lastNavMsgs=0;
        haveStats=false; lastBatchesDone=lastCalls=lastAnswers=lastErrors=lastTimeouts=lastRefused=lastDropped=0;
        lastOverwriteLogMs=0; lastOverwriteMask=0; lastConnectionEpoch=0; lastAlertId=0;
        lastMode=-1; releaseAttempted=0; nextUpdateId=0; lastEventSeq=0;
        for (int i=0;i<5;i++) {
            lastGroupEpoch[i]=0; haveGroupEpoch[i]=false;
            pending[i]=PendingUpdate(); retry[i]=RetryBlock();
        }
        tasks.clear(); diagState=ClusterDiag();
    }
    ClusterDiag diagnostics() const { return diagState; }
    void update(const Alert &a,unsigned wanted,int mode,bool typeScroll=false) {
        updateAt(a,wanted,mode,scdiag::now(),typeScroll);
    }
    void updateAt(const Alert &a,unsigned wanted,int mode,uint32_t nowMs,bool typeScroll=false) {
#ifdef SC_ROUTE_TEST
        LayoutRequest req;
        req.wanted=wanted; req.mode=mode; req.linkUp=true; req.navActive=true;
        req.sharedMask=ElemAll; req.confirmedReserves=0;
        const LayoutResult res=chooseLayout(req);
        Panel next=panel;
        Batch b("test");
        next.render(b,a,res.selected,false,typeScroll,double(nowMs)/1000.0);
        TerminalSnapshot snap;
        snap.status=kReady; snap.linkUp=true; snap.sharedMask=ElemAll;
        diagnosticsBase(kReady,wanted,mode,res.selected,res.selected,res.skipped,res.reasons,snap);
        diagState.result=b.calls.empty()?255:0;
        if(!b.calls.empty()) scdiag::log("6WB simulated mask=%u calls=%u segments=%d",res.selected,unsigned(b.calls.size()),next.count);
        panel=next;
#else
        const unsigned effectiveWanted = drawableWanted(a, wanted);
        diagState.wanted=effectiveWanted;
        diagState.mode=(unsigned)mode;
        diagState.priority=mode==ModePriority?1:0;
        if(!started) {
            TerminalSnapshot empty;
            diagnosticsBase(kOffline,effectiveWanted,mode,0,0,effectiveWanted,ReasonInactive,empty);
            return;
        }
        portRef().setNow(nowMs);
        if (mode != lastMode) {
            portRef().resetBackoff(nowMs);           // mode change starts a fresh conflict count
            lastMode = mode;
        }
        const uint32_t activeAlertId = a.active() ? a.id : 0;
        portRef().setAlertId(activeAlertId, nowMs);
        TerminalSnapshot snap=portRef().snapshot(nowMs);
        if (snap.connectionEpoch != lastConnectionEpoch) {
            lastConnectionEpoch=snap.connectionEpoch;
            panel=Panel();
            confirmedPanel=Panel();
            frameRequested=false; frameConfirmed=false;
            releaseAttempted=0;
            tasks.clear();
            lastEventSeq=0;
            for (int i=0;i<5;i++) {
                lastGroupEpoch[i]=snap.groupEpoch[i];
                haveGroupEpoch[i]=false;
                pending[i].active=false;
                retry[i].active=false;
            }
        }
        if (activeAlertId != lastAlertId) {
            lastAlertId=activeAlertId;
            releaseAttempted=0;
        }
        uint32_t epochBefore[5];
        for (int i=0;i<5;i++) epochBefore[i]=snap.groupEpoch[i];
        const unsigned watch=effectiveWanted | panelElements(panel) | panelElements(confirmedPanel);
        portRef().borrowAt(watch, nowMs);
        snap=portRef().snapshot(nowMs);
        LayoutRequest req=makeReq(snap,effectiveWanted,mode);
        LayoutResult res=chooseLayout(req);
        if (mode==ModePriority && res.needTakeover) {
            const unsigned granted=portRef().takeoverMask(res.needTakeover, nowMs);
            if (granted) {
                snap=portRef().snapshot(nowMs);
                req=makeReq(snap,effectiveWanted,mode);
                req.takeoverOk=true;
                res=chooseLayout(req);
                ForeignInfo peer=portRef().foreign();
                scdiag::log("6WB priority takeover request=%X granted=%X peer=%04X->%04X fkt=%03X handle=0x%02X host=%04X",
                            req.wanted, granted, peer.src, peer.dst, peer.fkt, peer.handle, unsigned(portRef().listHost()));
            } else {
                req.takeoverOk=false;
                res=chooseLayout(req);
            }
        }
        // Final snapshot is the base for cache generations and outgoing packet metadata.
        processEvents(snap);
        unsigned staleMask=0;
        for (int i=0;i<5;i++) {
            const unsigned bit=1u<<i;
            if (haveGroupEpoch[i] && lastGroupEpoch[i] != epochBefore[i]) staleMask |= bit;
            lastGroupEpoch[i]=snap.groupEpoch[i];
            haveGroupEpoch[i]=true;
        }
        for (unsigned bit=1; bit<=ElemScale; bit<<=1) {
            if (!(staleMask & bit)) continue;
            panel.relinquish(bit);
            confirmedPanel.relinquish(bit);
            int gi=fieldGroupIndex(bit);
            if (gi>=0) { pending[gi].active=false; retry[gi].active=false; }
        }
        const unsigned chosen=res.selected & ElemAll;
        if (chosen) releaseAttempted &= ~chosen;
        pollTasks(nowMs);
        releaseLost(chosen,snap.blockedMask,a,nowMs);
        pollTasks(nowMs);
        // Priority rights are valid only while the group is selected in priority mode.
        unsigned unwantedOwned = snap.ownedMask & (mode==ModePriority ? ~effectiveWanted : ElemAll);
        if (unwantedOwned) {
            unsigned activeGroups = 0;
            for (size_t i = 0; i < tasks.size(); ++i) activeGroups |= tasks[i].group;
            // Keep ownership of blocked groups until a safe cleanup can be sent.
            const unsigned rel = unwantedOwned & ~activeGroups & ~snap.blockedMask;
            if (rel) {
                portRef().releaseGroups(rel, nowMs);
                snap = portRef().snapshot(nowMs);
                processEvents(snap);
            }
        }

        // Frame 0x17: a foreign frame is never touched (R13); own frame follows chosen/panel.
        const FieldState frameState=snap.frame;
        const bool frameIsNav = frameState.owner==kOwnerFactoryNav;
        const bool frameIsOurs = frameState.owner==kOwnerSpeedCam;
        const bool frameShown = frameState.visible==2;
        const bool frameKnownHidden = frameState.visible==1;
        if (frameIsNav) {
            frameRequested=false;
            frameConfirmed=false;
        } else if (frameIsOurs && frameShown) {
            frameConfirmed=true; frameRequested=false;
        } else if (frameState.stage==kStageRefused) {
            frameRequested=false; frameConfirmed=false;
        } else {
            frameConfirmed=false;
        }
        Panel next=panel;
        Batch panelBatch("SpeedCam");
        enum { FrameKeep=0, FrameShow=1, FrameHide=2 };
        int frameChange=FrameKeep;
        const bool wantFrame = chosen!=0 || next.active() || confirmedPanel.active();
        const bool allowFrame = !frameIsNav && (frameIsOurs || !frameShown || frameRequested);
        if (allowFrame && wantFrame) {
            if (!frameConfirmed && !frameRequested) {
                panelBatch.add(kSetVisibility,setVisibility(0x17,true),true,true);
                frameChange=FrameShow;
            }
        } else if (allowFrame && !wantFrame && tasks.empty() && (frameIsOurs || frameRequested)) {
            if (frameShown || frameRequested || !frameKnownHidden) {
                visible(panelBatch,0x17,false);
                frameChange=FrameHide;
            }
        }
        next.render(panelBatch,a,chosen,false,typeScroll,double(nowMs)/1000.0);
        // Suppress repeated submissions of content whose update failed and no
        // external state (alert, epoch, terminal status, desired content) changed.
        unsigned retryBlockedMask=0;
        for (int gi=0; gi<5; ++gi) {
            if (!retry[gi].active) continue;
            const unsigned bit=1u<<gi;
            if (!(chosen&bit)) { retry[gi].active=false; continue; }
            const bool external = activeAlertId != retry[gi].alertId ||
                                  snap.groupEpoch[gi] != retry[gi].groupEpoch ||
                                  int(snap.status) != retry[gi].status ||
                                  !next.sameGroup(retry[gi].panel,bit);
            if (external) { retry[gi].active=false; continue; }
            retryBlockedMask |= bit;
        }
        if (retryBlockedMask) {
            for (size_t i=panelBatch.calls.size(); i>0; --i)
                if (callGroup(panelBatch.calls[i-1]) & retryBlockedMask)
                    panelBatch.calls.erase(panelBatch.calls.begin()+(i-1));
            next.copyGroup(panel,retryBlockedMask);
            if (frameChange==FrameShow) {
                bool hasDisplay=false;
                for (size_t i=0;i<panelBatch.calls.size();++i)
                    if (callGroup(panelBatch.calls[i])) hasDisplay=true;
                if (!hasDisplay && !next.active()) {
                    for (size_t i=panelBatch.calls.size(); i>0; --i) {
                        const Call &c=panelBatch.calls[i-1];
                        if (c.fkt==kSetVisibility && c.payload.size()>=3 &&
                            rdBe16(&c.payload[0])==0x17 && c.payload[2]!=0)
                            panelBatch.calls.erase(panelBatch.calls.begin()+(i-1));
                    }
                    frameChange=FrameKeep;
                }
            }
        }
        if (panelBatch.calls.empty()) {
            diagnosticsBase(snap.status,effectiveWanted,mode,(snap.sharedMask|snap.ownedMask)&ElemAll,chosen,res.skipped,res.reasons,snap);
            return;
        }
        unsigned batchGroups=0;
        for (size_t i=0;i<panelBatch.calls.size();++i)
            batchGroups|=callGroup(panelBatch.calls[i]);
        assignUpdateIds(panelBatch,next,activeAlertId,snap);
        const SubmitResult r=portRef().submit(panelBatch);
        diagState.result=(unsigned)r;
        if (r==kQueued || r==kMerged || r==kReplaced) {
            panel=next;
            if (frameChange==FrameShow) frameRequested=true;
            else if (frameChange==FrameHide) { frameRequested=false; frameConfirmed=false; }
            bool trace=false;
            if (const char* e=getenv("SPEEDCAM_6WB_TRACE")) trace=e[0] && e[0]!='0';
            if (trace) for (size_t i=0;i<panelBatch.calls.size();i++)
                scdiag::log("6WB tx fkt=%03X handle=0x%02X bytes=%u",
                            panelBatch.calls[i].fkt,panelBatch.calls[i].handle(),unsigned(panelBatch.calls[i].payload.size()));
        } else {
            clearPendingGroups(batchGroups);
            if (batchGroups) blockRetryGroups(batchGroups,next,activeAlertId,snap);
        }
        const int key=int(snap.status)*4096+int(mode)*256+int(chosen)*4+(frameRequested?1:0)+(snap.ownedMask?2:0);
        if (previous!=key) {
            char chosenText[8]="",skipText[8]="";
            formatElementMask(chosen,chosenText,sizeof(chosenText));
            formatElementMask(res.skipped,skipText,sizeof(skipText));
            scdiag::log("6WB state=%s mode=%s mask=%X chosen=%s skipped=%s shared=%u owned=%u blocked=%u free=%u occupied=%u unknown=%u reason=%u",
                        statusName(snap.status),clusterModeName(mode),chosen,chosenText[0]?chosenText:"-",
                        skipText[0]?skipText:"-",snap.sharedMask,snap.ownedMask,snap.blockedMask,
                        diagState.freeMask,diagState.occupied,snap.unknownMask,res.reasons);
            previous=key;
        }
        scdiag::log("6WB mode=%s mask=%X calls=%u result=%s frame=%d host=%04X",
                    clusterModeName(mode),chosen,unsigned(panelBatch.calls.size()),
                    submitResultName(r),frameChange,unsigned(portRef().listHost()));
        diagnosticsBase(snap.status,effectiveWanted,mode,(snap.sharedMask|snap.ownedMask)&ElemAll,chosen,res.skipped,res.reasons,snap);
#endif
    }
    void close() {
        if(!started) return;
        portRef().waitIdle(1500);
        update(Alert(),0,ModeAdaptive);
        portRef().waitIdle(1500);
        update(Alert(),0,ModeAdaptive);
        portRef().waitIdle(1500);
        if(!extPort) portRef().stop();
        started=false;
    }
};
typedef ClusterT<HudTerminal> Cluster;
}
