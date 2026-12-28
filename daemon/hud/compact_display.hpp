// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Compact 6WA cluster and HUD projection driver. Draws one compact warning
// (sign/icon + distance + optional scale and short type) into a profile's
// own handles and clears only those handles.
#pragma once
#include "hud_profiles.hpp"
#include "cluster/hud_terminal.hpp"
#include "cluster/6wb/6wb_camera_sign.hpp"
#include "cluster/6wb/6wb_camera_picture.hpp"
#include "../cameras/camera_types.hpp"
#include <stdio.h>
#include <string.h>

namespace hud {

using nbt::cameras::Alert;

class CompactDisplay {
    Port* port_;
    Profile profile_;
    bool active_;
    bool dirty_;
    uint16_t shownBuf_;
    bool graphicShown_;
    uint32_t lastKey_;
    static const uint32_t kNoKey_ = 0xffffffffu;

    static uint32_t alertKey(const Alert& a, unsigned mask, const Profile& p) {
        uint32_t h = 2166136261u;
        const int vals[] = {a.type, a.metres, a.limit, a.range, a.rear ? 1 : 0, (int)mask,
                            p.id, p.frame, p.bufA, p.bufB, p.street, p.distance, p.unit};
        for (unsigned i = 0; i < sizeof(vals) / sizeof(vals[0]); ++i) {
            uint32_t v = (uint32_t)vals[i];
            h = (h ^ (v & 0xffu)) * 16777619u;
            h = (h ^ ((v >> 8) & 0xffu)) * 16777619u;
        }
        return h ? h : 1u;
    }

    bool submit(const Batch& b) {
        if (!port_ || b.calls.empty()) return true;
        const SubmitResult r = port_->submit(b);
        return r == kQueued || r == kMerged || r == kReplaced;
    }

    static void visible(Batch& b, uint16_t h, bool on) {
        if (h) b.add(kSetVisibility, setVisibility(h, on));
    }

    static void addPicture(Batch& b, uint16_t buf, const Picture& src, const Rect& dst, uint8_t fallback) {
        if (src.empty()) return;
        int minx = 32767, miny = 32767, maxx = -32768, maxy = -32768;
        for (size_t i = 0; i < src.size(); ++i)
            for (size_t j = 0; j < src[i].poly.pts.size(); ++j) {
                const Point& p = src[i].poly.pts[j];
                if (p.x < minx) minx = p.x;
                if (p.x > maxx) maxx = p.x;
                if (p.y < miny) miny = p.y;
                if (p.y > maxy) maxy = p.y;
            }
        const int sw = maxx - minx, sh = maxy - miny;
        const int dw = dst.x1 - dst.x0, dh = dst.y1 - dst.y0;
        if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return;
        uint16_t index = 0;
        int lastColour = -1;
        for (size_t i = 0; i < src.size(); ++i) {
            const Item& item = src[i];
            if (item.poly.pts.size() < 3) continue;
            if ((int)item.colour != lastColour) {
                uint8_t colour = item.colour ? item.colour : fallback;
                b.add(kSetFillColor, setFillColor(buf, colour));
                lastColour = item.colour;
            }
            std::vector<Point> pts;
            pts.reserve(item.poly.pts.size());
            for (size_t j = 0; j < item.poly.pts.size(); ++j) {
                const Point& p = item.poly.pts[j];
                int x = dst.x0 + (int)(((long)(p.x - minx) * (dw - 1) + sw / 2) / sw);
                int y = dst.y0 + (int)(((long)(p.y - miny) * (dh - 1) + sh / 2) / sh);
                if (x < dst.x0) x = dst.x0;
                if (x > dst.x1) x = dst.x1;
                if (y < dst.y0) y = dst.y0;
                if (y > dst.y1) y = dst.y1;
                pts.push_back(shapes::pt((int16_t)x, (int16_t)y));
            }
            std::vector<uint8_t> payload = addPolygon(buf, index, kPolygon, pts);
            if (!payload.empty()) {
                b.add(kAddPolygon, payload);
                ++index;
            }
        }
    }

