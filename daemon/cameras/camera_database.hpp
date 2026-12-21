// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once
#include "camera_types.hpp"
#include <pthread.h>
#include <string>
#include <vector>
#include <sys/stat.h>
namespace nbt { namespace cameras {
bool parseCamera(const char* line, Camera& camera);
class Database {
    time_t modified_;
    off_t size_;
    int error_;
    ino_t inode_;
    char date_[40];
    std::string path_;
    std::vector<Camera> records_;
    bool failure(const char* path, int code);
public:
    Database() : modified_(0), size_(-1), error_(0), inode_(0) {date_[0]=0;}
    const char* date() const { return date_; }
    int error() const {return error_;}
    const char* path() const {return path_.c_str();}
    bool reload(const char* path,bool strict=false,bool force=false);
    void clear();
    const std::vector<Camera>& records() const { return records_; }
};

// Database selection and file management. The packaged built-in database in
// /opt/speedcam stays read-only; imports and deletion operate only on
// SpeedCam's own writable settings directory (/var/opt/SpeedCam).
struct DbPaths {
    std::string builtin;
    std::string user;
    std::string marker;
    std::string usbRoot;
    DbPaths();
};
DbPaths defaultDbPaths();
int activeDatabasePath(const DbPaths& paths, std::string& path);
std::string findUsbDatabase(const DbPaths& paths, unsigned* mtime = 0);
unsigned importDatabase(const DbPaths& paths, unsigned action);
unsigned deleteDatabase(const DbPaths& paths);

// Single-flight background worker for USB scanning/copying/validation.
class DbWorker {
    mutable pthread_mutex_t lock_;
    pthread_cond_t wake_;
    pthread_t thread_;
    bool started_, quit_, busy_, haveResult_;
    unsigned pendingAction_, pendingStamp_;
    unsigned resultAction_, resultStamp_, resultCode_;
    DbPaths paths_;
    static void* thunk(void*);
    void run();
public:
    DbWorker();
    ~DbWorker();
    void configure(const DbPaths& paths);
    bool start();
    void stop();
    bool submit(unsigned action, unsigned stamp);
    bool busy() const;
    bool takeResult(unsigned& action, unsigned& stamp, unsigned& result);
};
} }
