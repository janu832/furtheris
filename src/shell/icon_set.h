// The icons that Furtheris comes with, for its own apps, for the settings and for
// apps of Windows. They're in the .exe, unless it was built without them.
#pragma once
#include <shlwapi.h>
#include <wincodec.h>

#include <map>

#include "search_model.h"

namespace icon_set {

// In the order of the alphabet, which also gives them their numbers.
inline constexpr PCWSTR kNames[] = {L"about", L"accessibility", L"activitymonitor", L"appearance", L"apps", L"battery", L"bluetooth", L"calculator", L"calendar", L"clock", L"disk", L"displays", L"dock", L"finder", L"folder", L"keyboard", L"launchpad", L"mouse", L"notes", L"notifications", L"preview", L"privacy", L"reminders", L"settings", L"sound", L"trash", L"update", L"wallpaper", L"weather", L"wifi"};
inline constexpr int kFirst = 300;  // Like in res/icons.rc, which build.sh writes.

// Only letters and digits.
inline std::wstring Core(const std::wstring& name) {
    std::wstring core;
    for (wchar_t c : search::Plain(name)) {
        if (search::IsLetter(c)) {
            core += c;
        }
    }
    return core;
}

// What an app can be called: its name, and what its program or package is called.
inline std::vector<std::wstring> NamesOf(const std::wstring& name, const std::wstring& key) {
    std::vector<std::wstring> names;
    auto add = [&](const std::wstring& one) {
        const std::wstring core = Core(one);
        if (core.size() > 1 && std::find(names.begin(), names.end(), core) == names.end()) {
            names.push_back(core);
        }
    };
    static const std::map<std::wstring, std::vector<PCWSTR>> ours = {
        {L"furtheris:files", {L"Files", L"Pliki", L"Finder", L"Explorer"}}, {L"furtheris:notes", {L"Notepad", L"Notatnik", L"Notes", L"TextEdit"}},
        {L"furtheris:system", {L"Settings", L"Ustawienia", L"System Settings", L"System Preferences"}}, {L"furtheris:apps", {L"Apps", L"Aplikacje", L"Launchpad"}},
        {L"furtheris:shell", {L"Furtheris"}}, {L"furtheris:viewer", {L"Preview"}}, {L"furtheris:reminders", {L"Reminders"}}, {L"furtheris:clock", {L"Clock"}},
        {L"furtheris:calculator", {L"Calculator"}}, {L"furtheris:activity", {L"Activity Monitor"}}, {L"furtheris:calendar", {L"Calendar"}}, {L"furtheris:weather", {L"Weather"}}, {L"*bin", {L"Bin", L"Trash", L"Kosz", L"Recycle Bin"}}};
    add(name);
    if (const auto at = ours.find(key); at != ours.end()) {
        for (PCWSTR one : at->second) {
            add(one);
        }
        return names;
    }
    const size_t mark = key.find_last_of(L'!');
    std::wstring last = key.substr(key.find_last_of(L'\\') + 1);
    if (last.size() > 4 && _wcsicmp(last.c_str() + last.size() - 4, L".exe") == 0) {
        // Many programs are only called like what they do.
        const std::wstring stem = search::Plain(last.substr(0, last.size() - 4));
        if (stem != L"update" && stem != L"updater" && stem != L"launcher" && stem != L"setup" && stem != L"app" && stem != L"settings") {
            add(stem);
        }
    } else if (mark != std::wstring::npos) {
        // Like SpotifyAB.SpotifyMusic_zpdnekdrzrea0!Spotify.
        const std::wstring app = key.substr(mark + 1);
        if (_wcsicmp(app.c_str(), L"app") != 0) {
            add(app);
        }
    }
    return names;
}

// The number of one of them. 0 if there's none with that name.
inline int Number(const std::wstring& core) {
    const auto at = std::lower_bound(std::begin(kNames), std::end(kNames), core, [](PCWSTR a, const std::wstring& b) { return a < b; });
    return at != std::end(kNames) && core == *at ? kFirst + (int)(at - std::begin(kNames)) : 0;
}
inline HRSRC Resource(int number) { return number ? FindResourceW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(number), RT_RCDATA) : nullptr; }

// The one for an app, or 0.
inline int Find(const std::wstring& name, const std::wstring& key) {
    // What Windows calls these depends on its language.
    static const std::pair<PCWSTR, PCWSTR> windows[] = {{L"microsoft.windowscalculator_", L"calculator"}, {L"microsoft.windowsalarms_", L"clock"}, {L"microsoft.bingweather_", L"weather"},
                                                        {L"!microsoft.windowslive.calendar", L"calendar"}, {L"microsoft.todos_", L"reminders"}, {L"\\taskmgr.exe", L"activitymonitor"}};
    for (auto& [part, icon] : windows) {
        if (StrStrIW(key.c_str(), part) && Resource(Number(icon))) {
            return Number(icon);
        }
    }
    for (auto& one : NamesOf(name, key)) {
        if (const int number = Number(one); Resource(number)) {
            return number;
        }
    }
    return 0;
}

// Straight BGRA, `size` high and wide. Empty if it isn't a picture.
inline std::vector<uint32_t> Decode(const void* data, size_t length, int size) {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    if (!data || !length || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) || FAILED(wic->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromMemory((BYTE*)data, (DWORD)length)) ||
        FAILED(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder))) {
        return {};
    }
    ComPtr<IWICBitmapFrameDecode> frame;
    decoder->GetFrame(0, &frame);
    UINT w = 0, h = 0;
    if (!frame || FAILED(frame->GetSize(&w, &h)) || !w || !h || w > 8192 || h > 8192) {
        return {};
    }
    const double k = (double)size / std::max(w, h);
    const UINT sw = std::max(1u, (UINT)std::lround(w * k)), sh = std::max(1u, (UINT)std::lround(h * k));
    ComPtr<IWICFormatConverter> converter;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> straight;
    std::vector<uint32_t> small((size_t)sw * sh), pixels((size_t)size * size);
    // With the colors already multiplied, or the edges get dark when it's made smaller.
    if (FAILED(wic->CreateFormatConverter(&converter)) || FAILED(wic->CreateBitmapScaler(&scaler)) || FAILED(wic->CreateFormatConverter(&straight)) ||
        FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) ||
        FAILED(scaler->Initialize(converter.Get(), sw, sh, WICBitmapInterpolationModeFant)) ||
        FAILED(straight->Initialize(scaler.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) ||
        FAILED(straight->CopyPixels(nullptr, sw * 4, (UINT)small.size() * 4, (BYTE*)small.data()))) {
        return {};
    }
    const UINT x0 = (size - sw) / 2, y0 = (size - sh) / 2;
    for (UINT y = 0; y < sh; y++) {
        std::copy_n(small.begin() + (size_t)y * sw, sw, pixels.begin() + (size_t)(y + y0) * size + x0);
    }
    return pixels;
}

inline std::vector<uint32_t> Read(int number, int size) {
    HRSRC found = Resource(number);
    HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
    return loaded ? Decode(LockResource(loaded), SizeofResource(nullptr, found), size) : std::vector<uint32_t>{};
}

}  // namespace icon_set
