#define SC_DAEMON
#include "../rhmiapp/gps.hpp"
#include "../rhmiapp/db_command.hpp"
#include "most/client.hpp"
#include "cameras/camera_tracker.hpp"
#include "../rhmiapp/preferences.hpp"
#include "car/gps.hpp"
#include "nav_fallback.hpp"
#include "outputs.hpp"
#include "sound_test.hpp"
#include "sound_events.hpp"
#include <sys/dispatch.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <errno.h>
#include <unistd.h>
using namespace nbt;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static gps::Sample current;
static display::Drive driving;
static nav::FallbackGate navGate;
static const char* gpsModeName(int mode) {
    return mode==1?"3D":mode==2?"fallback":mode==3?"nav":"none";
}
static volatile sig_atomic_t stopping;
static void terminateDaemon(int) {stopping=1;}
// Only the MOST thread writes these two fields. CarGps calls primary before camera.
static bool primary;
static int rawHdop;
static int lastRejectHdop=-2,lastRejectFix=-2,lastRejectReason=-1;
static bool noFixPayload(const most::View& m) {
    if(!m.data || m.len<8) return false;
    const uint32_t lon=car::carGpsRdBe32(m.data), lat=car::carGpsRdBe32(m.data+4);
    return lon==0xffffffffu || lat==0xffffffffu || (lon==0 && lat==0);
}
static void observe(const most::View& m,most::MsgClass c,void*) {
    // The car sends status functions such as CD/01 C00 in the noinfo class (varTag 1), as well as normal frames.
    if((c!=most::kNormal && c!=most::kNoInfo) || m.op!=most::kOpStatus) return;
    const unsigned navSource=nav::sourceFor(m.fblock,m.inst,m.fkt);
    if(navSource) {
        int32_t lat=0,lon=0;
        const bool decoded=nav::decodeSource(navSource,m.data,m.len,lat,lon);
        static bool navRxLogged[3]={false,false,false};
        static bool navGoodLogged[3]={false,false,false};
        static bool navBadLogged[3]={false,false,false};
        const unsigned idx=navSource-1u;
        bool logRx=false,logGood=false,logBad=false;
        pthread_mutex_lock(&lock);
        ++current.navPackets;
        const unsigned bit=1u<<idx;
        current.navSeen|=bit;
        if(decoded) {
            current.navDecoded|=bit;
            navGate.feed(navSource,lat,lon,m.rxMs);
            if(!navGoodLogged[idx]) { navGoodLogged[idx]=true; logGood=true; }
        } else {
            ++current.navBad;
            if(!navBadLogged[idx]) { navBadLogged[idx]=true; logBad=true; }
        }
        if(!navRxLogged[idx]) { navRxLogged[idx]=true; logRx=true; }
        pthread_mutex_unlock(&lock);
        if(logRx) scdiag::log("GPS nav rx src=%s fb=%02X/%02X fkt=%03X len=%u decode=%d",
                              nav::sourceName(navSource),unsigned(m.fblock),unsigned(m.inst),
                              unsigned(m.fkt),unsigned(m.len),decoded?1:0);
        if(logGood) scdiag::log("GPS nav decode src=%s ok=1",nav::sourceName(navSource));
        if(logBad) scdiag::log("GPS nav decode src=%s ok=0 len=%u",nav::sourceName(navSource),unsigned(m.len));
        return;
    }
    if(m.fblock==5 && m.inst==0 && m.len>0) {
        pthread_mutex_lock(&lock);
        driving.onStatus(m.fkt,m.data,m.len,m.rxMs);
        pthread_mutex_unlock(&lock);
        return;
    }
    if(m.fblock==car::kCarGpsFBlock && m.inst==car::kCarGpsInst && m.fkt==car::kCarGpsFkt) {
        primary=false;
        car::CarFix f={};
        bool decoded=car::decodeCarGps(m.data,m.len,f);
        bool nofix=!decoded && noFixPayload(m);
        rawHdop=decoded && f.ext?f.hdop:-1;
        int fixCode=decoded && f.ext?f.gpsFix:-1;
        int reject=0;
        if(decoded) {
            if(!f.ext) reject=scdiag::FALLBACK_EXT;
            else if(f.gpsFix!=4) reject=scdiag::FALLBACK_FIX;
            else if(f.hdop<1 || f.hdop>80) reject=scdiag::FALLBACK_HDOP;
        }
        static bool firstRx,firstDecoded;
        bool logFirstRx=false,logFirstDecode=false,logReject=false;
        pthread_mutex_lock(&lock);
        ++current.packets;
        if(!decoded) {
            ++current.badData;
            if(nofix) ++current.badNoFix; else ++current.badFormat;
        }
        if(!firstRx) { firstRx=true; logFirstRx=true; }
        if(decoded && !firstDecoded) { firstDecoded=true; logFirstDecode=true; }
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
        if(logFirstRx)
            scdiag::log("GPS 440 first packet len=%u fixCode=%d noFix=%d",unsigned(m.len),fixCode,nofix?1:0);
        if(logFirstDecode)
            scdiag::log("GPS 440 first decoded fixCode=%d hdop=%d",fixCode,rawHdop);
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
    navGate.notePrimary(f.rx_ms,f.lat_e7,f.lon_e7);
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
    // The packaged database is /opt/speedcam/cameras.txt; user-managed files
    // and the deletion marker live only in SpeedCam's writable settings folder.
    const DbPaths dbPaths=defaultDbPaths();
    DbWorker dbWorker;
    dbWorker.configure(dbPaths);
    if(!dbWorker.start()) scdiag::log("DB worker thread failed");
    unsigned dbSource=gps::DB_SOURCE_NONE;
    DbOperationState dbState;
    unsigned lastDbCmdStamp=0;
    bool forceDbReload=true;
    unsigned lastUsbCheck=0,dbUsbFound=0,dbUsbSize=0;
    char dbUsbDate[40]="-";
    int owner=argc==2?atoi(argv[1]):0;
    scdiag::log("daemon 0.7.15 build=%s ipc=0x%08X owner=%d uid=%d",gps::buildId,gps::version,owner,int(getuid()));
    if(owner<=1 || !name_attach(NULL,"nbt-speedcamsd",0)) {
        scdiag::log("daemon attach failed err=%d",errno);return 1;
    }
    scdiag::log("daemon started owner=%d",owner);
    signal(SIGTERM,terminateDaemon);
    signal(SIGINT,terminateDaemon);
    static most::Client client;
    static display::Outputs outputs;
    static soundtest::SoundTest soundTest;
    static soundtest::OverspeedGate overspeedGate;
    static car::CarGps receiver;
    if(!receiver.attach(client,0,onPrimary,onSatellites,onCompass,NULL,onCameraLocation)
        || !client.setTap(observe,NULL)) {
        scdiag::log("MOST routes failed"); return 2;
    }
#ifndef SC_ROUTE_TEST
    bool attached=outputs.attach(client);
    if(!client.start("SPEEDCAM_MOST")) {
        scdiag::log("MOST unavailable");
        return 2;
    }
    scdiag::log("MOST started");
    if(attached) outputs.start(); else scdiag::log("HUD attach failed");
#endif
    int previous=-1;
    int lastMode=-1;
    bool firstAccepted=false;
    Alert currentAlert;
    unsigned lastFixStamp=0,lastAccepted=0,publishSequence=0;
    unsigned lastGpsLog=0,lastDbCheck=0,lastDiag=0,lastPrefs=0;
    for(unsigned i=0;!stopping && !kill(owner,0);++i) {
        const unsigned loopMs=scdiag::now();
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
        const unsigned fallbackNow=scdiag::now();
        pthread_mutex_lock(&lock);
        display::Drive drive=driving;
        const bool speedKnown=drive.raw>=0 && fallbackNow-drive.stamp<2500;
        const bool navMoving=speedKnown && drive.kmhFromRaw()>=5;
        const nav::FallbackGate::Decision fb=navGate.evaluate(fallbackNow,navMoving);
        current.navValid=navGate.freshMask(fallbackNow);
        current.navUsed=fb.use?fb.source:0;
        current.navReject=fb.reject;
        if(fb.use && fb.newSample) {
            current.stamp=fb.rx_ms;
            current.lat=fb.lat_e7;
            current.lon=fb.lon_e7;
            current.kmh=-1;
            current.course=-1;
            current.hdop=0;
            current.valid=1;
            current.mode=3;
            current.rejectReason=0;current.rejectHdop=0;current.rejectFix=0;
            ++current.accepted;
            ++current.navAccepted;
        }
        gps::Sample s=current;

        pthread_mutex_unlock(&lock);
        static bool navWasActive=false;
        static unsigned navLastSource=0;
        static unsigned navConflictPairs=0;
        if(fb.reject==nav::RejectConflict) {
            if(fb.conflict_pairs!=navConflictPairs)
                scdiag::log("GPS nav conflict cand=%u pairs=0x%X",fb.candidates,fb.conflict_pairs);
            navConflictPairs=fb.conflict_pairs;
        } else navConflictPairs=0;
        if(fb.use && fb.newSample && (!navWasActive || navLastSource!=fb.source))
            scdiag::log("GPS nav fallback src=%s",nav::sourceName(fb.source));
        if(!fb.use && navWasActive)
            scdiag::log("GPS nav fallback off reason=%s",nav::rejectName(fb.reject));
        if(fb.use) { navWasActive=true; navLastSource=fb.source; } else navWasActive=false;
#ifndef SC_ROUTE_TEST
        s.linkUp=state==most::kUp;
#endif

        s.version=gps::version;
        s.heartbeat=scdiag::now();
        // The wheel-speed function 0x621 is fresher than the ~2 s behind GPS speed in 0x440.
        const bool fresh621=drive.raw>=0 && s.heartbeat-drive.stamp<2500;
        // Preserve the GPS source for the established camera threshold calculation.
        // The processed navigation fallback carries no verified speed, so use
        // the fresh confirmed wheel-speed function only in that fallback mode.
        const int gpsKmh=(s.mode==3&&fresh621)?drive.kmhFromRaw():s.kmh;
        s.speedStamp=fresh621?drive.stamp:s.stamp;
        if(fresh621) s.kmh=drive.kmhFromRaw();
        safety::State shared={};
        // RHMI can replace the record between the snapshot and fopen. Recheck
        // with a fresh clock before rejecting an apparently future timestamp.
        const bool sharedOk=(safety::read(shared,s.heartbeat) ||
                             safety::read(shared,scdiag::now())) && shared.ready;
        drive.resolve(s.heartbeat,sharedOk?shared.gear:0);
        if(s.heartbeat-s.stamp>3500) s.valid=0;
        if(s.heartbeat-s.statusStamp>car::kCarStatusMaxAgeMs) s.haveStatus=0;
        if(s.heartbeat-s.headingStamp>5000) s.haveHeading=0;
        if(!fresh621 && !s.valid) s.kmh=-1;    // no source: show a dash rather than an old value
        const int mode=s.valid?s.mode:0;
        if(i<5 || loopMs-lastGpsLog>=10000 || mode!=lastMode) {
            scdiag::log("GPS rx=%u accepted=%u C00=%u 203=%u mode=%s receiver=%d sats=%d fixCode=%d hdop=%d compass=%d age_ms=%u badData=%u nav=%u/%u/%u used=%u navAcc=%u navRej=%s",
                s.packets,s.accepted,s.statusPackets,s.headingPackets,gpsModeName(mode),
                s.haveStatus?s.receiver:-1,s.haveStatus?s.sats:-1,s.fixCode,s.rawHdop,s.haveHeading?s.compass:-1,
                s.accepted?s.heartbeat-s.stamp:0,s.badData,
                s.navSeen,s.navDecoded,s.navValid,s.navUsed,s.navAccepted,nav::rejectName(s.navReject));
            lastGpsLog=loopMs;
            lastMode=mode;
        }
        if(s.accepted && !firstAccepted) {
            firstAccepted=true;
            scdiag::log("GPS first accepted mode=%s fixCode=%d hdop=%d sats=%d age_ms=%u",
                        gpsModeName(mode),s.fixCode,s.rawHdop,
                        s.haveStatus?s.sats:-1,s.heartbeat-s.stamp);
        }
        if(s.valid!=previous) {
            previous=s.valid;
            scdiag::log("GPS fix=%d mode=%s receiver=%d sats=%d fixCode=%d hdop=%d C00=%u",
                        previous,gpsModeName(mode),
                        s.haveStatus?s.receiver:-1,s.haveStatus?s.sats:-1,s.fixCode,s.rawHdop,s.statusPackets);
        }
        dbcmd::Request dbReq={};
        if(dbcmd::readRequest(dbcmd::path,dbReq)) {
            dbcmd::removeRequest(dbcmd::path);
            if(dbReq.stamp!=lastDbCmdStamp) {
                lastDbCmdStamp=dbReq.stamp;
                if(dbWorker.submit(dbReq.action,dbReq.stamp) && dbState.start(dbReq.action,dbReq.stamp)) {
                    scdiag::log("DB op=%u start stamp=%u",dbState.action,dbState.stamp);
                } else {
                    // A rejected busy request must not overwrite the active operation.
                    scdiag::log("DB op=%u busy stamp=%u active=%u",dbReq.action,dbReq.stamp,dbState.stamp);
                }
            }
        }
        if(dbState.running()) {
            DbProgress progress;
            dbWorker.snapshot(progress);
            if(progress.stage) dbState.stage=progress.stage;
            dbState.progress=progress.percent;
        }
        unsigned doneAction=0,doneStamp=0,doneResult=0;
        if(dbWorker.takeResult(doneAction,doneStamp,doneResult)) {
            if(dbState.finish(doneAction,doneStamp,doneResult)) {
                if(doneResult==gps::DB_RESULT_OK || doneResult==gps::DB_RESULT_RELOADED)
                    forceDbReload=true;
                scdiag::log("DB op=%u result=%u stamp=%u",dbState.action,dbState.result,dbState.stamp);
            } else {
                scdiag::log("DB op=%u stale result=%u stamp=%u current=%u",
                            doneAction,doneResult,doneStamp,dbState.stamp);
            }
        }
        if(i==0 || loopMs-lastUsbCheck>=5000) {
            lastUsbCheck=loopMs;
            UsbDatabaseInfo usb;
            if(probeUsbDatabase(dbPaths,usb)) {
                dbUsbFound=1;
                dbUsbSize=usb.size;
                strncpy(dbUsbDate,usb.date,sizeof(dbUsbDate)-1);
                dbUsbDate[sizeof(dbUsbDate)-1]=0;
            } else {
                dbUsbFound=0;
                dbUsbSize=0;
                strcpy(dbUsbDate,"-");
            }
        }
        if(forceDbReload || i==0 || loopMs-lastDbCheck>=5000) {
            const bool periodic=i==0 || loopMs-lastDbCheck>=5000;
            if(periodic) lastDbCheck=loopMs;
            const bool force=forceDbReload;
            unsigned start=scdiag::now();
            std::string activePath;
            const int desired=activeDatabasePath(dbPaths,activePath);
            bool changed=false;
            if(desired==gps::DB_SOURCE_NONE) {
                if(force || db.path()[0] || !db.records().empty() || db.error()!=0) {
                    db.clear();
                    changed=true;
                }
            } else {
                changed=db.reload(activePath.c_str(),true,force);
            }
            const int source=db.path()[0]
                ?(strcmp(db.path(),dbPaths.user.c_str())==0?gps::DB_SOURCE_USER:gps::DB_SOURCE_BUILTIN)
                :gps::DB_SOURCE_NONE;
            if(changed || source!=int(dbSource) || db.error()!=lastError || force) {
                scdiag::log("DB count=%u error=%d source=%u mask=0x%X ms=%u date=%s path=%s",
                            unsigned(db.records().size()),db.error(),unsigned(source),db.typeMask(),
                            scdiag::now()-start,db.date(),db.path()[0]?db.path():"-");
            }
            dbSource=(unsigned)source;
            lastError=db.error();
            if(changed || force) {
                tracker=Tracker();last=Alert();currentAlert=Alert();
                warning=false;lastFixStamp=0;lastAccepted=0;
            }
            forceDbReload=false;
        }
        if(i==0 || loopMs-lastPrefs>=1000) {
            lastPrefs=loopMs;
            prefs::load();
            if(config!=prefs::bits) {
                config=prefs::bits;
                warning=false;
                scdiag::log("settings=%u",config);
            }
        }
        const int ranges[]={500,1000,300};
        s.disabled=prefs::get(0);
        s.count=db.records().size(); s.dbError=db.error();
        strcpy(s.date,db.date());
        Fix fix;
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC,&ts);
        const double now=ts.tv_sec+ts.tv_nsec/1e9;
        if(s.valid) {
            fix.lat=s.lat/1e7; fix.lon=s.lon/1e7; fix.bearing=s.course;
            fix.time=now-double(s.heartbeat-s.stamp)/1000;
        }
        const bool newPosition=s.valid && (s.stamp!=lastFixStamp || s.accepted!=lastAccepted);
        const bool stale=s.valid && (now-fix.time>3.5);
        Alert a=currentAlert;
        if(newPosition || !s.valid || stale) {
            a=tracker.update(db,fix,now,s.disabled?0:ranges[prefs::get(1)],prefs::filterMask());
            currentAlert=a;
            if(newPosition) { lastFixStamp=s.stamp; lastAccepted=s.accepted; }
        }
        if(last.active() && (!a.active() || last.id!=a.id))
            scdiag::log("end id=%u reason=%s",last.id,tracker.reason());
        if(a.active() && (!last.active() || a.id!=last.id)) {
            warning=false;
            scdiag::log("match id=%u limit=%d metres=%d",a.id,a.limit,a.metres);
        }
        bool over=a.active() && a.limit>0 && s.valid && gpsKmh>=0 &&
            gpsKmh>a.limit+prefs::thresholds[prefs::get(2)];
        const int threshold=prefs::thresholds[prefs::get(2)];
        if(over!=warning) scdiag::log("overspeed=%d",int(over));
        warning=over;last=a;
        s.warning=over;
        s.nearbyCount=0;s.nearbyTotal=0;
        if(s.valid && !s.disabled) {
            const std::vector<Target>& nearby=tracker.nearby();
            s.nearbyTotal=(unsigned)nearby.size();
            unsigned n=0;
            for(; n<nearby.size() && n<gps::nearbyCapacity; ++n) {
                const Target& t=nearby[n];
                gps::Sample::Nearby &item=s.nearby[n];
                item.id=t.id; item.type=t.type; item.limit=t.limit; item.metres=t.metres;
                item.group=t.group; item.limit2=t.limit2; item.rear=t.rear?1:0; item.current=t.current?1:0;
                item.distance=t.distance; item.angle=t.angle;
                item.warning=(t.limit>0 && gpsKmh>=0 && gpsKmh>t.limit+threshold)?1:0;
                item.excess=item.warning?gpsKmh-(t.limit+threshold):0;
            }
            s.nearbyCount=n;
        }
        outputs.update(s,a,drive);
        if(overspeedGate.due(prefs::get(5)!=0,outputs.warningOverlay(),loopMs))
            soundTest.startWarning(loopMs,prefs::get(6));
        unsigned soundState=0,soundStamp=0,soundWrites=0,soundMs=0,soundEvent=0,soundVolume=0;
        soundTest.snapshot(soundState,soundStamp,soundWrites,soundMs,soundEvent,soundVolume);
        s.soundState=soundState;s.soundStamp=soundStamp;
        s.soundWrites=soundWrites;s.soundMs=soundMs;
        s.soundEvent=soundEvent;s.soundVolume=soundVolume;
        s.dbSource=dbSource;
        s.dbOp=dbState.action;s.dbOpStamp=dbState.stamp;s.dbOpResult=dbState.result;
        s.dbStage=dbState.stage;s.dbProgress=dbState.progress;
        s.dbTypeMask=db.typeMask();
        s.dbUsbFound=dbUsbFound;s.dbUsbSize=dbUsbSize;
        strncpy(s.dbUsbDate,dbUsbDate,sizeof(s.dbUsbDate)-1);s.dbUsbDate[sizeof(s.dbUsbDate)-1]=0;
        s.daemonPid=(unsigned)getpid();
        s.sequence=++publishSequence;
        if(i && loopMs-lastDiag>=30000) {
            lastDiag=loopMs;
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
            scdiag::log("diag link=%d gps rx=%u C00=%u 203=%u accepted=%u mode=%s hdop=%d fix=%d reject=%s/%u/%u badFormat=%u noFix=%u nav rx=%u bad=%u mask=%u/%u/%u used=%u acc=%u rej=%s cwb state=%u wanted=%u mask=%u free=%u occupied=%u unknown=%u priority=%u result=%u batches=%u answers=%u errors=%u cid result=%d reason=%s order=%s block=%u context=%u drive gear=%d condition=%d raw=%d brake=%d kmh=%d seq=%u",
                int(s.linkUp),s.packets,s.statusPackets,s.headingPackets,s.accepted,
                gpsModeName(mode),s.rawHdop,s.fixCode,
                scdiag::fallbackRejectName(s.rejectReason),s.rejectHdop,s.rejectFix,
                s.badFormat,s.badNoFix,
                s.navPackets,s.navBad,s.navSeen,s.navDecoded,s.navValid,s.navUsed,s.navAccepted,
                nav::rejectName(s.navReject),
                s.cwbState,s.cwbWanted,s.cwbMask,s.cwbFree,s.cwbOccupied,s.cwbUnknown,
                s.cwbPriority,s.cwbResult,s.cwbBatches,s.cwbAnswers,s.cwbErrors,
                s.cidResult,scdiag::cidReasonName(s.cidReason),order,s.cidBlock,s.cidBlockContext,
                drive.gear,drive.condition,drive.raw,drive.brake,s.kmh,s.sequence);
        }
        s.check=gps::checksum(s);
        FILE *fp=fopen(gps::path,"wb");
        if(!fp) scdiag::log("IPC open err=%d",errno);
        if(fp) {
            bool ok=fwrite(&s,sizeof(s),1,fp)==1;
            if(fclose(fp) || !ok) scdiag::log("GPS publish failed");
        }
#ifdef SC_ROUTE_TEST
        sleep(1);
#else
        usleep(100000);
#endif
    }
    scdiag::log("daemon stopping pid=%u",unsigned(getpid()));
    soundTest.stop();
    dbWorker.stop();
    outputs.close();
    remove(gps::path);
    remove(dbcmd::path);
    _exit(0);
}
