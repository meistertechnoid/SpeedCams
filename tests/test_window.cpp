#include "pill.hpp"
#include "pad_order.hpp"
#include "screen_video.h"
#include <cassert>
#include <string>
#include <vector>
#include <sys/stat.h>
static unsigned pixel[480][1280];
static std::string order;
static std::string surfaces="256 1280 1281 1282";
static int posts;
static int lmCommands;
static int lastRect[4];
static std::vector<std::vector<std::string>> commands;
static int panelW=1280,panelH=480;
static long long nativeId=400;
namespace display {
static std::string orderFromLayout(const char* layout) {
    std::string out, buf(layout);
    size_t start=0;
    while(start<=buf.size()) {
        size_t end=buf.find(',',start);
        std::string tok=buf.substr(start,end==std::string::npos?std::string::npos:end-start);
        if(!tok.empty()) {
            unsigned v=(unsigned)strtoul(tok.c_str(),0,0);
            char piece[48]; snprintf(piece,sizeof(piece)," %u(0x%x),",v,v);
            out+=piece;
        }
        if(end==std::string::npos) break;
        start=end+1;
    }
    return out;
}
int lmCommand(const char* const* args) {
    std::vector<std::string> v;
    for (int i=0; args[i]; ++i) v.push_back(args[i]);
    commands.push_back(v);
    ++lmCommands;
    if(v.size()>=7 && v[1]=="set" && v[2]=="layer" && v[5]=="order") {
        order = orderFromLayout(v[6].c_str());
    }
    return 0;
}
bool lmCapture(const char* const* args, char* out, size_t n) {
    if(n) out[0]=0;
    std::string cmd;
    for(int i=1; args[i]; ++i){ if(i>1) cmd+=" "; cmd+=args[i]; }
    if(cmd=="get surfaces") { snprintf(out,n,"%s\n",surfaces.c_str()); return true; }
    if(cmd=="get layer 0x80000000") {
        snprintf(out,n,"destination region: x=0, y=0, w=%d, h=%d\nsurface render order:%s\n",panelW,panelH,order.c_str());
        return true;
    }
    if(cmd=="get surface 1380" || cmd=="get surface") {
        snprintf(out,n,"native surface: %lld\n",nativeId); return true;
    }
    return false;
}
}
int screen_create_context(void **c,int){*c=pixel;return 0;}
int screen_destroy_context(void*){return 0;}
int screen_create_window_type(void **w,void*,int){*w=pixel;return 0;}
int screen_destroy_window(void*){return 0;}
int screen_set_window_property_iv(void*,int prop,const int*v){
    if(prop==5 || prop==40 || prop==42) assert(v[0]==panelW && v[1]==panelH);
    return 0;
}
int screen_set_window_property_cv(void*,int,int,const char *id){assert(!strcmp(id,"1380"));return 0;}
int screen_create_window_buffers(void*,int n){assert(n==1);return 0;}
int screen_get_window_property_iv(void*,int,int *v){v[0]=panelW;v[1]=panelH;return 0;}
int screen_get_window_property_pv(void*,int,void **p){*p=pixel;return 0;}
int screen_get_buffer_property_iv(void*,int,int *v){*v=panelW*4;return 0;}
int screen_get_buffer_property_pv(void*,int,void **p){*p=pixel;return 0;}
int screen_post_window(void*,void*,int,const int*rect,int){
    posts++;lastRect[0]=rect[0];lastRect[1]=rect[1];lastRect[2]=rect[2];lastRect[3]=rect[3];return 0;
}
#define dlopen(x,y) pixel
#define dlsym(lib,f) nullptr
#include "test_window.inc"
int main(){
    {
        const unsigned src[]={2156,2157,2230,2180};
        speedcam::Order order;
        assert(order.read(src,4,2157,true));
        assert(order.count==5 && order.copies==0 && order.ids[0]==2156 &&
               order.ids[1]==2157 && order.ids[2]==speedcam::speedCam &&
               order.ids[3]==2230 && order.ids[4]==2180);
        assert(order.read(order.ids,order.count,2157,true));
        assert(order.count==5 && order.copies==1 && order.ids[2]==speedcam::speedCam);
        speedcam::Order missing;
        assert(missing.read(src,4,9999,true));
        assert(missing.count==5 && missing.ids[4]==speedcam::speedCam);
        speedcam::Order legacy;
        assert(legacy.read(src,4,9999,false));
        assert(legacy.count==5 && legacy.ids[1]==speedcam::speedCam);
    }
    display::Settings s={};
    display::Alert a;a.type=1;a.metres=350;a.limit=60;a.range=1000;
    display::Raster r=display::overlay(a,83,true,s,1280,480);
    assert(r.width==1280 && r.height==480);
    assert(r.pixels[0]==0);
    display::Window w;
    struct Case { const char *line; const char *own; };
    const Case cases[]={
        {" 256(0x100),","0x564,0x100"},
        {" 1280(0x500),","0x564,0x500"},
        {" 1282(0x502),","0x564,0x502"},
        {" 1281(0x501), 1280(0x500),","0x501,0x564,0x500"},
        {" 1281(0x501), 1282(0x502),","0x501,0x564,0x502"},
    };
    for(const auto& c: cases){
        order=c.line;
        surfaces="256 1280 1281 1282";
        nativeId=400;
        assert(w.show(r,s));
        assert(order==display::orderFromLayout(c.own));
        assert((pixel[0][0]>>24)==0 && lastRect[2]==1280 && lastRect[3]==480);
        assert((pixel[68][875]>>24)==217);
        // Panel format is B,G,R,A bytes: the Raster ARGB word must be copied as is.
        assert(pixel[30][456]==r.pixels[30*1280+456]);
        bool signRed=false,barAmber=false;
        for(int yy=24;yy<112;yy++) for(int xx=412;xx<500;xx++)
            if((pixel[yy][xx]&0xffffffu)==0xe32636u) signRed=true;
        for(int yy=64;yy<72;yy++) for(int xx=508;xx<660;xx++)
            if((pixel[yy][xx]&0xffffffu)==0xffae23u) barAmber=true;
        assert(signRed && barAmber);
        // Source and destination cover the whole panel in the same pixels.
        bool source=false,dest=false,vis=false;
        for(const auto& cmd: commands) {
            if(cmd.size()>=10 && cmd[2]=="surface" && cmd[4]=="source" && cmd[8]=="1280" && cmd[9]=="480") source=true;
            if(cmd.size()>=10 && cmd[2]=="surface" && cmd[4]=="destination" && cmd[8]=="1280" && cmd[9]=="480") dest=true;
            if(cmd.size()>=6 && cmd[2]=="surface" && cmd[4]=="visibility" && cmd[5]=="1") vis=true;
        }
        assert(source && dest && vis);
        // Hide keeps our window alive and restores the previous order; the next show reuses the surface.
        surfaces="256 1280 1281 1282 1380";
        w.hide();
        assert(order==c.line);
        commands.clear();
        assert(w.show(r,s));
        assert(order==display::orderFromLayout(c.own));
        w.close();
        assert(order==c.line);
        surfaces="256 1280 1281 1282";
        // A fresh window refuses a foreign surface 1380 and leaves the order untouched.
        order=c.line;
        surfaces="256 1280 1281 1282 1380";
        nativeId=999;
        assert(!w.show(r,s) && w.lastReason()==scdiag::CID_ID_OCCUPIED);
        assert(order==c.line);
        surfaces="256 1280 1281 1282";
        nativeId=400;
        // A close after a failed order restore must still not leave the window alive.
        order=" 100(0x64),";
        assert(!w.show(r,s) && w.lastReason()==scdiag::CID_UNKNOWN_ORDER);
        w.close();
    }
    // Twenty hide/show cycles reuse one window and never report our own surface as occupied.
    surfaces="1280 1281 1282";
    nativeId=501;
    order=" 1281(0x501), 1282(0x502),";
    assert(w.show(r,s));
    surfaces="1280 1281 1282 1380";
    for(int i=0;i<20;i++) {
        assert(w.show(r,s));
        assert(order==display::orderFromLayout("0x501,0x564,0x502"));
        w.hide();
        assert(order==" 1281(0x501), 1282(0x502),");
        assert(w.lastReason()==scdiag::CID_HIDDEN);
    }
    w.close();
    assert(order==" 1281(0x501), 1282(0x502),");
    surfaces="1280 1281 1282";
    // A changed known order while shown is adopted without closing the surface.
    order=" 1281(0x501), 1280(0x500),";
    nativeId=502;
    assert(w.show(r,s));
    surfaces="1280 1281 1282 1380";
    order=" 1281(0x501), 1282(0x502),";
    assert(w.show(r,s));
    assert(order==display::orderFromLayout("0x501,0x564,0x502"));
    w.hide();
    assert(order==" 1281(0x501), 1282(0x502),");
    w.close();
    surfaces="1280 1281 1282";
    // Unknown order fails without touching LayerManager and without losing our surface state.
    order=" 1281(0x501), 1280(0x500),";
    nativeId=503;
    assert(w.show(r,s));
    surfaces="1280 1281 1282 1380";
    order=" 1281(0x501), 1283(0x503), 1282(0x502),";
    assert(!w.show(r,s) && w.lastReason()==scdiag::CID_UNKNOWN_ORDER);
    assert(order==" 1281(0x501), 1283(0x503), 1282(0x502),");
    w.close();
    surfaces="1280 1281 1282";
    // Occupied ID and missing surfaces are reported separately.
    order=" 1281(0x501), 1282(0x502),";
    surfaces="1281 1282 1380";
    nativeId=999;
    assert(!w.show(r,s) && w.lastReason()==scdiag::CID_ID_OCCUPIED);
    assert(order==" 1281(0x501), 1282(0x502),");
    surfaces="1281";
    nativeId=400;
    assert(!w.show(r,s) && w.lastReason()==scdiag::CID_SURFACE_MISSING);
    int ids[4]={0,0,0,0}; unsigned count=0;
    w.lastOrder(ids,count);
    assert(count==2 && ids[0]==1281 && ids[1]==1282);
    // Unknown order reports its observed IDs for diagnostics.
    order=" 1281(0x501), 1283(0x503), 1282(0x502),";
    surfaces="1281 1282 1283";
    assert(!w.show(r,s) && w.lastReason()==scdiag::CID_UNKNOWN_ORDER);
    w.lastOrder(ids,count);
    assert(count==3 && ids[1]==1283);
    // Invalid geometry is declined before a Screen window is created.
    order=" 1281(0x501), 1282(0x502),";
    surfaces="1281 1282";
    panelH=200;
    assert(!w.show(r,s) && w.lastReason()==scdiag::CID_SCREEN);
    panelH=480;

    using namespace display;
    Drive d;
    assert(!d.parked() && !d.forward(1));
    d.gear=3;assert(!d.parked()); d.raw=0;assert(d.parked());
    d.gear=2;d.condition=1;d.raw=800;assert(!d.forward(1));
    d.gear=4;assert(d.forward(1) && !d.forward(2500));
    // Real NBTevo: 0x626 is 3 while driving, 0x228 5=Drive, 0x621 raw = km/h*64.
    Drive car;
    const unsigned char speed[]={0x03,0x20}; // 800
    const unsigned char gear5[]={5}, gear3[]={3}, gear2[]={2}, cond3[]={3}, brakeOn[]={2}, brakeOff[]={1};
    car.onStatus(0x621,speed,2,100);
    car.onStatus(0x626,cond3,1,100);
    car.onStatus(0x228,gear5,1,100);
    assert(car.raw==800 && car.kmhFromRaw()==13 && car.gear==5 && car.condition==3 && !car.parked() && car.forward(100));
    car.onStatus(0xCB5,brakeOff,1,100);
    assert(car.forward(100) && !car.forward(2600));
    car.onStatus(0xCB5,brakeOn,1,100);
    assert(!car.forward(100));
    const unsigned char inv[]={0xff,0xff}, zero[]={0,0};
    car.onStatus(0x621,inv,2,100);
    assert(car.raw==-1 && car.kmhFromRaw()==-1 && !car.parked());
    car.onStatus(0x621,zero,2,100);
    assert(car.kmhFromRaw()==0 && !car.parked());
    car.onStatus(0x228,gear3,1,100);
    car.onStatus(0xCB5,brakeOff,1,100);
    assert(car.parked());
    car.onStatus(0x228,gear2,1,100);
    assert(!car.parked() && !car.forward(100));
    Drive epb;
    epb.onStatus(0xCB5,brakeOn,1,10);
    assert(!epb.parked());
    epb.onStatus(0x621,zero,2,10);
    assert(epb.parked());
    epb.onStatus(0x621,speed,2,10);
    epb.onStatus(0xCB5,brakeOff,1,10);
    assert(!epb.parked() && !epb.forward(10));
    Drive cold;
    cold.resolve(1,3);
    assert(cold.parked());
    cold.onStatus(0x621,inv,2,2);
    assert(!cold.parked());
    cold.onStatus(0x621,zero,2,3);
    assert(cold.parked());
    Drive cds;
    cds.onStatus(0x621,zero,2,10);
    cds.resolve(20,3);
    assert(cds.fromCds && cds.parked());
    cds.onStatus(0x621,speed,2,25);
    assert(!cds.parked());
    cds.onStatus(0x621,zero,2,30);
    assert(cds.parked());
    cds.resolve(2530,3);
    assert(!cds.parked());
    Drive conflict;
    conflict.onStatus(0x228,gear2,1,100);
    conflict.onStatus(0x621,zero,2,100);
    conflict.resolve(101,3);
    assert(!conflict.parked() && !conflict.forward(101));
    Drive stale;
    stale.onStatus(0x228,gear3,1,10);
    stale.onStatus(0x621,zero,2,6000);
    stale.resolve(6000,0);
    assert(!stale.parked());
    Settings defaults;
    assert(defaults.v[Overlay]==1 && defaults.v[Everywhere]==1 && defaults.v[Mode]==ModeAdaptive);
    assert(defaults.v[TypeScroll]==1 && defaults.v[ClusterType]==ClusterAuto &&
           defaults.v[ProjectionProfile]==ProjectionOff);
    assert(mask(s,false,false)==0);
    assert(mask(s,true,false)==ElemAll);
    s.v[SignOff]=1;
    assert(mask(s,true,false)==(ElemAll&~ElemSign));
    s.v[TypeOff]=1; s.v[DistanceOff]=1; s.v[CameraOff]=1; s.v[ScaleOff]=1;
    assert(mask(s,true,false)==0);
    s.v[SignOff]=0; s.v[TypeOff]=0; s.v[DistanceOff]=0; s.v[CameraOff]=0; s.v[ScaleOff]=0;
    s.v[OnlyOver]=1;
    assert(mask(s,true,false)==0 && mask(s,true,true)==ElemAll);
    // Old setting files migrate: old priority 0 -> adaptive, 1 -> priority;
    // old split toggle disabled both type and distance.
    {
        Settings migrated;
        assert(!migrated.loadFile("build/missing-display-settings.txt"));
        FILE* f=fopen("build/display-scd2.txt","w"); assert(f);
        const unsigned old[17]={1,0,1,0,0,0,1,1,0,0,0,2,2,1,3,2,4};
        fprintf(f,"SCD2 "); for(int i=0;i<17;i++) fprintf(f,"%u ",old[i]); fclose(f);
        assert(migrated.loadFile("build/display-scd2.txt"));
        assert(migrated.v[Mode]==ModePriority && migrated.v[TypeOff]==1 && migrated.v[DistanceOff]==1);
        assert(migrated.v[Overlay]==1 && migrated.v[Size]==2 && migrated.v[Type]==4);
        unsigned oldLegacy[17]={0}; oldLegacy[2]=1;
        f=fopen("build/display-legacy.txt","w"); assert(f);
        for(int i=0;i<17;i++) fprintf(f,"%u ",oldLegacy[i]); fclose(f);
        assert(migrated.loadFile("build/display-legacy.txt"));
        assert(migrated.v[Mode]==ModeAdaptive && migrated.v[TypeOff]==1 && migrated.v[DistanceOff]==1);
        assert(migrated.v[Overlay]==1 && migrated.v[Everywhere]==1);
        migrated.v[Mode]=ModeFree; migrated.v[DistanceOff]=0;
        assert(migrated.v[TypeScroll]==1);
        // An old 18-field SCD3 file keeps its values and enables scrolling by default.
        f=fopen("build/display-scd3-old.txt","w"); assert(f);
        fprintf(f,"SCD3 "); for(int i=0;i<18;i++) fprintf(f,"%u ",migrated.v[i]); fclose(f);
        Settings old3; assert(old3.loadFile("build/display-scd3-old.txt"));
        assert(old3.v[Mode]==ModeFree && old3.v[DistanceOff]==0 && old3.v[TypeOff]==1);
        assert(old3.v[TypeScroll]==1);
        assert(old3.v[ClusterType]==ClusterAuto && old3.v[ProjectionProfile]==ProjectionOff);
        old3.v[TypeScroll]=0;
        assert(old3.saveFile("build/display-scd3.txt"));
        Settings again; assert(again.loadFile("build/display-scd3.txt"));
        assert(again.v[Mode]==ModeFree && again.v[DistanceOff]==0 && again.v[TypeOff]==1);
        assert(again.v[TypeScroll]==0);
        assert(again.v[ClusterType]==ClusterAuto && again.v[ProjectionProfile]==ProjectionOff);
        // 19-field 0.7.13 file keeps values and gets Auto/Off for new fields.
        f=fopen("build/display-scd3-19.txt","w"); assert(f);
        fprintf(f,"SCD3 "); for(int i=0;i<19;i++) fprintf(f,"%u ",again.v[i]); fclose(f);
        Settings old19; assert(old19.loadFile("build/display-scd3-19.txt"));
        assert(old19.v[TypeScroll]==0 && old19.v[ClusterType]==ClusterAuto &&
               old19.v[ProjectionProfile]==ProjectionOff);
        // 20-field intermediate file keeps ClusterType and defaults Projection to Off.
        f=fopen("build/display-scd3-20.txt","w"); assert(f);
        fprintf(f,"SCD3 "); for(int i=0;i<19;i++) fprintf(f,"%u ",again.v[i]);
        fprintf(f,"2"); fclose(f);
        Settings old20; assert(old20.loadFile("build/display-scd3-20.txt"));
        assert(old20.v[ClusterType]==2 && old20.v[ProjectionProfile]==ProjectionOff);
        // New 21-field file round-trips both new fields.
        again.v[ClusterType]=Cluster6WA; again.v[ProjectionProfile]=ProjectionF10F15;
        assert(again.saveFile("build/display-scd3-new.txt"));
        Settings modern; assert(modern.loadFile("build/display-scd3-new.txt"));
        assert(modern.v[ClusterType]==Cluster6WA && modern.v[ProjectionProfile]==ProjectionF10F15);
        // Extra tokens and out-of-range values reject the whole file.
        f=fopen("build/display-scd3-extra.txt","w"); assert(f);
        fprintf(f,"SCD3 "); for(int i=0;i<Count;i++) fprintf(f,"%u ",modern.v[i]);
        fprintf(f,"7"); fclose(f);
        Settings bad; assert(!bad.loadFile("build/display-scd3-extra.txt"));
        modern.v[ClusterType]=4;
        assert(modern.saveFile("build/display-scd3-bad.txt"));
        assert(!bad.loadFile("build/display-scd3-bad.txt"));
        // Direct setters persist through explicit paths and reject out-of-range values.
        Settings direct;
        remove("build/display-direct1.txt");
        assert(direct.setIn(Mode,2,"build","build/display-direct1.txt","build/display-direct1.tmp"));
        assert(direct.v[Mode]==2);
        assert(direct.setIn(Mode,2,"build","build/display-direct1.txt","build/display-direct1.tmp"));
        assert(direct.v[Mode]==2);
        assert(!direct.setIn(Mode,3,"build","build/display-direct1.txt","build/display-direct1.tmp"));
        assert(direct.v[Mode]==2);
        remove("build/display-direct2.txt");
        assert(direct.setIn(ClusterType,Cluster6WA,"build","build/display-direct2.txt","build/display-direct2.tmp"));
        remove("build/display-direct3.txt");
        assert(direct.setIn(ProjectionProfile,ProjectionF20F30,"build","build/display-direct3.txt","build/display-direct3.tmp"));
        assert(!direct.setIn(ClusterType,4,"build","build/display-direct2.txt","build/display-direct2.tmp"));
        assert(!direct.setIn(ProjectionProfile,4,"build","build/display-direct3.txt","build/display-direct3.tmp"));
        direct.v[Size]=2; direct.v[Opacity]=1;
        assert(direct.saveFile("build/display-set.txt"));
        Settings loadedDirect; assert(loadedDirect.loadFile("build/display-set.txt"));
        assert(loadedDirect.v[Mode]==2 && loadedDirect.v[Size]==2 && loadedDirect.v[Opacity]==1 &&
               loadedDirect.v[ClusterType]==Cluster6WA && loadedDirect.v[ProjectionProfile]==ProjectionF20F30);
        // Display setters must actually persist through temp file + rename (0.7.10 fix).
        remove("build/display-persist.txt");
        remove("build/display-persist.tmp");
        struct stat tempStat;
        Settings persisted;
        assert(persisted.setIn(Mode,ModePriority,"build","build/display-persist.txt","build/display-persist.tmp"));
        assert(persisted.v[Mode]==ModePriority);
        assert(stat("build/display-persist.tmp",&tempStat)!=0);
        Settings reloaded;
        assert(reloaded.loadFile("build/display-persist.txt"));
        assert(reloaded.v[Mode]==ModePriority && reloaded.v[TypeScroll]==1);
        // Rejecting an out-of-range value must not touch the persisted file.
        assert(!persisted.setIn(Mode,99,"build","build/display-persist.txt","build/display-persist.tmp"));
        assert(persisted.v[Mode]==ModePriority);
        // A failed rename must report false, leave the applied settings unchanged and remove the temp file.
        remove("build/display-fail.tmp");
        Settings failed;
        const unsigned oldSize=failed.v[Size];
        assert(!failed.setIn(Size,2,"build","build/no-such-display-dir/display","build/display-fail.tmp"));
        assert(failed.v[Size]==oldSize);
        assert(stat("build/display-fail.tmp",&tempStat)!=0);
        remove("build/display-persist.txt");
    }
    puts("Window mock OK");
}
