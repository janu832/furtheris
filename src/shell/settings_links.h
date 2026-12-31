// Which part of our system settings has what a link to those of Windows opens.
#pragma once
#include "../core/base.h"

namespace settings_links {

inline constexpr PCWSTR kApp = L"windows.immersivecontrolpanel_cw5n1h2txyewy";

// The number of a page (see System::Page), kAny for the settings themselves,
// or kNone for what only Windows has.
inline constexpr int kAny = -1, kNone = -2;

inline int PageOf(const std::wstring& target) {
    constexpr std::wstring_view scheme = L"ms-settings:";
    if (_wcsnicmp(target.c_str(), scheme.data(), scheme.size()) != 0) {
        return StrStrIW(target.c_str(), kApp) ? kAny : kNone;
    }
    const std::wstring page = target.substr(scheme.size());
    static const std::pair<PCWSTR, int> pages[] = {
        {L"", kAny}, {L"network", 0}, {L"network-status", 0}, {L"network-wifi", 21}, {L"network-ethernet", 0}, {L"bluetooth", 1}, {L"notifications", 2},
        {L"sound", 3}, {L"powersleep", 4}, {L"about", 5}, {L"easeofaccess", 6}, {L"personalization", 7}, {L"personalization-colors", 7}, {L"colors", 7},
        {L"display", 9}, {L"personalization-background", 10}, {L"mousetouchpad", 11}, {L"keyboard", 12}, {L"dateandtime", 13}, {L"appsfeatures", 14},
        {L"startupapps", 15}, {L"storagesense", 16}, {L"windowsupdate", 17}, {L"privacy", 18}, {L"signinoptions", 19}, {L"yourinfo", 19},
        {L"quiethours", 23}, {L"focus", 23}, {L"lockscreen", 24}, {L"otherusers", 25}, {L"devices-touchpad", 26}, {L"printers", 27}, {L"regionlanguage", 28}, {L"regionformatting", 28},
        {L"network-vpn", 32}, {L"network-proxy", 33}, {L"network-mobilehotspot", 34}, {L"fonts", 35}, {L"personalization-start", 36}, {L"defaultapps", 37}, {L"typing", 39}, {L"clipboard", 39},
        {L"easeofaccess-closedcaptioning", 40}, {L"nightlight", 42}, {L"multitasking", 43}, {L"gaming-gamemode", 44}, {L"privacy-webcam", 18}, {L"privacy-microphone", 18}, {L"privacy-location", 18},
        {L"windowsupdate-history", 41}};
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
    if (page == 21) {
        return names[0];
    }
    return page >= 0 && page < (int)std::size(names) ? names[page] : nullptr;
}

}  // namespace settings_links
