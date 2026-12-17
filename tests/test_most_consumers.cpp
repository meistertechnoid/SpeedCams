// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Register the daemon's consumers together: a failed HUD route must not disable car GPS and vice versa.
#include "cluster/hud_terminal.hpp"
#include "car/gps.hpp"
#include "most/client.hpp"
#include "most_fixture.hpp"
#include <assert.h>
#include <stdio.h>

using namespace nbt;

static int fixes, statuses, headings;
static void noopLink(most::LinkState, void*) {}
static void onFix(const LocationFix&, void*) { ++fixes; }
static void onSat(const SatelliteStatus&, void*) { ++statuses; }
static void onHeading(int32_t, void*) { ++headings; }

static void send(uint8_t block, uint8_t inst, uint16_t fkt, const uint8_t* data, size_t len) {
    most::Msg m;
    m.txType = 0; m.varTag = 2; m.varVal = 0; m.dst = 0x5001; m.src = 0x2021;
    m.fblock = block; m.inst = inst; m.fkt = fkt; m.opType = most::kOpStatus; m.hdrTag = 0;
    m.data.assign(data, data + len);
    std::vector<uint8_t> wire = most::buildMessage(m);
    fake_dsi::data(most::kInfoMessage, &wire[0], (uint32_t)wire.size());
}

static void testFullConfiguration() {
    fake_dsi::reset();
    fixes = statuses = headings = 0;
    most::Client c;
    hudterm::Config config;
    hudterm::HudTerminal hud(config);
    car::CarGps gps;
    assert(hud.attach(c));
    assert(gps.attach(c, 0, onFix, onSat, onHeading, NULL, NULL));
    most_fixture::startClient(c);
    // Status 0xC00 receiver=1 means a 3D fix; 0x440 carries a valid position, speed and bearing.
    // Wire layout: [8..9] year 2026, month 1, day 2, 12:30:26 (UTC).
    const uint8_t status[] = {0, 0, 0, 0, 1, 2, 9, 8, 0, 0};
    const uint8_t heading[] = {192, 0, 0, 0, 0, 0, 0};
    const uint8_t fix[] = {0xfc, 0xcc, 0xcc, 0xcd, 0x25, 0x55, 0x55, 0x55, 4, 8, 8, 0x0b, 0xb8, 0x40,
                           0, 10, 0x07, 0xea, 1, 2, 12, 30, 26};
    send(car::kCarStatusFBlock, car::kCarStatusInst, car::kCarStatusFkt, status, sizeof(status));
    send(car::kCarStatusFBlock, car::kCarStatusInst, car::kCarHeadingFkt, heading, sizeof(heading));
    send(car::kCarGpsFBlock, car::kCarGpsInst, car::kCarGpsFkt, fix, sizeof(fix));
    assert(statuses == 1 && headings == 1 && fixes == 1);
    fake_dsi::detach();
}

static void testPartialFailure() {
    fake_dsi::reset();
    fixes = statuses = headings = 0;
    most::Client c;
    // Fill the link-listener table so HudTerminal::attach fails; GPS must still attach and work.
    for (int i = 0; i < most::Client::kMaxLinkListeners; ++i)
        assert(c.addLinkListener(&noopLink, NULL));
    hudterm::Config config;
    hudterm::HudTerminal hud(config);
    car::CarGps gps;
    assert(!hud.attach(c));
    assert(gps.attach(c, 0, onFix, onSat, onHeading, NULL, NULL));
    most_fixture::startClient(c);
    const uint8_t status[] = {0, 0, 0, 0, 1, 2, 9, 8, 0, 0};
    const uint8_t heading[] = {192, 0, 0, 0, 0, 0, 0};
    const uint8_t fix[] = {0xfc, 0xcc, 0xcc, 0xcd, 0x25, 0x55, 0x55, 0x55, 4, 8, 8, 0x0b, 0xb8, 0x40,
                           0, 10, 0x07, 0xea, 1, 2, 12, 30, 26};
    send(car::kCarStatusFBlock, car::kCarStatusInst, car::kCarStatusFkt, status, sizeof(status));
    send(car::kCarStatusFBlock, car::kCarStatusInst, car::kCarHeadingFkt, heading, sizeof(heading));
    send(car::kCarGpsFBlock, car::kCarGpsInst, car::kCarGpsFkt, fix, sizeof(fix));
    assert(statuses == 1 && headings == 1 && fixes == 1);
    fake_dsi::detach();
}

int main() {
    testFullConfiguration();
    testPartialFailure();
    printf("test_most_consumers OK\n");
    return 0;
}
