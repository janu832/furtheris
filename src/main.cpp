// Furtheris: a glass shell for Windows 11. https://github.com/janu832
#include "core/base.h"
#include "core/autostart.h"

#include "airdrop/network.h"
#include "airdrop/open.h"
#include "apps/apps.h"
#include "apps/hand_back.h"
#include "cursor/host.h"
#include "frames/test_window.h"
#include "inside/host.h"
#include "shell/render_test.h"
#include "setup/wizard.h"
#include "shots/shots.h"
#include "shell/shell.h"

// Ends another one, also an older version, so that a new one just works.
static void CloseOther(PCWSTR dock, PCWSTR mutex) {
    for (int i = 0; i < 100; i++) {
        HWND window = FindWindowW(dock, nullptr);
        if (!window) {
            // It may be on its way out.
            HANDLE running = OpenMutexW(SYNCHRONIZE, FALSE, mutex);
            if (!running) {
                return;
            }
            CloseHandle(running);
            Sleep(100);
            continue;
        }
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
        PostMessageW(window, WM_CLOSE, 0, 0);
        if (process) {
            WaitForSingleObject(process, 3000);
            CloseHandle(process);
        } else {
            Sleep(300);
        }
    }
}

// Open windows of our apps would stay like they were in the version before.
// The notepad keeps its text, and files that are being copied are finished.
static void CloseApps(bool forGood) {
    if (forGood) {
        handback::All();  // What they show stays open in File Explorer.
    }
    std::vector<HWND> windows;
    for (PCWSTR name : {L"FurtherisSystem", kFilesClass, kNotesClass}) {
        for (HWND window = nullptr; (window = FindWindowExW(nullptr, window, name, nullptr));) {
            if (!GetPropW(window, kPickMark)) {  // Or another app waits for this one.
                windows.push_back(window);
            }
        }
    }
    std::vector<HANDLE> running;
    for (HWND window : windows) {
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        if (HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid)) {
            running.push_back(process);
        }
        PostMessageW(window, WM_CLOSE, 0, 0);
    }
    const ULONGLONG until = GetTickCount64() + 2000;
    for (HANDLE process : running) {
        const ULONGLONG now = GetTickCount64();
        WaitForSingleObject(process, now < until ? (DWORD)(until - now) : 0);
        CloseHandle(process);
    }
}

static void CloseAnyVersion() {
    // This one first: it holds the old name too, and that one would be waited for in vain.
    CloseOther(L"FurtherisDock", L"Local\\FurtherisRunning");
    CloseOther(legacy::kDock, legacy::kRunning);
}

// The task that starts us may be missing: it was made by an older version, or not at all.
static void KeepTask() {
    Sleep(8000);
    if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
        if (!autostart::HasTask(autostart::Own()) && autostart::IsOn()) {
            autostart::AddTask(autostart::Own());
        }
        CoUninitialize();
    }
}

