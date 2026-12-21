#pragma once
#include <stdio.h>
#include <string.h>
// Small file-based command channel from the RHMI plugin to the daemon.
// Lives in RAM; the daemon removes the file after consuming it.
namespace dbcmd {
static const char path[]="/dev/shmem/SpeedCam.db";
static const unsigned magic=0x53434442u;
struct Request {
    unsigned stamp,action,check;
};
inline unsigned checksum(unsigned stamp,unsigned action) {
    return stamp^action^magic;
}
inline bool writeRequest(const char* file,unsigned stamp,unsigned action) {
    if(!file || action<1 || action>3) return false;
    Request r={stamp,action,checksum(stamp,action)};
    FILE* f=fopen(file,"wb");
    if(!f) return false;
    const bool ok=fwrite(&r,sizeof(r),1,f)==1;
    if(fclose(f) || !ok) return false;
    return true;
}
inline bool readRequest(const char* file,Request& r) {
    FILE* f=fopen(file,"rb");
    if(!f) return false;
    const bool ok=fread(&r,sizeof(r),1,f)==1;
    if(fclose(f) || !ok) return false;
    return r.action>=1 && r.action<=3 && r.check==checksum(r.stamp,r.action);
}
inline bool removeRequest(const char* file) {
    return !file || remove(file)==0;
}
}
