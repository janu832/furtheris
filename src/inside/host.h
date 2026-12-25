// Brings our look into the Notepad of Windows, and takes it out again.
#pragma once
#include <algorithm>
#include <map>
#include <mutex>
#include <vector>
#include <tlhelp32.h>
#include <xamlom.h>

#include "../core/settings.h"
#include "../shell/apps.h"
#include "../shell/taskbar.h"
#include "inside.h"

namespace inside {

// Apps that get our look. Each can be switched off, and is after a crash.
struct Target {
    PCWSTR window;           // The class of its windows.
    PCWSTR program, folder;  // The end of its path, and what has to be in it.
    bool Settings::*flag;
};
inline constexpr Target kTargets[] = {
    // The old Notepad has nothing that could be changed like this.
    {L"Notepad", L"\\notepad.exe", L"\\WindowsApps\\", &Settings::notepad},
    {L"CabinetWClass", L"\\explorer.exe", L"\\Windows\\", &Settings::explorer},
};

// How the app is built is written next to Furtheris.exe, to be looked at.
inline std::wstring ReportPath() {
    WCHAR path[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring file = path;
    file = file.substr(0, file.find_last_of(L'\\') + 1) + L"furtheris-notatnik.txt";
    HANDLE test = CreateFileW(file.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (test == INVALID_HANDLE_VALUE) {
        return DataFolder() + L"\\furtheris-notatnik.txt";
    }
    CloseHandle(test);
    return file;
}
inline void Report(const std::wstring& line) {
    Log(L"Inside: " + line);
    HANDLE file = CreateFileW(ReportPath().c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        const std::string text = Utf8(line) + "\r\n";
        DWORD written;
        WriteFile(file, text.data(), (DWORD)text.size(), &written, nullptr);
        CloseHandle(file);
    }
}

inline std::map<std::wstring, std::wstring> ModulesOf(DWORD pid) {
    std::map<std::wstring, std::wstring> modules;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
    if (snapshot != INVALID_HANDLE_VALUE) {
        MODULEENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        for (BOOL ok = Module32FirstW(snapshot, &entry); ok; ok = Module32NextW(snapshot, &entry)) {
            std::wstring name = entry.szModule;
            CharLowerBuffW(name.data(), (DWORD)name.size());
            modules[name] = entry.szExePath;
        }
        CloseHandle(snapshot);
    }
    return modules;
}

inline std::wstring VersionOf(const std::wstring& path) {
    DWORD ignored, size = GetFileVersionInfoSizeW(path.c_str(), &ignored);
    std::vector<BYTE> data(size);
    VS_FIXEDFILEINFO* info = nullptr;
    UINT length = 0;
    if (!size || !GetFileVersionInfoW(path.c_str(), 0, size, data.data()) || !VerQueryValueW(data.data(), L"\\", (void**)&info, &length)) {
        return L"?";
    }
    return Format(L"%u.%u.%u.%u", HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS), HIWORD(info->dwFileVersionLS),
                  LOWORD(info->dwFileVersionLS));
}

// The part for the other app is kept inside of Furtheris.exe.
inline std::wstring Unpack() {
    HRSRC found = FindResourceW(nullptr, L"INSIDE", RT_RCDATA);
    HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
    const char* bytes = loaded ? (const char*)LockResource(loaded) : nullptr;
    if (!bytes) {
        return L"";
    }
    const std::string data(bytes, SizeofResource(nullptr, found));
    size_t mix = 14695981039346656037ull;
    for (unsigned char c : data) {
        mix = (mix ^ c) * 1099511628211ull;
    }
    const std::wstring folder = DataFolder() + L"\\inside", name = Format(L"%016llx.dll", (unsigned long long)mix), path = folder + L"\\" + name;
    CreateDirectoryW(folder.c_str(), nullptr);
    // Older ones go, unless an app still has them.
    WIN32_FIND_DATAW old;
    HANDLE find = FindFirstFileW((folder + L"\\*.dll").c_str(), &old);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if (name != old.cFileName) {
                DeleteFileW((folder + L"\\" + old.cFileName).c_str());
            }
        } while (FindNextFileW(find, &old));
        FindClose(find);
    }
    if (ReadFileText(path) != data) {
        WriteFileText(path, data, false);
    }
    return ReadFileText(path) == data ? path : L"";
}

