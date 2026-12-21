#include "cluster_layout.hpp"
#include <cassert>
#include <cstdio>
#include <string.h>
using namespace display;
static LayoutResult choose(int mode, unsigned wanted, unsigned shared, unsigned owned,
                           unsigned blocked=0, unsigned backoff=0, unsigned reserves=0,
                           bool nav=false, bool link=true) {
    LayoutRequest r;
    r.wanted = wanted;
    r.mode = mode;
    r.linkUp = link;
    r.navActive = nav;
    r.sharedMask = shared;
    r.ownedMask = owned;
    r.blockedMask = blocked;
    r.backoffMask = backoff;
    r.confirmedReserves = reserves;
    return chooseLayout(r);
}
int main() {
    LayoutRequest r;
    r.wanted = ElemAll;
    r.mode = ModeAdaptive;
    r.linkUp = false;
    LayoutResult x = chooseLayout(r);
    assert(x.selected == 0 && x.skipped == ElemAll && (x.reasons & ReasonInactive));
    r.linkUp = true;
    r.navActive = false;
    r.sharedMask = ElemAll;
    x = chooseLayout(r);
    assert(x.selected == ElemAll && x.skipped == 0 && !x.needTakeover);

    // ModeFree uses confirmed free main fields even while navigation is active.
    x = choose(ModeFree, ElemSign | ElemScale, ElemSign | ElemScale, 0, 0, 0, 0, true);
    assert(x.selected == (ElemSign | ElemScale));
    assert(x.skipped == 0 && !x.needTakeover);
    x = choose(ModeFree, ElemAll, ElemSign, 0, 0, 0, ElemAll, true);
    assert(x.selected == ElemSign);
    assert((x.skipped & ElemAll) == (ElemAll & ~ElemSign));
    // Without confirmed free fields ModeFree draws nothing.
    x = choose(ModeFree, ElemAll, 0, 0, 0, 0, ElemAll, true);
    assert(x.selected == 0 && x.skipped == ElemAll);

    // Adaptive takes explicitly freed fields; reserves require a confirmed profile.
    x = choose(ModeAdaptive, ElemAll, ElemSign | ElemIcon, 0, 0, 0, 0, true);
    assert(x.selected == (ElemSign | ElemIcon));
    assert(x.skipped == (ElemType | ElemDistance | ElemScale));
    assert(x.reasons & ReasonFieldBusy);
    assert(x.reasons & ReasonDistancePairBusy);
    x = choose(ModeAdaptive, ElemSign, 0, 0, 0, 0, ElemSign, true);
    assert(x.selected == ElemSign);
    x = choose(ModeAdaptive, ElemSign, 0, 0, ElemSign, 0, ElemSign, true);
    assert(x.selected == 0);

    // The distance field is a pair: both halves or neither.
    x = choose(ModeAdaptive, ElemAll, ElemDistance | ElemScale, 0, 0, 0, 0, true);
    assert(x.selected == (ElemDistance | ElemScale));
    assert(x.skipped == (ElemSign | ElemType | ElemIcon));
    x = choose(ModeAdaptive, ElemAll, ElemSign, 0, 0, 0, 0, true);
    assert(x.selected == ElemSign);
    assert(x.reasons & ReasonDistancePairBusy);
    assert((x.reasons & ReasonFieldBusy) != 0);

    // Blocked bits are never selected, even with a right.
    x = choose(ModeAdaptive, ElemAll, ElemAll, 0, ElemIcon | ElemDistance, 0, 0, true);
    assert(x.selected == (ElemSign | ElemType | ElemScale));
    assert((x.skipped & (ElemIcon | ElemDistance)) == (ElemIcon | ElemDistance));

    // Priority keeps ordinary rights and requests only the missing groups; backoff pauses capture.
    x = choose(ModePriority, ElemSign | ElemType | ElemScale, ElemSign, 0,
               0, 0, 0, true);
    assert(x.selected == ElemSign);
    assert(x.needTakeover == (ElemType | ElemScale));
    x = choose(ModePriority, ElemSign | ElemType | ElemScale, ElemSign, 0,
               ElemType, ElemScale, 0, true);
    assert(x.selected == ElemSign);
    assert(x.needTakeover == ElemType); // backoff group is not requested again
    assert(x.reasons & ReasonBackoff);
    x = choose(ModePriority, ElemAll, ElemSign, ElemType, 0, 0, 0, true);
    assert(x.selected == (ElemSign | ElemType));
    assert(x.needTakeover == (ElemAll & ~(ElemSign | ElemType)));

    // Every 32 x 32 combination is safe in every mode: result is a subset of
    // wanted and of granted rights, never includes blocked bits, and stays within ElemAll.
    for (int mode = 0; mode <= 2; ++mode) {
        for (unsigned wanted = 0; wanted <= ElemAll; ++wanted) {
            for (unsigned rights = 0; rights <= ElemAll; ++rights) {
                const unsigned blocked = ((wanted ^ rights) * 3u) & ElemAll;
                const unsigned backoff = ((wanted + rights) * 5u) & ElemAll;
                x = choose(mode, wanted, rights, 0, blocked, backoff, 0, true);
                assert((x.selected & ~wanted) == 0);
                assert((x.selected & ~rights) == 0);
                assert((x.selected & blocked) == 0);
                assert((x.selected & ~ElemAll) == 0);
                assert((x.skipped | x.selected) == wanted);
                if (mode != ModePriority) assert(x.needTakeover == 0);
                else assert((x.needTakeover & backoff) == 0);
                // Owned and shared together give the same union guarantee.
                const unsigned owned = rights;
                x = choose(mode, wanted, 0, owned, blocked, backoff, 0, true);
                assert((x.selected & ~wanted) == 0);
                assert((x.selected & ~owned) == 0);
                assert((x.selected & blocked) == 0);
            }
        }
    }

    // Unknown mode falls back to adaptive, never claiming unconfirmed fields.
    x = choose(99, ElemAll, ElemType, 0, 0, 0, 0, true);
    assert(x.selected == ElemType);

    char buf[8];
    formatElementMask(ElemSign | ElemType | ElemDistance | ElemIcon | ElemScale, buf, sizeof(buf));
    assert(!strcmp(buf, "STDIB"));
    assert(!strcmp(clusterModeName(ModeFree), "free"));
    assert(!strcmp(clusterModeName(ModeAdaptive), "adaptive"));
    assert(!strcmp(clusterModeName(ModePriority), "priority"));
    puts("cluster_layout OK");
    return 0;
}
