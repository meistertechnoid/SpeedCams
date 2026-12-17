// QNX Screen surface setup adapted from nbt-aad volume_osd.cpp.
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "pill.hpp"
#include "lm_geometry.hpp"
#include "screen_video.h"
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
    int geometry;
    LmOrderPlan base;
    unsigned reason;
    int observed[4];
    unsigned observedCount;
    void *buffers[2];
#define DECL(f) __typeof__(&::f) f;
    SC_SCREEN(DECL)
#undef DECL
    bool init() {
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
        int usage=SCREEN_USAGE_NATIVE|SCREEN_USAGE_WRITE,fmt=SCREEN_FORMAT_RGBA8888,size[]={480,104};
        int pos[2]={},actual[2]={};
        return !screen_create_context(&ctx,SCREEN_APPLICATION_CONTEXT) &&
           !screen_create_window_type(&win,ctx,SCREEN_APPLICATION_WINDOW) &&
           !screen_set_window_property_cv(win,SCREEN_PROPERTY_ID_STRING,4,"1380") &&
           !screen_set_window_property_iv(win,SCREEN_PROPERTY_USAGE,&usage) &&
           !screen_set_window_property_iv(win,SCREEN_PROPERTY_FORMAT,&fmt) &&
           // See nbt-aad tools/favourite_overlay.cpp for the short-window ABI.
           !screen_set_window_property_iv(win,5,size) &&
           !screen_set_window_property_iv(win,40,size) &&
           !screen_set_window_property_iv(win,42,size) &&
           !screen_set_window_property_iv(win,41,pos) &&
           !screen_create_window_buffers(win,1) &&
           !screen_get_window_property_iv(win,5,actual) && actual[0]==480 && actual[1]==104 &&
           !screen_get_window_property_pv(win,SCREEN_PROPERTY_RENDER_BUFFERS,buffers);
    }
    bool post(const Raster *p) {
        void *buf=buffers[0],*data=0;
        int stride=0,rect[]={0,0,480,104};
        if(!buf || screen_get_buffer_property_pv(buf,SCREEN_PROPERTY_POINTER,&data) || !data ||
           screen_get_buffer_property_iv(buf,SCREEN_PROPERTY_STRIDE,&stride) || stride<1920 || stride>32768) return false;
        for(int y=0;y<104;y++) {
            unsigned *line=(unsigned*)((char*)data+stride*y);
            for(int x=0;x<480;x++) {
                unsigned c=p?p->pixels[y*480+x]:0;
                line[x]=(c&0xff00ff00)|((c&255)<<16)|((c>>16)&255);
            }
        }
        return !screen_post_window(win,buf,1,rect,0);
    }
    void rememberOrder(const int* ids,int n) {
        observedCount=(ids && n>0 && n<=4)?(unsigned)n:0;
        for(unsigned i=0;i<observedCount;i++) observed[i]=ids[i];
    }
    bool readOrder(bool own,LmOrderPlan& plan) {
        const char* args[]={kLayerManager,"get","layer","0x80000000",NULL};
        char dump[8192]={0};
        if(!lmCapture(args,dump,sizeof(dump))) {observedCount=0;return false;}
        int ids[4]={};
        int n=lmParseRenderOrder(dump,ids,4);
        if(n<0) {observedCount=0;return false;}
        rememberOrder(ids,n);
        return lmPlanOrder(ids,n,own,plan);
    }
    // Preserve the AA volume surface above SpeedCam and decline unrecognised orders.
    bool open(const Settings &s) {
        LmOrderPlan cur;
        if(!readOrder(false,cur)) {reason=scdiag::CID_UNKNOWN_ORDER;return false;}
        const char* getSurfaces[]={kLayerManager,"get","surfaces",NULL};
        char surfaces[8192]={0};
        if(!lmCapture(getSurfaces,surfaces,sizeof(surfaces))) {reason=scdiag::CID_SCREEN;return false;}
        for(int i=0;i<cur.surfaceCount;i++)
            if(!lmHasSurfaceId(surfaces,cur.surfaces[i])) {reason=scdiag::CID_SURFACE_MISSING;return false;}
        if(lmHasSurfaceId(surfaces,1380) || lmHasSurfaceId(surfaces,0x564)) {reason=scdiag::CID_ID_OCCUPIED;return false;}
        const char* getLayer[]={kLayerManager,"get","layer","0x80000000",NULL};
        char dump[8192]={0};
        if(!lmCapture(getLayer,dump,sizeof(dump))) {reason=scdiag::CID_SCREEN;return false;}
        LmGeometry geom=lmParseSurface(dump);
        int width=geom.dst.valid?geom.dst.w:0,height=geom.dst.valid?geom.dst.h:0;
        if(width<640 || width>4096 || height<240 || height>2160 || !init() || !post(NULL)) {
            reason=scdiag::CID_SCREEN;return false;
        }
        const int sizes[]={480,384,576};
        int w=sizes[s.v[Size]]*width/1280,h=w*104/480;
        char xs[16],ys[16],ws[16],hs[16];
        snprintf(xs,sizeof(xs),"%d",(width-w)/2);snprintf(ys,sizeof(ys),"%d",s.v[Bottom]?height-h-12:12);
        snprintf(ws,sizeof(ws),"%d",w);snprintf(hs,sizeof(hs),"%d",h);
        const char* setSource[]={kLayerManager,"set","surface","1380","source","region","0","0","480","104",NULL};
        const char* setDest[]={kLayerManager,"set","surface","1380","destination","region",xs,ys,ws,hs,NULL};
        const char* setVisible[]={kLayerManager,"set","surface","1380","visibility","1",NULL};
        if(lmCommand(setSource) || lmCommand(setDest) || lmCommand(setVisible)) {reason=scdiag::CID_SCREEN;return false;}
        usleep(100000);
        const char* getSurface[]={kLayerManager,"get","surface","1380",NULL};
        char info[8192]={0};
        if(!lmCapture(getSurface,info,sizeof(info))) {reason=scdiag::CID_SCREEN;return false;}
        long long id=lmNativeSurfaceId(info);
        if(id<=0 || id==4294967295LL) {reason=scdiag::CID_SCREEN;return false;}
        char ownOrder[64]={0};
        if(!lmFormatOrder(cur.own,cur.ownCount,ownOrder,sizeof(ownOrder))) {reason=scdiag::CID_ORDER;return false;}
        const char* setOrder[]={kLayerManager,"set","layer","0x80000000","render","order",ownOrder,NULL};
        if(lmCommand(setOrder)) {reason=scdiag::CID_ORDER;return false;}
        LmOrderPlan verify;
        if(!readOrder(true,verify) || !lmOrderSame(verify.own,verify.ownCount,cur.own,cur.ownCount)) {
            reason=scdiag::CID_ORDER;return false;
        }
        base=cur;
        rememberOrder(cur.own,cur.ownCount);
        reason=scdiag::CID_NONE;
        return true;
    }
