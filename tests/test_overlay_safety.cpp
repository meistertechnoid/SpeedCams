// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Host test for the pure overlay-safety helpers and their record format.
#include "overlay_safety.hpp"
#include "cds_parse.hpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main() {
    assert(cds::intField("{\"PDCStatus\":1}", "PDCStatus", -1) == 1);
    assert(cds::intField("{\"PDCStatus\":0}", "PDCStatus", -1) == 0);
    assert(cds::intField("no", "PDCStatus", -1) == -1);
    assert(cds::strField("{\"visibleContext\":681,\"widgetType\":\"LT_ScrollLabel_CCM_Details\",\"menuTitle\":\"Check Control\"}", "widgetType") ==
           "LT_ScrollLabel_CCM_Details");
    assert(cds::callActive("{\"callStatus\":{\"id\":1,\"state\":3}}"));
    assert(!cds::callActive("{\"callStatus\":{\"id\":1,\"state\":0}}"));
    const unsigned short wide[] = {'{', '"', 's', 't', 'a', 't', 'e', '"', ':', '2', '}', 0};
    assert(cds::utf8(wide) == "{\"state\":2}");
    assert(cds::utf8(wide, 4) == "{\"st");

    assert(safety::isCamera(692) && safety::isCamera(1023) && safety::isCamera(835));
    assert(!safety::isCamera(681) && !safety::isCamera(3));
    assert(safety::isCritical(681, "", ""));
    assert(safety::isCritical(1, "LT_ScrollLabel_CCM_Details", ""));
    assert(safety::isCritical(1, "", "Check Control"));
    assert(!safety::isCritical(20, "list", "Media"));
    assert(safety::blockedByContext(692, "GFXIDENTIFIER_INVALID", ""));

    safety::State s = {}; s.gear=3;
    s.stamp = 12345; s.blocked = 1; s.context = 692; s.camera = 1; s.pdc = 0; s.call = 1; s.critical = 0; s.ready = 1;
    char line[160];
    safety::format(line, sizeof(line), s);
    safety::State out;
    unsigned ver = 0;
    assert(safety::parseLine(line, out, ver) && ver == 2 && out.gear==3);
    assert(out.stamp == 12345 && out.blocked == 1 && out.context == 692 && out.camera == 1 &&
           out.pdc == 0 && out.call == 1 && out.critical == 0 && out.ready == 1);
    assert(!safety::parseLine("SCSAFE2 1 0 0 0 0 0 0 1", out, ver));
    assert(!safety::parseLine("SCSAFE1 1 0", out, ver));
    assert(!safety::parseLine("garbage", out, ver));

    char path[128];
    snprintf(path, sizeof(path), "safety-test-%ld.txt", (long)getpid());
    assert(safety::writeFile(path, line));
    assert(safety::readFile(path, out, 12400));
    assert(!safety::readFile(path, out, 12345 + 5000));
    assert(safety::writeFile(path, line));
    assert(safety::readFile(path, out, 12400));
    remove(path);
    puts("test_overlay_safety OK");
    return 0;
}
