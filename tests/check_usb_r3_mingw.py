from pathlib import Path
import tempfile,subprocess
root=Path(__file__).resolve().parents[1]
src=(root/'rhmiapp/usb_log.hpp').read_text('utf8')
with tempfile.TemporaryDirectory() as work:
    p=Path(work)
    code=src.replace('"/mnt"','"media"').replace('/dev/shmem/SpeedCam.log','ram.log').replace('lstat(','stat(').replace('fsync(','_commit(')
    code=code.replace('#include "diagnostics.hpp"', '#include <io.h>\n#include <cstdio>\n#include <unistd.h>\n#include <sys/stat.h>\nnamespace scdiag { void log(const char*,...) {} }')
    code=code.replace('#pragma once','')
    code+="""
#include <cassert>
#include <fstream>
#include <string>
using namespace std;
string readAll(const char* path) {
    ifstream f(path,ios::binary);
    return string(istreambuf_iterator<char>(f),istreambuf_iterator<char>());
}
int main(){
    using scusb::flushLog;
    const char* log="media/umass1/SpeedCam.log";
    ofstream("ram.log")<<"first";
    assert(!flushLog());
    mkdir("media");mkdir("media/umass1");
    assert(flushLog() && flushLog() && readAll(log)=="first");
    ofstream("ram.log",ios::app)<<"second";
    assert(flushLog() && readAll(log)=="firstsecond");
    ofstream("ram.log")<<"reset";
    assert(flushLog() && readAll(log)=="firstsecondreset");
    rename("media/umass1","media/removed");
    assert(!flushLog());
    ofstream("ram.log",ios::app)<<"offline";
    rename("media/removed","media/umass1");
    assert(flushLog() && readAll(log).find("offline")!=string::npos);
    ofstream(log)<<string(4194304,'A');
    assert(flushLog() && readAll(log)=="resetoffline");
    assert(readAll("media/umass1/SpeedCam.old.log").size()==4194304);
}
"""
    (p/'test.cpp').write_text(code)
    subprocess.run(['g++','-std=c++11','test.cpp','-o','test.exe'],cwd=p,check=True)
    subprocess.run([str(p/'test.exe')],cwd=p,check=True)
    print('USB late attach, incremental write, RAM reset, reconnect, rotation OK')
