#pragma once
namespace speedcam {
static const unsigned mainMenu=3, speedCam=3801, maxPads=32;
struct Order {
    unsigned ids[maxPads+1], count, copies;
    // previous: preferred predecessor; appendMissing: append instead of using
    // the legacy second position when previous is not in the current order.
    bool read(const unsigned *src, unsigned len, unsigned prev, bool appendMissing=false) {
        count=copies=0;
        if (!len || len>maxPads+1) return false;
        unsigned at=prev==0 ? 0 : 1;
        bool found=(prev==0);
        for (unsigned i=0;i<len;++i) {
            if (src[i]==speedCam) {
                if (++copies>1) continue;
            } else if (src[i]==prev) { at=count+1; found=true; }
            ids[count++]=src[i];
        }
        if (copies) return true;
        if (appendMissing && !found) at=count;
        if (count>=maxPads+1) return false;
        for (unsigned i=count;i>at;--i) ids[i]=ids[i-1];
        ids[at]=speedCam;
        ++count;
        return true;
    }
};
static unsigned retryMs(unsigned elapsed) {
    return elapsed<10000 ? 500 : elapsed<30000 ? 1000 : elapsed<120000 ? 5000 : 30000;
}
}
