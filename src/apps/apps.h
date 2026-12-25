// Our apps run together in one process, as that takes the least memory.
#pragma once
#include "activity.h"
#include "calculator.h"
#include "calendar_app.h"
#include "clock_app.h"
#include "files.h"
#include "notes.h"
#include "reminders_app.h"
#include "system.h"
#include "viewer.h"
#include "weather_app.h"

namespace apps {

// Not shared with another version, which may not know what it's asked for.
inline const std::wstring kHostClass = std::wstring(L"FurtherisApps ") + kVersion + (g_film ? L" film" : L""), kHostMutex = L"Local\\" + kHostClass;

template <class App, class What>
inline void OpenWindow(const What& what) {
    auto window = std::make_unique<App>();
    if (window->Start(what)) {
        window->Show();
        AppWindow::All().push_back(std::move(window));
    }
}

// For those with only one window.
template <class App>
inline void OpenOne(const std::wstring& what) {
    for (auto& window : AppWindow::All()) {
        if (auto* app = dynamic_cast<App*>(window.get()); app && app->IsOpen()) {
            app->Again(what);
            return;
        }
    }
    OpenWindow<App>(what);
}

inline bool IsApp(const std::wstring& mode) {
    return mode == L"--pick" || mode == L"--look" || std::any_of(own::All().begin(), own::All().end(), [&](const own::App& app) { return app.command[0] && mode == app.command; });
}

// `line` is the name of an app and then files, one in each line.
inline void Start(const std::wstring& line) {
    std::vector<std::wstring> parts = TextDoc::Split(line);
    const std::wstring app = parts[0];
    parts.erase(parts.begin());
    std::erase(parts, L"");
    if (app == L"--files") {
        OpenWindow<Files>(parts.empty() ? L"" : parts[0]);
        return;
    }
    if (app == L"--pick") {
        // The number of a dialog, or what to pretend.
        const unsigned long long number = parts.empty() ? 0 : wcstoull(parts[0].c_str(), nullptr, 10);
        auto window = std::make_unique<Files>();
        if (number < 4 ? window->StartPicking(nullptr, (int)number) : window->StartPicking((HWND)(ULONG_PTR)number)) {
            window->Show();
            AppWindow::All().push_back(std::move(window));
        }
        return;
    }
    const std::wstring first = parts.empty() ? L"" : parts[0];
    if (app == L"--system") {
        OpenOne<System>(first);
        return;
    }
    if (app == L"--clock") {
        OpenOne<ClockApp>(first);
        return;
    }
    if (app == L"--calculator") {
        OpenOne<CalculatorApp>(first);
        return;
    }
    if (app == L"--reminders") {
        OpenOne<RemindersApp>(first);
        return;
    }
    if (app == L"--weather") {
        OpenOne<WeatherApp>(first);
        return;
    }
    if (app == L"--calendar") {
        OpenOne<CalendarApp>(first);
        return;
    }
    if (app == L"--activity") {
        OpenOne<ActivityApp>(first);
        return;
    }
    if (app == L"--view") {
        if (parts.empty()) {
            OpenWindow<ViewerApp>(L"");
        }
        for (size_t i = 0; i < parts.size() && i < 12; i++) {
            OpenWindow<ViewerApp>(parts[i]);
        }
        return;
    }
    if (app == L"--look") {
        // Again: closes the one that's open.
        bool was = false;
        for (auto& window : AppWindow::All()) {
            if (auto* viewer = dynamic_cast<ViewerApp*>(window.get()); viewer && viewer->IsOpen() && viewer->IsQuick()) {
                viewer->CloseSoon();
                was = true;
            }
        }
        auto window = std::make_unique<ViewerApp>();
        if (!was && window->Start(first, true)) {
            window->Show();
            AppWindow::All().push_back(std::move(window));
        }
        return;
    }
    // One window with tabs is enough.
    for (auto& window : AppWindow::All()) {
        if (auto* notes = dynamic_cast<Notes*>(window.get()); notes && notes->IsOpen()) {
            notes->Again(parts);
            return;
        }
    }
    OpenWindow<Notes>(parts);
}

inline LRESULT CALLBACK HostProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_COPYDATA) {
        const auto* data = (const COPYDATASTRUCT*)lParam;
        // Answered first, as a window may ask something when it opens.
        const std::wstring line((const wchar_t*)data->lpData, data->cbData / sizeof(wchar_t));
        ReplyMessage(TRUE);
        Start(line);
        return TRUE;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

inline int Run(const std::wstring& app, const std::vector<std::wstring>& arguments) {
    std::wstring line = app;
    for (auto& argument : arguments) {
        // Names count from the folder where this was started.
        WCHAR full[2048] = L"";
        const bool plain = argument.empty() || app == L"--pick" || app == L"--system" || app == L"--clock" || app == L"--weather" || (app == L"--calendar" && argument.find(L'\\') == std::wstring::npos) || argument.starts_with(L"furtheris:") || argument.starts_with(kSelect);
        if (!plain) {
            GetFullPathNameW(argument.c_str(), ARRAYSIZE(full), full, nullptr);
        }
        line += L"\n" + (plain ? argument : std::wstring(full));
    }
    if (app == L"--pick") {
        // On its own, as the dialog may be from one of our apps, which waits for it.
        Start(line);
        AppWindow::RunAll();
        AppWindow::All().clear();
        return 0;
    }
    HANDLE mutex = CreateMutexW(nullptr, FALSE, kHostMutex.c_str());
    for (int i = 0; GetLastError() == ERROR_ALREADY_EXISTS && i < 40; i++) {
        if (HWND host = FindWindowExW(HWND_MESSAGE, nullptr, kHostClass.c_str(), nullptr)) {
            DWORD pid = 0;
            GetWindowThreadProcessId(host, &pid);
            AllowSetForegroundWindow(pid);
            COPYDATASTRUCT data{1, (DWORD)(line.size() * sizeof(wchar_t)), line.data()};
            DWORD_PTR result = 0;
            if (SendMessageTimeoutW(host, WM_COPYDATA, 0, (LPARAM)&data, SMTO_ABORTIFHUNG, 3000, &result) && result) {
                CloseHandle(mutex);
                return 0;
            }
            if (IsWindow(host)) {
                break;  // It doesn't answer, so there will be two.
            }
        }
        // It's on its way in or out.
        CloseHandle(mutex);
        Sleep(75);
        SetLastError(0);
        mutex = CreateMutexW(nullptr, FALSE, kHostMutex.c_str());
    }
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = HostProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kHostClass.c_str();
    RegisterClassExW(&wc);
    HWND host = CreateWindowExW(0, kHostClass.c_str(), L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    Start(line);
    AppWindow::RunAll();
    DestroyWindow(host);
    AppWindow::All().clear();
    CloseHandle(mutex);
    return 0;
}

}  // namespace apps

inline void OpenFilesWindow(const std::wstring& path) {
    apps::OpenWindow<Files>(path);
}
