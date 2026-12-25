// Draws parts of Furtheris over a picture and saves it, without touching the
// desktop:
// Furtheris.exe --render-test <in.png> <out.png> <dark 0|1> <cursor 0..1, or -1> [icon size]
// Furtheris.exe --render-cursor <in.png> <out.png>
// Furtheris.exe --render-music <in.png> <out.png> <dark 0|1> <look> <tint> <size> [cover picture]
// Furtheris.exe --render-clock <in.png> <out.png> <dark 0|1> <look> <tint> <size> [hour] [minute] [second]
#pragma once
#include <wincodec.h>

#include "../cursor/overlay.h"
#include "../widgets/music_face.h"
#include "dock_scene.h"

struct TestPicture {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Texture2D> screen, picture, readable;
    ComPtr<ID3D11ShaderResourceView> screenView;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<IWICImagingFactory> wic;
    UINT w = 0, h = 0;

    HRESULT Load(PCWSTR in) {
        HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                       D3D11_SDK_VERSION, &device, nullptr, &context);
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> first;
        ComPtr<IWICFormatConverter> pixels;
        if (SUCCEEDED(hr)) hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
        if (SUCCEEDED(hr)) hr = wic->CreateDecoderFromFilename(in, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder);
        if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, &first);
        if (SUCCEEDED(hr)) hr = wic->CreateFormatConverter(&pixels);
        if (SUCCEEDED(hr)) {
            hr = pixels->Initialize(first.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                    WICBitmapPaletteTypeCustom);
        }
        if (SUCCEEDED(hr)) hr = pixels->GetSize(&w, &h);
        std::vector<uint32_t> px((size_t)w * h);
        if (SUCCEEDED(hr)) hr = pixels->CopyPixels(nullptr, w * 4, (UINT)px.size() * 4, (BYTE*)px.data());

        D3D11_TEXTURE2D_DESC td{};
        td.Width = w, td.Height = h;
        td.MipLevels = td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        const D3D11_SUBRESOURCE_DATA data{px.data(), w * 4, 0};
        if (SUCCEEDED(hr)) hr = device->CreateTexture2D(&td, &data, &screen);
        if (SUCCEEDED(hr)) hr = device->CreateTexture2D(&td, &data, &picture);
        if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(screen.Get(), nullptr, &screenView);
        if (SUCCEEDED(hr)) hr = device->CreateRenderTargetView(picture.Get(), nullptr, &target);
        td.Usage = D3D11_USAGE_STAGING;
        td.BindFlags = 0;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (SUCCEEDED(hr)) hr = device->CreateTexture2D(&td, nullptr, &readable);
        return hr;
    }

    // What's behind a window at `x`, `y`.
    Backdrop Behind(float x, float y) const {
        Backdrop back;
        back.view = screenView.Get();
        back.uvMatrix[0] = 1.0f / w;
        back.uvMatrix[3] = 1.0f / h;
        back.origin[0] = x, back.origin[1] = y;
        return back;
    }

    HRESULT Save(PCWSTR out) {
        context->CopyResource(readable.Get(), picture.Get());
        D3D11_MAPPED_SUBRESOURCE map;
        HRESULT hr = context->Map(readable.Get(), 0, D3D11_MAP_READ, 0, &map);
        if (FAILED(hr)) {
            return hr;
        }
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        GUID format = GUID_WICPixelFormat32bppBGRA;
        hr = wic->CreateStream(&stream);
        if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(out, GENERIC_WRITE);
        if (SUCCEEDED(hr)) hr = wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
        if (SUCCEEDED(hr)) hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
        if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, nullptr);
        if (SUCCEEDED(hr)) hr = frame->Initialize(nullptr);
        if (SUCCEEDED(hr)) hr = frame->SetSize(w, h);
        if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&format);
        if (SUCCEEDED(hr)) hr = frame->WritePixels(h, map.RowPitch, map.RowPitch * h, (BYTE*)map.pData);
        if (SUCCEEDED(hr)) hr = frame->Commit();
        if (SUCCEEDED(hr)) hr = encoder->Commit();
        context->Unmap(readable.Get(), 0);
        return hr;
    }
};

