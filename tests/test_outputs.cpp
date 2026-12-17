#include <cassert>
#include "pill.hpp"
using namespace display;
int main() {
    Config cfg=config();
    Core core(cfg);
    core.setLink(true,0x2006,0);
    core.setHost(0x102,0);
    nbt::most::View v={};
    v.fblock=kFBlock;v.inst=kInst;v.src=0x2021;v.dst=0x102;
    v.fkt=kSetVisibility;v.op=nbt::most::kOpStartResultAck;
    uint8_t bytes[]={0,0x17,1};
    v.data=bytes;v.len=3;
    core.onMessage(v,1);
    assert(core.status()==kNavActive && !core.borrow(15,1));
    bytes[1]=0x23;bytes[2]=0;core.onMessage(v,2);
    assert(core.borrow(15,2)==0);
    bytes[1]=0x24;core.onMessage(v,3);
    assert(core.borrow(15,3)==8 && core.status()==kReady);
    Batch bad("blocked");visible(bad,0x1f,true);
    assert(core.submit(bad,4)==kNotReady);
    bytes[2]=1;core.onMessage(v,5);
    assert(core.status()==kNavActive);
    assert(!core.claim(6) && core.claim(5005));
    assert(core.status()==kReady);

    // Two-sender model (for example nbt-aad and SpeedCam on 82/00): only explicitly freed areas are borrowed.
    for (int area = 0; area < 4; ++area) {
        Core c(cfg);
        c.setLink(true, 0x2006, 0);
        c.setHost(0x102, 0);
        nbt::most::View nav = {};
        nav.fblock = kFBlock; nav.inst = kInst; nav.src = 0x2021; nav.dst = 0x102;
        uint8_t frame[] = {0, 0x17, 1};
        nav.fkt = kSetVisibility; nav.op = nbt::most::kOpStartResultAck; nav.data = frame; nav.len = 3;
        c.onMessage(nav, 1);
        assert(c.status() == kNavActive);
        const uint8_t handles[4][3] = {{0x18, 0x19, 0}, {0x1a, 0, 0}, {0x1f, 0x20, 0}, {0x23, 0x24, 0}};
        for (int j = 0; j < 3 && handles[area][j]; ++j) {
            uint8_t hide[] = {0, handles[area][j], 0};
            nav.data = hide; nav.len = 3;
            c.onMessage(nav, 2 + j);
        }
        const unsigned bit = 1u << area;
        assert(c.borrow(15, 10) == bit);
        // The other sender resumes drawing in one of its handles: immediate yield of every borrowed field.
        uint8_t resume[] = {0, handles[area][0], 1};
        nav.data = resume; nav.len = 3;
        c.onMessage(nav, 20);
        assert(c.borrow(15, 21) == 0);
        assert(c.status() == kNavActive);
        Batch blocked("blocked"); visible(blocked, 0x1f, true);
        assert(c.submit(blocked, 22) == kNotReady);
        // Continuous traffic keeps priority off; a quiet pause lets the explicit claim take over.
        uint8_t keep[] = {0, 0x17, 1};
        nav.data = keep; nav.len = 3;
        for (uint32_t t = 1000; t <= 5000; t += 1000) {
            c.onMessage(nav, t);
            assert(!c.claim(t + 4999));
        }
        assert(c.claim(10001));
        assert(c.status() == kReady);
    }
    unsigned maxCalls=0,maxBitmap=0;
    for(int type=1;type<=5;type++) for(int limit=0;limit<=150;limit+=5) {
        Alert a;
        a.type=type;a.limit=limit;a.metres=500;
        Panel p;
        for(int i=20;i>=-1;i--) {
            Batch b("test");
            a.metres=i*25;
            p.render(b,a,i<0?0:15);
            assert(b.calls.size()<=cfg.maxBatch);
            maxCalls=std::max(maxCalls,(unsigned)b.calls.size());
            bool bitmap=false;
            for(size_t j=0;j<b.calls.size();j++) {
                const Call &c=b.calls[j];
                assert(callOk(c,cfg.handles));
                assert(c.handle()!=0x19 && c.handle()!=0x35);
                if(c.fkt==kAddBitmap) {
                    assert(c.handle()==0x18);
                    maxBitmap=std::max(maxBitmap,unsigned(c.payload.size()-10));
                    bitmap=true;
                }
            }
            assert(bitmap==(limit>0 && i==20));
            Batch same("same");
            p.render(same,a,i<0?0:15);
            assert(same.calls.empty());
        }
        assert(!p.active());
    }
    Settings o={};Alert a;a.type=1;a.metres=350;a.limit=60;
    for(int i=0;i<2;i++) {
        Raster r=pill(a,i?83:75,i,o);
        FILE *f=fopen(i?"build/warn.argb":"build/normal.argb","wb");
        assert(f && fwrite(&r.pixels[0],4,r.pixels.size(),f)==r.pixels.size());fclose(f);
    }
    printf("6WB OK calls=%u bitmap=%u\n",maxCalls,maxBitmap);
}
