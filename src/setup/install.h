// Puts Furtheris into its place on this PC, for this user only, and takes it
// all back.
#pragma once
#include "../core/base.h"

#include <shlobj.h>
#include <shlwapi.h>

#include <mutex>
#include <thread>

#include "../core/lang.h"
#include "../core/autostart.h"
#include "../core/settings.h"
#include "wallpaper_art.h"

namespace setup {

inline constexpr WCHAR kUninstall[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Furtheris";
inline constexpr WCHAR kThemes[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", kDesktop[] = L"Control Panel\\Desktop";

inline std::wstring Known(const KNOWNFOLDERID& id) {
    PWSTR path = nullptr;
    std::wstring result = SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &path)) && path ? path : L"";
    CoTaskMemFree(path);
    return result;
}
// Where Windows keeps programs of one user.
inline std::wstring Programs() {
    const std::wstring path = Known(FOLDERID_UserProgramFiles);
    return path.empty() ? Known(FOLDERID_LocalAppData) + L"\\Programs" : path;
}
inline std::wstring Folder() { return Programs() + L"\\Furtheris"; }
inline std::wstring Program() { return Folder() + L"\\Furtheris.exe"; }
inline std::wstring Shortcut() { return Known(FOLDERID_Programs) + L"\\Furtheris.lnk"; }
inline std::wstring Self() {
    WCHAR path[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return path;
}
inline bool IsInstalledHere() { return lstrcmpiW(Self().c_str(), Program().c_str()) == 0; }

inline std::wstring Text(PCWSTR key, PCWSTR name) {
    WCHAR value[1024] = L"";
    DWORD size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_SZ, nullptr, value, &size) == ERROR_SUCCESS ? value : L"";
}
inline int Number(PCWSTR key, PCWSTR name, int fallback) {
    DWORD value = 0, size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS ? (int)value : fallback;
}
inline void SetText(PCWSTR key, PCWSTR name, const std::wstring& value) {
    RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_SZ, value.c_str(), (DWORD)(value.size() + 1) * sizeof(WCHAR));
}
inline void SetNumber(PCWSTR key, PCWSTR name, DWORD value) { RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_DWORD, &value, sizeof(value)); }

// The version that's installed, or empty.
inline std::wstring Installed() {
    return GetFileAttributesW(Program().c_str()) == INVALID_FILE_ATTRIBUTES ? L"" : Text(kUninstall, L"DisplayVersion");
}

// ---- Our wallpaper, for who turns it on in settings ----

inline std::wstring OurWallpaper() { return DataFolder() + L"\\wallpaper.jpg"; }
inline std::wstring BeforeFile() { return DataFolder() + L"\\before.ini"; }  // How it was.
inline bool HasOurWallpaper() { return lstrcmpiW(Text(kDesktop, L"Wallpaper").c_str(), OurWallpaper().c_str()) == 0; }

inline void SetWallpaper(const std::wstring& path, const std::wstring& style, const std::wstring& tile) {
    SetText(kDesktop, L"WallpaperStyle", style);
    SetText(kDesktop, L"TileWallpaper", tile);
    SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, (PVOID)path.c_str(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
}

inline constexpr int kWallpaperLook = 2;  // 1 was blue, until 0.17.

inline void KeepWallpaper(const std::wstring& file) {
    WriteFileText(file, "\xFF\xFE", false);  // For names in any language.
    auto write = [&](PCWSTR name, const std::wstring& value) { WritePrivateProfileStringW(L"before", name, value.c_str(), file.c_str()); };
    write(L"wallpaper", Text(kDesktop, L"Wallpaper"));
    write(L"style", Text(kDesktop, L"WallpaperStyle"));
    write(L"tile", Text(kDesktop, L"TileWallpaper"));
}

inline void UseOurWallpaper() {
    const std::wstring file = BeforeFile();
    const bool there = HasOurWallpaper();
    if (there && GetPrivateProfileIntW(L"before", L"look", 1, file.c_str()) >= kWallpaperLook) {
        return;
    }
    if (!there) {
        KeepWallpaper(file);
    }
    const int w = std::max(GetSystemMetrics(SM_CXSCREEN), 640), h = std::max(GetSystemMetrics(SM_CYSCREEN), 480);
    if (wallpaper_art::Save(OurWallpaper(), w, h, wallpaper_art::Render(w, h, IsDark()))) {
        WritePrivateProfileStringW(L"before", L"look", std::to_wstring(kWallpaperLook).c_str(), file.c_str());
        SetWallpaper(OurWallpaper(), L"10", L"0");
    }
}

// The one from before. One that was chosen since stays.
inline void UseOwnWallpaper() {
    const std::wstring file = BeforeFile();
    if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return;
    }
    auto read = [&](PCWSTR name, PCWSTR fallback) {
        WCHAR value[1024] = L"";
        GetPrivateProfileStringW(L"before", name, fallback, value, ARRAYSIZE(value), file.c_str());
        return std::wstring(value);
    };
    if (HasOurWallpaper()) {
        SetWallpaper(read(L"wallpaper", L""), read(L"style", L"10"), read(L"tile", L"0"));
        // 0.11 changed the theme too.
        if (const std::wstring apps = read(L"apps", L""), system = read(L"system", L""); !apps.empty() && !system.empty()) {
            SetNumber(kThemes, L"AppsUseLightTheme", _wtoi(apps.c_str()));
            SetNumber(kThemes, L"SystemUsesLightTheme", _wtoi(system.c_str()));
            SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet", SMTO_ABORTIFHUNG, 1000, nullptr);
        }
    }
    DeleteFileW(file.c_str());
}

