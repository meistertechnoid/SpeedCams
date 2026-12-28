"""Exercise the actual QNX preference reader and limit expression on the host."""
import tempfile, subprocess, pathlib, os
root=pathlib.Path(__file__).resolve().parents[1]
src=(root/'daemon/main.cpp').read_text('utf8')
condition=src.split('bool over=',1)[1].split(';',1)[0]
prefs=(root/'rhmiapp/preferences.hpp').read_text('utf8').replace('/var/opt/SpeedCam/options','options').replace('/dev/shmem/SpeedCam.options','ram').replace('mkdir("/var/opt/SpeedCam",0755);','')
with tempfile.TemporaryDirectory() as tmp:
    code=prefs.replace('#pragma once','')+"""
#include <cassert>
struct Camera {int limit; bool active(){return true;}} a;
struct Sample {int kmh; bool valid;} s; int gpsKmh;
bool warning(){return """+condition+""";}
int main(){
    prefs::load();
    assert(prefs::get(2)==2);
    assert(prefs::get(3)==0 && prefs::filterMask()==0x3Fu);
    assert((prefs::filterMask()&0x1FC0u)==0u); // seven new types are off by default
    prefs::toggleFilter(6); assert(prefs::filterMask()==0x7Fu);
    prefs::toggleFilter(6); assert(prefs::filterMask()==0x3Fu);
    prefs::toggleFilter(12); assert(prefs::filterMask()==0x103Fu);
    prefs::toggleFilter(12); assert(prefs::filterMask()==0x3Fu);
    prefs::toggleFilter(0); assert(prefs::filterMask()==0x3Eu && prefs::get(3)==0);
    prefs::setFilterMask(0x01u); assert(prefs::filterMask()==0x01u && prefs::get(3)==1);
    prefs::setFilterMask(0x28u); assert(prefs::filterMask()==0x28u && prefs::get(3)==2);
    prefs::setFilterMask(0x00u); assert(prefs::filterMask()==0u && prefs::get(3)==3);
    prefs::setFilterMask(0x3Fu); assert(prefs::filterMask()==0x3Fu && prefs::get(3)==0);
    prefs::set(1,2); assert(prefs::get(1)==2);
    prefs::set(1,0); assert(prefs::get(1)==0);
    for(int lim=0;lim<=250;++lim){
        a.limit=lim;
        for(int p: {20,1,10}) {
            prefs::load();
            assert(prefs::thresholds[prefs::get(2)]==p);
            for(int d: {0,1,0,-1}){
                s.kmh=lim+p+10;
                gpsKmh=lim+p+d;
                s.valid=false; assert(!warning());
                s.valid=true;
                assert(warning()==(lim>0 && d>0));
            }
            prefs::cycle(2);
        }
    }
    remove("ram"); // isolate legacy file from Windows rename fallback
    for(int old=0;old<4;++old){
        FILE *f=fopen("options","w");fprintf(f,"SC1 %d",old*16+5);fclose(f);
        prefs::load();
        assert(prefs::get(2)==(old==2?1:2));
        assert(prefs::get(0)==1 && prefs::get(1)==1);
        assert(prefs::filterMask()==0x3Fu);
    }
    // Old SC2 files have no F line: map the legacy filter value to six bits.
    const unsigned legacy[4]={0,1,2,3};
    const unsigned masks[4]={0x3Fu,0x01u,0x28u,0x00u};
    for(int k=0;k<4;++k){
        FILE *f=fopen("options","w");
        fprintf(f,"SC2 %u",32u+legacy[k]*64u); fclose(f);
        prefs::load();
        assert(prefs::filterMask()==masks[k]);
        assert(prefs::get(2)==2);
    }
    // New files carry the six-bit mask and legacy fallback value.
    remove("ram");
    prefs::set(1,2);
    prefs::setFilterMask(0x14u); // DPS + red light + mobile
    prefs::load();
    assert(prefs::get(1)==2 && prefs::filterMask()==0x14u);
    prefs::set(1,0);
    prefs::setFilterMask(0x1FFFu);
    prefs::load();
    assert(prefs::filterMask()==0x1FFFu);
    prefs::setFilterMask(0x1234u);
    prefs::load();
    assert(prefs::filterMask()==0x1234u);
    // Old SC2 files with an explicit F line remain six-bit compatible.
    remove("ram");
    FILE *f=fopen("options","w"); fprintf(f,"SC2 32%cF 63%c",10,10); fclose(f);
    prefs::load();
    assert(prefs::filterMask()==0x3Fu);
    prefs::setFilterMask(0x3Fu);
}
"""
    pathlib.Path(tmp,'diagnostics.hpp').write_text('namespace scdiag { void log(const char*,...){} }')
    pathlib.Path(tmp,'test.cpp').write_text('#include <initializer_list>\n'+code)
    subprocess.run(['g++','-std=c++11','test.cpp','-o','test.exe'],cwd=tmp,check=True)
    subprocess.run([str(pathlib.Path(tmp,'test.exe'))],cwd=tmp,check=True)
    print('Threshold tests OK')
