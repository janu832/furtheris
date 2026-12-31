// A picture of the screen or of one window, and what's done with it: a file, and the clipboard.
#pragma once
#include <wincodec.h>

#include "../core/base.h"

namespace shots {

// 0xAARRGGBB, multiplied by its alpha, from the top down.
struct Image {
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;

    explicit operator bool() const { return width > 0 && height > 0 && pixels.size() == (size_t)width * height; }
};

// Something to draw into with GDI, whose pixels can be read right away.
class Sheet {
   public:
    Sheet(int width, int height) : width(width), height(height) {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        dc = CreateCompatibleDC(nullptr);
        m_bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
        m_old = SelectObject(dc, m_bitmap);
    }
    ~Sheet() {
        SelectObject(dc, m_old);
        DeleteObject(m_bitmap);
        DeleteDC(dc);
    }
    Sheet(const Sheet&) = delete;
    Sheet& operator=(const Sheet&) = delete;

    const int width, height;
    HDC dc = nullptr;
    uint32_t* bits = nullptr;

   private:
    HBITMAP m_bitmap = nullptr;
    HGDIOBJ m_old = nullptr;
};

inline bool CopyScreen(HDC to, const RECT& r) {
    HDC screen = GetDC(nullptr);
    const bool ok = BitBlt(to, 0, 0, r.right - r.left, r.bottom - r.top, screen, r.left, r.top, SRCCOPY);
    ReleaseDC(nullptr, screen);
    return ok;
}

// The cursor of Windows. While it's hidden by the glass one, there's an arrow instead.
inline void DrawPointer(HDC to, POINT corner, bool always) {
    CURSORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetCursorInfo(&info) || !((info.flags & CURSOR_SHOWING) || always)) {
        return;
    }
    const HCURSOR cursor = (info.flags & CURSOR_SHOWING) && info.hCursor ? info.hCursor : LoadCursorW(nullptr, IDC_ARROW);
    ICONINFO icon{};
    if (GetIconInfo(cursor, &icon)) {
        DeleteObject(icon.hbmColor);
        DeleteObject(icon.hbmMask);
        DrawIconEx(to, info.ptScreenPos.x - corner.x - (int)icon.xHotspot, info.ptScreenPos.y - corner.y - (int)icon.yHotspot, cursor, 0, 0, 0, nullptr, DI_NORMAL);
    }
}

inline Image FromSheet(const Sheet& sheet) {
    GdiFlush();
    Image image{sheet.width, sheet.height, {}};
    image.pixels.assign(sheet.bits, sheet.bits + (size_t)sheet.width * sheet.height);
    for (uint32_t& p : image.pixels) {
        p |= 0xFF000000;
    }
    return image;
}

inline Image OfScreen(const RECT& r, bool pointer) {
    if (r.right <= r.left || r.bottom <= r.top) {
        return {};
    }
    Sheet sheet(r.right - r.left, r.bottom - r.top);
    if (!sheet.bits || !CopyScreen(sheet.dc, r)) {
        return {};
    }
    if (pointer) {
        DrawPointer(sheet.dc, {r.left, r.top}, true);
    }
    return FromSheet(sheet);
}

// ---- Windows ----

// What can be seen of it, without the invisible borders.
inline RECT FrameOf(HWND window) {
    RECT r{};
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))) || IsRectEmpty(&r)) {
        GetWindowRect(window, &r);
    }
    return r;
}

// Rounded corners, cut out softly.
inline void Round(Image& image, float radius) {
    const int n = std::min({(int)std::ceil(radius), image.width / 2, image.height / 2});
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            const float dx = radius - x - 0.5f, dy = radius - y - 0.5f;
            const float a = std::clamp(radius - std::hypot(dx, dy) + 0.5f, 0.0f, 1.0f);
            if (a >= 1) {
                continue;
            }
            for (int corner = 0; corner < 4; corner++) {
                uint32_t& p = image.pixels[(size_t)(corner & 2 ? image.height - 1 - y : y) * image.width + (corner & 1 ? image.width - 1 - x : x)];
                uint32_t out = 0;
                for (int shift = 0; shift < 32; shift += 8) {
                    out |= (uint32_t)std::lround((p >> shift & 255) * a) << shift;
                }
                p = out;
            }
        }
    }
}

