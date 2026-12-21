// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Camera and road-warning kinds shared by the daemon and the RHMI plugin.
// Names and identifiers follow the RadarBase reference list of camera and warning types:
// https://radarbase.info/forum/topik/446 (and the matching getObjectTypes ids).
#pragma once

namespace nbt { namespace cameras {

enum Kind {
    KindUnknown = 0,
    KindStationary = 1,          // Стационарная камера
    KindDpsPost = 2,             // Стационарный пост ДПС
    KindRedLight = 3,            // Камера на красный и СТОП-линию
    KindSection = 4,             // Секционная или парная камера
    KindMobile = 5,              // Мобильная засада или тренога
    KindDangerCrosswalk = 7,     // Опасный пешеходный переход
    KindSmart = 10,              // Умная камера с контролем всех ПДД
    KindBusLane = 11,            // Контроль полосы общественного транспорта
    KindRoadside = 12,           // Контроль движения по обочине
    KindMarking = 13,            // Контроль пересечения разметки
    KindTunnel = 14,             // Камера в тоннеле
    KindCctv = 15,               // Камера наблюдения
    KindDummy = 16,              // Муляж камеры
    KindPlaton = 17,             // Платон: контроль грузовиков
    KindNoStopping = 18,         // Камера на запрещённую остановку
    KindPairStart = 41,          // Камера расчёта средней скорости (начало участка)
    KindPairEnd = 42,            // Камера съезда с участка ограничения средней скорости
    KindPairMid = 43,            // Парная камера: промежуточный контроль
    KindNoStop = 103,            // Камера на проезд знака «СТОП» без остановки
    KindFrequentMobile = 105,    // Вероятная мобильная засада или тренога
    KindAntiVandal = 106,        // Антивандальный бокс
    KindCrosswalk = 107,         // Камера на пешеходный переход
    KindWeight = 171,            // Весовой контроль
    KindChildren = 701,          // Внимание, дети!
    KindGiveWay = 702,           // Уступи дорогу
    KindStopSign = 703,          // Знак «СТОП»
    KindTown = 704,              // Начало населённого пункта
    KindTownEnd = 705            // Конец населённого пункта
};

// OpenSpeedcam export codes are not the same as the RadarBase ids above. The mapping is
// kept in one adapter so a future data source or format never relies on a single code.
inline int kindFromOpenSpeedcam(unsigned code) {
    switch (code) {
        case 1: return KindStationary;
        case 2: return KindRedLight;   // legacy traffic-signal camera
        case 3: return KindRedLight;
        case 4: return KindSection;
        case 5: return KindMobile;
        case 41: return KindPairStart; // Average speed calculation camera (section start)
        case 42: return KindPairEnd;   // Exit camera of the average speed section
        case 43: return KindPairMid;   // Intermediate average-speed control
        case 106: return KindDpsPost;  // OpenSpeedcam stationary_porst_dps
        default: return KindUnknown;
    }
}

struct KindInfo {
    int id;
    const char* ru;
    const char* en;
    const char* de;
    const char* shortRu;
};

inline const KindInfo* kindTable(unsigned* count = 0) {
    static const KindInfo table[] = {
        {KindStationary, "Стационарная камера", "Speed camera", "Feste Kamera", "Стац."},
        {KindDpsPost, "Стационарный пост ДПС", "Road police post", "Fester Verkehrsposten", "ДПС"},
        {KindRedLight, "Камера на красный и СТОП-линию", "Red light and stop line camera", "Rotlicht- und Haltelinienkamera", "Красн."},
        {KindSection, "Секционная или парная камера", "Section or paired camera", "Abschnitts- oder Paarkamera", "Средн."},
        {KindMobile, "Мобильная засада или тренога", "Mobile ambush or tripod", "Mobile Kontrolle oder Stativ", "Моб."},
        {KindDangerCrosswalk, "Опасный пешеходный переход", "Dangerous pedestrian crossing", "Gefährlicher Fußgängerüberweg", "Переход"},
        {KindSmart, "Умная камера с контролем всех ПДД", "Smart all-rules camera", "Intelligente Allround-Kamera", "Умная"},
        {KindBusLane, "Контроль полосы общественного транспорта", "Bus lane control", "Kontrolle der Busspur", "Полоса ОТ"},
        {KindRoadside, "Контроль движения по обочине", "Roadside driving control", "Kontrolle des Seitenstreifens", "Обочина"},
        {KindMarking, "Контроль пересечения разметки", "Road marking control", "Markierungsüberwachung", "Разметка"},
        {KindTunnel, "Камера в тоннеле", "Tunnel camera", "Tunnelkamera", "Тоннель"},
        {KindCctv, "Камера наблюдения", "CCTV camera", "Überwachungskamera", "Наблюд."},
        {KindDummy, "Муляж камеры", "Dummy camera", "Kamera-Attrappe", "Муляж"},
        {KindPlaton, "Платон: контроль грузовиков", "Platon truck toll control", "Platon-Lkw-Kontrolle", "Платон"},
        {KindNoStopping, "Камера на запрещённую остановку", "No-stopping camera", "Halteverbotskamera", "Остановка"},
        {KindPairStart, "Камера расчёта средней скорости", "Average speed calculation camera", "Durchschnittsgeschwindigkeitskamera", "Расчёт"},
        {KindPairEnd, "Камера съезда с участка ограничения средней скорости", "Average speed section exit camera", "Kamera am Ausgang des Durchschnittsabschnitts", "Съезд"},
        {KindPairMid, "Парная камера: промежуточный контроль", "Paired camera: midpoint control", "Paarkamera: Zwischenkontrolle", "Сер. уч."},
        {KindNoStop, "Камера на проезд знака «СТОП» без остановки", "Stop sign violation camera", "Kamera für überfahrenes Stoppschild", "СТОП"},
        {KindFrequentMobile, "Вероятная мобильная засада или тренога", "Frequent mobile ambush or tripod", "Häufige mobile Kontrolle oder Stativ", "Засада"},
        {KindAntiVandal, "Антивандальный бокс", "Vandal-proof box", "Vandalisierungsschutzgehäuse", "Бокс"},
        {KindCrosswalk, "Камера на пешеходный переход", "Pedestrian crossing camera", "Fußgängerüberwegkamera", "Переход"},
        {KindWeight, "Весовой контроль", "Weight control", "Gewichtskontrolle", "Вес"},
        {KindChildren, "Внимание, дети!", "Watch for children!", "Achtung, Kinder!", "Дети"},
        {KindGiveWay, "Уступи дорогу", "Give way", "Vorfahrt gewähren", "Уступи"},
        {KindStopSign, "Знак «СТОП»", "STOP sign", "STOPP-Schild", "СТОП"},
        {KindTown, "Начало населённого пункта", "Town entry", "Ortsanfang", "Н.п."},
        {KindTownEnd, "Конец населённого пункта", "Town exit", "Ortsende", "Конец н.п."}
    };
    if (count) *count = (unsigned)(sizeof(table) / sizeof(table[0]));
    return table;
}

inline const KindInfo* kindInfo(int kind) {
    unsigned count = 0;
    const KindInfo* table = kindTable(&count);
    for (unsigned i = 0; i < count; ++i)
        if (table[i].id == kind) return &table[i];
    return 0;
}

inline bool kindValid(int kind) { return kindInfo(kind) != 0; }
inline const char* kindRu(int kind) {
    const KindInfo* info = kindInfo(kind);
    return info ? info->ru : "Камера";
}
inline const char* kindEn(int kind) {
    const KindInfo* info = kindInfo(kind);
    return info ? info->en : "Camera";
}
inline const char* kindDe(int kind) {
    const KindInfo* info = kindInfo(kind);
    return info ? info->de : "Kamera";
}
inline const char* kindShortRu(int kind) {
    const KindInfo* info = kindInfo(kind);
    return info ? info->shortRu : "Камера";
}

inline bool kindIsRedLightGroup(int kind) {
    return kind == KindRedLight || kind == KindNoStop;
}
inline bool kindIsAverageGroup(int kind) {
    return kind == KindSection || kind == KindPairStart || kind == KindPairEnd || kind == KindPairMid;
}
inline bool kindIsAverageSpeedGroup(int kind) {
    return kind == KindPairStart || kind == KindPairEnd || kind == KindPairMid;
}

// Six independent camera-filter checkboxes. All bits set means all cameras.
enum FilterBit {
    FilterStationary = 1u << 0,
    FilterDpsPost    = 1u << 1,
    FilterRedLight   = 1u << 2,
    FilterSection    = 1u << 3,
    FilterMobile     = 1u << 4,
    FilterAverage    = 1u << 5,
    FilterAll        = 0x3Fu
};
inline bool kindMatchesFilter(int kind, unsigned mask) {
    if ((mask & FilterStationary) && kind == KindStationary) return true;
    if ((mask & FilterDpsPost) && kind == KindDpsPost) return true;
    if ((mask & FilterRedLight) && kindIsRedLightGroup(kind)) return true;
    if ((mask & FilterSection) && kind == KindSection) return true;
    if ((mask & FilterMobile) && kind == KindMobile) return true;
    if ((mask & FilterAverage) && kindIsAverageSpeedGroup(kind)) return true;
    return false;
}

} }
