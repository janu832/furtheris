// More of what our settings of Windows read and change, on top of
// system_backend.h: what was only in the settings of Windows before.
// Slow ones say so and are asked on another thread.
#pragma once
#include "../shell/controls.h"
#include "file_ops.h"
#include "settings_admin.h"
#include "system_backend.h"

#include <iwscapi.h>
#include <lmaccess.h>
#include <netfw.h>
#include <ras.h>
#include <raserror.h>
#include <sddl.h>
#include <shobjidl.h>
#include <winspool.h>
#include <wscapi.h>
#include <wuapi.h>

namespace sys {

inline void SetText(HKEY root, PCWSTR key, PCWSTR name, const std::wstring& value) {
    RegSetKeyValueW(root, key, name, REG_SZ, value.c_str(), (DWORD)(value.size() + 1) * sizeof(WCHAR));
}
template <class F>
inline F* ImportNumber(PCWSTR library, WORD number) {
    HMODULE module = LoadLibraryExW(library, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return module ? (F*)(void*)GetProcAddress(module, MAKEINTRESOURCEA(number)) : nullptr;
}
// The names of what is right below a key.
inline std::vector<std::wstring> KeysOf(HKEY root, const std::wstring& path) {
    std::vector<std::wstring> all;
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, path.c_str(), 0, KEY_READ, &key) == ERROR_SUCCESS) {
        WCHAR name[300];
        for (DWORD i = 0, size = 300; RegEnumKeyExW(key, i, name, &size, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS; i++, size = 300) {
            all.push_back(name);
        }
        RegCloseKey(key);
    }
    return all;
}
template <class List, class Name>
inline void SortByName(List& list, Name name) {
    std::stable_sort(list.begin(), list.end(), [&](const auto& a, const auto& b) {
        return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE | SORT_DIGITSASNUMBERS, name(a).c_str(), -1, name(b).c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN;
    });
}
// Out of sight. Returns whether it went well. Slow.
inline bool RunQuietly(std::wstring line, DWORD patience = 60000) {
    STARTUPINFOW start{};
    start.cb = sizeof(start);
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &info)) {
        return false;
    }
    DWORD code = 1;
    if (WaitForSingleObject(info.hProcess, patience) == WAIT_OBJECT_0) {
        GetExitCodeProcess(info.hProcess, &code);
    }
    CloseHandle(info.hThread);
    CloseHandle(info.hProcess);
    return code == 0;
}
inline std::wstring SystemFile(PCWSTR name) {
    WCHAR folder[MAX_PATH] = L"";
    GetSystemDirectoryW(folder, MAX_PATH);
    return std::wstring(folder) + L"\\" + name;
}
// A text inside of a command for PowerShell. Empty if it can't be one.
inline std::wstring Quoted(const std::wstring& text) {
    std::wstring out = L"'";
    for (wchar_t c : text) {
        if (c == L'"' || c == L'\\' || c < 32 || (c >= 0x2018 && c <= 0x201F)) {  // It takes the round ones for ends too.
            return L"";
        }
        out += c == L'\'' ? L"''" : std::wstring(1, c);
    }
    return out + L"'";
}
inline bool PowerShell(const std::wstring& command) {
    return RunQuietly(L"\"" + SystemFile(L"WindowsPowerShell\\v1.0\\powershell.exe") + L"\" -NoProfile -NonInteractive -Command \"$ErrorActionPreference='Stop'; " + command + L"\"");
}

// ---- Apps by what Windows calls them ----

inline constexpr wchar_t kAppsFolder[] = L"shell:AppsFolder\\";

inline std::wstring NameOfApp(const std::wstring& id) {
    ComPtr<IShellItem> item;
    PWSTR text = nullptr;
    std::wstring name;
    if (SUCCEEDED(SHCreateItemFromParsingName((kAppsFolder + id).c_str(), nullptr, IID_PPV_ARGS(&item))) && SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &text)) && text) {
        name = text;
    }
    CoTaskMemFree(text);
    for (HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) {
        if (name.empty()) {
            WCHAR plain[256] = L"";
            const std::wstring raw = Text(root, (L"Software\\Classes\\AppUserModelId\\" + id).c_str(), L"DisplayName");
            name = raw.starts_with(L"@") ? (SUCCEEDED(SHLoadIndirectString(raw.c_str(), plain, ARRAYSIZE(plain), nullptr)) ? plain : L"") : raw;
        }
    }
    return name;
}
// The name in a program itself, or that of its file.
inline std::wstring NameOfProgram(const std::wstring& path) {
    ComPtr<IShellItem2> item;
    PWSTR text = nullptr;
    std::wstring name;
    static const PROPERTYKEY description{{0x0CEF7D53, 0xFA64, 0x11D1, {0xA2, 0x03, 0x00, 0x00, 0xF8, 0x1F, 0xED, 0xEE}}, 3};
    if (SUCCEEDED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item))) && SUCCEEDED(item->GetString(description, &text)) && text) {
        name = text;
    }
    CoTaskMemFree(text);
    if (name.empty()) {
        name = path.substr(path.find_last_of(L'\\') + 1);
        if (const size_t dot = name.rfind(L'.'); dot != std::wstring::npos && dot) {
            name.resize(dot);
        }
    }
    return name;
}

struct StoreApp {
    std::wstring name, id, family;
};
// Those that came as a package, once each. Slow.
inline std::vector<StoreApp> StoreApps() {
    std::vector<StoreApp> list;
    std::set<std::wstring> seen;
    ComPtr<IShellItem> folder, item;
    ComPtr<IEnumShellItems> all;
    if (FAILED(SHCreateItemFromParsingName(L"shell:AppsFolder", nullptr, IID_PPV_ARGS(&folder))) || FAILED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&all)))) {
        return list;
    }
    while (list.size() < 1000 && all->Next(1, item.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
        PWSTR id = nullptr, name = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &id)) && id && SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &name)) && name) {
            StoreApp app{name, id, L""};
            if (const size_t mark = app.id.find(L'!'); mark != std::wstring::npos) {
                app.family = app.id.substr(0, mark);
                if (seen.insert(app.family).second) {
                    list.push_back(app);
                }
            }
        }
        CoTaskMemFree(id);
        CoTaskMemFree(name);
    }
    SortByName(list, [](auto& a) { return a.name; });
    return list;
}
inline std::wstring PackageOf(const std::wstring& family) {
    using Find = LONG WINAPI(PCWSTR, UINT32*, PWSTR*, UINT32*, WCHAR*);
    auto find = Import<Find>(L"kernel32.dll", "GetPackagesByPackageFamily");
    UINT32 count = 0, length = 0;
    if (!find || find(family.c_str(), &count, nullptr, &length, nullptr) != ERROR_INSUFFICIENT_BUFFER || !count) {
        return L"";
    }
    std::vector<PWSTR> names(count);
    std::vector<WCHAR> text(length);
    return find(family.c_str(), &count, names.data(), &length, text.data()) == ERROR_SUCCESS && count ? names[0] : L"";
}
// Only for this user, like the settings of Windows do it. Slow.
inline bool RemoveStoreApp(const StoreApp& app) {
    const std::wstring package = Quoted(PackageOf(app.family));
    return package.size() > 2 && PowerShell(L"Remove-AppxPackage -Package " + package);
}

// What opens a kind of file or address now.
inline std::wstring OpenedBy(PCWSTR kind) {
    WCHAR name[260] = L"";
    DWORD size = ARRAYSIZE(name);
    return SUCCEEDED(AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_FRIENDLYAPPNAME, kind, nullptr, name, &size)) ? name : L"";
}
// Windows keeps this choice from programs, also from us. This is its own small
// window with a list, for just this kind.
inline void ChooseWhatOpens(HWND window, PCWSTR extension) {
    const std::wstring file = std::wstring(L"x") + extension;
    OPENASINFO info{file.c_str(), nullptr, (OPEN_AS_INFO_FLAGS)(OAIF_ALLOW_REGISTRATION | OAIF_REGISTER_EXT | OAIF_FORCE_REGISTRATION)};
    SHOpenWithDialog(window, &info);
}

