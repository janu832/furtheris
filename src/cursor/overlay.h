// The window the glass cursor is drawn in, and hiding the one of Windows. From
// Refractive Glass Cursor by janu832.
#pragma once
#include "../core/fullscreen.h"
#include "../core/smooth.h"
#include "../glass/capture.h"
#include "../glass/pictures.h"
#include "motion.h"

namespace cursor {

class SystemCursor {
   public:
    bool Init() {
        m_module = LoadLibraryExW(L"magnification.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (m_module) {
            s_show = (BOOL(WINAPI*)(BOOL))(void*)GetProcAddress(m_module, "MagShowSystemCursor");
            // Its thread has to be the first one.
            if (!s_show || !Eye::Ready()) {
                s_show = nullptr;
            }
        }
        if (!s_show) {
            Log(L"Cursor: no Magnification API");
            return false;
        }
        // A killed instance could have left it hidden.
        s_show.load()(TRUE);
        Repair();
        s_previousFilter = SetUnhandledExceptionFilter(CrashFilter);
        return true;
    }

    void Uninit() {
        Blank(false);
        if (const auto show = s_show.exchange(nullptr)) {
            show(TRUE);
        }
    }

    // From any thread, if the one which hides it doesn't respond.
    static void ForceShow() {
        if (s_blank) {
            LoadAnew();
        }
        if (const auto show = s_show.load()) {
            show(TRUE);
        }
    }

    bool IsBlanked() const { return s_blank; }

    // If everything of ours was killed at once, nobody was left to do it.
    static void Repair() {
        if (IsBlank()) {
            LoadAnew();
        }
    }

    // Keeps trying if it fails, since it can while a secure desktop is shown.
    bool SetHidden(bool hidden) {
        const auto show = s_show.load();
        if (hidden != m_hidden && show && show(!hidden)) {
            m_hidden = hidden;
        }
        return m_hidden == hidden;
    }

    // Recordings and streams draw the cursor by themselves, also when it's hidden.
    // They only have nothing to draw if the cursors of Windows are empty.
    void Blank(bool blank) {
        const ULONGLONG now = GetTickCount64();
        if (blank == s_blank && (!blank || now - m_blankAt < 2000)) {
            return;
        }
        m_blankAt = now;
        if (!blank) {
            LoadAnew();
        } else if (!s_blank || !IsBlank()) {  // Windows loads them anew for another theme, for example.
            s_blank = true;
            for (DWORD id : {32512, 32513, 32514, 32515, 32516, 32642, 32643, 32644, 32645, 32646, 32648, 32649, 32650, 32651}) {
                BYTE all[128], none[128] = {};
                memset(all, 0xFF, sizeof(all));
                if (HCURSOR empty = CreateCursor(GetModuleHandleW(nullptr), 0, 0, 32, 32, all, none); empty && !SetSystemCursor(empty, id)) {
                    DestroyCursor(empty);
                }
            }
        }
    }

   private:
    static void LoadAnew() {
        s_blank = false;
        SystemParametersInfoW(SPI_SETCURSORS, 0, nullptr, 0);
    }
    // Whether there's nothing on the arrow.
    static bool IsBlank() {
        ICONINFO info{};
        if (!GetIconInfo(LoadCursorW(nullptr, IDC_ARROW), &info)) {
            return false;
        }
        bool blank = false;
        BITMAP map{};
        if (!info.hbmColor && info.hbmMask && GetObjectW(info.hbmMask, sizeof(map), &map) && map.bmBitsPixel == 1 && map.bmHeight > 1) {
            // First what stays of the screen, then what turns around.
            std::vector<BYTE> bits((size_t)map.bmWidthBytes * map.bmHeight);
            GetBitmapBits(info.hbmMask, (LONG)bits.size(), bits.data());
            const auto half = bits.begin() + bits.size() / 2;
            blank = std::all_of(bits.begin(), half, [](BYTE b) { return b == 0xFF; }) && std::all_of(half, bits.end(), [](BYTE b) { return b == 0; });
        }
        if (info.hbmColor) DeleteObject(info.hbmColor);
        if (info.hbmMask) DeleteObject(info.hbmMask);
        return blank;
    }

    static LONG WINAPI CrashFilter(EXCEPTION_POINTERS* info) {
        ForceShow();
        return s_previousFilter ? s_previousFilter(info) : EXCEPTION_CONTINUE_SEARCH;
    }

