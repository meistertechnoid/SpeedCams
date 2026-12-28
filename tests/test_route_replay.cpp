// Host replay of time-stamped GPS routes through the real camera detector.
#include "cameras/camera_tracker.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using namespace nbt::cameras;

struct Point { double t, lat, lon; int bearing; };

static std::vector<Point> loadRoute(const char *path) {
    FILE *f = fopen(path, "r");
    assert(f);
    char line[256];
    std::vector<Point> out;
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        Point p;
        if (sscanf(line, "%lf,%lf,%lf,%d", &p.t, &p.lat, &p.lon, &p.bearing) == 4)
            out.push_back(p);
    }
    fclose(f);
    assert(!out.empty());
    return out;
}

static Fix fixAt(const Point &p) {
    Fix f;
    f.time = p.t; f.lat = p.lat; f.lon = p.lon; f.bearing = p.bearing;
    return f;
}

static std::vector<unsigned> alertSequence(Tracker &tracker, const Database &db,
                                           const std::vector<Point> &route,
                                           unsigned filter, double timeOffset = 0.0) {
    std::vector<unsigned> seq;
    for (size_t i = 0; i < route.size(); ++i) {
        Point p = route[i];
        p.t += timeOffset;
        Alert a = tracker.update(db, fixAt(p), p.t, 1000, filter);
        if (a.active() && (seq.empty() || seq.back() != a.id)) seq.push_back(a.id);
    }
    return seq;
}

static std::vector<unsigned> alertSequence(const Database &db, const std::vector<Point> &route,
                                           unsigned filter, double timeOffset = 0.0) {
    Tracker tracker;
    return alertSequence(tracker, db, route, filter, timeOffset);
}

int main() {
    // Mixed-camera route: types, filters, intersection grouping and no invented limits.
    Database mixed;
    assert(mixed.reload("tests/routes/mixed_cameras.txt") && mixed.records().size() == 9);
    const std::vector<Point> route = loadRoute("tests/routes/mixed_route.csv");
    const std::vector<unsigned> all = alertSequence(mixed, route, FilterAll);
    // 202 and 204 lie behind the still-held previous target when it clears; 204
    // is also part of the 203 red-light group, so it stays in nearby() only.
    const unsigned expectedAll[] = {201, 203, 205, 206, 207, 208, 209};
    assert(all.size() == sizeof(expectedAll) / sizeof(expectedAll[0]));
    for (size_t i = 0; i < all.size(); ++i) assert(all[i] == expectedAll[i]);

    // Mobile camera 206 has no limit: alert must not invent one.
    {
        Tracker t;
        bool mobileSeen = false, groupedSeen = false;
        for (size_t i = 0; i < route.size(); ++i) {
            const Fix f = fixAt(route[i]);
            const Alert a = t.update(mixed, f, f.time, 1000, FilterAll);
            if (a.active() && a.id == 206) { assert(a.limit == 0 && a.type == 5); mobileSeen = true; }
            if (a.active() && a.id == 203) {
                const std::vector<Target> &near = t.nearby();
                for (size_t k = 0; k < near.size(); ++k)
                    if (near[k].id == 203 && near[k].group == 2 && near[k].limit2 == 40) groupedSeen = true;
            }
        }
        assert(mobileSeen && groupedSeen);
    }
    {
        const std::vector<unsigned> fixed = alertSequence(mixed, route, FilterStationary);
        assert(fixed.size() == 1 && fixed[0] == 201);
        const std::vector<unsigned> other = alertSequence(mixed, route, FilterOtherDanger);
        assert(other.size() == 1 && other[0] == 202);
        const std::vector<unsigned> dps = alertSequence(mixed, route, FilterDpsPost);
        assert(dps.empty());
        const std::vector<unsigned> red = alertSequence(mixed, route, FilterRedLight);
        assert(red.size() == 1 && red[0] == 203);
        const std::vector<unsigned> section = alertSequence(mixed, route, FilterSection);
        assert(section.size() == 1 && section[0] == 205);
        const std::vector<unsigned> mobile = alertSequence(mixed, route, FilterMobile);
        assert(mobile.size() == 1 && mobile[0] == 206);
        const std::vector<unsigned> average = alertSequence(mixed, route, FilterAverage);
        assert(average.size() == 3 && average[0] == 207 && average[1] == 208 && average[2] == 209);
    }

    // Average-speed records stay point alerts with their recorded limits (41/42/43),
    // without calculating section average speed (owner decision).
    {
        Tracker t;
        for (size_t i = 0; i < route.size(); ++i) {
            const Fix f = fixAt(route[i]);
            const Alert a = t.update(mixed, f, f.time, 1000, FilterAverage);
            if (!a.active()) continue;
            if (a.id == 207) { assert(a.type == 41 && a.limit == 80); }
            if (a.id == 208) { assert(a.type == 42 && a.limit == 60); }
            if (a.id == 209) { assert(a.type == 43 && a.limit == 70); }
        }
    }

    // Stale GPS clears an active warning after 3.5 s without a fresh position.
    {
        Tracker stale;
        const Fix oldFix = fixAt(route[0]);
        assert(stale.update(mixed, oldFix, oldFix.time, 1000, FilterStationary).id == 201);
        assert(!stale.update(mixed, oldFix, oldFix.time + 4.0, 1000, FilterStationary).active());
        assert(!strcmp(stale.reason(), "stale-gps"));
    }

    // Repeat pass inside the 60 s pass memory is ignored on the same tracker;
    // after 60 s the same tracker/database triggers again.
    {
        Tracker memory;
        double passTime = -1.0;
        for (size_t i = 0; i < route.size(); ++i) {
            const Fix f = fixAt(route[i]);
            const Alert a = memory.update(mixed, f, f.time, 1000, FilterStationary);
            if (a.active()) assert(a.id == 201);
            else if (!strcmp(memory.reason(), "passed") && passTime < 0) passTime = f.time;
        }
        assert(passTime > 0);
        const std::vector<unsigned> blocked =
            alertSequence(memory, mixed, route, FilterStationary, passTime + 5.0);
        assert(blocked.empty());
        const std::vector<unsigned> again =
            alertSequence(memory, mixed, route, FilterStationary, passTime + 65.0);
        assert(again.size() == 1 && again[0] == 201);
    }

    // Opposite direction on the same road never matches the one-direction camera.
    {
        std::vector<Point> west;
        for (size_t i = 0; i < route.size(); ++i) {
            Point p = route[route.size() - 1 - i];
            p.t = route[i].t;
            p.bearing = 270;
            west.push_back(p);
        }
        assert(alertSequence(mixed, west, FilterOtherDanger).empty());
    }

    puts("test_route_replay OK");
    return 0;
}
