// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#define SC_DAEMON
#include "camera_database.hpp"
#include "../../rhmiapp/gps.hpp"
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
namespace nbt { namespace cameras {
namespace {
const char* skip(const char* p) {
    return p + strspn(p, " \t\r\n");
}
bool parseDateText(const char* text, unsigned long long& key, char* date, size_t dateSize) {
    unsigned day = 0, month = 0, year = 0, hour = 0, minute = 0;
    int consumed = 0;
    if (sscanf(text, "%u-%u-%u%n", &day, &month, &year, &consumed) != 3) return false;
    if (!day || day > 31 || !month || month > 12 || year < 1970 || year > 2200) return false;
    const char* rest = text + consumed;
    if (*rest == ' ') {
        int timeConsumed = 0;
        unsigned h = 0, m = 0;
        if (sscanf(rest, " %u:%u%n", &h, &m, &timeConsumed) == 2) {
            if (h > 23 || m > 59) return false;
            hour = h; minute = m;
        }
    }
    key = (unsigned long long)year * 100000000ULL + (unsigned long long)month * 1000000ULL +
          (unsigned long long)day * 10000ULL + (unsigned long long)hour * 100ULL + minute;
    if (date && dateSize) {
        size_t used = strspn(text, "0123456789: -");
        while (used && text[used - 1] == ' ') --used;
        if (used >= dateSize) used = dateSize - 1;
        memcpy(date, text, used);
        date[used] = 0;
    }
    return true;
}
bool headerDate(const char* path, char* date, size_t dateSize, unsigned long long& key) {
    key = 0;
    if (date && dateSize) date[0] = 0;
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode)) return false;
    FILE* f = fopen(path, "r");
    if (!f) return false;
    char line[256];
    bool found = false;
    for (int i = 0; i < 4 && fgets(line, sizeof(line), f); ++i) {
        const char* p = skip(line);
        if (!strncmp(p, "\xef\xbb\xbf", 3)) p = skip(p + 3);
        if (!*p || *p == '#' || !strncmp(p, "//", 2)) continue;
        if (strncmp(p, "IDX", 3)) break;
        const char* stamp = strstr(p, "OpenSpeedcam ");
        if (stamp) found = parseDateText(stamp + 13, key, date, dateSize);
        break;
    }
    fclose(f);
    return found;
}
unsigned long long fileDateKey(const char* path, char* date, size_t dateSize) {
    if (date && dateSize) strcpy(date, "-");
    if (!path || !*path) return 0;
    unsigned long long key = 0;
    if (headerDate(path, date, dateSize, key)) return key;
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    time_t t = st.st_mtime;
    struct tm* local = localtime(&t);
    if (!local) return 0;
    struct tm tmv = *local;
    key = (unsigned long long)(tmv.tm_year + 1900) * 100000000ULL +
          (unsigned long long)(tmv.tm_mon + 1) * 1000000ULL +
          (unsigned long long)tmv.tm_mday * 10000ULL +
          (unsigned long long)tmv.tm_hour * 100ULL + tmv.tm_min;
    if (date && dateSize)
        snprintf(date, dateSize, "%02d-%02d-%04d %02d:%02d",
                 tmv.tm_mday, tmv.tm_mon + 1, tmv.tm_year + 1900, tmv.tm_hour, tmv.tm_min);
    return key;
}
void reportProgress(DbProgressFn progress, void* context, unsigned stage,
                    unsigned percent = 0, unsigned copied = 0, unsigned total = 0) {
    if (!progress) return;
    DbProgress p;
    p.stage = stage; p.percent = percent; p.copied = copied; p.total = total;
    progress(context, p);
}
bool number(const char*& p, unsigned max, unsigned& result, bool last = false) {
    p = skip(p);
    if (*p < '0' || *p > '9') return false;
    char* end;
    errno = 0;
    unsigned long n = strtoul(p, &end, 10);
    if (errno || n > max) return false;
    result = (unsigned)n;
    p = skip(end);
    if (last) return !*p || *p == '#' || !strncmp(p, "//", 2);
    if (*p != ',') return false;
    ++p;
    return true;
}
bool coordinate(const char*& p, double limit, double& out) {
    char* end;
    errno = 0;
    out = strtod(p, &end);
    if (end == p || errno || !(out >= -limit && out <= limit)) return false;
    p = skip(end);
    if (*p != ',') return false;
    ++p;
    return true;
}
bool byId(const Camera& a, const Camera& b) { return a.id < b.id; }
bool sameId(const Camera& a, const Camera& b) { return a.id == b.id; }
bool byLatitude(const Camera& a, const Camera& b) { return a.lat < b.lat; }
}

