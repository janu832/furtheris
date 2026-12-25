// For taking a film on a PC that somebody uses. Everything of theirs stays where it
// is, below a stage that covers the screen: only programs from the same folder as
// this one are in the film, with files and settings from a folder of its own (FURTHERIS_FILM).
// Not in the program that people get.
#pragma once
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>

#include <string>

namespace film {

#ifdef FILM
inline const std::wstring& Root() {
    static const std::wstring root = [] {
        WCHAR path[MAX_PATH] = L"";
        const DWORD n = GetEnvironmentVariableW(L"FURTHERIS_FILM", path, MAX_PATH);
        return std::wstring(path, n < MAX_PATH ? n : 0);
    }();
    return root;
}
inline HWND Stage() {
    static HWND stage = nullptr;
    if (!Root().empty() && !IsWindow(stage)) {
        stage = FindWindowW(L"FurtherisStage", nullptr);
    }
    return stage;
}
// The folder of a program, with the "\" at its end.
inline std::wstring FolderOf(DWORD pid) {
    WCHAR path[1024] = L"";
    DWORD size = 1024;
    if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        if (!QueryFullProcessImageNameW(process, 0, path, &size)) {
            path[0] = 0;
        }
        CloseHandle(process);
    }
    std::wstring folder = path;
    return folder.substr(0, folder.rfind(L'\\') + 1);
}
inline bool Theirs(HWND window) {
    static const std::wstring ours = FolderOf(GetCurrentProcessId());
    const HWND stage = Stage();
    if (!stage || !window || window == stage) {
        return false;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    return pid != GetCurrentProcessId() && _wcsicmp(FolderOf(pid).c_str(), ours.c_str()) != 0;
}
inline HWND Desktop() { return Stage() ? Stage() : GetShellWindow(); }
// What's right above the stage, for the widgets.
inline HWND Bottom(HWND window) {
    const HWND stage = Stage(), above = stage ? GetWindow(stage, GW_HWNDPREV) : HWND_BOTTOM;
    return above == window ? GetWindow(window, GW_HWNDPREV) : above;
}
// Programs that every PC has. The others say something about who uses it.
inline bool IsPlain(const std::wstring& name) {
    static constexpr PCWSTR all[] = {L"Registry", L"System", L"explorer.exe", L"dwm.exe", L"svchost.exe", L"csrss.exe", L"lsass.exe", L"services.exe", L"winlogon.exe",
                                     L"SearchHost.exe", L"RuntimeBroker.exe", L"audiodg.exe", L"spoolsv.exe", L"ctfmon.exe", L"sihost.exe", L"taskhostw.exe", L"Furtheris.exe"};
    for (PCWSTR one : all) {
        if (_wcsicmp(name.c_str(), one) == 0) {
            return true;
        }
    }
    return Root().empty();
}
inline HRESULT WINAPI KnownFolder(REFKNOWNFOLDERID id, DWORD flags, HANDLE token, PWSTR* path) {
    PCWSTR name = nullptr;
    if (!Root().empty()) {
        name = id == FOLDERID_Desktop ? L"\\Desktop" : id == FOLDERID_Downloads ? L"\\Downloads" : id == FOLDERID_Documents ? L"\\Documents" :
               id == FOLDERID_Pictures ? L"\\Pictures" : id == FOLDERID_Music ? L"\\Music" : id == FOLDERID_Videos ? L"\\Videos" : id == FOLDERID_Profile ? L"" : nullptr;
    }
    return name ? SHStrDupW((Root() + L"\\Users\\Alex" + name).c_str(), path) : SHGetKnownFolderPath(id, flags, token, path);
}
#else
inline std::wstring Root() { return {}; }
inline bool Theirs(HWND) { return false; }
inline HWND Desktop() { return GetShellWindow(); }
inline HWND Bottom(HWND) { return HWND_BOTTOM; }
inline bool IsPlain(const std::wstring&) { return true; }
#endif

}  // namespace film

#ifdef FILM
#define SHGetKnownFolderPath film::KnownFolder
// The film is in English, with the days and the hours too.
#undef LOCALE_NAME_USER_DEFAULT
#define LOCALE_NAME_USER_DEFAULT L"en-US"
#define GetUserDefaultGeoName(text, size) (wcscpy_s(text, size, L"US"), 3)
#endif