// In a process of its own, as it loads parts of the app's framework.
inline int Enter(DWORD pid) {
    using Initialize = HRESULT(WINAPI*)(PCWSTR, DWORD, PCWSTR, PCWSTR, CLSID, PCWSTR);
    std::map<std::wstring, std::wstring> modules;
    for (int i = 0; i < 400; i++) {
        modules = ModulesOf(pid);
        if (modules.contains(L"microsoft.ui.xaml.dll") && modules.contains(L"microsoft.internal.frameworkudk.dll")) {
            break;
        }
        Sleep(25);
    }
    Report(L"");
    Report(L"== Furtheris, " + Format(L"%u", pid) + L" ==");
    for (PCWSTR name : {L"notepad.exe", L"explorer.exe", L"microsoft.ui.xaml.dll", L"microsoft.internal.frameworkudk.dll", L"windows.ui.xaml.dll"}) {
        if (modules.contains(name)) {
            Report(std::wstring(name) + L" " + VersionOf(modules[name]));
        }
    }
    if (!modules.contains(L"microsoft.internal.frameworkudk.dll")) {
        Report(Format(L"no framework, %zu modules", modules.size()));
        return 1;
    }
    const std::wstring part = Unpack();
    HMODULE framework = LoadLibraryExW(modules[L"microsoft.internal.frameworkudk.dll"].c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    auto initialize = framework ? (Initialize)(void*)GetProcAddress(framework, "InitializeXamlDiagnosticsEx") : nullptr;
    if (part.empty() || !initialize) {
        Report(Format(L"not ready: part %d, framework %d, error %u", !part.empty(), framework != nullptr, GetLastError()));
        return 1;
    }
    // The window may still be starting, and each has a number.
    HRESULT hr = E_FAIL;
    const ULONGLONG start = GetTickCount64();
    for (HRESULT last = S_OK; GetTickCount64() - start < 12000; last = hr) {
        int i = 1;
        for (; i <= 8; i++) {
            hr = initialize(Format(L"WinUIVisualDiagConnection%d", i).c_str(), pid, L"Microsoft.UI.Xaml.dll", part.c_str(), kTap,
                            ReportPath().c_str());
            if (hr != HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) {
                break;
            }
        }
        if (hr != last || SUCCEEDED(hr)) {
            Report(Format(L"connection %d: 0x%08X after %d ms", i, hr, (int)(GetTickCount64() - start)));
        }
        // Another failure than "not there yet" may also come from being early.
        if (SUCCEEDED(hr) || (hr != HRESULT_FROM_WIN32(ERROR_NOT_FOUND) && GetTickCount64() - start > 3000)) {
            break;
        }
        Sleep(25);
    }
    if (FAILED(hr)) {
        Report(Format(L"not connected: 0x%08X", hr));
        return 1;
    }
    for (int i = 0; i < 400; i++) {
        if (HANDLE event = OpenEventW(SYNCHRONIZE, FALSE, StopName(pid).c_str())) {
            CloseHandle(event);
            return 0;
        }
        Sleep(10);
    }
    Report(L"connected, but our part didn't start");
    return 1;
}

inline std::vector<DWORD> ProcessesOf(const Target& target) {
    std::vector<DWORD> pids;
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, target.window, nullptr));) {
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        if (pid && std::find(pids.begin(), pids.end(), pid) == pids.end()) {
            pids.push_back(pid);
        }
    }
    return pids;
}

inline bool Signal(const std::wstring& name) {
    HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, name.c_str());
    if (!event) {
        return false;
    }
    SetEvent(event);
    CloseHandle(event);
    return true;
}
inline bool IsProgram(HANDLE process, const Target& target) {
    WCHAR path[1024] = L"";
    DWORD size = 1024;
    return QueryFullProcessImageNameW(process, 0, path, &size) && StrStrIW(path, target.folder) && Lower(path).ends_with(target.program);
}

inline bool Exists(const std::wstring& event) {
    HANDLE handle = OpenEventW(SYNCHRONIZE, FALSE, event.c_str());
    if (handle) {
        CloseHandle(handle);
    }
    return handle != nullptr;
}

// An app that was open while Furtheris was updated still has the part from before.
inline bool HasOlderPart(DWORD pid) {
    static const std::wstring part = Unpack();
    return Exists(StopName(pid)) && !Exists(BuildName(pid, part));
}

// A window has just been made, and isn't visible yet. Our part gets into its
// thread at once, by a hook only for that, and holds the window back until it
// has our look. By itself, it shows the window after two seconds at most.
class Early {
   public:
    // From the thread that hears of new windows.
    void Created(HWND window) {
        WCHAR name[32] = L"";
        GetClassNameW(window, name, ARRAYSIZE(name));
        const Target* target = nullptr;
        for (const Target& t : kTargets) {
            target = g_settings.*t.flag && wcscmp(name, t.window) == 0 ? &t : target;
        }
        if (!target) {
            return;
        }
        DWORD pid = 0;
        const DWORD thread = GetWindowThreadProcessId(window, &pid);
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!process) {
            return;
        }
        const bool wanted = IsProgram(process, *target) && !HasOlderPart(pid) &&
                            // File Explorer always runs. Before we're in it, there's nothing to wait for.
                            (target->flag != &Settings::explorer || Exists(StopName(pid)));
        CloseHandle(process);
        std::lock_guard lock(m_mutex);
        if (!wanted || std::any_of(m_hooks.begin(), m_hooks.end(), [&](const Hook& h) { return h.thread == thread; })) {
            return;
        }
        if (!m_part) {
            m_part = LoadLibraryW(Unpack().c_str());
        }
        auto proc = m_part ? (HOOKPROC)(void*)GetProcAddress(m_part, "FurtherisEarly") : nullptr;
        if (HHOOK hook = proc ? SetWindowsHookExW(WH_CALLWNDPROC, proc, m_part, thread) : nullptr) {
            m_hooks.push_back({hook, thread, GetTickCount64()});
        }
    }
    // The hooks go soon.
    void Clean(bool all = false) {
        std::lock_guard lock(m_mutex);
        std::erase_if(m_hooks, [&](const Hook& h) { return (all || GetTickCount64() - h.since > 3000) && (UnhookWindowsHookEx(h.hook), true); });
    }

   private:
    struct Hook {
        HHOOK hook;
        DWORD thread;
        ULONGLONG since;
    };
    std::mutex m_mutex;
    std::vector<Hook> m_hooks;
    HMODULE m_part = nullptr;
};