bool parseCamera(const char* p, Camera& c) {
    unsigned type, limit, mode, angle = 0;
    if (!number(p, 0xffffffffu, c.id) || !coordinate(p, 180, c.lon) || !coordinate(p, 90, c.lat)
        || !number(p, 255, type) || !number(p, 250, limit) || !number(p, 2, mode)) return false;
    p = skip(p);
    if ((mode || (*p && *p != '#' && strncmp(p, "//", 2))) && !number(p, 359, angle, true)) return false;
    c.type = (unsigned char)kindFromOpenSpeedcam(type);
    c.limit = limit; c.dirType = mode; c.direction = angle;
    return true;
}

bool Database::failure(const char* path, int code) {
    if (code != error_)
        scdiag::log("DB file=%s error=%d (%s) retained=%u", path, code,
                    code == -1 ? "no valid cameras" : strerror(code), (unsigned)records_.size());
    error_ = code;
    return false;
}

void Database::clear() {
    modified_=0; size_=-1; error_=0; inode_=0; typeMask_=0;
    strcpy(date_,"-");
    path_.clear();
    records_.clear();
}

bool Database::reload(const char* path,bool strict,bool force) {
    struct stat st;
    if (stat(path, &st)) {
        const int e = errno;
        if (!strict && (e == ENOENT || e == ENOTDIR)) { records_.clear(); typeMask_ = 0; size_ = -1; strcpy(date_,"-"); path_.clear(); }
        return failure(path, e);
    }
    if (!S_ISREG(st.st_mode)) return failure(path, EINVAL);
    if(st.st_size>32*1024*1024) return failure(path,EFBIG);
    if (!force && !error_ && path_==path && inode_==st.st_ino && size_ == st.st_size && modified_ == st.st_mtime) return false;
    FILE* file = fopen(path, "r");
    if (!file) return failure(path, errno);
    std::vector<Camera> data;
    unsigned invalid = 0, skipped = 0;
    bool incomplete = false;
    char line[512], date[40] = "-";
    while (fgets(line, sizeof(line), file)) {
        const bool newline = strchr(line, '\n') != 0;
        if (!newline && !feof(file)) {
            int ch;
            do { ch = fgetc(file); } while (ch != EOF && ch != '\n');
            ++invalid; incomplete = true; continue;
        }
        const char* p = skip(line);
        if (!strncmp(p, "\xef\xbb\xbf", 3)) p = skip(p+3);
        if (!*p || *p == '#' || !strncmp(p, "//", 2)) continue;
        if (!strncmp(p, "IDX", 3)) {
            const char* stamp = strstr(p, "OpenSpeedcam ");
            if (stamp) {
                unsigned long long ignored = 0;
                parseDateText(stamp + 13, ignored, date, sizeof(date));
            }
            continue;
        }
        Camera c;
        if (!parseCamera(p, c)) {
            ++invalid;
            if (!newline) incomplete = true;
            continue;
        }
        if (!kindValid(c.type)) { ++skipped; continue; }
        if(data.size()>=500000) { fclose(file); return failure(path,EFBIG); }
        try {data.push_back(c);} catch(...) {fclose(file);return failure(path,ENOMEM);}
    }
    int error = ferror(file) ? (errno ? errno : EIO) : 0;
    fclose(file);
    if (error) return failure(path, error);
    struct stat end;
    if (stat(path, &end) || st.st_mtime != end.st_mtime || st.st_size != end.st_size || st.st_ino != end.st_ino)
        return failure(path, EAGAIN);
    // A truncated replacement is not a valid database. Individual bad or unsupported records are counted
    // and skipped (OpenSpeedcam 13-12-2026 has 129 invalid rows and 51 duplicates; type 106 maps to the
    // DPS post kind). The previous working database is kept only when there is no usable record at all
    // or the file is being replaced.
    if (incomplete || data.empty()) return failure(path, EINVAL);
    std::stable_sort(data.begin(), data.end(), byId);
    const unsigned before = data.size();
    data.erase(std::unique(data.begin(), data.end(), sameId), data.end());
    // Latitude index for bounded range queries. / Индекс по широте для поиска рядом с машиной.
    std::sort(data.begin(), data.end(), byLatitude);
    unsigned types[6] = {}, pairTypes[3] = {}, dirs[3] = {};
    unsigned hazards[7] = {};
    unsigned typeMask = 0;
    for (size_t i=0; i<data.size(); ++i) {
        const int kind = data[i].type;
        typeMask |= filterBitForKind(kind);
        if (kind < 6) ++types[kind];
        else if (kind >= KindPairStart && kind <= KindPairMid)
            ++pairTypes[kind - KindPairStart];
        else if (kind == KindDangerCrosswalk) ++hazards[0];
        else if (kind == KindRoadSign) ++hazards[1];
        else if (kind == KindSpeedBump) ++hazards[2];
        else if (kind == KindBadRoad) ++hazards[3];
        else if (kind == KindDangerTurn) ++hazards[4];
        else if (kind == KindDangerIntersection) ++hazards[5];
        else if (kind == KindOtherDanger) ++hazards[6];
        ++dirs[data[i].dirType];
    }
    inode_=st.st_ino;
    path_=path;
    strcpy(date_,date);
    records_.swap(data);
    typeMask_=typeMask;
    modified_ = st.st_mtime; size_ = st.st_size; error_ = 0;
    scdiag::log("DB file=%s date=%s loaded=%u invalid=%u skipped=%u duplicates=%u "
                "TYPE[1..5]=%u,%u,%u,%u,%u TYPE[41..43]=%u,%u,%u TYPE[100..106]=%u,%u,%u,%u,%u,%u,%u "
                "filter=0x%X DIRTYPE[0..2]=%u,%u,%u", path, date,
                (unsigned)records_.size(), invalid, skipped, before-(unsigned)records_.size(),
                types[1], types[2], types[3], types[4], types[5],
                pairTypes[0], pairTypes[1], pairTypes[2],
                hazards[0], hazards[1], hazards[2], hazards[3], hazards[4], hazards[5], hazards[6],
                typeMask_, dirs[0], dirs[1], dirs[2]);
    return true;
}

