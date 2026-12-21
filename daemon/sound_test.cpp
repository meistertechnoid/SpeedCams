#define SC_DAEMON
#include "sound_test.hpp"
#include "sound_wav.hpp"
#include "sound_events.hpp"
#include "../rhmiapp/diagnostics.hpp"
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <vector>

extern char **environ;

namespace soundtest {

namespace {

const char* kA2iPaths[] = {
    "/opt/mm/lib/liba2i_client.so",
    "liba2i_client.so"
};
const char* kAudioconnPaths[] = {
    "/opt/mm/bin/audioconn",
    "/fs/sda0/opt/mm/bin/audioconn"
};
const char* kEndpoint = "/input_mono_0";
const char* kWavPath = "/opt/speedcam/bell.wav";
const uint32_t kCookieLegacy = 0x05555555u;
const uint32_t kCookieFactory = 0x0ABABABAu;
const uint32_t kA2iNoBuffer = 0x14u;

#pragma pack(push, 4)
struct A2iConfig {
    uint32_t magic;
    uint32_t direction;
    uint32_t field_08;
    uint32_t mode;
    uint32_t buffer_size;
    uint32_t channels;
    uint32_t bytes_per_sample;
    uint32_t sample_rate;
    uint32_t field_20;
    const char* endpoint_name;
    uint32_t channel_type;
    uint32_t field_2c;
    uint32_t sample_bits;
    uint32_t field_34;
    uint32_t timeout_ms;
    uint32_t reserved[4];
};
#pragma pack(pop)

typedef int (*A2iOpenFn)(void**, const A2iConfig*);
typedef int (*A2iStartFn)(void*);
typedef int (*A2iCloseFn)(void**);
typedef int (*A2iNotifyFn)(void*);
typedef int (*A2iGetBufferFn)(void*, void**, size_t*);
typedef int (*A2iOutWriteFn)(void*, const void*, size_t, uint32_t);
typedef const char* (*A2iErrFn)(int);

struct A2iApi {
    void* lib;
    A2iOpenFn open;
    A2iStartFn start;
    A2iCloseFn close;
    A2iNotifyFn notify;
    A2iGetBufferFn getBuffer;
    A2iOutWriteFn outWrite;
    A2iErrFn error;
};

unsigned nowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return unsigned(ts.tv_sec) * 1000u + unsigned(ts.tv_nsec / 1000000);
}

bool isExecutable(const char* path) {
    return path && *path && access(path, X_OK) == 0;
}

bool loadWavFile(std::vector<uint8_t>& data, WavPcm& wav) {
    data.clear();
    FILE* f = fopen(kWavPath, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return false;
    }
    const long len = ftell(f);
    if (len <= 0 || len > 1024 * 1024) {
        fclose(f);
        return false;
    }
    rewind(f);
    data.resize((size_t)len);
    const size_t got = fread(&data[0], 1, data.size(), f);
    const bool readOk = got == data.size() && fclose(f) == 0;
    if (!readOk) return false;
    return parseWav(&data[0], data.size(), wav);
}

const char* findAudioconn() {
    const char* overridePath = getenv("SPEEDCAM_AUDIOCONN");
    if (isExecutable(overridePath)) return overridePath;
    for (unsigned i = 0; i < sizeof(kAudioconnPaths) / sizeof(kAudioconnPaths[0]); ++i)
        if (isExecutable(kAudioconnPaths[i])) return kAudioconnPaths[i];
    return NULL;
}

void sanitizeDetail(const char* path, char* out, size_t n) {
    if (!out || !n) return;
    out[0] = 0;
    FILE* f = fopen(path, "r");
    if (!f) return;
    char buf[512];
    size_t got = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    size_t used = 0;
    bool space = false;
    for (size_t i = 0; i < got && used + 1 < n; ++i) {
        unsigned char c = (unsigned char)buf[i];
        if (c == '\n' || c == '\r' || c == '\t' || c < 32) c = ' ';
        if (c == ' ') {
            if (space || used == 0) continue;
            space = true;
        } else {
            space = false;
        }
        out[used++] = (char)c;
    }
    while (used > 0 && out[used - 1] == ' ') --used;
    out[used] = 0;
}

// Runs `audioconn -b|-r 0x1a 0x1` without a shell or LD_PRELOAD. Returns the
// child's exit status, -1 for spawn/wait failure, -2 for timeout.
int runFocus(const char* path, char op, int timeoutMs, bool stopOnSignal, volatile bool* stopFlag,
             char* detail, size_t detailSize) {
    if (detail && detailSize) detail[0] = 0;
    char flag[4] = {'-', op, 0, 0};
    char* argv[6];
    argv[0] = const_cast<char*>(path);
    argv[1] = flag;
    argv[2] = const_cast<char*>("0x1a");
    argv[3] = const_cast<char*>("0x1");
    argv[4] = NULL;
    std::vector<char*> env;
    for (char** e = environ; e && *e; ++e)
        if (strncmp(*e, "LD_PRELOAD=", 11)) env.push_back(*e);
    env.push_back(NULL);
    const char* outPath = "/dev/shmem/SpeedCam.sound.out";
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions)) return -1;
    int fd = open(outPath, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        posix_spawn_file_actions_destroy(&actions);
        return -1;
    }
    posix_spawn_file_actions_adddup2(&actions, fd, 1);
    posix_spawn_file_actions_adddup2(&actions, fd, 2);
    pid_t pid = -1;
    int rc = posix_spawn(&pid, path, &actions, NULL, argv, &env[0]);
    posix_spawn_file_actions_destroy(&actions);
    close(fd);
    if (rc) {
        remove(outPath);
        return -1;
    }
    const unsigned begin = nowMs();
    int status = 0;
    bool done = false;
    bool timedOut = false;
    while (!done) {
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) {
            done = true;
            break;
        }
        if (w < 0 && errno != EINTR) break;
        if (stopOnSignal && stopFlag && *stopFlag) {
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            remove(outPath);
            return -3;
        }
        if (nowMs() - begin >= (unsigned)timeoutMs) {
            timedOut = true;
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            break;
        }
        usleep(10000);
    }
    sanitizeDetail(outPath, detail, detailSize);
    remove(outPath);
    if (timedOut) return -2;
    if (!done) return -1;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return -3;
}

