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
struct Sample {int kmh;} s;
bool warning(){return """+condition+""";}
int main(){
    prefs::load();
    assert(prefs::get(2)==2);
    for(int lim=0;lim<=250;++lim){
        a.limit=lim;
        for(int p: {20,1,10}) {
            prefs::load();
            assert(prefs::thresholds[prefs::get(2)]==p);
            for(int d: {0,1,0,-1}){
                s.kmh=lim+p+d;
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
    }
}
"""
    pathlib.Path(tmp,'diagnostics.hpp').write_text('namespace scdiag { void log(const char*,...){} }')
    pathlib.Path(tmp,'test.cpp').write_text('#include <initializer_list>\n'+code)
    subprocess.run(['g++','-std=c++11','test.cpp','-o','test.exe'],cwd=tmp,check=True)
    subprocess.run([str(pathlib.Path(tmp,'test.exe'))],cwd=tmp,check=True)
    print('Threshold tests OK')
