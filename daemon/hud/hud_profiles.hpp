// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Hardware-independent profile tables for 6WA cluster output and HUD projection.
#pragma once
#include "cluster/hudterm.hpp"
#include "../../rhmiapp/hud_status.hpp"
#include "../../rhmiapp/display.hpp"
#include <stdint.h>

namespace hud {

using namespace nbt::hudterm;

struct Rect {
    int16_t x0, y0, x1, y1;
};
inline Rect rect(int16_t x0, int16_t y0, int16_t x1, int16_t y1) { Rect r; r.x0=x0; r.y0=y0; r.x1=x1; r.y1=y1; return r; }

struct Profile {
    int id;
    const char* name;
    uint8_t instance;        // MOST HUDTerminal instance (0 = 82/00, 2 = 82/02)
    uint16_t frame;          // panel/container
    uint16_t street;         // street/type text handle (0 = absent)
    uint16_t distance;       // distance text handle
    uint16_t unit;           // unit text handle (0 = distance text includes unit)
    uint16_t bufA, bufB;     // double-buffered picture; bufB visible at rest
    uint16_t scaleHandle;    // optional native potentiometer/bar (0 = none)
    bool singlePicture;      // draw on bufB only
    bool panelBeforeText;    // show panel before setting/clearing text
    bool hasType;            // short type can be written to street handle
    bool hasScale;           // scale element is supported
    Rect canvas;             // drawable area, inclusive
    Rect glyph;              // picture box, inclusive
    uint8_t fill;            // primary palette index
    uint8_t dim;             // secondary palette index
    uint8_t accent;          // accent palette index
    uint16_t measureHandle;  // ImageGetSize handle
};

// Profile ids match hudstatus::Profile.
inline const Profile& profile(int id) {
    static const Profile profiles[] = {
        {hudstatus::ProfileNone, "none", 0, 0,0,0,0,0,0,0,false,false,false,false,{0,0,-1,-1},{0,0,-1,-1},4,3,2,0},
        // C6WB is drawn by the existing daemon/cluster.hpp driver; this entry is metadata only.
        {hudstatus::Profile6WB, "6wb", 0, 0x17, 0x1a, 0x1b, 0x1c, 0x1f, 0x20, 0x23, false,false,true,true,{0,0,220,157},{0,0,220,157},4,3,11,0x1f},
        // 6WA F20/F30 base (roles 1..6), geometry fitted by fitMeasured().
        {hudstatus::Profile6WA_F20F30, "6wa-f20f30", 0, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0, false,false,true,false,{0,0,198,128},{70,20,170,120},4,3,7,0x05},
        // F15 6WA layout (verified on the F15 vehicle).
        {hudstatus::Profile6WA_F15, "6wa-f15", 0, 0x01, 0x0c, 0x10, 0x0d, 0x04, 0x05, 0x13, true,true,true,true,{35,20,136,110},{35,20,136,110},4,3,7,0x05},
        // Shared 82/00 HUD F20/F30 using 6WA role map.
        {hudstatus::Profile82_00_F20F30_6WA, "hud-f20f30-6wa", 0, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0, false,true,true,false,{0,0,125,76},{37,23,82,68},4,3,7,0x05},
        // Shared 82/00 HUD F20/F30 using 6WB handles (projection only).
        {hudstatus::Profile82_00_F20F30_6WB, "hud-f20f30-6wb", 0, 0x17, 0x1a, 0x1b, 0x1c, 0x1f, 0x20, 0, false,true,true,false,{0,0,125,76},{37,23,82,68},4,3,11,0x1f},
        // Separate 82/02 HUD (F10/F11, F34 340i): container 0x17, 120x72 picture, texts 0x1A/0x1B.
        {hudstatus::Profile82_02_HUD, "hud-82-02", 2, 0x17, 0x1a, 0x1b, 0, 0x1f, 0x20, 0, false,true,true,false,{0,0,119,71},{25,12,95,62},4,3,5,0x1f},
        // F15 HUD on shared 82/00 (projection only).
        {hudstatus::Profile82_00_F15, "hud-f15", 0, 0x01, 0x0c, 0x10, 0x0d, 0x04, 0x05, 0x13, true,true,true,true,{35,20,136,110},{35,20,136,110},4,3,7,0x05},
    };
    const unsigned count = sizeof(profiles) / sizeof(profiles[0]);
    for (unsigned i = 0; i < count; ++i)
        if (profiles[i].id == id) return profiles[i];
    return profiles[0];
}

// Fit F20/F30/HUD geometry to a measured surface. Other profiles keep their
// verified boxes except that a positive measured 82/02 canvas becomes the box.
inline Profile fittedProfile(int id, int w, int h) {
    Profile p = profile(id);
    if (w <= 0 || h <= 0) return p;
    if (id == hudstatus::Profile6WA_F20F30 || id == hudstatus::Profile82_00_F20F30_6WA ||
        id == hudstatus::Profile82_00_F20F30_6WB) {
        p.canvas = rect(0, 0, (int16_t)(w - 1), (int16_t)(h - 1));
        if (w == 176 && h == 126) p.glyph = rect(52, 38, 115, 111);
        else if (w == 126 && h == 77) p.glyph = rect(37, 23, 82, 68);
        else if (w == 199 && h == 129) p.glyph = rect(70, 20, 170, 120);
        else {
            // Proportional fit of the F30 box for other compact sizes.
            int x0 = (int)(((long)w * 37 + 63) / 126);
            int x1 = (int)(((long)w * 82 + 63) / 126);
            int y0 = (int)(((long)h * 23 + 38) / 77);
            int y1 = (int)(((long)h * 68 + 38) / 77);
            if (x1 >= w) x1 = w - 1;
            if (y1 >= h) y1 = h - 1;
            if (x0 < 0) x0 = 0;
            if (y0 < 0) y0 = 0;
            p.glyph = rect((int16_t)x0, (int16_t)y0, (int16_t)x1, (int16_t)y1);
        }
    } else if (id == hudstatus::Profile82_02_HUD) {
        p.canvas = rect(0, 0, (int16_t)(w - 1), (int16_t)(h - 1));
        // Keep a small margin; scale the nominal 70x50 box to the measured buffer.
        int bw = w * 70 / 120, bh = h * 50 / 72;
        int x0 = (w - bw) / 2, y0 = (h - bh) / 2;
        p.glyph = rect((int16_t)x0, (int16_t)y0, (int16_t)(x0 + bw - 1), (int16_t)(y0 + bh - 1));
    }
    return p;
}

inline HandleSet handlesOf(const Profile& p) {
    HandleSet h;
    const uint16_t list[] = {p.frame, p.street, p.distance, p.unit, p.bufA, p.bufB, p.scaleHandle};
    for (unsigned i = 0; i < sizeof(list) / sizeof(list[0]); ++i)
        if (list[i]) h.allow(list[i]);
    return h;
}

inline Config configFor(const Profile& p) {
    Config c;
    c.handles = handlesOf(p);
    c.instance = p.instance;
    c.navFrame = p.frame ? (int)p.frame : -1;
    c.navQuietMs = 5000;
    c.copyMs = 1500;
    c.replyMs = 10000;
    c.maxInFlight = 8;
    c.maxBatch = 128;
    c.measureHandle = p.measureHandle;
    c.measureForms = true;
    c.nativeBars = false;
    c.traceProjection = (p.id == hudstatus::Profile82_02_HUD ||
                         p.id == hudstatus::Profile82_00_F20F30_6WB);
    return c;
}

inline bool is6WBProfile(int id) { return id == hudstatus::Profile6WB; }
inline bool isClusterProfile(int id) {
    return id == hudstatus::Profile6WA_F20F30 || id == hudstatus::Profile6WA_F15;
}
inline bool isProjectionProfile(int id) {
    return id == hudstatus::Profile82_00_F20F30_6WA || id == hudstatus::Profile82_00_F20F30_6WB ||
           id == hudstatus::Profile82_02_HUD || id == hudstatus::Profile82_00_F15;
}

} // namespace hud
