#pragma once
#include "diagnostics.hpp"
namespace gps {
const char path[]="/dev/shmem/SpeedCam.gps";
struct Sample {
    unsigned version, heartbeat, stamp;
    int lat, lon, kmh, course, valid;
    unsigned count,id;
    int dbError,type,limit,metres,warning,disabled;
    char date[40];
    unsigned packets,accepted,linkUp;
    unsigned statusPackets,headingPackets,badData,statusStamp,headingStamp;
    int mode,haveStatus,haveHeading,sats,receiver,compass,fixCode,hdop,rawHdop;
    unsigned test,blocked,check;
};
inline unsigned checksum(const Sample &s) {
    const unsigned char *p=reinterpret_cast<const unsigned char*>(&s);
    unsigned h=2166136261u;
    for(unsigned i=0;i<sizeof(s)-sizeof(s.check);++i) h=(h^p[i])*16777619u;
    return h;
}
const unsigned version=0x53430600;
}