bool loadA2i(A2iApi& api) {
    memset(&api, 0, sizeof(api));
    for (unsigned i = 0; i < sizeof(kA2iPaths) / sizeof(kA2iPaths[0]); ++i) {
        void* lib = dlopen(kA2iPaths[i], RTLD_NOW);
        if (!lib) continue;
        api.open = (A2iOpenFn)dlsym(lib, "A2I_Client_Open");
        api.start = (A2iStartFn)dlsym(lib, "A2I_Client_Start");
        api.close = (A2iCloseFn)dlsym(lib, "A2I_Client_Close");
        api.notify = (A2iNotifyFn)dlsym(lib, "A2I_Client_GetNotification");
        api.getBuffer = (A2iGetBufferFn)dlsym(lib, "A2I_Client_GetBuffer");
        api.outWrite = (A2iOutWriteFn)dlsym(lib, "A2I_Client_Out_Write");
        api.error = (A2iErrFn)dlsym(lib, "A2I_Client_GetErrorDescription");
        if (api.open && api.start && api.close && api.notify && api.getBuffer && api.outWrite) {
            api.lib = lib;
            return true;
        }
        dlclose(lib);
        memset(&api, 0, sizeof(api));
    }
    return false;
}

void unloadA2i(A2iApi& api) {
    if (api.lib) dlclose(api.lib);
    memset(&api, 0, sizeof(api));
}

bool resamplePcm16Mono(const WavPcm& wav, uint32_t rate, std::vector<uint8_t>& out) {
    out.clear();
    if (wav.bits != 16 || wav.channels != 1 || (wav.bytes & 1u)) return false;
    if (wav.rate == rate) {
        out.assign(wav.pcm, wav.pcm + wav.bytes);
        return true;
    }
    if (!wav.rate || !rate) return false;
    const size_t inFrames = wav.bytes / 2;
    const size_t outFrames = (inFrames * rate + wav.rate / 2) / wav.rate;
    if (!outFrames) return false;
    out.resize(outFrames * 2);
    for (size_t i = 0; i < outFrames; ++i) {
        const double pos = double(i) * double(wav.rate) / double(rate);
        const size_t i0 = size_t(pos);
        const double frac = pos - double(i0);
        const int16_t a = i0 < inFrames ? int16_t(uint16_t(wav.pcm[i0 * 2]) | (uint16_t(wav.pcm[i0 * 2 + 1]) << 8)) : 0;
        const int16_t b = i0 + 1 < inFrames ? int16_t(uint16_t(wav.pcm[(i0 + 1) * 2]) | (uint16_t(wav.pcm[(i0 + 1) * 2 + 1]) << 8)) : a;
        const int v = int(double(a) + (double(b) - double(a)) * frac);
        const uint16_t u = uint16_t(int16_t(v));
        out[i * 2] = uint8_t(u & 0xff);
        out[i * 2 + 1] = uint8_t((u >> 8) & 0xff);
    }
    return true;
}

