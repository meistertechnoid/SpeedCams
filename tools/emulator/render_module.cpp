// Exercise the exact tile implementation with real QNX dynamic loading.
#include "render_state.hpp"
#include "title.hpp"

namespace speedcam {
static RenderTest *owner;
static void __attribute__((destructor)) unloaded() {
    if (owner) ++owner->closes;
}

extern "C" bool tileStart(RenderTest *state) {
    // A surviving owner means dlclose did not actually reset library state.
    if (owner || controllerId || factory || scene || menu || latest) {state->error=11;return false;}
    owner = state;
    controllerId = state->controller;
    originalTable = state->baseTable;
    boundFocus = state->focus;
    frames = state->frames;
    cells = state->cells;
    skippedMenu = state->skippedMenu;
    skippedPage = state->skippedPage;
    resumes = state->resumes;
    unchanged = state->unchanged;
    // The dispatcher does not expose the UI thread's scene service.
    // Reuse the host's session while this same PluginApp remains alive.
    if (controllerId) {
        Word *pad = lookup(state->manager);
        if (!pad || pad[0] != originalTable || !state->sceneManager) {
            state->error = 12;
            return false;
        }
        factory = state->factory;
        scene = state->sceneManager;
        menu = state->manager;
        bindController(pad);
    } else if (!registerPad() || !lookup(menu)) {
        state->error = 13;
        return false;
    }
    ++state->loads;
    return true;
}

extern "C" void tileUpdate(Word tick) {
    update(tick);
    owner->frames = frames;
    owner->cells = cells;
    owner->skippedMenu = skippedMenu;
    owner->skippedPage = skippedPage;
    owner->resumes = resumes;
    owner->unchanged = unchanged;
}

extern "C" bool tileRelease() {
    Word *pad = lookup(menu);
    if (!pad || pad[0] != reinterpret_cast<Word>(dispatch+2)) return false;
    owner->factory = factory;
    owner->manager = menu;
    owner->sceneManager = scene;
    owner->controller = controllerId;
    owner->baseTable = originalTable;
    owner->focus = boundFocus;
    detach();
    if (pad[0] != originalTable || scene || menu || latest) return false;
    for (Word i=0; i<6; ++i)
        if (fields[i].valid || fields[i].binding[1]) return false;
    ++owner->releases;
    return true;
}
} // namespace speedcam