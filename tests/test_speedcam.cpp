#include "cameras/camera_tracker.hpp"
#include "gps.hpp"
#include <cassert>
#include <cstdio>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif
using namespace nbt::cameras;
static void writeFixture(const char *body) {
    FILE *f=fopen("sc050-fixture.txt","wb");assert(f);
    fputs(body,f);assert(!fclose(f));
}
static void makeDirs(const char *path) {
    char buf[256];
    const size_t n=strlen(path);
    assert(n<sizeof(buf));
    for(size_t i=1;i<=n;++i) {
        if(i==n || path[i]=='/') {
            memcpy(buf,path,i);
            buf[i]=0;
            mkdir(buf,0755);
        }
    }
}
static void writeText(const char *path,const char *body) {
    FILE *f=fopen(path,"wb");assert(f);
    fputs(body,f);assert(!fclose(f));
}
static unsigned progressStages;
static void progressCallback(void*,const DbProgress& p) {
    if(p.stage<32) progressStages |= 1u<<p.stage;
}
int main() {
    Database db;
    writeFixture("1,30.001,55,1,60,1,270\n2,30.004,55,3,0,1,270\n3,30.0005,55,1,70,1,90\n");
    assert(db.reload("sc050-fixture.txt",true));
    assert(db.typeMask()==(FilterStationary|FilterRedLight));
    Fix f;f.lat=55;f.lon=30;f.time=100;f.bearing=90;
    Tracker t;
    assert(t.update(db,f,100,500).id==1);
    f.lon=30.002;
    assert(t.update(db,f,101,500).id==2);
    assert(!t.update(db,f,101,0).active());
    f.lon=30;
    assert(!t.update(db,f,102,500,FilterStationary).active());
    f.time=166;
    assert(t.update(db,f,166,500,FilterStationary).id==1);
    assert(!t.update(db,f,166,500,FilterAverage).active());
    assert(!t.update(db,f,170,500).active());
    writeFixture("1,30.001,55,1,60,1,0\n2,30.004,55,106,0,1,90\n3,30.005,55,1,60,1,360\nbad\n");
    assert(db.reload("sc050-fixture.txt",true) && db.records().size()==2);
    assert(db.typeMask()==(FilterStationary|FilterOtherDanger));
    writeFixture("");
    assert(!db.reload("sc050-fixture.txt",true) && db.records().size()==2);
    assert(db.typeMask()==(FilterStationary|FilterOtherDanger));
    writeFixture("bad\n");
    assert(!db.reload("sc050-fixture.txt",true) && db.records().size()==2);
    writeFixture("1,30.001,55,1,60,1,0\n2,30.004,55,1,60,1,");
    assert(!db.reload("sc050-fixture.txt",true) && db.records().size()==2);
    writeFixture("11,30.002,55,4,80,2,90\n");
    assert(db.reload("sc050-fixture.txt",true));
    assert(db.typeMask()==FilterSection);
    assert(t.update(db,f,166,500,FilterSection).id==11);
    assert(!t.update(db,f,166,500,FilterAverage).active());
    writeFixture("21,30.003,55,41,80,2,90\n22,30.004,55,42,80,2,90\n");
    assert(db.reload("sc050-fixture.txt",true));
    assert(db.typeMask()==FilterAverage);
    remove("sc050-fixture.txt");
    assert(db.reload("assets/database/cameras.txt",true));
    assert(db.records().size()==208190);
    // Stock OpenSpeedcam database has these ten groups; DPS/section/average are absent.
    assert(db.typeMask()==0x1FD5u);
    // Database selection, USB import, validation, deletion marker and user precedence.
    DbPaths paths;
    paths.builtin="build/dbhost-test/opt/cameras.txt";
    paths.user="build/dbhost-test/var/opt/SpeedCam/cameras.txt";
    paths.marker="build/dbhost-test/var/opt/SpeedCam/cameras.deleted";
    paths.usbRoot="build/dbhost-test/mnt";
    remove(paths.builtin.c_str());remove(paths.user.c_str());remove(paths.marker.c_str());
    remove("build/dbhost-test/var/opt/SpeedCam/cameras.new");
    remove("build/dbhost-test/mnt/umass1/cameras.txt");
    remove("build/dbhost-test/mnt/umass1/SpeedCam/cameras.txt");
    makeDirs("build/dbhost-test/opt");
    makeDirs("build/dbhost-test/var/opt/SpeedCam");
    makeDirs("build/dbhost-test/mnt/umass1/SpeedCam");
    writeText(paths.builtin.c_str(),"1,30.0,55.0,1,60,1,90\n");
    writeText("build/dbhost-test/mnt/umass1/cameras.txt","2,30.1,55.1,1,80,1,90\n3,30.2,55.2,106,0,1,90\n");
    std::string active;
    assert(activeDatabasePath(paths,active)==gps::DB_SOURCE_BUILTIN && active==paths.builtin);
    assert(importDatabase(paths,gps::DB_ACTION_ADD)==gps::DB_RESULT_OK);
    assert(activeDatabasePath(paths,active)==gps::DB_SOURCE_USER && active==paths.user);
    Database user;
    assert(user.reload(paths.user.c_str(),true,true) && user.records().size()==2);
    assert(importDatabase(paths,gps::DB_ACTION_ADD)==gps::DB_RESULT_ALREADY);
    // An invalid USB file must not replace the working user database.
    remove("build/dbhost-test/mnt/umass1/cameras.txt");
    writeText("build/dbhost-test/mnt/umass1/SpeedCam/cameras.txt","bad\n");
    assert(importDatabase(paths,gps::DB_ACTION_UPDATE)==gps::DB_RESULT_INVALID);
    assert(user.reload(paths.user.c_str(),true,true) && user.records().size()==2);
    // A valid update replaces it; without a USB file Update reloads the current database.
    writeText("build/dbhost-test/mnt/umass1/SpeedCam/cameras.txt","9,30.5,55.5,4,110,1,90\n");
    progressStages=0;
    assert(importDatabase(paths,gps::DB_ACTION_UPDATE,&progressCallback,0)==gps::DB_RESULT_OK);
    assert(progressStages&(1u<<gps::DB_STAGE_SCAN));
    assert(progressStages&(1u<<gps::DB_STAGE_COPY));
    assert(progressStages&(1u<<gps::DB_STAGE_VALIDATE));
    assert(progressStages&(1u<<gps::DB_STAGE_APPLY));
    Database updated;
    assert(updated.reload(paths.user.c_str(),true,true) && updated.records().size()==1);
    remove("build/dbhost-test/mnt/umass1/SpeedCam/cameras.txt");
    assert(importDatabase(paths,gps::DB_ACTION_UPDATE)==gps::DB_RESULT_RELOADED);
    // Delete hides the built-in fallback via the marker; Add from USB restores the user DB.
    assert(deleteDatabase(paths)==gps::DB_RESULT_OK);
    struct stat markerStat;
    assert(stat(paths.marker.c_str(),&markerStat)==0 && S_ISREG(markerStat.st_mode));
    assert(activeDatabasePath(paths,active)==gps::DB_SOURCE_NONE);
    writeText("build/dbhost-test/mnt/umass1/cameras.txt","7,30.0,55.0,1,40,0,0\n");
    assert(importDatabase(paths,gps::DB_ACTION_ADD)==gps::DB_RESULT_OK);
    assert(activeDatabasePath(paths,active)==gps::DB_SOURCE_USER);
    assert(stat(paths.marker.c_str(),&markerStat)!=0);

    // Active database: always the newer export by OpenSpeedcam header date; equal dates keep user.
    DbPaths dated;
    dated.builtin="build/dbhost-dates/builtin.txt";
    dated.user="build/dbhost-dates/user.txt";
    dated.marker="build/dbhost-dates/deleted";
    dated.usbRoot="build/dbhost-dates/usb";
    remove(dated.builtin.c_str());remove(dated.user.c_str());remove(dated.marker.c_str());
    makeDirs("build/dbhost-dates/opt");
    makeDirs("build/dbhost-dates/var");
    makeDirs("build/dbhost-dates/usb/umass1");
    writeText(dated.builtin.c_str(),
        "IDX,X,Y,TYPE,SPEED,DIRTYPE,DIRECTION // OpenSpeedcam 21-12-2026 16:50\n"
        "1,30.0,55.0,1,60,1,90\n");
    writeText(dated.user.c_str(),
        "IDX,X,Y,TYPE,SPEED,DIRTYPE,DIRECTION // OpenSpeedcam 13-12-2026 10:00\n"
        "2,30.1,55.1,1,60,1,90\n");
    char date[40];
    assert(databaseDateKey(dated.builtin.c_str(),date,sizeof(date))==202612211650ULL);
    assert(!strcmp(date,"21-12-2026 16:50"));
    assert(activeDatabasePath(dated,active)==gps::DB_SOURCE_BUILTIN && active==dated.builtin);
    writeText(dated.user.c_str(),
        "IDX,X,Y,TYPE,SPEED,DIRTYPE,DIRECTION // OpenSpeedcam 22-12-2026 09:05\n"
        "3,30.2,55.2,1,60,1,90\n");
    assert(activeDatabasePath(dated,active)==gps::DB_SOURCE_USER && active==dated.user);
    writeText(dated.user.c_str(),
        "IDX,X,Y,TYPE,SPEED,DIRTYPE,DIRECTION // OpenSpeedcam 21-12-2026 16:50\n"
        "4,30.3,55.3,1,60,1,90\n");
    assert(activeDatabasePath(dated,active)==gps::DB_SOURCE_USER && active==dated.user);
    // Older USB import stays on disk but the newer built-in remains active.
    writeText("build/dbhost-dates/usb/umass1/cameras.txt",
        "IDX,X,Y,TYPE,SPEED,DIRTYPE,DIRECTION // OpenSpeedcam 01-12-2026 00:00\n"
        "5,30.4,55.4,1,60,1,90\n");
    assert(importDatabase(dated,gps::DB_ACTION_UPDATE)==gps::DB_RESULT_OK);
    assert(activeDatabasePath(dated,active)==gps::DB_SOURCE_BUILTIN && active==dated.builtin);
    UsbDatabaseInfo usb;
    assert(probeUsbDatabase(dated,usb) && usb.found && usb.size>10 && usb.dateKey==202612010000ULL);
    assert(!strcmp(usb.date,"01-12-2026 00:00"));
    // Returning to built-in removes only the user copy and marker.
    assert(useBuiltinDatabase(dated)==gps::DB_RESULT_OK);
    assert(activeDatabasePath(dated,active)==gps::DB_SOURCE_BUILTIN && active==dated.builtin);
    assert(stat(dated.user.c_str(),&markerStat)!=0);
    remove(dated.builtin.c_str());
    assert(useBuiltinDatabase(dated)==gps::DB_RESULT_NOT_FOUND);
    // Busy requests must not overwrite the active operation; success is not stale.
    DbOperationState state;
    assert(state.start(gps::DB_ACTION_UPDATE,100));
    assert(!state.start(gps::DB_ACTION_ADD,200));
    assert(state.stamp==100 && state.running());
    assert(!state.finish(gps::DB_ACTION_ADD,200,gps::DB_RESULT_BUSY));
    assert(state.stamp==100 && state.running());
    assert(state.finish(gps::DB_ACTION_UPDATE,100,gps::DB_RESULT_OK));
    assert(state.result==gps::DB_RESULT_OK && state.stamp==100 && !state.running());
    assert(!state.finish(gps::DB_ACTION_UPDATE,100,gps::DB_RESULT_OK));

    DbWorker worker;
    worker.configure(paths);
    assert(worker.start());
    DbProgress progress;
    progress.stage=99;
    worker.snapshot(progress);
    assert(progress.stage==gps::DB_STAGE_IDLE);
    assert(worker.submit(gps::DB_ACTION_ADD,4242)); // Already -> completes in the background worker.
    unsigned doneAction=0,doneStamp=0,doneResult=0;
    for(int i=0;i<2000 && !worker.takeResult(doneAction,doneStamp,doneResult);++i) {
#ifdef _WIN32
        Sleep(1);
#else
        usleep(1000);
#endif
    }
    assert(doneAction==gps::DB_ACTION_ADD && doneStamp==4242 && doneResult==gps::DB_RESULT_ALREADY);
    worker.stop();
    // Filter group mapping shared by the database mask and the menu checkboxes.
    assert(filterBitForKind(KindStationary)==FilterStationary);
    assert(filterBitForKind(KindDpsPost)==FilterDpsPost);
    assert(filterBitForKind(KindRedLight)==FilterRedLight);
    assert(filterBitForKind(KindNoStop)==FilterRedLight);
    assert(filterBitForKind(KindSection)==FilterSection);
    assert(filterBitForKind(KindMobile)==FilterMobile);
    assert(filterBitForKind(KindPairStart)==FilterAverage);
    assert(filterBitForKind(KindPairEnd)==FilterAverage);
    assert(filterBitForKind(KindPairMid)==FilterAverage);
    assert(filterBitForKind(KindDangerCrosswalk)==FilterCrosswalk);
    assert(filterBitForKind(KindRoadSign)==FilterRoadSign);
    assert(filterBitForKind(KindSpeedBump)==FilterSpeedBump);
    assert(filterBitForKind(KindBadRoad)==FilterBadRoad);
    assert(filterBitForKind(KindDangerTurn)==FilterDangerTurn);
    assert(filterBitForKind(KindDangerIntersection)==FilterDangerIntersection);
    assert(filterBitForKind(KindOtherDanger)==FilterOtherDanger);
    assert(filterBitForKind(KindSmart)==0);
    assert(kindMatchesFilter(KindSpeedBump,FilterSpeedBump));
    assert(!kindMatchesFilter(KindSpeedBump,FilterBadRoad));
    Database cleared;
    assert(cleared.reload("assets/database/cameras.txt",true));
    cleared.clear();
    assert(cleared.typeMask()==0);
    assert(gps::version==0x53430709u);
    assert(gps::nearbyCapacity==64);
    gps::Sample sample={};
    sample.nearbyCount=1; sample.nearbyTotal=1;
    sample.nearby[0].type=4; sample.nearby[0].limit=110; sample.nearby[0].metres=350;
    sample.nearby[0].distance=350; sample.nearby[0].angle=-12;
    sample.nearby[63].id=63; sample.nearby[63].distance=1000; sample.nearby[63].angle=90;
    sample.soundState=gps::SOUND_UNAVAILABLE; sample.soundStamp=123; sample.soundWrites=4; sample.soundMs=56;
    sample.soundEvent=gps::SOUND_EVENT_OVERSPEED; sample.soundVolume=75;
    sample.dbSource=gps::DB_SOURCE_USER; sample.dbOp=gps::DB_ACTION_UPDATE; sample.dbOpStamp=88; sample.dbOpResult=gps::DB_RESULT_OK;
    sample.dbStage=gps::DB_STAGE_COPY; sample.dbProgress=45; sample.dbTypeMask=0x1FD5u;
    sample.dbUsbFound=1; sample.dbUsbSize=7911740;
    strcpy(sample.dbUsbDate,"21-12-2026 16:50");
    sample.daemonPid=4242;
    sample.check=gps::checksum(sample);
    assert(sample.check==gps::checksum(sample));
    puts("SpeedCam 0.5.0 OK");
}
