#pragma once
#include "interface_icons.hpp"
#include "camera_kinds.hpp"
#include "gps.hpp"
#include "db_command.hpp"
#include "localization.hpp"
#include "utf8.hpp"
#include "radar_layout.hpp"
#include "hud_status.hpp"
#include <string.h>
namespace ui {
static const char* T(const char* ru,const char* en,const char* de) {
    return loc::tr(ru,en,de);
}
static const char* gpsModeText(int mode) {
    return mode==3?T("резерв","nav","Nav"):mode==1?"3D":"fallback";
}
static const char* navSourceText(unsigned source) {
    return source==1?"243":source==2?"20B":source==3?"202":"-";
}
static bool textValid[32];
static char textLast[32][192];
static void resetTextCache() {
    for(unsigned i=0;i<32;i++) { textValid[i]=false; textLast[i][0]=0; }
}
static void line(unsigned model,const char* text) {
    if(model>=200 && model<232) {
        const unsigned i=model-200;
        if(textValid[i] && !strcmp(textLast[i],text?text:"")) return;
        if(text && strlen(text)<sizeof(textLast[i])) {
            strcpy(textLast[i],text);
            textValid[i]=true;
        }
    }
    unsigned short buf[192];
    utf8::toUtf16(text?text:"",buf,192);
    app->updateModel(model,BasicString<unsigned short>(buf));
}
static unsigned imageLast[3072]={0};
static unsigned char checkedLast[4096]={0};
static void resetImages() {
    resetTextCache();
    for(unsigned i=0;i<sizeof(imageLast)/sizeof(imageLast[0]);i++) imageLast[i]=0;
    for(unsigned i=0;i<sizeof(checkedLast);i++) checkedLast[i]=0;
}
static void setChecked(unsigned model,bool on) {
    const unsigned char value=on?2:1;
    if(model<sizeof(checkedLast)) {
        if(checkedLast[model]==value) return;
        checkedLast[model]=value;
    }
    app->updateModel(model,on);
}
static void setImage(unsigned model,unsigned id) {
    if(model<sizeof(imageLast)/sizeof(imageLast[0])) {
        if(imageLast[model]==id) return;
        imageLast[model]=id;
    }
    app->updateModel(model,ImageID(id));
}
#ifdef SC_LIVE
static display::Settings output;
static void options();
static unsigned dbPendingStamp;
static bool dbConfirmDelete;
static unsigned dbConfirmStamp;
static void syncDisplay() {
    for(unsigned i=1;i<=10;i++)
        app->updateModel(700+i,TextID(1000+i*10+output.v[i]));
    app->updateModel(741,TextID(1350+output.v[display::DistanceOff]));
    app->updateModel(743,TextID(1360+output.v[display::TypeScroll]));
    app->updateModel(744,TextID(1369+output.v[display::ClusterType]));
    app->updateModel(745,TextID(1373+output.v[display::ProjectionProfile]));
}
static int displayRowsShown=-1;
static void syncDisplayRows() {
    const bool show=prefs::get(4)!=0;
    if(displayRowsShown==(show?1:0)) return;
    displayRowsShown=show?1:0;
    app->setProperty(615,3,Parcel(show));
    app->setProperty(616,3,Parcel(show));
    app->setProperty(617,3,Parcel(show));
}
// Hide filter checkboxes for camera/warning categories absent from the active
// database. The component order matches nbt::cameras::FilterBit (bits 0..12).
// Without a usable database show every row so the menu never becomes empty.
static unsigned filterRowsMask=~0u;
static void syncFilterRows() {
    static const unsigned rows[13]={2006,2038,2039,2040,2041,2007,
                                    2042,2043,2044,2045,2046,2047,2048};
    const gps::Sample &s=gps::sample;
    unsigned mask=nbt::cameras::FilterAll;
    if(gps::alive && !s.dbError && s.count && s.dbSource!=gps::DB_SOURCE_NONE && s.dbTypeMask)
        mask=s.dbTypeMask & nbt::cameras::FilterAll;
    if(filterRowsMask==mask) return;
    filterRowsMask=mask;
    for(unsigned i=0;i<13;i++)
        app->setProperty(rows[i],3,Parcel((mask&(1u<<i))!=0));
    scdiag::log("filter rows mask=0x%X",mask);
}
static const char* hudClusterText(const hudstatus::State &s) {
    switch(s.clusterState) {
        case hudstatus::StateSearching: return T("Поиск приборки","Searching for cluster","Kombi wird gesucht");
        case hudstatus::StateUnavailable: return T("Приборка недоступна","Cluster unavailable","Kombi nicht verfügbar");
        case hudstatus::StateUnknown: return T("Приборка не определена","Cluster not identified","Kombi nicht erkannt");
        case hudstatus::StateError: return T("Ошибка приборки","Cluster error","Kombi-Fehler");
        case hudstatus::StateDetected:
        case hudstatus::StateManual:
            if(s.clusterProfile==hudstatus::Profile6WB)
                return s.clusterState==hudstatus::StateManual?T("6WB вручную","6WB manual","6WB manuell"):"6WB";
            if(s.clusterProfile==hudstatus::Profile6WA_F20F30)
                return s.clusterState==hudstatus::StateManual?T("6WA F20/F30 вручную","6WA F20/F30 manual","6WA F20/F30 manuell"):"6WA F20/F30";
            if(s.clusterProfile==hudstatus::Profile6WA_F15)
                return s.clusterState==hudstatus::StateManual?T("6WA F15 вручную","6WA F15 manual","6WA F15 manuell"):"6WA F15";
            break;
        default: break;
    }
    return T("Приборка выкл.","Cluster off","Kombi aus");
}
static const char* hudProjectionText(const hudstatus::State &s) {
    switch(s.hudState) {
        case hudstatus::StateSearching: return T("HUD: поиск","HUD: searching","HUD: Suche");
        case hudstatus::StateUnavailable: return T("HUD недоступен","HUD unavailable","HUD nicht verfügbar");
        case hudstatus::StateUnknown: return T("HUD не определён","HUD not identified","HUD nicht erkannt");
        case hudstatus::StateError: return T("Ошибка HUD","HUD error","HUD-Fehler");
        case hudstatus::StateDetected:
        case hudstatus::StateManual:
            if(s.hudTerminal==hudstatus::Terminal82_02 || s.hudProfile==hudstatus::Profile82_02_HUD)
                return s.hudState==hudstatus::StateManual?T("HUD 82/02 вручную","HUD 82/02 manual","HUD 82/02 manuell"):"HUD 82/02";
            if(s.hudTerminal==hudstatus::Terminal82_00)
                return s.hudState==hudstatus::StateManual?T("HUD 82/00 вручную","HUD 82/00 manual","HUD 82/00 manuell"):"HUD 82/00";
            break;
        default: break;
    }
    return T("HUD выкл.","HUD off","HUD aus");
}
static void syncHudStatusLine() {
    if(prefs::get(4)==0) return;
    hudstatus::State s;
    if(!gps::alive || !hudstatus::read(s,scdiag::now())) {
        line(228,T("Нет данных","No data","Keine Daten"));
        return;
    }
    char text[160];
    snprintf(text,sizeof(text),"%s · %s",hudClusterText(s),hudProjectionText(s));
    line(228,text);
}
static void syncCheckedGroup(const unsigned *models,unsigned count,unsigned value) {
    for(unsigned i=0;i<count;++i) setChecked(models[i],i==value);
}
static void syncControls() {
    static const unsigned distance[]={3100,3101,3102};
    static const unsigned threshold[]={3103,3104,3105};
    static const unsigned volume[]={3108,3109,3110,3111};
    syncCheckedGroup(distance,3,prefs::get(1));
    syncCheckedGroup(threshold,3,prefs::get(2));
    const unsigned filter=prefs::filterMask();
    setChecked(3106,(filter&0x01u)!=0); // stationary
    setChecked(3138,(filter&0x02u)!=0); // DPS post
    setChecked(3139,(filter&0x04u)!=0); // red light / STOP
    setChecked(3140,(filter&0x08u)!=0); // section / paired
    setChecked(3141,(filter&0x10u)!=0); // mobile / tripod
    setChecked(3107,(filter&0x20u)!=0); // average speed
    setChecked(3146,(filter&(1u<<6))!=0); // crosswalk / children
    setChecked(3148,(filter&(1u<<7))!=0); // road signs / towns
    setChecked(3150,(filter&(1u<<8))!=0); // speed bumps
    setChecked(3152,(filter&(1u<<9))!=0); // bad road
    setChecked(3154,(filter&(1u<<10))!=0); // dangerous turns
    setChecked(3156,(filter&(1u<<11))!=0); // dangerous intersections
    setChecked(3158,(filter&(1u<<12))!=0); // other hazards
    syncCheckedGroup(volume,4,prefs::get(6));
#ifdef SC_LIVE
    static const unsigned size[]={3115,3116,3117};
    static const unsigned opacity[]={3118,3119,3120};
    setChecked(3112,output.v[display::Mode]==display::ModePriority);
    syncCheckedGroup(size,3,output.v[display::Size]);
    syncCheckedGroup(opacity,3,output.v[display::Opacity]);
#endif
}
template<unsigned I> static bool optionControl(void*,const Parcel&) {
    if(!running || !app) return false;
    if(I>=display::ClusterType && prefs::get(4)==0) {
        scdiag::log("panel off ignored option=%u",I);
        return true;
    }
    bool ok=output.cycle(I);
    scdiag::log("display option=%u value=%u saved=%d",I,output.v[I],ok);
    syncDisplay();
    syncControls();
    options();
    return true;
}
template<unsigned I,unsigned V> static bool displaySet(void*,const Parcel&) {
    if(!running || !app) return false;
    const bool ok=output.set(I,V);
    scdiag::log("display option=%u value=%u saved=%d",I,output.v[I],ok?1:0);
    syncDisplay();
    syncControls();
    options();
    return true;
}
static bool modePriorityToggle(void*,const Parcel&) {
    if(!running || !app) return false;
    const unsigned value=output.v[display::Mode]==display::ModePriority
        ? display::ModeFree : display::ModePriority;
    const bool ok=output.set(display::Mode,value);
    scdiag::log("display option=%u value=%u saved=%d",display::Mode,output.v[display::Mode],ok?1:0);
    syncDisplay();
    syncControls();
    options();
    return true;
}
static bool appStop(void*,const Parcel&) {
    if(!running || !app) return false;
    const bool ok=gps::stopDaemon();
    scdiag::log("menu app stop ok=%d",ok?1:0);
    return true;
}
static bool appStart(void*,const Parcel&) {
    if(!running || !app) return false;
    const bool ok=gps::startDaemon();
    scdiag::log("menu app start ok=%d",ok?1:0);
    return true;
}
static bool aboutNoop(void*,const Parcel&) {
    return true;
}
static bool dbBusy() {
    return dbPendingStamp!=0 || (gps::alive && gps::sample.dbOpResult==gps::DB_RESULT_RUNNING);
}
static bool dbCommand(unsigned action) {
    if(!running || !app) return false;
    if(dbBusy()) {
        scdiag::log("menu db action=%u ignored busy stamp=%u",action,gps::sample.dbOpStamp);
        return true;
    }
    dbConfirmDelete=false;
    const unsigned stamp=scdiag::now();
    const bool ok=dbcmd::writeRequest(dbcmd::path,stamp,action);
    scdiag::log("menu db action=%u ok=%d stamp=%u",action,ok?1:0,stamp);
    if(ok) dbPendingStamp=stamp;
    line(223,!ok?T("Ошибка команды","Command error","Befehlsfehler"):
             T("Выполняется…","Running…","Lauft…"));
    return true;
}
static bool dbBuiltin(void*,const Parcel&) { return dbCommand(gps::DB_ACTION_BUILTIN); }
static bool dbUpdate(void*,const Parcel&) { return dbCommand(gps::DB_ACTION_UPDATE); }
static bool dbDelete(void*,const Parcel&) {
    if(!running || !app) return false;
    if(dbBusy()) return dbCommand(gps::DB_ACTION_DELETE);
    const unsigned now=scdiag::now();
    if(!dbConfirmDelete || now-dbConfirmStamp>15000) {
        dbConfirmDelete=true;
        dbConfirmStamp=now;
        scdiag::log("menu db delete confirm");
        return true;
    }
    return dbCommand(gps::DB_ACTION_DELETE);
}
static const char* dbSourceText(unsigned source) {
    switch(source) {
        case gps::DB_SOURCE_USER: return T("загружена с USB (хранится на NBT)","loaded from USB (stored on NBT)","von USB geladen (auf NBT)");
        case gps::DB_SOURCE_BUILTIN: return T("встроенная из пакета","built-in package","eingebaut aus Paket");
        default: return T("нет базы","no database","keine Datenbank");
    }
}
static const char* dbDateOrUnknown(const gps::Sample &s) {
    return s.date[0] && strcmp(s.date,"-")?s.date:T("дата неизвестна","date unknown","Datum unbekannt");
}
static void dbFormatSize(unsigned bytes,char* out,size_t n) {
    if(bytes>=1000000u) {
        const unsigned tenths=(unsigned)(((unsigned long long)bytes*10ULL)/1000000ULL);
        snprintf(out,n,"%u,%u %s",tenths/10u,tenths%10u,T("МБ","MB","MB"));
    } else if(bytes>=1000u) snprintf(out,n,"%u %s",bytes/1000u,T("КБ","KB","KB"));
    else snprintf(out,n,"%u %s",bytes,T("Б","B","B"));
}
static void dbProgressText(const gps::Sample &s,char* out,size_t n) {
    if(dbPendingStamp) {
        snprintf(out,n,"%s",T("Передача команды службе…","Sending command to service…","Befehl wird gesendet…"));
        return;
    }
    switch(s.dbStage) {
        case gps::DB_STAGE_SCAN:
            snprintf(out,n,"%s",T("Поиск cameras.txt на USB…","Searching for cameras.txt on USB…","Suche cameras.txt auf USB…")); break;
        case gps::DB_STAGE_COPY: {
            const unsigned percent=s.dbProgress>100?100:s.dbProgress;
            snprintf(out,n,T("Копирование файла: %u %%","Copying file: %u %%","Datei kopieren: %u %%"),percent); break;
        }
        case gps::DB_STAGE_VALIDATE:
            snprintf(out,n,"%s",T("Проверка файла камер…","Validating camera file…","Kameradatei wird gepruft…")); break;
        case gps::DB_STAGE_APPLY:
            snprintf(out,n,"%s",T("Сохранение базы…","Saving database…","Datenbank wird gespeichert…")); break;
        case gps::DB_STAGE_DELETE:
            snprintf(out,n,"%s",T("Удаление базы…","Deleting database…","Datenbank wird geloscht…")); break;
        default:
            snprintf(out,n,"%s",T("Выполняется…","Running…","Lauft…"));
    }
}
static char cwbFieldGlyph(unsigned v) {
    if(v&(1u<<11)) return '!';
    const unsigned vis=v&3u, owner=(v>>2)&3u, preparing=(v>>4)&1u, role=(v>>5)&7u;
    if(owner==1u) return vis==2?'S':preparing?'P':vis==1?'H':'O';
    if(role==2u) return vis==2?'N':vis==1?'h':'n';
    if(role==3u) return 'R';
    if(role==4u) return 'C';
    if(role==5u) return 'E';
    if(role==6u) return 'Q';
    if(vis==2) return 'v';
    if(vis==1) return 'h';
    return '?';
}
static const char* dbStatusText(const gps::Sample &s,char* out,size_t n) {
    if(!out || !n) return "";
    out[0]=0;
    switch(s.dbOpResult) {
        case gps::DB_RESULT_RUNNING: return T("Выполняется…","Running…","Lauft…");
        case gps::DB_RESULT_OK:
            if(s.dbOp==gps::DB_ACTION_DELETE)
                return T("База удалена: 0 камер","Database deleted: 0 cameras","Datenbank geloscht: 0 Kameras");
            if(s.dbOp==gps::DB_ACTION_BUILTIN)
                snprintf(out,n,T("Встроенная база: %u камер · %s","Built-in database: %u cameras · %s","Eingebaute Datenbank: %u Kameras · %s"),s.count,dbDateOrUnknown(s));
            else if(s.dbOp==gps::DB_ACTION_ADD)
                snprintf(out,n,T("Файл добавлен: %u камер · %s","File added: %u cameras · %s","Datei hinzugefugt: %u Kameras · %s"),s.count,dbDateOrUnknown(s));
            else
                snprintf(out,n,T("Готово: активна база %u камер · %s","Done: active database %u cameras · %s","Fertig: aktive Datenbank %u Kameras · %s"),s.count,dbDateOrUnknown(s));
            return out;
        case gps::DB_RESULT_ALREADY:
            return T("Файл уже загружен — нажмите «Загрузить с USB»","File already loaded — press «Load from USB»","Datei schon geladen — „Von USB laden“ drucken");
        case gps::DB_RESULT_NOT_FOUND:
            if(s.dbOp==gps::DB_ACTION_BUILTIN)
                return T("Встроенная база не найдена","Built-in database not found","Eingebaute Datenbank nicht gefunden");
            return T("На USB не найден cameras.txt","cameras.txt not found on USB","cameras.txt auf USB nicht gefunden");
        case gps::DB_RESULT_INVALID:
            return T("Ошибка файла камер — база не изменена","Camera file error — database unchanged","Kameradatei-Fehler — Datenbank unverandert");
        case gps::DB_RESULT_RELOADED:
            snprintf(out,n,T("Файл на USB не найден — база не изменена: %u камер","No USB file — database unchanged: %u cameras","Keine USB-Datei — Datenbank unverandert: %u Kameras"),s.count);
            return out;
        case gps::DB_RESULT_BUSY:
            return T("Выполняется другая операция","Another operation is running","Andere Operation lauft");
        case gps::DB_RESULT_ERROR:
            return T("Ошибка операции — база не изменена","Operation failed — database unchanged","Operation fehlgeschlagen — Datenbank unverandert");
        default:
            return T("Выберите действие с базой камер","Choose a database action","Datenbank-Aktion wahlen");
    }
}
#endif
static const char* soundVolumeText(unsigned value) {
    static const char* const values[]={"50 %","75 %","100 %","25 %"};
    return values[value<4?value:0];
}
static const char* soundOnOffText() {
    return prefs::get(5)?T("вкл.","on","Ein"):T("выкл.","off","Aus");
}
static const char* soundStatusText(unsigned state) {
    switch(state) {
        case gps::SOUND_RUNNING:
            return T("Звук: сигнал превышения","Sound: over-speed signal","Ton: Überschreitungssignal");
        case gps::SOUND_OK: return T("Звук: выход подтверждён","Sound: output confirmed","Ton: Ausgang bestätigt");
        case gps::SOUND_UNAVAILABLE: return T("Звук: выход не подтверждён","Sound: output not confirmed","Ton: Ausgang nicht bestätigt");
        case gps::SOUND_FAILED: return T("Звук: ошибка воспроизведения","Sound: playback error","Ton: Wiedergabefehler");
        default: return T("Звук: ожидание сигнала превышения","Sound: waiting for over-speed","Ton: wartet auf Überschreitung");
    }
}
static void soundSummary(char *out,size_t n) {
    if(!out || !n) return;
    snprintf(out,n,prefs::temporary?T("В памяти: звук %s · %s","In RAM: sound %s · %s","Im RAM: Ton %s · %s"):
                                      T("Сохранено: звук %s · %s","Saved: sound %s · %s","Gespeichert: Ton %s · %s"),
             soundOnOffText(),soundVolumeText(prefs::get(6)));
}
static void options() {
    app->updateModel(400,TextID(500+prefs::get(0)));
    app->updateModel(404,TextID(540+prefs::get(4)));
    app->updateModel(405,TextID(550+prefs::get(5)));
    syncDisplayRows();
    line(204,prefs::temporary?T("Только до перезапуска","Until restart","Bis Neustart"):
                              T("Нажмите для изменения","Press to change","Zum Ändern drücken"));
#ifdef SC_LIVE
    if(output.v[display::Mode]==display::ModeFree)
        line(205,T("Только свободные поля: навигацию не трогать","Free fields only: keep navigation","Nur freie Felder: Navigation schonen"));
    else if(output.v[display::Mode]==display::ModePriority)
        line(205,T("Приоритет: занять нужные поля на время","Priority: take needed fields while active","Prioritat: benotigte Felder belegen"));
    else
        line(205,T("Адаптивно: только свободные поля 6WB","Adaptive: only free 6WB fields","Adaptiv: nur freie 6WB-Felder"));
#else
    line(205,T("Приоритет после паузы навигации","Priority after navigation pause","Priorität nach Navipause"));
#endif
#ifdef SC_LIVE
    line(206,soundStatusText(gps::sample.soundState));
#else
    line(206,T("Звук: ожидание сигнала превышения","Sound: waiting for over-speed","Ton: wartet auf Überschreitung"));
#endif
    char sound[128];
    soundSummary(sound,sizeof(sound));
    line(222,sound);
    line(211,prefs::temporary?T("Настройки в памяти","Settings in RAM","Einstellungen im RAM"):
                              T("Настройки локальные","Settings saved locally","Einstellungen lokal"));
    syncHudStatusLine();
}
template<unsigned I> static bool change(void *,const Parcel&) {
    if (!running || !app) return false;
    prefs::cycle(I);
    options();
    syncControls();
    if(I==0) line(204,prefs::get(0)?
        T("Предупреждения выкл.","Warnings off","Warnungen aus"):
        T("Предупреждения вкл.","Warnings on","Warnungen ein"));
    return true;
}
template<unsigned I,unsigned V> static bool prefSet(void *,const Parcel&) {
    if (!running || !app) return false;
    prefs::set(I,V);
    options();
    syncControls();
    return true;
}
template<unsigned B> static bool filterToggle(void *,const Parcel&) {
    if (!running || !app) return false;
    prefs::toggleFilter(B);
    options();
    syncControls();
    return true;
}
static void setup(PluginApp *self) {
    const char *source=loc::detectSource();
    scdiag::log("language=%s source=%s",loc::codeName(),source);
    resetImages();
    prefs::load();
    typedef bool (*Handler)(void*,const Parcel&);
#ifdef SC_LIVE
    const Handler outputs[]={optionControl<1>,optionControl<2>,optionControl<3>,optionControl<4>,optionControl<5>,optionControl<6>,optionControl<7>,optionControl<8>,optionControl<9>,optionControl<10>,optionControl<17>,optionControl<18>,optionControl<19>,optionControl<20>};
    const unsigned outputActions[]={801,802,803,804,805,806,807,808,809,810,840,842,843,844};
    for(unsigned i=0;i<sizeof(outputs)/sizeof(outputs[0]);i++) {
        ActionDelegate d={self,outputs[i]};
        self->addHandler(outputActions[i],d);
    }
    const Handler displaySets[]={
        displaySet<11,0>,displaySet<11,1>,displaySet<11,2>,
        displaySet<12,0>,displaySet<12,1>,displaySet<12,2>};
    const unsigned displaySetActions[]={1415,1416,1417,1418,1419,1420};
    for(unsigned i=0;i<sizeof(displaySets)/sizeof(displaySets[0]);i++) {
        ActionDelegate d={self,displaySets[i]};
        self->addHandler(displaySetActions[i],d);
    }
    ActionDelegate modePriority={self,modePriorityToggle};
    self->addHandler(1412,modePriority);
    ActionDelegate stop={self,appStop};
    self->addHandler(835,stop);
    ActionDelegate start={self,appStart};
    self->addHandler(836,start);
    ActionDelegate about={self,aboutNoop};
    self->addHandler(1450,about);
    ActionDelegate dbBuiltinHandler={self,dbBuiltin};
    self->addHandler(837,dbBuiltinHandler);
    ActionDelegate dbUpdateHandler={self,dbUpdate};
    self->addHandler(838,dbUpdateHandler);
    ActionDelegate dbDeleteHandler={self,dbDelete};
    self->addHandler(839,dbDeleteHandler);
#endif
    const Handler prefSets[]={prefSet<1,0>,prefSet<1,1>,prefSet<1,2>,
        prefSet<2,0>,prefSet<2,1>,prefSet<2,2>,
        filterToggle<0>,filterToggle<1>,filterToggle<2>,filterToggle<3>,filterToggle<4>,filterToggle<5>,
        filterToggle<6>,filterToggle<7>,filterToggle<8>,filterToggle<9>,filterToggle<10>,filterToggle<11>,filterToggle<12>,
        prefSet<6,0>,prefSet<6,1>,prefSet<6,2>,prefSet<6,3>};
    const unsigned prefSetActions[]={1400,1401,1402,1403,1404,1405,
        1406,1438,1439,1440,1441,1407,
        1442,1443,1444,1445,1446,1447,1448,
        1408,1409,1410,1411};
    for(unsigned i=0;i<sizeof(prefSets)/sizeof(prefSets[0]);i++) {
        ActionDelegate d={self,prefSets[i]};
        self->addHandler(prefSetActions[i],d);
    }
    const Handler callbacks[]={change<0>,change<4>,change<5>};
    const unsigned callbackActions[]={300,304,305};
    for(unsigned i=0;i<sizeof(callbacks)/sizeof(callbacks[0]);++i) {
        ActionDelegate d={self,callbacks[i]};
        self->addHandler(callbackActions[i],d);
    }
}
static void start() {
    options();
#ifdef SC_LIVE
    output.load(); syncDisplay(); syncControls(); syncDisplayRows(); syncFilterRows(); syncHudStatusLine();
    line(207,T("База не подключена","Database not connected","Datenbank nicht verbunden"));
    line(208,T("Обнаружение камер отключено","Camera detection disabled","Kameraerkennung aus"));
    line(209,T("Лог   /dev/shmem/SpeedCam.log","Log   /dev/shmem/SpeedCam.log","Log   /dev/shmem/SpeedCam.log"));
#else
    line(207,T("Демонстрационная база","Demo database","Demo-Datenbank"));
    line(208,T("Камера 60 км/ч и участок 80 км/ч","Camera 60 km/h and section 80 km/h","Kamera 60 km/h und Abschnitt 80 km/h"));
    line(209,T("Лог   /dev/shmem/SpeedCam.log","Log   /dev/shmem/SpeedCam.log","Log   /dev/shmem/SpeedCam.log"));
#endif
}
#ifdef SC_LIVE
static const char* cidResultText(int r) {
    return r>0?T("показан","shown","angezeigt"):r<0?T("ошибка","error","Fehler"):T("скрыт","hidden","ausgeblendet");
}
static const char* cidReasonText(unsigned r) {
    switch(r) {
        case scdiag::CID_UNKNOWN_ORDER: return T("неизвестный порядок","unknown order","unbekannte Reihenfolge");
        case scdiag::CID_ID_OCCUPIED: return T("ID занят","ID occupied","ID belegt");
        case scdiag::CID_SURFACE_MISSING: return T("нет поверхности","surface missing","Fläche fehlt");
        case scdiag::CID_SCREEN: return T("Screen недоступен","screen unavailable","Screen nicht verfügbar");
        case scdiag::CID_ORDER: return T("ошибка порядка","order failed","Reihenfolge fehlgeschlagen");
        case scdiag::CID_POST: return T("ошибка кадра","frame failed","Bild fehlgeschlagen");
        case scdiag::CID_BLOCKED: return T("блокировка HMI","HMI blocked","HMI blockiert");
        case scdiag::CID_HIDDEN: return T("скрыто","hidden","ausgeblendet");
        case scdiag::CID_SHOWN: return T("показан","shown","angezeigt");
        default: return "-";
    }
}
static const char* clusterStateText(unsigned s) {
    switch(s) {
        case 0: return "offline";
        case 1: return "ready";
        case 2: return "nav";
        case 3: return "failed";
        default: return "?";
    }
}
static const char* submitResultText(unsigned r) {
    switch(r) {
        case 0: return T("в очереди","queued","in Warteschlange");
        case 1: return T("заменено","replaced","ersetzt");
        case 2: return T("объединено","merged","zusammengeführt");
        case 3: return T("не готово","not ready","nicht bereit");
        case 4: return T("отказ","refused","abgelehnt");
        default: return T("нет","none","keine");
    }
}
static const char* rejectText(unsigned r) {
    switch(r) {
        case scdiag::FALLBACK_HDOP: return "HDOP";
        case scdiag::FALLBACK_FIX: return "fixCode";
        case scdiag::FALLBACK_EXT: return T("нет полей","no fields","keine Felder");
        default: return T("нет","none","keine");
    }
}
static void orderText(const gps::Sample &s,char *out,size_t n) {
    if(!out || !n) return;
    out[0]=0;
    size_t used=0;
    for(unsigned i=0;i<s.cidOrderCount && i<3;i++) {
        char tok[16];
        int len=snprintf(tok,sizeof(tok),"%s%u",i?",":"",s.cidOrder[i]);
        if(len<=0 || used+(size_t)len>=n) break;
        memcpy(out+used,tok,(size_t)len);
        used+=(size_t)len;
        out[used]=0;
    }
}
static void updateNearby(const gps::Sample &s) {
    struct MarkerCache { bool shown; int x, y; };
    static MarkerCache markers[radar::MaxTargets] = {};
    static bool bgShown = false;
    static bool selShown = false;
    static int selX = 0, selY = 0;
    static bool capShown = false;
    static int capX = 0, capY = 0;
    static bool badgeShown = false;
    static int badgeX = 0, badgeY = 0;
    const bool list = gps::alive && s.valid && !s.disabled && !s.dbError && s.count && s.nearbyCount > 0;
    char foot[140];
    if(!gps::alive) strcpy(foot,T("Служба SpeedCam недоступна","SpeedCam service unavailable","SpeedCam-Dienst nicht verfügbar"));
    else if(!s.valid || s.disabled) {
        char sats[16]="--";
        if(s.haveStatus) snprintf(sats,sizeof(sats),"%d",s.sats);
        snprintf(foot,sizeof(foot),T("GPS %s · спутники %s","GPS %s · satellites %s","GPS %s · Satelliten %s"),gpsModeText(s.mode),sats);
    } else {
        char sats[16]="--";
        if(s.haveStatus) snprintf(sats,sizeof(sats),"%d",s.sats);
        snprintf(foot,sizeof(foot),T("GPS %s · спутники %s · база %u","GPS %s · satellites %s · database %u","GPS %s · Satelliten %s · Datenbank %u"),gpsModeText(s.mode),sats,s.count);
    }
    const bool wantBg = list;
    if (bgShown != wantBg) {
        app->setProperty(radar::BackgroundComponent, 3, Parcel(wantBg));
        bgShown = wantBg;
    }
    if(!list) {
        for(unsigned i=0;i<radar::MaxTargets;i++) {
            if(markers[i].shown) {
                app->setProperty(radar::MarkerComponentFirst+i, 3, Parcel(false));
                markers[i].shown=false;
            }
        }
        if(selShown) { app->setProperty(radar::SelectionComponent, 3, Parcel(false)); selShown=false; }
        if(capShown) { app->setProperty(radar::CaptionComponent, 3, Parcel(false)); capShown=false; }
        if(badgeShown) { app->setProperty(radar::CaptionBadgeComponent, 3, Parcel(false)); badgeShown=false; }
        line(radar::CaptionModel,"");
        const char* title;
        char hint[140];
        if(gps::suspended) {
            title=T("Приложение остановлено","Application stopped","App gestoppt");
            strcpy(hint,T("Запустите его в разделе «Диагностика»","Start it in Diagnostics","In Diagnose starten"));
        } else if(!gps::alive) {
            title=T("Ожидание службы","Waiting for service","Warte auf Dienst");
            strcpy(hint,T("Служба SpeedCam ещё не запущена","SpeedCam service is not running yet","SpeedCam-Dienst läuft noch nicht"));
        } else if(!s.valid) {
            title=T("Ожидание GPS","Waiting for GPS","Warte auf GPS");
            strcpy(hint,T("Сигнал GPS ещё не получен","GPS signal not received yet","GPS-Signal noch nicht empfangen"));
        } else if(s.disabled) {
            title=T("Предупреждения выключены","Warnings disabled","Warnungen aus");
            strcpy(hint,T("Обнаружение камер отключено","Camera detection disabled","Kameraerkennung aus"));
        } else if(s.dbError || !s.count) {
            title=T("Нет базы камер","No camera database","Keine Kamera-Datenbank");
            strcpy(hint,T("Проверьте базу в разделе «База камер»","Check the database in Camera database","Datenbank im Abschnitt Kamera-Datenbank prüfen"));
        } else {
            title=T("Впереди камер нет","No cameras ahead","Keine Kameras voraus");
            strcpy(hint,T("В радиусе действия целей нет","No targets in range","Keine Ziele im Bereich"));
        }
        line(216,title); line(217,hint); line(218,""); line(219,""); line(220,""); line(221,foot);
        return;
    }
    const unsigned shownCount = s.nearbyCount < radar::MaxTargets ? s.nearbyCount : radar::MaxTargets;
    for(unsigned i=0;i<radar::MaxTargets;i++) {
        if(i<shownCount) {
            const gps::Sample::Nearby &n=s.nearby[i];
            radar::Point center;
            if(!radar::project(n.distance,n.angle,center) ||
               !radar::validTarget(n.type,n.distance,n.angle)) {
                if(markers[i].shown) {
                    app->setProperty(radar::MarkerComponentFirst+i, 3, Parcel(false));
                    markers[i].shown=false;
                }
                continue;
            }
            const unsigned model=icons::ModelNearbyFirst+i;
            setImage(model,icons::nearbyIcon(n.type,n.limit));
            const radar::Point origin=radar::markerOrigin(center);
            const unsigned component=radar::MarkerComponentFirst+i;
            if(!markers[i].shown) {
                app->setProperty(component,20,Parcel(origin.x));
                app->setProperty(component,21,Parcel(origin.y));
                markers[i].x=origin.x; markers[i].y=origin.y;
                app->setProperty(component,3,Parcel(true));
                markers[i].shown=true;
            } else {
                if(markers[i].x!=origin.x) { app->setProperty(component,20,Parcel(origin.x)); markers[i].x=origin.x; }
                if(markers[i].y!=origin.y) { app->setProperty(component,21,Parcel(origin.y)); markers[i].y=origin.y; }
            }
        } else if(markers[i].shown) {
            app->setProperty(radar::MarkerComponentFirst+i, 3, Parcel(false));
            markers[i].shown=false;
        }
    }
    char sub[96];
    if(s.nearbyTotal>shownCount)
        snprintf(sub,sizeof(sub),T("%u+%u целей · радиус 1000 м","%u+%u targets · radius 1000 m","%u+%u Ziele · Radius 1000 m"),
                 shownCount,s.nearbyTotal-shownCount);
    else
        snprintf(sub,sizeof(sub),T("%u целей · радиус 1000 м","%u targets · radius 1000 m","%u Ziele · Radius 1000 m"),
                 s.nearbyTotal?s.nearbyTotal:shownCount);
    line(216,sub); line(217,""); line(218,""); line(219,""); line(220,""); line(221,foot);
    // Only the primary (nearest/current) target gets a ring and distance label.
    const gps::Sample::Nearby &primary=s.nearby[0];
    radar::Point primaryCenter;
    const bool primaryOk=radar::project(primary.distance,primary.angle,primaryCenter) &&
                         radar::validTarget(primary.type,primary.distance,primary.angle);
    if(primaryOk) {
        const radar::Point sp=radar::selectionOrigin(primaryCenter);
        if(!selShown) {
            app->setProperty(radar::SelectionComponent,20,Parcel(sp.x));
            app->setProperty(radar::SelectionComponent,21,Parcel(sp.y));
            selX=sp.x; selY=sp.y;
            app->setProperty(radar::SelectionComponent,3,Parcel(true));
            selShown=true;
        } else {
            if(selX!=sp.x) { app->setProperty(radar::SelectionComponent,20,Parcel(sp.x)); selX=sp.x; }
            if(selY!=sp.y) { app->setProperty(radar::SelectionComponent,21,Parcel(sp.y)); selY=sp.y; }
        }
        char cap[64];
        if(primary.group>1) snprintf(cap,sizeof(cap),T("×%d · %d м","×%d · %d m","×%d · %d m"),primary.group,primary.distance);
        else snprintf(cap,sizeof(cap),"%d м",primary.distance);
        line(radar::CaptionModel,cap);
        setImage(radar::CaptionBadgeModel,primary.group>1?
                 icons::RadarCaptionGroup:icons::RadarCaptionSingle);
        const radar::Point cp=radar::captionOrigin(primaryCenter);
        if(!badgeShown) {
            app->setProperty(radar::CaptionBadgeComponent,20,Parcel(cp.x));
            app->setProperty(radar::CaptionBadgeComponent,21,Parcel(cp.y));
            badgeX=cp.x; badgeY=cp.y;
            app->setProperty(radar::CaptionBadgeComponent,3,Parcel(true));
            badgeShown=true;
        } else {
            if(badgeX!=cp.x) { app->setProperty(radar::CaptionBadgeComponent,20,Parcel(cp.x)); badgeX=cp.x; }
            if(badgeY!=cp.y) { app->setProperty(radar::CaptionBadgeComponent,21,Parcel(cp.y)); badgeY=cp.y; }
        }
        if(!capShown) {
            app->setProperty(radar::CaptionComponent,20,Parcel(cp.x));
            app->setProperty(radar::CaptionComponent,21,Parcel(cp.y));
            capX=cp.x; capY=cp.y;
            app->setProperty(radar::CaptionComponent,3,Parcel(true));
            capShown=true;
        } else {
            if(capX!=cp.x) { app->setProperty(radar::CaptionComponent,20,Parcel(cp.x)); capX=cp.x; }
            if(capY!=cp.y) { app->setProperty(radar::CaptionComponent,21,Parcel(cp.y)); capY=cp.y; }
        }
    } else {
        if(selShown) { app->setProperty(radar::SelectionComponent,3,Parcel(false)); selShown=false; }
        if(capShown) { app->setProperty(radar::CaptionComponent,3,Parcel(false)); capShown=false; }
        if(badgeShown) { app->setProperty(radar::CaptionBadgeComponent,3,Parcel(false)); badgeShown=false; }
        line(radar::CaptionModel,"");
    }
}
#endif
static void refresh(unsigned tick) {
#ifndef SPEEDCAM_RENDER_TEST
#ifdef SC_LIVE
    syncControls();
    syncDisplayRows();
    syncFilterRows();
    syncHudStatusLine();
    const gps::Sample &s=gps::sample;
    speedcam::CameraView v=speedcam::live();
    static bool firstDisplay;
    if(s.valid && !firstDisplay) {
        firstDisplay=true;
        scdiag::log("GPS display first seq=%u",s.sequence);
    }
    char db[180],info[180],usb[180];
    line(206,!gps::alive?T("Звук: служба недоступна","Sound: service unavailable","Ton: Dienst nicht verfügbar"):
             soundStatusText(s.soundState));
    const bool dbRunning=gps::alive && s.dbOpResult==gps::DB_RESULT_RUNNING;
    if(!gps::alive) {
        line(207,T("Ожидание службы","Waiting for service","Warte auf Dienst"));
        line(208,T("База камер недоступна","Camera database unavailable","Kamera-Datenbank nicht verfügbar"));
    } else if(s.dbError) {
        snprintf(db,sizeof(db),T("Ошибка базы (%d) · %u камер","Database error (%d) · %u cameras","Datenbankfehler (%d) · %u Kameras"),
                 s.dbError,s.count);
        line(207,db);
        line(208,T("Проверьте файл или загрузите с USB","Check the file or load from USB","Datei prüfen oder von USB laden"));
    } else if(s.dbSource==gps::DB_SOURCE_NONE) {
        line(207,T("Нет базы камер","No camera database","Keine Kamera-Datenbank"));
        line(208,T("Обнаружение камер отключено","Camera detection disabled","Kameraerkennung aus"));
    } else {
        snprintf(db,sizeof(db),T("Активная база: %u · %s","Active database: %u · %s","Aktive Datenbank: %u · %s"),
                 s.count,dbDateOrUnknown(s));
        line(207,db);
        snprintf(info,sizeof(info),T("Источник: %s","Source: %s","Quelle: %s"),dbSourceText(s.dbSource));
        line(208,info);
    }
    if(!gps::alive) { dbPendingStamp=0; dbConfirmDelete=false; }
    else {
        if(dbPendingStamp && s.dbOpStamp>=dbPendingStamp) dbPendingStamp=0;
        else if(dbPendingStamp && scdiag::now()-dbPendingStamp>3000) {
            scdiag::log("db command timeout stamp=%u",dbPendingStamp);
            dbPendingStamp=0;
        }
        if(dbConfirmDelete && (s.dbOpResult==gps::DB_RESULT_RUNNING || scdiag::now()-dbConfirmStamp>15000))
            dbConfirmDelete=false;
    }
    if(s.dbUsbFound) {
        char size[32];
        dbFormatSize(s.dbUsbSize,size,sizeof(size));
        if(s.dbUsbDate[0] && strcmp(s.dbUsbDate,"-"))
            snprintf(usb,sizeof(usb),"USB: cameras.txt · %s · %.19s",size,s.dbUsbDate);
        else snprintf(usb,sizeof(usb),"USB: cameras.txt · %s",size);
    } else strcpy(usb,T("USB: cameras.txt не найден","USB: cameras.txt not found","USB: cameras.txt nicht gefunden"));
    static bool dbConfirmShown;
    if(dbConfirmShown!=dbConfirmDelete) {
        dbConfirmShown=dbConfirmDelete;
        scdiag::log("db confirm=%d",dbConfirmDelete?1:0);
    }
    line(224,usb);
    line(225,dbConfirmDelete?
         T("Нажмите «Удалить базу» ещё раз для подтверждения","Press «Delete database» again to confirm","„Datenbank löschen“ erneut drücken"):
         T("При ошибке старая база сохраняется","Old database is kept on error","Bei Fehler bleibt alte Datenbank"));
    line(226,T("Выбирается более свежая база по дате","The newer database by date is used","Es wird die neuere Datenbank nach Datum verwendet"));
    char dbStat[160];
    const char* dbStatus;
    if(!gps::alive) dbStatus=T("Служба SpeedCam недоступна","SpeedCam service unavailable","SpeedCam-Dienst nicht verfügbar");
    else if(dbPendingStamp || dbRunning) {
        dbProgressText(s,dbStat,sizeof(dbStat));
        dbStatus=dbStat;
    } else dbStatus=dbStatusText(s,dbStat,sizeof(dbStat));
    line(223,dbStatus);
    updateNearby(s);
    char coords[96],speed[96];
    if(s.valid) snprintf(coords,sizeof(coords),"GPS   %.5f   %.5f",s.lat/1e7,s.lon/1e7);
    else strcpy(coords,v.type);
    char km[16]="--",direction[24]="--";
    if(gps::alive && s.kmh>=0) sprintf(km,"%d",s.kmh);
    // 0x203 is a separate compass stream and updates without waiting for the next 0x440 position.
    if(s.haveHeading) sprintf(direction,"%d°",s.compass);
    else if(s.valid && s.course>=0) sprintf(direction,"%d°",s.course);
    snprintf(speed,sizeof(speed),T("%s км/ч   /   Курс %s","%s km/h   /   Course %s","%s km/h   /   Kurs %s"),km,direction);
    line(202,coords);
    line(203,speed);
    char sats[16]="--",hdop[16]="--";
    if(gps::alive && s.haveStatus) sprintf(sats,"%d",s.sats);
    if(s.valid && s.hdop>0) sprintf(hdop,"%d,%d",s.hdop/10,s.hdop%10);
    snprintf(speed,sizeof(speed),T("MOST  %s   Спутники %s   HDOP %s","MOST  %s   Satellites %s   HDOP %s","MOST  %s   Satelliten %s   HDOP %s"),
             !s.valid?"--":gpsModeText(s.mode),sats,hdop);
    line(214,speed);
    char rawHd[16]="--", order[48]="", a1[120], a2[120], a3[120];
    if(s.rawHdop>0) snprintf(rawHd,sizeof(rawHd),"%d,%d",s.rawHdop/10,s.rawHdop%10);
    orderText(s,order,sizeof(order));
    unsigned age=s.stamp?(scdiag::now()-s.stamp)/1000:0;
    unsigned page=(tick/20)%6;    // plugin tick is 200 ms in the live build: four seconds per page
    if(page==0) {
        snprintf(a1,sizeof(a1),T("Служба %s · MOST %s · %s","Service %s · MOST %s · %s","Dienst %s · MOST %s · %s"),
                 gps::alive?"OK":T("нет","no","nein"),s.linkUp?"OK":"--",scusb::ready()?"USB":"RAM");
        snprintf(a2,sizeof(a2),T("440 %u · C00 %u · 203 %u · принято %u","440 %u · C00 %u · 203 %u · accepted %u","440 %u · C00 %u · 203 %u · akzeptiert %u"),
                 s.packets,s.statusPackets,s.headingPackets,s.accepted);
        snprintf(a3,sizeof(a3),T("режим %s · fix %d · HDOP %s · %u с","mode %s · fix %d · HDOP %s · %u s","Modus %s · fix %d · HDOP %s · %u s"),
                 !s.valid?"--":gpsModeText(s.mode),s.fixCode,rawHd,age);
    } else if(page==1) {
        snprintf(a1,sizeof(a1),T("6WB %s · приоритет %s · mask %u","6WB %s · priority %s · mask %u","6WB %s · Priorität %s · mask %u"),
                 clusterStateText(s.cwbState),s.cwbPriority?T("вкл","on","ein"):T("выкл","off","aus"),s.cwbMask);
        snprintf(a2,sizeof(a2),T("free %u · busy %u · unknown %u · shared %u","free %u · busy %u · unknown %u · shared %u","frei %u · belegt %u · unbek. %u · geteilt %u"),
                 s.cwbFree,s.cwbOccupied,s.cwbUnknown,s.cwbShared);
        snprintf(a3,sizeof(a3),T("запр. %u · очер. %s · отв. %u · ош. %u","request %u · queue %s · answers %u · errors %u","Anfrage %u · Warteschl. %s · Antwort. %u · Fehler %u"),
                 s.cwbWanted,submitResultText(s.cwbResult),s.cwbAnswers,s.cwbErrors);
    } else if(page==2) {
        snprintf(a1,sizeof(a1),"CID %s · %s",cidResultText(s.cidResult),cidReasonText(s.cidReason));
        snprintf(a2,sizeof(a2),T("порядок %s · блок %u","order %s · block %u","Reihenfolge %s · Block %u"),
                 order[0]?order:"-",s.cidBlock);
        snprintf(a3,sizeof(a3),T("окно 1380 %s · контекст %u","window 1380 %s · context %u","Fenster 1380 %s · Kontext %u"),
                 s.cidResult>0?T("видно","visible","sichtbar"):
                 s.cidResult<0?T("ошибка","error","Fehler"):T("скрыто","hidden","ausgeblendet"),
                 s.cidBlockContext);
    } else if(page==3) {
        snprintf(a1,sizeof(a1),T("GPS %s · fix %d · HDOP %s · спутники %s","GPS %s · fix %d · HDOP %s · satellites %s","GPS %s · fix %d · HDOP %s · Satelliten %s"),
                 !s.valid?"--":gpsModeText(s.mode),s.fixCode,rawHd,sats);
        snprintf(a2,sizeof(a2),T("отказ %s · hdop %u · fix %u · %u с","reject %s · hdop %u · fix %u · %u s","Ablehnung %s · hdop %u · fix %u · %u s"),
                 rejectText(s.rejectReason),s.rejectHdop,s.rejectFix,age);
        snprintf(a3,sizeof(a3),T("рез. %s %u · ист. %X/%X/%X","nav %s %u · src %X/%X/%X","Nav %s %u · Q %X/%X/%X"),
                 navSourceText(s.navUsed),s.navAccepted,s.navSeen,s.navDecoded,s.navValid);
    } else if(page==4) {
        const char* soundHead;
        switch(s.soundState) {
            case gps::SOUND_RUNNING:
                soundHead=T("Звук: сигнал превышения","Sound: over-speed signal","Ton: Überschreitungssignal");
                break;
            case gps::SOUND_OK: soundHead=T("Звук: OK","Sound: OK","Ton: OK"); break;
            case gps::SOUND_UNAVAILABLE: soundHead=T("Звук: нет выхода","Sound: no output","Ton: kein Ausgang"); break;
            case gps::SOUND_FAILED: soundHead=T("Звук: ошибка","Sound: error","Ton: Fehler"); break;
            default: soundHead=T("Звук: сигналов ещё не было","Sound: no events yet","Ton: noch keine Ereignisse");
        }
        snprintf(a1,sizeof(a1),"%s",soundHead);
        if(s.soundState==gps::SOUND_OK || s.soundState==gps::SOUND_FAILED)
            snprintf(a2,sizeof(a2),T("A2I: записей %u · %u мс · %u %%","A2I: writes %u · %u ms · %u %%","A2I: Schreibvorg. %u · %u ms · %u %%"),
                     s.soundWrites,s.soundMs,s.soundVolume);
        else if(s.soundState==gps::SOUND_RUNNING)
            snprintf(a2,sizeof(a2),T("ожидание завершения · %u %%","waiting for result · %u %%","warte auf Ergebnis · %u %%"),
                     s.soundVolume);
        else
            snprintf(a2,sizeof(a2),T("Причина: выход не подтверждён","Reason: output not confirmed","Grund: Ausgang nicht bestätigt"));
        snprintf(a3,sizeof(a3),T("Настройка: звук %s · %s","Setting: sound %s · %s","Einstellung: Ton %s · %s"),
                 soundOnOffText(),soundVolumeText(prefs::get(6)));
    } else {
        char chosen[8]="",skipped[8]="";
        display::formatElementMask(s.cwbChosen,chosen,sizeof(chosen));
        display::formatElementMask(s.cwbSkip,skipped,sizeof(skipped));
        snprintf(a1,sizeof(a1),T("6WB поля S:%c T:%c D:%c I:%c B:%c F:%c",
                                 "6WB fields S:%c T:%c D:%c I:%c B:%c F:%c",
                                 "6WB Felder S:%c T:%c D:%c I:%c B:%c F:%c"),
                 cwbFieldGlyph(s.cwbField[0]),cwbFieldGlyph(s.cwbField[1]),
                 cwbFieldGlyph(s.cwbField[2]),cwbFieldGlyph(s.cwbField[3]),
                 cwbFieldGlyph(s.cwbField[4]),cwbFieldGlyph(s.cwbField[5]));
        const char* mode=s.cwbMode==display::ModeFree?T("свободные","free","frei"):
                         s.cwbMode==display::ModePriority?T("приоритет","priority","Prioritat"):
                         T("адаптивный","adaptive","adaptiv");
        snprintf(a2,sizeof(a2),T("режим %s · выбрано %s · пропуск %s · причина %u",
                                 "mode %s · chosen %s · skipped %s · reason %u",
                                 "Modus %s · gewahlt %s · ubersprungen %s · Grund %u"),
                 mode,chosen[0]?chosen:"-",skipped[0]?skipped:"-",s.cwbReason);
        snprintf(a3,sizeof(a3),T("0x1A только тип; 0x1B/1C пара; 0x35 не текст",
                                 "0x1A type only; 0x1B/1C pair; 0x35 not text",
                                 "0x1A nur Typ; 0x1B/1C Paar; 0x35 kein Text"));
    }
    char pageline[152];
    snprintf(pageline,sizeof(pageline),"%u/6  %s",page+1,a1);
    line(209,pageline);
    line(210,a2);
    line(211,a3);
    if(gps::suspended) {
        line(209,T("Приложение остановлено","Application stopped","App gestoppt"));
        line(210,T("Нажмите «Запустить приложение»","Press «Start application»","„App starten“ drücken"));
        line(211,T("Демон, оверлей, 6WB и звук остановлены","Service, overlay, 6WB and sound stopped","Dienst, Overlay, 6WB und Ton gestoppt"));
    }
#else
    speedcam::CameraView v=speedcam::demo(tick);
    char summary[160];
    if (strstr(v.range," м")) snprintf(summary,sizeof(summary),T("%s км/ч   /   %s","%s km/h   /   %s","%s km/h   /   %s"),v.main,v.range);
    else snprintf(summary,sizeof(summary),"%s   %s",v.main,v.range);
    line(200,v.type);
    line(201,summary);
    line(202,tick%24<3?T("Демо   /   Поиск GPS","Demo   /   GPS search","Demo   /   GPS-Suche"):
                       T("Демо   /   GPS","Demo   /   GPS","Demo   /   GPS"));
    char speed[80];
    unsigned phase=tick%24;
    unsigned kmh=phase<6 || phase>=21?48+phase%4:phase>=15?74+phase%4:phase<11?55+phase%4:66+phase%3;
    snprintf(speed,sizeof(speed),T("Скорость   %u км/ч","Speed   %u km/h","Tempo   %u km/h"),kmh);
    line(203,phase<3?T("Ожидание данных","Waiting for data","Warte auf Daten"):speed);
    snprintf(summary,sizeof(summary),"RHMI   /   %u %s",tick,T("с","s","s"));
    line(210,summary);
#endif
#endif
}
}
