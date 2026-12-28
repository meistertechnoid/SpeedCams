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
    KindDangerCrosswalk = 7,     // Опасный пешеходный переход (OpenSpeedcam 100)
    KindBadRoad = 62,            // Плохая дорога / неровность (OpenSpeedcam 103)
    KindSpeedBump = 64,          // Лежачий полицейский / искусственная неровность (OpenSpeedcam 102)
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
    KindTownEnd = 705,           // Конец населённого пункта
    // Internal aggregate kinds for coarse OpenSpeedcam export codes 101/104/105/106.
    // Kept in 0..255 because Camera::type is unsigned char.
    KindRoadSign = 200,          // Ограничение скорости / населённый пункт (OpenSpeedcam 101)
    KindDangerTurn = 201,        // Опасный поворот (OpenSpeedcam 104)
    KindDangerIntersection = 202,// Опасный перекрёсток (OpenSpeedcam 105)
    KindOtherDanger = 203        // Прочая опасность: ДПС, ж/д, обгон, прочее (OpenSpeedcam 106)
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
        case 100: return KindDangerCrosswalk; // crosswalk + cautiouslychildren
        case 101: return KindRoadSign;        // speed_limit + begin/end_village
        case 102: return KindSpeedBump;       // rec_policeman (artificial bump)
        case 103: return KindBadRoad;         // bad_road
        case 104: return KindDangerTurn;      // dang_turn (side not exported)
        case 105: return KindDangerIntersection; // dang_intersection
        case 106: return KindOtherDanger;     // stationary_porst_dps + railroad_crossing + overtaking_proh + dang_other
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
        {KindTownEnd, "Конец населённого пункта", "Town exit", "Ortsende", "Конец н.п."},
        {KindBadRoad, "Плохая дорога / неровность", "Bad road / bump", "Schlechte Fahrbahn", "Дорога"},
        {KindSpeedBump, "Лежачий полицейский", "Speed bump", "Fahrbahnschwelle", "Леж. пол."},
        {KindRoadSign, "Ограничение скорости / населённый пункт", "Speed limit / town sign", "Tempolimit / Ortstafel", "Знак"},
        {KindDangerTurn, "Опасный поворот", "Dangerous turn", "Gefährliche Kurve", "Поворот"},
        {KindDangerIntersection, "Опасный перекрёсток", "Dangerous intersection", "Gefährliche Kreuzung", "Перекрёсток"},
        {KindOtherDanger, "Прочая опасность", "Other road hazard", "Sonstige Gefahr", "Опасность"}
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

// Camera/road-warning filter checkboxes. The original six bits stay compatible;
// the seven new hazard bits are off by default in preferences.
enum FilterBit {
    FilterStationary = 1u << 0,
    FilterDpsPost    = 1u << 1,
    FilterRedLight   = 1u << 2,
    FilterSection    = 1u << 3,
    FilterMobile     = 1u << 4,
    FilterAverage    = 1u << 5,
    FilterCrosswalk  = 1u << 6,
    FilterRoadSign   = 1u << 7,
    FilterSpeedBump  = 1u << 8,
    FilterBadRoad    = 1u << 9,
    FilterDangerTurn = 1u << 10,
    FilterDangerIntersection = 1u << 11,
    FilterOtherDanger = 1u << 12,
    FilterLegacyAll  = 0x3Fu,     // default: original six types only
    FilterAll        = 0x1FFFu
};
inline unsigned filterBitForKind(int kind) {
    if (kind == KindStationary) return FilterStationary;
    if (kind == KindDpsPost) return FilterDpsPost;
    if (kindIsRedLightGroup(kind)) return FilterRedLight;
    if (kind == KindSection) return FilterSection;
    if (kind == KindMobile) return FilterMobile;
    if (kindIsAverageSpeedGroup(kind)) return FilterAverage;
    if (kind == KindDangerCrosswalk) return FilterCrosswalk;
    if (kind == KindRoadSign) return FilterRoadSign;
    if (kind == KindSpeedBump) return FilterSpeedBump;
    if (kind == KindBadRoad) return FilterBadRoad;
    if (kind == KindDangerTurn) return FilterDangerTurn;
    if (kind == KindDangerIntersection) return FilterDangerIntersection;
    if (kind == KindOtherDanger) return FilterOtherDanger;
    return 0;
}
inline bool kindMatchesFilter(int kind, unsigned mask) {
    return (filterBitForKind(kind) & mask) != 0;
}

} }
