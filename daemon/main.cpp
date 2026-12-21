#define SC_DAEMON
#include "../rhmiapp/gps.hpp"
#include "most/client.hpp"
#include "cameras/camera_tracker.hpp"
#include "../rhmiapp/preferences.hpp"
#include "car/gps.hpp"
#include "outputs.hpp"
#include <sys/dispatch.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <errno.h>
using namespace nbt;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static gps::Sample current;
static display::Drive driving;
static volatile sig_atomic_t stopping;
static void terminateDaemon(int) {stopping=1;}
// Only the MOST thread writes these two fields. CarGps calls primary before camera.
static bool primary;
static int rawHdop;
static int lastRejectHdop=-2,lastRejectFix=-2,lastRejectReason=-1;
static void observe(const most::View& m,most::MsgClass c,void*) {
    if(c!=most::kNormal || m.op!=most::kOpStatus) return;
    if(m.fblock==5 && m.inst==0 && m.len>0) {
        pthread_mutex_lock(&lock);
        if(m.fkt==0x228) driving.gear=m.data[0];
        if(m.fkt==0x626) driving.condition=m.data[0];
        if(m.fkt==0x621 && m.len==2) {
            int raw=(m.data[0]<<8)|m.data[1];
            driving.raw=raw==65535?-1:raw;driving.stamp=m.rxMs;
        }
        pthread_mutex_unlock(&lock);
        return;
    }
    if(m.fblock==car::kCarGpsFBlock && m.inst==car::kCarGpsInst && m.fkt==car::kCarGpsFkt) {
        primary=false;
        car::CarFix f={};
        bool decoded=car::decodeCarGps(m.data,m.len,f);
        rawHdop=decoded && f.ext?f.hdop:-1;
        int fixCode=decoded && f.ext?f.gpsFix:-1;
        int reject=0;
        if(decoded) {
            if(!f.ext) reject=scdiag::FALLBACK_EXT;
            else if(f.gpsFix!=4) reject=scdiag::FALLBACK_FIX;
            else if(f.hdop<1 || f.hdop>80) reject=scdiag::FALLBACK_HDOP;
        }
        bool logReject=false;
        pthread_mutex_lock(&lock);
        ++current.packets;
        if(!decoded) ++current.badData;
        current.fixCode=fixCode;
        current.rawHdop=rawHdop;
        if(reject) {
            current.rejectStamp=scdiag::now();
            current.rejectHdop=(unsigned)rawHdop;
            current.rejectFix=(unsigned)fixCode;
            current.rejectReason=(unsigned)reject;
            if(reject!=lastRejectReason || rawHdop!=lastRejectHdop || fixCode!=lastRejectFix) {
                lastRejectReason=reject;lastRejectHdop=rawHdop;lastRejectFix=fixCode;
                logReject=true;
            }
        } else if(decoded) {
            current.rejectReason=0;
            current.rejectHdop=0;
            current.rejectFix=0;
            lastRejectReason=-1;lastRejectHdop=-2;lastRejectFix=-2;
        }
        pthread_mutex_unlock(&lock);
        if(logReject)
            scdiag::log("fallback rejected hdop=%d fixCode=%d reason=%s",rawHdop,fixCode,
                        scdiag::fallbackRejectName((unsigned)reject));
    } else if(m.fblock==car::kCarStatusFBlock && m.inst==car::kCarStatusInst) {
        if(m.fkt!=car::kCarStatusFkt && m.fkt!=car::kCarHeadingFkt) return;
        pthread_mutex_lock(&lock);
        if(m.fkt==car::kCarStatusFkt) {
            ++current.statusPackets;
            if(m.len==10) current.receiver=m.data[4];
        } else ++current.headingPackets;
        pthread_mutex_unlock(&lock);
    }
}
static void onPrimary(const LocationFix&,void*) {
    primary=true;
    pthread_mutex_lock(&lock);
    current.rejectReason=0;
    current.rejectHdop=0;
    current.rejectFix=0;
    pthread_mutex_unlock(&lock);
}
static void onSatellites(const SatelliteStatus& st,void*) {
    pthread_mutex_lock(&lock);
    current.sats=st.used;
    current.statusStamp=st.rx_ms;
    current.haveStatus=1;
    pthread_mutex_unlock(&lock);
}
static void onCompass(int32_t bearing,void*) {
    pthread_mutex_lock(&lock);
    current.compass=((bearing+500000)/1000000)%360;
    current.headingStamp=scdiag::now();
    current.haveHeading=1;
    pthread_mutex_unlock(&lock);
}
static void onCameraLocation(const LocationFix& f,void*) {
    pthread_mutex_lock(&lock);
    gps::Sample &s=current;
    s.stamp=f.rx_ms;
    s.valid=1;
    s.lat=f.lat_e7;
    s.lon=f.lon_e7;
    s.kmh=f.has_speed?(f.speed_e3*36+5000)/10000:-1;
    s.course=f.has_bearing?((f.bearing_e6+500000)/1000000)%360:-1;
    s.hdop=rawHdop;
    s.mode=primary?1:2;
    ++s.accepted;
    s.rejectReason=0;
    s.rejectHdop=0;
    s.rejectFix=0;
    pthread_mutex_unlock(&lock);
}
#ifdef SC_ROUTE_TEST
static void simulate(most::Client& client,unsigned i) {
    unsigned phase=i%20;
    if(phase>=13 && phase<=17) return;
    unsigned char buf[23]={0,0,0,0,0,0,0,0,4,2,2,0x06,0xa0,192};
    const unsigned lon=unsigned((30.0+phase*0.00032)*4294967296.0/360);
    const unsigned lat=unsigned((55.0+(i/20)*0.01)*4294967296.0/360);
    for(unsigned j=0;j<4;++j) {
        buf[j]=lon>>(24-j*8); buf[j+4]=lat>>(24-j*8);
    }
    if(!phase) buf[8]=0;
    // At 40 + 20 the text must switch back to normal, even after 61.
    if(phase==4 || phase==5) buf[12]=0x82;
    most::View v={};
    v.rxMs=scdiag::now(); v.op=most::kOpStatus;
    v.fblock=car::kCarStatusFBlock; v.inst=car::kCarStatusInst;
    unsigned char status[10]={0,0,0,0,1,0,9,8,0,0};
    status[9]=phase;
    if(phase>=7) status[4]=3;
    if(phase>=3) {
        v.fkt=car::kCarStatusFkt; v.data=status; v.len=sizeof(status);
        client.inject(v);
        if(phase<7) buf[8]=3;
    }
    unsigned char heading[7]={192};
    v.fkt=car::kCarHeadingFkt; v.data=heading; v.len=sizeof(heading);
    client.inject(v);
    v.fblock=car::kCarGpsFBlock; v.inst=car::kCarGpsInst; v.fkt=car::kCarGpsFkt;
    v.data=buf; v.len=sizeof(buf);
    client.inject(v);
    client.inject(v); // second MOST destination, same data

}
#endif
int main(int argc,char **argv) {
    using namespace nbt::cameras;
    Database db;
    if(argc==3 && !strcmp(argv[1],"--check"))
        return db.reload(argv[2],true)?0:1;
    Tracker tracker;
    Alert last;
    bool warning=false;
    int lastError=-1;
    unsigned config=~0u;
    int owner=argc==2?atoi(argv[1]):0;
    scdiag::log("daemon 0.6.2 owner=%d uid=%d",owner,int(getuid()));
    if(owner<=1 || !name_attach(NULL,"nbt-speedcamsd",0)) {
        scdiag::log("daemon attach failed err=%d",errno);return 1;
    }
    scdiag::log("daemon started owner=%d",owner);
    signal(SIGTERM,terminateDaemon);
    signal(SIGINT,terminateDaemon);
    static most::Client client;
    static display::Outputs outputs;
    static car::CarGps receiver;
    if(!receiver.attach(client,0,onPrimary,onSatellites,onCompass,NULL,onCameraLocation)
        || !client.setTap(observe,NULL)) {
        scdiag::log("MOST routes failed"); return 2;
    }
#ifndef SC_ROUTE_TEST
    bool attached=outputs.cluster.attach(client);
    if(!client.start("SPEEDCAM_MOST")) {
        scdiag::log("MOST unavailable");
        return 2;
    }
    scdiag::log("MOST started");
    if(attached) outputs.cluster.start(); else scdiag::log("6WB attach failed");
#endif
    int previous=-1;
    for(unsigned i=0;!stopping && !kill(owner,0);++i) {
#ifdef SC_ROUTE_TEST
        simulate(client,i);
#else
        static int link=-1;
        most::LinkState state=client.state();
        if(link!=state) {
            link=state;
            scdiag::log("MOST link=%s",most::linkStateName(state));
        }
#endif
        pthread_mutex_lock(&lock);
        gps::Sample s=current;
        display::Drive drive=driving;

        pthread_mutex_unlock(&lock);
#ifndef SC_ROUTE_TEST
        s.linkUp=state==most::kUp;
#endif

        s.version=gps::version;
        s.heartbeat=scdiag::now();
        if(s.heartbeat-s.stamp>3500) s.valid=0;
        if(s.heartbeat-s.statusStamp>car::kCarStatusMaxAgeMs) s.haveStatus=0;
        if(s.heartbeat-s.headingStamp>5000) s.haveHeading=0;
        static int lastMode=-1;
        int mode=s.valid?s.mode:0;
        if(i<5 || i%10==0 || mode!=lastMode) {
            scdiag::log("GPS rx=%u accepted=%u C00=%u 203=%u mode=%s receiver=%d sats=%d fixCode=%d hdop=%d compass=%d age_ms=%u badData=%u",
                s.packets,s.accepted,s.statusPackets,s.headingPackets,mode==1?"3D":mode==2?"fallback":"none",
                s.haveStatus?s.receiver:-1,s.haveStatus?s.sats:-1,s.fixCode,s.rawHdop,s.haveHeading?s.compass:-1,
                s.accepted?s.heartbeat-s.stamp:0,s.badData);
            lastMode=mode;
        }
        if(s.valid!=previous) {
            previous=s.valid;
            scdiag::log("GPS fix=%d",previous);
        }
        if(i%5==0) {
            unsigned start=scdiag::now();
            bool loaded=db.reload("/opt/speedcam/cameras.txt",true);
            if(loaded || db.error()!=lastError) {
                lastError=db.error();
                scdiag::log("DB count=%u error=%d ms=%u path=/opt/speedcam/cameras.txt",unsigned(db.records().size()),lastError,scdiag::now()-start);
            }
            if(loaded) {tracker=Tracker();last=Alert();warning=false;}
        }
        prefs::load();
        if(config!=prefs::bits) {
            config=prefs::bits;
            warning=false;
            scdiag::log("settings=%u",config);
        }
        const int ranges[]={500,1000,300};
        s.disabled=prefs::get(0);
        s.count=db.records().size(); s.dbError=db.error();
        strcpy(s.date,db.date());
        if(scdiag::now()-s.stamp>3500) s.valid=0;
        Fix fix;
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC,&ts);
        const double now=ts.tv_sec+ts.tv_nsec/1e9;
        if(s.valid) {
            fix.lat=s.lat/1e7; fix.lon=s.lon/1e7; fix.bearing=s.course;
            fix.time=now-double(scdiag::now()-s.stamp)/1000;
        }
        Alert a=tracker.update(db,fix,now,s.disabled?0:ranges[prefs::get(1)],prefs::filterMask());
        if(last.active() && (!a.active() || last.id!=a.id))
            scdiag::log("end id=%u reason=%s",last.id,tracker.reason());
        if(a.active() && (!last.active() || a.id!=last.id)) {
            warning=false;
            scdiag::log("match id=%u limit=%d metres=%d",a.id,a.limit,a.metres);
        }
        bool over=a.active() && a.limit>0 && s.kmh>=0 &&
            s.kmh>a.limit+prefs::thresholds[prefs::get(2)];
        if(over!=warning) scdiag::log("overspeed=%d",int(over));
        warning=over;last=a;
        s.warning=over;
        outputs.update(s,a,drive);
        if(i && i%30==0) {
            char order[48]={0};
            size_t used=0;
            for(unsigned j=0;j<s.cidOrderCount && j<3;j++) {
                char tok[16];
                int len=snprintf(tok,sizeof(tok),"%s%u",j?",":"",s.cidOrder[j]);
                if(len<=0 || used+(size_t)len>=sizeof(order)) break;
                memcpy(order+used,tok,(size_t)len);
                used+=(size_t)len;
                order[used]=0;
            }
            scdiag::log("diag link=%d gps rx=%u C00=%u 203=%u accepted=%u mode=%s hdop=%d fix=%d reject=%s/%u/%u cwb state=%u wanted=%u mask=%u free=%u occupied=%u unknown=%u priority=%u result=%u batches=%u answers=%u errors=%u cid result=%d reason=%s order=%s block=%u context=%u",
                int(s.linkUp),s.packets,s.statusPackets,s.headingPackets,s.accepted,
                mode==1?"3D":mode==2?"fallback":"none",s.rawHdop,s.fixCode,
                scdiag::fallbackRejectName(s.rejectReason),s.rejectHdop,s.rejectFix,
                s.cwbState,s.cwbWanted,s.cwbMask,s.cwbFree,s.cwbOccupied,s.cwbUnknown,
                s.cwbPriority,s.cwbResult,s.cwbBatches,s.cwbAnswers,s.cwbErrors,
                s.cidResult,scdiag::cidReasonName(s.cidReason),order,s.cidBlock,s.cidBlockContext);
        }
        s.check=gps::checksum(s);
        FILE *fp=fopen(gps::path,"wb");
        if(!fp) scdiag::log("IPC open err=%d",errno);
        if(fp) {
            bool ok=fwrite(&s,sizeof(s),1,fp)==1;
            if(fclose(fp) || !ok) scdiag::log("GPS publish failed");
        }
        sleep(1);
    }
    outputs.close();
    _exit(0);
}
