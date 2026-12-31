// Shared basics: Windows headers, logging, small math helpers.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <windows.h>
#include <windowsx.h>

#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <dxgi1_6.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

#include "film.h"
#include "legacy.h"

using Microsoft::WRL::ComPtr;

inline constexpr wchar_t kVersion[] = L"0.52.1";  // Also in res/furtheris.rc.

// For pictures of it (--studio): the shadows are drawn over the wallpaper, and
// there are pretend apps and music.
inline bool g_studio = false;
// A film is taken one picture at a time: the clock of everything of ours only goes
// on when the one who films says so. Not in the program that people get (-DFILM).
#ifdef FILM
inline constexpr bool g_film = true;
#else
inline constexpr bool g_film = false;
#endif
// Which of theme::kLooks: the color of what's chosen. Set together with the settings.
inline std::atomic<int> g_accent = 0;
struct FilmClock {
    double at, offset;
    int frozen, turns;  // How often everything was drawn, so that nothing is filmed too early.
    int look;           // What's behind the glass has to be looked at again.
    int light;          // Instead of the setting of Windows, which stays as it is.
    static FilmClock* Get() {
        static FilmClock* const clock = [] {
            const HANDLE map = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 64, L"Local\\FurtherisFilm");
            return (FilmClock*)(map ? MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, 64) : nullptr);
        }();
        return clock;
    }
};

inline std::wstring DataFolder() {
    static const std::wstring folder = [] {
        if (g_film && !film::Root().empty()) {
            return film::Root() + L"\\data";
        }
        PWSTR path = nullptr;
        std::wstring result = L".";
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path))) {
            result = std::wstring(path) + L"\\Furtheris";
            legacy::Copy(std::wstring(path) + L"\\" + legacy::kName, result);
            CoTaskMemFree(path);
            CreateDirectoryW(result.c_str(), nullptr);
        }
        return result;
    }();
    return folder;
}

inline std::string Utf8(const std::wstring& s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string out(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n, nullptr, nullptr);
    return out;
}

inline std::wstring Wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring out(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n);
    return out;
}

inline void WriteFileText(const std::wstring& path, const std::string& text, bool append) {
    HANDLE file = CreateFileW(path.c_str(), append ? FILE_APPEND_DATA : GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              append ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(file, text.data(), (DWORD)text.size(), &written, nullptr);
        CloseHandle(file);
    }
}

inline std::string ReadFileText(const std::wstring& path, DWORD limit = 1 << 20) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return "";
    }
    std::string text(std::min(GetFileSize(file, nullptr), limit), '\0');
    DWORD read = 0;
    ReadFile(file, text.data(), (DWORD)text.size(), &read, nullptr);
    CloseHandle(file);
    text.resize(read);
    return text;
}

inline std::wstring Format(const wchar_t* format, ...) {
    wchar_t buffer[1024];
    va_list args;
    va_start(args, format);
    _vsnwprintf_s(buffer, ARRAYSIZE(buffer), _TRUNCATE, format, args);
    va_end(args);
    return buffer;
}

inline void Log(const std::wstring& message) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    WriteFileText(DataFolder() + L"\\log.txt",
                  Utf8(Format(L"%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds) +
                       message + L"\r\n"),
                  true);
}

// We draw little, so the driver doesn't need threads and buffers for more.
inline constexpr UINT kDeviceFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS;

struct V2 {
    float x, y;
};

struct Spring {
    float x = 0, v = 0;

    void Step(float target, float stiffness, float damping, float dt) {
        // Small steps, so that a late frame can't make it explode.
        int steps = std::max(1, (int)std::ceil(dt / 0.004f));
        float h = dt / steps;
        for (int i = 0; i < steps; i++) {
            v += ((target - x) * stiffness - v * damping) * h;
            x += v * h;
        }
    }
    bool IsAt(float target, float tolerance) const {
        return std::fabs(x - target) < tolerance && std::fabs(v) < tolerance * 10;
    }
};

inline bool DarkTheme() {
    if (const FilmClock* film = g_film ? FilmClock::Get() : nullptr) {
        return !film->light;
    }
    DWORD light = 1, size = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light == 0;
}

// Windows gives some icons with colors that aren't multiplied by their alpha,
// which would leave a bright edge. In the others no color is above its alpha.
inline void Premultiply(std::vector<uint32_t>& pixels) {
    const bool plain = std::any_of(pixels.begin(), pixels.end(), [](uint32_t c) {
        return std::max({c >> 16 & 255, c >> 8 & 255, c & 255}) > (c >> 24) + 2;
    });
    for (uint32_t& c : pixels) {
        if (!plain) {
            return;
        }
        const uint32_t a = c >> 24;
        auto by = [&](int shift) { return ((c >> shift & 255) * a + 127) / 255 << shift; };
        c = a << 24 | by(16) | by(8) | by(0);
    }
}

// Gives its memory back, which `= {}` and `clear` don't do.
template <class T>
void Free(std::vector<T>& list) {
    std::vector<T>().swap(list);
}

// While nobody can see anything: the screen is off, or the computer is locked.
inline std::atomic<bool> g_asleep = false;

inline double Seconds() {
    static const double frequency = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return (double)f.QuadPart;
    }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (const FilmClock* film = g_film ? FilmClock::Get() : nullptr) {
        return film->frozen ? film->at : now.QuadPart / frequency + film->offset;
    }
    return now.QuadPart / frequency;
}

// Another program, like one that keeps what was copied, may have it for a moment.
inline bool OpenClipboardSoon(HWND window, int tries = 12) {
    for (int i = 0; i < tries; i++) {
        if (OpenClipboard(window)) {
            return true;
        }
        Sleep(10);
    }
    return false;
}