    static inline std::atomic<BOOL(WINAPI*)(BOOL)> s_show = nullptr;
    static inline LPTOP_LEVEL_EXCEPTION_FILTER s_previousFilter = nullptr;
    static inline std::atomic<bool> s_blank = false;
    HMODULE m_module = nullptr;
    bool m_hidden = false;
    ULONGLONG m_blankAt = 0;
};

// The shape for a system cursor, or Shape::Count for an app's own cursor.
// System cursors have the same handles in all processes.
inline Shape ShapeForCursor(HCURSOR cursor, Style style) {
    if (style == Style::Lens) {
        return Shape::Lens;
    }

    // Their handles never change either.
    static const struct {
        HCURSOR handle;
        Shape shape;
    } kCursors[] = {
        {LoadCursorW(nullptr, IDC_ARROW), Shape::Arrow},       {LoadCursorW(nullptr, IDC_HAND), Shape::Hand},
        {LoadCursorW(nullptr, IDC_IBEAM), Shape::IBeam},       {LoadCursorW(nullptr, IDC_CROSS), Shape::Cross},
        {LoadCursorW(nullptr, IDC_SIZENS), Shape::SizeNS},     {LoadCursorW(nullptr, IDC_SIZEWE), Shape::SizeWE},
        {LoadCursorW(nullptr, IDC_SIZENWSE), Shape::SizeNWSE}, {LoadCursorW(nullptr, IDC_SIZENESW), Shape::SizeNESW},
        {LoadCursorW(nullptr, IDC_SIZEALL), Shape::SizeAll},   {LoadCursorW(nullptr, IDC_NO), Shape::No},
        {LoadCursorW(nullptr, IDC_WAIT), Shape::Wait},         {LoadCursorW(nullptr, IDC_APPSTARTING), Shape::AppStarting},
        {LoadCursorW(nullptr, IDC_HELP), Shape::Help},         {LoadCursorW(nullptr, IDC_UPARROW), Shape::UpArrow},
    };
    for (const auto& c : kCursors) {
        if (c.handle != cursor) {
            continue;
        }
        if (c.shape == Shape::Arrow && style == Style::Classic) {
            return Shape::Classic;
        }
        if (c.shape == Shape::Arrow && style == Style::Drop) {
            return Shape::Drop;
        }
        if (c.shape == Shape::Hand && style == Style::Drop) {
            return Shape::DropHand;
        }
        return c.shape;
    }
    return Shape::Count;
}

// The cursor can't be on a screenshot, so for tests it saves what it draws: the
// longest streak of the next seconds, and how it is at rest.
class Snapshot {
   public:
    void Start() {
        m_until = GetTickCount64() + 6000;
        m_frames = 0;
        for (Picture& p : m_pictures) {
            p = {};
        }
    }
    bool IsOn() const { return m_until != 0; }

    // `behind` starts a bit further out than `area`, by the same on all sides.
    void Take(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* glass, const RECT& area,
              ID3D11ShaderResourceView* behind, bool moving, size_t windows) {
        m_frames++;
        Picture& p = m_pictures[moving];
        const LONG w = area.right - area.left, h = area.bottom - area.top;
        const size_t worth = moving ? (size_t)w * h : windows * 1000 + 1;
        if (worth < p.worth) {
            return;
        }
        std::vector<uint32_t> front = Read(device, context, glass, area);
        ComPtr<ID3D11Resource> resource;
        ComPtr<ID3D11Texture2D> back;
        behind->GetResource(&resource);
        resource.As(&back);
        const LONG reach = m_reach;
        std::vector<uint32_t> all = Read(device, context, back.Get(), {reach, reach, reach + w, reach + h});
        if (front.size() != all.size() || all.empty()) {
            return;
        }
        for (size_t i = 0; i < all.size(); i++) {
            const uint32_t f = front[i], b = all[i], rest = 255 - (f >> 24);
            uint32_t out = 0xFF000000u;
            for (int shift = 0; shift < 24; shift += 8) {
                out |= std::min(255u, (f >> shift & 255) + (b >> shift & 255) * rest / 255) << shift;
            }
            all[i] = out;
        }
        p = {worth, w, h, std::move(all)};
    }
    void SetReach(LONG reach) { m_reach = reach; }

    void Step() {
        if (!m_until || GetTickCount64() < m_until) {
            return;
        }
        m_until = 0;
        Log(Format(L"Cursor: %u frames in 6 seconds", m_frames));
        WCHAR path[MAX_PATH] = L"";
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        std::wstring folder = path;
        folder = folder.substr(0, folder.find_last_of(L'\\') + 1);
        for (int i = 0; i < 2; i++) {
            const Picture& p = m_pictures[i];
            if (p.pixels.empty()) {
                continue;
            }
            const DWORD bytes = (DWORD)p.pixels.size() * 4, start = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
            const BITMAPFILEHEADER file{0x4D42, start + bytes, 0, 0, start};
            const BITMAPINFOHEADER info{sizeof(BITMAPINFOHEADER), p.w, -p.h, 1, 32, BI_RGB, bytes, 0, 0, 0, 0};
            std::string all((const char*)&file, sizeof(file));
            all.append((const char*)&info, sizeof(info)).append((const char*)p.pixels.data(), bytes);
            WriteFileText(folder + (i ? L"furtheris-kursor-ruch.bmp" : L"furtheris-kursor.bmp"), all, false);
        }
    }

   private:
    struct Picture {
        size_t worth = 0;
        LONG w = 0, h = 0;
        std::vector<uint32_t> pixels;
    };

    static std::vector<uint32_t> Read(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* from, const RECT& r) {
        const UINT w = r.right - r.left, h = r.bottom - r.top;
        D3D11_TEXTURE2D_DESC td{};
        td.Width = w, td.Height = h;
        td.MipLevels = td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_STAGING;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> copy;
        std::vector<uint32_t> pixels;
        D3D11_MAPPED_SUBRESOURCE map;
        const D3D11_BOX box{(UINT)r.left, (UINT)r.top, 0, (UINT)r.right, (UINT)r.bottom, 1};
        if (SUCCEEDED(device->CreateTexture2D(&td, nullptr, &copy))) {
            context->CopySubresourceRegion(copy.Get(), 0, 0, 0, 0, from, 0, &box);
            if (SUCCEEDED(context->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &map))) {
                pixels.resize((size_t)w * h);
                for (UINT y = 0; y < h; y++) {
                    memcpy(&pixels[(size_t)y * w], (const BYTE*)map.pData + y * map.RowPitch, w * 4);
                }
                context->Unmap(copy.Get(), 0);
            }
        }
        return pixels;
    }