// ---- Notifications ----

inline constexpr PCWSTR kNotes = L"Software\\Microsoft\\Windows\\CurrentVersion\\Notifications\\Settings";

struct Notifier {
    std::wstring id, name;
};
// Apps that have shown something or were set up. Slow.
inline std::vector<Notifier> Notifiers() {
    std::vector<Notifier> list;
    for (auto& id : KeysOf(HKEY_CURRENT_USER, kNotes)) {
        if (std::wstring name = NameOfApp(id); !name.empty()) {
            list.push_back({id, std::move(name)});
        }
    }
    SortByName(list, [](auto& a) { return a.name; });
    return list;
}
// What isn't there is on.
inline bool IsNoteOn(const std::wstring& id, PCWSTR what) { return Number(HKEY_CURRENT_USER, (std::wstring(kNotes) + L"\\" + id).c_str(), what, 1) != 0; }
inline void SetNote(const std::wstring& id, PCWSTR what, bool on) { SetNumber(HKEY_CURRENT_USER, (std::wstring(kNotes) + L"\\" + id).c_str(), what, on); }
inline bool HasNoteSound(const std::wstring& id) {
    WCHAR text[300] = L"x";
    DWORD size = sizeof(text);
    return RegGetValueW(HKEY_CURRENT_USER, (std::wstring(kNotes) + L"\\" + id).c_str(), L"SoundFile", RRF_RT_REG_SZ, nullptr, text, &size) != ERROR_SUCCESS || text[0];
}
inline void SetNoteSound(const std::wstring& id, bool on) {
    const std::wstring key = std::wstring(kNotes) + L"\\" + id;
    if (on) {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, key.c_str(), L"SoundFile");
    } else {
        SetText(HKEY_CURRENT_USER, key.c_str(), L"SoundFile", L"");
    }
}

// ---- What apps may use ----

inline constexpr wchar_t kConsent[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\";

struct Allowed {
    std::wstring key, name, picture;  // Without a key: a desktop app, which only counts with all others.
    bool on = false;
    bool now = false;                 // Uses it right now.
};
inline bool IsAllowed(const std::wstring& what) { return Text(HKEY_CURRENT_USER, (kConsent + what).c_str(), L"Value") != L"Deny"; }
inline void Allow(const std::wstring& what, bool on) { SetText(HKEY_CURRENT_USER, (kConsent + what).c_str(), L"Value", on ? L"Allow" : L"Deny"); }
inline bool AllowedForAll(const std::wstring& what) { return Text(HKEY_LOCAL_MACHINE, (kConsent + what).c_str(), L"Value") != L"Deny"; }
// "C:#Program Files#a.exe", as a key can't have a \ in it.
inline std::wstring PathOfConsent(std::wstring key) {
    std::replace(key.begin(), key.end(), L'#', L'\\');
    return key;
}
// Slow.
inline std::vector<Allowed> AllowedApps(const std::wstring& what) {
    std::vector<Allowed> list, desktop;
    auto uses = [](const std::wstring& key) {
        ULONGLONG from = 0, to = 0;
        DWORD size = sizeof(from);
        RegGetValueW(HKEY_CURRENT_USER, key.c_str(), L"LastUsedTimeStart", RRF_RT_REG_QWORD, nullptr, &from, &size);
        size = sizeof(to);
        RegGetValueW(HKEY_CURRENT_USER, key.c_str(), L"LastUsedTimeStop", RRF_RT_REG_QWORD, nullptr, &to, &size);
        return from && !to;
    };
    for (auto& family : KeysOf(HKEY_CURRENT_USER, kConsent + what)) {
        if (family == L"NonPackaged") {
            continue;
        }
        const std::wstring key = what + L"\\" + family;
        for (PCWSTR app : {L"!App", L"!app", L"!Global.App"}) {
            if (const std::wstring name = NameOfApp(family + app); !name.empty()) {
                list.push_back({key, name, kAppsFolder + family + app, IsAllowed(key), uses(kConsent + key)});
                break;
            }
        }
    }
    for (auto& one : KeysOf(HKEY_CURRENT_USER, kConsent + what + L"\\NonPackaged")) {
        const std::wstring path = PathOfConsent(one);
        if (path.find(L'\\') != std::wstring::npos && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
            desktop.push_back({L"", NameOfProgram(path), path, true, uses(kConsent + what + L"\\NonPackaged\\" + one)});
        }
    }
    SortByName(list, [](auto& a) { return a.name; });
    SortByName(desktop, [](auto& a) { return a.name; });
    list.insert(list.end(), desktop.begin(), desktop.end());
    return list;
}

struct Safety {
    int firewall = -1, antivirus = -1, encryption = -1;  // 1 = fine, 0 = off, -1 = can't be told.
};
// Slow.
inline Safety SafetyNow() {
    Safety s;
    static const CLSID kPolicy{0xe2b3c97f, 0x6ae1, 0x41ac, {0x81, 0x7a, 0xf6, 0xf9, 0x21, 0x66, 0xd7, 0xdd}};
    ComPtr<INetFwPolicy2> policy;
    VARIANT_BOOL a = VARIANT_FALSE, b = VARIANT_FALSE;
    if (SUCCEEDED(CoCreateInstance(kPolicy, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&policy))) && SUCCEEDED(policy->get_FirewallEnabled(NET_FW_PROFILE2_PRIVATE, &a)) &&
        SUCCEEDED(policy->get_FirewallEnabled(NET_FW_PROFILE2_PUBLIC, &b))) {
        s.firewall = a && b;
    }
    WSC_SECURITY_PROVIDER_HEALTH health;
    if (auto ask = Import<decltype(WscGetSecurityProviderHealth)>(L"wscapi.dll", "WscGetSecurityProviderHealth"); ask && ask(WSC_SECURITY_PROVIDER_ANTIVIRUS, &health) == S_OK) {
        s.antivirus = health == WSC_SECURITY_PROVIDER_HEALTH_GOOD;
    }
    ComPtr<IShellItem2> drive;
    PROPERTYKEY key;
    WCHAR windows[MAX_PATH] = L"C:";
    GetWindowsDirectoryW(windows, MAX_PATH);
    INT32 state = 0;
    if (SUCCEEDED(PSGetPropertyKeyFromName(L"System.Volume.BitLockerProtection", &key)) &&
        SUCCEEDED(SHCreateItemFromParsingName((std::wstring(windows, 2) + L"\\").c_str(), nullptr, IID_PPV_ARGS(&drive))) && SUCCEEDED(drive->GetInt32(key, &state)) && state) {
        s.encryption = state == 1 || state == 3 || state == 5;
    }
    return s;
}

// ---- Colors ----

// The one of Windows, as 0xRRGGBB. Its own settings use the same.
inline void SetAccent(COLORREF color) {
    struct Preference {
        COLORREF start, accent;
    } both{};
    auto get = Import<HRESULT WINAPI(Preference*, bool)>(L"uxtheme.dll", "GetUserColorPreference");
    auto set = ImportNumber<HRESULT WINAPI(const Preference*, bool)>(L"uxtheme.dll", 122);
    SetNumber(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"AutoColorization", 0);
    if (get && set && SUCCEEDED(get(&both, false))) {
        both.accent = both.start = color;
        set(&both, true);
    }
}

// ---- Fonts ----