// Takes a moment, so not where windows are drawn.
inline void Wallpaper(bool ours) {
    std::thread([ours] {
        static std::mutex one;
        std::lock_guard lock(one);
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ours ? UseOurWallpaper() : UseOwnWallpaper();
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
    }).detach();
}

// ---- Installing ----

struct Choices {
    bool dock = true, apps = true, own = true, notes = true, cursor = true, widgets = true, start = true;
};

inline void Use(const Choices& c) {
    Settings s;
    s.Load();
    s.hideTaskbar = s.menuBar = c.dock;
    s.launchpad = c.apps;
    s.ownApps = s.files = s.dialogs = s.system = c.own;
    s.notifications = c.notes;
    s.cursor = c.cursor;
    if (!c.widgets || (!s.clock && !s.music)) {
        s.clock = s.music = c.widgets;
    }
    s.Save();
}
// What someone has now, for who installs over it.
inline Choices Now() {
    Settings s;
    s.Load();
    Choices c;
    c.dock = s.hideTaskbar, c.apps = s.launchpad, c.own = s.ownApps, c.notes = s.notifications, c.cursor = s.cursor;
    return c;
}

inline bool Copy(const std::wstring& from, const std::wstring& to) {
    // A program that still runs can't be replaced, but it can be renamed.
    if (GetFileAttributesW(to.c_str()) != INVALID_FILE_ATTRIBUTES && !DeleteFileW(to.c_str())) {
        MoveFileW(to.c_str(), Format(L"%s.old-%u", to.c_str(), GetTickCount()).c_str());
    }
    HANDLE in = CreateFileW(from.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    HANDLE out = CreateFileW(to.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    bool good = in != INVALID_HANDLE_VALUE && out != INVALID_HANDLE_VALUE;
    std::vector<BYTE> data(1 << 20);
    for (DWORD read = 1, written = 0; good && read;) {
        good = ReadFile(in, data.data(), (DWORD)data.size(), &read, nullptr) && (!read || (WriteFile(out, data.data(), read, &written, nullptr) && written == read));
    }
    for (HANDLE h : {in, out}) {
        if (h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
        }
    }
    return good;
}
inline void CleanOld() {
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW((Program() + L".old-*").c_str(), &data);
    for (BOOL more = find != INVALID_HANDLE_VALUE; more; more = FindNextFileW(find, &data)) {
        DeleteFileW((Folder() + L"\\" + data.cFileName).c_str());
    }
    if (find != INVALID_HANDLE_VALUE) {
        FindClose(find);
    }
}

inline void Register() {
    const std::wstring program = Program();
    SetText(kUninstall, L"DisplayName", L"Furtheris");
    SetText(kUninstall, L"DisplayVersion", kVersion);
    SetText(kUninstall, L"Publisher", L"janu832");
    SetText(kUninstall, L"DisplayIcon", program);
    SetText(kUninstall, L"InstallLocation", Folder());
    SetText(kUninstall, L"UninstallString", L"\"" + program + L"\" --uninstall");
    SetNumber(kUninstall, L"NoModify", 1);
    SetNumber(kUninstall, L"NoRepair", 1);
    SetNumber(kUninstall, L"EstimatedSize", 3000);
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) && SUCCEEDED(link->SetPath(program.c_str())) &&
        SUCCEEDED(link.As(&file))) {
        file->Save(Shortcut().c_str(), TRUE);
    }
}

// Whoever runs has to be closed before. Returns whether it's there now.
inline bool Install(const Choices& choices) {
    if (Programs().size() < 3 || Programs()[1] != L':') {
        return false;
    }
    CreateDirectoryW(Programs().c_str(), nullptr);
    CreateDirectoryW(Folder().c_str(), nullptr);
    if (!IsInstalledHere() && !Copy(Self(), Program())) {
        Log(Format(L"The program can't be copied: %u", GetLastError()));
        return false;
    }
    Use(choices);
    Register();
    if (choices.start) {
        autostart::Write(Program());
    } else {
        autostart::Remove();
    }
    return true;
}
// Only a newer program. Everything that was chosen stays.
inline bool Update() {
    const bool start = !Text(autostart::kKey, L"Furtheris").empty();
    if (!Copy(Self(), Program())) {
        return false;
    }
    Register();
    if (start) {
        autostart::Write(Program());
    }
    return true;
}

// ---- And back ----

// All but the program itself, which still runs. Notes and settings stay in `DataFolder()`.
inline void TakeBack() {
    UseOwnWallpaper();
    Settings s;
    s.Load();
    s.wallpaper = false;
    s.Save();
    autostart::Remove();
    DeleteFileW(Shortcut().c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, kUninstall);
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\Furtheris.Text");  // Text files opened in our Notes.
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Furtheris\\Capabilities");
    RegDeleteKeyValueW(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", L"Furtheris");
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

// From a copy elsewhere, once the program has ended. Only what's ours, by name.
inline void Finish(DWORD pid) {
    if (HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid)) {
        WaitForSingleObject(process, 20000);
        CloseHandle(process);
    }
    for (int i = 0; i < 40 && !DeleteFileW(Program().c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND; i++) {
        Sleep(250);
    }
    CleanOld();
    RemoveDirectoryW(Folder().c_str());  // Only if it's empty.
}

}  // namespace setup