inline std::shared_ptr<IconImage> TestIcon(int kind) {
    const int n = 256;
    std::vector<uint32_t> px(n * n);
    static const float hue[][3] = {{0.20f, 0.55f, 0.95f}, {0.95f, 0.42f, 0.35f}, {0.30f, 0.75f, 0.55f},
                                   {0.55f, 0.40f, 0.90f}, {0.98f, 0.70f, 0.25f}, {0.15f, 0.17f, 0.22f}};
    const float* c = hue[kind % 6];
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            float u = (x + 0.5f) / n * 2 - 1, v = (y + 0.5f) / n * 2 - 1, r = std::sqrt(u * u + v * v);
            float a = 1, k = 1.1f - 0.25f * (v + 1) / 2, mark = 0;
            if (kind % 3 == 0) {
                mark = std::clamp((0.45f - std::fabs(r - 0.35f) * 4) * 20, 0.0f, 1.0f);
            } else if (kind % 3 == 1) {
                a = std::clamp((0.96f - r) * n / 2, 0.0f, 1.0f);
                mark = std::clamp((0.35f - std::max(std::fabs(u), std::fabs(v))) * 60, 0.0f, 1.0f);
            } else {
                a = std::clamp((0.80f - std::fabs(u) - std::fabs(v) * 0.7f) * n / 2, 0.0f, 1.0f);
            }
            auto byte = [&](float f) { return (uint32_t)(std::clamp((f * k) * (1 - mark) + mark, 0.0f, 1.0f) * a * 255); };
            px[y * n + x] = (uint32_t)(a * 255) << 24 | byte(c[0]) << 16 | byte(c[1]) << 8 | byte(c[2]);
        }
    }
    return PrepareIcon(n, n, std::move(px));
}

inline HRESULT RenderTest(PCWSTR in, PCWSTR out, bool dark, float cursor, float iconSize) {
    TestPicture test;
    HRESULT hr = test.Load(in);
    GlassPainter painter;
    if (SUCCEEDED(hr)) hr = painter.Init(test.device.Get());
    if (FAILED(hr)) {
        return hr;
    }
    DockScene scene(test.device.Get(), painter);
    const UINT w = test.w, h = test.h;

    DockFrame f;
    f.scale = 1.5f;
    f.width = (float)w;
    f.height = 300 * f.scale;
    f.dark = dark;
    f.clearness = g_settings.clearness / 100;
    f.iconStyle = g_settings.iconStyle;
    f.metrics.icon = iconSize * f.scale;
    f.metrics.gap = f.metrics.icon * 0.18f;
    f.metrics.pad = f.metrics.icon * 0.17f;
    f.metrics.range = f.metrics.icon * 3.4f;
    f.metrics.magnify = 1.55f;
    // Icons to try, 256 x 256 pixels each, if there's such a file next to the picture.
    std::vector<std::shared_ptr<IconImage>> own;
    if (FILE* file = _wfopen((std::wstring(in) + L".icons").c_str(), L"rb")) {
        std::vector<uint32_t> px(256 * 256);
        while (fread(px.data(), 4, px.size(), file) == px.size()) {
            own.push_back(PrepareIcon(256, 256, px));
        }
        fclose(file);
    }
    const std::wstring names = Wide(ReadFileText(std::wstring(in) + L".names"));  // One per line.
    std::vector<DockItem> items;
    std::vector<float> width, presence;
    size_t line = 0;
    for (int i = 0; i < 12; i++) {
        DockItem item;
        item.separator = i == 10;
        item.app.name = L"Eksplorator plików";
        if (line < names.size()) {
            const size_t end = std::min(names.find(L'\n', line), names.size());
            item.app.name = names.substr(line, end - line);
            line = end + 1;
        }
        item.app.icon = item.separator ? nullptr : i < (int)own.size() ? own[i] : TestIcon(i);
        if (i % 3 == 0 && !item.separator) {
            item.app.windows.push_back(nullptr);
        }
        item.presence.x = 1;
        items.push_back(item);
        width.push_back(item.separator ? 0.14f : 1.0f);
        presence.push_back(1);
    }
    DockLayout rest = LayoutDock(f.metrics, width, presence, f.width / 2, 0, 0);
    float x = rest.left + (rest.right - rest.left) * cursor;
    f.layout = LayoutDock(f.metrics, width, presence, f.width / 2, x, cursor >= 0 ? 1.0f : 0.0f);
    f.hovered = cursor >= 0 ? DockHit(f.layout, x) : -1;
    f.label = 1;
    RECT area{0, (LONG)(h - f.height), (LONG)w, (LONG)h};
    scene.Draw(test.context.Get(), test.target.Get(), area, f, items, test.Behind(0, h - f.height));
    return test.Save(out);
}

