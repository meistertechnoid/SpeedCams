#pragma once
#include "cluster.hpp"
namespace display {
#include "glyphs.inc"
static void print(Raster &r,int x,int y,const char *s,unsigned color) {
    TextUnits u=textUnits(s,64);
    for(size_t i=0;i<u.size();i++) for(size_t j=0;j<sizeof(glyphs)/sizeof(*glyphs);j++) {
        const Glyph &g=glyphs[j];
        if(g.code!=u[i]) continue;
        for(int h=0;h<30;h++) for(unsigned w=0;w<g.width;w++) {
            unsigned alpha=g.mask[h][w];
            if(alpha) r.dot(x+w,y+h,shieldtext::blend(0xff101010,color,alpha));
        }
        x+=g.width;
        break;
    }
}
static Raster pill(const Alert &a,int speed,bool over,const Settings &o) {
    Raster r(480,104);
    const unsigned alpha[]={217,179,255};
    for(int y=0;y<104;y++) for(int x=0;x<480;x++) {
        int dx=std::max(0,std::max(14-x,x-465)),dy=std::max(0,std::max(14-y,y-89));
        if(dx*dx+dy*dy<=196) r.dot(x,y,(alpha[o.v[Opacity]]<<24)|0x101010);
    }
    if(a.limit>0) {
        Raster sign=wb::cameraSignBitmap(a.limit,80);
        for(int y=0;y<80;y++) for(int x=0;x<80;x++) {
            unsigned c=sign.pixels[y*80+x];
            if(c>>24) r.dot(x+12,y+12,shieldtext::blend(0xff101010,c,c>>24));
        }
    }
    const char* names[]={"Камера","Стационарная","Светофор","Красный свет","Средняя скорость","Мобильная"};
    print(r,106,10,names[a.type>=1 && a.type<=5?a.type:0],0xffffffff);
    char s[32];
    snprintf(s,sizeof(s),"%d м",a.metres);
    print(r,368,10,s,0xffffffff);
    if(!o.v[BarOff]) for(int y=49;y<54;y++) for(int x=106;x<462;x++)
        r.dot(x,y,(x-106)<segments(a)*356/20?0xffffae23:0xff505050);
    if(over) print(r,106,63,"Превышение!",0xffff4040);
    if(!o.v[SpeedOff] && speed>=0) {
        snprintf(s,sizeof(s),"%d км/ч",speed);
        print(r,over?339:106,63,s,over?0xffff4040:0xffffffff);
    }
    return r;
}
}