struct FontFamily {
    std::wstring name;
    int styles = 0;
};
// Slow.
inline std::vector<FontFamily> FontFamilies() {
    std::vector<FontFamily> list;
    ComPtr<IDWriteFontCollection> fonts;
    if (!Ui::DWrite() || FAILED(Ui::DWrite()->GetSystemFontCollection(&fonts, FALSE))) {
        return list;
    }
    for (UINT32 i = 0; i < fonts->GetFontFamilyCount(); i++) {
        ComPtr<IDWriteFontFamily> family;
        ComPtr<IDWriteLocalizedStrings> names;
        WCHAR name[200] = L"";
        if (SUCCEEDED(fonts->GetFontFamily(i, &family)) && SUCCEEDED(family->GetFamilyNames(&names)) && SUCCEEDED(names->GetString(0, name, ARRAYSIZE(name)))) {
            list.push_back({name, (int)family->GetFontCount()});
        }
    }
    SortByName(list, [](auto& a) { return a.name; });
    return list;
}
// Only for this user, so nobody has to allow it.
inline bool AddFont(const std::wstring& path) {
    WCHAR local[MAX_PATH] = L"";
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, local))) {
        return false;
    }
    const std::wstring folder = std::wstring(local) + L"\\Microsoft\\Windows\\Fonts", name = path.substr(path.find_last_of(L'\\') + 1), to = folder + L"\\" + name;
    SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);
    if (!CopyFileW(path.c_str(), to.c_str(), TRUE) || !AddFontResourceW(to.c_str())) {
        return false;
    }
    SetText(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Fonts", (name.substr(0, name.rfind(L'.')) + L" (TrueType)").c_str(), to);
    SendNotifyMessageW(HWND_BROADCAST, WM_FONTCHANGE, 0, 0);
    return true;
}

// ---- Screens ----

struct Place {
    std::wstring device;
    RECT r{};
    int turn = 0;  // DMDO_...
    bool primary = false;
};
inline Place PlaceOf(const std::wstring& device) {
    Place p;
    p.device = device;
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (EnumDisplaySettingsExW(device.c_str(), ENUM_CURRENT_SETTINGS, &mode, 0)) {
        p.r = {mode.dmPosition.x, mode.dmPosition.y, mode.dmPosition.x + (LONG)mode.dmPelsWidth, mode.dmPosition.y + (LONG)mode.dmPelsHeight};
        p.turn = (int)mode.dmDisplayOrientation;
        p.primary = !p.r.left && !p.r.top;
    }
    return p;
}
// Moves one next to the closest edge of the others, as there can be no gaps between them.
inline void Attach(RECT& r, const std::vector<RECT>& others) {
    const LONG w = r.right - r.left, h = r.bottom - r.top;
    LONG best = LONG_MAX;
    RECT found = r;
    for (const RECT& o : others) {
        const LONG xs[] = {o.left - w, o.right}, ys[] = {o.top - h, o.bottom};
        const LONG alongX = std::clamp(r.left, o.left - w + 1, o.right - 1), alongY = std::clamp(r.top, o.top - h + 1, o.bottom - 1);
        for (int i = 0; i < 4; i++) {
            LONG x = i < 2 ? xs[i] : alongX, y = i < 2 ? alongY : ys[i - 2];
            // Edges that are nearly in line become that.
            if (i < 2 && std::abs(y - o.top) < h / 12) y = o.top;
            if (i < 2 && std::abs(y + h - o.bottom) < h / 12) y = o.bottom - h;
            if (i >= 2 && std::abs(x - o.left) < w / 12) x = o.left;
            if (i >= 2 && std::abs(x + w - o.right) < w / 12) x = o.right - w;
            const RECT at{x, y, x + w, y + h};
            const bool free = std::none_of(others.begin(), others.end(), [&](const RECT& other) {
                RECT both;
                return IntersectRect(&both, &at, &other) != FALSE;
            });
            const LONG away = std::abs(x - r.left) + std::abs(y - r.top);
            if (free && away < best) {
                best = away, found = at;
            }
        }
    }
    r = found;
}
// All of them at once. The one at 0, 0 is the main one.
inline bool Arrange(const std::vector<Place>& places, const std::wstring& main) {
    const auto first = std::find_if(places.begin(), places.end(), [&](const Place& p) { return p.device == main; });
    if (first == places.end()) {
        return false;
    }
    bool good = true;
    for (auto& p : places) {
        DEVMODEW mode{};
        mode.dmSize = sizeof(mode);
        mode.dmFields = DM_POSITION;
        mode.dmPosition = {p.r.left - first->r.left, p.r.top - first->r.top};
        good &= ChangeDisplaySettingsExW(p.device.c_str(), &mode, nullptr, CDS_UPDATEREGISTRY | CDS_NORESET | (p.device == main ? CDS_SET_PRIMARY : 0), nullptr) == DISP_CHANGE_SUCCESSFUL;
    }
    return ChangeDisplaySettingsExW(nullptr, nullptr, nullptr, 0, nullptr) == DISP_CHANGE_SUCCESSFUL && good;
}
inline bool Turn(const std::wstring& device, int turn) {
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (!EnumDisplaySettingsExW(device.c_str(), ENUM_CURRENT_SETTINGS, &mode, 0)) {
        return false;
    }
    if (((int)mode.dmDisplayOrientation + turn) % 2) {
        std::swap(mode.dmPelsWidth, mode.dmPelsHeight);
    }
    mode.dmDisplayOrientation = (DWORD)turn;
    mode.dmFields = DM_DISPLAYORIENTATION | DM_PELSWIDTH | DM_PELSHEIGHT;
    return ChangeDisplaySettingsExW(device.c_str(), &mode, nullptr, CDS_UPDATEREGISTRY, nullptr) == DISP_CHANGE_SUCCESSFUL;
}
// -1 = it has none.
struct Hdr {
    LUID adapter{};
    UINT32 target = 0;
    int on = -1;
};
inline Hdr HdrOf(const Display& d) {
    Hdr hdr;
    UINT32 pathCount = 0, modeCount = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS) {
        return hdr;
    }
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr) != ERROR_SUCCESS) {
        return hdr;
    }
    for (UINT32 i = 0; i < pathCount; i++) {
        const auto& path = paths[i];
        if (path.sourceInfo.id != d.source || path.sourceInfo.adapterId.LowPart != d.adapter.LowPart || path.sourceInfo.adapterId.HighPart != d.adapter.HighPart) {
            continue;
        }
        struct {
            DISPLAYCONFIG_DEVICE_INFO_HEADER header;
            UINT32 flags, encoding, bits;
        } color{};
        color.header = {(DISPLAYCONFIG_DEVICE_INFO_TYPE)9 /* GET_ADVANCED_COLOR_INFO */, sizeof(color), path.targetInfo.adapterId, path.targetInfo.id};
        if (DisplayConfigGetDeviceInfo(&color.header) == ERROR_SUCCESS && (color.flags & 1) && !(color.flags & 8)) {
            hdr = {path.targetInfo.adapterId, path.targetInfo.id, (color.flags & 2) ? 1 : 0};
        }
    }
    return hdr;
}
inline void SetHdr(const Hdr& hdr, bool on) {
    struct {
        DISPLAYCONFIG_DEVICE_INFO_HEADER header;
        UINT32 on;
    } wish{};
    wish.header = {(DISPLAYCONFIG_DEVICE_INFO_TYPE)10 /* SET_ADVANCED_COLOR_STATE */, sizeof(wish), hdr.adapter, hdr.target};
    wish.on = on;
    DisplayConfigSetDeviceInfo(&wish.header);
}

// ---- Sounds ----

