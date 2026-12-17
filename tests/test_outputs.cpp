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
