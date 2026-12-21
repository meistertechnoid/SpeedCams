#pragma once
#include <ctype.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>

// Small interface language registry for dynamic RHMI labels. Static labels are
// selected by HMI from SpeedCam_ALL_Texts.zip; this keeps the runtime strings in
// the same language when the platform exports a locale/environment hint.
namespace loc {
enum Lang { RU, EN, DE };

inline Lang& currentRef() {
    static Lang value = RU;
    return value;
}
inline Lang current() { return currentRef(); }
inline void set(Lang value) { currentRef() = value; }

inline Lang fromCode(const char* code) {
    if (!code) return RU;
    while (*code == ' ' || *code == '\t') ++code;
    const char a = (char)tolower((unsigned char)code[0]);
    const char b = code[0] ? (char)tolower((unsigned char)code[1]) : 0;
    if (a == 'e' && b == 'n') return EN;
    if (a == 'd' && b == 'e') return DE;
    if (a == 'r' && b == 'u') return RU;
    return RU;
}

inline const char* codeName(Lang value) {
    switch (value) {
        case EN: return "en";
        case DE: return "de";
        default: return "ru";
    }
}
inline const char* codeName() { return codeName(current()); }

inline const char* detectSource() {
    static const char* const names[] = {"SPEEDCAM_LANG", "LC_ALL", "LC_MESSAGES", "LANG", "LANGUAGE"};
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        const char* value = getenv(names[i]);
        if (value && *value) {
            set(fromCode(value));
            return names[i];
        }
    }
    const char* localeName = setlocale(LC_ALL, NULL);
    if (localeName && *localeName) {
        set(fromCode(localeName));
        return "locale";
    }
    set(RU);
    return "default";
}

inline Lang detect() {
    detectSource();
    return current();
}

inline const char* tr(const char* ru, const char* en, const char* de) {
    switch (current()) {
        case EN: return en;
        case DE: return de;
        default: return ru;
    }
}
} // namespace loc