    static void addScale(Batch& b, uint16_t buf, uint16_t& index, const Alert& a, const Rect& r,
                         uint8_t fill, uint8_t dim) {
        const int segments = 5;
        int lit = 0;
        if (a.range > 0 && a.metres > 0) {
            lit = 1 + (a.metres - 1) * segments / a.range;
            if (lit > segments) lit = segments;
        }
        int x0 = r.x0 + 4, x1 = r.x1 - 4;
        int y1 = r.y1 - 3, y0 = y1 - 3;
        if (x1 <= x0 || y0 <= r.y0) return;
        int gap = 2;
        int total = x1 - x0 - gap * (segments - 1);
        if (total <= 0) return;
        int w = total / segments;
        if (w <= 0) return;
        for (int i = 0; i < segments; ++i) {
            int sx0 = x0 + i * (w + gap);
            int sx1 = sx0 + w - 1;
            std::vector<Point> pts;
            pts.push_back(shapes::pt(sx0, y0));
            pts.push_back(shapes::pt(sx1, y0));
            pts.push_back(shapes::pt(sx1, y1));
            pts.push_back(shapes::pt(sx0, y1));
            b.add(kSetFillColor, setFillColor(buf, i < lit ? fill : dim));
            std::vector<uint8_t> payload = addPolygon(buf, index, kPolygon, pts);
            if (!payload.empty()) {
                b.add(kAddPolygon, payload);
                ++index;
            }
        }
    }

    void clearHandles(Batch& b) const {
        const Profile& p = profile_;
        if (p.bufA) { b.add(kRemoveAllItems, removeAllItems(p.bufA)); visible(b, p.bufA, false); }
        if (p.bufB) { b.add(kRemoveAllItems, removeAllItems(p.bufB)); visible(b, p.bufB, false); }
        if (p.street) { b.add(kTextareaSetText, setText(p.street, "")); visible(b, p.street, false); }
        if (p.distance) { b.add(kTextareaSetText, setText(p.distance, "")); visible(b, p.distance, false); }
        if (p.unit) { b.add(kTextareaSetText, setText(p.unit, "")); visible(b, p.unit, false); }
        if (p.frame) visible(b, p.frame, false);
    }

public:
    CompactDisplay() : port_(0), profile_(hud::profile(hudstatus::ProfileNone)), active_(false), dirty_(false),
                       shownBuf_(0), graphicShown_(false), lastKey_(kNoKey_) {}
    CompactDisplay(Port& port, int profileId, int measuredW = 0, int measuredH = 0)
        : port_(&port), profile_(fittedProfile(profileId, measuredW, measuredH)), active_(false),
          dirty_(false), shownBuf_(0), graphicShown_(false), lastKey_(kNoKey_) {}

    void bind(Port& port) { port_ = &port; }
    void setProfile(int profileId, int measuredW = 0, int measuredH = 0) {
        profile_ = fittedProfile(profileId, measuredW, measuredH);
        active_ = false; dirty_ = true; shownBuf_ = 0; graphicShown_ = false; lastKey_ = kNoKey_;
    }
    int profileId() const { return profile_.id; }
    const Profile& profile() const { return profile_; }
    bool active() const { return active_; }

    bool clear() {
        if (!port_ || !active_) { active_ = false; lastKey_ = kNoKey_; return true; }
        Batch b("compact clear", false, kSlotAll);
        clearHandles(b);
        if (!submit(b)) return false;
        active_ = false; dirty_ = false; shownBuf_ = 0; graphicShown_ = false; lastKey_ = kNoKey_;
        return true;
    }

