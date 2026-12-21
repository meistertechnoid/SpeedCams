// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Camera type text for 6WB field 0x1A. The full name is sent when scrolling
// is off; with scrolling on, a sliding window over the full name is padded to
// the native field width so the cluster scrolls instead of recentering every step.
#pragma once
#include "cluster/6wb/6wb_street.hpp"
#include <string>

namespace nbt { namespace hudterm { namespace wb {

class CameraTypeText {
public:
    CameraTypeText()
        : window_(NativeStreetWidth, 1.5, 0.5, nativeStreetAdvance) {}

    std::string view(const char* full, bool scroll, double nowSeconds) {
        if (!full || !*full) {
            window_.view("", false, nowSeconds);
            return std::string();
        }
        if (!scroll) {
            // Keep text/start state in sync while scrolling is disabled.
            window_.view(full, false, nowSeconds);
            return std::string(full);
        }
        size_t used = 0;
        std::string out = window_.view(full, true, nowSeconds, &used);
        if (window_.needsScroll()) {
            const size_t pad = nativeStreetPadding(used, true, false);
            out.append(pad, ' ');
        }
        return out;
    }

    std::string view(const std::string& full, bool scroll, double nowSeconds) {
        return view(full.c_str(), scroll, nowSeconds);
    }

    void reset() { window_.reset(); }
    bool needsScroll() const { return window_.needsScroll(); }

private:
    nbt::TextWindow window_;
};

} } }
