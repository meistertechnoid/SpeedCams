#include "pill.hpp"
#include "screen_video.h"
#include <cassert>
#include <string>
#include <vector>
static unsigned pixel[104][480];
static std::string order;
static std::string surfaces="256 1280 1281 1282";
static int posts;
static int lmCommands;
static std::vector<std::vector<std::string>> commands;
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
        snprintf(out,n,"destination region: x=0, y=0, w=1280, h=480\nsurface render order:%s\n",order.c_str());
        return true;
    }
    if(cmd=="get surface 1380" || cmd=="get surface") {
        snprintf(out,n,"native surface: 400\n"); return true;
    }
    return false;
}
}
int screen_create_context(void **c,int){*c=pixel;return 0;}
int screen_destroy_context(void*){return 0;}
int screen_create_window_type(void **w,void*,int){*w=pixel;return 0;}
int screen_destroy_window(void*){return 0;}
int screen_set_window_property_iv(void*,int,const int*){return 0;}
int screen_set_window_property_cv(void*,int,int,const char *id){assert(!strcmp(id,"1380"));return 0;}
int screen_create_window_buffers(void*,int n){assert(n==1);return 0;}
int screen_get_window_property_iv(void*,int,int *v){v[0]=480;v[1]=104;return 0;}
int screen_get_window_property_pv(void*,int,void **p){*p=pixel;return 0;}
int screen_get_buffer_property_iv(void*,int,int *v){*v=1920;return 0;}
int screen_get_buffer_property_pv(void*,int,void **p){*p=pixel;return 0;}
int screen_post_window(void*,void*,int,const int*,int){posts++;return 0;}
#define dlopen(x,y) pixel
#define dlsym(lib,f) nullptr
#include "test_window.inc"
int main(){
    display::Settings s={};
    display::Alert a;a.type=1;a.metres=350;a.limit=60;
    display::Raster r=display::pill(a,83,true,s);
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
        assert(w.show(r,s));
        assert(order==display::orderFromLayout(c.own));
        assert(pixel[51][110]==0xff23aeff);
        w.close();
        assert(order==c.line);
        commands.clear();
        assert(w.show(r,s));
        bool source=false,dest=false,vis=false;
        for(const auto& cmd: commands) {
            if(cmd.size()>=10 && cmd[2]=="surface" && cmd[4]=="source" && cmd[8]=="480" && cmd[9]=="104") source=true;
            if(cmd.size()>=10 && cmd[2]=="surface" && cmd[4]=="destination" && cmd[8]=="480" && cmd[9]=="104") dest=true;
            if(cmd.size()>=6 && cmd[2]=="surface" && cmd[4]=="visibility" && cmd[5]=="1") vis=true;
        }
        assert(source && dest && vis);
        w.close();
        assert(order==c.line);
        // A close after a failed order restore must still not leave the window alive.
        order=" 100(0x64),";
        assert(!w.show(r,s) && w.lastReason()==scdiag::CID_UNKNOWN_ORDER);
        w.close();
    }
    // A foreign app changes the order while shown: close must not restore over it.
    order=" 1281(0x501), 1282(0x502),";
    surfaces="1281 1282";
    assert(w.show(r,s));
    const char *foreign=" 1281(0x501), 1283(0x503), 1282(0x502),";
    order=foreign;
    w.close();
    assert(order==foreign);

    // Occupied ID and missing surfaces are reported separately and leave the order untouched.
    order=" 1281(0x501), 1282(0x502),";
    surfaces="1281 1282 1380";
    assert(!w.show(r,s) && w.lastReason()==scdiag::CID_ID_OCCUPIED);
    assert(order==" 1281(0x501), 1282(0x502),");
    surfaces="1281";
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

    // Another app changes the order while shown; once the new known order is visible, the next update reopens.
    order=" 1281(0x501), 1280(0x500),";
    surfaces="1280 1281 1282";
    assert(w.show(r,s));
    const char *changed=" 1281(0x501), 1282(0x502),";
    order=changed;
    assert(!w.show(r,s) && w.lastReason()==scdiag::CID_ORDER);
    assert(order==changed);
    assert(w.show(r,s));
    assert(order==display::orderFromLayout("0x501,0x564,0x502"));
    w.close();
    assert(order==changed);

    using namespace display;
    Drive d;
    assert(!d.parked() && !d.forward(1));
    d.gear=3;assert(d.parked());
    d.gear=2;d.condition=1;d.raw=800;assert(!d.forward(1));
    d.gear=4;assert(d.forward(1) && !d.forward(2500));
    for(int test=Sign;test<=Scale;test++)
        assert(mask(s,false,test,false)==(1<<(test-Sign)));
    assert(mask(s,true,Normal,false)==0);
    assert(mask(s,true,Joint,false)==15);
    s.v[OnlyOver]=1;
    assert(mask(s,true,0,false)==0 && mask(s,true,0,true)==15);
    for(int sec=0;sec<15;sec++){
        int speed=0;
        demo(a,speed,s,Joint,sec,20);
        assert((speed>a.limit+20)==(sec>=6 && sec<12));
    }
    puts("Window mock OK");
}