    bool update(const Alert& a, unsigned mask, bool warning) {
        if (!port_) return false;
        const bool active = a.active() && mask != 0;
        if (!active) return clear();
        const uint32_t key = alertKey(a, mask, profile_);
        if (!dirty_ && active_ && key == lastKey_) return true;
        const Profile& p = profile_;
        Batch b("compact", true, kSlotMain);
        if (p.frame) visible(b, p.frame, true);

        const bool wantSign = (mask & display::ElemSign) && a.limit > 0;
        const bool wantIcon = !wantSign && (mask & display::ElemIcon) && a.type > 0;
        const bool wantDistance = (mask & display::ElemDistance) && a.metres >= 0;
        const bool wantScale = (mask & display::ElemScale) && p.hasScale && a.metres > 0 && a.range > 0;
        const bool wantType = (mask & display::ElemType) && p.hasType && p.street && a.type > 0;

        uint16_t buf = p.singlePicture ? p.bufB : (shownBuf_ == p.bufA ? p.bufB : p.bufA);
        if (!buf) buf = p.bufA ? p.bufA : p.bufB;
        bool drawGraphic = wantSign || wantIcon;
        if (buf) {
            b.add(kRemoveAllItems, removeAllItems(buf));
            if (drawGraphic) {
                if (wantSign) {
                    Picture sign = wb::cameraSignPicture(a.limit);
                    addPicture(b, buf, sign, p.glyph, p.fill);
                } else {
                    Picture icon = wb::cameraPicture(a.type, a.rear);
                    addPicture(b, buf, icon, p.glyph, p.fill);
                }
            }
            if (wantScale) {
                // Count existing polygons from the batch calls to keep indices unique.
                uint16_t index = 0;
                for (size_t i = 0; i < b.calls.size(); ++i)
                    if (b.calls[i].fkt == kAddPolygon) ++index;
                addScale(b, buf, index, a, p.canvas, p.fill, p.dim);
            }
            if (p.singlePicture) {
                visible(b, buf, true);
            } else if (shownBuf_ && shownBuf_ != buf) {
                b.add(kSwitchVisibility, switchVisibility(shownBuf_, buf));
            } else {
                if (p.bufA && p.bufA != buf) visible(b, p.bufA, false);
                if (p.bufB && p.bufB != buf) visible(b, p.bufB, false);
                visible(b, buf, true);
            }
        }

        char distance[24] = "";
        char unit[8] = "";
        const char* typeText = "";
        char typeBuf[48] = "";
        if (wantDistance) {
            if (p.unit) {
                snprintf(distance, sizeof(distance), "%d", a.metres);
                snprintf(unit, sizeof(unit), "м");
            } else {
                snprintf(distance, sizeof(distance), "%d м", a.metres);
            }
        }
        if (wantType) {
            const char* kind = nbt::cameras::kindRu(a.type);
            if (kind && *kind) {
                // Short type: keep at most 12 UTF-8 bytes on a codepoint boundary.
                size_t n = strlen(kind);
                if (n > 12) {
                    n = 12;
                    while (n > 0 && ((unsigned char)kind[n] & 0xC0) == 0x80) --n;
                }
                memcpy(typeBuf, kind, n);
                typeBuf[n] = 0;
                typeText = typeBuf;
            }
        }
        if (p.street) {
            b.add(kTextareaSetText, setText(p.street, wantType ? typeText : ""));
            visible(b, p.street, wantType && typeText[0]);
        }
        if (p.distance) {
            b.add(kTextareaSetText, setText(p.distance, wantDistance ? distance : ""));
            visible(b, p.distance, wantDistance && distance[0]);
        }
        if (p.unit) {
            b.add(kTextareaSetText, setText(p.unit, wantDistance ? unit : ""));
            visible(b, p.unit, wantDistance && unit[0]);
        }

        if (!submit(b)) { dirty_ = true; return false; }
        active_ = true; dirty_ = false; lastKey_ = key; shownBuf_ = buf; graphicShown_ = drawGraphic;
        (void)warning;
        return true;
    }
};

} // namespace hud