// 0 = all left, 0.5 = the middle, 1 = all right. -1 if it has only one side.
inline float Balance() {
    auto volume = VolumeOf(eRender);
    UINT channels = 0;
    float left = 0, right = 0;
    if (!volume || FAILED(volume->GetChannelCount(&channels)) || channels < 2 || FAILED(volume->GetChannelVolumeLevelScalar(0, &left)) || FAILED(volume->GetChannelVolumeLevelScalar(1, &right))) {
        return -1;
    }
    const float most = std::max(left, right);
    return most <= 0.0001f ? 0.5f : left >= right ? 0.5f * right / left : 1 - 0.5f * left / right;
}
inline void SetBalance(float x) {
    auto volume = VolumeOf(eRender);
    float all = 0;
    if (volume && SUCCEEDED(volume->GetMasterVolumeLevelScalar(&all))) {
        x = std::abs(x - 0.5f) < 0.04f ? 0.5f : x;
        volume->SetChannelVolumeLevelScalar(0, all * std::min(1.0f, 2 * (1 - x)), nullptr);
        volume->SetChannelVolumeLevelScalar(1, all * std::min(1.0f, 2 * x), nullptr);
    }
}
inline constexpr PCWSTR kBeep = L"AppEvents\\Schemes\\Apps\\.Default\\.Default\\.Current";
// The sounds that come with Windows and are short.
inline std::vector<std::wstring> AlertSounds() {
    std::vector<std::wstring> list;
    WCHAR windows[MAX_PATH];
    GetWindowsDirectoryW(windows, MAX_PATH);
    WIN32_FIND_DATAW found;
    const std::wstring folder = std::wstring(windows) + L"\\Media\\";
    HANDLE find = FindFirstFileW((folder + L"*.wav").c_str(), &found);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && found.nFileSizeLow < 700000) {
                list.push_back(folder + found.cFileName);
            }
        } while (FindNextFileW(find, &found));
        FindClose(find);
    }
    SortByName(list, [](auto& a) { return a; });
    return list;
}
inline bool Same(const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) == 0; }
inline void Play(const std::wstring& path) {
    if (auto play = Import<BOOL WINAPI(PCWSTR, HMODULE, DWORD)>(L"winmm.dll", "PlaySoundW")) {
        play(path.c_str(), nullptr, 0x00020000 | 0x0001 | 0x0002);  // SND_FILENAME | SND_ASYNC | SND_NODEFAULT
    }
}

// ---- Internet ----

inline constexpr PCWSTR kInternet = L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings";
inline void InternetChanged() {
    if (auto option = Import<BOOL WINAPI(void*, DWORD, void*, DWORD)>(L"wininet.dll", "InternetSetOptionW")) {
        option(nullptr, 39, nullptr, 0);  // INTERNET_OPTION_SETTINGS_CHANGED
        option(nullptr, 37, nullptr, 0);  // INTERNET_OPTION_REFRESH
    }
}

struct Vpn {
    std::wstring name;
    bool on = false;
};
inline std::vector<Vpn> Vpns() {
    std::vector<Vpn> list;
    auto each = Import<decltype(RasEnumEntriesW)>(L"rasapi32.dll", "RasEnumEntriesW");
    auto open = Import<decltype(RasEnumConnectionsW)>(L"rasapi32.dll", "RasEnumConnectionsW");
    std::vector<RASENTRYNAMEW> names(1);
    DWORD size = sizeof(RASENTRYNAMEW), count = 0;
    names[0].dwSize = sizeof(RASENTRYNAMEW);
    DWORD error = each ? each(nullptr, nullptr, names.data(), &size, &count) : ERROR_NOT_FOUND;
    if (error == ERROR_BUFFER_TOO_SMALL) {
        names.resize(size / sizeof(RASENTRYNAMEW) + 1);
        names[0].dwSize = sizeof(RASENTRYNAMEW);
        size = (DWORD)(names.size() * sizeof(RASENTRYNAMEW));
        error = each(nullptr, nullptr, names.data(), &size, &count);
    }
    if (error != ERROR_SUCCESS) {
        return list;
    }
    RASCONNW on[16]{};
    on[0].dwSize = sizeof(RASCONNW);
    DWORD onSize = sizeof(on), onCount = 0;
    if (!open || open(on, &onSize, &onCount) != ERROR_SUCCESS) {
        onCount = 0;
    }
    for (DWORD i = 0; i < count && i < names.size(); i++) {
        list.push_back({names[i].szEntryName, std::any_of(on, on + std::min<DWORD>(onCount, 16), [&](const RASCONNW& c) { return Same(c.szEntryName, names[i].szEntryName); })});
    }
    return list;
}
// Slow. 0 when it's done.
inline DWORD ConnectVpn(const std::wstring& name, bool connect) {
    if (!connect) {
        auto open = Import<decltype(RasEnumConnectionsW)>(L"rasapi32.dll", "RasEnumConnectionsW");
        auto end = Import<decltype(RasHangUpW)>(L"rasapi32.dll", "RasHangUpW");
        RASCONNW on[16]{};
        on[0].dwSize = sizeof(RASCONNW);
        DWORD size = sizeof(on), count = 0;
        if (open && end && open(on, &size, &count) == ERROR_SUCCESS) {
            for (DWORD i = 0; i < std::min<DWORD>(count, 16); i++) {
                if (Same(on[i].szEntryName, name)) {
                    return end(on[i].hrasconn);
                }
            }
        }
        return ERROR_NOT_FOUND;
    }
    auto dial = Import<decltype(RasDialW)>(L"rasapi32.dll", "RasDialW");
    auto parameters = Import<decltype(RasGetEntryDialParamsW)>(L"rasapi32.dll", "RasGetEntryDialParamsW");
    auto end = Import<decltype(RasHangUpW)>(L"rasapi32.dll", "RasHangUpW");
    RASDIALPARAMSW p{};
    p.dwSize = sizeof(p);
    lstrcpynW(p.szEntryName, name.c_str(), ARRAYSIZE(p.szEntryName));
    WINBOOL password = FALSE;
    if (!dial || !parameters || !end) {
        return ERROR_NOT_FOUND;
    }
    parameters(nullptr, &p, &password);
    HRASCONN connection = nullptr;
    const DWORD error = dial(nullptr, nullptr, &p, 0, nullptr, &connection);
    if (error && connection) {
        end(connection);
    }
    return error;
}
// Slow.
inline bool AddVpn(const std::wstring& name, const std::wstring& server, const std::wstring& user, const std::wstring& password) {
    const std::wstring a = Quoted(name), b = Quoted(server);
    if (a.size() < 3 || b.size() < 3 || !PowerShell(L"Add-VpnConnection -Name " + a + L" -ServerAddress " + b + L" -TunnelType Automatic -RememberCredential -Force")) {
        return false;
    }
    if (auto set = Import<decltype(RasSetCredentialsW)>(L"rasapi32.dll", "RasSetCredentialsW"); set && !user.empty()) {
        RASCREDENTIALSW c{};
        c.dwSize = sizeof(c);
        c.dwMask = RASCM_UserName | RASCM_Password;
        lstrcpynW(c.szUserName, user.c_str(), ARRAYSIZE(c.szUserName));
        lstrcpynW(c.szPassword, password.c_str(), ARRAYSIZE(c.szPassword));
        set(nullptr, name.c_str(), &c, FALSE);
        SecureZeroMemory(&c, sizeof(c));
    }
    return true;
}
inline bool RemoveVpn(const std::wstring& name) {
    auto remove = Import<decltype(RasDeleteEntryW)>(L"rasapi32.dll", "RasDeleteEntryW");
    return remove && remove(nullptr, name.c_str()) == ERROR_SUCCESS;
}

