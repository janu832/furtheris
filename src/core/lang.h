// Polish is written right in the code. T() gives the English of it when
// Windows isn't in Polish.
#pragma once
#include <unordered_map>

#include "base.h"

inline std::atomic<int> g_language = 0;  // 0 = like Windows, 1 = Polish, 2 = English.

inline bool IsPolish() {
    static const bool windows = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_POLISH;
    const int chosen = g_language;
    return chosen == 1 || (chosen == 0 && windows);
}

#include "english.h"

inline PCWSTR T(PCWSTR polish) {
    if (IsPolish()) {
        return polish;
    }
    static const std::unordered_map<std::wstring_view, PCWSTR> words = [] {
        std::unordered_map<std::wstring_view, PCWSTR> all;
        for (auto& pair : kEnglish) {
            all[pair[0]] = pair[1];
        }
        return all;
    }();
    const auto at = words.find(polish);
    return at == words.end() ? polish : at->second;
}