    ULONGLONG m_until = 0;
    unsigned m_frames = 0;
    LONG m_reach = 0;
    Picture m_pictures[2];  // At rest, and moving.
};

// Everything that depends on the graphics card and the monitors.
class Renderer {
   public:
    std::vector<std::unique_ptr<Screen>> screens;
    Snapshot snapshot;

    HRESULT Init(HWND window, HMONITOR monitor) {
        ComPtr<IDXGIFactory1> factory;
        HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
        if (FAILED(hr)) {
            return hr;
        }

        // Only the graphics card which drives a monitor can capture it.
        ComPtr<IDXGIAdapter1> adapter;
        for (UINT i = 0; factory->EnumAdapters1(i, &adapter) == S_OK; i++) {
            screens.clear();
            bool found = false;
            ComPtr<IDXGIOutput> output;
            for (UINT j = 0; adapter->EnumOutputs(j, &output) == S_OK; j++) {
                DXGI_OUTPUT_DESC desc;
                if (SUCCEEDED(output->GetDesc(&desc)) && desc.AttachedToDesktop) {
                    auto screen = std::make_unique<Screen>();
                    screen->output = output;
                    screen->monitor = desc.Monitor;
                    screen->wholeEvery = 600;  // It can be anywhere soon.
                    screen->minWidth = 320, screen->margin = 90;
                    screen->rect = desc.DesktopCoordinates;
                    found = found || desc.Monitor == monitor;
                    screens.push_back(std::move(screen));
                }
            }
            if (found) {
                break;
            }
            adapter = nullptr;
        }
        if (!adapter) {
            return DXGI_ERROR_NOT_FOUND;
        }

        ComPtr<ID3D11DeviceContext> context;
        hr = D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, kDeviceFlags, nullptr, 0, D3D11_SDK_VERSION,
                               &m_device, nullptr, &context);
        if (SUCCEEDED(hr)) hr = context.As(&m_context);
        if (SUCCEEDED(hr)) hr = m_painter.Init(m_device.Get());
        ComPtr<IDXGIDevice> dxgiDevice;
        if (SUCCEEDED(hr)) hr = m_device.As(&dxgiDevice);
        if (SUCCEEDED(hr)) dxgiDevice->SetGPUThreadPriority(6);
        if (SUCCEEDED(hr)) {
            hr = DCompositionCreateDevice(dxgiDevice.Get(), IID_PPV_ARGS(&m_composition));
        }
        if (SUCCEEDED(hr)) {
            hr = m_composition->CreateTargetForHwnd(window, TRUE, &m_target);
        }
        if (SUCCEEDED(hr)) hr = m_composition->CreateVisual(&m_visual);
        if (SUCCEEDED(hr)) hr = m_target->SetRoot(m_visual.Get());
        return hr;
    }

    Screen* Find(HMONITOR monitor) {
        for (auto& screen : screens) {
            if (screen->monitor == monitor) {
                return screen.get();
            }
        }
        return nullptr;
    }

    void StopCapture() {
        for (auto& screen : screens) {
            screen->Stop();
        }
    }

    static int HalfSize(float scale) { return (int)std::ceil(scale * kExtent) + 1; }

    static RECT Area(POINT cursor, float scale) {
        int half = HalfSize(scale);
        return {cursor.x - half, cursor.y - half, cursor.x + half, cursor.y + half};
    }

    // Updates the pictures of the screens around `area`, and returns whether
    // they changed there.
    bool Capture(const RECT& area, bool calm) {
        bool changed = false;
        for (auto& screen : screens) {
            screen->calm = calm;
            if (Intersects(screen->rect, area)) {
                changed |= screen->Update(m_device.Get(), m_context.Get(), {area}) != 0;
            }
        }
        return changed;
    }

    // Looks for windows of Furtheris in `area` that the capture doesn't have.
    // Returns whether what they show has changed.
    bool FindPictures(const RECT& area) {
        bool changed = false;
        size_t shown = 0;
        const ULONGLONG now = GetTickCount64();
        if (now >= m_lookAt) {
            m_lookAt = now + 300;
            std::vector<Picture> found;
            for (PCWSTR name : pictures::kClasses) {
                for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, name, nullptr));) {
                    if (GetPropW(w, pictures::kHandle)) {
                        auto old =
                            std::find_if(m_pictures.begin(), m_pictures.end(), [&](const Picture& p) { return p.window == w; });
                        found.push_back(old != m_pictures.end() ? *old : Picture{w});
                        found.back().covered = name == pictures::kWindow;
                    }
                }
            }
            m_pictures = std::move(found);
        }
        for (Picture& p : m_pictures) {
            RECT r{};
            GetClientRect(p.window, &r);
            MapWindowPoints(p.window, nullptr, (POINT*)&r, 2);
            p.shown = IsWindowVisible(p.window) && !IsIconic(p.window) && Intersects(r, area);
            if (POINT at; p.shown && p.covered && GetCursorPos(&at)) {
                p.shown = GetAncestor(WindowFromPoint(at), GA_ROOT) == p.window;
            }
            if (!p.shown) {
                continue;
            }
            shown++;
            const HANDLE handle = GetPropW(p.window, pictures::kHandle);
            if (handle != p.handle) {
                p.handle = handle;
                p.view = nullptr;
                ComPtr<ID3D11Texture2D> texture;
                if (handle && SUCCEEDED(m_device->OpenSharedResource(handle, IID_PPV_ARGS(&texture)))) {
                    D3D11_TEXTURE2D_DESC td;
                    texture->GetDesc(&td);
                    p.size = {(LONG)td.Width, (LONG)td.Height};
                    m_device->CreateShaderResourceView(texture.Get(), nullptr, &p.view);
                }
            }
            const HANDLE serial = GetPropW(p.window, pictures::kSerial);
            changed |= serial != p.serial || r.left != p.at.x || r.top != p.at.y;
            p.serial = serial;
            p.at = {r.left, r.top};
        }
        changed |= shown != m_shown;
        m_shown = shown;
        return changed;
    }

    void ForgetPictures() {
        m_pictures.clear();
        m_shown = 0;
        m_lookAt = 0;
    }

    // Draws what's in `area` of the desktop.
    HRESULT Draw(POINT cursor, const RECT& area, POINT windowOrigin, GlassConstants& constants, Shape from, Shape to) {
        const SIZE size{area.right - area.left, area.bottom - area.top};
        HRESULT hr;
        // The surface only grows, and the picture is in its top left corner.
        RECT update{0, 0, std::max(size.cx, m_drawn.cx), std::max(size.cy, m_drawn.cy)};
        const RECT* updateRect = &update;
        if (!m_surface || size.cx > m_surfaceSize.cx || size.cy > m_surfaceSize.cy) {
            m_surfaceSize.cx = std::max(m_surfaceSize.cx, (size.cx + 127) & ~127);
            m_surfaceSize.cy = std::max(m_surfaceSize.cy, (size.cy + 127) & ~127);
            m_surface = nullptr;
            hr = m_composition->CreateSurface(m_surfaceSize.cx, m_surfaceSize.cy, DXGI_FORMAT_B8G8R8A8_UNORM,
                                              DXGI_ALPHA_MODE_PREMULTIPLIED, &m_surface);
            if (FAILED(hr)) {
                m_surfaceSize = {};
                return hr;
            }
            m_contentSet = false;
            update = {0, 0, m_surfaceSize.cx, m_surfaceSize.cy};
            updateRect = nullptr;
        }

        // The surface is a part of a bigger texture, at `offset`.
        ComPtr<ID3D11Texture2D> texture;
        POINT offset;
        hr = m_surface->BeginDraw(updateRect, IID_PPV_ARGS(&texture), &offset);
        if (FAILED(hr)) {
            return hr;
        }
        m_drawn = size;
        ComPtr<ID3D11RenderTargetView> target;
        hr = m_device->CreateRenderTargetView(texture.Get(), nullptr, &target);
        if (SUCCEEDED(hr)) {
            // Also wipes what the last picture has outside of this one.
            const float clear[4] = {};
            OffsetRect(&update, offset.x, offset.y);
            m_context->ClearView(target.Get(), clear, &update, 1);

            const RECT whole{offset.x, offset.y, offset.x + size.cx, offset.y + size.cy};
            constants.origin[0] = (float)(offset.x + cursor.x - area.left);
            constants.origin[1] = (float)(offset.y + cursor.y - area.top);
            for (auto& screen : screens) {
                // Usually one, or more if the glass is between monitors.
                RECT part = screen->rect;
                OffsetRect(&part, whole.left - area.left, whole.top - area.top);
                if (!screen->complete || !IntersectRect(&part, &part, &whole)) {
                    continue;
                }
                constants.cursor[0] = (float)(cursor.x - screen->rect.left);
                constants.cursor[1] = (float)(cursor.y - screen->rect.top);
                screen->GetUv(constants.uvMatrix, constants.uvOffset);
                constants.linearInput = screen->desc.Format == DXGI_FORMAT_R16G16B16A16_FLOAT;
                constants.whiteScale = screen->whiteScale;
                ID3D11ShaderResourceView* view = screen->view.Get();
                if (m_shown || snapshot.IsOn()) {
                    view = Compose(*screen, area, constants, cursor);
                }
                m_painter.Draw(m_context.Get(), target.Get(), whole, part, constants, view, from, to);
                if (snapshot.IsOn()) {
                    snapshot.Take(m_device.Get(), m_context.Get(), texture.Get(), whole, view, constants.pathCount > 0, m_shown);
                }
            }
        }
        HRESULT endHr = m_surface->EndDraw();
        if (FAILED(hr) || FAILED(endHr)) {
            return FAILED(hr) ? hr : endHr;
        }

        // The picture and its position change together, in one commit.
        m_visual->SetOffsetX((float)(area.left - windowOrigin.x));
        m_visual->SetOffsetY((float)(area.top - windowOrigin.y));
        if (!m_contentSet) {
            m_visual->SetContent(m_surface.Get());
            m_contentSet = true;
        }
        return m_composition->Commit();
    }

    HRESULT Clear() {
        if (!m_contentSet) {
            return S_OK;
        }
        m_contentSet = false;
        m_visual->SetContent(nullptr);
        return m_composition->Commit();
    }

   private:
    struct Picture {
        HWND window = nullptr;
        HANDLE handle = nullptr, serial = nullptr;
        ComPtr<ID3D11ShaderResourceView> view;
        SIZE size{};
        POINT at{};
        bool shown = false, covered = false;  // Covered: other windows can be above it.
    };

    // The screen around `area`, with the windows that the capture doesn't have.
    // Changes `c` to look there.
    ID3D11ShaderResourceView* Compose(const Screen& screen, RECT area, GlassConstants& c, POINT cursor) {
        // The glass bends light from a bit further away.
        const LONG reach = (LONG)std::ceil(c.scale * 0.6f) + 4;
        InflateRect(&area, reach, reach);
        snapshot.SetReach(reach);
        const SIZE size{area.right - area.left, area.bottom - area.top};
        if (!m_patchTarget || m_patchSize.cx < size.cx || m_patchSize.cy < size.cy) {
            m_patchSize = {std::max(m_patchSize.cx, (size.cx + 127) & ~127), std::max(m_patchSize.cy, (size.cy + 127) & ~127)};
            D3D11_TEXTURE2D_DESC td{};
            td.Width = m_patchSize.cx, td.Height = m_patchSize.cy;
            td.MipLevels = td.ArraySize = 1;
            td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            td.SampleDesc.Count = 1;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
            ComPtr<ID3D11Texture2D> texture;
            m_patchTarget = nullptr, m_patchView = nullptr;
            if (FAILED(m_device->CreateTexture2D(&td, nullptr, &texture)) ||
                FAILED(m_device->CreateShaderResourceView(texture.Get(), nullptr, &m_patchView)) ||
                FAILED(m_device->CreateRenderTargetView(texture.Get(), nullptr, &m_patchTarget))) {
                m_patchTarget = nullptr;
                m_patchSize = {};
                return screen.view.Get();
            }
        }
        GlassConstants layer = c;
        layer.cursor[0] = (float)(area.left - screen.rect.left);
        layer.cursor[1] = (float)(area.top - screen.rect.top);
        m_painter.Layer(m_context.Get(), m_patchTarget.Get(), size, layer, screen.view.Get(), false);
        layer.uvOffset[0] = layer.uvOffset[1] = layer.uvMatrix[1] = layer.uvMatrix[2] = 0;
        for (const Picture& p : m_pictures) {
            if (p.shown && p.view) {
                layer.cursor[0] = (float)(area.left - p.at.x);
                layer.cursor[1] = (float)(area.top - p.at.y);
                layer.uvMatrix[0] = 1.0f / p.size.cx;
                layer.uvMatrix[3] = 1.0f / p.size.cy;
                m_painter.Layer(m_context.Get(), m_patchTarget.Get(), size, layer, p.view.Get(), true);
            }
        }
        c.cursor[0] = (float)(cursor.x - area.left);
        c.cursor[1] = (float)(cursor.y - area.top);
        c.uvMatrix[0] = 1.0f / m_patchSize.cx;
        c.uvMatrix[3] = 1.0f / m_patchSize.cy;
        c.uvMatrix[1] = c.uvMatrix[2] = c.uvOffset[0] = c.uvOffset[1] = 0;
        c.linearInput = 0;
        c.whiteScale = 1;
        return m_patchView.Get();
    }

    std::vector<Picture> m_pictures;
    size_t m_shown = 0;
    ULONGLONG m_lookAt = 0;
    ComPtr<ID3D11ShaderResourceView> m_patchView;
    ComPtr<ID3D11RenderTargetView> m_patchTarget;
    SIZE m_patchSize{};
    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext1> m_context;
    GlassPainter m_painter;
    ComPtr<IDCompositionDevice> m_composition;
    ComPtr<IDCompositionTarget> m_target;
    ComPtr<IDCompositionVisual> m_visual;
    ComPtr<IDCompositionSurface> m_surface;
    SIZE m_surfaceSize{};
    SIZE m_drawn{};  // Size of the last picture.
    bool m_contentSet = false;
};