namespace {
const size_t kMaxDatabaseBytes = 32 * 1024 * 1024;
bool isSeparator(char c) { return c == '/' || c == '\\'; }
bool flushFile(FILE* f) {
    if (fflush(f) != 0) return false;
#ifdef _WIN32
    return true; // host tests only; POSIX/QNX daemon below flushes to storage
#else
    return fsync(fileno(f)) == 0;
#endif
}
std::string parentDir(const std::string& path) {
    size_t p = path.find_last_of("/\\");
    if (p == std::string::npos) return ".";
    if (p == 0) return path.substr(0, 1);
    return path.substr(0, p);
}
bool makeDirs(const std::string& dir) {
    if (dir.empty() || dir == "." || dir == "/") return true;
    std::string current;
    size_t start = 0;
    if (isSeparator(dir[0])) { current = dir.substr(0, 1); start = 1; }
    for (size_t i = start; i <= dir.size(); ++i) {
        if (i == dir.size() || isSeparator(dir[i])) {
            if (i > start) {
                current += dir.substr(start, i - start);
                if (mkdir(current.c_str(), 0755) && errno != EEXIST) return false;
            }
            if (i < dir.size()) current += dir[i];
            start = i + 1;
        }
    }
    struct stat st;
    return stat(dir.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
bool replaceFile(const std::string& from, const std::string& to) {
    if (rename(from.c_str(), to.c_str()) == 0) return true;
#ifdef _WIN32
    // MinGW's rename does not replace an existing destination; the QNX daemon
    // uses the atomic POSIX rename path above.
    if (errno == EEXIST || errno == EACCES) {
        if (remove(to.c_str()) == 0 && rename(from.c_str(), to.c_str()) == 0) return true;
    }
#endif
    return false;
}
bool copyFile(const std::string& from, const std::string& to,
              DbProgressFn progress = 0, void* context = 0) {
    FILE* in = fopen(from.c_str(), "rb");
    if (!in) return false;
    FILE* out = fopen(to.c_str(), "wb");
    if (!out) { fclose(in); return false; }
    struct stat st;
    unsigned total = 0;
    if (stat(from.c_str(), &st) == 0 && st.st_size > 0) total = (unsigned)st.st_size;
    unsigned copied = 0, lastPercent = 0xffffffffu;
    char buf[8192];
    bool ok = true;
    for (;;) {
        size_t got = fread(buf, 1, sizeof(buf), in);
        if (got) {
            if (fwrite(buf, 1, got, out) != got) { ok = false; break; }
            copied += (unsigned)got;
            if (progress && total) {
                unsigned percent = (unsigned)(((unsigned long long)copied * 100ULL) / total);
                if (percent > 100) percent = 100;
                if (percent != lastPercent) {
                    lastPercent = percent;
                    reportProgress(progress, context, gps::DB_STAGE_COPY, percent, copied, total);
                }
            }
        }
        if (got < sizeof(buf)) {
            if (ferror(in)) ok = false;
            break;
        }
    }
    if (ok && !flushFile(out)) ok = false;
    if (fclose(out) != 0) ok = false;
    fclose(in);
    if (!ok) remove(to.c_str());
    return ok;
}
bool regularFile(const std::string& path, struct stat& st) {
    if (stat(path.c_str(), &st) != 0) return false;
    return S_ISREG(st.st_mode);
}
} // namespace

DbPaths::DbPaths() {}

DbPaths defaultDbPaths() {
    DbPaths p;
    p.builtin = "/opt/speedcam/cameras.txt";
    p.user = "/var/opt/SpeedCam/cameras.txt";
    p.marker = "/var/opt/SpeedCam/cameras.deleted";
    p.usbRoot = "/mnt";
    return p;
}

unsigned long long databaseDateKey(const char* path, char* date, size_t dateSize) {
    return fileDateKey(path, date, dateSize);
}

int activeDatabasePath(const DbPaths& paths, std::string& path) {
    struct stat st;
    if (stat(paths.marker.c_str(), &st) == 0) return gps::DB_SOURCE_NONE;
    const bool hasUser = regularFile(paths.user, st);
    const bool hasBuiltin = regularFile(paths.builtin, st);
    if (!hasUser && !hasBuiltin) return gps::DB_SOURCE_NONE;
    if (!hasBuiltin) { path = paths.user; return gps::DB_SOURCE_USER; }
    if (!hasUser) { path = paths.builtin; return gps::DB_SOURCE_BUILTIN; }
    // Always use the newer export by OpenSpeedcam header date; equal dates keep
    // the user copy (matching the historical precedence).
    const unsigned long long builtinKey = fileDateKey(paths.builtin.c_str(), 0, 0);
    const unsigned long long userKey = fileDateKey(paths.user.c_str(), 0, 0);
    if (builtinKey > userKey) {
        path = paths.builtin;
        return gps::DB_SOURCE_BUILTIN;
    }
    path = paths.user;
    return gps::DB_SOURCE_USER;
}

std::string findUsbDatabase(const DbPaths& paths, unsigned* mtime) {
    if (mtime) *mtime = 0;
    DIR* dir = opendir(paths.usbRoot.c_str());
    if (!dir) return std::string();
    std::string best;
    unsigned bestMtime = 0;
    while (struct dirent* entry = readdir(dir)) {
        if (strncmp(entry->d_name, "umass", 5)) continue;
        const std::string mount = paths.usbRoot + "/" + entry->d_name;
        const std::string candidates[2] = { mount + "/cameras.txt", mount + "/SpeedCam/cameras.txt" };
        for (unsigned i = 0; i < 2; ++i) {
            struct stat st;
            if (!regularFile(candidates[i], st)) continue;
            if (st.st_size < 0 || (unsigned long long)st.st_size > kMaxDatabaseBytes) continue;
            const unsigned modified = (unsigned)st.st_mtime;
            if (best.empty() || modified > bestMtime) {
                best = candidates[i];
                bestMtime = modified;
            }
        }
    }
    closedir(dir);
    if (mtime) *mtime = bestMtime;
    return best;
}

bool probeUsbDatabase(const DbPaths& paths, UsbDatabaseInfo& info) {
    info = UsbDatabaseInfo();
    unsigned mtime = 0;
    std::string path = findUsbDatabase(paths, &mtime);
    if (path.empty()) return false;
    struct stat st;
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return false;
    info.found = true;
    info.path = path;
    info.size = (unsigned)st.st_size;
    info.mtime = st.st_mtime;
    info.dateKey = fileDateKey(path.c_str(), info.date, sizeof(info.date));
    return true;
}

unsigned importDatabase(const DbPaths& paths, unsigned action,
                        DbProgressFn progress, void* context) {
    reportProgress(progress, context, gps::DB_STAGE_SCAN);
    if (action == gps::DB_ACTION_ADD) {
        struct stat st;
        if (regularFile(paths.user, st)) {
            scdiag::log("DB import action=%u result=already", action);
            return gps::DB_RESULT_ALREADY;
        }
    }
    const std::string source = findUsbDatabase(paths);
    if (source.empty()) {
        const unsigned result = action == gps::DB_ACTION_UPDATE ?
                                gps::DB_RESULT_RELOADED : gps::DB_RESULT_NOT_FOUND;
        scdiag::log("DB import action=%u result=%u reason=not_found", action, result);
        return result;
    }
    if (!makeDirs(parentDir(paths.user))) {
        scdiag::log("DB import action=%u result=%u reason=mkdir path=%s error=%d",
                    action, gps::DB_RESULT_ERROR, paths.user.c_str(), errno);
        return gps::DB_RESULT_ERROR;
    }
    struct stat sourceStat;
    unsigned total = 0;
    if (stat(source.c_str(), &sourceStat) == 0 && sourceStat.st_size > 0)
        total = (unsigned)sourceStat.st_size;
    const std::string temp = paths.user + ".new";
    reportProgress(progress, context, gps::DB_STAGE_COPY, 0, 0, total);
    if (!copyFile(source, temp, progress, context)) {
        scdiag::log("DB import action=%u result=%u reason=copy source=%s error=%d",
                    action, gps::DB_RESULT_ERROR, source.c_str(), errno);
        remove(temp.c_str());
        return gps::DB_RESULT_ERROR;
    }
    reportProgress(progress, context, gps::DB_STAGE_COPY, 100, total, total);
    reportProgress(progress, context, gps::DB_STAGE_VALIDATE);
    Database check;
    if (!check.reload(temp.c_str(), true, true) || check.records().empty()) {
        scdiag::log("DB import action=%u result=%u reason=invalid source=%s",
                    action, gps::DB_RESULT_INVALID, source.c_str());
        remove(temp.c_str());
        return gps::DB_RESULT_INVALID;
    }
    reportProgress(progress, context, gps::DB_STAGE_APPLY);
    if (!replaceFile(temp, paths.user)) {
        scdiag::log("DB import action=%u result=%u reason=rename path=%s error=%d",
                    action, gps::DB_RESULT_ERROR, paths.user.c_str(), errno);
        remove(temp.c_str());
        return gps::DB_RESULT_ERROR;
    }
    if (remove(paths.marker.c_str()) != 0 && errno != ENOENT) {
        scdiag::log("DB import action=%u result=%u reason=marker error=%d",
                    action, gps::DB_RESULT_ERROR, errno);
        return gps::DB_RESULT_ERROR;
    }
    scdiag::log("DB import action=%u source=%s size=%u loaded=%u date=%s result=ok",
                action, source.c_str(), total, (unsigned)check.records().size(), check.date());
    return gps::DB_RESULT_OK;
}

unsigned deleteDatabase(const DbPaths& paths) {
    if (!makeDirs(parentDir(paths.marker))) {
        scdiag::log("DB delete result=%u reason=mkdir error=%d", gps::DB_RESULT_ERROR, errno);
        return gps::DB_RESULT_ERROR;
    }
    const std::string temp = paths.marker + ".new";
    FILE* f = fopen(temp.c_str(), "wb");
    if (!f) {
        scdiag::log("DB delete result=%u reason=marker_open error=%d", gps::DB_RESULT_ERROR, errno);
        return gps::DB_RESULT_ERROR;
    }
    bool ok = fputs("deleted\n", f) >= 0 && flushFile(f);
    if (fclose(f) != 0) ok = false;
    if (!ok || !replaceFile(temp, paths.marker)) {
        scdiag::log("DB delete result=%u reason=marker error=%d", gps::DB_RESULT_ERROR, errno);
        remove(temp.c_str());
        return gps::DB_RESULT_ERROR;
    }
    if (remove(paths.user.c_str()) != 0 && errno != ENOENT) {
        scdiag::log("DB delete result=%u reason=remove_user error=%d", gps::DB_RESULT_ERROR, errno);
        remove(paths.marker.c_str());
        return gps::DB_RESULT_ERROR;
    }
    remove((paths.user + ".new").c_str());
    scdiag::log("DB delete path=%s result=ok", paths.user.c_str());
    return gps::DB_RESULT_OK;
}

unsigned useBuiltinDatabase(const DbPaths& paths) {
    struct stat st;
    if (!regularFile(paths.builtin, st)) {
        scdiag::log("DB builtin result=%u reason=missing path=%s",
                    gps::DB_RESULT_NOT_FOUND, paths.builtin.c_str());
        return gps::DB_RESULT_NOT_FOUND;
    }
    if (remove(paths.user.c_str()) != 0 && errno != ENOENT) {
        scdiag::log("DB builtin result=%u reason=remove_user error=%d", gps::DB_RESULT_ERROR, errno);
        return gps::DB_RESULT_ERROR;
    }
    remove((paths.user + ".new").c_str());
    if (remove(paths.marker.c_str()) != 0 && errno != ENOENT) {
        scdiag::log("DB builtin result=%u reason=remove_marker error=%d", gps::DB_RESULT_ERROR, errno);
        return gps::DB_RESULT_ERROR;
    }
    scdiag::log("DB builtin path=%s result=ok", paths.builtin.c_str());
    return gps::DB_RESULT_OK;
}

DbWorker::DbWorker() : started_(false), quit_(false), busy_(false), haveResult_(false),
    pendingAction_(0), pendingStamp_(0), resultAction_(0), resultStamp_(0), resultCode_(0), progress_() {
    pthread_mutex_init(&lock_, NULL);
    pthread_cond_init(&wake_, NULL);
}
DbWorker::~DbWorker() { stop(); }
void DbWorker::configure(const DbPaths& paths) {
    pthread_mutex_lock(&lock_);
    paths_ = paths;
    pthread_mutex_unlock(&lock_);
}
void* DbWorker::thunk(void* arg) {
    static_cast<DbWorker*>(arg)->run();
    return NULL;
}
void DbWorker::progressThunk(void* arg, const DbProgress& progress) {
    DbWorker* self = static_cast<DbWorker*>(arg);
    pthread_mutex_lock(&self->lock_);
    self->progress_ = progress;
    pthread_mutex_unlock(&self->lock_);
}
bool DbWorker::start() {
    if (started_) return true;
    quit_ = false;
    started_ = pthread_create(&thread_, NULL, thunk, this) == 0;
    return started_;
}
void DbWorker::stop() {
    if (!started_) return;
    pthread_mutex_lock(&lock_);
    quit_ = true;
    pthread_cond_signal(&wake_);
    pthread_mutex_unlock(&lock_);
    pthread_join(thread_, NULL);
    started_ = false;
}
void DbWorker::run() {
    for (;;) {
        pthread_mutex_lock(&lock_);
        while (!quit_ && !pendingAction_) pthread_cond_wait(&wake_, &lock_);
        if (quit_) { pthread_mutex_unlock(&lock_); break; }
        const unsigned action = pendingAction_, stamp = pendingStamp_;
        pendingAction_ = 0;
        const DbPaths paths = paths_;
        progress_ = DbProgress();
        progress_.stage = action == gps::DB_ACTION_DELETE ? gps::DB_STAGE_DELETE :
                          action == gps::DB_ACTION_BUILTIN ? gps::DB_STAGE_APPLY : gps::DB_STAGE_SCAN;
        pthread_mutex_unlock(&lock_);
        unsigned result = gps::DB_RESULT_ERROR;
        if (action == gps::DB_ACTION_ADD || action == gps::DB_ACTION_UPDATE)
            result = importDatabase(paths, action, &progressThunk, this);
        else if (action == gps::DB_ACTION_DELETE)
            result = deleteDatabase(paths);
        else if (action == gps::DB_ACTION_BUILTIN)
            result = useBuiltinDatabase(paths);
        pthread_mutex_lock(&lock_);
        resultAction_ = action;
        resultStamp_ = stamp;
        resultCode_ = result;
        haveResult_ = true;
        busy_ = false;
        pthread_mutex_unlock(&lock_);
    }
}
bool DbWorker::submit(unsigned action, unsigned stamp) {
    pthread_mutex_lock(&lock_);
    if (!started_ || busy_ || pendingAction_) {
        pthread_mutex_unlock(&lock_);
        return false;
    }
    busy_ = true;
    pendingAction_ = action;
    pendingStamp_ = stamp;
    pthread_cond_signal(&wake_);
    pthread_mutex_unlock(&lock_);
    return true;
}
bool DbWorker::busy() const {
    pthread_mutex_lock(&lock_);
    const bool value = busy_ || pendingAction_ != 0;
    pthread_mutex_unlock(&lock_);
    return value;
}
void DbWorker::snapshot(DbProgress& progress) const {
    pthread_mutex_lock(&lock_);
    progress = progress_;
    pthread_mutex_unlock(&lock_);
}
bool DbWorker::takeResult(unsigned& action, unsigned& stamp, unsigned& result) {
    pthread_mutex_lock(&lock_);
    if (!haveResult_) {
        pthread_mutex_unlock(&lock_);
        return false;
    }
    action = resultAction_;
    stamp = resultStamp_;
    result = resultCode_;
    haveResult_ = false;
    progress_ = DbProgress();
    pthread_mutex_unlock(&lock_);
    return true;
}
} }