// The one that shares this computer's internet over Wi-Fi.
struct Hotspot {
    bool there = false, on = false;
    int guests = 0;
    std::wstring name, password;
};
inline ComPtr<IUnknown> HotspotManager() {
    static const GUID kNetworks{0x5074f851, 0x950d, 0x4165, {0x9c, 0x15, 0x36, 0x56, 0x19, 0x48, 0x1e, 0xea}};
    static const GUID kManagers{0x5b235412, 0x35f0, 0x49e7, {0x9b, 0x08, 0x16, 0xd2, 0x78, 0xfb, 0xaa, 0x42}};
    ComPtr<IUnknown> networks, managers, profile, manager;
    Modern& m = Modern::Get();
    if (m && SUCCEEDED(m.Factory(L"Windows.Networking.Connectivity.NetworkInformation", kNetworks, networks.GetAddressOf())) &&
        SUCCEEDED(m.Factory(L"Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager", kManagers, managers.GetAddressOf())) &&
        SUCCEEDED(Modern::Call(networks.Get(), 7, profile.GetAddressOf())) && profile) {
        int can = -1;
        if (SUCCEEDED(Modern::Call(managers.Get(), 6, profile.Get(), &can)) && can == 0) {
            Modern::Call(managers.Get(), 7, profile.Get(), manager.GetAddressOf());
        }
    }
    return manager;
}
// Slow.
inline Hotspot HotspotNow() {
    Hotspot h;
    if (ComPtr<IUnknown> manager = HotspotManager()) {
        ComPtr<IUnknown> access;
        UINT32 guests = 0;
        int state = 0;
        h.there = true;
        Modern::Call(manager.Get(), 7, &guests);
        Modern::Call(manager.Get(), 8, &state);
        h.guests = (int)guests, h.on = state == 1;
        if (SUCCEEDED(Modern::Call(manager.Get(), 9, access.GetAddressOf())) && access) {
            h.name = Modern::Get().Text(access.Get(), 6), h.password = Modern::Get().Text(access.Get(), 8);
        }
    }
    return h;
}
// Slow.
inline bool TurnHotspot(bool on) {
    ComPtr<IUnknown> manager = HotspotManager();
    return manager && Modern::Finish(manager.Get(), on ? 11 : 12) != nullptr;
}
inline bool NameHotspot(const std::wstring& name, const std::wstring& password) {
    ComPtr<IUnknown> manager = HotspotManager(), access;
    if (!manager || FAILED(Modern::Call(manager.Get(), 9, access.GetAddressOf())) || !access) {
        return false;
    }
    void *a = Modern::Get().MakeText(name), *b = Modern::Get().MakeText(password);
    const bool good = SUCCEEDED(Modern::Call(access.Get(), 7, a)) && SUCCEEDED(Modern::Call(access.Get(), 9, b)) && Modern::Finish(manager.Get(), 10, access.Get());
    Modern::Get().FreeText(a);
    Modern::Get().FreeText(b);
    return good;
}

