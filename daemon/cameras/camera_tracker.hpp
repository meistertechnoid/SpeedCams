// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once
#include "camera_database.hpp"
#include <pthread.h>
#include <stdint.h>
#include <vector>
namespace nbt { namespace cameras {
class Tracker {
    struct Passed {unsigned id; double until,lat,lon;} passed_[32];
    unsigned cursor_;
    Fix anchor_;
    Alert previous_;
    std::vector<Target> nearby_;
    int heading_;
    const char* reason_;
    int course_, delta_;
    double along_, across_;
public:
    Tracker() : cursor_(0), heading_(-1), reason_("no-match"), course_(-1), delta_(-1), along_(0), across_(0) {for(int i=0;i<32;++i) passed_[i].until=-1;}
    const char* reason() const { return reason_; }
    const std::vector<Target>& nearby() const { return nearby_; }
    void logEnd(unsigned id, int range, double age, bool reloaded) const;
    Alert update(const Database&, const Fix&, double now, int range,unsigned filter=FilterAll);
};
} }