// The mouse goes along the dock and back, while the icons change their style.
inline HRESULT FilmDock(PCWSTR in, PCWSTR folder, int frames) {
    HRESULT hr = S_OK;
    for (int i = 0; i < frames && SUCCEEDED(hr); i++) {
        const float t = (float)i / frames;
        g_settings.iconStyle = (int)(t * 4) % 4;
        const float along = 0.5f - 0.5f * std::cos(t * 4 * glyphs::kPi);
        hr = RenderTest(in, Format(L"%s\\%04d.png", folder, i).c_str(), true, 0.04f + 0.92f * along, 44);
    }
    return hr;
}

// The arrow goes around an eight, at the speed of a hand.
inline HRESULT FilmCursor(PCWSTR in, PCWSTR folder, int frames) {
    using namespace cursor;
    HRESULT hr = S_OK;
    for (int i = 0; i < frames && SUCCEEDED(hr); i++) {
        TestPicture test;
        hr = test.Load(in);
        cursor::GlassPainter painter;
        if (SUCCEEDED(hr)) hr = painter.Init(test.device.Get());
        ComPtr<ID3D11Texture2D> layer;
        ComPtr<ID3D11ShaderResourceView> layerView;
        ComPtr<ID3D11RenderTargetView> onto;
        D3D11_TEXTURE2D_DESC td{};
        if (SUCCEEDED(hr)) {
            test.picture->GetDesc(&td);
            hr = test.device->CreateTexture2D(&td, nullptr, &layer);
        }
        if (SUCCEEDED(hr)) hr = test.device->CreateShaderResourceView(layer.Get(), nullptr, &layerView);
        if (SUCCEEDED(hr)) hr = test.device->CreateRenderTargetView(layer.Get(), nullptr, &onto);
        if (FAILED(hr)) {
            return hr;
        }
        // Slower in the curves than between them, like by hand.
        auto at = [&](double seconds) {
            const double length = frames / 30.0, k = seconds / length * 2 * glyphs::kPi, a = k + 0.32 * std::sin(2 * k);
            return POINT{(LONG)(test.w * (0.5 + 0.38 * std::sin(a))), (LONG)(test.h * (0.42 + 0.26 * std::sin(2 * a)))};
        };
        const double now = i / 30.0;
        Look look;
        GlassMotion motion;
        motion.from = motion.to = Shape::Arrow;
        motion.Rest(140);
        motion.opacity = 1;
        GlassConstants c{};
        FillConstants(c, look, motion, 0.3f);
        const POINT p = at(now);
        c.origin[0] = c.cursor[0] = (float)p.x, c.origin[1] = c.cursor[1] = (float)p.y;
        c.uvMatrix[0] = 1.0f / test.w, c.uvMatrix[3] = 1.0f / test.h;
        c.whiteScale = 1;
        Trail trail;
        for (int k = 10; k >= 0; k--) {
            trail.Add(at(now - k * 0.005), 1 - k * 0.005, 1, look.trailSeconds);
        }
        trail.Fill(c, 1, look.trailOpacity, look.trailSeconds);
        c.head = 0.75f;
        const SIZE size{(LONG)test.w, (LONG)test.h};
        const RECT whole{0, 0, size.cx, size.cy};
        const float clear[4] = {};
        test.context->ClearRenderTargetView(onto.Get(), clear);
        painter.Draw(test.context.Get(), onto.Get(), whole, whole, c, test.screenView.Get(), Shape::Arrow, Shape::Arrow);
        GlassConstants over{};
        over.uvMatrix[0] = 1.0f / test.w, over.uvMatrix[3] = 1.0f / test.h;
        painter.Layer(test.context.Get(), test.target.Get(), size, over, layerView.Get(), true);
        hr = test.Save(Format(L"%s\\%04d.png", folder, i).c_str());
    }
    return hr;
}

