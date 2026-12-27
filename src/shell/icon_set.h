// The icons that Furtheris comes with, for the settings and for folders. Apps have the
// ones of Windows. They're in the .exe, unless it was built without them.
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

// The number of one of them. 0 if there's none with that name.
inline int Number(const std::wstring& core) {
    const auto at = std::lower_bound(std::begin(kNames), std::end(kNames), core, [](PCWSTR a, const std::wstring& b) { return a < b; });
    return at != std::end(kNames) && core == *at ? kFirst + (int)(at - std::begin(kNames)) : 0;
}
inline HRSRC Resource(int number) { return number ? FindResourceW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(number), RT_RCDATA) : nullptr; }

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
