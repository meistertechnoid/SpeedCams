#pragma once
#include "diagnostics.hpp"
#include "../daemon/cluster_layout.hpp"
#include <string.h>
namespace display {
// Mode: 0 free buffers (default/unchecked), 2 priority (checked). Value 1 is
// the legacy adaptive mode and is normalized to ModeFree when loaded.
// Type and distance are independent toggles; DistanceOff is appended so all
// existing setting indices stay compatible.
enum { Mode, SignOff, TypeOff, CameraOff, ScaleOff, OnlyOver, Overlay, Everywhere,
       SpeedOff, BarOff, Bottom, Size, Opacity, Limit, Speed, Distance, Type, DistanceOff,
       TypeScroll, ClusterType, ProjectionProfile, Count };
enum { ClusterAuto=0, Cluster6WB=1, Cluster6WA=2, ClusterOff=3 };
enum { ProjectionAuto=0, ProjectionF20F30=1, ProjectionF10F15=2, ProjectionOff=3 };
// Limit/Speed/Distance/Type are retained only so existing SCD3 files keep their
// field layout; the in-app test pages and their controls were removed.
static const unsigned sizes[Count]={3,2,2,2,2,2,2,2,2,2,2,3,3,4,4,4,5,2,2,4,4};
static const unsigned oldSizes[17]={2,2,2,2,2,2,2,2,2,2,2,3,3,4,4,4,5};
static const char file[]="/var/opt/SpeedCam/display";
struct Settings {
    unsigned v[Count];
    Settings() { defaults(); }
    void defaults() {
        for(int i=0;i<Count;i++) v[i]=0;
        v[Mode]=ModeFree;    // default: occupy free buffers only
        v[Overlay]=1;       // warnings are expected on the central display after installation
        v[Everywhere]=1;    // show approach warnings outside the SpeedCam screen too
        v[TypeScroll]=1;    // scroll long camera type names on 6WB by default
        v[ClusterType]=ClusterAuto;
        v[ProjectionProfile]=ProjectionOff;
    }
    static void convertOld(const unsigned* old,Settings& tmp,bool legacy) {
        tmp.defaults();
        for(int i=0;i<17;++i) tmp.v[i]=old[i];
        tmp.v[Mode]=old[0]?ModePriority:ModeFree;
        // The old split toggle turned off both type and distance.
        tmp.v[TypeOff]=old[2]?1u:0u;
        tmp.v[DistanceOff]=old[2]?1u:0u;
        if(legacy) {
            tmp.v[Mode]=ModeFree;
            tmp.v[Overlay]=1;
            tmp.v[Everywhere]=1;
        }
        for(int i=0;i<Count;++i) if(tmp.v[i]>=sizes[i]) tmp.defaults();
    }
    bool loadFile(const char* path) {
        FILE *f=fopen(path,"r");
        if(!f) return false;
        char tag[8]={0};
        bool legacy=false,old=false;
        if(fscanf(f,"%7s",tag)!=1) legacy=true;
        else if(!strcmp(tag,"SCD3")) legacy=false;
        else if(!strcmp(tag,"SCD2")) old=true;
        else { legacy=true; fseek(f,0,SEEK_SET); }
        Settings tmp;
        bool ok=true;
        if(old || legacy) {
            unsigned oldv[17]={0};
            for(int i=0;i<17;i++) if(fscanf(f,"%u",&oldv[i])!=1 || oldv[i]>=oldSizes[i]) ok=false;
            if(ok) convertOld(oldv,tmp,legacy);
        } else {
            // SCD3 started with 18 fields; TypeScroll, ClusterType and
            // ProjectionProfile were appended so old files keep their settings
            // and get defaults for missing trailing fields.
            const int oldCount = DistanceOff + 1;
            for(int i=0;i<oldCount;i++) if(fscanf(f,"%u",&tmp.v[i])!=1 || tmp.v[i]>=sizes[i]) ok=false;
            if(ok) {
                for(int i=oldCount;i<Count;i++) {
                    unsigned extra = 0;
                    const int got = fscanf(f,"%u",&extra);
                    if(got == 1) {
                        if(extra >= sizes[i]) { ok=false; break; }
                        tmp.v[i] = extra;
                    } else if(got == EOF) break;
                    else { ok=false; break; }
                }
                if(ok) {
                    // No trailing tokens are allowed after the last supported field.
                    char tail[8] = {0};
                    if(fscanf(f,"%7s",tail) == 1) ok=false;
                }
            }
        }
        fclose(f);
        if(!ok) return false;
        if(tmp.v[Mode]==ModeAdaptive) tmp.v[Mode]=ModeFree;
        *this=tmp;
        return true;
    }
    void load() { loadFile(file); }
    bool saveFile(const char* path) const {
        FILE *f=fopen(path,"w");
        if(!f) return false;
        fprintf(f,"SCD3 ");
        for(int j=0;j<Count;j++) fprintf(f,"%u ",v[j]);
        bool ok=!ferror(f);
        if(fclose(f) || !ok) return false;
        return true;
    }
    // Persist through an explicit temporary file and atomic rename. The
    // directory/path arguments keep the same code testable on the host without
    // touching /var/opt/SpeedCam.
    bool setIn(unsigned i,unsigned value,const char* dir,const char* target,const char* temp) {
        if(i>=Count || value>=sizes[i]) return false;
        Settings tmp=*this;
        if(tmp.v[i]==value) return true;
        tmp.v[i]=value;
        if(dir && *dir) mkdir(dir,0755);
        bool saved=false;
        if(tmp.saveFile(temp)) {
            if(rename(temp,target)==0) saved=true;
            else remove(temp);
        }
        if(saved) *this=tmp;
        return saved;
    }
    bool set(unsigned i,unsigned value) {
        return setIn(i,value,"/var/opt/SpeedCam",file,"/var/opt/SpeedCam/display.new");
    }
    bool cycle(unsigned i) {
        if(i>=Count) return false;
        return set(i,(v[i]+1)%sizes[i]);
    }
};
}
