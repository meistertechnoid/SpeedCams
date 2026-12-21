// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Pure 6WB camera type text window: full names, timing and width padding.
#include "cluster/6wb/6wb_camera_text.hpp"
#include "camera_kinds.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

using nbt::hudterm::wb::CameraTypeText;

static std::string trimRight(std::string s) {
    while (!s.empty() && s[s.size() - 1] == ' ') s.resize(s.size() - 1);
    return s;
}

static bool utf8Prefix(const std::string& text, const std::string& part) {
    return part.size() <= text.size() && text.compare(0, part.size(), part) == 0;
}

static bool utf8Suffix(const std::string& text, const std::string& part) {
    return part.size() <= text.size() && text.compare(text.size() - part.size(), part.size(), part) == 0;
}

int main() {
    const char* fullC = nbt::cameras::kindRu(42);
    const std::string full(fullC);
    assert(std::strcmp(fullC, "Камера съезда с участка ограничения средней скорости") == 0);
    assert(full.size() <= 255);

    // Scrolling off: the full name is sent unchanged at any time.
    CameraTypeText off;
    assert(off.view(full, false, 0.0) == full);
    assert(off.view(full, false, 100.0) == full);

    // Names that fit the 192-unit field do not need scrolling and are returned in full.
    CameraTypeText shortText;
    const char* fixed = "Камера";
    assert(shortText.view(fixed, true, 0.0) == fixed);
    assert(!shortText.needsScroll());

    // Long names scroll: first window starts at the beginning, stays for 1.5 s,
    // then advances every 0.5 s and eventually shows the end of the full name.
    CameraTypeText scroll;
    const std::string first = trimRight(scroll.view(full, true, 10.0));
    assert(scroll.needsScroll());
    assert(!first.empty() && first.size() < full.size());
    assert(utf8Prefix(full, first));
    assert(scroll.view(full, true, 11.49) == scroll.view(full, true, 10.0));
    const std::string next = trimRight(scroll.view(full, true, 11.5));
    assert(next != first && !next.empty());
    assert(full.find(next) != std::string::npos);

    bool sawLater = false, sawEnd = false;
    size_t width = 0;
    for (int step = 0; step <= 160; ++step) {
        const double t = 10.0 + step * 0.5;
        const std::string raw = scroll.view(full, true, t);
        const std::string shown = trimRight(raw);
        assert(!shown.empty() && full.find(shown) != std::string::npos);
        if (shown != first) sawLater = true;
        if (utf8Suffix(full, shown)) sawEnd = true;
        // The actual text is measured with the native 6WB advance model;
        // trailing spaces only pad it up to 192 units.
        width = 0;
        for (size_t i = 0; i < shown.size();) {
            const unsigned char lead = (unsigned char)shown[i];
            const size_t bytes = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : 3;
            unsigned cp = bytes == 1 ? lead : bytes == 2 ? (lead & 0x1Fu) : (lead & 0x0Fu);
            for (size_t k = 1; k < bytes; ++k) cp = (cp << 6) | ((unsigned char)shown[i + k] & 0x3Fu);
            width += nbt::hudterm::wb::nativeStreetAdvance(cp, bytes == 4 ? 2 : 1);
            i += bytes;
        }
        assert(width <= nbt::hudterm::wb::NativeStreetWidth);
    }
    assert(sawLater && sawEnd);
    (void)width;

    // Switching scrolling off restores the full name; switching it back resets
    // to the first window.
    assert(scroll.view(full, false, 200.0) == full);
    const std::string again = trimRight(scroll.view(full, true, 201.0));
    assert(again == first);

    // Empty clears the window.
    assert(scroll.view("", true, 202.0).empty());
    puts("test_camera_text OK");
    return 0;
}
