// Compact full-CID overlay layout and transparency checks.
#include "pill.hpp"
#include <cassert>
#include <cstdio>
using namespace display;
static int bright(const Raster &r,int x0,int y0,int x1,int y1,unsigned &red) {
    int n=0;red=0;
    for(int y=y0;y<y1;y++) for(int x=x0;x<x1;x++) {
        if(x<0||y<0||x>=r.width||y>=r.height) continue;
        unsigned c=r.pixels[y*r.width+x];
        unsigned a=c>>24,rr=(c>>16)&255,gg=(c>>8)&255,bb=c&255;
        if(a && (rr>60||gg>60||bb>60)) {
            ++n;
            if(rr>150 && gg<100 && bb<100) ++red;
        }
    }
    return n;
}
int main() {
    Settings s;
    Alert a; a.type=1; a.metres=350; a.limit=60; a.range=1000;
    int x,y,w,h;
    s.v[Size]=0; plaqueRect(s,1280,480,x,y,w,h);
    assert(x==400 && y==12 && w==480 && h==112);
    s.v[Size]=1; plaqueRect(s,1280,480,x,y,w,h);
    assert(x==440 && y==12 && w==400 && h==92);
    s.v[Size]=2; plaqueRect(s,1280,480,x,y,w,h);
    assert(x==360 && y==12 && w==560 && h==132);
    s.v[Size]=0; s.v[Bottom]=1; plaqueRect(s,1280,480,x,y,w,h);
    assert(x==400 && y==480-12-112 && w==480 && h==112);
    s.v[Bottom]=0;
    Raster r=overlay(a,83,true,s,1280,480);
    assert(r.width==1280 && r.height==480);
    assert(r.pixels[0]==0 && r.pixels[11*1280+640]==0);
    assert((r.pixels[12*1280+400]>>24)==0);                  // rounded corner stays transparent
    assert(r.pixels[68*1280+399]==0 && r.pixels[68*1280+880]==0);
    assert((r.pixels[68*1280+875]>>24)==217);                 // plaque background opacity
    unsigned red=0;
    assert(bright(r,412,24,500,112,red)>100 && red>50);       // speed-limit sign
    unsigned overRed=0;
    assert(bright(r,512,74,870,104,overRed)>50 && overRed>30); // overspeed row
    Alert noLimit=a; noLimit.limit=0; noLimit.metres=0;
    Raster plain=overlay(noLimit,75,false,s,1280,480);
    unsigned plainBright=0;
    assert(bright(plain,412,24,500,112,plainBright)==0);      // no invented limit sign
    Settings off=s; off.v[SpeedOff]=1; off.v[BarOff]=1;
    Raster blank=overlay(noLimit,75,false,off,1280,480);
    unsigned anyBright=0;
    assert(bright(blank,412,24,500,112,anyBright)==0);        // no invented limit sign
    assert(bright(blank,500,86,876,120,anyBright)==0);        // no fake speed or scale digits
    Settings op=s; op.v[Opacity]=2;
    Raster full=overlay(a,83,true,op,1280,480);
    assert((full.pixels[68*1280+875]>>24)==255);
    Alert longAlert; longAlert.type=4; longAlert.limit=110; longAlert.metres=1000;
    for(int size=0;size<3;size++) for(int bottom=0;bottom<2;bottom++) {
        Settings t; t.v[Size]=size; t.v[Bottom]=bottom;
        Raster q=overlay(longAlert,130,true,t,1280,480);
        int px,py,pw,ph; plaqueRect(t,1280,480,px,py,pw,ph);
        int minX=1280,minY=480,maxX=-1,maxY=-1;
        for(int yy=0;yy<480;yy++) for(int xx=0;xx<1280;xx++) {
            if(q.pixels[yy*1280+xx]) {
                if(xx<minX) minX=xx; if(xx>maxX) maxX=xx;
                if(yy<minY) minY=yy; if(yy>maxY) maxY=yy;
            }
        }
        assert(minX>=px && maxX<px+pw && minY>=py && maxY<py+ph);
        assert(maxX-minX>=pw-30 && maxY-minY>=ph-30);
    }
    // New average-speed alerts: calculation (41) with limit and exit (42) with a
    // wrapped long title; both must stay inside the plaque at every size/position.
    Alert calcAlert; calcAlert.type=41; calcAlert.limit=80; calcAlert.metres=350; calcAlert.range=1000;
    Alert exitAlert; exitAlert.type=42; exitAlert.limit=60; exitAlert.metres=500; exitAlert.range=1000;
    const Alert* averageAlerts[]={&calcAlert,&exitAlert};
    for(unsigned ai=0;ai<sizeof(averageAlerts)/sizeof(averageAlerts[0]);ai++) {
        for(int size=0;size<3;size++) for(int bottom=0;bottom<2;bottom++) {
            Settings t; t.v[Size]=size; t.v[Bottom]=bottom;
            Raster q=overlay(*averageAlerts[ai],75,false,t,1280,480);
            int px,py,pw,ph; plaqueRect(t,1280,480,px,py,pw,ph);
            int minX=1280,minY=480,maxX=-1,maxY=-1;
            for(int yy=0;yy<480;yy++) for(int xx=0;xx<1280;xx++) {
                if(q.pixels[yy*1280+xx]) {
                    if(xx<minX) minX=xx; if(xx>maxX) maxX=xx;
                    if(yy<minY) minY=yy; if(yy>maxY) maxY=yy;
                }
            }
            assert(minX>=px && maxX<px+pw && minY>=py && maxY<py+ph);
            unsigned red=0;
            assert(bright(q,px+12,py+12,px+12+88,py+12+88,red)>100 && red>50);
        }
    }
    Settings wide; Raster wr=overlay(longAlert,130,true,wide,1440,540);
    assert(wr.width==1440 && wr.height==540);
    int wx,wy,ww,wh; plaqueRect(wide,1440,540,wx,wy,ww,wh);
    assert(ww==540 && wh==126 && wx==450 && wy==14);
    // Keep ARGB frames for visual review.
    struct Out { const char *name; Raster r; };
    Settings bottom; bottom.v[Bottom]=1;
    Settings small; small.v[Size]=1;
    Settings large; large.v[Size]=2;
    Out outs[]={
        {"build/layout-normal.argb",overlay(a,75,false,s,1280,480)},
        {"build/layout-warn.argb",overlay(a,83,true,s,1280,480)},
        {"build/layout-bottom.argb",overlay(a,83,true,bottom,1280,480)},
        {"build/layout-small.argb",overlay(longAlert,130,true,small,1280,480)},
        {"build/layout-large.argb",overlay(longAlert,130,true,large,1280,480)},
        {"build/layout-nolimit.argb",overlay(noLimit,75,false,s,1280,480)}
    };
    for(unsigned i=0;i<sizeof(outs)/sizeof(outs[0]);i++) {
        FILE *f=fopen(outs[i].name,"wb");
        assert(f && fwrite(&outs[i].r.pixels[0],4,outs[i].r.pixels.size(),f)==outs[i].r.pixels.size());
        fclose(f);
    }
    puts("test_pill OK");
    return 0;
}
