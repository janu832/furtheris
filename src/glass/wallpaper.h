// The desktop's wallpaper as a texture, for glass that can't see the screen.
#pragma once
#include <wincodec.h>

#include "../core/base.h"

// Pixels of a picture that covers `w` x `h`, cut like Windows does it.
inline std::vector<uint32_t> LoadCovering(const std::wstring& path, UINT w, UINT h) {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> converter;
    UINT pw = 0, ph = 0;
    if (path.empty() || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
        FAILED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&pw, &ph)) || !pw || !ph) {
        return {};
    }
    const double k = std::max((double)w / pw, (double)h / ph);
    const UINT sw = std::max(w, (UINT)std::lround(pw * k)), sh = std::max(h, (UINT)std::lround(ph * k));
    std::vector<uint32_t> pixels((size_t)w * h);
    const WICRect part{(INT)(sw - w) / 2, (INT)(sh - h) / 2, (INT)w, (INT)h};
    if (FAILED(wic->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(frame.Get(), sw, sh, WICBitmapInterpolationModeFant)) ||
        FAILED(wic->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                     WICBitmapPaletteTypeCustom)) ||
        FAILED(converter->CopyPixels(&part, w * 4, (UINT)pixels.size() * 4, (BYTE*)pixels.data()))) {
        return {};
    }
    return pixels;
}

inline std::wstring TranscodedWallpaper() {
    PWSTR roaming = nullptr;
    std::wstring path;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming))) {
        path = std::wstring(roaming) + L"\\Microsoft\\Windows\\Themes\\TranscodedWallpaper";
    }
    CoTaskMemFree(roaming);
    return path;
}

// Another text when the wallpaper is another one. Not every app that changes
// it says so, and a slideshow keeps the name.
inline std::wstring WallpaperStamp() {
    static const std::wstring transcoded = TranscodedWallpaper();
    WCHAR path[MAX_PATH] = L"";
    SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0);
    std::wstring stamp = path;
    for (PCWSTR file : {(PCWSTR)path, transcoded.c_str()}) {
        WIN32_FILE_ATTRIBUTE_DATA data{};
        GetFileAttributesExW(file, GetFileExInfoStandard, &data);
        stamp += Format(L"|%u.%u.%u", data.ftLastWriteTime.dwHighDateTime, data.ftLastWriteTime.dwLowDateTime, data.nFileSizeLow);
    }
    return stamp;
}

inline std::vector<uint32_t> LoadWallpaper(UINT w, UINT h) {
    WCHAR path[MAX_PATH] = L"";
    SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0);
    if (g_film && !film::Root().empty()) {
        wcsncpy_s(path, (film::Root() + L"\\wall.png").c_str(), _TRUNCATE);
    }
    std::vector<uint32_t> pixels = LoadCovering(path, w, h);
    if (pixels.empty() && path[0]) {
        pixels = LoadCovering(TranscodedWallpaper(), w, h);
    }
    if (pixels.empty()) {
        COLORREF c = GetSysColor(COLOR_DESKTOP);
        pixels.assign((size_t)w * h, 0xFF000000u | GetRValue(c) << 16 | GetGValue(c) << 8 | GetBValue(c));
    }
    return pixels;
}