// The name that DNS settings need, and those that are set by hand.
struct AdapterDns {
    std::wstring id, name, servers;
};
inline std::vector<AdapterDns> AdaptersDns() {
    std::vector<AdapterDns> list;
    ULONG size = 32 << 10;
    std::vector<BYTE> data(size);
    ULONG error = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, nullptr, (IP_ADAPTER_ADDRESSES*)data.data(), &size);
    if (error == ERROR_BUFFER_OVERFLOW) {
        data.resize(size);
        error = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, nullptr, (IP_ADAPTER_ADDRESSES*)data.data(), &size);
    }
    for (auto* a = (IP_ADAPTER_ADDRESSES*)data.data(); error == NO_ERROR && a; a = a->Next) {
        if (a->OperStatus == IfOperStatusUp && a->FirstGatewayAddress) {
            const std::wstring id = Wide(std::string(a->AdapterName));
            std::wstring servers = Text(HKEY_LOCAL_MACHINE, (L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters\\Interfaces\\" + id).c_str(), L"NameServer");
            std::replace(servers.begin(), servers.end(), L' ', L',');
            list.push_back({id, a->Description, servers});
        }
    }
    return list;
}

// ---- Power ----

inline constexpr GUID kButtons{0x4f971e89, 0xeebd, 0x4455, {0xa8, 0xde, 0x9e, 0x59, 0x04, 0x0e, 0x73, 0x47}};
inline constexpr GUID kPowerButton{0x7648efa3, 0xdd9c, 0x4e3e, {0xb5, 0x66, 0x50, 0xf9, 0x29, 0x38, 0x62, 0x80}};
inline constexpr GUID kLid{0x5ca83367, 0x6e45, 0x459f, {0xa2, 0x7b, 0x47, 0x6b, 0x1d, 0x01, 0xc9, 0x36}};
inline constexpr GUID kPowerModes[] = {{0x961cc777, 0x2547, 0x4f9d, {0x81, 0x74, 0x7d, 0x86, 0x18, 0x1b, 0x8a, 0x7a}},  // The least power.
                                       {},
                                       {0xded574b5, 0x45a0, 0x4f42, {0x87, 0x37, 0x46, 0x34, 0x5c, 0x09, 0xc2, 0x38}}};  // The fastest.
// 0..2, or -1 where Windows has no such modes.
inline int PowerMode() {
    auto get = Import<DWORD WINAPI(GUID*)>(L"powrprof.dll", "PowerGetEffectiveOverlayScheme");
    GUID now{};
    if (!get || get(&now) != ERROR_SUCCESS) {
        return -1;
    }
    for (int i = 0; i < 3; i++) {
        if (now == kPowerModes[i]) {
            return i;
        }
    }
    return 1;
}
inline void SetPowerMode(int mode) {
    if (auto set = Import<DWORD WINAPI(GUID)>(L"powrprof.dll", "PowerSetActiveOverlayScheme")) {
        set(kPowerModes[std::clamp(mode, 0, 2)]);
    }
}

// ---- The mouse, the touchpad and the keyboard ----

struct Touchpad {  // TOUCHPAD_PARAMETERS_V1, since Windows 11 24H2.
    UINT version, contacts, legacy;
    UINT present : 1, legacyPresent : 1, mousePresent : 1, enabled : 1, active : 1, feedbackThere : 1, forceThere : 1, reserved1 : 25;
    UINT withMouse : 1, feedback : 1, tap : 1, tapDrag : 1, twoFingerTap : 1, cornerClick : 1, acceleration : 1, pan : 1, zoom : 1, reversed : 1, reserved2 : 22;
    UINT sensitivity, speed, feedbackStrength, force, cornerWidth, cornerHeight;
};
static_assert(sizeof(Touchpad) == 44);
inline bool ReadTouchpad(Touchpad& pad) {
    pad = {};
    pad.version = 1;
    return SystemParametersInfoW(0x00AE, sizeof(pad), &pad, 0) && (pad.present || pad.legacyPresent);
}
inline void ChangeTouchpad(const std::function<void(Touchpad&)>& change) {
    if (Touchpad pad; ReadTouchpad(pad)) {
        change(pad);
        SystemParametersInfoW(0x00AF, sizeof(pad), &pad, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    }
}

// 1..15, like in the settings of Windows.
inline int PointerSize() { return std::clamp(((int)Number(HKEY_CURRENT_USER, L"Control Panel\\Cursors", L"CursorBaseSize", 32) - 32) / 16 + 1, 1, 15); }
inline void SetPointerSize(int size) {
    const DWORD pixels = 32 + (size - 1) * 16;
    SetNumber(HKEY_CURRENT_USER, L"Software\\Microsoft\\Accessibility", L"CursorSize", (DWORD)size);
    SystemParametersInfoW(0x2029, 0, (void*)(ULONG_PTR)pixels, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);  // Not in the documentation.
}

struct Layout {
    std::wstring id, name;  // "00000415"
};
inline std::wstring NameOfLayout(const std::wstring& id) {
    const std::wstring key = L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts\\" + id, shown = Text(HKEY_LOCAL_MACHINE, key.c_str(), L"Layout Display Name");
    WCHAR name[200] = L"";
    return !shown.empty() && SUCCEEDED(SHLoadIndirectString(shown.c_str(), name, ARRAYSIZE(name), nullptr)) && name[0] ? name : Text(HKEY_LOCAL_MACHINE, key.c_str(), L"Layout Text");
}
inline std::wstring LanguageOf(LANGID language) {
    WCHAR name[128] = L"";
    GetLocaleInfoW(MAKELCID(language, SORT_DEFAULT), LOCALE_SLOCALIZEDDISPLAYNAME, name, ARRAYSIZE(name));
    return name;
}
// What Windows calls a layout: the language and then the layout.
inline std::wstring TipOf(const std::wstring& id) { return id.size() == 8 ? id.substr(4) + L":" + id : L""; }
inline std::vector<Layout> LayoutsInUse() {
    std::vector<Layout> list;
    HKEY preload = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Keyboard Layout\\Preload", 0, KEY_READ, &preload) == ERROR_SUCCESS) {
        for (int i = 1; i < 40; i++) {
            const std::wstring id = Text(preload, nullptr, Format(L"%d", i).c_str());
            if (id.size() != 8) {
                break;
            }
            const std::wstring other = Text(HKEY_CURRENT_USER, L"Keyboard Layout\\Substitutes", id.c_str()), real = other.size() == 8 ? other : id;
            // The language is that of the first one, also when its layout is another.
            const std::wstring language = LanguageOf((LANGID)wcstoul(id.c_str() + 4, nullptr, 16)), name = NameOfLayout(real);
            list.push_back({id.substr(4) + L":" + real, language.empty() ? name : name.empty() ? language : language + L"  ·  " + name});
        }
        RegCloseKey(preload);
    }
    return list;
}
inline std::vector<Layout> AllLayouts() {
    std::vector<Layout> list;
    for (auto& id : KeysOf(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts")) {
        if (std::wstring name = NameOfLayout(id); id.size() == 8 && !name.empty()) {
            list.push_back({TipOf(id), std::move(name)});
        }
    }
    SortByName(list, [](auto& a) { return a.name; });
    return list;
}
inline bool InstallLayout(const std::wstring& tip, bool install) {
    auto change = Import<BOOL WINAPI(PCWSTR, DWORD)>(L"input.dll", "InstallLayoutOrTip");
    return change && change(tip.c_str(), install ? 0 : 1);  // ILOT_UNINSTALL
}

// ---- Time and region ----

struct Zone {
    DYNAMIC_TIME_ZONE_INFORMATION info{};
    std::wstring name;
};
inline std::vector<Zone> Zones() {
    std::vector<Zone> list;
    auto each = Import<decltype(EnumDynamicTimeZoneInformation)>(L"advapi32.dll", "EnumDynamicTimeZoneInformation");
    for (DWORD i = 0; each && i < 400; i++) {
        Zone zone;
        if (each(i, &zone.info) != ERROR_SUCCESS) {
            break;
        }
        // "(UTC+01:00) Sarajewo, Skopie, Warszawa, Zagrzeb"
        const std::wstring key = std::wstring(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Time Zones\\") + zone.info.TimeZoneKeyName;
        WCHAR name[200] = L"";
        const std::wstring shown = Text(HKEY_LOCAL_MACHINE, key.c_str(), L"MUI_Display");
        zone.name = !shown.empty() && SUCCEEDED(SHLoadIndirectString(shown.c_str(), name, ARRAYSIZE(name), nullptr)) && name[0] ? name : Text(HKEY_LOCAL_MACHINE, key.c_str(), L"Display");
        if (!zone.name.empty()) {
            list.push_back(std::move(zone));
        }
    }
    std::stable_sort(list.begin(), list.end(), [](const Zone& a, const Zone& b) { return a.info.Bias > b.info.Bias; });
    return list;
}
inline std::wstring ZoneNow() {
    DYNAMIC_TIME_ZONE_INFORMATION now{};
    GetDynamicTimeZoneInformation(&now);
    return now.TimeZoneKeyName;
}
// Every user may do this, but has to say so first.
inline bool SetZone(const Zone& zone) {
    HANDLE token = nullptr;
    TOKEN_PRIVILEGES wish{1, {{{}, SE_PRIVILEGE_ENABLED}}};
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) {
        if (LookupPrivilegeValueW(nullptr, L"SeTimeZonePrivilege", &wish.Privileges[0].Luid)) {
            AdjustTokenPrivileges(token, FALSE, &wish, 0, nullptr, nullptr);
        }
        CloseHandle(token);
    }
    const bool good = SetDynamicTimeZoneInformation(&zone.info);
    if (good) {
        PostMessageW(HWND_BROADCAST, WM_TIMECHANGE, 0, 0);
        Tell(L"intl");
    }
    return good;
}
inline std::wstring Locale(LCTYPE what) {
    WCHAR text[200] = L"";
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, what, text, ARRAYSIZE(text));
    return text;
}
inline void SetLocale(LCTYPE what, const std::wstring& value) {
    SetLocaleInfoW(LOCALE_USER_DEFAULT, what, value.c_str());
    Tell(L"intl");
}
struct Region {
    std::wstring code, name;
};
inline std::vector<Region> Regions() {
    std::vector<Region> list;
    static thread_local std::vector<Region>* all;
    all = &list;
    EnumSystemGeoID(GEOCLASS_NATION, 0, [](GEOID id) -> BOOL {
        WCHAR code[16] = L"", name[128] = L"";
        if (GetGeoInfoW(id, GEO_ISO2, code, ARRAYSIZE(code), 0) && GetGeoInfoW(id, GEO_FRIENDLYNAME, name, ARRAYSIZE(name), 0) && code[0] && name[0]) {
            all->push_back({code, name});
        }
        return TRUE;
    });
    SortByName(list, [](auto& a) { return a.name; });
    return list;
}
inline std::wstring RegionNow() {
    WCHAR code[16] = L"";
    GetUserDefaultGeoName(code, ARRAYSIZE(code));
    return code;
}

// ---- What starts by itself ----

struct SharedStarter {
    std::wstring name, more;  // `more` is for settings_admin.h.
    bool on = true;
};
// For everyone who uses this computer.
inline std::vector<SharedStarter> SharedStarters() {
    std::vector<SharedStarter> list;
    constexpr PCWSTR approved = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\";
    for (const bool old : {false, true}) {
        HKEY run = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ | (old ? KEY_WOW64_32KEY : KEY_WOW64_64KEY), &run) != ERROR_SUCCESS) {
            continue;
        }
        WCHAR name[300];
        for (DWORD i = 0, size = 300; RegEnumValueW(run, i, name, &size, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS; i++, size = 300) {
            BYTE state[12]{};
            DWORD bytes = sizeof(state);
            const bool on = RegGetValueW(HKEY_LOCAL_MACHINE, (std::wstring(approved) + (old ? L"Run32" : L"Run")).c_str(), name, RRF_RT_REG_BINARY, nullptr, state, &bytes) != ERROR_SUCCESS || !(state[0] & 1);
            if (name[0]) {
                list.push_back({name, (old ? L"3" : L"6") + std::wstring(name), on});
            }
        }
        RegCloseKey(run);
    }
    return list;
}
// Apps from the Store have their own list. Slow.
inline constexpr wchar_t kPackages[] = L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\SystemAppData";
struct StoreStarter {
    std::wstring name, key;
    bool on = false;
};
inline std::vector<StoreStarter> StoreStarters() {
    std::vector<StoreStarter> list;
    for (auto& family : KeysOf(HKEY_CURRENT_USER, kPackages)) {
        const std::wstring package = std::wstring(kPackages) + L"\\" + family;
        for (auto& task : KeysOf(HKEY_CURRENT_USER, package)) {
            const std::wstring key = package + L"\\" + task;
            const DWORD state = Number(HKEY_CURRENT_USER, key.c_str(), L"State", 99);
            if (state > 2) {
                continue;  // No task, or one that rules of a company decide about.
            }
            if (std::wstring name = NameOfApp(family + L"!App"); !name.empty()) {
                list.push_back({name, key, state == 2});
            }
        }
    }
    return list;
}
inline void SetStoreStarter(const StoreStarter& one, bool on) {
    SetNumber(HKEY_CURRENT_USER, one.key.c_str(), L"State", on ? 2 : 1);
    SetNumber(HKEY_CURRENT_USER, one.key.c_str(), L"UserEnabledStartupOnce", 1);
}