public:
    Window():lib(0),ctx(0),win(0),geometry(-1),reason(scdiag::CID_HIDDEN),observedCount(0){
        for(unsigned i=0;i<4;i++) observed[i]=0;
    }
    unsigned lastReason() const {return reason;}
    void lastOrder(int* out,unsigned& count) const {
        count=observedCount;
        if(!out) return;
        for(unsigned i=0;i<observedCount;i++) out[i]=observed[i];
    }
    void close() {
        if(base.baseCount) {
            LmOrderPlan now;
            if(readOrder(true,now) && lmOrderSame(now.own,now.ownCount,base.own,base.ownCount)) {
                char restore[64]={0};
                if(lmFormatOrder(base.base,base.baseCount,restore,sizeof(restore))) {
                    const char* args[]={kLayerManager,"set","layer","0x80000000","render","order",restore,NULL};
                    if(!lmCommand(args)) rememberOrder(base.base,base.baseCount);
                }
            }
        }
        if(win) screen_destroy_window(win);
        if(ctx) screen_destroy_context(ctx);
        ctx=win=0;base=LmOrderPlan();geometry=-1;
    }
    bool show(const Raster &p,const Settings &s) {
        int key=s.v[Size]*2+s.v[Bottom];
        if(win && key!=geometry) close();
        geometry=key;
        if(!win && !open(s)) {close();return false;}
        LmOrderPlan now;
        if(!readOrder(true,now) || !lmOrderSame(now.own,now.ownCount,base.own,base.ownCount)) {
            reason=scdiag::CID_ORDER;
            close();
            return false;
        }
        if(!post(&p)) {reason=scdiag::CID_POST;close();return false;}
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
    unsigned stamp,serial;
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
                result=window.show(pill(a,kmh,over,opts),opts)?1:-1;
                reason=result==1?scdiag::CID_SHOWN:window.lastReason();
            } else {
                window.close();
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
    Worker():started(false),quit(false),show(false),stamp(0),serial(0),speed(0),warning(false),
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
        pthread_mutex_lock(&lock);
        show=want;alert=a;speed=kmh;warning=over;options=o;stamp=scdiag::now();++serial;
        pthread_cond_signal(&wake);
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
