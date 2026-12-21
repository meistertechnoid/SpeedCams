// ID6 Light ARM EABI. The manager owns the controller and factory widgets.
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include "hmi_api.hpp"
#ifdef SPEEDCAM_CAMERA_DEMO
#include "../../rhmiapp/preferences.hpp"
#endif
#include "../../rhmiapp/diagnostics.hpp"
#include "../../rhmiapp/pad_order.hpp"
#include "../../rhmiapp/localization.hpp"
#include "../../rhmiapp/camera_kinds.hpp"

namespace speedcam {
typedef unsigned Word;
typedef void (*Attach)(Word *, Word, Word);
typedef void (*Register)(Word *, Word, Word, Word *, bool);
typedef void (*SetKey)(void *, const char *);
typedef void (*SetCell)(void *, Word, void *, void *, bool, bool);

static Word *service(const char *name) {
    Word *locator = reinterpret_cast<Word *(*)(const char *)>(api.lookupService)(name);
    if (!locator || !locator[0]) return 0;
    Word *methods = reinterpret_cast<Word *>(locator[0]);
    Word *ref = reinterpret_cast<Word *(*)(Word *)>(methods[2])(locator);
    return ref ? reinterpret_cast<Word *>(ref[2]) : 0;
}

// CHmiPadControllerAbstract supplies the dispatch, focus and lifetime methods.
// Only the binding of this pad to its UI container is controller-specific.
static void attach(Word *self, Word state, Word context) {
    const Word *methods = reinterpret_cast<const Word *>(self[0]);
    reinterpret_cast<Attach>(methods[10])(self, context, 60500);
    reinterpret_cast<void(*)(Word *, Word)>(methods[11])(self, state);
}

// F30 ABI. Read the current menu's ordered vector, including inactive slots.
// The manager owns the nodes. Never keep references across a manager call.
static const Word *findNode(Word root, Word key, Word mask = ~0u) {
    for (unsigned depth = 0; root && depth < 32; ++depth) {
        const Word *node = reinterpret_cast<const Word *>(root);
        // The inner controller map uses a 16-bit key followed by padding.
        const Word value = node[4] & mask;
        if (value == key) return node;
        root = node[key < value ? 2 : 3];
    }
    return 0;
}

static bool readOrder(Word *manager, Order &order, Word previous, bool appendMissing=false) {
    const Word *current = findNode(manager[10], mainMenu);
    if (!current) return false;
    const Word begin=current[5], end=current[6];
    if (!begin || end<=begin || end>current[7] || (begin|end)%sizeof(Word)) return false;
    return order.read(reinterpret_cast<const Word *>(begin),(end-begin)/sizeof(Word),previous,appendMissing);
}

static void applyOrder(Word *manager, Order &order) {
    Word *items[]={order.ids,order.ids+order.count,order.ids+order.count};
    Word *methods=reinterpret_cast<Word *>(manager[0]);
    reinterpret_cast<void(*)(Word*,Word,Word**)>(methods[17])(manager,mainMenu,items);
}

static void logOrder(const Order &order) {
    char text[400]={0};
    for (unsigned i=0;i<order.count;++i)
        snprintf(text+strlen(text),sizeof(text)-strlen(text),"%s%u",i?",":"",order.ids[i]);
    scdiag::log("order copies=%u ids=%s",order.copies,text);
}

static Word *provider;
// Resolve the integrated SpeedCam entry through CRhmiIdProvider.
static Word focusId() {

    if (!provider) return 0;
    Word key[8] = {0};
    reinterpret_cast<SetKey>(api.makeText)(key, "SpeedCam");
    Word id = reinterpret_cast<Word(*)(Word,Word*,Word)>(api.getFocus)(reinterpret_cast<Word>(provider), key, 1);
    reinterpret_cast<void(*)(void *)>(api.destroyText)(key);
    return id;
}

static const char layout[] = "/opt/hmi/ID5/data/ro/Plugins/SpeedCam/SpeedCam.pba";
static bool makeLayout(char *name, Word id) {
    if (id < 16384 || id >= 2097151) return false;

    static unsigned char data[8192];
    FILE *src = fopen(layout, "rb");
    if (!src) return false;
    size_t n = fread(data,1,sizeof(data),src);
    fclose(src);
    if (!n || n == sizeof(data)) return false;

    int hits = 0;
    for (size_t i = 0; i + 4 <= n; ++i) {
        if (memcmp(data+i,"\x18\xff\xff\x7f",4)) continue;
        data[i+1] = (id & 127) | 128;
        data[i+2] = ((id >> 7) & 127) | 128;
        data[i+3] = id >> 14;
        ++hits;
    }
    if (hits != 2) return false;

    int fd = mkstemp(name);
    if (fd < 0) return false;

    bool ok = write(fd,data,n) == (ssize_t)n;
    close(fd);
    if (!ok) unlink(name);
    return ok;
}

// The menu owns the controller and the factory owns the label objects.
// Keep only borrowed handles while the adapter is active.
struct Field {
    Word binding[2];
    bool valid;
    char text[80];
};

static Word *menu, *scene, *factory;

static bool bindField(Word *binding, Word cid) {
    if (!factory || !factory[0]) return false;
    const Word *methods = reinterpret_cast<const Word *>(factory[0]);
    if (!methods[2]) return false;
    binding[1] = reinterpret_cast<Word(*)(Word*,Word,Word)>(methods[2])(factory,cid,1);
    return binding[1] != 0;
}
static Word dispatch[2 + 23], originalTable, lastPosition = ~0u;
static Word controllerId, boundFocus, latest;
static bool visible = true;
static Field fields[8];

static Word *lookup(Word *manager) {
    if (!manager || !controllerId) return 0;
    const Word *group = findNode(manager[4], mainMenu);
    const Word *node = group ? findNode(group[7], speedCam, 0xffff) : 0;
    if (!node || node[5] != controllerId) return 0;
    return reinterpret_cast<Word *>(node[5]);
}

static bool onPage();
static void paint();
#ifdef SPEEDCAM_RENDER_TEST
static Word frames, cells, skippedMenu, skippedPage, resumes, unchanged;
#endif
static void visibility(Word *self, bool shown) {
    if (reinterpret_cast<Word>(self) != controllerId) return;
    visible = shown;
    if (shown && latest && menu && service("IHmiPadManager")==menu && lookup(menu)==self && onPage()) {
        paint();
#ifdef SPEEDCAM_RENDER_TEST
        ++resumes;
#endif
    }
}

static void detach() {
    Word *pad = lookup(menu);
    if (pad && pad[0] == reinterpret_cast<Word>(dispatch + 2))
        pad[0] = originalTable;
    factory = scene = menu = 0;
    memset(fields, 0, sizeof(fields));
    latest = 0;
    visible = true;

    lastPosition = ~0u;
}

static void checkPosition() {
    if (!menu) return;
    const Word *node=findNode(menu[10],mainMenu);
    if (!node || !node[5] || node[6] <= node[5] || node[6]-node[5] > 4*(maxPads+1)) return;
    if (node[6] > node[7] || (node[5] | node[6]) % sizeof(Word)) return;
    const Word *ids = reinterpret_cast<const Word *>(node[5]);
    for (Word i=0;i<(node[6]-node[5])/4;++i) {
        if (ids[i]!=speedCam) continue;
        Word prev=i?ids[i-1]:0;
#if defined(SPEEDCAM_ABI_TRACE) || defined(SPEEDCAM_RENDER_TEST)
        // The test volume can supply an initial preference without a RAM file.
        // Always report the first value observed in the actual menu as well.
        static Word observed=~0u;
        if (observed!=prev) {
            FILE *sample=fopen("/dev/shmem/SpeedCam.observed","w");
            if (sample) {
                fprintf(sample,"SCO %u\n",prev);
                if (fclose(sample)==0) observed=prev;
            }
        }
#endif
        if (lastPosition != prev) {
            scdiag::log("position previous=%u",prev);
            FILE *fp=fopen("/dev/shmem/SpeedCam.position","w");
            if (fp) {
                bool written = fprintf(fp, "SC1 %u\n", prev) > 0;
                if (fclose(fp) == 0 && written) lastPosition = prev;
            }
        }
        break;
    }
}
// ID6 Light at 1280x480 shows pages of three. Count only live controllers,
// because the working order also contains disabled positions.
static bool onPage() {
    if (!menu || menu[21] != mainMenu || !menu[22]) return true;
    const Word *group = findNode(menu[4], mainMenu);
    const Word *order = findNode(menu[10], mainMenu);
    if (!group || !order || !order[5] || order[6] <= order[5] ||
        order[6] > order[7] || (order[5] | order[6]) % sizeof(Word) ||
        order[6] - order[5] > (maxPads + 1)*sizeof(Word)) return true;
    const Word *ids = reinterpret_cast<const Word *>(order[5]);
    Word focus = maxPads+1, ours = maxPads+1, count = 0;
    for (Word i=0; i<(order[6]-order[5])/sizeof(Word); ++i) {
        const Word *node = findNode(group[7], ids[i], 0xffff);
        if (!node || !node[5]) continue;
        if (ids[i] == speedCam) ours = count;
        if (ids[i] == menu[22]) focus = count;
        ++count;
    }
    return ours >= count || focus >= count || ours/3 == focus/3;
}

static void bindController(Word *pad) {
    memcpy(dispatch, reinterpret_cast<Word *>(originalTable) - 2, sizeof(dispatch));
    dispatch[2 + 3] = reinterpret_cast<Word>(attach);
    dispatch[2 + 20] = reinterpret_cast<Word>(visibility);
    pad[0] = reinterpret_cast<Word>(dispatch + 2);
}

static bool blocked, ready;
static Word *sessionManager, *layoutFactory;
static Word layoutFocus, retryAt, since, lastCheck, lastWall;
static Word retries;
static const char *reason;

static bool failure(const char *why, bool permanent=false) {
    if (!reason || strcmp(reason,why) || retries==1 || retries==10)
        scdiag::log("%s reason=%s attempt=%u",permanent?"rhmi-only":"wait",why,retries);
    reason=why;
    blocked=permanent;
    ready=false;
    menu=0;
    memset(fields,0,sizeof(fields));
    return false;
}
static bool services(bool initial) {
    if (!resolve()) return failure("ABI",true);
    if (initial) scdiag::log("ABI resolved");
    Word *m=service("IHmiPadManager"), *f=service("IHmiUIFactory");
    Word *s=service("CHmiSceneManager"), *p=service("CRhmiIdProvider");
    if (initial || m!=sessionManager || f!=factory || s!=scene || p!=provider) {
        scdiag::log("services manager=%p factory=%p scene=%p provider=%p",m,f,s,p);
        menu=0;
        memset(fields,0,sizeof(fields));
        sessionManager=m; factory=f; scene=s; provider=p;
    }
    if (!sessionManager || !factory || !scene || !provider) return failure("services");
    if (factory[0]!=symbol("_ZTV13CHmiUIFactory")+2*sizeof(Word) ||
        sessionManager[0]!=symbol("_ZTV14CHmiPadManager")+2*sizeof(Word))
        return failure("service-ABI",true);
    return true;
}

static bool loadPad(Word focus) {
    Word title[2]={0};
    if (layoutFactory==factory && layoutFocus && bindField(title,60501)) {
        if (layoutFocus!=focus) return failure("FID-changed-layout-still-bound");
        return true;
    }
    char temp[]="/dev/shmem/SpeedCam-XXXXXX";
    if (!makeLayout(temp,focus)) return failure("layout-file");
    Word path[4]={0}, allocator[4]={0};
    reinterpret_cast<void(*)(Word*, const char*, Word*)>(api.makePath)(path,temp,allocator);
    const Word *methods=reinterpret_cast<Word *>(factory[0]);
    reinterpret_cast<void(*)(Word*,Word*)>(methods[7])(factory,path);
    reinterpret_cast<void(*)(Word*)>(api.destroyPath)(path);
    unlink(temp);
    layoutFactory=factory;
    layoutFocus=focus;
    scdiag::log("layout loaded fid=%u",focus);
    if (!bindField(title,60501)) return failure("title-binding",true);
    return true;
}

static bool reconcile(bool initial) {
    ++retries;
    if (!services(initial)) return false;
#ifdef SPEEDCAM_RECOVERY_TEST
    if (retries==2 && !ready && !controllerId) return failure("test-service-pending");
#endif
    Word *manager=sessionManager;
    Word *methods=reinterpret_cast<Word *>(manager[0]);
    Word *ui=reinterpret_cast<Word *>(factory[0]);
    if (!methods[2] || !methods[17] || !ui[2] || !ui[7]) return failure("methods",true);
    Word focus=focusId();
    if (focus<16384 || focus>=2097151) return failure("FID");
    const Word *group=findNode(manager[4],mainMenu);
    if (!group || !group[7]) return failure("controllers");
    const Word *node=findNode(group[7],speedCam,0xffff);
    Word *pad=lookup(manager);
    if (node && (!pad || (pad[0]!=originalTable && pad[0]!=reinterpret_cast<Word>(dispatch+2))))
        return failure("foreign-3801");
    Order order;
    // Insert after the tile that currently owns menu focus, so adding ours
    // never shifts the focused tile and leaves two tiles highlighted at boot.
    Word anchor=lastPosition;
    bool appendMissing=false;
    if(manager[21]==mainMenu && manager[22] && manager[22]!=speedCam) {
        anchor=manager[22];
        appendMissing=true;
    }
    if (!readOrder(manager,order,anchor,appendMissing)) return failure("order");
    scdiag::log("probe fid=%u owner=%d count=%u",focus,pad!=0,order.count);
    logOrder(order);
#ifdef SPEEDCAM_RECOVERY_TEST
    if (initial && !order.copies) {
        applyOrder(manager,order);
        return failure("test-delay");
    }
#endif
    if (!loadPad(focus)) return false;
    boundFocus=focus;
    bool add=!pad;
    if (add) {
        pad=reinterpret_cast<Word *(*)(Word)>(api.newObject)(84);
        if (!pad) return failure("allocation");
        reinterpret_cast<void(*)(Word *)>(api.initController)(pad);
        originalTable=pad[0];
        controllerId=reinterpret_cast<Word>(pad);
    }
    if (pad[0]==originalTable) bindController(pad);
    if (order.copies!=1) applyOrder(manager,order);
    if (add) reinterpret_cast<Register>(methods[2])(manager,mainMenu,speedCam,pad,true);
    if (!lookup(manager)) return failure("registration-rejected",true);
    if (!readOrder(manager,order,lastPosition) || order.copies!=1) return failure("order-not-applied");
    menu=manager;
    ready=true;
    reason=0;
    retries=0;
    memset(fields,0,sizeof(fields));
    scdiag::log("ready controller=3801 added=%d fid=%u",add,focus);
    return true;
}

static bool registerPad() {
    blocked=ready=false;
    menu=0;
    since=lastCheck=scdiag::now();
    lastWall=Word(time(0));
    retryAt=since;
    retries=0;
    reason=0;
    visible=true;
    if (lastPosition==~0u) {
        FILE *pref=fopen("/dev/shmem/SpeedCam.position","r");
        if (!pref) pref=fopen("/fs/shim/plug/SpeedCam/SpeedCam.position","r");
        if (pref) {
            Word prev=0;
            if (fscanf(pref,"SC1 %u",&prev)==1) lastPosition=prev;
            fclose(pref);
        }
    }
    if (!reconcile(true)) retryAt=since+500;
    return ready;
}

static bool maintain() {
    if (blocked) return false;
    Word now=scdiag::now(), wall=Word(time(0));
    bool gap=now-lastCheck>4500 || (wall>lastWall && wall-lastWall>5);
    lastCheck=now; lastWall=wall;
#ifdef SPEEDCAM_RECOVERY_TEST
    static unsigned cycle;
    ++cycle;
    if (cycle==3) gap=true;
    if (cycle==6) {
        scdiag::log("test repeat registration");
        return registerPad();
    }
    if (cycle==4 && menu) {
        Order dropped;
        if (readOrder(menu,dropped,lastPosition)) {
            unsigned kept=0;
            for (unsigned i=0;i<dropped.count;++i)
                if (dropped.ids[i]!=speedCam) dropped.ids[kept++]=dropped.ids[i];
            dropped.count=kept;
            applyOrder(menu,dropped);
            scdiag::log("test removed own position");
        }
    }
#endif
    if (gap) {
        scdiag::log("resume gap");
        visible=true;
        since=now;
        retryAt=now;
        ready=false;
        menu=0;
        memset(fields,0,sizeof(fields));
    }
    if (ready) {
        Order order;
        if (!services(false) || !menu || !lookup(menu) ||
            !readOrder(menu,order,lastPosition) || order.copies!=1) {
            scdiag::log("lost tile");
            ready=false;
            menu=0;
            since=retryAt=now;
        }
    }
    if (!ready && !blocked && int(now-retryAt)>=0) {
        if (!reconcile(false)) retryAt=now+retryMs(now-since);
    }
    return ready;
}

static void setText(Word *table, const char *utf8) {
    Word key[4] = {0}, str[8] = {0};
    reinterpret_cast<SetKey>(api.makeText)(str, "");
    Word size = strlen(utf8);
    unsigned short *dest = reinterpret_cast<unsigned short *(*)(Word*,Word)>(api.getBuffer)(str, size);
    Word used = 0;
    for (const unsigned char *p = (const unsigned char*)utf8; *p; ++p) {
        if (*p<128) dest[used++]=*p;
        else if ((*p&0xe0)==0xc0 && p[1]) {dest[used++]=((*p&31)<<6)|(p[1]&63);++p;}
    }
    reinterpret_cast<void(*)(Word*,Word)>(api.releaseBuffer)(str, used);
    key[0] = api.textKey;
    reinterpret_cast<SetCell>(api.setCell)(table, 0, key, str, true, true);
    reinterpret_cast<void(*)(void *)>(api.destroyText)(str);
}

static bool changed(Word index, Word cid, const char *value) {
    Field &field = fields[index];
    if (field.valid && !strcmp(field.text, value)) return false;
    if (strlen(value) >= sizeof(field.text)) return false;
    if (!field.binding[1])
        bindField(field.binding, cid);
    if (!field.binding[1]) return false;
    setText(field.binding, value);
    strcpy(field.text, value);
    field.valid = true;
    return true;
}

#ifdef SPEEDCAM_CAMERA_DEMO
// 24-second deterministic demo. No live GPS or database access.
struct CameraView {
    const char *type;
    char main[40], range[80], speed[80];
    bool warning;
};

#ifdef SC_LIVE
static CameraView live() {
    CameraView v={};
    const gps::Sample &s=gps::sample;
    v.type=!gps::alive?loc::tr("Нет связи с GPS","No GPS connection","Keine GPS-Verbindung"):
          s.valid?loc::tr("Скорость","Speed","Geschwindigkeit"):
                  loc::tr("Поиск GPS","Searching GPS","GPS-Suche");
    if(s.valid && nbt::cameras::kindValid(s.type)) {
        const char *name=nbt::cameras::kindRu(s.type);
        if(loc::current()==loc::EN) name=nbt::cameras::kindEn(s.type);
        else if(loc::current()==loc::DE) name=nbt::cameras::kindDe(s.type);
        v.type=s.warning?loc::tr("Превышение!","Over-speed!","Überschreitung!"):name;
        v.warning=s.warning;
        if(s.limit) sprintf(v.main,s.warning?"! %d":"%d",s.limit);
        else strcpy(v.main,"--");
        sprintf(v.range,"%d %s",s.metres,loc::tr("м","m","m"));
        if(s.kmh>=0) sprintf(v.speed,loc::tr("Скорость %d км/ч","Speed %d km/h","Tempo %d km/h"),s.kmh);
        else strcpy(v.speed,loc::tr("Скорость --","Speed --","Tempo --"));
        return v;
    }
    if(s.valid && s.disabled) v.type=loc::tr("Оповещения выкл.","Warnings off","Warnungen aus");
    else if(s.valid && !s.count) v.type=loc::tr("Нет базы камер","No camera database","Keine Kamera-Datenbank");
    strcpy(v.main,"--");
    if(gps::alive && s.kmh>=0) sprintf(v.main,"%d",s.kmh);
    strcpy(v.range,loc::tr("км/ч","km/h","km/h"));
    if(s.haveHeading) sprintf(v.speed,loc::tr("Курс %d°","Course %d°","Kurs %d°"),s.compass);
    else if(s.valid && s.course>=0) sprintf(v.speed,loc::tr("Курс %d°","Course %d°","Kurs %d°"),s.course);
    else strcpy(v.speed,loc::tr("Курс --","Course --","Kurs --"));
    return v;
}
#else
static CameraView demo(Word tick) {
    CameraView v = {};
    Word phase = tick % 24;
    if (prefs::get(0)) {
        v.type=loc::tr("Оповещения выкл.","Warnings off","Warnungen aus");
        strcpy(v.main,"--");
        strcpy(v.range,loc::tr("Демо","Demo","Demo"));
    } else if (phase < 3) {
        v.type = loc::tr("Поиск GPS","Searching GPS","GPS-Suche");
        strcpy(v.main, "GPS");
        strcpy(v.range, loc::tr("Ждём сигнал","Waiting for signal","Warte auf Signal"));
    } else if (phase < 6 || phase >= 21) {
        v.type = phase < 6 ? loc::tr("Камер нет","No cameras","Keine Kameras"):
                            loc::tr("Нет базы камер","No camera database","Keine Kamera-Datenbank");
        sprintf(v.main, "%u", 48 + phase % 4);
        strcpy(v.range, loc::tr("км/ч","km/h","km/h"));
        if (phase >= 21) strcpy(v.speed, loc::tr("Загрузите базу","Load database","Datenbank laden"));
    } else {
        const bool zone = phase >= 15;
        Word limit = zone ? 80 : 60;
        Word speed = zone ? 74 + phase % 4 : phase < 11 ? 55 + phase % 4 : 66 + phase % 3;
        const unsigned ranges[]={500,1000,300};

        unsigned distance=zone ? (21-phase)*100 : (15-phase)*50;
        unsigned range=ranges[prefs::get(1)], kind=prefs::get(3);
        if (distance>range || (zone && kind==1) || (!zone && kind==2)) {
            v.type=loc::tr("Камер нет","No cameras","Keine Kameras");
            sprintf(v.main,"%u",speed);
            strcpy(v.range,loc::tr("км/ч","km/h","km/h"));
            return v;
        }
        v.warning = speed > limit + prefs::thresholds[prefs::get(2)];
        v.type = zone ? loc::tr("Средняя скорость","Average speed","Durchschnitt"):
                 v.warning ? loc::tr("Превышение!","Over-speed!","Überschreitung!"):
                             loc::tr("Контроль скорости","Speed control","Geschwindigkeitskontrolle");
        sprintf(v.main, v.warning ? "! %u" : "%u", limit);
        unsigned filled=0;
        while (filled<6 && (6-filled)*range>distance*6) ++filled;
        char bar[]="......";
        for(unsigned j=0;j<filled;++j) bar[j]='|';
        sprintf(v.range, "%u %s  %s", distance,loc::tr("м","m","m"),bar);
        sprintf(v.speed, "%s%u %s", zone ? loc::tr("Средняя ","Average ","Durchschnitt ") : loc::tr("Скорость ","Speed ","Tempo "),speed,loc::tr("км/ч","km/h","km/h"));
    }
    return v;
}
#endif
#endif

static void paint() {
    Word writes = changed(0, 60501, "SpeedCam");
#ifdef SPEEDCAM_CAMERA_DEMO
#ifdef SC_LIVE
    const CameraView v=live();
#else
    const CameraView v = demo(latest);
#endif
    writes += changed(1, 60502, v.warning ? "" : v.main);
    writes += changed(2, 60506, v.warning?"":v.type);
    writes += changed(6, 60510, v.warning?v.type:"");
    writes += changed(3, 60507, v.range);
    writes += changed(4, 60508, v.warning?"":v.speed);
    writes += changed(7, 60511, v.warning?v.speed:"");
    writes += changed(5, 60509, v.warning ? v.main : "");
#else
    char digits[4];
    snprintf(digits, sizeof(digits), "%u", latest % 60);
    writes += changed(1, 60502, digits);
#endif
#ifdef SPEEDCAM_RENDER_TEST
    cells += writes;
    if (writes) ++frames;
    else ++unchanged;
#endif
    // CHmiSceneManager::requestUpdateForNextFrame. ID6 consumes the request.
    if (writes) reinterpret_cast<void(*)(Word *, Word)>(api.requestFrame)(scene, 3);
}

static void update(Word tick) {
    if (!menu) return;
    latest = tick;
    if (!visible) {
#ifdef SPEEDCAM_RENDER_TEST
        ++skippedMenu;
#endif
        return;
    }
    checkPosition();
    if (onPage()) paint();
#ifdef SPEEDCAM_RENDER_TEST
    else ++skippedPage;
#endif
}
// Called from PluginApp init on the HMI processing unit. The RHMI task
// dispatcher is a different thread with no UI service context.
#ifndef SPEEDCAM_RENDER_TEST
struct UiTimer {
    typedef void (UiTimer::*Callback)(unsigned,unsigned,unsigned short);
    typedef int (*Start)(void *,UiTimer*,Callback,unsigned,unsigned,unsigned short);
    typedef bool (*Cancel)(void *,UiTimer*,Callback,int&);
    void *timer;
    Cancel cancel;
    int id;
    unsigned step;
    void fire(unsigned key,unsigned,unsigned short) {
        if (!id || key!=unsigned(id)) return;
        ++step;
#ifdef SC_LIVE
        if (blocked) return;
#else
        if (blocked || (ready && step%2)) return;
#endif
        if (step%120==0) scdiag::log("heartbeat ready=%d visible=%d fid=%u",ready,visible,boundFocus);
        if (maintain()) update((step+1)/2);
    }
    void stop() {
        if (id && timer && cancel) {
            if (!cancel(timer,this,&UiTimer::fire,id)) scdiag::log("timer cancel failed");
        }
        id=0;
        timer=0;
    }
    bool start() {
        typedef void *(*Get)(void*);
        Get get=reinterpret_cast<Get>(symbol("_Z11getHmiTimerP12IHmiProcUnit"));
        Start set=reinterpret_cast<Start>(symbol("_ZN9IHmiTimer8setTimerI9CPrcTimerEEiPT_MS2_FvjjtEjjt"));
        cancel=reinterpret_cast<Cancel>(symbol("_ZN9IHmiTimer9killTimerI9CPrcTimerEEbPT_MS2_FvjjtERi"));
        if (!get || !set || !cancel || sizeof(Callback)!=8) return false;
        timer=get(0);
        if (!timer) return false;
        step=0;
        id=set(timer,this,&UiTimer::fire,500,500,0);
        scdiag::log("UI timer id=%d",id);
        return id!=0;
    }
};
static UiTimer watch;
static bool beginSession() {
    watch.stop();
    if (!resolve()) return failure("ABI",true);
    if (!watch.start()) return failure("UI-timer",true);
    bool ok=registerPad();
    if (blocked) watch.stop();
    return ok;
}
static void endSession() {
    watch.stop();
    if (api.lookupService) {
        Word *active=service("IHmiPadManager");
        menu=active && active==sessionManager ? active : 0;
    }
    detach();
    sessionManager=provider=0;
    ready=false;
}
#endif
} // namespace speedcam
