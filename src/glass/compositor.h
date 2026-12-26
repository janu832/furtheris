// Puts glass into any number of windows, with one capture of the screen for
// all of them.
#pragma once
#include "../core/stats.h"
#include "capture.h"
#include "painter.h"
#include "pictures.h"
#include "soft.h"
#include "wallpaper.h"

// For --test-draw: draws without DirectComposition, which Wine doesn't have.
inline bool g_testDraw = false;

struct Surface {
    HWND window = nullptr;
    SIZE size{};
    ComPtr<IDCompositionTarget> target;
    ComPtr<IDCompositionVisual> visual;
    ComPtr<IDCompositionSurface> surface;
    pictures::Shared picture;  // For the glass cursor.
};

struct Backdrops {
    Backdrop sharp;
    Backdrop soft;  // Smaller and smoother, for frosted glass.
};

class Compositor {
   public:
    GlassPainter painter;

    HRESULT Init(HMONITOR monitor) {
        ComPtr<IDXGIFactory1> factory;
        HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
        if (FAILED(hr)) {
            return hr;
        }
        // Only the graphics card which drives a monitor can capture it.
        ComPtr<IDXGIAdapter1> adapter, found;
        for (UINT i = 0; !found && factory->EnumAdapters1(i, &adapter) == S_OK; i++) {
            ComPtr<IDXGIOutput> output;
            for (UINT j = 0; adapter->EnumOutputs(j, &output) == S_OK; j++) {
                DXGI_OUTPUT_DESC desc;
                if (SUCCEEDED(output->GetDesc(&desc)) && desc.Monitor == monitor) {
                    m_screen.output = output;
                    m_screen.monitor = monitor;
                    m_screen.rect = desc.DesktopCoordinates;
                    found = adapter;
                    break;
                }
            }
        }
        if (!found) {
            return DXGI_ERROR_NOT_FOUND;
        }
        DXGI_ADAPTER_DESC1 ad;
        if (SUCCEEDED(found->GetDesc1(&ad))) {
            Log(Format(L"Graphics card: %s", ad.Description));
        }
        ComPtr<ID3D11DeviceContext> context;
        hr = D3D11CreateDevice(found.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                               kDeviceFlags, nullptr, 0,
                               D3D11_SDK_VERSION, &m_device, nullptr, &context);
        if (SUCCEEDED(hr)) hr = context.As(&m_context);
        if (SUCCEEDED(hr)) hr = painter.Init(m_device.Get());
        if (SUCCEEDED(hr) && !g_testDraw) {
            ComPtr<IDXGIDevice> dxgi;
            hr = m_device.As(&dxgi);
            if (SUCCEEDED(hr)) hr = DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&m_composition));
        }
        return hr;
    }

    ID3D11Device* Device() const { return m_device.Get(); }
    ID3D11DeviceContext* Context() const { return m_context.Get(); }
    HRESULT DeviceState() const { return m_device->GetDeviceRemovedReason(); }

    HRESULT Attach(HWND window, SIZE size, std::unique_ptr<Surface>& out) {
        auto s = std::make_unique<Surface>();
        s->window = window;
        s->size = {std::max(1L, size.cx), std::max(1L, size.cy)};
        HRESULT hr = S_OK;
        if (!g_testDraw) {
            // A window can only have one target at a time.
            out = nullptr;
            hr = m_composition->CreateTargetForHwnd(window, TRUE, &s->target);
            if (SUCCEEDED(hr)) hr = m_composition->CreateVisual(&s->visual);
            if (SUCCEEDED(hr)) {
                hr = m_composition->CreateSurface(s->size.cx, s->size.cy, DXGI_FORMAT_B8G8R8A8_UNORM,
                                                  DXGI_ALPHA_MODE_PREMULTIPLIED, &s->surface);
            }
            if (SUCCEEDED(hr)) hr = s->visual->SetContent(s->surface.Get());
            if (SUCCEEDED(hr)) hr = s->target->SetRoot(s->visual.Get());
        }
        if (SUCCEEDED(hr)) {
            out = std::move(s);
        }
        return hr;
    }

    // Returns a bit for each area with changes.
    unsigned Capture(const std::vector<RECT>& areas) {
        unsigned changed = m_screen.Update(m_device.Get(), m_context.Get(), areas);
        if (!m_screen.complete) {
            m_soft.Outdated();
        }
        m_soft.Outdated(std::exchange(m_screen.touched, {}));
        return changed;
    }
    void StopCapture() {
        m_screen.Stop();
        m_soft.Outdated();
    }
    void LookPast(std::vector<HWND> windows) { m_screen.LookPast(std::move(windows)); }
    void CaptureAnew() { m_screen.whole = true; }
    bool Capturing() const { return m_screen.complete; }
    void WallpaperChanged() {
        m_wallpaper = nullptr;
        m_softWallpaper.Outdated();
    }

    // `draw` gets the target, the area in it, and what's behind the window.
    // For a window at the bottom, that's always the wallpaper.
    template <class F>
    HRESULT Draw(Surface& s, POINT origin, F&& draw, bool onWallpaper = false) {
        // Made first, as it's drawn too.
        const Backdrops back = Behind(origin, onWallpaper || !m_screen.complete);
        if (g_testDraw) {
            return TestDraw(s, origin, back, draw);
        }
        ComPtr<ID3D11Texture2D> texture;
        POINT offset;
        HRESULT hr = s.surface->BeginDraw(nullptr, IID_PPV_ARGS(&texture), &offset);
        if (FAILED(hr)) {
            return hr;
        }
        ComPtr<ID3D11RenderTargetView> target;
        hr = m_device->CreateRenderTargetView(texture.Get(), nullptr, &target);
        if (SUCCEEDED(hr)) {
            const RECT area{offset.x, offset.y, offset.x + s.size.cx, offset.y + s.size.cy};
            const float clear[4] = {};
            m_context->ClearView(target.Get(), clear, &area, 1);
            Timer& timer = m_timers[m_timer++ % kTimers];
            timer.Begin(m_device.Get(), m_context.Get());
            draw(target.Get(), area, back);
            timer.End(m_context.Get());
            s.picture.Update(m_device.Get(), m_context.Get(), s.window, texture.Get(), area);
        }
        HRESULT endHr = s.surface->EndDraw();
        return FAILED(hr) ? hr : endHr;
    }

    HRESULT Commit() {
        return g_testDraw ? S_OK : m_composition->Commit();
    }

   private:
    Backdrops Behind(POINT origin, bool wallpaper) {
        Backdrops back;
        Backdrop& b = back.sharp;
        ID3D11Texture2D* source;
        if (!wallpaper) {
            source = m_screen.texture.Get();
            b.view = m_screen.view.Get();
            m_screen.GetUv(b.uvMatrix, b.uvOffset);
            b.linear = m_screen.desc.Format == DXGI_FORMAT_R16G16B16A16_FLOAT;
            b.whiteScale = m_screen.whiteScale;
        } else {
            const LONG w = m_screen.rect.right - m_screen.rect.left, h = m_screen.rect.bottom - m_screen.rect.top;
            if (!m_wallpaper) {
                std::vector<uint32_t> pixels = LoadWallpaper(w, h);
                D3D11_TEXTURE2D_DESC td{};
                td.Width = w, td.Height = h;
                td.MipLevels = td.ArraySize = 1;
                td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                td.SampleDesc.Count = 1;
                td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                D3D11_SUBRESOURCE_DATA data{pixels.data(), (UINT)w * 4, 0};
                m_wallpaperView = nullptr;
                if (SUCCEEDED(m_device->CreateTexture2D(&td, &data, &m_wallpaper))) {
                    m_device->CreateShaderResourceView(m_wallpaper.Get(), nullptr, &m_wallpaperView);
                }
            }
            source = m_wallpaper.Get();
            b.view = m_wallpaperView.Get();
            b.uvMatrix[0] = 1.0f / w;
            b.uvMatrix[3] = 1.0f / h;
        }
        b.origin[0] = (float)(origin.x - m_screen.rect.left);
        b.origin[1] = (float)(origin.y - m_screen.rect.top);
        back.soft = b;
        if (source && b.view) {
            SoftCopy& copy = wallpaper ? m_softWallpaper : m_soft;
            if (ID3D11ShaderResourceView* soft = copy.Get(painter, m_device.Get(), m_context.Get(), source, b.view)) {
                back.soft.view = soft;
            }
        }
        return back;
    }

    // Puts the pixels on the wallpaper, except for where there's nothing.
    void Over(const std::vector<uint32_t>& wallpaper, uint32_t* pixels, SIZE size, POINT origin) const {
        const LONG w = m_screen.rect.right - m_screen.rect.left, h = m_screen.rect.bottom - m_screen.rect.top;
        for (LONG y = 0; y < size.cy; y++) {
            for (LONG x = 0; x < size.cx; x++) {
                uint32_t& p = pixels[(size_t)y * size.cx + x];
                const uint32_t a = p >> 24;
                const LONG u = x + origin.x - m_screen.rect.left, v = y + origin.y - m_screen.rect.top;
                if (a < 2 || u < 0 || v < 0 || u >= w || v >= h) {
                    p = 0;
                    continue;
                }
                const uint32_t q = wallpaper[(size_t)v * w + u], rest = 255 - a;
                uint32_t out = 0xFF000000;
                for (int shift : {0, 8, 16}) {
                    out |= std::min(255u, (p >> shift & 255) + ((q >> shift & 255) * rest + 127) / 255) << shift;
                }
                p = out;
            }
        }
    }

    template <class F>
    HRESULT TestDraw(Surface& s, POINT origin, const Backdrops& back, F&& draw) {
        D3D11_TEXTURE2D_DESC td{};
        td.Width = s.size.cx, td.Height = s.size.cy;
        td.MipLevels = td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.BindFlags = D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> texture, readable;
        ComPtr<ID3D11RenderTargetView> target;
        HRESULT hr = m_device->CreateTexture2D(&td, nullptr, &texture);
        if (SUCCEEDED(hr)) hr = m_device->CreateRenderTargetView(texture.Get(), nullptr, &target);
        td.Usage = D3D11_USAGE_STAGING, td.BindFlags = 0, td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (SUCCEEDED(hr)) hr = m_device->CreateTexture2D(&td, nullptr, &readable);
        if (FAILED(hr)) {
            return hr;
        }
        const float clear[4] = {};
        m_context->ClearRenderTargetView(target.Get(), clear);
        draw(target.Get(), RECT{0, 0, s.size.cx, s.size.cy}, back);
        m_context->CopyResource(readable.Get(), texture.Get());
        D3D11_MAPPED_SUBRESOURCE map;
        hr = m_context->Map(readable.Get(), 0, D3D11_MAP_READ, 0, &map);
        if (FAILED(hr)) {
            return hr;
        }
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), s.size.cx, -s.size.cy, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        BYTE* bits = nullptr;
        HDC dc = CreateCompatibleDC(nullptr);
        HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
        for (LONG y = 0; bits && y < s.size.cy; y++) {
            memcpy(bits + y * s.size.cx * 4, (BYTE*)map.pData + y * map.RowPitch, s.size.cx * 4);
        }
        m_context->Unmap(readable.Get(), 0);
        if (g_studio && bits) {
            Over(LoadWallpaper(m_screen.rect.right - m_screen.rect.left, m_screen.rect.bottom - m_screen.rect.top), (uint32_t*)bits, s.size, origin);
        }
        HGDIOBJ old = SelectObject(dc, bitmap);
        POINT from{};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(s.window, nullptr, &origin, &s.size, dc, &from, 0, &blend, ULW_ALPHA);
        SelectObject(dc, old);
        DeleteObject(bitmap);
        DeleteDC(dc);
        return S_OK;
    }

    // Measures how long the graphics card takes.
    struct Timer {
        ComPtr<ID3D11Query> disjoint, start, stop;
        bool used = false;

        void Begin(ID3D11Device* device, ID3D11DeviceContext* context) {
            if (!disjoint) {
                D3D11_QUERY_DESC qd{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
                device->CreateQuery(&qd, &disjoint);
                qd.Query = D3D11_QUERY_TIMESTAMP;
                device->CreateQuery(&qd, &start);
                device->CreateQuery(&qd, &stop);
            }
            if (!disjoint || !start || !stop) {
                return;
            }
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT info;
            UINT64 a, b;
            if (used && context->GetData(disjoint.Get(), &info, sizeof(info), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
                !info.Disjoint && context->GetData(start.Get(), &a, sizeof(a), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
                context->GetData(stop.Get(), &b, sizeof(b), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK) {
                g_stats.Gpu(1000.0 * (b - a) / info.Frequency);
            }
            used = true;
            context->Begin(disjoint.Get());
            context->End(start.Get());
        }
        void End(ID3D11DeviceContext* context) {
            if (used) {
                context->End(stop.Get());
                context->End(disjoint.Get());
            }
        }
    };
    static constexpr int kTimers = 12;

    Screen m_screen;
    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext1> m_context;
    ComPtr<IDCompositionDevice> m_composition;
    ComPtr<ID3D11Texture2D> m_wallpaper;
    SoftCopy m_soft, m_softWallpaper;
    ComPtr<ID3D11ShaderResourceView> m_wallpaperView;
    Timer m_timers[kTimers];
    int m_timer = 0;
};
