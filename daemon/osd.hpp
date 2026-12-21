// QNX Screen surface setup adapted from nbt-aad volume_osd.cpp.
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "pill.hpp"
#include "lm_geometry.hpp"
#include "screen_video.h"
#include <string.h>
#ifdef SPEEDCAM_HOST_TEST
namespace display {
int lmCommand(const char* const* args);
bool lmCapture(const char* const* args, char* out, size_t n);
}
#else
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <string.h>
extern char **environ;
namespace display {
// LayerManagerControl is spawned without LD_PRELOAD and without a shell. popen()/system() fork
// from the OSD worker thread and can deadlock on QNX (nbt-aad favourite_overlay.cpp).
static int lmRun(const char* const* input, const char* outPath) {
    std::vector<char*> args, env;
    for (int i = 0; input[i]; ++i) args.push_back(const_cast<char*>(input[i]));
    args.push_back(0);
    for (char** e = environ; e && *e; ++e)
        if (strncmp(*e, "LD_PRELOAD=", 11)) env.push_back(*e);
    env.push_back(0);
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions)) return -1;
    const char* target = outPath ? outPath : "/dev/null";
    int flags = O_WRONLY | O_CREAT | O_TRUNC;
    int fd = open(target, flags, 0600);
    if (fd >= 0) {
        posix_spawn_file_actions_adddup2(&actions, fd, 1);
        posix_spawn_file_actions_adddup2(&actions, fd, 2);
    }
    pid_t pid = -1;
    int rc = fd < 0 ? -1 : posix_spawn(&pid, input[0], &actions, NULL, &args[0], &env[0]);
    posix_spawn_file_actions_destroy(&actions);
    if (fd >= 0) close(fd);
    if (rc) return -1;
    int status = 0;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