// ---- Space on the disk ----

struct Space {
    enum { kApps, kDocuments, kDownloads, kPictures, kMusic, kVideos, kTemp, kSystem, kKinds };
    unsigned long long size[kKinds]{}, total = 0, free = 0, recent = 0;  // Recent: of kTemp, what may still be in use.
    int counted = 0;                                                    // Of all kinds.
};
inline std::wstring TempFolder() {
    WCHAR path[MAX_PATH + 1] = L"", full[MAX_PATH + 1] = L"";
    GetTempPathW(ARRAYSIZE(path), path);
    std::wstring folder = GetLongPathNameW(path, full, ARRAYSIZE(full)) ? full : path;
    while (folder.ends_with(L'\\')) {
        folder.pop_back();
    }
    return folder;
}
inline bool IsOld(const FILETIME& time, ULONGLONG seconds) {
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    return (((ULONGLONG)now.dwHighDateTime << 32 | now.dwLowDateTime) - ((ULONGLONG)time.dwHighDateTime << 32 | time.dwLowDateTime)) / 10000000 > seconds;
}
// Files that lead elsewhere aren't followed. `each` tells whether to go on.
template <class F>
inline bool Walk(const std::wstring& folder, F&& each, int depth = 0) {
    WIN32_FIND_DATAW found;
    HANDLE find = FindFirstFileExW((L"\\\\?\\" + folder + L"\\*").c_str(), FindExInfoBasic, &found, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (find == INVALID_HANDLE_VALUE) {
        return true;
    }
    bool on = true;
    do {
        if (!wcscmp(found.cFileName, L".") || !wcscmp(found.cFileName, L"..") || (found.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE))) {
            continue;
        }
        const std::wstring path = folder + L"\\" + found.cFileName;
        on = found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? depth > 60 || Walk(path, each, depth + 1) : each(path, found);
    } while (on && FindNextFileW(find, &found));
    FindClose(find);
    return on;
}
// Tells `step` after each kind. It returns false to stop. Very slow.
template <class F>
inline void CountSpace(Space& space, F&& step) {
    auto known = [](REFKNOWNFOLDERID id) {
        PWSTR path = nullptr;
        std::wstring result = SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &path)) && path ? path : L"";
        CoTaskMemFree(path);
        return result;
    };
    WCHAR windows[MAX_PATH] = L"";
    GetWindowsDirectoryW(windows, MAX_PATH);
    ULARGE_INTEGER free{}, total{};
    const std::wstring drive = std::wstring(windows, 3);
    GetDiskFreeSpaceExW(drive.c_str(), &free, &total, nullptr);
    space.free = free.QuadPart, space.total = total.QuadPart;
    const std::vector<std::wstring> folders[] = {{known(FOLDERID_ProgramFilesX64), known(FOLDERID_ProgramFilesX86), known(FOLDERID_LocalAppData) + L"\\Programs"},
                                                 {known(FOLDERID_Documents)}, {known(FOLDERID_Downloads)}, {known(FOLDERID_Pictures)}, {known(FOLDERID_Music)}, {known(FOLDERID_Videos)},
                                                 {TempFolder()}, {windows}};
    for (int kind = 0; kind < Space::kKinds; kind++) {
        std::set<std::wstring> seen;
        for (auto& folder : folders[kind]) {
            if (folder.size() < 4 || _wcsnicmp(folder.c_str(), drive.c_str(), 3) != 0 || !seen.insert(folder).second) {
                continue;  // On another disk.
            }
            ULONGLONG checked = GetTickCount64();
            const bool on = Walk(folder, [&](const std::wstring&, const WIN32_FIND_DATAW& f) {
                const unsigned long long size = (unsigned long long)f.nFileSizeHigh << 32 | f.nFileSizeLow;
                space.size[kind] += size;
                if (kind == Space::kTemp && !IsOld(f.ftLastWriteTime, 86400)) {
                    space.recent += size;
                }
                if (GetTickCount64() - checked > 400) {
                    checked = GetTickCount64();
                    return step();
                }
                return true;
            });
            if (!on) {
                return;
            }
        }
        space.counted = kind + 1;
        if (!step()) {
            return;
        }
    }
}
// Only files that nothing has written for a day, and that aren't open. Slow.
inline unsigned long long CleanTemp() {
    unsigned long long freed = 0;
    const std::wstring folder = TempFolder();
    if (folder.size() < 8 || !StrStrIW(folder.c_str(), L"\\Temp")) {
        return 0;
    }
    Walk(folder, [&](const std::wstring& path, const WIN32_FIND_DATAW& f) {
        if (IsOld(f.ftLastWriteTime, 86400) && IsOld(f.ftCreationTime, 86400) && DeleteFileW((L"\\\\?\\" + path).c_str())) {
            freed += (unsigned long long)f.nFileSizeHigh << 32 | f.nFileSizeLow;
        }
        return true;
    });
    return freed;
}

// ---- Updates ----

struct Update {
    std::wstring name, when;
    bool good = true;
};
struct Updates {
    std::vector<Update> waiting, done;
    bool failed = false, checked = false;
};
// Asks the servers, which takes up to a few minutes.
inline Updates LookForUpdates() {
    Updates all;
    static const CLSID kSession{0x4cb43d7f, 0x7eee, 0x4906, {0x86, 0x98, 0x60, 0xda, 0x1c, 0x38, 0xf2, 0xfe}};
    ComPtr<IUpdateSession> session;
    ComPtr<IUpdateSearcher> searcher;
    ComPtr<ISearchResult> result;
    ComPtr<IUpdateCollection> updates;
    LONG count = 0;
    BSTR what = SysAllocString(L"IsInstalled=0 and IsHidden=0 and Type='Software'");
    all.failed = FAILED(CoCreateInstance(kSession, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&session))) || FAILED(session->CreateUpdateSearcher(&searcher)) ||
                 FAILED(searcher->Search(what, &result)) || FAILED(result->get_Updates(&updates)) || FAILED(updates->get_Count(&count));
    SysFreeString(what);
    for (LONG i = 0; !all.failed && i < count; i++) {
        ComPtr<IUpdate> update;
        BSTR title = nullptr;
        if (SUCCEEDED(updates->get_Item(i, &update)) && SUCCEEDED(update->get_Title(&title)) && title) {
            all.waiting.push_back({title, L"", true});
        }
        SysFreeString(title);
    }
    all.checked = true;
    return all;
}
// Slow.
inline std::vector<Update> UpdatesDone() {
    std::vector<Update> list;
    static const CLSID kSession{0x4cb43d7f, 0x7eee, 0x4906, {0x86, 0x98, 0x60, 0xda, 0x1c, 0x38, 0xf2, 0xfe}};
    ComPtr<IUpdateSession> session;
    ComPtr<IUpdateSearcher> searcher;
    ComPtr<IUpdateHistoryEntryCollection> history;
    LONG count = 0;
    if (FAILED(CoCreateInstance(kSession, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&session))) || FAILED(session->CreateUpdateSearcher(&searcher)) ||
        FAILED(searcher->GetTotalHistoryCount(&count)) || count < 1 || FAILED(searcher->QueryHistory(0, std::min<LONG>(count, 60), &history)) || FAILED(history->get_Count(&count))) {
        return list;
    }
    for (LONG i = 0; i < count; i++) {
        ComPtr<IUpdateHistoryEntry> entry;
        BSTR title = nullptr;
        DATE date = 0;
        OperationResultCode code = orcNotStarted;
        SYSTEMTIME t{}, local{};
        if (SUCCEEDED(history->get_Item(i, &entry)) && SUCCEEDED(entry->get_Title(&title)) && title && title[0]) {
            WCHAR when[80] = L"";
            entry->get_Date(&date);
            entry->get_ResultCode(&code);
            if (VariantTimeToSystemTime(date, &t) && SystemTimeToTzSpecificLocalTime(nullptr, &t, &local)) {
                GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &local, nullptr, when, ARRAYSIZE(when), nullptr);
            }
            list.push_back({title, when, code == orcSucceeded || code == orcSucceededWithErrors});
        }
        SysFreeString(title);
    }
    return list;
}