void logResult(const char* kind, const char* op, int rc, const char* detail) {
    if (detail && *detail)
        scdiag::log("SOUND %s focus op=%s rc=%d out=%s", kind, op, rc, detail);
    else
        scdiag::log("SOUND %s focus op=%s rc=%d", kind, op, rc);
}

} // namespace

SoundTest::SoundTest()
    : threadValid_(false), busy_(false), stop_(false), state_(gps::SOUND_NONE), stamp_(0), writes_(0), ms_(0),
      event_(gps::SOUND_EVENT_NONE), volume_(50) {
    memset(&thread_, 0, sizeof(thread_));
    pthread_mutex_init(&lock_, NULL);
}

SoundTest::~SoundTest() {
    stop();
    pthread_mutex_destroy(&lock_);
}

void* SoundTest::threadThunk(void* arg) {
    SoundTest* self = static_cast<SoundTest*>(arg);
    unsigned event, stamp, volume;
    pthread_mutex_lock(&self->lock_);
    event = self->event_;
    stamp = self->stamp_;
    volume = self->volume_;
    pthread_mutex_unlock(&self->lock_);
    self->run(event, stamp, volume);
    return NULL;
}

bool SoundTest::launch(unsigned event, unsigned stamp, unsigned volumePreference) {
    pthread_mutex_lock(&lock_);
    if (busy_) {
        pthread_mutex_unlock(&lock_);
        scdiag::log("SOUND warning skip reason=busy");
        return false;
    }
    bool needJoin = threadValid_;
    pthread_t old = thread_;
    if (needJoin) {
        pthread_mutex_unlock(&lock_);
        pthread_join(old, NULL);
        pthread_mutex_lock(&lock_);
        threadValid_ = false;
    }
    stop_ = false;
    busy_ = true;
    state_ = gps::SOUND_RUNNING;
    event_ = event;
    stamp_ = stamp;
    volume_ = volumePercent(volumePreference);
    writes_ = 0;
    ms_ = 0;
    if (pthread_create(&thread_, NULL, &SoundTest::threadThunk, this) == 0) {
        threadValid_ = true;
        pthread_mutex_unlock(&lock_);
        return true;
    }
    busy_ = false;
    state_ = gps::SOUND_FAILED;
    pthread_mutex_unlock(&lock_);
    scdiag::log("SOUND warning result=failed reason=thread");
    return false;
}

bool SoundTest::startWarning(unsigned stamp, unsigned volumePreference) {
    return launch(gps::SOUND_EVENT_OVERSPEED, stamp, volumePreference);
}

void SoundTest::stop() {
    pthread_mutex_lock(&lock_);
    stop_ = true;
    bool needJoin = threadValid_;
    pthread_t old = thread_;
    pthread_mutex_unlock(&lock_);
    if (needJoin) {
        pthread_join(old, NULL);
        pthread_mutex_lock(&lock_);
        threadValid_ = false;
        busy_ = false;
        pthread_mutex_unlock(&lock_);
    }
}

void SoundTest::snapshot(unsigned &state, unsigned &stamp, unsigned &writes, unsigned &ms,
                         unsigned &event, unsigned &volumePercentOut) const {
    pthread_mutex_lock(&lock_);
    state = state_;
    stamp = stamp_;
    writes = writes_;
    ms = ms_;
    event = event_;
    volumePercentOut = volume_;
    pthread_mutex_unlock(&lock_);
}

void SoundTest::finish(unsigned state, unsigned writes, unsigned ms) {
    pthread_mutex_lock(&lock_);
    state_ = state;
    writes_ = writes;
    ms_ = ms;
    busy_ = false;
    pthread_mutex_unlock(&lock_);
}

