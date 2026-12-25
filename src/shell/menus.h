// What's in menus: entries, and the ones read from other apps.
#pragma once
#include <functional>

#include "../core/base.h"

struct MenuEntry {
    std::wstring text;
    std::wstring hint;
    std::function<void()> action;
    std::function<std::vector<MenuEntry>()> children;  // Opens instead of an action.
    bool enabled = true, checked = false, separator = false;
    // For a slider: 0..1.
    std::function<float()> value;
    std::function<void(float)> change;

    static MenuEntry Line() {
        MenuEntry e;
        e.separator = true;
        return e;
    }
};

using MenuEntries = std::vector<MenuEntry>;

struct MenuTitle {
    std::wstring text;
    std::function<MenuEntries()> build;
};

// "&Plik\tCtrl+O" -> "Plik" and "Ctrl+O".
inline void SplitMenuText(const std::wstring& raw, std::wstring& text, std::wstring& hint) {
    text.clear(), hint.clear();
    std::wstring* out = &text;
    for (size_t i = 0; i < raw.size(); i++) {
        if (raw[i] == L'\t') {
            out = &hint;
        } else if (raw[i] == L'&' && i + 1 < raw.size()) {
            *out += raw[++i] == L'&' ? L"&" : std::wstring(1, raw[i]);
        } else if (raw[i] != L'&') {
            *out += raw[i];
        }
    }
}

// Our own apps don't show their menu, but have it here.
inline constexpr WCHAR kMenuProperty[] = L"FurtherisMenu";

namespace appmenu {

inline MenuEntries Read(HWND window, HMENU menu, int depth);

inline bool Item(HMENU menu, int i, MENUITEMINFOW& info, std::wstring& text) {
    WCHAR buffer[256] = L"";
    info = {};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_STRING | MIIM_SUBMENU | MIIM_ID | MIIM_STATE | MIIM_FTYPE;
    info.dwTypeData = buffer;
    info.cch = ARRAYSIZE(buffer);
    if (!GetMenuItemInfoW(menu, i, TRUE, &info)) {
        return false;
    }
    text = buffer;
    return true;
}

// Apps fill some menus only when they open, so they're told that they do.
inline void Prepare(HWND window, HMENU menu, int position) {
    DWORD_PTR result;
    SendMessageTimeoutW(window, WM_INITMENUPOPUP, (WPARAM)menu, MAKELPARAM(position, 0), SMTO_ABORTIFHUNG, 200, &result);
}

inline MenuEntries Read(HWND window, HMENU menu, int depth) {
    MenuEntries entries;
    const int count = GetMenuItemCount(menu);
    for (int i = 0; i < count && i < 60; i++) {
        MENUITEMINFOW info;
        std::wstring raw;
        if (!Item(menu, i, info, raw)) {
            continue;
        }
        MenuEntry e;
        if (info.fType & MFT_SEPARATOR) {
            if (!entries.empty() && !entries.back().separator) {
                entries.push_back(MenuEntry::Line());
            }
            continue;
        }
        SplitMenuText(raw, e.text, e.hint);
        if (e.text.empty()) {
            continue;  // Drawn by the app itself.
        }
        e.enabled = !(info.fState & (MFS_DISABLED | MFS_GRAYED));
        e.checked = (info.fState & MFS_CHECKED) != 0;
        if (info.hSubMenu && depth < 4) {
            HMENU sub = info.hSubMenu;
            e.children = [window, sub, i, depth] {
                Prepare(window, sub, i);
                return Read(window, sub, depth + 1);
            };
        } else {
            const UINT id = info.wID;
            e.action = [window, id] { PostMessageW(window, WM_COMMAND, id, 0); };
        }
        entries.push_back(std::move(e));
    }
    while (!entries.empty() && entries.back().separator) {
        entries.pop_back();
    }
    return entries;
}

// The menus of a classic app. Newer apps don't have any that can be read.
inline std::vector<MenuTitle> Titles(HWND window) {
    std::vector<MenuTitle> titles;
    if (!window || (GetWindowLongW(window, GWL_STYLE) & WS_CHILD)) {
        return titles;
    }
    HMENU menu = (HMENU)GetPropW(window, kMenuProperty);
    if (!menu) {
        menu = GetMenu(window);
    }
    if (!menu || !IsMenu(menu)) {
        return titles;
    }
    MENUINFO style{};
    style.cbSize = sizeof(style);
    style.fMask = MIM_STYLE;
    if (GetMenuInfo(menu, &style) && (style.dwStyle & MNS_NOTIFYBYPOS)) {
        return titles;  // Works in another way, and is very rare.
    }
    const int count = GetMenuItemCount(menu);
    for (int i = 0; i < count && titles.size() < 12; i++) {
        MENUITEMINFOW info;
        std::wstring raw, text, hint;
        if (!Item(menu, i, info, raw) || !info.hSubMenu) {
            continue;
        }
        SplitMenuText(raw, text, hint);
        if (text.empty()) {
            continue;
        }
        HMENU sub = info.hSubMenu;
        titles.push_back({text, [window, menu, sub, i] {
                              DWORD_PTR result;
                              SendMessageTimeoutW(window, WM_INITMENU, (WPARAM)menu, 0, SMTO_ABORTIFHUNG, 200, &result);
                              Prepare(window, sub, i);
                              return Read(window, sub, 0);
                          }});
    }
    return titles;
}

}  // namespace appmenu