// ---- People ----

struct Person {
    std::wstring name, login;
    bool me = false;
};
inline std::vector<Person> People() {
    std::vector<Person> list;
    WCHAR me[256] = L"";
    DWORD size = ARRAYSIZE(me);
    GetUserNameW(me, &size);
    auto each = Import<DWORD WINAPI(PCWSTR, DWORD, DWORD, BYTE**, DWORD, DWORD*, DWORD*, DWORD*)>(L"netapi32.dll", "NetUserEnum");
    auto free = Import<DWORD WINAPI(void*)>(L"netapi32.dll", "NetApiBufferFree");
    USER_INFO_20* users = nullptr;
    DWORD count = 0, total = 0;
    if (each && free && each(nullptr, 20, 2 /* normal ones */, (BYTE**)&users, (DWORD)-1, &count, &total, nullptr) == ERROR_SUCCESS) {
        for (DWORD i = 0; i < count; i++) {
            const USER_INFO_20& u = users[i];
            if (!(u.usri20_flags & 2 /* turned off */)) {
                const std::wstring login = u.usri20_name, full = u.usri20_full_name ? u.usri20_full_name : L"";
                list.push_back({full.empty() ? login : full, login, Same(login, me)});
            }
        }
    }
    if (users && free) {
        free(users);
    }
    std::stable_sort(list.begin(), list.end(), [](const Person& a, const Person& b) { return a.me > b.me; });
    return list;
}
inline bool MayChangeAll() {
    HANDLE token = nullptr;
    TOKEN_ELEVATION_TYPE type = TokenElevationTypeDefault;
    DWORD size = sizeof(type);
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        GetTokenInformation(token, TokenElevationType, &type, sizeof(type), &size);
        CloseHandle(token);
    }
    return type != TokenElevationTypeDefault || IsUserAnAdmin();
}

// ---- The lock screen ----

inline bool LockPicture(const std::wstring& path) {
    static const GUID kFiles{0x5984c710, 0xdaf2, 0x43c8, {0x8b, 0xb4, 0xa4, 0xd3, 0xea, 0xcf, 0xd0, 0x3f}}, kLock{0x3ee9d3ad, 0xb607, 0x40ae, {0xb4, 0x26, 0x76, 0x31, 0xd9, 0x82, 0x12, 0x69}},
        kFile{0xfa3f6186, 0x4214, 0x428c, {0xa6, 0x4c, 0x14, 0xc9, 0xac, 0x73, 0x15, 0xea}};
    Modern& m = Modern::Get();
    ComPtr<IUnknown> files, lock, one;
    if (!m || FAILED(m.Factory(L"Windows.Storage.StorageFile", kFiles, files.GetAddressOf())) || FAILED(m.Factory(L"Windows.System.UserProfile.LockScreen", kLock, lock.GetAddressOf()))) {
        return false;
    }
    void* text = m.MakeText(path);
    ComPtr<IUnknown> file = Modern::Wait(files.Get(), 6, text);
    m.FreeText(text);
    return file && SUCCEEDED(file->QueryInterface(kFile, (void**)one.GetAddressOf())) && Modern::Finish(lock.Get(), 8, one.Get());
}

// ---- Printers ----

struct Printer {
    std::wstring name;
    bool main = false;
    DWORD jobs = 0, state = 0;
};
// Slow when one is on a network.
inline std::vector<Printer> Printers() {
    std::vector<Printer> list;
    auto each = Import<decltype(EnumPrintersW)>(L"winspool.drv", "EnumPrintersW");
    auto main = Import<decltype(GetDefaultPrinterW)>(L"winspool.drv", "GetDefaultPrinterW");
    WCHAR first[300] = L"";
    DWORD size = ARRAYSIZE(first), needed = 0, count = 0;
    if (!each) {
        return list;
    }
    if (main) {
        main(first, &size);
    }
    each(PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS, nullptr, 2, nullptr, 0, &needed, &count);
    std::vector<BYTE> data(needed);
    if (needed && each(PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS, nullptr, 2, data.data(), needed, &needed, &count)) {
        for (DWORD i = 0; i < count; i++) {
            const auto& p = ((PRINTER_INFO_2W*)data.data())[i];
            list.push_back({p.pPrinterName, Same(p.pPrinterName, first), p.cJobs, p.Status | (p.Attributes & PRINTER_ATTRIBUTE_WORK_OFFLINE ? PRINTER_STATUS_OFFLINE : 0)});
        }
    }
    SortByName(list, [](auto& a) { return a.name; });
    return list;
}
inline void UsePrinter(const std::wstring& name) {
    SetNumber(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Windows", L"LegacyDefaultPrinterMode", 1);  // Or Windows chooses another one.
    if (auto set = Import<decltype(SetDefaultPrinterW)>(L"winspool.drv", "SetDefaultPrinterW")) {
        set(name.c_str());
    }
}

// ---- Accessibility ----

template <class Keys>
inline bool HasFlag(UINT get, DWORD flag) {
    Keys keys{};
    keys.cbSize = sizeof(keys);
    return SystemParametersInfoW(get, sizeof(keys), &keys, 0) && (keys.dwFlags & flag);
}
template <class Keys>
inline void SetFlag(UINT get, UINT set, DWORD flag, bool on) {
    Keys keys{};
    keys.cbSize = sizeof(keys);
    if (SystemParametersInfoW(get, sizeof(keys), &keys, 0)) {
        keys.dwFlags = on ? keys.dwFlags | flag : keys.dwFlags & ~flag;
        Keep(set, sizeof(keys), &keys);
    }
}
inline bool IsRunning(PCWSTR name) {
    HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W one{};
    one.dwSize = sizeof(one);
    bool found = false;
    for (BOOL on = all != INVALID_HANDLE_VALUE && Process32FirstW(all, &one); on && !found; on = Process32NextW(all, &one)) {
        found = Same(one.szExeFile, name);
    }
    if (all != INVALID_HANDLE_VALUE) {
        CloseHandle(all);
    }
    return found;
}
inline void PressKeys(std::initializer_list<WORD> keys) {
    std::vector<INPUT> all;
    for (WORD key : keys) {
        INPUT one{};
        one.type = INPUT_KEYBOARD;
        one.ki.wVk = key;
        one.ki.dwFlags = key == VK_LWIN ? KEYEVENTF_EXTENDEDKEY : 0;
        all.push_back(one);
    }
    for (size_t i = keys.size(); i-- > 0;) {
        INPUT up = all[i];
        up.ki.dwFlags |= KEYEVENTF_KEYUP;
        all.push_back(up);
    }
    SendInput((UINT)all.size(), all.data(), sizeof(INPUT));
}
// 0 = none, or one of those of Windows and one more.
inline constexpr PCWSTR kFilters = L"Software\\Microsoft\\ColorFiltering";
inline void SetFilter(int filter) {
    const bool was = Number(HKEY_CURRENT_USER, kFilters, L"Active", 0) != 0;
    if (filter) {
        SetNumber(HKEY_CURRENT_USER, kFilters, L"FilterType", (DWORD)filter - 1);
    }
    SetNumber(HKEY_CURRENT_USER, kFilters, L"Active", filter != 0);
    if (filter || was) {
        ShellExecuteW(nullptr, nullptr, SystemFile(L"atbroker.exe").c_str(), L"/colorfiltershortcut /resettransferkeys", nullptr, SW_HIDE);  // Makes Windows look at it.
    }
}

}  // namespace sys