// What to do when it's started without being told. From its own folder it just
// runs. Elsewhere it was downloaded, and asks.
static std::wstring ModeWhenStarted() {
    const std::wstring installed = setup::Installed();
    if (setup::IsInstalledHere()) {
        return L"--run";
    }
    return installed.empty() ? L"--setup" : installed == kVersion ? L"--installed" : L"--update";
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int argc = 0;
    PWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const std::wstring mode = argc > 1 ? argv[1] : ModeWhenStarted();

    if (mode == L"--uninstall-finish" && argc > 2) {
        setup::Finish((DWORD)_wtoi(argv[2]));
        return 0;
    }
    if (mode == admin::kMode && argc > 3) {
        return (int)admin::Do(argv[2], argv[3], argc > 4 ? argv[4] : L"");
    }
    if (mode == L"--installed") {
        ShellExecuteW(nullptr, nullptr, setup::Program().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return 0;
    }

    // From the task and from the list of startup apps. Whichever comes first.
    const bool logon = mode == autostart::kLogon;
    if (logon) {
        HANDLE running = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\FurtherisRunning");
        if (running) {
            CloseHandle(running);
        }
        if (running || autostart::Listed().empty() || !autostart::IsAllowed()) {
            return 0;
        }
    }

    if (mode == L"--watch" && argc > 2) {
        // Started once more, so that it isn't a child of the dock, and doesn't
        // end together with it in Task Manager.
        return taskbar::Spawn(std::wstring(L"--watch-detached ") + argv[2]) ? 0 : 1;
    }
    if (mode == L"--watch-detached" && argc > 2) {
        if (taskbar::Watch((DWORD)_wtoi(argv[2]))) {
            inside::LeaveAll();
            toast_window::Hide(false);
            cursor::ShowSystem();
            dialogs::UnhideAll();
            if (!handback::IsReplaced()) {
                handback::All();
            }
        }
        return 0;
    }
    if (mode == L"--airdrop") {
        std::vector<std::wstring> paths;
        for (int i = 2; i < argc; i++) {
            WCHAR full[2048] = L"";
            if (GetFullPathNameW(argv[i], ARRAYSIZE(full), full, nullptr)) {
                paths.push_back(full);
            }
        }
        return airdrop::OpenWindow(paths) ? 0 : 1;
    }
    if (mode == L"--airdrop-allow") {
        // As an administrator, see airdrop::firewall::Ask.
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        const HRESULT hr = airdrop::firewall::Allow();
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
        return FAILED(hr);
    }
    if (mode == L"--cursor" && argc > 2) {
        g_settings.Load();
        return cursor::Run((DWORD)_wtoi(argv[2]));
    }
    if (mode == L"--inside" && argc > 2) {
        return inside::Enter((DWORD)_wtoi(argv[2]));
    }
    if (mode == L"--restore") {
        taskbar::RestoreAll();
        toast_window::Hide(false);
        inside::LeaveAll();
        cursor::ShowSystem();
        dialogs::UnhideAll();
        return 0;
    }

    g_studio = g_film || (argc > 1 && lstrcmpW(argv[argc - 1], L"--studio") == 0);

    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    int result = 0;
    if (apps::IsApp(mode)) {
        OleInitialize(nullptr);
        result = apps::Run(mode, std::vector<std::wstring>(argv + 2, argv + argc));
        OleUninitialize();
    } else if (mode == L"--capture") {
        g_testDraw = g_studio && !g_film;
        OleInitialize(nullptr);  // For dragging the picture into other programs.
        result = shots::Run(argc > 2 ? argv[2] : L"bar");
        OleUninitialize();
    } else if (mode == L"--setup" || mode == L"--update" || mode == L"--uninstall") {
        g_settings.Load();
        g_language = g_settings.language;
        setup::Wizard wizard;
        wizard.stopRunning = [removes = mode == L"--uninstall"] {
            const HANDLE replacing = removes ? nullptr : CreateMutexW(nullptr, FALSE, handback::kReplacing);
            CloseAnyVersion();
            CloseApps(removes);
            taskbar::RestoreAll();
            if (replacing) {
                CloseHandle(replacing);
            }
        };
        result = wizard.Run(mode == L"--setup" ? setup::Wizard::kInstall : mode == L"--update" ? setup::Wizard::kUpdate : setup::Wizard::kRemove);
    } else if (mode == L"--test-window") {
        RunTestWindow();
    } else if (mode == L"--render-test" && argc > 5) {
        g_settings.iconStyle = argc > 7 ? _wtoi(argv[7]) : 0;
        g_settings.clearness = argc > 8 ? (float)_wtof(argv[8]) : g_settings.clearness;
        HRESULT hr = RenderTest(argv[2], argv[3], _wtoi(argv[4]) != 0, (float)_wtof(argv[5]),
                                argc > 6 ? (float)_wtof(argv[6]) : 42);
        if (FAILED(hr)) {
            Log(Format(L"Render test: 0x%08X", hr));
        }
        result = FAILED(hr);
    } else if (mode == L"--film-dock" && argc > 4) {
        result = FAILED(FilmDock(argv[2], argv[3], _wtoi(argv[4])));
    } else if (mode == L"--film-cursor" && argc > 4) {
        result = FAILED(FilmCursor(argv[2], argv[3], _wtoi(argv[4])));
    } else if (mode == L"--render-cursor" && argc > 3) {
        result = FAILED(RenderCursor(argv[2], argv[3]));
    } else if (mode == L"--render-music" && argc > 7) {
        g_dark = _wtoi(argv[4]) != 0;
        g_settings.musicLook = std::clamp(_wtoi(argv[5]), 0, music_face::kLooks - 1);
        g_settings.musicTint = std::clamp(_wtoi(argv[6]), 0, clock_face::kTintCount - 1);
        g_settings.musicSize = (float)_wtof(argv[7]);
        result = FAILED(RenderMusic(argv[2], argv[3], argc > 8 ? argv[8] : nullptr, 1.5f));
    } else if (mode == L"--render-clock" && argc > 7) {
        auto number = [&](int i, int fallback) { return argc > i ? _wtoi(argv[i]) : fallback; };
        g_dark = number(4, 0) != 0;
        g_settings.clockLook = std::clamp(number(5, 0), 0, clock_face::kLooks - 1);
        g_settings.clockTint = std::clamp(number(6, 0), 0, clock_face::kTintCount - 1);
        g_settings.clockSize = (float)number(7, 150);
        SYSTEMTIME t;
        GetLocalTime(&t);
        t.wHour = (WORD)number(8, 10), t.wMinute = (WORD)number(9, 9), t.wSecond = (WORD)number(10, 36);
        result = FAILED(RenderClock(argv[2], argv[3], t, 1.5f));
    } else {
        // So that our windows of files stay for this one.
        const HANDLE replacing = CreateMutexW(nullptr, FALSE, handback::kReplacing);
        CloseAnyVersion();
        if (!g_film) {
            setup::CleanOld();
        }
        HANDLE running = CreateMutexW(nullptr, FALSE, L"Local\\FurtherisRunning");
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            return 0;  // Two were started at the same time.
        }
        // For the old one's watcher, so that it doesn't bring the taskbar back now.
        HANDLE runningToo = CreateMutexW(nullptr, FALSE, legacy::kRunning);
        if (replacing) {
            CloseHandle(replacing);
        }
        edges::Clean();  // After a crash.
        cursor::SystemCursor::Repair();
        if (!g_film && (setup::IsInstalledHere() || setup::Installed().empty())) {
            autostart::Update();
        }
        // The one before stays too, as it tells how the last time ended.
        MoveFileExW((DataFolder() + L"\\log.txt").c_str(), (DataFolder() + L"\\log.old.txt").c_str(), MOVEFILE_REPLACE_EXISTING);
        DeleteFileW(inside::ReportPath().c_str());
        Log(std::wstring(L"Furtheris ") + kVersion);
        if (logon) {
            Log(Format(L"Started %.1f s after signing in", autostart::SinceSignIn()));
        }
        g_testDraw = (g_studio && !g_film) || mode == L"--test-draw";
        microphone::g_pretend = g_testDraw;
        const bool keepTaskbar = mode == L"--keep-taskbar";
        // Without someone to bring the taskbar back, it isn't touched.
        const bool watched = !keepTaskbar && taskbar::SpawnWatcher();
        bool ok;
        g_settings.Load();
        if (!g_settings.wallpaper && !g_film) {
            setup::Wallpaper(false);  // 0.11 put ours there while it was installed.
        } else if (!g_film && setup::HasOurWallpaper()) {
            setup::Wallpaper(true);  // Drawn again if it's an old one.
        }
        {
            OleInitialize(nullptr);  // For dragging files out of the dock.
            if (logon) {
                taskbar::Await(watched && g_settings.hideTaskbar);
            }
            if (!g_film && autostart::IsOn()) {
                std::thread(KeepTask).detach();
            }
            Shell shell(watched, keepTaskbar);
            ok = shell.Run();
        }
        taskbar::RestoreAll();
        CloseHandle(running);
        if (runningToo) {
            CloseHandle(runningToo);
        }
        if (!watched && !handback::IsReplaced()) {
            handback::All();  // Otherwise the watcher does it, also after a crash.
        }
        if (!ok) {
            MessageBoxW(nullptr,
                        (T(L"Nie udało się uruchomić Furtheris. Szczegóły są w pliku:\n") + DataFolder() + L"\\log.txt").c_str(),
                        L"Furtheris", MB_ICONERROR);
            result = 1;
        }
    }
    LocalFree(argv);
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
    return result;
}