// On something transparent with a soft shadow below, like a Mac does it.
inline Image WithShadow(const Image& image, float scale) {
    const int side = (int)std::lround(56 * scale), top = (int)std::lround(38 * scale), bottom = (int)std::lround(74 * scale), down = (int)std::lround(18 * scale);
    const int reach = std::max(1, (int)std::lround(13 * scale));  // Three times over it's nearly like a real blur.
    Image out{image.width + 2 * side, image.height + top + bottom, {}};
    std::vector<float> dark((size_t)out.width * out.height);
    for (int y = 0; y < image.height; y++) {
        const int to = y + top + down;
        for (int x = 0; to < out.height && x < image.width; x++) {
            dark[(size_t)to * out.width + x + side] = (float)(image.pixels[(size_t)y * image.width + x] >> 24);
        }
    }
    // Along the lines, and then along the columns.
    std::vector<float> line;
    auto blur = [&](size_t from, int count, size_t step) {
        line.resize(count);
        for (int turn = 0; turn < 3; turn++) {
            float sum = 0;
            for (int i = 0; i < count; i++) {
                line[i] = dark[from + i * step];
            }
            for (int i = 0; i <= std::min(reach, count - 1); i++) {
                sum += line[i];
            }
            for (int i = 0; i < count; i++) {
                dark[from + i * step] = sum / (2 * reach + 1);
                sum += (i + reach + 1 < count ? line[i + reach + 1] : 0) - (i - reach >= 0 ? line[i - reach] : 0);
            }
        }
    };
    for (int y = 0; y < out.height; y++) {
        blur((size_t)y * out.width, out.width, 1);
    }
    for (int x = 0; x < out.width; x++) {
        blur(x, out.height, out.width);
    }
    out.pixels.resize(dark.size());
    for (size_t i = 0; i < dark.size(); i++) {
        out.pixels[i] = (uint32_t)std::lround(std::clamp(dark[i], 0.0f, 255.0f) * 0.55f) << 24;
    }
    for (int y = 0; y < image.height; y++) {
        for (int x = 0; x < image.width; x++) {
            uint32_t& to = out.pixels[(size_t)(y + top) * out.width + x + side];
            const uint32_t p = image.pixels[(size_t)y * image.width + x], rest = 255 - (p >> 24);
            to = p + (((to >> 24) * rest + 127) / 255 << 24);
        }
    }
    return out;
}

