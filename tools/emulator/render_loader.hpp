// Only used by seventh.py --render-test on the F30 test volume.
#include <dlfcn.h>
#include <stdio.h>
#include "render_state.hpp"

namespace speedcam {
static RenderTest state;
static void *module;
typedef bool (*Start)(RenderTest *);
typedef bool (*Release)();
typedef void (*Update)(unsigned);
static Update step;
static Release release;
static bool failed;

static bool registerPad() {
    if (failed || module) return !failed;
    module = dlopen("/fs/shim/plug/SpeedCam/SpeedCamTile.so", RTLD_NOW | RTLD_LOCAL);
    if (!module) {state.error=1;return false;}
    Start start = reinterpret_cast<Start>(dlsym(module, "tileStart"));
    step = reinterpret_cast<Update>(dlsym(module, "tileUpdate"));
    release = reinterpret_cast<Release>(dlsym(module, "tileRelease"));
    failed = !start || !step || !release || !start(&state);
    if (failed && !state.error) state.error = 2;
    return !failed;
}

static void detach() {
    if (!module) return;
    if (!release || !release() || dlclose(module)) {
        if (!state.error) state.error=3;
        failed = true;
        return;
    }
    module = 0;
    step = 0;
    release = 0;
}

static void update(unsigned tick) {
    if (tick == 9 || tick == 12) detach();
    if (registerPad()) step(tick);
    FILE *f = fopen("/dev/shmem/SpeedCam.stats", "w");
    if (f) {
        fprintf(f, "SCST %u %u %u %u %u %u %u %u %u %u %u\n", tick, state.frames,
                state.cells, state.skippedMenu, state.skippedPage, state.resumes,
                state.unchanged, state.releases, state.loads, state.closes, state.error);
        fclose(f);
    }
}
} // namespace speedcam