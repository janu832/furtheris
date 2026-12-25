// Our wallpaper, made for the screen it's going to be on. Also in art/.
#pragma once
#include <wincodec.h>

#include "../core/base.h"

namespace wallpaper_art {

inline std::vector<uint32_t> Render(int w, int h, bool dark) {
    static const float colors[2][3][3] = {{{0.560f, 0.730f, 0.860f}, {0.800f, 0.900f, 0.960f}, {0.985f, 0.995f, 1.000f}},
                                          {{0.016f, 0.050f, 0.095f}, {0.040f, 0.310f, 0.510f}, {0.640f, 0.900f, 0.985f}}};
    const auto& c = colors[dark];
    std::vector<uint32_t> pixels((size_t)w * h);
    uint32_t random = 2463534242u;
    for (int j = 0; j < h; j++) {
        const float y = (j + 0.5f) / h;
        for (int i = 0; i < w; i++) {
            // Folds of light: a bright edge that fades into the dark.
            const float x = (i + 0.5f) / h;
            const float t = (y * 0.62f + x * 0.50f + 0.10f * std::sin(x * 3.1f + y * 1.3f + 0.6f) + 0.05f * std::sin(x * 6.3f - y * 3.0f + 1.2f)) * 2.05f + 0.12f;
            const float f = t - std::floor(t), edge = std::clamp(f / 0.006f, 0.0f, 1.0f) * std::clamp((1 - f) / 0.006f, 0.0f, 1.0f);
            const float k = std::pow(f, 2.3f) * edge + (1 - edge) * 0.3f, lit = 1.05f - 0.22f * y;
            random ^= random << 13, random ^= random >> 17, random ^= random << 5;
            const float noise = ((random >> 8 & 0xFFFF) / 65535.0f - 0.5f) / 200;  // Or it would have bands.
            uint32_t p = 0xFF;
            for (int n = 0; n < 3; n++) {
                const float v = k < 0.5f ? c[0][n] + (c[1][n] - c[0][n]) * k * 2 : c[1][n] + (c[2][n] - c[1][n]) * (k * 2 - 1);
                p = p << 8 | (uint32_t)std::lround(std::clamp(v * lit + noise, 0.0f, 1.0f) * 255);
            }
            pixels[(size_t)j * w + i] = p;
        }
    }
    return pixels;
}

inline bool Save(const std::wstring& path, int w, int h, const std::vector<uint32_t>& pixels) {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<IWICFormatConverter> converter;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> bag;
    GUID format = GUID_WICPixelFormat24bppBGR;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    if (SUCCEEDED(hr)) hr = wic->CreateBitmapFromMemory(w, h, GUID_WICPixelFormat32bppBGR, w * 4, (UINT)pixels.size() * 4, (BYTE*)pixels.data(), &bitmap);
    if (SUCCEEDED(hr)) hr = wic->CreateFormatConverter(&converter);
    if (SUCCEEDED(hr)) hr = converter->Initialize(bitmap.Get(), format, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(hr)) hr = wic->CreateStream(&stream);
    if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
    if (SUCCEEDED(hr)) hr = wic->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &encoder);
    if (SUCCEEDED(hr)) hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, &bag);
    if (SUCCEEDED(hr) && bag) {
        PROPBAG2 option{};
        option.pstrName = const_cast<PWSTR>(L"ImageQuality");
        VARIANT value;
        VariantInit(&value);
        value.vt = VT_R4, value.fltVal = 0.96f;
        bag->Write(1, &option, &value);
    }
    if (SUCCEEDED(hr)) hr = frame->Initialize(bag.Get());
    if (SUCCEEDED(hr)) hr = frame->SetSize(w, h);
    if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&format);
    if (SUCCEEDED(hr)) hr = frame->WriteSource(converter.Get(), nullptr);
    if (SUCCEEDED(hr)) hr = frame->Commit();
    if (SUCCEEDED(hr)) hr = encoder->Commit();
    return SUCCEEDED(hr);
}

}  // namespace wallpaper_art