// Whether another window is above a part of it.
inline bool IsCovered(HWND window, const RECT& frame) {
    HWND above = window;
    for (int i = 0; i < 400 && (above = GetWindow(above, GW_HWNDPREV)); i++) {
        DWORD cloaked = 0, shown = 0;
        RECT both, its = {};
        if (IsWindowVisible(above) && !IsIconic(above) && !(GetWindowLongW(above, GWL_EXSTYLE) & WS_EX_TRANSPARENT) &&
            (FAILED(DwmGetWindowAttribute(above, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || !cloaked) &&
            // Those left out of captures aren't in the picture either.
            (!GetWindowDisplayAffinity(above, &shown) || shown == WDA_NONE)) {
            its = FrameOf(above);
            if (IntersectRect(&both, &its, &frame)) {
                return true;
            }
        }
    }
    return false;
}

// As it draws itself, also where something is above it.
inline Image OfHidden(HWND window, const RECT& frame) {
    RECT whole;
    if (!GetWindowRect(window, &whole) || whole.right <= whole.left || whole.bottom <= whole.top) {
        return {};
    }
    Sheet sheet(whole.right - whole.left, whole.bottom - whole.top);
    if (!sheet.bits || !PrintWindow(window, sheet.dc, 2 /* PW_RENDERFULLCONTENT */)) {
        return {};
    }
    const Image all = FromSheet(sheet);
    RECT part;
    IntersectRect(&part, &frame, &whole);
    OffsetRect(&part, -whole.left, -whole.top);
    Image image{part.right - part.left, part.bottom - part.top, {}};
    if (image.width <= 0 || image.height <= 0) {
        return {};
    }
    bool something = false;
    for (int y = 0; y < image.height; y++) {
        const uint32_t* line = all.pixels.data() + (size_t)(y + part.top) * all.width + part.left;
        something |= std::any_of(line, line + image.width, [&](uint32_t p) { return p != 0xFF000000; });
        image.pixels.insert(image.pixels.end(), line, line + image.width);
    }
    return something ? image : Image{};  // Some don't draw anything then.
}

inline Image OfWindow(HWND window, bool shadow, bool pointer) {
    const RECT frame = FrameOf(window);
    RECT seen = frame;
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    const RECT desktop{GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN), GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                       GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    IntersectRect(&seen, &frame, &desktop);
    Image image;
    if (IsCovered(window, frame) || !EqualRect(&seen, &frame)) {
        image = OfHidden(window, frame);
    }
    if (!image) {
        image = OfScreen(seen, pointer);
    }
    if (!image) {
        return image;
    }
    const float scale = std::max(1u, GetDpiForWindow(window)) / 96.0f;
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
    const bool full = IsZoomed(window) || (frame.left <= monitor.rcMonitor.left && frame.right >= monitor.rcMonitor.right);
    if (!full) {
        Round(image, 8 * scale);
    }
    return shadow ? WithShadow(image, scale) : image;
}

// ---- Where it goes ----

inline bool SavePng(const Image& image, const std::wstring& path) {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IWICBitmap> bitmap;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    if (SUCCEEDED(hr)) hr = wic->CreateBitmapFromMemory(image.width, image.height, GUID_WICPixelFormat32bppPBGRA, image.width * 4, (UINT)image.pixels.size() * 4, (BYTE*)image.pixels.data(), &bitmap);
    if (SUCCEEDED(hr)) hr = wic->CreateStream(&stream);
    if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
    if (SUCCEEDED(hr)) hr = wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    if (SUCCEEDED(hr)) hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, nullptr);
    if (SUCCEEDED(hr)) hr = frame->Initialize(nullptr);
    if (SUCCEEDED(hr)) hr = frame->SetSize(image.width, image.height);
    // Without anything transparent it's smaller, and every program can read it.
    const bool clear = std::any_of(image.pixels.begin(), image.pixels.end(), [](uint32_t p) { return p < 0xFF000000; });
    WICPixelFormatGUID format = clear ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat24bppBGR;
    if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&format);
    ComPtr<IWICBitmapSource> source;
    if (SUCCEEDED(hr)) hr = WICConvertBitmapSource(format, bitmap.Get(), &source);
    if (SUCCEEDED(hr)) hr = frame->WriteSource(source.Get(), nullptr);
    if (SUCCEEDED(hr)) hr = frame->Commit();
    if (SUCCEEDED(hr)) hr = encoder->Commit();
    if (FAILED(hr)) {
        Log(Format(L"Screenshot: 0x%08X for %s", hr, path.c_str()));
        stream = nullptr, frame = nullptr, encoder = nullptr;
        DeleteFileW(path.c_str());  // Half of one is of no use.
    }
    return SUCCEEDED(hr);
}

// For programs that know PNG with what's transparent, and on white for all others.
inline bool Copy(const Image& image, HWND window, const std::wstring& png) {
    auto keep = [](const void* a, size_t na, const void* b, size_t nb) {
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, na + nb);
        if (BYTE* to = memory ? (BYTE*)GlobalLock(memory) : nullptr) {
            memcpy(to, a, na);
            if (nb) memcpy(to + na, b, nb);
            GlobalUnlock(memory);
        }
        return memory;
    };
    if (!OpenClipboardSoon(window)) {
        return false;
    }
    EmptyClipboard();
    if (const std::string file = png.empty() ? "" : ReadFileText(png, 256u << 20); !file.empty()) {
        if (HGLOBAL memory = keep(file.data(), file.size(), nullptr, 0); memory && !SetClipboardData(RegisterClipboardFormatW(L"PNG"), memory)) {
            GlobalFree(memory);
        }
    }
    std::vector<uint32_t> lines;
    lines.reserve(image.pixels.size());
    for (int y = image.height - 1; y >= 0; y--) {
        for (int x = 0; x < image.width; x++) {
            const uint32_t p = image.pixels[(size_t)y * image.width + x], rest = 255 - (p >> 24);
            lines.push_back((p & 0xFFFFFF) + rest * 0x010101u);
        }
    }
    const BITMAPINFOHEADER header{sizeof(BITMAPINFOHEADER), image.width, image.height, 1, 32, BI_RGB, (DWORD)(lines.size() * 4), 3780, 3780, 0, 0};
    HGLOBAL memory = keep(&header, sizeof(header), lines.data(), lines.size() * 4);
    const bool ok = memory && SetClipboardData(CF_DIB, memory);
    if (memory && !ok) {
        GlobalFree(memory);
    }
    CloseClipboard();
    return ok;
}

}  // namespace shots
