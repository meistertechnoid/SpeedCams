// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#include "cameras/camera_tracker.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <unistd.h>
using namespace nbt::cameras;

int main() {
    Camera c;
    assert(parseCamera("4,60.651221,56.805247,1,80,1,24",c));
    assert(c.id==4 && c.lon==60.651221 && c.lat==56.805247 && c.type==1 && c.limit==80 && c.direction==24);
    assert(parseCamera("8,60.634961,56.797482,3,60,1,121",c) && c.type==3 && c.limit==60);
    // OpenSpeedcam coarse hazard codes 100..106 map to internal aggregate kinds.
    assert(parseCamera("120,37.708481,55.643044,100,40,1,307",c) && c.type==KindDangerCrosswalk);
    assert(parseCamera("13,34.424651,45.72851,101,60,1,3",c) && c.type==KindRoadSign && c.limit==60);
    assert(parseCamera("107,37.764274,55.664768,102,20,1,55",c) && c.type==KindSpeedBump);
    assert(parseCamera("869,41.025857,57.449521,103,40,1,100",c) && c.type==KindBadRoad);
    assert(parseCamera("123,37.714562,55.65608,104,30,1,128",c) && c.type==KindDangerTurn);
    assert(parseCamera("256,40.85194,46.062797,105,90,2,86",c) && c.type==KindDangerIntersection);
    assert(parseCamera("193,43.922004,56.34565,106,40,1,174",c) && c.type==KindOtherDanger && c.limit==40);
    assert(strcmp(kindRu(KindDangerCrosswalk),"Опасный пешеходный переход")==0);
    assert(strcmp(kindRu(KindRoadSign),"Ограничение скорости / населённый пункт")==0);
    assert(strcmp(kindRu(KindSpeedBump),"Лежачий полицейский")==0);
    assert(strcmp(kindRu(KindBadRoad),"Плохая дорога / неровность")==0);
    assert(strcmp(kindRu(KindDangerTurn),"Опасный поворот")==0);
    assert(strcmp(kindRu(KindDangerIntersection),"Опасный перекрёсток")==0);
    assert(strcmp(kindEn(KindOtherDanger),"Other road hazard")==0);
    assert(strcmp(kindDe(KindBadRoad),"Schlechte Fahrbahn")==0);
    assert(strcmp(kindShortRu(KindRoadSign),"Знак")==0);
    assert(strcmp(kindShortRu(KindOtherDanger),"Опасность")==0);
    // Average-speed alerts: 41 calculation/start, 42 section exit, 43 intermediate.
    assert(parseCamera("41,60,56,41,80,1,180",c) && c.type==KindPairStart && c.limit==80);
    assert(parseCamera("42,60,56,42,60,1,180",c) && c.type==KindPairEnd && c.limit==60);
    assert(parseCamera("43,60,56,43,70,0,0",c) && c.type==KindPairMid && c.limit==70);
    assert(strcmp(kindRu(KindPairStart),"Камера расчёта средней скорости")==0);
    assert(strcmp(kindRu(KindPairEnd),"Камера съезда с участка ограничения средней скорости")==0);
    assert(strcmp(kindEn(KindPairStart),"Average speed calculation camera")==0);
    assert(strcmp(kindDe(KindPairEnd),"Kamera am Ausgang des Durchschnittsabschnitts")==0);
    assert(strcmp(kindShortRu(KindPairStart),"Расчёт")==0);
    assert(strcmp(kindShortRu(KindPairEnd),"Съезд")==0);
    assert(parseCamera("1,60,56,44,0,0,0",c) && c.type==0);
    assert(parseCamera(" 0, 60, 56, 1, 0, 0, // all",c) && !c.limit);
    assert(!parseCamera("1,60,56,1,60,1,",c));
    assert(!parseCamera("1,60,56,1,60,3,0",c));
    assert(!parseCamera("1,60,96,1,60,1,2",c));
    assert(!parseCamera("1,60,nan,1,60,1,0",c));
    assert(!parseCamera("1,60,56,1,60,1,360",c));

    char path[80];
    snprintf(path,sizeof(path),"camera-test-%ld.txt",(long)getpid());
    FILE* file = fopen(path,"w");
    assert(file);
    fprintf(file,"\xef\xbb\xbfIDX,X,Y,TYPE,SPEED,DIRTYPE,DIRECTION // OpenSpeedcam 13-12-2026 19:16\n"
                 "4,60.651221,56.805247,1,80,1,24\n5,60.651473,56.805182,1,80,1,221\n"
                 "8,60.634961,56.797482,3,60,1,121\n9,60.634382,56.797462,3,60,1,251\n"
                 "10,60.634054,56.7977,3,60,1,307\n");
    fclose(file);
    Database db;
    assert(db.reload(path) && db.records().size()==5);
    Fix f; f.time=10; f.bearing=204; f.lon=60.651882; f.lat=56.806064;
    Tracker t;
    assert(t.update(db,f,10,300).id==4);
    f.bearing=24; f.lon=60.65056; f.lat=56.80443;
    assert(t.update(db,f,10,300).id==5);
    file = fopen(path,"w"); assert(file);
    fprintf(file,"# test\n0,0,0,1,80,1,179\n0,0,0,1,80,1,179\n"
                 "1,1,0,2,0,2,0\n2,2,0,3,60,0,\n3,3,0,4,110,1,180\n4,4,0,5,50,0,0\n"
                 "5,5,0,101,0,0,0\n6,6,0,106,60,1,360\nbad row\n");
    for (int i=0;i<18000;++i) fprintf(file,"%d,10,41,1,80,0,0\n",100+i);
    fclose(file);
    assert(db.reload(path) && db.records().size()==18006);
    f.lon=0; f.bearing=1;
    const int ranges[]={300,500,1000};
    for (int range:ranges) {
        Tracker tr;
        f.lat=-(range+1)/111195.;
        assert(!tr.update(db,f,10,range).active());
        f.lat=-(range-1)/111195.;
        Alert a=tr.update(db,f,10,range);
        assert(a.active() && a.id==0 && a.metres==range-1 && a.limit==80);
        assert(!tr.update(db,f,15,range).active());
        assert(!strcmp(tr.reason(),"stale-gps"));
    }
    f.lat=-0.004; f.bearing=0;
    Tracker reasons;
    assert(reasons.update(db,f,10,500).active());
    f.bearing=20;
    assert(!reasons.update(db,f,10,500).active() && !strcmp(reasons.reason(),"lateral"));
    f.bearing=0;
    assert(reasons.update(db,f,10,500).active());
    f.bearing=90;
    assert(!reasons.update(db,f,10,500).active() && !strcmp(reasons.reason(),"heading"));
    f.bearing=0;
    assert(reasons.update(db,f,10,500).active());
    f.lat=0.0006;
    assert(!reasons.update(db,f,10,500).active() && !strcmp(reasons.reason(),"passed"));
    f.lat=-0.004;
    assert(t.update(db,f,10,500).active());
    assert(!t.update(db,f,10,300).active());
    assert(!strcmp(t.reason(),"out-of-range"));
    f.lat=0.001; f.bearing=180;
    assert(!t.update(db,f,10,500).active());
    f.lon=1;
    assert(t.update(db,f,10,500).type==3 && !t.update(db,f,10,500).limit);
    f.lon=2;
    assert(t.update(db,f,10,500).type==3);
    f.lat=-0.001;
    assert(!t.update(db,f,10,500).active());
    f.lon=3; f.bearing=-1;
    Tracker fallback;
    assert(!fallback.update(db,f,10,500).active());
    f.lat=-0.0007; f.time++;
    assert(fallback.update(db,f,11,500).type==4);
    assert(!fallback.update(db,f,11,0).active());
    f.bearing=0; f.lon=4;
    assert(t.update(db,f,11,500).type==5);
    f.lat=0.0006;
    assert(!t.update(db,f,11,500).active());
    // Synthetic route from OpenSpeedcam 13-12-2026: camera 590096 (35.79361, 56.84429), 60 km/h,
    // direction 259. The hidden drive log only gives its 996 m / 36.3 m geometry, not car coordinates.
    file=fopen(path,"w"); assert(file);
    fprintf(file,"590096,35.79361,56.84429,1,60,1,259\n");
    fclose(file);
    assert(db.reload(path));
    {
        Fix beyond; beyond.time=20; beyond.bearing=90;
        const double scale=111195.0*std::cos(56.84429*0.017453292519943295);
        beyond.lat=56.84429-36.3/111195.0;
        beyond.lon=35.79361-996.0/scale;
        Tracker tr;
        Alert a=tr.update(db,beyond,20,1000);
        assert(a.active() && a.id==590096 && a.limit==60 && a.metres>=990 && a.metres<=1000);
        beyond.bearing=270;       // opposite direction must not match
        assert(!tr.update(db,beyond,21,1000).active());
        beyond.bearing=90; beyond.time=30;
        assert(tr.update(db,beyond,30,1000).id==590096);
        assert(!tr.update(db,beyond,40.0,1000).active() && !strcmp(tr.reason(),"stale-gps"));
    }
    // Radar field: all forward targets in the 1000 m semicircle, current first,
    // intersection grouping with a second limit, no invented limit for a mobile
    // camera, radial distance/angle fields, and no stale entries after GPS loss.
    file=fopen(path,"w"); assert(file);
    fprintf(file,"101,30.001,55,1,60,0,0\n102,30.002,55,106,80,0,0\n"
                 "103,30.003,55,2,50,0,0\n104,30.0031,55,3,40,0,0\n"
                 "105,30.004,55,4,110,0,0\n106,30.005,55,5,0,0,0\n107,30.006,55,1,60,0,0\n");
    fclose(file);
    assert(db.reload(path) && db.records().size()==7);
    {
        Fix near; near.time=100; near.bearing=90; near.lat=55; near.lon=30;
        Tracker tr;
        Alert a=tr.update(db,near,100,1000);
        assert(a.active() && a.id==101);
        const std::vector<Target>& list=tr.nearby();
        assert(list.size()==6);
        assert(list[0].id==101 && list[0].current && list[0].type==1 && list[0].metres>=63 && list[0].metres<=65);
        assert(list[0].limit==60 && list[0].group==1);
        assert(list[0].distance>=63 && list[0].distance<=65 && list[0].angle>=-1 && list[0].angle<=1);
        assert(list[1].id==102 && !list[1].current && list[1].type==KindOtherDanger && list[1].limit==80);
        assert(list[2].group==2 && list[2].type==3 && list[2].limit==50 && list[2].limit2==40);
        assert(list[3].type==4 && list[3].limit==110);
        assert(list[4].type==5 && list[4].limit==0);
        assert(list[5].id==107 && list[5].distance>=380 && list[5].distance<=420);
        assert(!tr.update(db,near,200,1000).active());
        assert(tr.nearby().empty());
    }
    // Wide semicircle: a camera off the narrow alert corridor is still shown on
    // the radar field, while a camera behind or beyond 1000 m is excluded.
    file=fopen(path,"w"); assert(file);
    fprintf(file,"301,30.004,55.002,1,60,0,0\n302,29.999,55,1,60,0,0\n303,30.016,55,1,60,0,0\n");
    fclose(file);
    assert(db.reload(path) && db.records().size()==3);
    {
        Fix wide; wide.time=300; wide.bearing=90; wide.lat=55; wide.lon=30;
        Tracker tr;
        assert(!tr.update(db,wide,300,300).active());
        assert(tr.nearby().size()==1 && tr.nearby()[0].id==301);
        assert(tr.nearby()[0].angle<-30 && tr.nearby()[0].angle>-50);
        assert(tr.nearby()[0].distance>=330 && tr.nearby()[0].distance<=350);
    }
    // Average-speed alerts as separate point targets: calculation (41), exit (42),
    // and intermediate (43). Unknown code 44 is still skipped.
    file=fopen(path,"w"); assert(file);
    fprintf(file,"201,30.001,55,41,80,0,0\n202,30.002,55,42,60,0,0\n"
                 "203,30.003,55,43,70,0,0\n204,30.004,55,44,50,0,0\n");
    fclose(file);
    assert(db.reload(path) && db.records().size()==3);
    {
        Fix avg; avg.time=200; avg.bearing=90; avg.lat=55; avg.lon=30;
        Tracker tr;
        Alert a=tr.update(db,avg,200,1000);
        assert(a.active() && a.id==201 && a.type==KindPairStart && a.limit==80);
        assert(tr.nearby().size()==3 && tr.nearby()[0].type==KindPairStart);
        avg.lon=30.0018;
        a=tr.update(db,avg,201,1000,FilterAverage);
        assert(a.active() && a.id==202 && a.type==KindPairEnd && a.limit==60);
        avg.lon=30.0028;
        a=tr.update(db,avg,202,1000,FilterAverage);
        assert(a.active() && a.id==203 && a.type==KindPairMid && a.limit==70);
        // Average-speed filter accepts 41/42/43; section is its own category.
        avg.lon=30.0005;
        Tracker filtered;
        assert(filtered.update(db,avg,203,1000,FilterAverage).type==KindPairStart);
        Tracker sectionOnly;
        assert(!sectionOnly.update(db,avg,203,1000,FilterSection).active());
        // No filter checkboxes selected: no cameras. All bits: all cameras.
        Tracker none;
        assert(!none.update(db,avg,203,1000,0u).active());
        assert(none.nearby().empty());
        Tracker all;
        assert(all.update(db,avg,203,1000,FilterAll).type==KindPairStart);
    }
    // Thirteen filter categories are independent; the legacy default mask keeps
    // the original six and leaves the seven new hazard bits off.
    file=fopen(path,"w"); assert(file);
    fprintf(file,"401,30.001,55,1,60,0,0\n402,30.002,55,106,60,0,0\n"
                 "403,30.003,55,3,60,0,0\n404,30.004,55,4,60,0,0\n"
                 "405,30.005,55,5,60,0,0\n406,30.006,55,41,60,0,0\n"
                 "407,30.007,55,101,60,0,0\n408,30.008,55,100,60,0,0\n"
                 "409,30.009,55,102,60,0,0\n410,30.010,55,103,60,0,0\n"
                 "411,30.011,55,104,60,0,0\n412,30.012,55,105,60,0,0\n");
    fclose(file);
    assert(db.reload(path) && db.records().size()==12);
    {
        Fix allFix; allFix.time=300; allFix.bearing=90; allFix.lat=55; allFix.lon=30;
        struct Case { const char *want; unsigned mask; };
        const Case cases[]={
            {"401",FilterStationary},{"403",FilterRedLight},
            {"404",FilterSection},{"405",FilterMobile},{"406",FilterAverage},
            {"407",FilterRoadSign},{"408",FilterCrosswalk},{"409",FilterSpeedBump},
            {"410",FilterBadRoad},{"411",FilterDangerTurn},{"412",FilterDangerIntersection},
            {"402",FilterOtherDanger}};
        for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);++i) {
            Tracker tr;
            tr.update(db,allFix,300,1000,cases[i].mask);
            const std::vector<Target>& list=tr.nearby();
            bool found=false;
            for(size_t k=0;k<list.size();++k) if(list[k].id==(unsigned)atoi(cases[i].want)) found=true;
            assert(found && list.size()==1);
        }
        Tracker noDps;
        assert(!noDps.update(db,allFix,300,1000,FilterDpsPost).active());
        assert(noDps.nearby().empty());
        Tracker legacy;
        legacy.update(db,allFix,300,1000,FilterLegacyAll);
        // Legacy mask has only the original six bits, so 402 (OtherDanger) stays off.
        assert(legacy.nearby().size()==5);
        for(size_t k=0;k<legacy.nearby().size();++k) assert(legacy.nearby()[k].id!=402);
        Tracker every;
        every.update(db,allFix,300,1000,FilterAll);
        assert(every.nearby().size()==12);
    }
    assert(remove(path)==0);
    db.reload(path);
    assert(db.records().empty());
    puts("test_camera_tracker OK");
}
