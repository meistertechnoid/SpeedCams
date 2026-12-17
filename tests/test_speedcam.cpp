#include "cameras/camera_tracker.hpp"
#include <cassert>
#include <cstdio>
using namespace nbt::cameras;
static void writeFixture(const char *body) {
    FILE *f=fopen("sc050-fixture.txt","wb");assert(f);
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
    assert(!t.update(db,f,102,500,1).active());
    f.time=166;
    assert(t.update(db,f,166,500,1).id==1);
    assert(!t.update(db,f,166,500,2).active());
    assert(!t.update(db,f,170,500).active());
    writeFixture("bad\n");
    assert(!db.reload("sc050-fixture.txt",true) && db.records().size()==3);
    writeFixture("11,30.002,55,4,80,2,90\n");
    assert(db.reload("sc050-fixture.txt",true));
    assert(t.update(db,f,166,500,2).id==11);
    remove("sc050-fixture.txt");
    assert(db.reload("assets/database/cameras.txt",true));
    assert(db.records().size()==11757);
    puts("SpeedCam 0.5.0 OK");
}
