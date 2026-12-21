#pragma once
#include "cluster.hpp"
#include <string.h>
namespace display {
#include "glyphs.inc"
static int glyphWidth(uint16_t code) {
    for(size_t j=0;j<sizeof(glyphs)/sizeof(*glyphs);j++)
        if(glyphs[j].code==code) return int(glyphs[j].width);
    return 0;
}
static int textWidth(const char *s,int pct) {
    TextUnits u=textUnits(s,64);
    int w=0;
    for(size_t i=0;i<u.size();i++) {
        int gw=glyphWidth(u[i]);
        w+=(gw*pct+50)/100;
    }
    return w;
}
static int textWidthPart(const char *s,size_t len,int pct) {
    char part[192];
    if(len>=sizeof(part)) len=sizeof(part)-1;
    memcpy(part,s,len);
    part[len]=0;
    return textWidth(part,pct);
}
// Long alert names (for example the average-speed exit camera) are split at a
// word boundary into two lines instead of shrinking below the readable size.
static bool splitTitle(const char *name,int pct,int gap,int distW,int rightW,char *line1,char *line2) {
    if(!name || !line1 || !line2) return false;
    const size_t len=strlen(name);
    size_t best=0;
    int bestWidth=0;
    for(size_t i=1;i+1<len;i++) {
        if(name[i]!=' ' || name[i-1]==' ' || name[i+1]==' ') continue;
        const int w1=textWidthPart(name,i,pct);
        const int w2=textWidthPart(name+i+1,len-i-1,pct);
        if(w1+gap+distW>rightW || w2>rightW) continue;
        const int score=w1>w2?w1:w2;
        if(!best || score<bestWidth) {best=i;bestWidth=score;}
    }
    if(!best || best>=192 || len-best-1>=192) return false;
    memcpy(line1,name,best);
    line1[best]=0;
    const size_t n2=len-best-1;
    memcpy(line2,name+best+1,n2);
    line2[n2]=0;
    return true;
}
static void print(Raster &r,int x,int y,const char *s,unsigned color,int pct=100) {
    TextUnits u=textUnits(s,64);
    const int th=(30*pct+50)/100;
    for(size_t i=0;i<u.size();i++) for(size_t j=0;j<sizeof(glyphs)/sizeof(*glyphs);j++) {
        const Glyph &g=glyphs[j];
        if(g.code!=u[i]) continue;
        const int gw=(int(g.width)*pct+50)/100;
        for(int sy=0;sy<th;sy++) {
            const int yy=sy*30/th;
            for(int sx=0;sx<gw;sx++) {
                const int xx=sx==gw-1?int(g.width)-1:(sx*int(g.width))/gw;
                const unsigned alpha=g.mask[yy][xx];
                if(!alpha) continue;
                const unsigned c=shieldtext::blend(0xff101010,color,alpha);
                r.dot(x+sx,y+sy,c);
            }
        }
        x+=gw;
        break;
    }
}
struct PlaqueSpec { int w,h,sign,bar; };
static const PlaqueSpec plaqueSpecs[3]={
    {480,112,88,8},   // 0: Standard / Обычный
    {400,92,72,6},    // 1: Small / Малый
    {560,132,104,10}  // 2: Large / Крупный
};
static void plaqueRect(const Settings &o,int width,int height,int &x,int &y,int &w,int &h) {
    const int idx=o.v[Size]>=0 && o.v[Size]<3?int(o.v[Size]):0;
    const PlaqueSpec &p=plaqueSpecs[idx];
    double sw=double(width)/1280.0, sh=double(height)/480.0;
    double scale=sw<sh?sw:sh;
    if(scale<=0) scale=1.0;
    w=int(p.w*scale+0.5);
    h=int(p.h*scale+0.5);
    const int edge=int(12*scale+0.5);
    x=(width-w)/2;
    y=o.v[Bottom]?height-edge-h:edge;
    if(w<1) w=1;
    if(h<1) h=1;
}
static Raster overlay(const Alert &a,int speed,bool over,const Settings &o,int width,int height) {
    if(width<=0 || height<=0) return Raster(1,1);
    Raster r(width,height);
    int px,py,pw,ph;
    plaqueRect(o,width,height,px,py,pw,ph);
    const unsigned alpha[]={217,179,255};
    const uint32_t bg=(uint32_t(alpha[o.v[Opacity]])<<24)|0x101010u;
    const int radius=std::max(4,ph/6);
    for(int yy=0;yy<ph;yy++) for(int xx=0;xx<pw;xx++) {
        int dx=0,dy=0;
        if(xx<radius) dx=radius-xx;
        else if(xx>=pw-radius) dx=xx-(pw-radius-1);
        if(yy<radius) dy=radius-yy;
        else if(yy>=ph-radius) dy=yy-(ph-radius-1);
        if(dx && dy && dx*dx+dy*dy>radius*radius) continue;
        r.dot(px+xx,py+yy,bg);
    }
    const int idx=o.v[Size]>=0 && o.v[Size]<3?int(o.v[Size]):0;
    const PlaqueSpec &spec=plaqueSpecs[idx];
    double sw=double(width)/1280.0, sh=double(height)/480.0;
    double scale=sw<sh?sw:sh;
    if(scale<=0) scale=1.0;
    const int signSize=int(spec.sign*scale+0.5);
    const int barH=std::max(1,int(spec.bar*scale+0.5));
    const int pad=(ph-signSize)/2;
    int fontPct=int(100*scale+0.5);
    if(fontPct<60) fontPct=60;
    if(fontPct>150) fontPct=150;
    const char *name=nbt::cameras::kindRu(a.type);
    char distance[32];
    snprintf(distance,sizeof(distance),"%d м",a.metres);
    char speedText[32]="";
    if(speed>=0) snprintf(speedText,sizeof(speedText),"%d км/ч",speed);
    const char *overText="Превышение!";
    const int gap=std::max(4,int(ph/14));
    const int x0=px+pad+signSize+gap;
    const int right=px+pw-pad;
    const int rightW=std::max(1,right-x0);
    const char *reserve="1000 м";
    char line1[192]="",line2[192]="";
    bool wrapped=false;
    for(;;) {
        const int titleW=textWidth(name,fontPct);
        const int distW=textWidth(reserve,fontPct);
        const int overW=over?textWidth(overText,fontPct):0;
        const int speedW=(!o.v[SpeedOff] && speedText[0])?textWidth(speedText,fontPct):0;
        const int topNeed=titleW+gap+distW;
        const int bottomNeed=over?(overW+(speedW?gap+speedW:0)):speedW;
        if(topNeed<=rightW && bottomNeed<=rightW) {wrapped=false;break;}
        if(fontPct<=60) {
            wrapped=bottomNeed<=rightW && splitTitle(name,fontPct,gap,distW,rightW,line1,line2);
            break;
        }
        fontPct-=5;
    }
    if(a.limit>0 && signSize>0) {
        Raster bitmap=wb::cameraSignBitmap(a.limit,signSize);
        const int sx=px+pad,sy=py+pad;
        for(int yy=0;yy<signSize;yy++) for(int xx=0;xx<signSize;xx++) {
            const unsigned c=bitmap.pixels[yy*signSize+xx];
            const unsigned ca=c>>24;
            if(!ca) continue;
            r.dot(sx+xx,sy+yy,shieldtext::blend(0xff101010,c,ca));
        }
    }
    const int th=(30*fontPct+50)/100;
    int topY,barY,bottomY,title2Y=0;
    if(wrapped) {
        const int vgap=std::max(1,th/9);
        const int content=th*3+barH+vgap*2;
        topY=py+(ph-content)/2;
        if(topY<py+2) topY=py+2;
        title2Y=topY+th+vgap;
        barY=title2Y+th+vgap;
        bottomY=barY+barH+vgap;
    } else {
        const int total=th*2+barH;
        int freeSpace=ph-total;
        if(freeSpace<0) freeSpace=0;
        topY=py+freeSpace/4;
        barY=py+(ph-barH)/2;
        bottomY=py+ph-(freeSpace/4)-th;
    }
    if(wrapped) {
        print(r,x0,topY,line1,0xffffffffu,fontPct);
        print(r,x0,title2Y,line2,0xffffffffu,fontPct);
    } else {
        print(r,x0,topY,name,0xffffffffu,fontPct);
    }
    print(r,right-textWidth(distance,fontPct),topY,distance,0xffffffffu,fontPct);
    if(!o.v[BarOff]) {
        const int fill=rightW*std::min(20,segments(a))/20;
        for(int xx=0;xx<rightW;xx++) {
            const unsigned c=xx<fill?0xffffae23u:0xff505050u;
            for(int yy=0;yy<barH;yy++) r.dot(x0+xx,barY+yy,c);
        }
    }
    if(over) {
        print(r,x0,bottomY,overText,0xffff4040u,fontPct);
        if(!o.v[SpeedOff] && speedText[0])
            print(r,right-textWidth(speedText,fontPct),bottomY,speedText,0xffff4040u,fontPct);
    } else if(!o.v[SpeedOff] && speedText[0]) {
        print(r,x0,bottomY,speedText,0xffffffffu,fontPct);
    }
    return r;
}
}
