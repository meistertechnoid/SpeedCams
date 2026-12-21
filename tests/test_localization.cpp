// Host tests for UTF-8 -> UTF-16 conversion and runtime localization helpers.
#include "utf8.hpp"
#include "localization.hpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main() {
    unsigned short out[32];
    // ASCII and Cyrillic (2-byte UTF-8).
    assert(utf8::toUtf16("SpeedCam", out, 32) == 8 && out[0] == 'S' && out[7] == 'm');
    assert(utf8::toUtf16("Привет", out, 32) == 6);
    assert(out[0] == 0x041F && out[5] == 0x0442 && out[6] == 0);
    // 2-byte symbols used by the current UI.
    assert(utf8::toUtf16("60°", out, 32) == 3 && out[2] == 0x00B0);
    assert(utf8::toUtf16("км/ч", out, 32) == 4);
    // 3-byte symbols must no longer be dropped: em dash, ellipsis, arrow.
    assert(utf8::toUtf16("—", out, 32) == 1 && out[0] == 0x2014);
    assert(utf8::toUtf16("…", out, 32) == 1 && out[0] == 0x2026);
    assert(utf8::toUtf16("→", out, 32) == 1 && out[0] == 0x2192);
    assert(utf8::toUtf16("A—B…C→D", out, 32) == 7 &&
           out[1] == 0x2014 && out[3] == 0x2026 && out[5] == 0x2192);
    // 4-byte UTF-8 becomes a surrogate pair.
    assert(utf8::toUtf16("😀", out, 32) == 2 && out[0] == 0xD83D && out[1] == 0xDE00 && out[2] == 0);
    // Truncation never overflows and still terminates.
    assert(utf8::toUtf16("abcd", out, 3) == 2 && out[2] == 0);
    assert(utf8::toUtf16("a😀b", out, 3) == 1 && out[1] == 0);
    // Invalid bytes become replacement characters instead of corrupting output.
    const char bad[] = { (char)0x80, (char)0xC0, (char)0xAF, 0 };
    assert(utf8::toUtf16(bad, out, 32) == 2 && out[0] == 0xFFFD && out[1] == 0xFFFD);

    // Language selection and translation helper.
    loc::set(loc::RU);
    assert(strcmp(loc::tr("ru", "en", "de"), "ru") == 0);
    loc::set(loc::EN);
    assert(strcmp(loc::tr("ru", "en", "de"), "en") == 0);
    loc::set(loc::DE);
    assert(strcmp(loc::tr("ru", "en", "de"), "de") == 0);
    assert(loc::fromCode("en_GB.UTF-8") == loc::EN);
    assert(loc::fromCode("de_DE") == loc::DE);
    assert(loc::fromCode("ru_RU") == loc::RU);
    assert(loc::fromCode("C") == loc::RU);
    assert(loc::fromCode(NULL) == loc::RU);
    loc::set(loc::RU);
    puts("test_localization OK");
    return 0;
}
