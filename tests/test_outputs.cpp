#include <cassert>
#include <string.h>
#include "pill.hpp"
using namespace display;
struct LoopWire {
    std::vector<uint8_t> data;
    nbt::most::View v;
    LoopWire(uint16_t src,uint16_t dst,uint16_t fkt,uint8_t op,const std::vector<uint8_t>& p):data(p){
        memset(&v,0,sizeof(v));v.varTag=2;v.src=src;v.dst=dst;v.fblock=kFBlock;v.inst=kInst;
        v.fkt=fkt;v.op=op;v.data=data.empty()?0:&data[0];v.len=data.size();
    }
};
static bool sendGroupCall(Core &c, uint16_t fkt, const std::vector<uint8_t>& payload, uint32_t t,
                          nbt::most::Msg &out) {
    Batch b("op");
    b.add(fkt, payload);
    if (c.submit(b, t) != kQueued) return false;
    if (!c.next(t, out)) return false;
    nbt::most::Msg actual = out;
    actual.src = c.selfAddress();
    return c.sendAllowed(actual, t);
}
static void deliverDirect(Core &c, const nbt::most::Msg& m, uint32_t t, bool copy = false, uint16_t peer = 0x2033) {
    std::vector<uint8_t> p = responsePayload(m.fkt, m.data);
    LoopWire ack(0x0102, 0x2006, m.fkt, nbt::most::kOpResultAck, p);
    c.onMessage(ack.v, t);
    if (copy) {
        LoopWire cp(0x0102, peer, m.fkt, nbt::most::kOpResultAck, p);
        c.onMessage(cp.v, t + 1);
    }
}
static int pumpToBoth(Core &sender,uint16_t senderAddr,Core &other,uint32_t now) {
    int n=0;nbt::most::Msg m;
    while(sender.next(now,m)) {
        // Both clients share 82/00: the other client observes the command and
        // then the cluster's answer/copy.
        LoopWire cmd(senderAddr,0x0101,m.fkt,nbt::most::kOpStartResultAck,m.data);
        other.onMessage(cmd.v,now);
        std::vector<uint8_t> p=m.data;
        if(m.fkt==kTextareaSetText && p.size()>=2) p.resize(p.size()-2);
        LoopWire ans(0x0101,senderAddr,m.fkt,nbt::most::kOpResultAck,p);
        sender.onMessage(ans.v,now);
        other.onMessage(ans.v,now);
        ++n;
    }
    return n;
}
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
    assert(core.status()==kNavActive && !core.borrow(ElemAll,1));
    assert(core.fieldState(0x17).owner==kOwnerFactoryNav && core.fieldState(0x17).visible==2);
    bytes[1]=0x23;bytes[2]=0;core.onMessage(v,2);
    assert(core.borrow(ElemAll,2)==0);
    bytes[1]=0x24;core.onMessage(v,3);
    assert(core.borrow(ElemAll,3)==ElemScale && core.status()==kReady);
    assert(core.fieldState(0x23).visible==1 && core.fieldState(0x24).visible==1);
    Batch bad("blocked");visible(bad,0x1f,true);
    assert(core.submit(bad,4)==kNotReady);
    bytes[2]=1;core.onMessage(v,5);
    assert(core.status()==kNavActive);
    assert(!core.claim(6) && core.claim(5005));
    assert(core.status()==kReady);

    // Distance pair: 0x1B and 0x1C are borrowed only together.
    {
        Core c(cfg); c.setLink(true, 0x2006, 0); c.setHost(0x102, 0);
        nbt::most::View nav={}; nav.fblock=kFBlock; nav.inst=kInst; nav.src=0x2021; nav.dst=0x102;
        nav.fkt=kSetVisibility; nav.op=nbt::most::kOpStartResultAck;
        uint8_t frame[]={0,0x17,1}; nav.data=frame; nav.len=3; c.onMessage(nav,1);
        nav.data=frame; nav.len=3; c.onMessage(nav,1); // already active
        nav.dst=0x102; nav.src=0x2021;
        uint8_t hide[]={0,0x1b,0};
        nav.dst=0x102; nav.op=nbt::most::kOpStartResultAck; nav.data=hide; nav.len=3;
        // hide first half only: distance pair stays unavailable
        nav.dst=0x102; nav.dst=0x102; // no-op keeps intent clear
        nbt::most::View h1=nav; h1.dst=0x102; h1.data=hide; h1.len=3;
        // Navigation hides are sent to host with StartResultAck (dst == host)
        h1.dst=0x102; h1.src=0x2021; h1.fkt=kSetVisibility; h1.op=nbt::most::kOpStartResultAck;
        uint8_t hb1[]={0,0x1b,0}; h1.data=hb1; h1.len=3;
        c.onMessage(h1,2);
        assert((c.borrow(ElemAll,3) & ElemDistance)==0);
        uint8_t hb2[]={0,0x1c,0}; h1.data=hb2; c.onMessage(h1,4);
        assert((c.borrow(ElemAll,5) & ElemDistance)==ElemDistance);
    }

    // Two-sender model (for example nbt-aad and SpeedCam on 82/00): only explicitly freed areas are borrowed.
    for (int area = 0; area < 5; ++area) {
        Core c(cfg);
        c.setLink(true, 0x2006, 0);
        c.setHost(0x102, 0);
        nbt::most::View nav = {};
        nav.fblock = kFBlock; nav.inst = kInst; nav.src = 0x2021; nav.dst = 0x102;
        uint8_t frame[] = {0, 0x17, 1};
        nav.fkt = kSetVisibility; nav.op = nbt::most::kOpStartResultAck; nav.data = frame; nav.len = 3;
        c.onMessage(nav, 1);
        assert(c.status() == kNavActive);
        const uint8_t handles[5][3] = {{0x18, 0x19, 0}, {0x1a, 0, 0}, {0x1b, 0x1c, 0},
                                       {0x1f, 0x20, 0}, {0x23, 0x24, 0}};
        for (int j = 0; j < 3 && handles[area][j]; ++j) {
            uint8_t hide[] = {0, handles[area][j], 0};
            nav.data = hide; nav.len = 3;
            c.onMessage(nav, 2 + j);
        }
        const unsigned bit = 1u << area;
        assert(c.borrow(ElemAll, 10) == bit);
        // The other sender resumes drawing in one of its handles: only that group is yielded.
        uint8_t resume[] = {0, handles[area][0], 1};
        nav.data = resume; nav.len = 3;
        c.onMessage(nav, 20);
        assert(c.borrow(ElemAll, 21) == 0);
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

    // Partial shared conflict: losing one borrowed group keeps the other fields alive.
    {
        Core c(cfg); c.setLink(true,0x2006,0); c.setHost(0x102,0);
        nbt::most::View nav={}; nav.fblock=kFBlock; nav.inst=kInst; nav.src=0x2021; nav.dst=0x102;
        uint8_t frame[]={0,0x17,1}; nav.fkt=kSetVisibility; nav.op=nbt::most::kOpStartResultAck;
        nav.data=frame; nav.len=3; c.onMessage(nav,1);
        uint8_t hideType[]={0,0x1a,0}, hideIcon[]={0,0x1f,0}, hideIcon2[]={0,0x20,0};
        nav.data=hideType; nav.len=3; c.onMessage(nav,2);
        nav.data=hideIcon; c.onMessage(nav,3);
        nav.data=hideIcon2; c.onMessage(nav,4);
        assert(c.borrow(ElemType|ElemIcon,5)==(ElemType|ElemIcon));
        // Factory navigation resumes the type text only: icon stays shared.
        uint8_t showType[]={0,0x1a,1};
        nav.data=showType; c.onMessage(nav,6);
        assert(c.borrow(ElemType|ElemIcon,7)==ElemIcon);
        assert(c.status()==kReady);
        // The next foreign write to the icon yields it too; then the terminal returns to factory-nav.
        uint8_t showIcon[]={0,0x1f,1};
        nav.data=showIcon; c.onMessage(nav,8);
        assert(c.borrow(ElemType|ElemIcon,9)==0);
    }
    // Own answers and copies are responses, not overwrites; a hidden buffer can prepare the next frame.
    {
        Core c(cfg); c.setLink(true,0x2006,0); c.setHost(0x102,0);
        nbt::most::View nav={}; nav.fblock=kFBlock; nav.inst=kInst; nav.src=0x2021; nav.dst=0x102;
        uint8_t frame[]={0,0x17,1}; nav.fkt=kSetVisibility; nav.op=nbt::most::kOpStartResultAck;
        nav.data=frame; nav.len=3; c.onMessage(nav,1);
        assert(c.takeover(2) && c.owned());
        Batch b("own"); visible(b,0x1f,false);
        assert(c.submit(b,3)==kQueued);
        nbt::most::Msg m;
        assert(c.next(4,m) && m.fkt==kSetVisibility && rdBe16(&m.data[0])==0x1f);
        assert(c.fieldState(0x1f).owner==kOwnerSpeedCam && c.fieldState(0x1f).visible==1);
        std::vector<uint8_t> p=m.data;
        LoopWire ans(0x0102,0x2006,m.fkt,nbt::most::kOpResultAck,p);
        c.onMessage(ans.v,5);
        assert(c.takeOverwrites()==0);
        assert(c.fieldState(0x1f).stage==kStageAck);
        Batch prep("prep");
        prep.add(kAddPolygon, addPolygon(0x1f,0,kPolygon,{shapes::pt(0,0),shapes::pt(10,0),shapes::pt(0,10)}));
        assert(c.submit(prep,7)==kQueued);
        assert(c.next(8,m) && m.fkt==kAddPolygon);
        assert(c.fieldState(0x1f).preparing==1);
        assert(c.takeOverwrites()==0);
    }
    // Priority takeover: SpeedCam takes the terminal from a continuously sending app (nbt-aad idle text/camera)
    // and holds the warning for its whole lifetime, even when foreign writes continue beyond five seconds.
    {
        Core c(cfg);
        c.setLink(true, 0x2006, 0);
        c.setHost(0x102, 0);
        nbt::most::View nav = {};
        nav.fblock = kFBlock; nav.inst = kInst; nav.src = 0x2021; nav.dst = 0x102;
        nav.fkt = kSetVisibility; nav.op = nbt::most::kOpStartResultAck;
        uint8_t frame[] = {0, 0x17, 1};
        nav.data = frame; nav.len = 3;
        c.onMessage(nav, 1);
        assert(c.status() == kNavActive && !c.owned());
        assert(c.takeover(100) && c.status() == kReady && c.owned());
        // R13: when the navigation already shows 0x17, SpeedCam must not touch it.
        Batch frameOnly("SpeedCam"); visible(frameOnly, 0x17, true);
        assert(c.submit(frameOnly, 101) == kNotReady);
        Batch draw("SpeedCam"); visible(draw, 0x1a, true);
        assert(c.submit(draw, 101) == kQueued);
        c.onMessage(nav, 1000);
        assert(c.status() == kReady && c.owned());
        Batch next("SpeedCam"); visible(next, 0x1a, true);
        assert(c.submit(next, 1001) != kNotReady);
        // Foreign text after five seconds is reported as overwrite but never drops the warning.
        std::vector<uint8_t> txt = setText(0x1a, "x");
        nav.fkt = kTextareaSetText; nav.data = &txt[0]; nav.len = txt.size();
        c.onMessage(nav, 100 + 5000);
        assert(c.status() == kReady && c.owned());
        assert((c.takeOverwrites() & 2) != 0);
        assert(c.takeOverwrites() == 0);
        c.releaseOwnership();
        assert(!c.owned());
        nav.fkt = kSetVisibility; nav.data = frame; nav.len = 3;
        c.onMessage(nav, 5200);
        assert(c.status() == kNavActive && !c.owned());
        // Overwrite groups: sign, text, camera, scale, frame, hidden foreign fields.
        Core w(cfg); w.setLink(true, 0x2006, 0); w.setHost(0x102, 0);
        w.onMessage(nav, 1); assert(w.takeover(10));
        const uint8_t handles[] = {0x18, 0x1a, 0x1b, 0x1f, 0x23, 0x17, 0x19, 0x35};
        for (unsigned i = 0; i < sizeof(handles); ++i) {
            uint8_t p[] = {0, handles[i], 1};
            nbt::most::View f = nav;
            f.fkt = kSetVisibility; f.data = p; f.len = 3;
            w.onMessage(f, 20 + i);
        }
        // sign=1, type=2, distance=4, icon=8, scale=16, frame=32, other hidden=64
        assert(w.takeOverwrites() == 127);
        assert(w.foreign().handle == 0x35);
        // Query and error responses must not count as new overwrites.
        uint8_t q[] = {0, 0x1a};
        nbt::most::View query = nav;
        query.fkt = kGetSize; query.op = nbt::most::kOpResultAck; query.data = q; query.len = 2;
        w.onMessage(query, 40);
        uint8_t err[] = {0, 0x00, 0x1a};
        nbt::most::View error = nav;
        error.src = 0x0102; error.dst = 0x2021; error.fkt = kSetVisibility;
        error.op = nbt::most::kOpErrorAck; error.data = err; error.len = 3;
        w.onMessage(error, 41);
        assert(w.takeOverwrites() == 0);
    }
    // Continuous foreign writes every 300 ms for 30 s do not break priority ownership.
    {
        Core c(cfg); c.setLink(true, 0x2006, 0); c.setHost(0x102, 0);
        nbt::most::View nav = {};
        nav.fblock = kFBlock; nav.inst = kInst; nav.src = 0x2021; nav.dst = 0x102;
        nav.fkt = kSetVisibility; nav.op = nbt::most::kOpStartResultAck;
        uint8_t frame[] = {0, 0x17, 1};
        nav.data = frame; nav.len = 3;
        c.onMessage(nav, 1);
        assert(c.takeover(100) && c.owned());
        Batch draw("SpeedCam"); visible(draw, 0x1a, true);
        assert(c.submit(draw, 100) == kQueued);
        for (uint32_t t = 400; t <= 30000; t += 300) {
            uint8_t txt[] = {0, 0x1a, 0, 'x', 0, 0};
            nbt::most::View f = nav;
            f.fkt = kTextareaSetText; f.data = txt; f.len = sizeof(txt);
            c.onMessage(f, t);
            if ((t / 300) % 5 == 0) {
                uint8_t bar[] = {0, 0x35, 0, 0, 0, 1, 0x02};
                nbt::most::View b = nav; b.fkt = kPotentiometerSetValue; b.data = bar; b.len = sizeof(bar);
                c.onMessage(b, t + 100);
            }
            assert(c.status() == kReady && c.owned());
            if ((t % 3000) == 0) assert((c.takeOverwrites() & 2) != 0);
        }
        assert((c.takeOverwrites() & 64) != 0);
        c.releaseOwnership();
        c.onMessage(nav, 30100);
        assert(c.status() == kNavActive);
    }
    {
        Batch clear("takeover");
        const int handles[] = {0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f, 0x20, 0x23, 0x24, 0x35};
        for (unsigned i = 0; i < sizeof(handles) / sizeof(handles[0]); ++i) visible(clear, handles[i], false);
        for (size_t i = 0; i < clear.calls.size(); ++i) assert(callOk(clear.calls[i], cfg.handles));
    }
    // Two real cores on one terminal: the other app's idle text keeps drawing, SpeedCam priority takes over so the
    // other sender yields, and after SpeedCam releases the other sender resumes once the terminal is quiet.
    {
        Core other(cfg), speed(cfg);
        other.setLink(true, 0x2001, 0);
        other.setHost(0x0101, 0);
        speed.setLink(true, 0x2002, 0);
        speed.setHost(0x0101, 0);
        assert(other.status() == kReady && speed.status() == kReady);
        Batch idle("other");
        visible(idle, 0x17, true);
        idle.add(kTextareaSetText, setText(0x1a, "idle"));
        assert(other.submit(idle, 1000) == kQueued);
        assert(pumpToBoth(other, 0x2001, speed, 1000) > 0);
        // The other sender's observed command puts the terminal into factory-nav;
        // priority takeover claims the selected fields.
        assert(speed.status() == kNavActive);
        assert(speed.takeover(2000) && speed.status() == kReady);
        Batch panel("SpeedCam");
        panel.add(kTextareaSetText, setText(0x1a, "Камера"));
        uint8_t id = 0;
        wb::addShieldBitmap(panel, 0x18, wb::cameraSignBitmap(60, 42), 0, 42, id, 0, 2);
        assert(speed.submit(panel, 2000) == kQueued);
        assert(pumpToBoth(speed, 0x2002, other, 2000) > 0);
        assert(other.status() == kNavActive);
        nbt::most::Msg pending;
        assert(!other.next(2100, pending));
        Batch clear("SpeedCam");
        visible(clear, 0x1a, false);
        assert(speed.submit(clear, 3000) == kQueued);
        assert(pumpToBoth(speed, 0x2002, other, 3000) > 0);
        speed.releaseOwnership();
        other.tick(8001);
        // The other sender's frame is still shown (SpeedCam never touched it),
        // so its route observation remains active until the frame goes off.
        assert(other.status() == kNavActive);
        nbt::most::View off={}; off.fblock=kFBlock; off.inst=kInst;
        off.src=0x2021; off.dst=0x0101; off.fkt=kSetVisibility; off.op=nbt::most::kOpStartResultAck;
        uint8_t foff[]={0,0x17,0}; off.data=foff; off.len=3;
        other.onMessage(off,8001);
        other.tick(13002);
        assert(other.status() == kReady);
    }
    unsigned maxCalls=0,maxBitmap=0;
    for(int type=1;type<=5;type++) for(int limit=0;limit<=150;limit+=5) {
        Alert a;
        a.type=type;a.limit=limit;a.metres=500;
        Panel p;
        for(int i=20;i>=-1;i--) {
            Batch b("test");
            a.metres=i*25;
            p.render(b,a,i<0?0:ElemAll);
            assert(b.calls.size()<=cfg.maxBatch);
            maxCalls=std::max(maxCalls,(unsigned)b.calls.size());
            bool bitmap=false;
            for(size_t j=0;j<b.calls.size();j++) {
                const Call &c=b.calls[j];
                assert(callOk(c,cfg.handles));
                assert(c.handle()!=0x19);
                if(c.fkt==kTextareaSetText) assert(c.handle()!=0x35);
                if(c.fkt==kAddBitmap) {
                    assert(c.handle()==0x18);
                    maxBitmap=std::max(maxBitmap,unsigned(c.payload.size()-10));
                    bitmap=true;
                }
            }
            assert(bitmap==(limit>0 && i==20));
            Batch same("same");
            p.render(same,a,i<0?0:ElemAll);
            assert(same.calls.empty());
        }
        assert(!p.active());
    }
    Settings o={};Alert a;a.type=1;a.metres=350;a.limit=60;a.range=1000;
    for(int i=0;i<2;i++) {
        Raster r=overlay(a,i?83:75,i,o,1280,480);
        assert(r.width==1280 && r.height==480);
        assert(r.pixels[0]==0 && (r.pixels[68*1280+875]>>24)==217);
        FILE *f=fopen(i?"build/warn.argb":"build/normal.argb","wb");
        assert(f && fwrite(&r.pixels[0],4,r.pixels.size(),f)==r.pixels.size());fclose(f);
    }
    Settings wide; Alert noLimit; noLimit.type=4; noLimit.metres=900;
    Raster wr=overlay(noLimit,-1,false,wide,1440,540);
    assert(wr.width==1440 && wr.height==540 && wr.pixels[0]==0 && (wr.pixels[14*1440+450]>>24)==0);
    // R2: a foreign write answer and queries/errors do not change navigation
    // state, owner, or conflict mask; they only set a temporary indirect block.
    {
        Core c(cfg); c.setLink(true, 0x2006, 0); c.setHost(0x102, 0);
        nbt::most::View nav = {}; nav.fblock = kFBlock; nav.inst = kInst;
        nav.src = 0x2021; nav.dst = 0x102; nav.fkt = kSetVisibility; nav.op = nbt::most::kOpStartResultAck;
        uint8_t frame[] = {0, 0x17, 1}; nav.data = frame; nav.len = 3;
        c.onMessage(nav, 10);
        assert(c.takeover(100) && c.owned());
        assert(c.takeOverwrites() == 0);
        uint8_t body[] = {0, 0x23, 0};
        LoopWire foreign(0x0102, 0x2021, kSetVisibility, nbt::most::kOpResultAck, std::vector<uint8_t>(body, body + 3));
        c.onMessage(foreign.v, 200);
        assert(c.owned() && c.status() == kReady && c.takeOverwrites() == 0);
        assert(c.snapshot(200).blockedMask & ElemScale);
        uint8_t qh[] = {0, 0x23};
        LoopWire q(0x0102, 0x2021, kIsVisible, nbt::most::kOpResultAck, std::vector<uint8_t>(qh, qh + 2));
        c.onMessage(q.v, 210);
        std::vector<uint8_t> sz(qh, qh + 2); sz.push_back(0); sz.push_back(42); sz.push_back(0); sz.push_back(42);
        LoopWire gs(0x0102, 0x2021, kGetSize, nbt::most::kOpResultAck, sz);
        c.onMessage(gs.v, 220);
        LoopWire err(0x0102, 0x2021, kSetVisibility, nbt::most::kOpErrorAck,
                     std::vector<uint8_t>({0, 0x00, 0x23, 0x07}));
        c.onMessage(err.v, 230);
        assert(c.owned() && c.status() == kReady && c.takeOverwrites() == 0);
        assert(c.stats().navCommands == 1 && c.stats().foreignResponses == 1);
        // A confirmed navigation command is new trustworthy evidence and lifts the block.
        uint8_t hide[] = {0, 0x23, 0};
        nav.data = hide; nav.len = 3;
        c.onMessage(nav, 300);
        assert((c.snapshot(300).indirectBlockedMask & ElemScale) == 0);
    }
    // Real F30/F06 6WB answer shapes: TextareaSetText is answered with
    // [handle][encoding] (3 bytes) and ImageAddBitmap C05 with the four-byte
    // [handle][bitmapId][segment][01] ACK. Both must complete the call without
    // ambiguity, and their copies must be recognised as copies.
    {
        Core c(cfg); c.setLink(true, 0x2006, 0); c.setHost(0x102, 0);
        nbt::most::Msg mt;
        assert(sendGroupCall(c, kTextareaSetText, setText(0x1a, "Camera"), 10, mt));
        uint8_t shortText[] = {0, 0x1a, 0};
        LoopWire ta(0x0102, 0x2006, kTextareaSetText, nbt::most::kOpResultAck,
                    std::vector<uint8_t>(shortText, shortText + 3));
        c.onMessage(ta.v, 11);
        assert(c.stats().ambiguous == 0 && c.stats().strays == 0);
        assert(c.fieldState(0x1a).stage == kStageAck);
        std::vector<uint8_t> bm;
        const uint8_t head[] = {0, 0x18, 0, 0, 0, 2, 0x81, 1, 1, 0, 0, 42, 0, 42};
        bm.assign(head, head + sizeof(head));
        for (int i = 0; i < 8; ++i) bm.push_back((uint8_t)i);
        nbt::most::Msg mb;
        assert(sendGroupCall(c, kAddBitmap, bm, 20, mb));
        uint8_t bitmapAck[] = {0, 0x18, 0, 1};
        LoopWire ba(0x0102, 0x2006, kAddBitmap, nbt::most::kOpResultAck,
                    std::vector<uint8_t>(bitmapAck, bitmapAck + 4));
        c.onMessage(ba.v, 21);
        assert(c.stats().ambiguous == 0 && c.stats().strays == 0);
        assert(c.fieldState(0x18).stage == kStageAck);
        // Copies of the short text/bitmap answers are our copies, not foreign writes.
        LoopWire tc(0x0102, 0x2033, kTextareaSetText, nbt::most::kOpResultAck,
                    std::vector<uint8_t>(shortText, shortText + 3));
        LoopWire bc(0x0102, 0x2033, kAddBitmap, nbt::most::kOpResultAck,
                    std::vector<uint8_t>(bitmapAck, bitmapAck + 4));
        c.onMessage(tc.v, 12);
        c.onMessage(bc.v, 22);
        assert((c.snapshot(22).indirectBlockedMask & (ElemType | ElemSign)) == 0);
    }
    // A 6WB vector icon repeats the same ImageSetFillColor (for example
    // 11, 9, 4, 9) while several calls are in flight. Identical calls are
    // acknowledged in FIFO order; they must not become ambiguous and block
    // the whole icon group (stationary camera kind 1 had 20 polygons).
    {
        Core c(cfg); c.setLink(true, 0x2006, 0); c.setHost(0x102, 0);
        assert(c.takeover(ElemIcon, 5) == ElemIcon);
        c.setAlertId(9, 5);
        Batch b("icon duplicate fill");
        b.add(kRemoveAllItems, removeAllItems(0x1f));
        b.add(kSetFillColor, setFillColor(0x1f, 11));
        b.add(kAddPolygon, addPolygon(0x1f, 0, kPolygon, {shapes::pt(0,0), shapes::pt(10,0), shapes::pt(0,10)}));
        b.add(kSetFillColor, setFillColor(0x1f, 9));
        b.add(kAddPolygon, addPolygon(0x1f, 1, kPolygon, {shapes::pt(2,2), shapes::pt(12,2), shapes::pt(2,12)}));
        b.add(kSetFillColor, setFillColor(0x1f, 4));
        b.add(kAddPolygon, addPolygon(0x1f, 2, kPolygon, {shapes::pt(4,4), shapes::pt(14,4), shapes::pt(4,14)}));
        b.add(kSetFillColor, setFillColor(0x1f, 9)); // identical to the earlier fill colour 9
        b.add(kAddPolygon, addPolygon(0x1f, 3, kPolygon, {shapes::pt(6,6), shapes::pt(16,6), shapes::pt(6,16)}));
        b.add(kSetVisibility, setVisibility(0x1f, true), true);
        assert(c.submit(b, 10) == kQueued);
        std::vector<nbt::most::Msg> sent;
        for (uint32_t i = 0; i < 8; ++i) {
            nbt::most::Msg m;
            assert(c.next(10 + i, m));
            m.src = c.selfAddress();
            assert(c.sendAllowed(m, 10 + i));
            sent.push_back(m);
        }
        for (size_t i = 0; i < sent.size(); ++i) deliverDirect(c, sent[i], 30 + (uint32_t)i);
        assert(c.stats().ambiguous == 0);
        nbt::most::Msg poly3;
        assert(c.next(100, poly3));
        poly3.src = c.selfAddress(); assert(c.sendAllowed(poly3, 100));
        deliverDirect(c, poly3, 101);
        nbt::most::Msg show;
        assert(c.next(102, show));
        show.src = c.selfAddress(); assert(c.sendAllowed(show, 102));
        deliverDirect(c, show, 103);
        assert(c.stats().ambiguous == 0);
        TerminalSnapshot snap = c.snapshot(104);
        bool confirmed = false;
        for (size_t i = 0; i < snap.events.size(); ++i)
            if (snap.events[i].group == ElemIcon && snap.events[i].result == kGroupResultConfirmed) confirmed = true;
        assert(confirmed);
    }
    // Foreign host answers without a visible command: in priority mode a
    // successful takeover lifts the indirect block; a foreign frame answer
    // marks the frame borrowed instead of blocking every panel update.
    {
        Core c(cfg); c.setLink(true, 0x2006, 0); c.setHost(0x102, 0);
        uint8_t other[] = {0, 0x1a, 0};
        LoopWire ind(0x0102, 0x2077, kTextareaSetText, nbt::most::kOpResultAck,
                     std::vector<uint8_t>(other, other + 3));
        c.onMessage(ind.v, 10);
        assert((c.snapshot(10).blockedMask & ElemType) != 0);
        assert((c.snapshot(10).sharedMask & ElemType) == 0);
        assert(c.takeover(ElemType, 20) == ElemType);
        assert((c.snapshot(20).blockedMask & ElemType) == 0);
        uint8_t frameOn[] = {0, 0x17, 1};
        LoopWire fr(0x0102, 0x2077, kSetVisibility, nbt::most::kOpResultAck,
                    std::vector<uint8_t>(frameOn, frameOn + 3));
        c.onMessage(fr.v, 30);
        assert(c.fieldState(0x17).owner == kOwnerFactoryNav && c.fieldState(0x17).visible == 2);
        Batch child("child"); child.add(kSetFillColor, setFillColor(0x23, 4));
        assert(c.submit(child, 40) == kQueued);
        uint8_t frameOff[] = {0, 0x17, 0};
        LoopWire fh(0x0102, 0x2077, kSetVisibility, nbt::most::kOpResultAck,
                    std::vector<uint8_t>(frameOff, frameOff + 3));
        c.onMessage(fh.v, 50);
        assert(c.fieldState(0x17).owner == kOwnerNone && c.fieldState(0x17).visible == 1);
        // During a live priority warning an owned field overwritten by another
        // client's answer stays owned and is redrawn, not blocked forever.
        Core p(cfg); p.setLink(true, 0x2006, 0); p.setHost(0x102, 0);
        assert(p.takeover(ElemType, 5) == ElemType);
        p.setAlertId(77, 5);
        LoopWire ow(0x0102, 0x2077, kTextareaSetText, nbt::most::kOpResultAck,
                    std::vector<uint8_t>(other, other + 3));
        p.onMessage(ow.v, 10);
        assert((p.snapshot(10).blockedMask & ElemType) == 0);
        assert(!p.fieldState(0x1a).indirectBlocked);
        assert((p.takeOverwrites() & ElemType) != 0);
        Batch redraw("redraw"); redraw.add(kTextareaSetText, setText(0x1a, "Camera"));
        assert(p.submit(redraw, 20) == kQueued);
    }
    // R9: a short answer that only repeats the handle cannot distinguish two
    // operations with the same fkt/handle but different payload; both become
    // ambiguous, the key is blocked and no false ACK is recorded.
    {
        Core c(cfg); c.setLink(true, 0x2006, 0); c.setHost(0x102, 0);
        nbt::most::View nav = {}; nav.fblock = kFBlock; nav.inst = kInst;
        nav.src = 0x2021; nav.dst = 0x102; nav.fkt = kSetVisibility; nav.op = nbt::most::kOpStartResultAck;
        uint8_t frame[] = {0, 0x17, 1}; nav.data = frame; nav.len = 3;
        c.onMessage(nav, 1);
        assert(c.takeover(ElemSign, 2) == ElemSign);
        Batch b("two");
        b.add(kSetVisibility, setVisibility(0x18, false));
        b.add(kSetVisibility, setVisibility(0x18, true));
        assert(c.submit(b, 10) == kQueued);
        nbt::most::Msg m1, m2;
        assert(c.next(10, m1) && c.next(11, m2));
        uint8_t shortBody[] = {0, 0x18};
        LoopWire ans(0x0102, 0x2006, kSetVisibility, nbt::most::kOpResultAck, std::vector<uint8_t>(shortBody, shortBody + 2));
        c.onMessage(ans.v, 20);
        assert(c.stats().ambiguous >= 1);
        assert(c.fieldState(0x18).stage != kStageAck);
        Batch again("again");
        again.add(kSetVisibility, setVisibility(0x18, true));
        assert(c.submit(again, 30) == kNotReady);
    }
    // R9/R14: a timed-out release blocks its key until a reliable exchange
    // boundary; late ACK and repeated clear cannot produce a false ConfirmAck
    // or a new command with the same key.
    {
        Core c(cfg); c.setLink(true, 0x2006, 0); c.setHost(0x102, 0);
        nbt::most::View nav = {}; nav.fblock = kFBlock; nav.inst = kInst;
        nav.src = 0x2021; nav.dst = 0x102; nav.fkt = kSetVisibility; nav.op = nbt::most::kOpStartResultAck;
        uint8_t frame[] = {0, 0x17, 1}; nav.data = frame; nav.len = 3;
        c.onMessage(nav, 1);
        c.takeover(ElemSign, 2);
        Batch draw("draw");
        draw.add(kSetVisibility, setVisibility(0x18, true));
        assert(c.submit(draw, 10) == kQueued);
        nbt::most::Msg m;
        assert(c.next(10, m));
        std::vector<uint8_t> p = m.data;
        LoopWire ok(0x0102, 0x2006, m.fkt, nbt::most::kOpResultAck, p);
        c.onMessage(ok.v, 11);
        assert(c.fieldState(0x18).visible == 2 && c.fieldState(0x18).stage == kStageAck);
        Batch clear("clear");
        clear.add(kSetVisibility, setVisibility(0x18, false));
        uint32_t serial = c.submitRelease(ElemSign, clear, 20);
        assert(serial != 0);
        nbt::most::Msg cm;
        assert(c.next(20, cm));
        nbt::most::Msg actual = cm;
        actual.src = c.selfAddress();
        assert(c.sendAllowed(actual, 20));
        c.tick(20 + 700);
        uint8_t res = 0, res2 = 0; uint32_t amb = 0, amb2 = 0;
        assert(c.releaseResult(serial, res, amb));
        assert(res == kClearTimeout);
        std::vector<uint8_t> late = setVisibility(0x18, false);
        LoopWire lateAck(0x0102, 0x2006, kSetVisibility, nbt::most::kOpResultAck, late);
        uint32_t beforeAmb = c.stats().ambiguous;
        c.onMessage(lateAck.v, 20 + 800);
        assert(c.stats().ambiguous > beforeAmb);
        uint32_t serial2 = c.submitRelease(ElemSign, clear, 900);
        assert(serial2 != 0 && serial2 != serial);
        assert(c.releaseResult(serial2, res2, amb2));
        assert(res2 == kClearQueueEmpty);
        nbt::most::Msg none;
        assert(!c.next(900, none));
    }
    // Priority conflict backoff: 300 / 600 / 1200 ms, then stability pause
    // restarted by every new foreign write; one trial is allowed afterwards.
    {
        Core c(cfg); c.setLink(true, 0x2006, 0); c.setHost(0x102, 0);
        nbt::most::View nav = {}; nav.fblock = kFBlock; nav.inst = kInst;
        nav.src = 0x2021; nav.dst = 0x102; nav.fkt = kSetVisibility; nav.op = nbt::most::kOpStartResultAck;
        uint8_t frame[] = {0, 0x17, 1}; nav.data = frame; nav.len = 3;
        c.onMessage(nav, 10);
        assert(c.takeover(ElemSign, 100) == ElemSign);
        uint8_t show[] = {0, 0x18, 1};
        nav.data = show; nav.len = 3;
        c.onMessage(nav, 200);                   // conflict 1 -> wait 300
        assert(c.takeover(ElemSign, 499) == 0);
        c.tick(500);
        assert(c.takeover(ElemSign, 500) == ElemSign);
        c.onMessage(nav, 510);                   // conflict 2 -> wait 600
        assert(c.takeover(ElemSign, 1109) == 0);
        c.tick(1110);
        assert(c.takeover(ElemSign, 1110) == ElemSign);
        c.onMessage(nav, 1120);                  // conflict 3 -> wait 1200
        assert(c.takeover(ElemSign, 2319) == 0);
        c.tick(2320);
        assert(c.takeover(ElemSign, 2320) == ElemSign);
        c.onMessage(nav, 2330);                  // conflict 4 -> paused 2000
        assert(c.takeover(ElemSign, 4329) == 0);
        c.onMessage(nav, 4000);                  // new write during pause restarts 2000
        c.tick(5999);
        assert(c.takeover(ElemSign, 5999) == 0);
        c.tick(6000);
        assert(c.takeover(ElemSign, 6000) == ElemSign); // one trial
    }
    // R1: own preparation keeps the borrowed pair, while a foreign write into
    // the hidden half removes the right and marks foreign preparation.
    {
        Core c(cfg); c.setLink(true, 0x2006, 0); c.setHost(0x102, 0);
        nbt::most::View nav = {}; nav.fblock = kFBlock; nav.inst = kInst;
        nav.src = 0x2021; nav.dst = 0x102; nav.fkt = kSetVisibility; nav.op = nbt::most::kOpStartResultAck;
        uint8_t frame[] = {0, 0x17, 1}; nav.data = frame; nav.len = 3;
        c.onMessage(nav, 1);
        uint8_t h23[] = {0, 0x23, 0}, h24[] = {0, 0x24, 0};
        nav.data = h23; nav.len = 3; c.onMessage(nav, 2);
        nav.data = h24; nav.len = 3; c.onMessage(nav, 3);
        assert(c.borrow(ElemScale, 4) == ElemScale);
        Batch prep("prep");
        prep.add(kSetFillColor, setFillColor(0x23, 4));
        assert(c.submit(prep, 5) == kQueued);
        nbt::most::Msg m;
        assert(c.next(6, m));
        assert(c.fieldState(0x23).preparing == 1 && c.fieldState(0x23).preparingOwner == kPrepareSpeedCam);
        assert(c.borrow(ElemScale, 7) == ElemScale);
        assert(c.snapshot(7).sharedMask & ElemScale);
        LoopWire foreign(0x2021, 0x102, kSetFillColor, nbt::most::kOpStartResultAck, setFillColor(0x23, 4));
        c.onMessage(foreign.v, 8);
        assert(c.fieldState(0x23).preparingOwner == kPrepareForeign);
        assert((c.snapshot(8).blockedMask & ElemScale) != 0);
        assert(c.borrow(ElemScale, 9) == 0);
    }
    // R11: route end without an explicit release does not clear an indirect block.
    {
        Core c(cfg); c.setLink(true, 0x2006, 0); c.setHost(0x102, 0);
        nbt::most::View nav = {}; nav.fblock = kFBlock; nav.inst = kInst;
        nav.src = 0x2021; nav.dst = 0x102; nav.fkt = kSetVisibility; nav.op = nbt::most::kOpStartResultAck;
        uint8_t on[] = {0, 0x17, 1}; nav.data = on; nav.len = 3; c.onMessage(nav, 1);
        LoopWire indirect(0x0102, 0x2021, kSetVisibility, nbt::most::kOpResultAck, setVisibility(0x23, false));
        c.onMessage(indirect.v, 2);
        assert(c.snapshot(2).blockedMask & ElemScale);
        uint8_t off[] = {0, 0x17, 0}; nav.data = off; c.onMessage(nav, 10);
        c.tick(10 + cfg.navQuietMs);
        assert(c.status() == kReady);
        assert(c.snapshot(10 + cfg.navQuietMs).blockedMask & ElemScale);
        Batch draw("draw");
        draw.add(kSetFillColor, setFillColor(0x23, 4));
        assert(c.submit(draw, 20 + cfg.navQuietMs) == kNotReady);
    }
    // R19/R23: a guard refusal after next() and a late ACK after a foreign
    // overwrite neither restore a provisional field nor return ownership.
    {
        Core c(cfg); c.setLink(true, 0x2006, 0); c.setHost(0x102, 0);
        nbt::most::View nav = {}; nav.fblock = kFBlock; nav.inst = kInst;
        nav.src = 0x2021; nav.dst = 0x102; nav.fkt = kSetVisibility; nav.op = nbt::most::kOpStartResultAck;
        uint8_t on[] = {0, 0x17, 1}; nav.data = on; nav.len = 3; c.onMessage(nav, 1);
        assert(c.takeover(ElemSign, 2) == ElemSign);
        Batch b("sign"); b.add(kSetVisibility, setVisibility(0x18, true));
        assert(c.submit(b, 3) == kQueued);
        nbt::most::Msg m;
        assert(c.next(3, m));
        nbt::most::Msg actual = m; actual.src = c.selfAddress();
        uint8_t show[] = {0, 0x18, 1};
        nav.data = show; nav.len = 3; c.onMessage(nav, 4);
        assert(!c.sendAllowed(actual, 5));
        assert(c.stats().accessRefused >= 1);
        assert(c.fieldState(0x18).owner == kOwnerFactoryNav);
        c.tick(4 + 300);                            // backoff from the conflict expires
        assert(c.takeover(ElemSign, 304) == ElemSign);
        assert(c.submit(b, 305) == kQueued);
        nbt::most::Msg m2;
        assert(c.next(305, m2));
        nbt::most::Msg actual2 = m2; actual2.src = c.selfAddress();
        assert(c.sendAllowed(actual2, 306));
        c.onMessage(nav, 307);                      // foreign overwrite before ACK
        std::vector<uint8_t> p = m2.data;
        LoopWire lateAck(0x0102, 0x2006, m2.fkt, nbt::most::kOpResultAck, p);
        c.onMessage(lateAck.v, 308);
        assert(c.fieldState(0x18).owner == kOwnerFactoryNav);
    }
    // R26: a foreign answer to an unknown recipient is only a pending copy
    // event; it does not count as Copy and blocks the affected group until a
    // second independent pair proves the recipient route. Other indirect
    // reasons for the same group survive the reclassification.
    {
        Core c(cfg); c.setLink(true,0x2006,0); c.setHost(0x102,0);
        assert(c.takeover(ElemType | ElemScale,1) != 0);
        nbt::most::Msg m;
        std::vector<uint8_t> testText = setText(0x1a, "TEST");
        assert(sendGroupCall(c, kTextareaSetText, testText, 10, m));
        deliverDirect(c, m, 11);
        assert(c.stats().copies == 0);
        std::vector<uint8_t> norm = responsePayload(m.fkt, m.data);
        LoopWire copy(0x0102, 0x2088, m.fkt, nbt::most::kOpResultAck, norm);
        c.onMessage(copy.v, 12);
        assert(c.stats().copies == 0);               // not Copy before route proof
        assert((c.snapshot(12).blockedMask & ElemType) == 0);
        assert(!c.fieldState(0x1a).indirectBlocked); // provisional proof does not self-block
        // The next command of the same group must still go out and becomes the
        // second distinct pair that proves the recipient route.
        nbt::most::Msg m2;
        assert(sendGroupCall(c, kTextareaSetText, setText(0x1a, "NEXT"), 13, m2));
        assert(c.fieldState(0x1a).owner == kOwnerSpeedCam);
        deliverDirect(c, m2, 14, true, 0x2088);      // direct at 14, copy at 15
        assert(c.stats().copies == 2);               // TEST and NEXT reclassified
        assert((c.snapshot(16).blockedMask & ElemType) == 0);
        assert(!c.fieldState(0x1a).indirectBlocked);
    }
    {
        // Copy before direct answer on two distinct operations proves the route
        // only after both direct answers arrive; no Copy is counted before that.
        Core c(cfg); c.setLink(true,0x2006,0); c.setHost(0x102,0);
        assert(c.takeover(ElemType | ElemScale,1) != 0);
        Batch b("two");
        b.add(kTextareaSetText, setText(0x1a, "TEST"));
        b.add(kSetFillColor, setFillColor(0x23, 5));
        assert(c.submit(b,10) == kQueued);
        nbt::most::Msg m1, m2;
        assert(c.next(10,m1) && c.next(10,m2));
        nbt::most::Msg a1=m1, a2=m2; a1.src=c.selfAddress(); a2.src=c.selfAddress();
        assert(c.sendAllowed(a1,10) && c.sendAllowed(a2,10));
        std::vector<uint8_t> p1=responsePayload(m1.fkt,m1.data), p2=responsePayload(m2.fkt,m2.data);
        LoopWire cp1(0x0102,0x2089,m1.fkt,nbt::most::kOpResultAck,p1);
        LoopWire cp2(0x0102,0x2089,m2.fkt,nbt::most::kOpResultAck,p2);
        c.onMessage(cp1.v,11); c.onMessage(cp2.v,11);
        assert(c.stats().copies==0);
        assert((c.snapshot(11).blockedMask & (ElemType|ElemScale)) == 0);
        LoopWire da1(0x0102,0x2006,m1.fkt,nbt::most::kOpResultAck,p1);
        LoopWire da2(0x0102,0x2006,m2.fkt,nbt::most::kOpResultAck,p2);
        c.onMessage(da1.v,12);
        assert(c.stats().copies==0);       // one pair is not enough
        c.onMessage(da2.v,13);
        assert(c.stats().copies==2);       // second distinct pair confirms the route
        assert((c.snapshot(13).blockedMask & (ElemType|ElemScale)) == 0);
    }
    // R27: two clients with identical text and multiple candidates do not prove
    // a route; reconnection invalidates a previously proven route; a full echo
    // on a proven route is accepted as Copy.
    {
        Core c(cfg); c.setLink(true,0x2006,0); c.setHost(0x102,0);
        auto navText = [&](uint16_t src, const char* text, uint32_t t) {
            nbt::most::View nav={}; nav.fblock=kFBlock; nav.inst=kInst;
            nav.src=src; nav.dst=0x102; nav.fkt=kTextareaSetText; nav.op=nbt::most::kOpStartResultAck;
            std::vector<uint8_t> p=setText(0x1a,text);
            nav.data=&p[0]; nav.len=p.size(); c.onMessage(nav,t);
        };
        navText(0x2021,"SAME",10);
        navText(0x2022,"SAME",11);
        assert(c.takeover(ElemType|ElemScale,12) != 0);
        nbt::most::Msg m;
        assert(sendGroupCall(c,kTextareaSetText,setText(0x1a,"SAME"),20,m));
        deliverDirect(c,m,21);
        navText(0x2021,"SAME",21);                 // newer competing foreign command
        std::vector<uint8_t> norm=responsePayload(m.fkt,m.data);
        LoopWire cp(0x0102,0x2021,m.fkt,nbt::most::kOpResultAck,norm);
        c.onMessage(cp.v,22);
        // Identical text came from two observed clients and one command is newer
        // than ours: the candidate is ambiguous.
        assert(c.stats().copies==0);
        assert(c.snapshot(22).blockedMask & ElemType);
        // Even a second clean pair for this peer cannot count the ambiguous candidate.
        nbt::most::Msg sm;
        assert(sendGroupCall(c,kSetFillColor,setFillColor(0x23,2),23,sm));
        deliverDirect(c,sm,24,true,0x2021);
        assert(c.stats().copies==0);
        assert(c.snapshot(25).blockedMask & ElemType);
        // Fresh connection: prove a route, accept a full echo copy, then
        // reconnect and reuse the same address; the old route is invalid.
        Core r(cfg); r.setLink(true,0x2006,0); r.setHost(0x102,0);
        assert(r.takeover(ElemType|ElemScale,1) != 0);
        nbt::most::Msg p1,p2;
        assert(sendGroupCall(r,kTextareaSetText,setText(0x1a,"ONE"),10,p1));
        deliverDirect(r,p1,11,true,0x2033);
        assert(r.stats().copies==0);
        assert(sendGroupCall(r,kSetFillColor,setFillColor(0x23,3),20,p2));
        deliverDirect(r,p2,21,true,0x2033);
        assert(r.stats().copies==2);
        uint32_t before=r.stats().copies;
        nbt::most::Msg p3;
        assert(sendGroupCall(r,kTextareaSetText,setText(0x1a,"TWO"),30,p3));
        deliverDirect(r,p3,31,true,0x2033);
        assert(r.stats().copies==before+1);
        assert((r.snapshot(32).blockedMask & ElemType)==0);
        r.setLink(false,0,40);
        r.setLink(true,0x2006,40);
        assert(r.takeover(ElemType,41) != 0);
        nbt::most::Msg p4;
        assert(sendGroupCall(r,kTextareaSetText,setText(0x1a,"THREE"),50,p4));
        deliverDirect(r,p4,51,true,0x2033);
        assert(r.stats().copies==before+1); // old route invalid after reconnect
        assert((r.snapshot(52).blockedMask & ElemType)==0); // provisional until proven again
        assert(!r.fieldState(0x1a).indirectBlocked);
    }
    // R27a: an older identical foreign command (for example navigation's earlier
    // permission hide) does not make our own response copy ambiguous, even when
    // the copy is addressed to that foreign sender.
    {
        Core c(cfg); c.setLink(true,0x2006,0); c.setHost(0x102,0);
        nbt::most::View nav={}; nav.fblock=kFBlock; nav.inst=kInst;
        nav.src=0x2021; nav.dst=0x102; nav.fkt=kSetVisibility; nav.op=nbt::most::kOpStartResultAck;
        std::vector<uint8_t> hide=setVisibility(0x23,false);
        nav.data=&hide[0]; nav.len=hide.size();
        c.onMessage(nav,10);
        assert(c.takeover(ElemScale,12) != 0);
        nbt::most::Msg m;
        assert(sendGroupCall(c,kSetVisibility,setVisibility(0x23,false),20,m));
        deliverDirect(c,m,21);
        LoopWire cp(0x0102,0x2021,m.fkt,nbt::most::kOpResultAck,hide);
        c.onMessage(cp.v,22);
        assert(c.stats().copies==0);
        assert((c.snapshot(22).blockedMask & ElemScale)==0);
        assert(!c.fieldState(0x23).indirectBlocked);
        nbt::most::Msg sm;
        assert(sendGroupCall(c,kSetFillColor,setFillColor(0x23,5),23,sm));
        deliverDirect(c,sm,24,true,0x2021);
        assert(c.stats().copies==2);
        assert((c.snapshot(26).blockedMask & ElemScale)==0);
    }
    // R27b: two candidate recipients for one operation never confirm the route,
    // and even a later proven route does not reclassify the ambiguous candidate.
    {
        Core c(cfg); c.setLink(true,0x2006,0); c.setHost(0x102,0);
        assert(c.takeover(ElemType|ElemScale|ElemSign,1) != 0);
        nbt::most::Msg p;
        assert(sendGroupCall(c,kTextareaSetText,setText(0x1a,"PEER"),10,p));
        std::vector<uint8_t> norm=responsePayload(p.fkt,p.data);
        LoopWire c1(0x0102,0x2033,p.fkt,nbt::most::kOpResultAck,norm);
        LoopWire c2(0x0102,0x2034,p.fkt,nbt::most::kOpResultAck,norm);
        c.onMessage(c1.v,11);
        c.onMessage(c2.v,12);
        assert(c.stats().copies==0);
        assert(c.snapshot(12).blockedMask & ElemType);
        deliverDirect(c,p,13);                     // direct ACK cannot decide the copy
        assert(c.stats().copies==0);
        assert(c.snapshot(13).blockedMask & ElemType);
        nbt::most::Msg sc1;
        assert(sendGroupCall(c,kSetFillColor,setFillColor(0x23,1),14,sc1));
        deliverDirect(c,sc1,15,true,0x2033);       // one clean pair only
        assert(c.stats().copies==0);
        assert(c.snapshot(16).blockedMask & ElemType);
        nbt::most::Msg sg;
        assert(sendGroupCall(c,kSetVisibility,setVisibility(0x18,true),16,sg));
        deliverDirect(c,sg,17,true,0x2033);        // second pair proves peer route
        assert(c.stats().copies==2);               // scale and sign only, not the ambiguous text
        assert(c.snapshot(18).indirectBlockedMask & ElemType);
        assert(c.snapshot(18).blockedMask & ElemType);
    }
    // R28: our own ACK never clears an independent foreign indirect reason;
    // two reasons are removed independently, timers do not clear them, and an
    // independent group keeps updating.
    {
        Core c(cfg); c.setLink(true,0x2006,0); c.setHost(0x102,0);
        assert(c.takeover(ElemType|ElemScale,1) != 0);
        nbt::most::Msg m;
        assert(sendGroupCall(c,kTextareaSetText,setText(0x1a,"TEST"),10,m));
        std::vector<uint8_t> otherText=responsePayload(kTextareaSetText,setText(0x1a,"OTHER"));
        LoopWire other(0x0102,0x2077,kTextareaSetText,nbt::most::kOpResultAck,otherText);
        c.onMessage(other.v,11);
        assert(c.snapshot(11).blockedMask & ElemType);
        assert(c.fieldState(0x1a).indirectBlocked);
        deliverDirect(c,m,12);
        assert(c.snapshot(12).blockedMask & ElemType);
        assert(c.fieldState(0x1a).indirectBlocked);
        Batch write("write"); write.add(kTextareaSetText,setText(0x1a,"NEXT"));
        assert(c.submit(write,13)==kNotReady);
        Batch clr("clr"); clr.add(kSetVisibility,setVisibility(0x1a,false));
        uint32_t serial=c.submitRelease(ElemType,clr,14);
        uint8_t res=0; uint32_t amb=0;
        assert(c.releaseResult(serial,res,amb) && res==kClearQueueEmpty);
        // Independent scale updates are not blocked.
        nbt::most::Msg sm;
        assert(sendGroupCall(c,kSetFillColor,setFillColor(0x23,6),15,sm));
        assert(c.fieldState(0x23).owner==kOwnerSpeedCam && c.fieldState(0x23).stage==kStageSent);
        assert((c.snapshot(15).blockedMask & ElemScale)==0);
        deliverDirect(c,sm,16);
        assert(c.fieldState(0x23).stage==kStageAck);
        // Second independent indirect reason for the text group: a pending copy
        // of our own TEST operation to an unproven recipient.
        std::vector<uint8_t> norm=responsePayload(m.fkt,m.data);
        LoopWire copyTest(0x0102,0x2088,m.fkt,nbt::most::kOpResultAck,norm);
        c.onMessage(copyTest.v,17);
        assert(c.snapshot(17).blockedMask & ElemType);
        // A proven copy event is removed alone; the foreign OTHER reason stays.
        nbt::most::Msg sm2;
        assert(sendGroupCall(c,kSetFillColor,setFillColor(0x23,7),18,sm2));
        deliverDirect(c,sm2,19,true,0x2088);       // direct at 19, copy at 20
        assert(c.stats().copies==2);                // TEST and scale copies reclassified
        assert(c.snapshot(20).blockedMask & ElemType);
        assert(c.submit(write,21)==kNotReady);
        // Timeout/pause expiry and a new local generation do not clear it either.
        c.tick(21+cfg.replyMs+1000);
        assert(c.status()==kReady);
        assert(c.snapshot(21+cfg.replyMs+1000).blockedMask & ElemType);
        assert(c.submit(write,21+cfg.replyMs+1001)==kNotReady);
        // A verified new state for 0x1A clears the remaining indirect reason.
        nbt::most::View nav={}; nav.fblock=kFBlock; nav.inst=kInst;
        nav.src=0x2021; nav.dst=0x102; nav.fkt=kSetVisibility; nav.op=nbt::most::kOpStartResultAck;
        std::vector<uint8_t> hide=setVisibility(0x1a,false); nav.data=&hide[0]; nav.len=hide.size();
        const uint32_t navAt=21+cfg.replyMs+1002;
        c.onMessage(nav,navAt);
        assert((c.snapshot(navAt).indirectBlockedMask & ElemType)==0);
        assert(!c.fieldState(0x1a).indirectBlocked);
        // The foreign write also revokes ownership for this group with the usual
        // short conflict backoff; that expires on its own.
        assert((c.snapshot(navAt+300).blockedMask & ElemType)==0);
    }
    // Long-running indirect-event table: 1000 block/unblock cycles must reuse
    // inactive slots and never poison later verified navigation updates.
    {
        Core c(cfg); c.setLink(true,0x2006,0); c.setHost(0x102,0);
        uint32_t now = 100;
        nbt::most::View nav={}; nav.fblock=kFBlock; nav.inst=kInst;
        nav.src=0x2021; nav.dst=0x102; nav.fkt=kSetVisibility; nav.op=nbt::most::kOpStartResultAck;
        std::vector<uint8_t> hide=setVisibility(0x1a,false);
        nav.data=&hide[0]; nav.len=hide.size();
        for (int i = 0; i < 1000; ++i) {
            std::vector<uint8_t> other=responsePayload(kTextareaSetText,setText(0x1a,"OTHER"));
            LoopWire w(0x0102,0x2077,kTextareaSetText,nbt::most::kOpResultAck,other);
            c.onMessage(w.v,now);
            assert(c.snapshot(now).indirectBlockedMask & ElemType);
            assert(c.fieldState(0x1a).indirectBlocked);
            c.onMessage(nav,now+10);
            assert((c.snapshot(now+10).indirectBlockedMask & ElemType)==0);
            assert(!c.fieldState(0x1a).indirectBlocked);
            now += 20;
        }
        puts("  indirect event table 1000 cycles OK");
    }
    // Long-running copy candidate table: 1000 provisional copies cleared by new
    // navigation state must reuse inactive slots; route proof still works after.
    {
        Core c(cfg); c.setLink(true,0x2006,0); c.setHost(0x102,0);
        uint32_t now = 100;
        assert(c.takeover(ElemScale,1) != 0);
        nbt::most::View nav={}; nav.fblock=kFBlock; nav.inst=kInst;
        nav.src=0x2021; nav.dst=0x102; nav.fkt=kSetVisibility; nav.op=nbt::most::kOpStartResultAck;
        std::vector<uint8_t> hide=setVisibility(0x1a,false);
        nav.data=&hide[0]; nav.len=hide.size();
        c.onMessage(nav,now);
        now += 10;
        assert(c.status()==kReady);
        for (int i = 0; i < 1000; ++i) {
            nbt::most::Msg m;
            assert(sendGroupCall(c,kTextareaSetText,setText(0x1a,"X"),now,m));
            std::vector<uint8_t> norm=responsePayload(m.fkt,m.data);
            LoopWire cp(0x0102,0x2033,m.fkt,nbt::most::kOpResultAck,norm);
            c.onMessage(cp.v,now+1);
            assert(c.stats().copies==0);
            assert((c.snapshot(now+1).blockedMask & ElemType)==0);
            c.onMessage(nav,now+2);              // clears the provisional event/candidate
            LoopWire ack(0x0102,0x2006,m.fkt,nbt::most::kOpResultAck,norm);
            c.onMessage(ack.v,now+3);
            assert(c.status()==kReady);
            assert((c.snapshot(now+3).indirectBlockedMask & ElemType)==0);
            now += 20;
        }
        // The table can still store and confirm two fresh pairs.
        nbt::most::Msg m1,m2;
        assert(sendGroupCall(c,kTextareaSetText,setText(0x1a,"A"),now,m1));
        deliverDirect(c,m1,now+1,true,0x2033);
        assert(c.stats().copies==0);
        assert(sendGroupCall(c,kTextareaSetText,setText(0x1a,"B"),now+10,m2));
        deliverDirect(c,m2,now+11,true,0x2033);
        assert(c.stats().copies==2);
        assert((c.snapshot(now+12).blockedMask & ElemType)==0);
        puts("  copy candidate table 1000 cycles OK");
    }
    // Active blocking events are capped at 64 and never evicted by provisional
    // copy proofs; capacity overflow protects the new group instead.
    {
        Core c(cfg); c.setLink(true,0x2006,0); c.setHost(0x102,0);
        uint32_t now=100;
        std::vector<uint8_t> otherText=responsePayload(kTextareaSetText,setText(0x1a,"OTHER"));
        for (int i=0;i<63;++i) {
            LoopWire w(0x0102,0x2077,kTextareaSetText,nbt::most::kOpResultAck,otherText);
            c.onMessage(w.v,now);
        }
        std::vector<uint8_t> scaleResp=responsePayload(kSetFillColor,setFillColor(0x23,5));
        LoopWire sw(0x0102,0x2077,kSetFillColor,nbt::most::kOpResultAck,scaleResp);
        c.onMessage(sw.v,now);
        assert(c.snapshot(now).indirectBlockedMask == (ElemType|ElemScale));
        // Provisional copy proof for an unaffected sign group must not evict
        // any active blocking event; it is dropped when the table is full.
        assert(c.takeover(ElemSign,now+1) != 0);
        nbt::most::Msg sm;
        assert(sendGroupCall(c,kSetVisibility,setVisibility(0x18,true),now+2,sm));
        deliverDirect(c,sm,now+3);
        std::vector<uint8_t> norm=responsePayload(sm.fkt,sm.data);
        LoopWire cp(0x0102,0x2033,sm.fkt,nbt::most::kOpResultAck,norm);
        c.onMessage(cp.v,now+4);
        assert(c.stats().copies==0);
        assert((c.snapshot(now+4).indirectBlockedMask & ElemSign)==0);
        assert(c.snapshot(now+4).indirectBlockedMask == (ElemType|ElemScale));
        // A new blocking event when all 64 are blocking protects its group
        // persistently; clearing another handle still keeps the active scale one.
        LoopWire signResp(0x0102,0x2077,kSetVisibility,nbt::most::kOpResultAck,setVisibility(0x18,false));
        c.onMessage(signResp.v,now+5);
        assert(c.snapshot(now+5).indirectBlockedMask & ElemSign);
        nbt::most::View nav={}; nav.fblock=kFBlock; nav.inst=kInst;
        nav.src=0x2021; nav.dst=0x102; nav.fkt=kSetVisibility; nav.op=nbt::most::kOpStartResultAck;
        std::vector<uint8_t> hide=setVisibility(0x1a,false);
        nav.data=&hide[0]; nav.len=hide.size();
        c.onMessage(nav,now+10);
        assert((c.snapshot(now+10).indirectBlockedMask & ElemType)==0);
        assert(c.snapshot(now+10).indirectBlockedMask & ElemScale);
        assert(c.snapshot(now+10).indirectBlockedMask & ElemSign);
        puts("  indirect event cap/protection OK");
    }
    // R32/R33: 64 ambiguous keys keep the table full; a repeat does not use a
    // slot; the 65th sets a group overflow block that stops repeats and false
    // ACK. Connection change clears the block after rights are restored.
    {
        Core c(cfg); c.setLink(true,0x2006,0); c.setHost(0x102,0);
        uint32_t now=100;
        assert(c.takeover(ElemScale,now)!=0);
        Batch own("own"); own.add(kSetFillColor,setFillColor(0x23,199));
        assert(c.submit(own,now)==kQueued);
        nbt::most::Msg om; assert(c.next(now,om));
        nbt::most::Msg oa=om; oa.src=c.selfAddress(); assert(c.sendAllowed(oa,now));
        deliverDirect(c,om,now+1);
        now+=10;
        // Two identical release calls time out: the duplicate key uses one slot.
        Batch rel("rel");
        rel.add(kSetFillColor,setFillColor(0x23,200));
        rel.add(kSetFillColor,setFillColor(0x23,200));
        uint32_t relSerial=c.submitRelease(ElemScale,rel,now);
        nbt::most::Msg r1,r2;
        assert(c.next(now,r1) && c.next(now,r2));
        nbt::most::Msg ra1=r1, ra2=r2;
        ra1.src=c.selfAddress(); ra2.src=c.selfAddress();
        assert(c.sendAllowed(ra1,now) && c.sendAllowed(ra2,now));
        c.tick(now+700);
        uint8_t rres=0; uint32_t ramb=0;
        assert(c.releaseResult(relSerial,rres,ramb));
        assert(rres==kClearTimeout);
        assert(c.status()==kReady);
        assert(c.stats().ambiguousOverflow==0);
        assert(c.snapshot(now+700).overflowMask==0);
        now+=800;
        auto loseOne = [&](int color) {
            if (c.status()==kFailed) c.reset(now);
            assert(c.takeover(ElemScale,now)!=0);
            Batch b("loss"); b.add(kSetFillColor,setFillColor(0x23,(uint8_t)color));
            assert(c.submit(b,now)==kQueued);
            nbt::most::Msg m; assert(c.next(now,m));
            nbt::most::Msg a=m; a.src=c.selfAddress(); assert(c.sendAllowed(a,now));
            now += cfg.replyMs;
            c.tick(now);
            assert(c.status()==kFailed);
            c.reset(now);
            now += 10;
        };
        for (int i=0;i<62;++i) loseOne(i);
        assert(c.stats().ambiguousOverflow==0);      // 63 keys: duplicate + 62
        assert(c.snapshot(now).overflowMask==0);
        loseOne(62);                                 // 64 keys, table exactly full
        assert(c.stats().ambiguousOverflow==0);
        assert(c.snapshot(now).overflowMask==0);
        // First, last and duplicate release keys stay blocked after dropped_ expires.
        now += cfg.replyMs * 2;
        LoopWire stray(0x0102,0x2006,kSetVisibility,nbt::most::kOpResultAck,setVisibility(0x23,true));
        c.onMessage(stray.v,now);
        assert(c.status()==kReady);
        Batch first("first"); first.add(kSetFillColor,setFillColor(0x23,0));
        assert(c.submit(first,now)==kNotReady);
        Batch last("last"); last.add(kSetFillColor,setFillColor(0x23,62));
        assert(c.submit(last,now)==kNotReady);
        Batch dup("dup"); dup.add(kSetFillColor,setFillColor(0x23,200));
        assert(c.submit(dup,now)==kNotReady);
        loseOne(63);                   // 65th unique key overflows the table
        assert(c.stats().ambiguousOverflow>0);
        assert(c.snapshot(now).overflowMask & ElemScale);
        Batch again("again"); again.add(kSetFillColor,setFillColor(0x23,64));
        assert(c.submit(again,now)==kNotReady);
        uint32_t beforeAmbig=c.stats().ambiguous;
        std::vector<uint8_t> latePayload=setFillColor(0x23,63);
        LoopWire lateAck(0x0102,0x2006,kSetFillColor,nbt::most::kOpResultAck,latePayload);
        c.onMessage(lateAck.v,now+1);
        assert(c.stats().ambiguous>beforeAmbig);
        assert(c.fieldState(0x23).stage!=kStageAck);
        // Proven boundary + restored permission allows a new operation.
        c.setLink(false,0,now+5);
        c.setLink(true,0x2006,now+5);
        assert(c.takeover(ElemScale,now+6)!=0);
        assert(c.snapshot(now+6).overflowMask==0);
        Batch fresh("fresh"); fresh.add(kSetFillColor,setFillColor(0x23,64));
        assert(c.submit(fresh,now+6)==kQueued);
    }
    // R34: the 5000 ms ownership reset starts at the last mandatory ACK of the
    // first fully confirmed graphics update, not at the preparation ACK.
    {
        auto runBranch = [&](uint32_t conflictAt, uint32_t expectedWait) {
            Core c(cfg); c.setLink(true,0x2006,0); c.setHost(0x102,0);
            assert(c.takeover(ElemScale,10)==ElemScale);
            nbt::most::View nav={}; nav.fblock=kFBlock; nav.inst=kInst;
            nav.src=0x2021; nav.dst=0x102; nav.fkt=kSetVisibility; nav.op=nbt::most::kOpStartResultAck;
            std::vector<uint8_t> on=setVisibility(0x23,true);
            nav.data=&on[0]; nav.len=on.size();
            c.onMessage(nav,100);                    // conflict 1: wait 300
            c.tick(400);
            assert(c.takeover(ElemScale,400)==ElemScale);
            Batch scale("scale");
            std::vector<Point> pts; pts.push_back(shapes::pt(0,0)); pts.push_back(shapes::pt(10,0)); pts.push_back(shapes::pt(0,10));
            scale.add(kAddPolygon,addPolygon(0x23,0,kPolygon,pts));
            scale.add(kSwitchVisibility,switchVisibility(0x23,0x24));
            assert(c.submit(scale,450)==kQueued);
            nbt::most::Msg prep, sw;
            assert(c.next(450,prep));
            assert(prep.fkt==kAddPolygon);
            nbt::most::Msg pa=prep; pa.src=c.selfAddress(); assert(c.sendAllowed(pa,490));
            std::vector<uint8_t> pp=responsePayload(prep.fkt,prep.data);
            LoopWire prepAck(0x0102,0x2006,prep.fkt,nbt::most::kOpResultAck,pp);
            c.onMessage(prepAck.v,500);             // preparation ACK only
            assert(c.next(550,sw));
            assert(sw.fkt==kSwitchVisibility);
            nbt::most::Msg sa=sw; sa.src=c.selfAddress(); assert(c.sendAllowed(sa,590));
            std::vector<uint8_t> sp=responsePayload(sw.fkt,sw.data);
            LoopWire swAck(0x0102,0x2006,sw.fkt,nbt::most::kOpResultAck,sp);
            c.onMessage(swAck.v,600);               // full update confirmed at T=600
            c.tick(conflictAt);
            nav.data=&on[0]; nav.len=on.size();
            c.onMessage(nav,conflictAt);
            assert(c.takeover(ElemScale,conflictAt+expectedWait-1)==0);
            c.tick(conflictAt+expectedWait);
            assert(c.takeover(ElemScale,conflictAt+expectedWait)==ElemScale);
        };
        runBranch(600+4999, 600);
        runBranch(600+5000, 300);
    }
    printf("6WB OK calls=%u bitmap=%u\n",maxCalls,maxBitmap);
}
