// Which part of our system settings has what a link to those of Windows opens.
#pragma once
#include "../core/base.h"

namespace settings_links {

inline constexpr PCWSTR kApp = L"windows.immersivecontrolpanel_cw5n1h2txyewy";

// The number of a page (see System::Page), kAny for the settings themselves,
// or kNone for what only Windows has.
inline constexpr int kAny = -1, kNone = -2;

inline int PageOf(const std::wstring& target) {
    if (StrStrIW(target.c_str(), kApp)) {
        return kAny;
    }
    constexpr std::wstring_view scheme = L"ms-settings:";
    if (_wcsnicmp(target.c_str(), scheme.data(), scheme.size()) != 0) {
        return kNone;
    }
    const std::wstring page = target.substr(scheme.size());
    static const std::pair<PCWSTR, int> pages[] = {
        {L"", kAny}, {L"network", 0}, {L"network-status", 0}, {L"network-wifi", 0}, {L"network-ethernet", 0}, {L"bluetooth", 1}, {L"notifications", 2},
        {L"sound", 3}, {L"powersleep", 4}, {L"about", 5}, {L"easeofaccess", 6}, {L"personalization", 7}, {L"personalization-colors", 7}, {L"colors", 7},
        {L"display", 9}, {L"personalization-background", 10}, {L"mousetouchpad", 11}, {L"typing", 12}, {L"dateandtime", 13}, {L"appsfeatures", 14},
        {L"startupapps", 15}, {L"storagesense", 16}, {L"windowsupdate", 17}, {L"privacy", 18}, {L"signinoptions", 19}, {L"yourinfo", 19}};
    for (auto& [name, number] : pages) {
        if (_wcsicmp(page.c_str(), name) == 0) {
            return number;
        }
    }
    return kNone;
}

// What its icon is called in icon_set.h, or null.
inline PCWSTR IconOf(const std::wstring& target) {
    static constexpr PCWSTR names[] = {L"wifi", L"bluetooth", L"notifications", L"sound", L"battery", L"about", L"accessibility", L"appearance", L"dock", L"displays",
                                       L"wallpaper", L"mouse", L"keyboard", L"clock", L"apps", L"launchpad", L"disk", L"update", L"privacy"};
    const int page = PageOf(target);
    return page >= 0 && page < (int)std::size(names) ? names[page] : nullptr;
}

}  // namespace settings_links
