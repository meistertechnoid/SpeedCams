// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#include "camera_tracker.hpp"

#include <algorithm>
#include <cmath>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

namespace nbt { namespace cameras {
namespace {

double radians(double deg) { return deg * 0.017453292519943295; }
double eastMetres(const Fix& f, double lon, double scale) {
    double delta = lon - f.lon;
    if (delta > 180) delta -= 360;
    if (delta < -180) delta += 360;
    return delta * scale;
}
bool beforeLatitude(const Camera& c, double lat) { return c.lat < lat; }
// OpenSpeedcam bearings face approaching traffic. / Азимут OpenSpeedcam направлен навстречу потоку.
int courseDelta(int direction, int course) {
    const int d = std::abs((direction + 180) % 360 - course);
    return std::min(d,360-d);
}
bool matches(const Camera& c, int course, int tolerance) {
    if (!c.dirType) return true;
    const int diff = courseDelta(c.direction,course);
    return diff <= tolerance || (c.dirType == 2 && 180-diff <= tolerance);
}
struct Candidate { const Camera* camera; double along, across, radial, angle; };
bool beforeDistance(const Candidate& a, const Candidate& b) { return a.radial < b.radial; }
}

// Record the rejected tracked point, not the last candidate scanned.
// Сохраняем причину для сопровождаемой камеры, а не для последней точки поиска.
void Tracker::logEnd(unsigned id, int range, double age, bool reloaded) const {
    printf("[Camera] ended idx=%u reason=%s heading=%d delta=%d along=%.1f lateral=%.1f range=%d gps_age=%.2f\n",
           id,reloaded ? "database-reloaded" : reason_,course_,delta_,along_,across_,range,age);
}

Alert Tracker::update(const Database& db, const Fix& fix, double now, int range,unsigned filter) {
    nearby_.clear();
    if (fix.time < 0 || now-fix.time > 3.5 || range <= 0) {
        previous_=Alert(); anchor_=Fix(); heading_=-1;
        reason_ = range <= 0 ? "disabled" : fix.time < 0 ? "no-gps" : "stale-gps";
        return previous_;
    }
    const double scale = 111195 * std::cos(radians(fix.lat));
    if (anchor_.time < 0) anchor_ = fix;
    const double dx = eastMetres(anchor_, fix.lon, scale), dy = (fix.lat-anchor_.lat)*111195;
    if (dx*dx + dy*dy >= 144) {
        heading_ = (int(std::floor(std::atan2(dx,dy)*57.29577951308232+0.5))+360)%360;
        anchor_ = fix;
    }
    const int course = fix.bearing >= 0 ? fix.bearing % 360 : heading_;
    Alert selected;
    course_ = course;
    delta_ = -1;
    along_ = across_ = 0;
    reason_ = "outside-search-area";
    if (course < 0) { reason_ = "no-heading"; previous_ = selected; return selected; }
    // Six camera-filter checkboxes: no bits means no cameras; all bits means all.
    if (filter == 0u) { reason_ = "filtered"; previous_ = Alert(); return previous_; }
    const double sn = std::sin(radians(course)), cs = std::cos(radians(course));
    // The radar field always covers 1000 m; the configured range still governs
    // the warning target selection and its distance. / Поле всегда на 1000 м.
    const int scanRange = range > 1000 ? range : 1000;
    const double span = (scanRange+100)/111195.0;
    const std::vector<Camera>& list = db.records();
    double nearest = range+1, lateral = 0;
    int mode = 0, direction = 0;
    bool haveHeld = false;
    std::vector<Candidate> candidates;
    for (std::vector<Camera>::const_iterator it = std::lower_bound(list.begin(),list.end(),fix.lat-span,beforeLatitude);
         it != list.end() && it->lat <= fix.lat+span; ++it) {
        const Camera& c = *it;
        if (!kindMatchesFilter(c.type,filter)) continue;
        const double east = eastMetres(fix, c.lon, scale);
        if(std::fabs(east)>scanRange+100) continue;
        const double north = (c.lat-fix.lat)*111195;
        const double along = east*sn + north*cs, right = east*cs - north*sn;
        const double across = std::fabs(right);
        const bool held = previous_.active() && previous_.id == c.id;
        if (!held && !matches(c,course,50)) continue;
        int delta = -1;
        if (held) {
            delta = c.dirType ? courseDelta(c.direction,course) : -1;
            if (c.dirType == 2) delta = std::min(delta,180-delta);
            if (delta > 70) { reason_ = "heading"; continue; }
        }
        bool blocked=false;
        if (!held) {
            for(int i=0;i<32;++i) {
                Passed &p=passed_[i];
                if(p.until<=now || p.id!=c.id) continue;
                const double x=eastMetres(fix,p.lon,scale),y=(p.lat-fix.lat)*111195;
                if(x*x+y*y<90000) blocked=true;
            }
            if(blocked) continue;
        }
        // All cameras in the forward semicircle within 1000 m, independent of
        // the narrow warning corridor. / Все камеры в полукруге до 1000 м.
        if (along >= -1e-6) {
            const double radial = std::sqrt(along*along + right*right);
            if (radial <= 1000.0 + 1e-6) {
                Candidate cand;
                cand.camera = &c; cand.along = along; cand.across = across;
                cand.radial = radial;
                cand.angle = std::atan2(right, along) * 57.29577951308232;
                candidates.push_back(cand);
            }
        }
        if (held) {
            along_ = along;
            across_ = across;
            delta_ = delta;
            if (along > range) { reason_ = "out-of-range"; continue; }
            if (across > 100) { reason_ = "lateral"; continue; }
            if (along < -50) {
                reason_="passed";
                Passed &p=passed_[cursor_++%32];
                p.id=c.id; p.until=now+60; p.lat=c.lat; p.lon=c.lon;
                continue;
            }
            reason_ = "held";
            haveHeld = true;
            nearest = along; lateral = across;
            mode = c.dirType; direction = c.direction;
            selected.id = c.id; selected.limit = c.limit; selected.type = c.type; selected.range = range;
            selected.metres = std::max(0,int(along+0.5));
        } else {
            if (haveHeld) continue;
            if (along > range || across > 60 || along <= 0 ||
                across > along*0.577350269) continue;
            if (along >= nearest) continue;
            nearest = along; lateral = across;
            mode = c.dirType; direction = c.direction;
            selected.id = c.id; selected.limit = c.limit; selected.type = c.type; selected.range = range;
            selected.metres = std::max(0,int(along+0.5));
        }
    }
    std::sort(candidates.begin(),candidates.end(),beforeDistance);
    for (size_t i=0;i<candidates.size();++i) {
        const Candidate& cand = candidates[i];
        const Camera& c = *cand.camera;
        const int metres = std::max(0,int(cand.along+0.5));
        const int distance = std::max(0,int(cand.radial+0.5));
        int angle = int(std::floor(cand.angle+0.5));
        if (angle < -90) angle = -90;
        if (angle > 90) angle = 90;
        bool merged=false;
        if(!nearby_.empty() && kindIsRedLightGroup(c.type)) {
            Target& last=nearby_.back();
            if(kindIsRedLightGroup(last.type) && std::abs(last.metres-metres)<=35 &&
               std::abs(last.distance-distance)<=35) {
                last.group++;
                if(c.limit!=last.limit && last.limit2==0) last.limit2=c.limit;
                if(c.id==selected.id) last.current=true;
                merged=true;
            }
        }
        if(merged) continue;
        Target t;
        t.id=c.id; t.type=c.type; t.metres=metres; t.limit=c.limit;
        t.distance=distance; t.angle=angle;
        t.group=1; t.limit2=0; t.rear=false; t.current=(c.id==selected.id);
        nearby_.push_back(t);
    }
    if(selected.active()) {
        size_t current=0;
        while(current<nearby_.size() && !nearby_[current].current) ++current;
        if(current<nearby_.size() && current>0)
            std::rotate(nearby_.begin(),nearby_.begin()+current,nearby_.begin()+current+1);
        else if(current==nearby_.size()) {
            Target t;
            t.id=selected.id; t.type=selected.type; t.metres=selected.metres; t.limit=selected.limit;
            t.distance=selected.metres; t.angle=0;
            t.current=true; t.rear=selected.rear;
            nearby_.insert(nearby_.begin(),t);
        }
    }
    if (selected.active() && (!previous_.active() || previous_.id != selected.id))
        printf("[Camera] matched idx=%u type=%d speed=%d dirtype=%d direction=%d heading=%d reverse=%d delta=%d distance=%d lateral=%.1f range=%d\n",
               selected.id,selected.type,selected.limit,mode,direction,course,mode ? (direction+180)%360 : -1,
               mode ? courseDelta(direction,course) : -1,selected.metres,lateral,range);
    previous_ = selected;
    return selected;
}

} }
