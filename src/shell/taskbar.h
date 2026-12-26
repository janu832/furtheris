// Hides the Windows taskbar, and always brings it back.
#pragma once
#include <atomic>
#include <thread>

#include "../core/away.h"
#include "../core/base.h"
#include "edges.h"

namespace taskbar {

inline std::wstring StateFile() {
    return DataFolder() + L"\\taskbar.state";
}

// The taskbar of Windows, and not ours with the same name (see tray.h).
inline constexpr PCWSTR kOurs = L"FurtherisTray";
inline HWND Main() {
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"Shell_TrayWnd", nullptr));) {
        if (!GetPropW(w, kOurs)) {
            return w;
        }
    }
    return nullptr;
}

inline void ForEach(void (*action)(HWND)) {
    if (HWND main = Main()) {
        action(main);
    }
    HWND other = nullptr;
    while ((other = FindWindowExW(nullptr, other, L"Shell_SecondaryTrayWnd", nullptr))) {
        action(other);
    }
}

inline void SetAutoHide(LPARAM state) {
    APPBARDATA data{sizeof(data)};
    data.hWnd = Main();
    data.lParam = state;
    SHAppBarMessage(ABM_SETSTATE, &data);
}

// The setting from before we changed it, kept in a file for after a crash.
inline LPARAM SavedState() {
    HANDLE file = CreateFileW(StateFile().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return -1;
    }
    char digit = 0;
    DWORD read = 0;
    ReadFile(file, &digit, 1, &read, nullptr);
    CloseHandle(file);
    return read == 1 && digit >= '0' && digit <= '3' ? digit - '0' : -1;
}

// While Windows is starting, see `Await`.
inline std::atomic<bool> g_arriving = false, g_answers = true;

// Called again and again, as Explorer can restart or show it by itself.
inline void Hide(bool again = false) {
    if (!Main() || g_arriving) {
        return;
    }
    if (SavedState() < 0) {
        APPBARDATA data{sizeof(data)};
        LPARAM state = (LPARAM)SHAppBarMessage(ABM_GETSTATE, &data) & 3;
        WriteFileText(StateFile(), std::string(1, (char)('0' + state)), false);
    }
    static HWND done = nullptr;
    HWND main = Main();
    if (main != done || again) {
        // Gives the space it takes to maximized windows.
        SetAutoHide(ABS_AUTOHIDE);
        done = main;
        Log(L"Taskbar hidden");
    }
    ForEach([](HWND window) {
        if (IsWindowVisible(window)) {
            ShowWindowAsync(window, SW_HIDE);
        }
    });
}

// Right after signing in, Explorer is still on its way. Waits for its taskbar, which
// comes before the desktop can be seen, and lets the driver of the graphics card be
// read from the disk meanwhile.
inline void Await(bool hide) {
    const ULONGLONG from = GetTickCount64();
    if (!Main()) {
        std::thread([] {
            ComPtr<ID3D11Device> device;
            D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, nullptr);
        }).detach();
    }
    while (!Main() && GetTickCount64() - from < 30000) {
        Sleep(5);
    }
    Log(Format(L"The taskbar was there after %llu ms", GetTickCount64() - from));
    g_answers = false;
    g_arriving = hide;
    std::thread([hide] {
        // Explorer shows it when it's done, and is asked about nothing until then.
        const ULONGLONG until = GetTickCount64() + 6000;
        std::thread([] {
            DWORD_PTR result;
            SendMessageTimeoutW(Main(), WM_NULL, 0, 0, SMTO_NORMAL, 20000, &result);
            g_answers = true;
        }).detach();
        while (hide && g_arriving && (GetTickCount64() < until || !g_answers)) {
            ForEach([](HWND window) {
                if (IsWindowVisible(window)) {
                    ShowWindowAsync(window, SW_HIDE);
                }
            });
            Sleep(10);
        }
        g_arriving = false;  // From here on, `Hide` does it.
    }).detach();
}

inline void Restore() {
    g_arriving = false;
    LPARAM state = SavedState();
    if (state < 0) {
        return;  // We never hid it.
    }
    ForEach([](HWND window) { ShowWindowAsync(window, SW_SHOWNA); });
    SetAutoHide(state);
    DeleteFileW(StateFile().c_str());
}

// Leaves the desktop like it was before us.
inline void RestoreAll() {
    edges::Clean();
    Restore();
}

// `process` gets a handle that has to be closed.
inline bool Spawn(const std::wstring& arguments, HANDLE* process = nullptr) {
    WCHAR path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring command = L"\"" + std::wstring(path) + L"\" " + arguments;
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(path, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        const DWORD error = GetLastError();
        Log(Format(L"Couldn't start %s: error %u", command.c_str(), error));
        return false;
    }
    CloseHandle(pi.hThread);
    if (process) {
        *process = pi.hProcess;
    } else {
        CloseHandle(pi.hProcess);
    }
    return true;
}

// The same, without waiting for it.
inline void Start(const std::wstring& arguments) {
    away::Do([arguments] { Spawn(arguments); });
}

// Someone who brings the taskbar back, however this process ends.
inline bool SpawnWatcher() { return Spawn(Format(L"--watch %u", GetCurrentProcessId())); }

// Waits in a process of its own until `pid` is gone, however that happens.
// Returns whether everything had to be brought back.
inline bool Watch(DWORD pid) {
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (process) {
        WaitForSingleObject(process, INFINITE);
        CloseHandle(process);
    }
    // Explorer may be restarting at the same time.
    for (int i = 0; i < 20 && !Main(); i++) {
        Sleep(500);
    }
    // Not if it was started again in the meantime: that one has a watcher too.
    HANDLE running = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\FurtherisRunning");
    if (running) {
        CloseHandle(running);
        return false;
    }
    RestoreAll();
    return true;
}

}  // namespace taskbar