// All shapes in a row, and below them the arrow in motion.
inline HRESULT RenderCursor(PCWSTR in, PCWSTR out) {
    using namespace cursor;
    TestPicture test;
    HRESULT hr = test.Load(in);
    cursor::GlassPainter painter;
    if (SUCCEEDED(hr)) hr = painter.Init(test.device.Get());
    ComPtr<ID3D11Texture2D> layer;
    ComPtr<ID3D11ShaderResourceView> layerView;
    ComPtr<ID3D11RenderTargetView> onto;
    D3D11_TEXTURE2D_DESC td{};
    if (SUCCEEDED(hr)) {
        test.picture->GetDesc(&td);
        hr = test.device->CreateTexture2D(&td, nullptr, &layer);
    }
    if (SUCCEEDED(hr)) hr = test.device->CreateShaderResourceView(layer.Get(), nullptr, &layerView);
    if (SUCCEEDED(hr)) hr = test.device->CreateRenderTargetView(layer.Get(), nullptr, &onto);
    if (FAILED(hr)) {
        return hr;
    }
    const SIZE size{(LONG)test.w, (LONG)test.h};
    const RECT whole{0, 0, size.cx, size.cy};
    auto draw = [&](float x, float y, Shape shape, float scale, bool moving) {
        Look look;
        GlassMotion motion;
        motion.from = motion.to = shape;
        motion.Rest(scale);
        motion.opacity = 1;
        GlassConstants c{};
        FillConstants(c, look, motion, 0.3f);
        c.origin[0] = c.cursor[0] = x, c.origin[1] = c.cursor[1] = y;
        c.uvMatrix[0] = 1.0f / test.w, c.uvMatrix[3] = 1.0f / test.h;
        c.whiteScale = 1;
        c.head = 1;
        if (moving) {
            Trail trail;
            for (int i = 0; i <= 8; i++) {
                const float k = i / 8.0f;
                trail.Add({(LONG)(x - 420 + 420 * k), (LONG)(y - 90 * std::sin(k * 3.0f))}, i * 0.005, 1, look.trailSeconds);
            }
            trail.Fill(c, 0.040, look.trailOpacity, look.trailSeconds);
            c.head = 0.5f;
        }
        const float clear[4] = {};
        test.context->ClearRenderTargetView(onto.Get(), clear);
        painter.Draw(test.context.Get(), onto.Get(), whole, whole, c, test.screenView.Get(), shape, shape);
        GlassConstants over{};
        over.uvMatrix[0] = 1.0f / test.w, over.uvMatrix[3] = 1.0f / test.h;
        painter.Layer(test.context.Get(), test.target.Get(), size, over, layerView.Get(), true);
    };
    const Shape row[] = {Shape::Arrow, Shape::Classic, Shape::Drop, Shape::Hand, Shape::IBeam, Shape::SizeNWSE, Shape::AppStarting, Shape::Lens};
    for (int i = 0; i < 8; i++) {
        draw(test.w * (i + 0.6f) / 8.4f, test.h * 0.25f, row[i], 110, false);
    }
    draw(test.w * 0.5f, test.h * 0.62f, Shape::Arrow, 110, true);
    draw(test.w * 0.9f, test.h * 0.72f, Shape::Arrow, 56, true);
    return test.Save(out);
}

inline HRESULT RenderMusic(PCWSTR in, PCWSTR out, PCWSTR cover, float scale) {
    TestPicture test;
    HRESULT hr = test.Load(in);
    GlassPainter painter;
    if (SUCCEEDED(hr)) hr = painter.Init(test.device.Get());
    if (FAILED(hr)) {
        return hr;
    }
    ComPtr<IStream> stream;
    Music source;
    source.Pretend(cover && SUCCEEDED(SHCreateStreamOnFileEx(cover, STGM_READ, 0, FALSE, nullptr, &stream)) ? music::ReadCover(stream.Get()) : nullptr);
    MusicFace face;
    face.Set(source, scale, g_studio ? -1 : (int)music_face::kPlay, -1);
    const SIZE size = face.Size();
    const POINT at{(LONG)(test.w - size.cx) / 2, (LONG)(test.h - size.cy) / 2};
    Backdrops back;
    back.sharp = back.soft = test.Behind((float)at.x, (float)at.y);
    face.Draw(painter, test.device.Get(), test.context.Get(), test.target.Get(), {at.x, at.y, at.x + size.cx, at.y + size.cy}, back, g_studio ? 0.0f : 1.0f, 1);
    return test.Save(out);
}

inline HRESULT RenderClock(PCWSTR in, PCWSTR out, const SYSTEMTIME& t, float scale) {
    TestPicture test;
    HRESULT hr = test.Load(in);
    GlassPainter painter;
    if (SUCCEEDED(hr)) hr = painter.Init(test.device.Get());
    if (FAILED(hr)) {
        return hr;
    }
    ClockFace face;
    face.Set(t, scale);
    Sleep(300);
    const SIZE size = face.Size();
    const POINT at{(LONG)(test.w - size.cx) / 2, (LONG)(test.h - size.cy) / 2};
    Backdrops back;
    back.sharp = back.soft = test.Behind((float)at.x, (float)at.y);
    face.Draw(painter, test.device.Get(), test.context.Get(), test.target.Get(), {at.x, at.y, at.x + size.cx, at.y + size.cy}, back, g_studio ? 0.0f : 1.0f, 1);
    return test.Save(out);
}
