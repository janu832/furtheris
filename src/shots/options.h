// What's chosen under "Options" of the bar for screenshots, and where they go.
#pragma once
#include "../core/settings.h"

namespace shots {

inline constexpr PCWSTR kBarClass = L"FurtherisShot", kThumbClass = L"FurtherisShotThumb", kRecorderClass = L"FurtherisRecorder";

// The order they have in the bar.
enum Mode { kScreen, kWindow, kPart, kRecordScreen, kRecordWindow, kRecordPart, kModes };
inline constexpr bool IsRecording(int mode) { return mode >= kRecordScreen; }
// The same for a picture and for a recording: 0 all of the screen, 1 a window, 2 a part.
inline constexpr int KindOf(int mode) { return mode % 3; }

enum Target { kDesktop, kDocuments, kClipboard, kPreview, kFolder };

struct Options {
    int mode = kPart, target = kDesktop, timer = 0;
    bool thumbnail = true, remember = true, pointer = false, clicks = false, sound = true;
    std::wstring folder, microphone;  // The microphone is its id, or empty for none.
    RECT part{};                      // From the corner of the screen.

    static std::wstring Path() { return DataFolder() + L"\\shots.ini"; }

    void Load() {
        auto number = [](PCWSTR name, int now, int lo, int hi) { return std::clamp((int)GetPrivateProfileIntW(L"shots", name, now, Path().c_str()), lo, hi); };
        auto text = [](PCWSTR name) {
            WCHAR value[1024] = L"";
            GetPrivateProfileStringW(L"shots", name, L"", value, ARRAYSIZE(value), Path().c_str());
            return std::wstring(value);
        };
        mode = number(L"mode", mode, 0, kModes - 1);
        target = number(L"target", target, 0, kFolder);
        timer = number(L"timer", timer, 0, 10);
        thumbnail = number(L"thumbnail", thumbnail, 0, 1);
        remember = number(L"remember", remember, 0, 1);
        pointer = number(L"pointer", pointer, 0, 1);
        clicks = number(L"clicks", clicks, 0, 1);
        sound = number(L"sound", sound, 0, 1);
        folder = text(L"folder");
        microphone = text(L"microphone");
        const int most = 100000;
        part = {number(L"left", 0, 0, most), number(L"top", 0, 0, most), number(L"right", 0, 0, most), number(L"bottom", 0, 0, most)};
        if (target == kFolder && folder.empty()) {
            target = kDesktop;
        }
    }
    void Save() const {
        // A profile of one byte per letter would lose some of a folder's name.
        if (GetFileAttributesW(Path().c_str()) == INVALID_FILE_ATTRIBUTES) {
            WriteFileText(Path(), "\xFF\xFE", false);
        }
        auto put = [](PCWSTR name, const std::wstring& value) { WritePrivateProfileStringW(L"shots", name, value.c_str(), Path().c_str()); };
        for (auto [name, value] : {std::pair<PCWSTR, int>{L"mode", mode}, {L"target", target}, {L"timer", timer}, {L"thumbnail", thumbnail}, {L"remember", remember}, {L"pointer", pointer},
                                   {L"clicks", clicks}, {L"sound", sound}, {L"left", part.left}, {L"top", part.top}, {L"right", part.right}, {L"bottom", part.bottom}}) {
            put(name, std::to_wstring(value));
        }
        put(L"folder", folder);
        put(L"microphone", microphone);
    }

    // Always one that's there, as the chosen one may be on a disk that's gone.
    std::wstring Folder() const {
        if (target == kFolder && (GetFileAttributesW(folder.c_str()) & FILE_ATTRIBUTE_DIRECTORY) && GetFileAttributesW(folder.c_str()) != INVALID_FILE_ATTRIBUTES) {
            return folder;
        }
        PWSTR path = nullptr;
        std::wstring result = DataFolder();
        if (SUCCEEDED(SHGetKnownFolderPath(target == kDocuments ? FOLDERID_Documents : FOLDERID_Desktop, 0, nullptr, &path))) {
            result = path;
        }
        CoTaskMemFree(path);
        return result;
    }
};

// Where a part can be: inside of a screen of that size, and big enough to get hold of.
inline RECT Fitted(RECT r, SIZE screen, LONG least) {
    if (r.left > r.right) std::swap(r.left, r.right);
    if (r.top > r.bottom) std::swap(r.top, r.bottom);
    const LONG w = std::clamp(r.right - r.left, std::min(least, screen.cx), screen.cx), h = std::clamp(r.bottom - r.top, std::min(least, screen.cy), screen.cy);
    const LONG x = std::clamp(r.left, 0L, screen.cx - w), y = std::clamp(r.top, 0L, screen.cy - h);
    return {x, y, x + w, y + h};
}

// "Zrzut ekranu 2026-12-31 o 21.15.03": a colon can't be in the name of a file.
inline std::wstring NameAt(const SYSTEMTIME& t, bool video, bool polish) {
    const std::wstring day = Format(L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
    if (polish) {
        return (video ? L"Nagranie ekranu " : L"Zrzut ekranu ") + day + Format(L" o %02d.%02d.%02d", t.wHour, t.wMinute, t.wSecond);
    }
    return (video ? L"Screen Recording " : L"Screenshot ") + day + Format(L" at %d.%02d.%02d %s", (t.wHour + 11) % 12 + 1, t.wMinute, t.wSecond, t.wHour < 12 ? L"AM" : L"PM");
}
// A file that isn't there yet.
inline std::wstring NewFile(const std::wstring& folder, const std::wstring& name, PCWSTR extension) {
    std::wstring path = folder + L"\\" + name + extension;
    for (int i = 2; GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES && i < 1000; i++) {
        path = folder + L"\\" + name + Format(L" (%d)", i) + extension;
    }
    return path;
}
inline std::wstring NewFile(const Options& options, bool video) {
    SYSTEMTIME now;
    GetLocalTime(&now);
    return NewFile(options.Folder(), NameAt(now, video, IsPolish()), video ? L".mp4" : L".png");
}

// ---- What the shell and the one who records tell each other ----

// For the shell: wParam is 1 when it starts, and 0 at the end; lParam is the window that stops it.
inline UINT RecordingMessage() {
    static const UINT message = RegisterWindowMessageW(L"FurtherisRecording");
    return message;
}
inline constexpr UINT kStop = WM_APP + 1;  // For the recorder.
inline HWND Recorder() { return FindWindowW(kRecorderClass, nullptr); }
inline bool StopRecording() {
    const HWND recorder = Recorder();
    return recorder && PostMessageW(recorder, kStop, 0, 0);
}

}  // namespace shots
