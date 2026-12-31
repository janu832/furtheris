// Screenshots and recordings, in a process of their own that ends when they're done:
// --capture bar, record, screen, part or window.
#pragma once
#include <random>

#include "../core/base.h"
#include "../core/chime.h"
#include "../shell/keys.h"
#include "recorder.h"
#include "thumb.h"

namespace shots {

inline HWND ShellWindow() { return FindWindowW(L"FurtherisDock", nullptr); }

// Two short clicks of something mechanical, like a camera.
inline std::vector<BYTE> Shutter() {
    std::vector<BYTE> wav = chime::Make({}, 0.22f);
    std::mt19937 random(7);
    std::uniform_real_distribution<float> any(-1, 1);
    float low = 0;
    for (int i = 0; i < (int)(wav.size() - 44) / 2; i++) {
        const float t = i / 44100.0f;
        float value = 0;
        for (auto [at, loud, fade] : {std::tuple{0.0f, 0.55f, 0.006f}, {0.012f, 0.3f, 0.012f}, {0.085f, 0.45f, 0.008f}, {0.097f, 0.2f, 0.018f}}) {
            value += t >= at ? loud * std::exp(-(t - at) / fade) * std::min(1.0f, (t - at) * 4000) : 0;
        }
        low += (any(random) - low) * 0.45f;  // Not as sharp as noise is.
        const short out = (short)(std::clamp(low * value, -1.0f, 1.0f) * 26000);
        memcpy(wav.data() + 44 + i * 2, &out, 2);
    }
    return wav;
}
inline void PlayShutter() {
    static const std::vector<BYTE> sound = Shutter();
    static const auto play = (BOOL(WINAPI*)(LPCWSTR, HMODULE, DWORD))(void*)GetProcAddress(LoadLibraryExW(L"winmm.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), "PlaySoundW");
    if (play) {
        play((LPCWSTR)sound.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    }
}

inline void Settle() {
    // Until what was hidden is really gone from the screen.
    for (int i = 0; i < 2; i++) {
        if (g_testDraw || FAILED(DwmFlush())) {
            Sleep(20);
        }
    }
}

inline void Tell(const std::wstring& what) { MessageBoxW(nullptr, what.c_str(), L"Furtheris", MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND); }

inline int Shoot(const Options& o, const Taken& taken) {
    // The dock and the bar are on it, if that's wanted. They aren't on that of a window.
    if (!taken.window && g_settings.inScreenshots == 1) {
        DWORD_PTR done;
        SendMessageTimeoutW(ShellWindow(), WinKeys::kPose, 0, 0, SMTO_ABORTIFHUNG, 300, &done);
    }
    Settle();
    const Image image = taken.window ? OfWindow(taken.window, taken.shadow, o.pointer) : OfScreen(taken.part, o.pointer);
    if (!image) {
        Log(L"Screenshot: nothing could be taken");
        Tell(T(L"Nie udało się zrobić zrzutu."));
        return 1;
    }
    PlayShutter();
    // For the clipboard alone there's one too, so that it can be opened and dragged.
    const bool only = o.target == kClipboard;
    std::wstring file;
    if (only) {
        WCHAR temp[MAX_PATH] = L"";
        GetTempPathW(ARRAYSIZE(temp), temp);
        SYSTEMTIME now;
        GetLocalTime(&now);
        file = NewFile(std::wstring(temp, wcslen(temp) ? wcslen(temp) - 1 : 0), NameAt(now, false, IsPolish()), L".png");
    } else {
        file = NewFile(o, false);
    }
    const bool saved = SavePng(image, file);
    HWND owner = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    const bool copied = Copy(image, owner, saved ? file : L"");
    DestroyWindow(owner);
    if (!saved && (!copied || !only)) {
        Tell(T(L"Nie udało się zapisać zrzutu w wybranym miejscu."));
        return 1;
    }
    if (o.target == kPreview) {
        windows::MayComeToFront();
        ShellExecuteW(nullptr, nullptr, file.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    bool used = false;
    if (o.thumbnail && o.target != kPreview) {
        Thumb thumb;
        thumb.Run(image, file, taken.monitor);
        used = thumb.WasUsed();
    } else {
        Sleep(300);  // The sound ends together with the program.
    }
    if (only && !used) {
        DeleteFileW(file.c_str());
    }
    return 0;
}

inline int Record(const Options& o, const Taken& taken) {
    struct Told {
        bool stop = false, ended = false;
    } told;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = [](HWND window, UINT message, WPARAM wParam, LPARAM lParam) -> LRESULT {
        auto* told = (Told*)GetWindowLongPtrW(window, GWLP_USERDATA);
        if (told && (message == kStop || message == WM_CLOSE || message == WM_HOTKEY || (message == WM_ENDSESSION && wParam))) {
            told->stop = true;
            return 0;
        }
        if (told && message == kStop + 1) {
            told->ended = true;
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    };
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kRecorderClass;
    RegisterClassExW(&wc);
    HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, kRecorderClass, L"Furtheris", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, nullptr);
    if (!window) {
        return 1;
    }
    SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)&told);
    if (!RegisterHotKey(window, 1, MOD_WIN | MOD_CONTROL | MOD_NOREPEAT, VK_ESCAPE)) {
        Log(Format(L"Recording: Win+Ctrl+Esc is taken, error %u", GetLastError()));
    }
    // The shell shows how to stop it, and lets its windows be seen.
    DWORD_PTR done;
    const HWND shell = ShellWindow();
    SendMessageTimeoutW(shell, RecordingMessage(), 1, (LPARAM)window, SMTO_ABORTIFHUNG, 1000, &done);
    Settle();
    Sleep(150);
    const Image first = OfScreen(taken.part, false);

    const Wish wish{taken.monitor, taken.part, taken.window, o.clicks, o.sound, o.microphone, NewFile(o, true)};
    ScreenRecorder recorder;
    recorder.Start(wish, [window] { PostMessageW(window, kStop + 1, 0, 0); });
    MSG msg;
    while (!told.stop && !told.ended && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    const bool good = recorder.Stop();
    PostMessageW(shell, RecordingMessage(), 0, (LPARAM)window);
    SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    DestroyWindow(window);
    if (!good) {
        Tell(recorder.Result() == E_NOTIMPL ? T(L"Nagrywanie wymaga pakietu Media Feature Pack dla Windows.") : T(L"Nie udało się nagrać ekranu. Szczegóły są w dzienniku programu."));
        return 1;
    }
    if (recorder.Result() == HRESULT_FROM_WIN32(ERROR_DISK_FULL)) {
        Tell(T(L"Na dysku zabrakło miejsca. Nagranie jest zapisane do tego momentu."));
    }
    if (o.thumbnail) {
        Thumb thumb;
        thumb.Run(first, wish.file, taken.monitor);
    }
    return 0;
}

inline int Run(const std::wstring& what) {
    g_settings.Load();
    if (what == L"record" && StopRecording()) {
        return 0;
    }
    // Once more closes what's there.
    if (const HWND open = FindWindowW(kBarClass, nullptr)) {
        PostMessageW(open, WM_CLOSE, 0, 0);
        return 0;
    }
    Options o;
    o.Load();
    if (what == L"record" && !IsRecording(o.mode)) {
        o.mode = kRecordScreen + KindOf(o.mode);
    } else if (what == L"bar" && IsRecording(o.mode)) {
        o.mode = KindOf(o.mode);
    }
    Taken taken;
    if (what == L"screen") {
        POINT cursor;
        GetCursorPos(&cursor);
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        taken.monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
        GetMonitorInfoW(taken.monitor, &info);
        taken.mode = kScreen, taken.part = info.rcMonitor;
    } else {
        Bar bar(o, what == L"part");
        taken = bar.Run();
    }
    if (taken.mode < 0) {
        return 0;
    }
    if (!IsRecording(taken.mode)) {
        return Shoot(o, taken);
    }
    StopRecording();  // There's only one at a time.
    for (int i = 0; i < 100 && Recorder(); i++) {
        Sleep(50);
    }
    return Record(o, taken);
}

}  // namespace shots
