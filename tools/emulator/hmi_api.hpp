#include <dlfcn.h>
#include <sys/elf.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>

namespace speedcam {
struct Api {
    unsigned lookupService, newObject, releaseBuffer, makeText, destroyText, getBuffer, destroyPath, makePath;
    unsigned getFocus, registry, nameId, initController, textKey, setCell, requestFrame;
};
static Api api;

static unsigned symbol(const char *name) {
    return reinterpret_cast<unsigned>(dlsym(RTLD_DEFAULT, name));
}

#include "id6_abi.hpp"

static bool resolve() {
    if (api.lookupService) return true;
    Api next = {};
    next.lookupService = symbol("_ZN9hmiplugin28getInstanceCacheByIdentifierEPKc");
    if (!next.lookupService) return false;
    next.newObject = symbol("_Znwj");
    if (!next.newObject) return false;
    next.releaseBuffer = symbol("_ZN10THmiStringItE13releaseBufferEi");
    if (!next.releaseBuffer) return false;
    next.makeText = symbol("_ZN10THmiStringItEC1ItvEEPKc");
    if (!next.makeText) return false;
    next.destroyText = symbol("_ZN10THmiStringItED1Ev");
    if (!next.destroyText) return false;
    next.getBuffer = symbol("_ZN10THmiStringItE9getBufferEi");
    if (!next.getBuffer) return false;
    next.destroyPath = symbol("_ZNSsD1Ev");
    if (!next.destroyPath) return false;
    next.makePath = symbol("_ZNSsC1EPKcRKSaIcE");
    if (!next.makePath) return false;
#ifdef SPEEDCAM_TEST_NO_REGISTRY
    return false;
#endif
    next.registry = symbol("_ZN22CGfxIdentifierRegistry11getInstanceE18EGfxIdentifierType");
    next.nameId = symbol("_ZN22CGfxIdentifierRegistry25getOrCreateRegisteredNameEPKc");
    if (!next.registry || !next.nameId || !bindPrivate(next)) return false;
    unsigned reg = reinterpret_cast<unsigned(*)(unsigned)>(next.registry)(10);
    if (!reg) return false;
    next.textKey = reinterpret_cast<unsigned(*)(unsigned,const char*)>(next.nameId)(reg, "Text");
    if (!next.textKey) return false;
    api = next;
    return true;
}
} // namespace speedcam