static int lmCommand(const char* const* args) { return lmRun(args, NULL); }
static bool lmCapture(const char* const* args, char* out, size_t n) {
    if (out && n) out[0] = 0;
    char path[96];
    snprintf(path, sizeof(path), "/dev/shmem/SpeedCam-lm-%d.txt", int(getpid()));
    int rc = lmRun(args, path);
    if (out && n) {
        FILE* f = fopen(path, "r");
        if (f) {
            size_t got = fread(out, 1, n - 1, f);
            out[got] = 0;
            fclose(f);
        }
    }
    remove(path);
    return rc == 0;
}
} // namespace display
#endif
namespace display {
#define SC_SCREEN(F) F(screen_create_context) F(screen_destroy_context) F(screen_create_window_type) F(screen_destroy_window) F(screen_set_window_property_iv) F(screen_set_window_property_cv) F(screen_create_window_buffers) F(screen_get_window_property_iv) F(screen_get_window_property_pv) F(screen_get_buffer_property_iv) F(screen_get_buffer_property_pv) F(screen_post_window)
static const char* const kLayerManager = "/opt/sys/bin/LayerManagerControl";
class Window {
    void *lib;
    screen_context_t ctx;
    screen_window_t win;
    int width,height;
    LmOrderPlan base;
    unsigned reason;
    int observed[4];
    unsigned observedCount;
    void *buffers[2];
    long long nativeId;
    bool active;
#define DECL(f) __typeof__(&::f) f;
    SC_SCREEN(DECL)
#undef DECL
    bool init(int w,int h) {
#ifdef SPEEDCAM_HOST_TEST
#define LOAD(f) f=&::f;
        SC_SCREEN(LOAD)
#undef LOAD
#else
        if(!lib) lib=dlopen("libscreen.so.1",RTLD_NOW);
        if(!lib) lib=dlopen("libscreen.so",RTLD_NOW);
        if(!lib) return false;
#define LOAD(f) f=(__typeof__(f))dlsym(lib,#f); if(!f) return false;
        SC_SCREEN(LOAD)
#undef LOAD
#endif
        int usage=SCREEN_USAGE_NATIVE|SCREEN_USAGE_WRITE,fmt=SCREEN_FORMAT_RGBA8888,size[]={w,h};
        int pos[2]={},actual[2]={};
        return !screen_create_context(&ctx,SCREEN_APPLICATION_CONTEXT) &&
           !screen_create_window_type(&win,ctx,SCREEN_APPLICATION_WINDOW) &&
           !screen_set_window_property_cv(win,SCREEN_PROPERTY_ID_STRING,4,"1380") &&
           !screen_set_window_property_iv(win,SCREEN_PROPERTY_USAGE,&usage) &&
           !screen_set_window_property_iv(win,SCREEN_PROPERTY_FORMAT,&fmt) &&
           // See nbt-aad tools/favourite_overlay.cpp for the window dimension ABI (5/40/42/41).
           !screen_set_window_property_iv(win,5,size) &&
           !screen_set_window_property_iv(win,40,size) &&
           !screen_set_window_property_iv(win,42,size) &&
           !screen_set_window_property_iv(win,41,pos) &&
           !screen_set_window_property_iv(win,SCREEN_PROPERTY_POSITION,pos) &&
           !screen_create_window_buffers(win,1) &&
           !screen_get_window_property_iv(win,5,actual) && actual[0]==w && actual[1]==h &&
           !screen_get_window_property_pv(win,SCREEN_PROPERTY_RENDER_BUFFERS,buffers);
    }
    bool post(const Raster *p) {
        void *buf=buffers[0],*data=0;
        int stride=0,rect[]={0,0,width,height};
        if(!buf || screen_get_buffer_property_pv(buf,SCREEN_PROPERTY_POINTER,&data) || !data ||
           screen_get_buffer_property_iv(buf,SCREEN_PROPERTY_STRIDE,&stride) ||
           stride<width*4 || stride>32768) return false;
        if(!p) {
            for(int y=0;y<height;y++) memset((char*)data+stride*y,0,(size_t)width*4);
            return !screen_post_window(win,buf,1,rect,0);
        }
        if(p->width!=width || p->height!=height) return false;
        for(int y=0;y<height;y++) {
            unsigned *line=(unsigned*)((char*)data+stride*y);
            for(int x=0;x<width;x++) {
                // Raster stores 0xAARRGGBB, which is B,G,R,A bytes in memory on
                // this little-endian panel. QNX RGBA8888 expects those bytes as
                // they are; swapping R and B made red signs and text blue.
                line[x]=p->pixels[y*width+x];
            }
        }
        return !screen_post_window(win,buf,1,rect,0);
    }
    void rememberOrder(const int* ids,int n) {
        observedCount=(ids && n>0 && n<=4)?(unsigned)n:0;
        for(unsigned i=0;i<observedCount;i++) observed[i]=ids[i];
    }
    bool readRawOrder(int* ids,int& n) {
        const char* args[]={kLayerManager,"get","layer","0x80000000",NULL};
        char dump[8192]={0};
        if(!lmCapture(args,dump,sizeof(dump))) {observedCount=0;return false;}
        n=lmParseRenderOrder(dump,ids,4);
        if(n<0) {observedCount=0;return false;}
        rememberOrder(ids,n);
        return true;
    }
    bool readOrder(bool own,LmOrderPlan& plan) {
        int ids[4]={};int n=0;
        if(!readRawOrder(ids,n)) return false;
        return lmPlanOrder(ids,n,own,plan);
    }
    void orderText(char* out,size_t size) const {
        if(!out || !size) return;
        out[0]=0;size_t used=0;
        for(unsigned i=0;i<observedCount && i<4;i++) {
            char tok[16];
            int len=snprintf(tok,sizeof(tok),"%s%d",i?",":"",observed[i]);
            if(len<=0 || used+(size_t)len>=size) break;
            memcpy(out+used,tok,(size_t)len);used+=(size_t)len;out[used]=0;
        }
    }
    bool getSurfaceList(char* out,size_t size) {
        const char* args[]={kLayerManager,"get","surfaces",NULL};
        return lmCapture(args,out,size);
    }
    bool getSurfaceId(long long& id) {
        const char* args[]={kLayerManager,"get","surface","1380",NULL};
        char info[8192]={0};
        if(!lmCapture(args,info,sizeof(info))) return false;
        id=lmNativeSurfaceId(info);
        return true;
    }
    bool applyRegions() {
        char ws[16],hs[16];
        snprintf(ws,sizeof(ws),"%d",width);snprintf(hs,sizeof(hs),"%d",height);
        const char* setSource[]={kLayerManager,"set","surface","1380","source","region","0","0",ws,hs,NULL};
        const char* setDest[]={kLayerManager,"set","surface","1380","destination","region","0","0",ws,hs,NULL};
        const char* setVisible[]={kLayerManager,"set","surface","1380","visibility","1",NULL};
        return !lmCommand(setSource) && !lmCommand(setDest) && !lmCommand(setVisible);
    }
    bool applyOrder(const LmOrderPlan& plan) {
        char ownOrder[64]={0};
        if(!lmFormatOrder(plan.own,plan.ownCount,ownOrder,sizeof(ownOrder))) return false;
        const char* setOrder[]={kLayerManager,"set","layer","0x80000000","render","order",ownOrder,NULL};
        if(lmCommand(setOrder)) return false;
        LmOrderPlan verify;
        if(!readOrder(true,verify) || !lmOrderSame(verify.own,verify.ownCount,plan.own,plan.ownCount)) return false;
        base=plan;
        rememberOrder(plan.own,plan.ownCount);
        return true;
    }
    bool ownSurfaceListed(bool& listed) {
        char surfaces[8192]={0};
        if(!getSurfaceList(surfaces,sizeof(surfaces))) {setReason(scdiag::CID_SCREEN);return false;}
        listed=lmHasSurfaceId(surfaces,1380) || lmHasSurfaceId(surfaces,0x564);
        return true;
    }
    void setReason(unsigned r) {reason=r;}
    bool checkOwnedSurface() {
        bool listed=false;
        if(!ownSurfaceListed(listed)) return false;
        if(!listed) return true;
        long long id=0;
        if(!getSurfaceId(id)) {reason=scdiag::CID_SCREEN;return false;}
        if(id!=nativeId || id<=0 || id==4294967295LL) {
            reason=scdiag::CID_ID_OCCUPIED;
            char order[64]={0};orderText(order,sizeof(order));
            scdiag::log("CID id_occupied surface=1380 native=%lld own=%lld order=%s",id,nativeId,order);
            return false;
        }
        return true;
    }
    bool open() {
        int ids[4]={};int n=0;
        if(!readRawOrder(ids,n)) {reason=scdiag::CID_UNKNOWN_ORDER;return false;}
        LmOrderPlan cur;
        if(!lmPlanOrder(ids,n,false,cur)) {reason=scdiag::CID_UNKNOWN_ORDER;return false;}
        char surfaces[8192]={0};
        if(!getSurfaceList(surfaces,sizeof(surfaces))) {reason=scdiag::CID_SCREEN;return false;}
        for(int i=0;i<cur.surfaceCount;i++)
            if(!lmHasSurfaceId(surfaces,cur.surfaces[i])) {reason=scdiag::CID_SURFACE_MISSING;return false;}
        if(lmHasSurfaceId(surfaces,1380) || lmHasSurfaceId(surfaces,0x564)) {
            reason=scdiag::CID_ID_OCCUPIED;
            char order[64]={0};orderText(order,sizeof(order));
            scdiag::log("CID id_occupied surface=1380 foreign order=%s",order);
            return false;
        }
        const char* getLayer[]={kLayerManager,"get","layer","0x80000000",NULL};
        char dump[8192]={0};
        if(!lmCapture(getLayer,dump,sizeof(dump))) {reason=scdiag::CID_SCREEN;return false;}
        LmGeometry geom=lmParseSurface(dump);
        int panelW=geom.dst.valid?geom.dst.w:0,panelH=geom.dst.valid?geom.dst.h:0;
        if(panelW<640 || panelW>4096 || panelH<240 || panelH>2160 || !init(panelW,panelH)) {
            reason=scdiag::CID_SCREEN;return false;
        }
        width=panelW;height=panelH;
        if(!post(NULL) || !applyRegions()) {reason=scdiag::CID_SCREEN;return false;}
        usleep(100000);
        long long id=0;
        if(!getSurfaceId(id) || id<=0 || id==4294967295LL) {reason=scdiag::CID_SCREEN;return false;}
        nativeId=id;
        if(!applyOrder(cur)) {reason=scdiag::CID_ORDER;return false;}
        active=true;
        reason=scdiag::CID_NONE;
        char order[64]={0};orderText(order,sizeof(order));
        scdiag::log("CID open surface=1380 native=%lld panel=%dx%d src=0,0,%d,%d dst=0,0,%d,%d order=%s",nativeId,width,height,width,height,width,height,order);
        return true;
    }
    bool activate() {
        bool listed=false;
        if(!ownSurfaceListed(listed)) return false;
        if(!listed) {
            if(!post(NULL)) {reason=scdiag::CID_SCREEN;return false;}
            usleep(100000);
            long long id=0;
            if(!getSurfaceId(id) || id<=0 || id==4294967295LL) {reason=scdiag::CID_SCREEN;return false;}
            nativeId=id;
        } else {
            long long id=0;
            if(!getSurfaceId(id)) {reason=scdiag::CID_SCREEN;return false;}
            if(id!=nativeId || id<=0 || id==4294967295LL) {
                reason=scdiag::CID_ID_OCCUPIED;
                char order[64]={0};orderText(order,sizeof(order));
                scdiag::log("CID id_occupied surface=1380 native=%lld own=%lld order=%s",id,nativeId,order);
                return false;
            }
        }
        if(!applyRegions()) {reason=scdiag::CID_SCREEN;return false;}
        int ids[4]={};int n=0;
        if(!readRawOrder(ids,n)) {reason=scdiag::CID_UNKNOWN_ORDER;return false;}
        LmOrderPlan cur;
        if(lmPlanOrder(ids,n,true,cur)) {
            if(!applyOrder(cur)) {reason=scdiag::CID_ORDER;return false;}
        } else if(lmPlanOrder(ids,n,false,cur)) {
            if(!applyOrder(cur)) {reason=scdiag::CID_ORDER;return false;}
        } else {
            reason=scdiag::CID_UNKNOWN_ORDER;
            return false;
        }
        active=true;
        reason=scdiag::CID_NONE;
        char order[64]={0};orderText(order,sizeof(order));
        scdiag::log("CID reuse surface=1380 native=%lld panel=%dx%d src=0,0,%d,%d dst=0,0,%d,%d order=%s",
                    nativeId,width,height,width,height,width,height,order);
        return true;
    }
    bool verifyOrder() {
        LmOrderPlan now;
        if(readOrder(true,now) && lmOrderSame(now.own,now.ownCount,base.own,base.ownCount)) return true;
        int ids[4]={};int n=0;
        if(!readRawOrder(ids,n)) {reason=scdiag::CID_UNKNOWN_ORDER;return false;}
        LmOrderPlan ownNow;
        if(lmPlanOrder(ids,n,true,ownNow)) {
            bool listed=false;
            if(!ownSurfaceListed(listed)) return false;
            if(listed && !checkOwnedSurface()) return false;
            base=ownNow;
            char order[64]={0};orderText(order,sizeof(order));
            scdiag::log("CID order updated order=%s",order);
            reason=scdiag::CID_NONE;
            return true;
        }
        LmOrderPlan fresh;
        if(lmPlanOrder(ids,n,false,fresh)) {
            bool listed=false;
            if(!ownSurfaceListed(listed)) return false;
            if(listed && !checkOwnedSurface()) return false;
            if(!applyOrder(fresh)) {reason=scdiag::CID_ORDER;return false;}
            char order[64]={0};orderText(order,sizeof(order));
            scdiag::log("CID order updated order=%s",order);
            reason=scdiag::CID_NONE;
            return true;
        }
        reason=scdiag::CID_UNKNOWN_ORDER;
        return false;
    }
public:
    Window():lib(0),ctx(0),win(0),width(0),height(0),reason(scdiag::CID_HIDDEN),observedCount(0),nativeId(0),active(false){
        for(unsigned i=0;i<4;i++) observed[i]=0;
        buffers[0]=buffers[1]=0;
    }
    unsigned lastReason() const {return reason;}
    void lastOrder(int* out,unsigned& count) const {
        count=observedCount;
        if(!out) return;
        for(unsigned i=0;i<observedCount;i++) out[i]=observed[i];
    }
    void hide() {
        if(!win) return;
        if(!active) {reason=scdiag::CID_HIDDEN;return;}
        post(NULL);
        bool restored=false;
        if(base.baseCount) {
            LmOrderPlan now;
            if(readOrder(true,now) && lmOrderSame(now.own,now.ownCount,base.own,base.ownCount)) {
                char restore[64]={0};
                if(lmFormatOrder(base.base,base.baseCount,restore,sizeof(restore))) {
                    const char* args[]={kLayerManager,"set","layer","0x80000000","render","order",restore,NULL};
                    if(!lmCommand(args)) {restored=true;rememberOrder(base.base,base.baseCount);}
                }
            }
        }
        const char* hideSurface[]={kLayerManager,"set","surface","1380","visibility","0",NULL};
        lmCommand(hideSurface);
        active=false;
        reason=scdiag::CID_HIDDEN;
        char order[64]={0};orderText(order,sizeof(order));
        scdiag::log("CID hide surface=1380 native=%lld restored=%d order=%s",nativeId,restored?1:0,order);
    }
    void close() {
        if(win) {
            hide();
            long long old=nativeId;
            screen_destroy_window(win);
            screen_destroy_context(ctx);
            scdiag::log("CID close surface=1380 native=%lld",old);
        }
        ctx=win=0;base=LmOrderPlan();width=height=0;nativeId=0;active=false;
    }
    bool show(const Raster &p,const Settings &s) {
        (void)s;
        if(!win) {
            if(!open()) {return false;}
        } else if(!active) {
            if(!activate()) return false;
        } else {
            if(!verifyOrder()) return false;
        }
        if(!post(&p)) {reason=scdiag::CID_POST;return false;}
        reason=scdiag::CID_SHOWN;
        return true;
    }
    bool show(const Alert &a,int speed,bool over,const Settings &s) {
        if(!win) {
            if(!open()) return false;
        } else if(!active) {
            if(!activate()) return false;
        } else {
            if(!verifyOrder()) return false;
        }
        Raster p=overlay(a,speed,over,s,width,height);
        if(!post(&p)) {reason=scdiag::CID_POST;return false;}
        reason=scdiag::CID_SHOWN;
        return true;
    }
};
// Keep LayerManager processes off the GPS/IPC loop.
class Worker {
    pthread_mutex_t lock;
    pthread_cond_t wake;
    pthread_t thread;
    bool started,quit,show;
    unsigned stamp,serial,lastPush;
    Alert alert;
    int speed;
    bool warning;
    Settings options;
    int diagResult;
    unsigned diagReason;
    int diagOrder[4];
    unsigned diagOrderCount;
    static void formatOrder(const int* ids,unsigned n,char* out,size_t size) {
        if(!out || !size) return;
        out[0]=0;
        size_t used=0;
        for(unsigned i=0;i<n && i<4;i++) {
            char tok[16];
            int len=snprintf(tok,sizeof(tok),"%s%d",i?",":"",ids[i]);
            if(len<=0 || used+(size_t)len>=size) break;
            memcpy(out+used,tok,(size_t)len);
            used+=(size_t)len;
            out[used]=0;
        }
    }
    static void *run(void *arg) {
        Worker &w=*static_cast<Worker*>(arg);
        Window window;
        unsigned seen=0;
        int previousResult=0;
        unsigned previousReason=scdiag::CID_HIDDEN;
        bool first=true;
        for(;;) {
            pthread_mutex_lock(&w.lock);
            while(!w.quit && seen==w.serial) pthread_cond_wait(&w.wake,&w.lock);
            if(w.quit) {pthread_mutex_unlock(&w.lock);break;}
            seen=w.serial;
            bool on=w.show;
            Settings opts=w.options;
            Alert a=w.alert;
            int kmh=w.speed;
            bool over=w.warning;
            unsigned now=w.stamp;
            pthread_mutex_unlock(&w.lock);
            int result=0;
            unsigned reason=scdiag::CID_HIDDEN;
            if(on && scdiag::now()-now<1800) {
                result=window.show(a,kmh,over,opts)?1:-1;
                reason=result==1?scdiag::CID_SHOWN:window.lastReason();
            } else {
                window.hide();
                reason=scdiag::CID_HIDDEN;
            }
            int order[4]={0,0,0,0};
            unsigned orderCount=0;
            window.lastOrder(order,orderCount);
            pthread_mutex_lock(&w.lock);
            w.diagResult=result;
            w.diagReason=reason;
            w.diagOrderCount=orderCount;
            for(unsigned i=0;i<orderCount;i++) w.diagOrder[i]=order[i];
            pthread_mutex_unlock(&w.lock);
            if(first || result!=previousResult || reason!=previousReason) {
                char text[48]={0};
                formatOrder(order,orderCount,text,sizeof(text));
                scdiag::log("CID result=%d reason=%s order=%s",result,scdiag::cidReasonName(reason),text);
                previousResult=result;
                previousReason=reason;
                first=false;
            }
        }
        window.close();
        return NULL;
    }
public:
    Worker():started(false),quit(false),show(false),stamp(0),serial(0),lastPush(0),speed(0),warning(false),
             diagResult(0),diagReason(scdiag::CID_HIDDEN),diagOrderCount(0) {
        for(unsigned i=0;i<4;i++) diagOrder[i]=0;
        pthread_mutex_init(&lock,NULL);pthread_cond_init(&wake,NULL);
    }
    void diagnostics(int& result,unsigned& reason,int* order,unsigned& count) {
        pthread_mutex_lock(&lock);
        result=diagResult;reason=diagReason;count=diagOrderCount;
        if(order) for(unsigned i=0;i<count;i++) order[i]=diagOrder[i];
        pthread_mutex_unlock(&lock);
    }
    ~Worker() {close();}
    void push(bool want,const Alert &a,int kmh,bool over,const Settings &o) {
        if(!started) {
            if(!want) return;
            started=pthread_create(&thread,NULL,run,this)==0;
            if(!started) {scdiag::log("CID thread failed");return;}
        }
        const unsigned now=scdiag::now();
        pthread_mutex_lock(&lock);
        bool changed=show!=want || speed!=kmh || warning!=over ||
            alert.id!=a.id || alert.type!=a.type || alert.metres!=a.metres || alert.limit!=a.limit ||
            alert.range!=a.range || alert.rear!=a.rear ||
            memcmp(options.v,o.v,sizeof(o.v))!=0;
        show=want;alert=a;speed=kmh;warning=over;options=o;stamp=now;
        // LayerManager work is expensive: wake immediately on a change and otherwise revalidate once a second.
        if(changed || !lastPush || now-lastPush>=1000) {
            ++serial;
            lastPush=now;
            pthread_cond_signal(&wake);
        }
        pthread_mutex_unlock(&lock);
    }
    void close() {
        if(!started) return;
        started=false;
        pthread_mutex_lock(&lock);quit=true;pthread_cond_signal(&wake);pthread_mutex_unlock(&lock);
        pthread_join(thread,NULL);
    }
};
#undef SC_SCREEN
} // namespace display
