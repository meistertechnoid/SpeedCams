// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once
#include "camera_types.hpp"
#include "../../rhmiapp/gps.hpp"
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
    unsigned typeMask_;
    bool failure(const char* path, int code);
public:
    Database() : modified_(0), size_(-1), error_(0), inode_(0), typeMask_(0) {date_[0]=0;}
    const char* date() const { return date_; }
    int error() const {return error_;}
    const char* path() const {return path_.c_str();}
    bool reload(const char* path,bool strict=false,bool force=false);
    void clear();
    const std::vector<Camera>& records() const { return records_; }
    unsigned typeMask() const { return typeMask_; }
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
// Date key (YYYYMMDDHHMM) from the OpenSpeedcam header, or file mtime when the
// header has no date. activeDatabasePath chooses the newer database by date;
// equal dates keep the user copy. The deletion marker still disables both.
unsigned long long databaseDateKey(const char* path, char* date = 0, size_t dateSize = 0);
int activeDatabasePath(const DbPaths& paths, std::string& path);
std::string findUsbDatabase(const DbPaths& paths, unsigned* mtime = 0);
struct UsbDatabaseInfo {
    bool found;
    std::string path;
    unsigned size;
    time_t mtime;
    unsigned long long dateKey;
    char date[40];
    UsbDatabaseInfo() : found(false), size(0), mtime(0), dateKey(0) { date[0] = 0; }
};
bool probeUsbDatabase(const DbPaths& paths, UsbDatabaseInfo& info);
struct DbProgress {
    unsigned stage, percent, copied, total;
    DbProgress() : stage(gps::DB_STAGE_IDLE), percent(0), copied(0), total(0) {}
};
typedef void (*DbProgressFn)(void* context, const DbProgress& progress);
unsigned importDatabase(const DbPaths& paths, unsigned action,
                        DbProgressFn progress = 0, void* context = 0);
unsigned deleteDatabase(const DbPaths& paths);
unsigned useBuiltinDatabase(const DbPaths& paths);

// Regression-friendly state tracker: a rejected busy request must never
// overwrite the active operation, and only its own completion is accepted.
struct DbOperationState {
    unsigned action, stamp, result, stage, progress;
    DbOperationState() : action(gps::DB_ACTION_NONE), stamp(0),
        result(gps::DB_RESULT_NONE), stage(gps::DB_STAGE_IDLE), progress(0) {}
    bool running() const { return result == gps::DB_RESULT_RUNNING; }
    bool start(unsigned a, unsigned s) {
        if (running()) return false;
        action = a; stamp = s; result = gps::DB_RESULT_RUNNING;
        stage = a == gps::DB_ACTION_DELETE ? gps::DB_STAGE_DELETE :
                a == gps::DB_ACTION_BUILTIN ? gps::DB_STAGE_APPLY : gps::DB_STAGE_SCAN;
        progress = 0;
        return true;
    }
    bool finish(unsigned a, unsigned s, unsigned r) {
        if (!running() || stamp != s) return false;
        action = a; result = r; stage = gps::DB_STAGE_IDLE; progress = 0;
        return true;
    }
};

// Single-flight background worker for USB scanning/copying/validation.
class DbWorker {
    mutable pthread_mutex_t lock_;
    pthread_cond_t wake_;
    pthread_t thread_;
    bool started_, quit_, busy_, haveResult_;
    unsigned pendingAction_, pendingStamp_;
    unsigned resultAction_, resultStamp_, resultCode_;
    DbProgress progress_;
    DbPaths paths_;
    static void* thunk(void*);
    static void progressThunk(void*, const DbProgress&);
    void run();
public:
    DbWorker();
    ~DbWorker();
    void configure(const DbPaths& paths);
    bool start();
    void stop();
    bool submit(unsigned action, unsigned stamp);
    bool busy() const;
    void snapshot(DbProgress& progress) const;
    bool takeResult(unsigned& action, unsigned& stamp, unsigned& result);
};
} }