class Overlay {
   public:
    std::atomic<unsigned> beats = 0;  // Goes up while all is well.

    explicit Overlay(HANDLE exitEvent) : m_exitEvent(exitEvent) {}

    bool Run() {
        if (!Init()) {
            Uninit();
            return false;
        }
        while (WaitForSingleObject(m_exitEvent, 0) != WAIT_OBJECT_0) {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            m_smooth.Mark(Evenness::kMessages);
            Tick();
            m_smooth.Mark(Evenness::kDraw);
            beats++;
            WaitForNextFrame();
            m_smooth.Mark(Evenness::kWait);
            m_smooth.Done(m_movedAt == m_busyAt && !m_listens && !m_fullscreen, [] { return Eye::Told(); });
        }
        Uninit();
        return true;
    }

   private:
    static constexpr WCHAR kClassName[] = L"FurtherisCursor";

    bool Init() {
        auto user32 = GetModuleHandleW(L"user32.dll");
        m_getWindowBand = (BOOL(WINAPI*)(HWND, DWORD*))(void*)GetProcAddress(user32, "GetWindowBand");
        // Windows 11. Unlike DwmFlush, it follows the fastest monitor.
        m_waitForClock = (DWORD(WINAPI*)(UINT, const HANDLE*, DWORD))(void*)GetProcAddress(GetModuleHandleW(L"dcomp.dll"),
                                                                                           "DCompositionWaitForCompositorClock");
        QueryPerformanceFrequency(&m_frequency);
        QueryPerformanceCounter(&m_start);
        m_lastTick = m_start;
        m_settings = LookFromSettings();

        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        m_window = CreateWindowExW(
            WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            kClassName, L"Furtheris", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, this);
        if (!m_window) {
            Log(Format(L"Cursor: CreateWindowEx failed: %u", GetLastError()));
            return false;
        }
        SetLayeredWindowAttributes(m_window, 0, 255, LWA_ALPHA);
        if (!Exclude()) {
            Log(Format(L"Cursor: Windows 10 2004 or newer is needed: %u", GetLastError()));
            return false;
        }
        // So that the taskbar doesn't take it for a full-screen app.
        SetPropW(m_window, L"NonRudeHWND", (HANDLE)TRUE);
        FitWindow();
        ShowWindow(m_window, SW_SHOWNOACTIVATE);

        return m_canHide = m_systemCursor.Init();
    }