void SoundTest::run(unsigned event, unsigned stamp, unsigned volume) {
    (void)event;
    const char* kind = "warning";
    const unsigned begin = nowMs();
    std::vector<uint8_t> wavData;
    WavPcm wav;
    if (!loadWavFile(wavData, wav) || wav.bits != 16 || wav.channels != 1 || !wav.bytes) {
        scdiag::log("SOUND %s stamp=%u result=failed reason=no_wav path=%s", kind, stamp, kWavPath);
        finish(gps::SOUND_FAILED, 0, nowMs() - begin);
        return;
    }
    scdiag::log("SOUND %s stamp=%u start wav=%s file=%u bytes rate=%u ch=%u bits=%u volume=%u",
                kind, stamp, kWavPath, unsigned(wavData.size()), unsigned(wav.rate), unsigned(wav.channels),
                unsigned(wav.bits), volume);
    if (access("/dev/io-amp", F_OK) != 0) {
        scdiag::log("SOUND %s result=unavailable reason=no_io_amp", kind);
        finish(gps::SOUND_UNAVAILABLE, 0, nowMs() - begin);
        return;
    }
    const char* audioconn = findAudioconn();
    if (!audioconn) {
        scdiag::log("SOUND %s result=unavailable reason=no_audioconn", kind);
        finish(gps::SOUND_UNAVAILABLE, 0, nowMs() - begin);
        return;
    }
    A2iApi api;
    if (!loadA2i(api)) {
        scdiag::log("SOUND %s result=unavailable reason=no_a2i_lib", kind);
        finish(gps::SOUND_UNAVAILABLE, 0, nowMs() - begin);
        return;
    }
    char detail[160];
    int rc = runFocus(audioconn, 'b', 3000, true, &stop_, detail, sizeof(detail));
    logResult(kind, "build", rc, detail);
    if (rc != 0) {
        // A refused or timed-out build must leave no focus behind; best-effort remove.
        char rel[160];
        int rrc = runFocus(audioconn, 'r', 1500, false, NULL, rel, sizeof(rel));
        logResult(kind, "release", rrc, rel);
        unloadA2i(api);
        scdiag::log("SOUND %s result=failed reason=focus", kind);
        finish(gps::SOUND_FAILED, 0, nowMs() - begin);
        return;
    }
    scdiag::log("SOUND %s focus op=build ok", kind);

    void* handle = NULL;
    uint32_t openedRate = 0;
    uint32_t cookieUsed = 0;
    const uint32_t cookies[2] = {kCookieLegacy, kCookieFactory};
    const uint32_t rates[2] = {44100u, 48000u};
    int openRc = -1;
    for (unsigned r = 0; r < 2 && !handle && !stop_; ++r) {
        for (unsigned c = 0; c < 2 && !handle && !stop_; ++c) {
            A2iConfig cfg;
            memset(&cfg, 0, sizeof(cfg));
            cfg.magic = 0x02000000u;
            cfg.direction = 0; // downlink to speakers
            cfg.field_08 = 1;
            cfg.mode = 2;
            cfg.buffer_size = 512;
            cfg.channels = 1;
            cfg.bytes_per_sample = 2;
            cfg.sample_rate = rates[r];
            cfg.endpoint_name = kEndpoint;
            cfg.channel_type = 0;
            cfg.sample_bits = 0;
            cfg.field_34 = cookies[c];
            cfg.timeout_ms = 2000;
            void* h = NULL;
            openRc = api.open(&h, &cfg);
            if (openRc == 0 && h) {
                handle = h;
                openedRate = rates[r];
                cookieUsed = cookies[c];
            } else {
                handle = NULL;
            }
        }
    }
    if (!handle) {
        char rel[160];
        int rrc = runFocus(audioconn, 'r', 1500, false, NULL, rel, sizeof(rel));
        logResult(kind, "release", rrc, rel);
        unloadA2i(api);
        scdiag::log("SOUND %s result=failed reason=a2i_open rc=%d", kind, openRc);
        finish(gps::SOUND_FAILED, 0, nowMs() - begin);
        return;
    }
    scdiag::log("SOUND %s a2i open endpoint=%s rate=%u cookie=0x%08X", kind, kEndpoint,
                unsigned(openedRate), unsigned(cookieUsed));

    std::vector<uint8_t> pcm;
    if (!resamplePcm16Mono(wav, openedRate, pcm) || !scalePcm16(pcm, volume)) {
        api.close(&handle);
        char rel[160];
        int rrc = runFocus(audioconn, 'r', 1500, false, NULL, rel, sizeof(rel));
        logResult(kind, "release", rrc, rel);
        unloadA2i(api);
        scdiag::log("SOUND %s result=failed reason=pcm", kind);
        finish(gps::SOUND_FAILED, 0, nowMs() - begin);
        return;
    }

    unsigned writes = 0;
    bool failed = false;
    const char* failReason = NULL;
    // Factory playback sequence: prime free buffers with silence, then start.
    unsigned primed = 0;
    for (unsigned i = 0; i < 64 && !stop_; ++i) {
        void* buf = NULL;
        size_t size = 0;
        int grc = api.getBuffer(handle, &buf, &size);
        if (grc == int(kA2iNoBuffer)) break;
        if (grc != 0 || !buf || !size) {
            failed = true;
            failReason = "prime_getbuffer";
            break;
        }
        memset(buf, 0, size);
        int wrc = api.outWrite(handle, buf, size, 0);
        if (wrc != 0) {
            failed = true;
            failReason = "prime_write";
            break;
        }
        ++primed;
    }
    if (!failed && !stop_) {
        const bool autoStarted = (cookieUsed == kCookieLegacy) && (primed >= 2);
        const int src = autoStarted ? 0 : api.start(handle);
        if (src != 0) {
            failed = true;
            failReason = "start";
        } else {
            scdiag::log("SOUND %s play start primed=%u auto=%d pcm=%u volume=%u", kind, primed,
                        autoStarted ? 1 : 0, unsigned(pcm.size()), volume);
        }
    }
    size_t offset = 0;
    unsigned tail = 0;
    const unsigned deadline = nowMs() + 5000;
    while (!failed && !stop_ && tail < 12) {
        if (nowMs() >= deadline) {
            failed = true;
            failReason = "timeout";
            break;
        }
        int nrc = api.notify(handle);
        if (nrc != 0) {
            usleep(1000);
            continue;
        }
        void* buf = NULL;
        size_t size = 0;
        if (api.getBuffer(handle, &buf, &size) != 0 || !buf || !size) {
            usleep(2000);
            continue;
        }
        const bool hadData = offset < pcm.size();
        size_t got = 0;
        if (hadData) {
            got = pcm.size() - offset < size ? pcm.size() - offset : size;
            memcpy(buf, &pcm[0] + offset, got);
            offset += got;
        }
        if (got < size) memset(static_cast<uint8_t*>(buf) + got, 0, size - got);
        if (!hadData) ++tail;
        const int wrc = api.outWrite(handle, buf, size, 0);
        if (wrc != 0) {
            scdiag::log("SOUND %s write error rc=%d writes=%u", kind, wrc, writes);
            failed = true;
            failReason = "out_write";
            break;
        }
        ++writes;
    }
    const int closeRc = api.close(&handle);
    if (closeRc != 0) scdiag::log("SOUND %s a2i close rc=%d", kind, closeRc);
    char rel[160];
    int rrc = runFocus(audioconn, 'r', 1500, false, NULL, rel, sizeof(rel));
    logResult(kind, "release", rrc, rel);
    unloadA2i(api);
    const unsigned elapsed = nowMs() - begin;
    if (stop_) {
        scdiag::log("SOUND %s result=cancelled writes=%u", kind, writes);
        finish(gps::SOUND_FAILED, writes, elapsed);
    } else if (failed) {
        scdiag::log("SOUND %s result=failed reason=%s writes=%u ms=%u",
                    kind, failReason ? failReason : "unknown", writes, elapsed);
        finish(gps::SOUND_FAILED, writes, elapsed);
    } else {
        scdiag::log("SOUND %s result=ok endpoint=%s rate=%u writes=%u bytes=%u ms=%u volume=%u",
                    kind, kEndpoint, unsigned(openedRate), writes, unsigned(pcm.size()), elapsed, volume);
        finish(gps::SOUND_OK, writes, elapsed);
    }
}

} // namespace soundtest