// Everything back to normal. Also called after Furtheris has crashed.
inline void Leave(const Target& target) {
    for (DWORD pid : ProcessesOf(target)) {
        Signal(StopName(pid));
    }
    if (target.flag == &Settings::explorer) {
        // It also runs without any window.
        DWORD pid = 0;
        if (GetWindowThreadProcessId(GetShellWindow(), &pid)) {
            Signal(StopName(pid));
        }
    }
}
inline void LeaveAll() {
    for (const Target& target : kTargets) {
        Leave(target);
    }
}

// Watches for new Notepads. If one crashes with us inside, it stays away.
class Host {
   public:
    bool older = false;  // It has to be closed and opened for the newest look.

    explicit Host(const Target& target) : m_target(target) {}
    Host(const Host&) = delete;
    ~Host() {
        for (auto& [pid, app] : m_apps) {
            CloseHandle(app.process);
        }
        Leave(m_target);
        if (m_here) {
            if (m_owned) ReleaseMutex(m_here);
            CloseHandle(m_here);
        }
    }

    // Every now and then. Returns true if it has switched itself off.
    bool Look() {
        if (!m_owned) {
            m_here = m_here ? m_here : CreateMutexW(nullptr, FALSE, kHere);
            const DWORD got = m_here ? WaitForSingleObject(m_here, 0) : WAIT_FAILED;
            m_owned = got == WAIT_OBJECT_0 || got == WAIT_ABANDONED;
            if (m_here && !m_owned) {
                return false;  // An older Furtheris is just leaving.
            }
        }
        older = false;
        for (auto at = m_apps.begin(); at != m_apps.end();) {
            DWORD code = 0;
            if (WaitForSingleObject(at->second.process, 0) != WAIT_OBJECT_0) {
                ++at;
                continue;
            }
            GetExitCodeProcess(at->second.process, &code);
            CloseHandle(at->second.process);
            const bool entered = at->second.entered;
            at = m_apps.erase(at);
            if (entered && code >= 0xC0000000) {
                Report(Format(L"it crashed with 0x%08X, so this is off now", code));
                g_settings.*m_target.flag = false;
                g_settings.Save();
                Leave(m_target);
                m_on = false;
                return true;
            }
        }
        if (g_settings.*m_target.flag != m_on) {
            m_on = g_settings.*m_target.flag;
            if (!m_on) {
                Leave(m_target);
                for (auto& [pid, app] : m_apps) {
                    app.entered = false;
                }
            }
        }
        if (!m_on) {
            return false;
        }
        for (DWORD pid : ProcessesOf(m_target)) {
            App& app = m_apps[pid];
            if (!app.process) {
                app.process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
                if (!app.process) {
                    m_apps.erase(pid);
                    continue;
                }
                app.wanted = IsProgram(app.process, m_target);
                app.since = GetTickCount64();
            }
            if (app.wanted && !app.checked && GetTickCount64() - app.since > 3000 && Exists(StopName(pid))) {
                app.checked = true;
                app.older = HasOlderPart(pid);
                if (app.older) {
                    Report(Format(L"%u has our part from before", pid));
                }
            }
            older |= app.older;
            if (app.wanted && !app.entered) {
                app.entered = true;
                Announce();
                if (!Signal(GoName(pid))) {
                    taskbar::Spawn(Format(L"--inside %u", pid));
                }
            }
        }
        return false;
    }

   private:
    // For parts of an older build, which hand over to this one.
    static void Announce() {
        static const std::wstring part = Unpack();
        WritePrivateProfileStringW(L"inside", L"part", part.substr(part.find_last_of(L'\\') + 1).c_str(), (DataFolder() + L"\\settings.ini").c_str());
    }

    struct App {
        HANDLE process = nullptr;
        bool wanted = false, entered = false, checked = false, older = false;
        ULONGLONG since = 0;
    };
    const Target& m_target;
    std::map<DWORD, App> m_apps;
    bool m_on = true;
    HANDLE m_here = nullptr;
    bool m_owned = false;
};

}  // namespace inside
