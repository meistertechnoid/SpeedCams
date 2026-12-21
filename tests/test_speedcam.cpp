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
int main() {
    Database db;
    writeFixture("1,30.001,55,1,60,1,270\n2,30.004,55,3,0,1,270\n3,30.0005,55,1,70,1,90\n");
    assert(db.reload("sc050-fixture.txt",true));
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
    writeFixture("");
    assert(!db.reload("sc050-fixture.txt",true) && db.records().size()==2);
    writeFixture("bad\n");
    assert(!db.reload("sc050-fixture.txt",true) && db.records().size()==2);
    writeFixture("1,30.001,55,1,60,1,0\n2,30.004,55,1,60,1,");
    assert(!db.reload("sc050-fixture.txt",true) && db.records().size()==2);
    writeFixture("11,30.002,55,4,80,2,90\n");
    assert(db.reload("sc050-fixture.txt",true));
    assert(t.update(db,f,166,500,FilterSection).id==11);
    assert(!t.update(db,f,166,500,FilterAverage).active());
    remove("sc050-fixture.txt");
    assert(db.reload("assets/database/cameras.txt",true));
    assert(db.records().size()==11757);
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
    assert(importDatabase(paths,gps::DB_ACTION_UPDATE)==gps::DB_RESULT_OK);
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
    DbWorker worker;
    worker.configure(paths);
    assert(worker.start());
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
    assert(gps::version==0x53430706u);
    assert(gps::nearbyCapacity==64);
    gps::Sample sample={};
    sample.nearbyCount=1; sample.nearbyTotal=1;
    sample.nearby[0].type=4; sample.nearby[0].limit=110; sample.nearby[0].metres=350;
    sample.nearby[0].distance=350; sample.nearby[0].angle=-12;
    sample.nearby[63].id=63; sample.nearby[63].distance=1000; sample.nearby[63].angle=90;
    sample.soundState=gps::SOUND_UNAVAILABLE; sample.soundStamp=123; sample.soundWrites=4; sample.soundMs=56;
    sample.soundEvent=gps::SOUND_EVENT_OVERSPEED; sample.soundVolume=75;
    sample.dbSource=gps::DB_SOURCE_USER; sample.dbOp=gps::DB_ACTION_UPDATE; sample.dbOpStamp=88; sample.dbOpResult=gps::DB_RESULT_OK;
    sample.daemonPid=4242;
    sample.check=gps::checksum(sample);
    assert(sample.check==gps::checksum(sample));
    puts("SpeedCam 0.5.0 OK");
}
