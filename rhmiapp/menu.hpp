#pragma once
namespace ui {
static void line(unsigned model,const char* text) {
    unsigned short buf[192];
    unsigned n=0;
    for(const unsigned char *p=(const unsigned char*)text;*p && n<191;++p) {
        if(*p<128) buf[n++]=*p;
        else if((*p&224)==192 && p[1]) {
            buf[n++]=((*p&31)<<6)|(p[1]&63); ++p;
        }
    }
    buf[n]=0;
    app->updateModel(model,BasicString<unsigned short>(buf));
}
#ifdef SC_LIVE
static display::Settings output;
static void syncDisplay() {
    for(unsigned i=0;i<display::Count;i++) app->updateModel(700+i,TextID(1000+i*10+output.v[i]));
}
template<unsigned I> static bool control(void*,const Parcel&) {
    if(!running || !app) return false;
    if(I<display::Count) {
        bool ok=output.cycle(I);
        scdiag::log("display option=%u saved=%d",I,ok);
        syncDisplay();
    } else {
        display::Request req={};
        bool ok=req.send(I-display::Count+1);
        scdiag::log("test request=%u ok=%d",req.kind,ok);
        line(215,!ok?"Ошибка запуска":req.kind==display::Stop || req.kind==display::Release?"Остановлено":"Тест до 15 с");
    }
    return true;
}
#endif
static void options() {
    for(unsigned i=0;i<7;++i) app->updateModel(400+i,TextID(500+10*i+prefs::get(i)));
    line(204,prefs::temporary?"Только до перезапуска":"Нажмите для изменения");
    line(205,"Приоритет после паузы навигации");
    line(206,"Звуковые сигналы пока недоступны");
    line(211,prefs::temporary?"Настройки в памяти":"Настройки локальные");
}
template<unsigned I> static bool change(void *,const Parcel&) {
    if (!running || !app) return false;
    prefs::cycle(I);
    options();
    static const char *names[][4]={
        {"Предупреждения вкл.","Предупреждения выкл."},
        {"Дистанция 500 м","Дистанция 1000 м","Дистанция 300 м"},
        {"Порог +1 км/ч","Порог +10 км/ч","Порог +20 км/ч"},
        {"Все камеры","Стационарные","Средняя скорость"},
        {"6WB выкл. ","6WB вкл. "},
        {"Звук выкл. ","Звук вкл. "},
        {"Громкость 50 %","Громкость 75 %","Громкость 100 %","Громкость 25 %"}
    };
    line(I<4?204:I==4?205:206,names[I][prefs::get(I)]);
    return true;
}
static void setup(PluginApp *self) {
    prefs::load();
    typedef bool (*Handler)(void*,const Parcel&);
#ifdef SC_LIVE
    const Handler outputs[]={control<0>,control<1>,control<2>,control<3>,control<4>,control<5>,control<6>,control<7>,control<8>,control<9>,control<10>,control<11>,control<12>,control<13>,control<14>,control<15>,control<16>,control<17>,control<18>,control<19>,control<20>,control<21>,control<22>,control<23>,control<24>,control<25>,control<26>,control<27>,control<28>,control<29>,control<30>};
    for(unsigned i=0;i<sizeof(outputs)/sizeof(outputs[0]);i++) {
        ActionDelegate d={self,outputs[i]};
        self->addHandler(800+i,d);
    }
#endif
    const Handler callbacks[]={change<0>,change<1>,change<2>,change<3>,change<4>,change<5>,change<6>};
    for(unsigned i=0;i<7;++i) {
        ActionDelegate d={self,callbacks[i]};
        self->addHandler(300+i,d);
    }
}
static void start() {
    options();
#ifdef SC_LIVE
    output.load(); syncDisplay(); line(215,"Тесты только на стоянке");
    line(207,"База не подключена");
    line(208,"Обнаружение камер отключено");
    line(212,"SpeedCam 0.6.2");
    line(213,"ID6 Light   /   GPS MOST");
    line(209,"Лог   /dev/shmem/SpeedCam.log");
#else
    line(207,"Демонстрационная база");
    line(208,"Камера 60 км/ч и участок 80 км/ч");
    line(209,"Лог   /dev/shmem/SpeedCam.log");
    line(212,"SpeedCam 0.3.0");
    line(213,"ID6 Light   /   Демонстрация");
#endif
}
#ifdef SC_LIVE
static const char* cidResultRu(int r) {
    return r>0?"показан":r<0?"ошибка":"скрыт";
}
static const char* cidReasonRu(unsigned r) {
    switch(r) {
        case scdiag::CID_UNKNOWN_ORDER: return "неизвестный порядок";
        case scdiag::CID_ID_OCCUPIED: return "ID занят";
        case scdiag::CID_SURFACE_MISSING: return "нет поверхности";
        case scdiag::CID_SCREEN: return "Screen недоступен";
        case scdiag::CID_ORDER: return "ошибка порядка";
        case scdiag::CID_POST: return "ошибка кадра";
        case scdiag::CID_BLOCKED: return "блокировка HMI";
        case scdiag::CID_HIDDEN: return "скрыто";
        case scdiag::CID_SHOWN: return "показан";
        default: return "-";
    }
}
static const char* clusterStateRu(unsigned s) {
    switch(s) {
        case 0: return "offline";
        case 1: return "ready";
        case 2: return "nav";
        case 3: return "failed";
        default: return "?";
    }
}
static const char* submitResultRu(unsigned r) {
    switch(r) {
        case 0: return "в очереди";
        case 1: return "заменено";
        case 2: return "объединено";
        case 3: return "не готово";
        case 4: return "отказ";
        default: return "нет";
    }
}
static const char* rejectRu(unsigned r) {
    switch(r) {
        case scdiag::FALLBACK_HDOP: return "HDOP";
        case scdiag::FALLBACK_FIX: return "fixCode";
        case scdiag::FALLBACK_EXT: return "нет полей";
        default: return "нет";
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
#endif
static void refresh(unsigned tick) {
#ifndef SPEEDCAM_RENDER_TEST
#ifdef SC_LIVE
    const gps::Sample &s=gps::sample;
    speedcam::CameraView v=speedcam::live();
    char db[100],info[120];
    snprintf(db,sizeof(db),"Камер в базе   %u",s.count);
    line(207,db);
    snprintf(info,sizeof(info),"Дата   %.19s",s.date);
    line(208,!gps::alive?"Ожидание службы":s.dbError?(s.count?"Ошибка обновления":"База недоступна"):info);
    line(200,s.type?v.type:!s.valid || s.disabled || !s.count?v.type:"Впереди камер нет");
    if(s.type) snprintf(info,sizeof(info),"%s км/ч   /   %s",v.main,v.range);
    else strcpy(info,"");
    line(201,info);
    char coords[96],speed[96];
    if(s.valid) snprintf(coords,sizeof(coords),"GPS   %.5f   %.5f",s.lat/1e7,s.lon/1e7);
    else strcpy(coords,v.type);
    char km[16]="--",direction[24]="--";
    if(s.valid && s.kmh>=0) sprintf(km,"%d",s.kmh);
    if(s.valid && s.course>=0) sprintf(direction,"%d°",s.course);
    if(s.valid && s.course<0 && s.haveHeading) sprintf(direction,"%d° (компас)",s.compass);
    snprintf(speed,sizeof(speed),"%s км/ч   /   Курс %s",km,direction);
    line(215,s.blocked?"Для теста выберите P":s.test?"Выполняется тест":"Тесты только на стоянке");
    line(202,s.test?"Тест SpeedCam":coords);
    line(203,speed);
    char sats[16]="--",hdop[16]="--";
    if(gps::alive && s.haveStatus) sprintf(sats,"%d",s.sats);
    if(s.valid && s.hdop>0) sprintf(hdop,"%d,%d",s.hdop/10,s.hdop%10);
    snprintf(speed,sizeof(speed),"MOST  %s   Спутники %s   HDOP %s",
             !s.valid?"--":s.mode==1?"3D":"fallback",sats,hdop);
    line(214,speed);
    char rawHd[16]="--", order[48]="", a1[120], a2[120], a3[120];
    if(s.rawHdop>0) snprintf(rawHd,sizeof(rawHd),"%d,%d",s.rawHdop/10,s.rawHdop%10);
    orderText(s,order,sizeof(order));
    unsigned age=s.stamp?(scdiag::now()-s.stamp)/1000:0;
    unsigned page=(tick/4)%4;
    if(page==0) {
        snprintf(a1,sizeof(a1),"Служба %s   MOST %s   лог %s",
                 gps::alive?"OK":"нет",s.linkUp?"OK":"--",scusb::ready()?"USB":"RAM");
        snprintf(a2,sizeof(a2),"GPS 440 %u / C00 %u / 203 %u / принято %u",
                 s.packets,s.statusPackets,s.headingPackets,s.accepted);
        snprintf(a3,sizeof(a3),"режим %s   fix %d   HDOP %s   возраст %u с",
                 !s.valid?"--":s.mode==1?"3D":"fallback",s.fixCode,rawHd,age);
    } else if(page==1) {
        snprintf(a1,sizeof(a1),"6WB %s   приоритет %s   mask %u",
                 clusterStateRu(s.cwbState),s.cwbPriority?"вкл":"выкл",s.cwbMask);
        snprintf(a2,sizeof(a2),"свободно %u / занято %u / неизв. %u / общие %u",
                 s.cwbFree,s.cwbOccupied,s.cwbUnknown,s.cwbShared);
        snprintf(a3,sizeof(a3),"запрос %u   очередь %s   ответы %u / ошибки %u",
                 s.cwbWanted,submitResultRu(s.cwbResult),s.cwbAnswers,s.cwbErrors);
    } else if(page==2) {
        snprintf(a1,sizeof(a1),"CID %s   %s",cidResultRu(s.cidResult),cidReasonRu(s.cidReason));
        snprintf(a2,sizeof(a2),"порядок %s   блок %u",order[0]?order:"-",s.cidBlock);
        snprintf(a3,sizeof(a3),"окно 1380 %s   контекст %u",
                 s.cidResult>0?"видно":s.cidResult<0?"ошибка":"скрыто",s.cidBlockContext);
    } else {
        snprintf(a1,sizeof(a1),"GPS %s   fix %d   HDOP %s   спутники %s",
                 !s.valid?"--":s.mode==1?"3D":"fallback",s.fixCode,rawHd,sats);
        snprintf(a2,sizeof(a2),"отказ %s   hdop %u / fix %u   возраст %u с",
                 rejectRu(s.rejectReason),s.rejectHdop,s.rejectFix,age);
        snprintf(a3,sizeof(a3),"MOST пакеты %u   C00 %u   принято %u",
                 s.packets,s.statusPackets,s.accepted);
    }
    line(209,a1);
    line(210,a2);
    line(211,a3);
#else
    speedcam::CameraView v=speedcam::demo(tick);
    char summary[160];
    if (strstr(v.range," м")) snprintf(summary,sizeof(summary),"%s км/ч   /   %s",v.main,v.range);
    else snprintf(summary,sizeof(summary),"%s   %s",v.main,v.range);
    line(200,v.type);
    line(201,summary);
    line(202,tick%24<3?"Демо   /   Поиск GPS":"Демо   /   GPS");
    char speed[80];
    unsigned phase=tick%24;
    unsigned kmh=phase<6 || phase>=21?48+phase%4:phase>=15?74+phase%4:phase<11?55+phase%4:66+phase%3;
    snprintf(speed,sizeof(speed),"Скорость   %u км/ч",kmh);
    line(203,phase<3?"Ожидание данных":speed);
    snprintf(summary,sizeof(summary),"RHMI   /   %u с",tick);
    line(210,summary);
#endif
#endif
}
}