    // The glass mustn't capture and refract itself: either nobody can, or it looks past itself.
    bool Exclude() {
        const bool seen = SeenByOthers() == 2;
        if (m_renderer) {
            for (auto& screen : m_renderer->screens) {
                screen->LookPast(seen ? std::vector<HWND>{m_window} : std::vector<HWND>{});
            }
        }
        return SetWindowDisplayAffinity(m_window, seen ? WDA_NONE : WDA_EXCLUDEFROMCAPTURE);
    }

    void Uninit() {
        m_systemCursor.SetHidden(false);
        m_systemCursor.Uninit();
        m_renderer = nullptr;
        if (m_window) {
            DestroyWindow(m_window);
        }
        UnregisterClassW(kClassName, GetModuleHandleW(nullptr));
    }

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
        }
        auto* self = (Overlay*)GetWindowLongPtrW(window, GWLP_USERDATA);
        switch (message) {
            case WM_NCHITTEST:
                return HTTRANSPARENT;
            case WM_APP + 1:
                g_recording = wParam != 0;
                self->m_settingsChanged = true;
                return 0;
            case WM_APP + 2:
                if (self->m_renderer) {
                    self->m_renderer->snapshot.Start();
                }
                return 0;
            case WM_APP + 3:
                g_asleep = wParam != 0;
                return 0;
            case WM_INPUT:
                self->WakeUp();
                break;
            case WM_CLOSE:
                SetEvent(self->m_exitEvent);
                return 0;
            case WM_DISPLAYCHANGE:
                self->m_displayChanged = true;
                break;
            case WM_DPICHANGED:
                return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    // The window covers all monitors and never moves, only the picture in it
    // does. It's click-through, and costs nothing where it's empty.
    void FitWindow() {
        m_windowOrigin = {GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN)};
        SetWindowPos(m_window, HWND_TOPMOST, m_windowOrigin.x, m_windowOrigin.y, GetSystemMetrics(SM_CXVIRTUALSCREEN),
                     GetSystemMetrics(SM_CYVIRTUALSCREEN), SWP_NOACTIVATE);
    }

    // While the mouse rests and nothing moves behind it, there's no need for every
    // frame. The first move ends that at once, as Windows tells about it.
    bool Rest() {
        if (GetTickCount64() - m_busyAt < 600) {
            return false;
        }
        RAWINPUTDEVICE mouse{1, 2, RIDEV_INPUTSINK, m_window};
        if (!m_listens && !(m_listens = RegisterRawInputDevices(&mouse, 1, sizeof(mouse)))) {
            return false;
        }
        MsgWaitForMultipleObjects(1, &m_exitEvent, FALSE, g_asleep ? 300 : 40, QS_ALLINPUT);
        return true;
    }
    void WakeUp() {
        g_asleep = false;
        m_busyAt = GetTickCount64();
        if (m_listens) {
            RAWINPUTDEVICE mouse{1, 2, RIDEV_REMOVE, nullptr};
            RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
            m_listens = false;
        }
    }

    void WaitForNextFrame() {
        if (Rest()) {
            return;
        }
        if (m_waitForClock) {
            DWORD result = m_waitForClock(1, &m_exitEvent, 100);
            if (result != WAIT_FAILED) {
                return;
            }
        } else {
            // It isn't documented to wait if there's nothing to compose.
            LARGE_INTEGER before, after;
            QueryPerformanceCounter(&before);
            HRESULT hr = DwmFlush();
            QueryPerformanceCounter(&after);
            if (SUCCEEDED(hr)) {
                if ((after.QuadPart - before.QuadPart) * 2000 < m_frequency.QuadPart) {
                    Sleep(3);
                }
                return;
            }
        }
        Sleep(16);
    }

    DWORD WindowBand(HWND window) const {
        DWORD band = 1;  // ZBID_DESKTOP
        if (m_getWindowBand) {
            m_getWindowBand(window, &band);
        }
        return band;
    }

    // Start, notifications and the like are above all normal topmost windows.
    bool IsUnderSystemWindow(POINT pt) const {
        HWND window = GetAncestor(WindowFromPoint(pt), GA_ROOT);
        return window && WindowBand(window) > 1;
    }

    // Menus, tooltips and other topmost windows open above ours.
    void StayOnTop() {
        HWND window = m_window;
        for (int i = 0; i < 24; i++) {
            window = GetWindow(window, GW_HWNDPREV);
            if (!window) {
                return;
            }
            if (IsWindowVisible(window) && WindowBand(window) <= 1) {
                SetWindowPos(m_window, HWND_TOPMOST, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING);
                return;
            }
        }
    }

    static bool IsFullscreen() {
        if (fullscreen::IsExclusive()) {
            return true;
        }
        HWND window = GetForegroundWindow();
        if (!window || window == GetShellWindow()) {
            return false;
        }
        WCHAR name[32] = L"";
        GetClassNameW(window, name, ARRAYSIZE(name));
        if (wcscmp(name, L"WorkerW") == 0 || wcscmp(name, L"Progman") == 0) {
            return false;
        }
        MONITORINFO mi{sizeof(mi)};
        return GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi) && fullscreen::Covers(window, mi.rcMonitor);
    }

    float TargetScale(HMONITOR monitor) const {
        float scale = m_settings.size;
        UINT dpiX, dpiY;
        if (SUCCEEDED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY))) {
            scale *= dpiX / 96.0f;
        }
        return std::min(scale, 640.0f);
    }

    bool EnsureRenderer(HMONITOR monitor) {
        if (m_displayChanged) {
            m_displayChanged = false;
            m_renderer = nullptr;
            m_measured = nullptr;
            FitWindow();
        }
        if (m_renderer && m_renderer->Find(monitor)) {
            return true;
        }
        ULONGLONG now = GetTickCount64();
        if (now < m_rendererRetryAt) {
            return false;
        }
        // Starting takes a moment, and there's no glass meanwhile.
        m_systemCursor.SetHidden(false);
        m_renderer = nullptr;
        auto renderer = std::make_unique<Renderer>();
        HRESULT hr = renderer->Init(m_window, monitor);
        if (FAILED(hr)) {
            Log(Format(L"Cursor: Can't start drawing: 0x%08X", hr));
            m_rendererRetryAt = now + 2000;
            return false;
        }
        m_renderer = std::move(renderer);
        Exclude();
        return true;
    }

    void Tick() {
        LARGE_INTEGER qpc;
        QueryPerformanceCounter(&qpc);
        float dt = (float)(qpc.QuadPart - m_lastTick.QuadPart) / (float)m_frequency.QuadPart;
        dt = std::clamp((float)EvenStep(dt, m_smooth.period), 0.0005f, 0.05f);
        m_lastTick = qpc;
        double time = (double)(qpc.QuadPart - m_start.QuadPart) / m_frequency.QuadPart;

        bool redraw = m_settingsChanged;
        if (redraw) {
            m_settingsChanged = false;
            g_settings.Load();
            m_settings = LookFromSettings();
            Exclude();
        }

        ULONGLONG now = GetTickCount64();
        if (now >= m_fullscreenCheckAt) {
            m_fullscreenCheckAt = now + 250;
            m_fullscreen = m_settings.pauseInFullscreen && IsFullscreen();
        }

        // Not there on a secure desktop, and while an app hides the cursor.
        CURSORINFO ci{sizeof(ci)};
        bool known = GetCursorInfo(&ci);
        bool showing = known && (ci.flags & CURSOR_SHOWING) && !(ci.flags & CURSOR_SUPPRESSED) && ci.hCursor;
        POINT cursor = known ? ci.ptScreenPos : m_cursor;
        bool moved = cursor.x != m_cursor.x || cursor.y != m_cursor.y;
        if (moved) {
            WakeUp();
            m_movedAt = m_busyAt;
        }

        bool glass = known && !m_fullscreen;
        Shape shape = Shape::Count;
        if (glass && showing) {
            shape = ShapeForCursor(ci.hCursor, m_settings.style);
            // Apps can swap cursors for a moment while the mouse moves.
            m_foreignTicks = shape == Shape::Count ? m_foreignTicks + 1 : 0;
            if (m_foreignTicks > 1 || (m_foreignTicks == 1 && m_motion.opacity == 0)) {
                glass = false;
            }
        }
        if (m_renderer) {
            m_renderer->snapshot.Step();
        }
        const bool lens = m_settings.style == Style::Lens;
        if (glass && !lens && !m_canHide) {
            glass = false;
        }
        if (glass && showing) {
            if (moved || now >= m_bandCheckAt) {
                m_bandCheckAt = now + 60;
                m_underSystem = IsUnderSystemWindow(cursor);
            }
            glass = !m_underSystem;
        }

        if (m_fullscreen) {
            // Nothing of ours should be on the screen of a game.
            m_systemCursor.Blank(false);
            m_systemCursor.SetHidden(false);
            if (m_renderer) {
                m_renderer->Clear();
                m_renderer->StopCapture();
            }
            if (!m_windowHidden) {
                ShowWindow(m_window, SW_HIDE);
                m_windowHidden = true;
            }
            m_motion.opacity = 0;
            m_trail.Clear();
            m_cursor = cursor;
            WaitForSingleObject(m_exitEvent, 50);
            return;
        }
        if (m_windowHidden) {
            ShowWindow(m_window, SW_SHOWNOACTIVATE);
            m_windowHidden = false;
        }

        HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
        if (!EnsureRenderer(monitor)) {
            m_systemCursor.Blank(false);
            m_systemCursor.SetHidden(false);
            m_cursor = cursor;
            return;
        }

        bool visible = glass && showing;
        const float scale = TargetScale(monitor);
        if (monitor != m_measured) {
            m_measured = monitor;
            m_smooth.period = PeriodOf(monitor);
            m_pixelsPerCm = PixelsPerCm(monitor);
        }
        if (visible && m_motion.opacity == 0) {
            // Coming back: don't animate what happened in the meantime.
            m_motion.Rest(scale);
            m_motion.from = m_motion.to = shape;
            m_trail.Clear();
            m_speed = 0;
            moved = false;
        }

        if (!g_asleep && (visible || m_motion.opacity > 0)) {
            const RECT around = Renderer::Area(cursor, std::max(scale, m_motion.size.x));
            redraw |= m_renderer->Capture(around, GetTickCount64() - m_movedAt > 150);
            if (SeenByOthers() != 2) {
                redraw |= m_renderer->FindPictures(around);
            } else {
                m_renderer->ForgetPictures();  // It sees them itself.
            }
            Screen* screen = m_renderer->Find(monitor);
            if (!screen->complete) {
                visible = glass = false;
            }
        }

        if (visible && shape != Shape::Count) {
            m_motion.SetShape(shape);
        }
        bool pressed = m_settings.clickEffect && ((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON)) & 0x8000);
        V2 velocity{0, 0};
        if (moved) {
            velocity = V2{(float)(cursor.x - m_cursor.x), (float)(cursor.y - m_cursor.y)} * (1 / (dt * scale));
        }
        redraw |= moved || !m_motion.IsResting(scale, pressed, visible) || GetShapeInfo(m_motion.to).busyRadius > 0;
        m_motion.Step(dt, scale, velocity, m_settings.wobble, pressed, visible);
        m_cursor = cursor;

        // In cm/s, evened out over a few ms, as mouse reports aren't even.
        m_speed += (Len(velocity) * scale / m_pixelsPerCm - m_speed) * (1 - std::exp(-dt / 0.018f));
        if (m_settings.motionBlur) {
            float strength =
                m_settings.drawSpeed > 0 ? SmoothStep(m_settings.drawSpeed * 0.5f, m_settings.drawSpeed, m_speed) : 1.0f;
            m_trail.Add(cursor, time, strength, m_settings.trailSeconds);
        } else {
            m_trail.Clear();
        }

        HRESULT hr = S_OK;
        if (m_motion.opacity <= 0) {
            hr = m_renderer->Clear();
        } else {
            StayOnTop();
            GlassConstants constants{};
            FillConstants(constants, m_settings, m_motion, (float)std::fmod(time, 1000.0));
            RECT area = Renderer::Area(cursor, constants.scale);
            RECT trail = m_trail.Fill(constants, time, m_settings.trailOpacity, m_settings.trailSeconds);
            area.left += trail.left;
            area.top += trail.top;
            area.right += trail.right;
            area.bottom += trail.bottom;
            // Once more after the blur is gone, to wipe it.
            redraw |= constants.pathCount > 0 || m_blurred;
            constants.head = 1;
            if (constants.pathCount > 0 && m_settings.hideWhenFast && !lens) {
                // Not completely, so that it can always be seen where it is.
                constants.head -= 0.7f * SmoothStep(m_settings.hideSpeed, m_settings.hideSpeed * 1.5f, m_speed);
            }
            if (redraw) {
                WakeUp();
                hr = m_renderer->Draw(cursor, area, m_windowOrigin, constants, m_motion.from, m_motion.to);
                m_blurred = constants.pathCount > 0;
            }
        }
        if (FAILED(hr)) {
            // The driver was updated or restarted, for example.
            Log(Format(L"Cursor: Drawing failed: 0x%08X", hr));
            m_renderer = nullptr;
            m_rendererRetryAt = now + 500;
            m_motion.opacity = 0;
            glass = false;
        }

        // An app that hides the cursor, e.g. while typing, doesn't bring the
        // normal one back, so that it doesn't flash when it's shown again.
        // Over an app's own cursor they can stay empty, as none of them is shown.
        const bool foreign = known && showing && shape == Shape::Count;
        m_systemCursor.Blank(SeenByOthers() == 2 && !lens && (glass || (foreign && m_systemCursor.IsBlanked())));
        m_systemCursor.SetHidden(glass && !lens);
    }

    HANDLE m_exitEvent;
    bool m_settingsChanged = false;
    Look m_settings;
    HWND m_window = nullptr;
    POINT m_windowOrigin{};
    bool m_windowHidden = false;
    bool m_displayChanged = false;
    std::unique_ptr<Renderer> m_renderer;
    ULONGLONG m_rendererRetryAt = 0;
    ULONGLONG m_busyAt = 0, m_movedAt = 0;
    Evenness m_smooth{L"Cursor"};
    bool m_listens = false;  // For the first move.
    SystemCursor m_systemCursor;
    bool m_canHide = false;
    GlassMotion m_motion;
    Trail m_trail;
    bool m_blurred = false;    // The last picture had motion blur.
    float m_speed = 0;         // cm/s
    float m_pixelsPerCm = 38;  // Of the monitor `m_measured`.
    HMONITOR m_measured = nullptr;
    POINT m_cursor{};
    int m_foreignTicks = 0;
    bool m_underSystem = false;
    ULONGLONG m_bandCheckAt = 0;
    bool m_fullscreen = false;
    ULONGLONG m_fullscreenCheckAt = 0;
    LARGE_INTEGER m_frequency{}, m_start{}, m_lastTick{};
    BOOL(WINAPI* m_getWindowBand)(HWND, DWORD*) = nullptr;
    DWORD(WINAPI* m_waitForClock)(UINT, const HANDLE*, DWORD) = nullptr;
};

}  // namespace cursor
