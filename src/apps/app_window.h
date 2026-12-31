// A window of one of our own apps: content, and glass above it that bends the
// content. It draws its own title bar, but behaves like any other window.
#pragma once
#include <imm.h>
#include <propkey.h>
#include <propvarutil.h>

#include "../core/settings.h"
#include "../core/window_buttons.h"
#include "../glass/canvas.h"
#include "../glass/soft.h"
#include "../shell/glyphs.h"
#include "../shell/menus.h"
#include "behind.h"

struct GlassPanel {
    // Glass is only what floats above the rest, like a menu. The list at the
    // side lets the desktop through, and bars and pills are flat.
    enum Kind { Glass, Side, Bar, Pill };

    D2D_RECT_F rect;
    float radius = 20;
    float strength = 1;  // How much color it has, 1 = normal.
    float opacity = 1;
    Kind kind = Glass;

    static GlassPanel Flat(Kind kind, const D2D_RECT_F& r) { return {r, kind == Pill ? (r.bottom - r.top) / 2 : 0, 1, 1, kind}; }
};

struct Palette {
    bool dark;
    Color back, ink, faint, side, bar, pill, card, line, accent = theme::Accent();

    static Palette Now() {
        Palette p;
        p.dark = IsDark();
        p.back = p.dark ? Color{0.157f, 0.157f, 0.157f} : Color{1, 1, 1};
        p.ink = p.dark ? Color{0.95f, 0.95f, 0.95f} : Color{0.07f, 0.07f, 0.08f};
        p.side = p.dark ? Color{0.125f, 0.130f, 0.135f} : Color{0.920f, 0.922f, 0.926f};
        p.bar = p.back;
        p.pill = p.dark ? Color{0.267f, 0.267f, 0.267f} : Color{0.927f, 0.927f, 0.932f};
        p.card = p.dark ? Color{0.186f, 0.186f, 0.186f} : Color{1, 1, 1};
        p.line = p.dark ? Color{0.235f, 0.235f, 0.235f} : Color{0.895f, 0.895f, 0.9f};
        if (!p.dark) {
            p.accent = theme::OnWhite();
        }
        p.faint = {p.ink.r, p.ink.g, p.ink.b, 0.55f};
        return p;
    }
    Color Ink(float a) const { return {ink.r, ink.g, ink.b, a}; }
};

// The graphics card, once for all windows, as each time takes a lot of memory.
struct Graphics {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext1> context;
    GlassPainter painter;

    ~Graphics() { Plotter::Drop(device.Get()); }

    static std::shared_ptr<Graphics> Shared(HRESULT& hr) {
        static std::weak_ptr<Graphics> shared;
        auto now = shared.lock();
        if (now && now->device->GetDeviceRemovedReason() == S_OK) {
            hr = S_OK;
            return now;
        }
        now = std::make_shared<Graphics>();
        ComPtr<ID3D11DeviceContext> context;
        for (auto type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
            hr = D3D11CreateDevice(nullptr, type, nullptr,
                               kDeviceFlags, nullptr, 0, D3D11_SDK_VERSION, &now->device,
                                   nullptr, &context);
            if (SUCCEEDED(hr)) {
                break;
            }
        }
        if (SUCCEEDED(hr)) hr = context.As(&now->context);
        if (SUCCEEDED(hr)) hr = now->painter.Init(now->device.Get());
        if (FAILED(hr)) {
            return nullptr;
        }
        shared = now;
        return now;
    }
};

// Draws in layers: content, glass, what's on the glass, and an open menu.
class AppSurface {
   public:
    ~AppSurface() {
        if (m_context) {
            m_target = nullptr;
            m_context->ClearState();
            m_context->Flush();  // Or the window's memory stays for a while.
        }
    }

    HRESULT Init(HWND window) {
        m_window = window;
        HRESULT hr;
        m_graphics = Graphics::Shared(hr);
        if (!m_graphics) {
            return hr;
        }
        m_device = m_graphics->device;
        m_context = m_graphics->context;
        ComPtr<IDXGIDevice1> dxgi;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory2> factory;
        hr = m_device.As(&dxgi);
        if (SUCCEEDED(hr)) hr = dxgi->GetAdapter(&adapter);
        if (SUCCEEDED(hr)) hr = adapter->GetParent(IID_PPV_ARGS(&factory));
        DXGI_SWAP_CHAIN_DESC1 sd{};
        sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = 2;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        sd.Scaling = DXGI_SCALING_NONE;
        // With this one, what's outside of the round corners can be left out.
        if (SUCCEEDED(hr) && (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP)) {
            sd.Width = std::max(1L, Client().right), sd.Height = std::max(1L, Client().bottom);
            sd.Scaling = DXGI_SCALING_STRETCH;
            sd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
            HRESULT way = factory->CreateSwapChainForComposition(m_device.Get(), &sd, nullptr, &m_swap);
            if (SUCCEEDED(way)) way = DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&m_composition));
            if (SUCCEEDED(way)) way = m_composition->CreateTargetForHwnd(window, TRUE, &m_place);
            if (SUCCEEDED(way)) way = m_composition->CreateVisual(&m_visual);
            if (SUCCEEDED(way)) way = m_visual->SetContent(m_swap.Get());
            if (SUCCEEDED(way)) way = m_place->SetRoot(m_visual.Get());
            if (SUCCEEDED(way)) way = m_composition->Commit();
            if (SUCCEEDED(way)) {
                m_round = true;
                return S_OK;
            }
            Log(Format(L"No round corners: 0x%08X", way));
            m_visual = nullptr, m_place = nullptr, m_composition = nullptr, m_swap = nullptr;
            sd.Width = sd.Height = 0;
            sd.Scaling = DXGI_SCALING_NONE;
            sd.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
        }
        if (SUCCEEDED(hr)) {
            hr = factory->CreateSwapChainForHwnd(m_device.Get(), window, &sd, nullptr, nullptr, &m_swap);
            if (FAILED(hr)) {
                sd.Scaling = DXGI_SCALING_STRETCH;
                hr = factory->CreateSwapChainForHwnd(m_device.Get(), window, &sd, nullptr, nullptr, &m_swap);
            }
        }
        if (SUCCEEDED(hr)) {
            factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
        }
        return hr;
    }

    ID3D11Device* Device() const { return m_device.Get(); }
    bool CanBeRound() const { return m_round; }
    ID3D11DeviceContext* Context() const { return m_context.Get(); }

    // False if it has to be made anew.
    bool Resize() {
        m_target = nullptr;
        m_context->ClearState();
        m_context->Flush();
        const RECT r = Client();
        const HRESULT hr = m_swap->ResizeBuffers(0, m_round ? std::max(1L, r.right) : 0, m_round ? std::max(1L, r.bottom) : 0, DXGI_FORMAT_UNKNOWN, 0);
        if (FAILED(hr)) {
            Log(Format(L"ResizeBuffers: 0x%08X", hr));
        }
        return SUCCEEDED(hr);
    }

    // While the window is minimized. All of it is drawn again when it comes back anyway.
    void Sleep() {
        for (Canvas* canvas : {&m_content, &m_chrome, &m_overlay, &m_sheet}) {
            canvas->Reset();
        }
        m_soft = {};
        m_context->Flush();
    }

    struct Layers {
        bool contentChanged = true;
        bool onlyMoved = false;         // Everything else is as it was.
        float corner = 0;               // How round the window is.
        D2D_RECT_F desktop{};           // Where the whole screen is, seen from the window,
        ID3D11ShaderResourceView* behind = nullptr;  // and its colors.
        std::function<void(Pen&)> content, chrome, overlay;
        std::function<void(GlassPainter&)> pictures;  // Drawn onto the content.
        std::vector<GlassPanel> panels, overlayPanels;
        // Something large above all of it, like a preview.
        std::vector<GlassPanel> sheetPanels;
        std::function<void(Pen&)> sheet;
        std::function<void(GlassPainter&)> sheetPictures;
    };

    HRESULT Render(const Layers& layers, float scale, const Palette& palette) {
        GlassPainter& painter = m_graphics->painter;
        RECT client;
        GetClientRect(m_window, &client);
        const float w = (float)std::max(1L, client.right), h = (float)std::max(1L, client.bottom);
        HRESULT hr = S_OK;
        if (!m_target) {
            ComPtr<ID3D11Texture2D> buffer;
            hr = m_swap->GetBuffer(0, IID_PPV_ARGS(&buffer));
            if (SUCCEEDED(hr)) hr = m_device->CreateRenderTargetView(buffer.Get(), nullptr, &m_target);
            if (FAILED(hr)) {
                return hr;
            }
        }
        const RECT area{0, 0, (LONG)w, (LONG)h};
        if (layers.contentChanged || !m_content.view || m_content.width != w || m_content.height != h) {
            if (!m_content.Paint(m_device.Get(), w, h, layers.content)) {
                return E_FAIL;
            }
            if (layers.pictures) {
                ComPtr<ID3D11RenderTargetView> onto;
                if (SUCCEEDED(m_device->CreateRenderTargetView(m_content.texture.Get(), nullptr, &onto))) {
                    painter.Begin(m_context.Get(), onto.Get(), area, palette.dark);
                    layers.pictures(painter);
                    painter.End();
                }
            }
            m_soft.Outdated();
        }
        if (!layers.onlyMoved || !m_chrome.view) {
            m_chrome.Paint(m_device.Get(), w, h, layers.chrome);
        }
        const bool overlay = !layers.overlayPanels.empty();
        if (overlay) {
            m_overlay.Paint(m_device.Get(), w, h, layers.overlay);
        } else {
            m_overlay.Reset();  // It isn't needed often, but takes memory.
        }
        const bool sheet = !layers.sheetPanels.empty();
        if (sheet) {
            m_sheet.Paint(m_device.Get(), w, h, layers.sheet);
        } else {
            m_sheet.Reset();
        }

        Backdrop back;
        back.view = m_content.view.Get();
        back.uvMatrix[0] = 1 / w;
        back.uvMatrix[3] = 1 / h;
        Backdrop soft = back;
        if (auto* view = m_soft.Get(painter, m_device.Get(), m_context.Get(), m_content.texture.Get(), m_content.view.Get())) {
            soft.view = view;
        }
        const D2D_RECT_F whole{0, 0, w, h};
        painter.Begin(m_context.Get(), m_target.Get(), area, palette.dark);
        painter.Picture(whole, m_content.view.Get(), 1);
        for (auto& panel : layers.panels) {
            const D2D_RECT_F& r = panel.rect;
            auto flat = [&](const Color& c, const D2D_RECT_F& at, float radius) { painter.Solid(at, radius, c.r, c.g, c.b, c.a * panel.opacity); };
            const float hair = std::max(1.0f, std::floor(scale));
            switch (panel.kind) {
                case GlassPanel::Glass: painter.Glass(r, Style(panel, scale, palette.dark), soft, 16 * scale, panel.opacity); break;
                case GlassPanel::Side:
                    flat(palette.side, r, 0);
                    if (layers.behind) {
                        const RECT part{(LONG)r.left, (LONG)r.top, (LONG)r.right, (LONG)r.bottom};
                        m_context->RSSetScissorRects(1, &part);
                        painter.Picture(layers.desktop, layers.behind, 1);
                        m_context->RSSetScissorRects(1, &area);
                    }
                    flat({0, 0, 0, palette.dark ? 0.30f : 0.10f}, {r.right - hair, r.top, r.right, r.bottom}, 0);
                    break;
                case GlassPanel::Bar: flat(palette.bar, r, 0); break;
                case GlassPanel::Pill: flat(palette.pill, r, panel.radius); break;
            }
        }
        if (m_chrome.view) {
            painter.Picture(whole, m_chrome.view.Get(), 1);
        }
        if (sheet && m_sheet.view) {
            painter.Solid(whole, 0, 0, 0, 0, 0.18f * layers.sheetPanels[0].opacity);
            for (auto& panel : layers.sheetPanels) {
                painter.Glass(panel.rect, Style(panel, scale, palette.dark), soft, 40 * scale, panel.opacity);
            }
            painter.Picture(whole, m_sheet.view.Get(), layers.sheetPanels[0].opacity);
            if (layers.sheetPictures) {
                layers.sheetPictures(painter);
            }
        }
        if (overlay && m_overlay.view) {
            for (auto& panel : layers.overlayPanels) {
                painter.Glass(panel.rect, Style(panel, scale, palette.dark), soft, 24 * scale, panel.opacity);
            }
            painter.Picture(whole, m_overlay.view.Get(), layers.overlayPanels[0].opacity);
        }
        if (layers.corner > 0) {
            const Color& c = palette.bar;
            const float ink = palette.dark ? 0.13f : 0.0f, keep = 0.87f;
            painter.Corners(whole, layers.corner, scale, {c.r * keep + ink, c.g * keep + ink, c.b * keep + ink});
        }
        painter.End();
        return m_swap->Present(1, 0);
    }

   private:
    RECT Client() const {
        RECT r{};
        GetClientRect(m_window, &r);
        return r;
    }

    static GlassStyle Style(const GlassPanel& panel, float s, bool dark) {
        GlassStyle glass;
        glass.highlight = 0.42f;
        glass.radius = panel.radius;
        glass.bevel = 12 * s;
        glass.depth = 22 * s * g_settings.refraction / 100;
        glass.dispersion = 0.10f * g_settings.refraction / 100;
        glass.blur = 7 * s;
        glass.shadow = 0.20f;
        const float colors[2][4] = {{0.985f, 0.99f, 1.0f, 0.44f}, {0.17f, 0.175f, 0.195f, 0.46f}};
        std::copy(colors[dark], colors[dark] + 4, glass.tint);
        glass.tint[3] = std::min(0.92f, glass.tint[3] * panel.strength);
        return glass;
    }

    HWND m_window = nullptr;
    std::shared_ptr<Graphics> m_graphics;
    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext1> m_context;
    ComPtr<IDXGISwapChain1> m_swap;
    ComPtr<ID3D11RenderTargetView> m_target;
    ComPtr<IDCompositionDevice> m_composition;
    ComPtr<IDCompositionTarget> m_place;
    ComPtr<IDCompositionVisual> m_visual;
    bool m_round = false;
    SoftCopy m_soft;
    Canvas m_content, m_chrome, m_overlay, m_sheet;
};

// A menu inside of the window.
class InlineMenu {
   public:
    bool IsOpen() const { return m_open; }

    // Opens with its left or right side at `x`, from `y` down.
    void Open(MenuEntries entries, float x, float y, Ui::Align align, float w, float h, float scale) {
        m_stack.clear();
        m_entries = std::move(entries);
        m_x = x, m_y = y, m_align = align, m_w = w, m_h = h, m_s = scale;
        m_open = !m_entries.empty();
        m_shown = {};
        m_hot = -1;
        Place();
        // In a long one, what's chosen is in sight.
        for (int i = 0; i < (int)m_entries.size(); i++) {
            if (const D2D_RECT_F r = Row(i); m_entries[i].checked && r.bottom > m_rect.bottom - 6 * m_s) {
                m_scroll = std::clamp(r.top - (m_rect.top + m_rect.bottom) / 2, 0.0f, std::max(0.0f, m_full - (m_rect.bottom - m_rect.top - 12 * m_s)));
                break;
            }
        }
    }
    void Close() { m_open = false; }

    bool Animate(float dt) {
        const float target = m_open ? 1.0f : 0.0f;
        if (m_shown.IsAt(target, 0.005f)) {
            m_shown = {target, 0};
            return false;
        }
        m_shown.Step(target, 900, 55, dt);
        return true;
    }
    bool Visible() const { return m_open; }

    GlassPanel Panel() const { return {m_rect, 14 * m_s, 1.65f, std::clamp(m_shown.x, 0.0f, 1.0f)}; }

    void Paint(Pen& pen, const Palette& c) const {
        const float s = m_s;
        D2D_RECT_F clip{m_rect.left, m_rect.top + 4 * s, m_rect.right, m_rect.bottom - 4 * s};
        pen.t->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_ALIASED);
        for (int i = 0; i < (int)m_entries.size(); i++) {
            const MenuEntry& e = m_entries[i];
            const D2D_RECT_F r = Row(i);
            const float y = (r.top + r.bottom) / 2;
            if (e.separator) {
                pen.Fill({r.left + 8 * s, y - 0.5f, r.right - 8 * s, y + 0.5f}, 0, c.Ink(0.15f));
                continue;
            }
            Color text = c.ink;
            if (!e.enabled) {
                text.a = 0.36f;
            } else if (i == m_hot) {
                pen.Fill(r, 8 * s, c.accent);
                text = {1, 1, 1};
            }
            if (i == 0 && !m_stack.empty()) {
                glyphs::Chevron(pen, r.left + 13 * s, y, 14 * s, text, true);
            } else if (e.checked) {
                glyphs::Check(pen, r.left + 13 * s, y, 14 * s, text);
            }
            pen.Text(e.text, {r.left + 26 * s, r.top, r.right - 8 * s, r.bottom}, 13 * s, text, i == 0 && !m_stack.empty());
            Color faint = text;
            faint.a *= i == m_hot ? 0.85f : 0.55f;
            if (e.children) {
                glyphs::Chevron(pen, r.right - 13 * s, y, 13 * s, faint, false);
            } else if (!e.hint.empty()) {
                pen.Text(e.hint, {r.left, r.top, r.right - 10 * s, r.bottom}, 12.5f * s, faint, false, Ui::Right);
            }
        }
        pen.t->PopAxisAlignedClip();
    }

    // These return whether something changed.
    bool Move(float x, float y) {
        const int hot = At(x, y);
        const bool changed = hot != m_hot;
        m_hot = hot;
        return changed;
    }
    bool Wheel(float steps) {
        const float room = m_rect.bottom - m_rect.top - 12 * m_s;
        m_scroll = std::clamp(m_scroll - steps * 54 * m_s, 0.0f, std::max(0.0f, m_full - room));
        return true;
    }
    void Click(float x, float y) {
        if (!m_open) {
            return;  // Closed with a key while the button was down.
        }
        if (x < m_rect.left || x > m_rect.right || y < m_rect.top || y > m_rect.bottom) {
            Close();
            return;
        }
        Choose(At(x, y));
    }
    void Key(WPARAM key) {
        const int n = (int)m_entries.size();
        if (key == VK_ESCAPE) {
            Close();
        } else if (key == VK_DOWN || key == VK_UP) {
            for (int k = 0, i = m_hot; k < n; k++) {
                i = i < 0 ? (key == VK_DOWN ? 0 : n - 1) : (i + (key == VK_DOWN ? 1 : n - 1)) % n;
                if (!m_entries[i].separator && m_entries[i].enabled) {
                    m_hot = i;
                    break;
                }
            }
        } else if (key == VK_RETURN || key == VK_SPACE || (key == VK_RIGHT && m_hot >= 0 && m_entries[m_hot].children)) {
            Choose(m_hot);
        } else if (key == VK_LEFT && !m_stack.empty()) {
            Choose(0);
        }
    }

   private:
    float Height(const MenuEntry& e) const { return (e.separator ? 11 : 28) * m_s; }

    void Place() {
        const float s = m_s;
        float width = 200 * s;
        m_full = 0;
        for (auto& e : m_entries) {
            width = std::max(width, Ui::Width(e.text, 13 * s) + (e.hint.empty() ? 0 : Ui::Width(e.hint, 12.5f * s) + 28 * s) + 60 * s);
            m_full += Height(e);
        }
        width = std::min(width, m_w - 16 * s);
        const float height = std::min(m_full + 12 * s, m_h - m_y - 8 * s);
        float x = m_align == Ui::Right ? m_x - width : m_x;
        x = std::clamp(x, 8 * s, std::max(8 * s, m_w - width - 8 * s));
        float y = m_y;
        if (height < m_full + 12 * s) {
            y = std::max(8 * s, m_h - 8 * s - m_full - 12 * s);  // No room below.
        }
        m_rect = {x, y, x + width, y + std::max(height, std::min(m_full + 12 * s, m_h - y - 8 * s))};
        m_scroll = 0;
    }
    D2D_RECT_F Row(int index) const {
        float y = m_rect.top + 6 * m_s - m_scroll;
        for (int i = 0; i < index; i++) {
            y += Height(m_entries[i]);
        }
        return {m_rect.left + 6 * m_s, y, m_rect.right - 6 * m_s, y + Height(m_entries[index])};
    }
    int At(float x, float y) const {
        if (y < m_rect.top + 4 * m_s || y > m_rect.bottom - 4 * m_s) {
            return -1;
        }
        for (int i = 0; i < (int)m_entries.size(); i++) {
            const D2D_RECT_F r = Row(i);
            if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) {
                return m_entries[i].separator || !m_entries[i].enabled ? -1 : i;
            }
        }
        return -1;
    }
    void Choose(int i) {
        if (i < 0 || !m_entries[i].enabled || m_entries[i].separator) {
            return;
        }
        if (i == 0 && !m_stack.empty()) {
            m_entries = std::move(m_stack.back());
            m_stack.pop_back();
        } else if (m_entries[i].children) {
            MenuEntries inner = m_entries[i].children();
            MenuEntry title;
            title.text = m_entries[i].text;
            inner.insert(inner.begin(), title);
            m_stack.push_back(std::move(m_entries));
            m_entries = std::move(inner);
        } else {
            auto action = m_entries[i].action;
            Close();
            if (action) {
                action();
            }
            return;
        }
        m_hot = -1;
        Place();
    }

    MenuEntries m_entries;
    std::vector<MenuEntries> m_stack;
    D2D_RECT_F m_rect{};
    float m_x = 0, m_y = 0, m_w = 0, m_h = 0, m_s = 1, m_full = 0, m_scroll = 0;
    Ui::Align m_align = Ui::Left;
    int m_hot = -1;
    bool m_open = false;
    Spring m_shown;
};

inline bool KeyDown(int key) {
    return GetKeyState(key) < 0;
}

inline bool SetClipboardText(HWND window, std::wstring text) {
    // Windows expects CRLF there.
    std::wstring out;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == L'\n' && (i == 0 || text[i - 1] != L'\r')) {
            out += L'\r';
        }
        out += text[i];
    }
    if (!OpenClipboardSoon(window)) {
        return false;
    }
    EmptyClipboard();
    const size_t bytes = (out.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    bool done = false;
    if (memory) {
        memcpy(GlobalLock(memory), out.c_str(), bytes);
        GlobalUnlock(memory);
        done = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
        if (!done) {
            GlobalFree(memory);
        }
    }
    CloseClipboard();
    return done;
}

inline std::wstring GetClipboardText(HWND window) {
    std::wstring text;
    if (OpenClipboardSoon(window)) {
        if (HANDLE memory = GetClipboardData(CF_UNICODETEXT)) {
            if (auto* p = (const wchar_t*)GlobalLock(memory)) {
                text.assign(p, wcsnlen(p, GlobalSize(memory) / sizeof(wchar_t)));
                GlobalUnlock(memory);
            }
        }
        CloseClipboard();
    }
    return text;
}

// One line of text to type into.
class TextField {
   public:
    std::wstring text;
    std::wstring placeholder;

    void SelectAll() { m_anchor = 0, m_caret = (int)text.size(); }
    void Select(int a, int b) { m_anchor = a, m_caret = b; }
    void Set(std::wstring value) {
        text = std::move(value);
        m_anchor = m_caret = (int)text.size();
    }

    // Returns whether the key was for the field.
    bool Key(HWND window, WPARAM key) {
        const bool ctrl = KeyDown(VK_CONTROL), shift = KeyDown(VK_SHIFT);
        const int n = (int)text.size();
        auto go = [&](int to) {
            m_caret = std::clamp(to, 0, n);
            if (!shift) {
                m_anchor = m_caret;
            }
        };
        switch (key) {
            case VK_LEFT:
                go(!shift && m_anchor != m_caret ? std::min(m_anchor, m_caret) : ctrl ? Word(-1) : Next(-1));
                return true;
            case VK_RIGHT:
                go(!shift && m_anchor != m_caret ? std::max(m_anchor, m_caret) : ctrl ? Word(1) : Next(1));
                return true;
            case VK_HOME:
                go(0);
                return true;
            case VK_END:
                go(n);
                return true;
            case VK_BACK:
                if (m_anchor == m_caret) {
                    m_anchor = ctrl ? Word(-1) : Next(-1);
                }
                Insert(L"");
                return true;
            case VK_DELETE:
                if (m_anchor == m_caret) {
                    m_anchor = ctrl ? Word(1) : Next(1);
                }
                Insert(L"");
                return true;
        }
        if (ctrl && !KeyDown(VK_MENU)) {
            const std::wstring chosen = text.substr(std::min(m_anchor, m_caret), std::abs(m_anchor - m_caret));
            switch (key) {
                case 'A':
                    SelectAll();
                    return true;
                case 'C':
                case 'X':
                    if (!chosen.empty() && SetClipboardText(window, chosen) && key == 'X') {
                        Insert(L"");
                    }
                    return true;
                case 'V': {
                    std::wstring pasted = GetClipboardText(window);
                    pasted = pasted.substr(0, pasted.find_first_of(L"\r\n"));
                    Insert(pasted);
                    return true;
                }
            }
        }
        return false;
    }
    bool Char(wchar_t c) {
        if (c < 32 || c == 127) {
            return false;
        }
        Insert(std::wstring(1, c));
        return true;
    }
    void Press(float x, bool extend) {
        m_caret = At(x);
        if (!extend) {
            m_anchor = m_caret;
        }
    }
    void DragTo(float x) { m_caret = At(x); }

    void Paint(Pen& pen, const D2D_RECT_F& r, float size, const Palette& c, bool focus, bool blink) {
        m_left = r.left;
        m_size = size;
        const float width = r.right - r.left;
        const float caret = Ui::Width(text.substr(0, m_caret), size);
        m_scroll = std::clamp(m_scroll, caret - width + 3, caret);
        m_scroll = std::max(0.0f, m_scroll);
        D2D_RECT_F clip = r;
        pen.t->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_ALIASED);
        const float y0 = (r.top + r.bottom) / 2 - size * 0.72f, y1 = (r.top + r.bottom) / 2 + size * 0.72f;
        if (text.empty()) {
            pen.Text(placeholder, r, size, c.Ink(0.42f));
        }
        if (focus && m_anchor != m_caret) {
            const float a = Ui::Width(text.substr(0, std::min(m_anchor, m_caret)), size),
                        b = Ui::Width(text.substr(0, std::max(m_anchor, m_caret)), size);
            pen.Fill({r.left + a - m_scroll, y0, r.left + b - m_scroll, y1}, 2, {c.accent.r, c.accent.g, c.accent.b, 0.38f});
        }
        pen.Text(text, {r.left - m_scroll, r.top, r.left - m_scroll + 100000, r.bottom}, size, c.ink);
        if (focus && blink) {
            const float x = std::round(r.left + caret - m_scroll);
            pen.Fill({x, y0, x + std::max(1.0f, size / 12), y1}, 0, c.accent);
        }
        pen.t->PopAxisAlignedClip();
    }
    float CaretX() const { return m_left + Ui::Width(text.substr(0, m_caret), m_size) - m_scroll; }

   private:
    void Insert(std::wstring what) {
        what.resize(std::min(what.find_first_of(L"\r\n"), what.size()));  // It's one line.
        const int a = std::min(m_anchor, m_caret), b = std::max(m_anchor, m_caret);
        text.replace(a, b - a, what);
        m_anchor = m_caret = a + (int)what.size();
    }
    // One letter further. An emoji is two in the text, and half of one is nothing.
    int Next(int step) const {
        const int n = (int)text.size();
        auto low = [&](int i) { return i > 0 && i < n && IS_LOW_SURROGATE(text[i]) && IS_HIGH_SURROGATE(text[i - 1]); };
        const int i = std::clamp(m_caret + step, 0, n);
        return low(i) ? i + step : i;
    }
    int Word(int step) const {
        int i = m_caret;
        const int n = (int)text.size();
        if (step < 0) {
            while (i > 0 && text[i - 1] == L' ') i--;
            while (i > 0 && text[i - 1] != L' ') i--;
        } else {
            while (i < n && text[i] != L' ') i++;
            while (i < n && text[i] == L' ') i++;
        }
        return i;
    }
    int At(float x) const {
        x += m_scroll - m_left;
        int best = 0;
        float last = 0;
        for (int i = 1; i <= (int)text.size(); i++) {
            if (i < (int)text.size() && IS_LOW_SURROGATE(text[i]) && IS_HIGH_SURROGATE(text[i - 1])) {
                continue;  // In the middle of an emoji.
            }
            const float w = Ui::Width(text.substr(0, i), m_size);
            if (x < (last + w) / 2) {
                break;
            }
            best = i;
            last = w;
        }
        return best;
    }

    int m_caret = 0, m_anchor = 0;
    float m_scroll = 0, m_left = 0, m_size = 14;
};

class AppWindow {
   public:
    virtual ~AppWindow() = default;

    bool Create(PCWSTR className, const std::wstring& title, float width, float height, PCWSTR appId) {
        g_settings.Load();
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1));
        wc.lpszClassName = className;
        RegisterClassExW(&wc);
        m_scale = GetDpiForSystem() / 96.0f;
        RECT work;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        const int w = std::min((int)(width * m_scale), (int)(work.right - work.left) * 9 / 10);
        const int h = std::min((int)(height * m_scale), (int)(work.bottom - work.top) * 9 / 10);
        // Not exactly above another window of ours.
        const int step = FindWindowW(className, nullptr) ? (int)(GetTickCount() / 1000 % 5 + 1) * (int)(22 * m_scale) : 0;
        const int x = work.left + (work.right - work.left - w) / 2 + std::min(step, (int)(work.right - work.left - w) / 2), y = work.top + (work.bottom - work.top - h) / 3 + std::min(step, (int)(work.bottom - work.top - h) / 3);
        m_window = CreateWindowExW(WS_EX_ACCEPTFILES | WS_EX_NOREDIRECTIONBITMAP, className, title.c_str(), WS_OVERLAPPEDWINDOW, x, y, w, h, nullptr, nullptr,
                                   wc.hInstance, this);
        if (!m_window) {
            return false;
        }
        m_scale = GetDpiForWindow(m_window) / 96.0f;
        m_surface = std::make_unique<AppSurface>();
        HRESULT hr = m_surface->Init(m_window);
        if (FAILED(hr)) {
            Log(Format(L"App window: 0x%08X", hr));
            return false;
        }
        // Windows then knows them apart, though they're one program.
        ComPtr<IPropertyStore> store;
        PROPVARIANT id;
        if (SUCCEEDED(SHGetPropertyStoreForWindow(m_window, IID_PPV_ARGS(&store))) && SUCCEEDED(InitPropVariantFromString(appId, &id))) {
            store->SetValue(PKEY_AppUserModel_ID, id);
            PropVariantClear(&id);
        }
        ApplyTheme();
        if (m_surface->CanBeRound()) {
            // Its line would follow the corners that Windows makes.
            const COLORREF none = 0xFFFFFFFE;
            DwmSetWindowAttribute(m_window, 34, &none, sizeof(none));
        }
        m_behind = Behind::Shared();
        m_behind->Refresh(m_behind, m_window, kNewWallpaper);
        // Makes Windows ask us where its frame ends.
        SetWindowPos(m_window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        return true;
    }

    bool IsOpen() const { return m_window && !m_gone; }

    // Shows a window that has started.
    void Show() {
        m_ready = true;
        ShowWindow(m_window, SW_SHOWNORMAL);
        SetForegroundWindow(m_window);
    }

    // All windows of our apps are in one thread, until the last one closes.
    static std::vector<std::unique_ptr<AppWindow>>& All() {
        static std::vector<std::unique_ptr<AppWindow>> all;
        return all;
    }
    static void RunAll() {
        double last = Seconds();
        bool moving = false;
        while (true) {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    return;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            std::erase_if(All(), [](auto& window) { return window->m_gone; });
            if (All().empty()) {
                return;
            }
            const double now = Seconds();
            const float dt = moving ? std::clamp((float)(now - last), 0.0005f, 0.05f) : 0.008f;
            last = now;
            bool drew = false;
            moving = OneFrame(dt, drew);
            if (!drew && !moving) {
                WaitMessage();
            }
        }
    }
    // Returns whether something still moves.
    static bool OneFrame(float dt, bool& drew) {
        bool moving = false;
        // By number, as a window may open another one.
        for (size_t i = 0; i < All().size(); i++) {
            AppWindow& window = *All()[i];
            const bool goes = !window.m_gone && window.Step(dt);
            moving |= goes;
            if (!window.m_gone && (window.m_dirty || goes)) {
                window.Draw();
                drew = true;
            }
        }
        return moving;
    }
    // Keeps all windows alive while a dialog of Windows has a loop of its own.
    struct DuringDialog {
        UINT_PTR timer = SetTimer(nullptr, 0, 10, [](HWND, UINT, UINT_PTR, DWORD) {
            bool drew = false;
            OneFrame(0.012f, drew);
        });
        DuringDialog() = default;
        DuringDialog(const DuringDialog&) = delete;
        ~DuringDialog() { KillTimer(nullptr, timer); }
    };

   protected:
    // What an app does.
    virtual Palette Colors() const { return Palette::Now(); }
    virtual void PaintContent(Pen& pen, const Palette& c, float w, float h) = 0;
    virtual void PaintPictures(GlassPainter&) {}
    virtual void PaintChrome(Pen& pen, const Palette& c, float w, float h) = 0;
    virtual std::vector<GlassPanel> Panels(float w, float h) = 0;
    virtual std::vector<GlassPanel> SheetPanels(float, float) { return {}; }
    virtual void PaintSheet(Pen&, const Palette&, float, float) {}
    virtual void PaintSheetPictures(GlassPainter&) {}
    virtual bool Animate(float) { return false; }  // Whether it goes on.
    virtual bool IsCaption(float, float) { return false; }
    virtual void MouseDown(float, float, int /*clicks*/) {}
    virtual void MouseMove(float, float, bool /*pressed*/) {}
    virtual void MouseUp(float, float) {}
    virtual void RightClick(float, float) {}
    virtual void Wheel(float /*steps*/, bool /*sideways*/) {}
    virtual void Key(WPARAM) {}
    virtual void Char(wchar_t) {}
    virtual void Resized() {}
    virtual void Dropped(const std::vector<std::wstring>&) {}
    virtual V2 LeastSize() const { return {460, 300}; }
    virtual bool Closing() { return true; }  // Whether it may close.
    virtual void Activated(bool) {}
    virtual HCURSOR Cursor(float, float) { return LoadCursorW(nullptr, IDC_ARROW); }
    virtual LRESULT Other(UINT message, WPARAM wParam, LPARAM lParam) {
        return DefWindowProcW(m_window, message, wParam, lParam);
    }

    void Invalidate(bool content = true) {
        m_dirty = true;
        m_contentDirty |= content;
    }
    // While Windows runs a loop of its own, like when something is dragged.
    void DrawNow() {
        Step(0.016f);
        if (m_dirty) {
            Draw();
        }
    }
    float Width() const {
        RECT r;
        GetClientRect(m_window, &r);
        return (float)r.right;
    }
    float Height() const {
        RECT r;
        GetClientRect(m_window, &r);
        return (float)r.bottom;
    }
    void SetTitle(const std::wstring& title) {
        if (title != m_title) {
            m_title = title;
            SetWindowTextW(m_window, title.c_str());
        }
    }
    void OpenMenu(MenuEntries entries, float x, float y, Ui::Align align) {
        m_menu.Open(std::move(entries), x, y, align, Width(), Height(), m_scale);
        Invalidate(false);
    }
    void PlaceIme(float x, float y) {
        if (HIMC context = ImmGetContext(m_window)) {
            COMPOSITIONFORM form{};
            form.dwStyle = CFS_POINT;
            form.ptCurrentPos = {(LONG)x, (LONG)y};
            ImmSetCompositionWindow(context, &form);
            ImmReleaseContext(m_window, context);
        }
    }

    // Back and forward are one flat piece with a line in the middle.
    static void PaintNav(Pen& pen, const Palette& c, const D2D_RECT_F (&r)[2], const bool (&can)[2], int hot, float s) {
        const float y = (r[0].top + r[0].bottom) / 2, middle = (r[0].right + r[1].left) / 2;
        for (int i = 0; i < 2; i++) {
            if (can[i] && hot == i) {
                pen.Fill({r[i].left + 2 * s, r[i].top + 3 * s, r[i].right - 2 * s, r[i].bottom - 3 * s}, (r[i].bottom - r[i].top) / 2 - 3 * s, c.Ink(0.09f));
            }
            glyphs::Chevron(pen, (r[i].left + r[i].right) / 2 + (i ? -1 : 1) * s, y, 25 * s, c.Ink(can[i] ? 0.92f : 0.30f), i == 0);
        }
        pen.Line(middle, y - 10 * s, middle, y + 10 * s, c.Ink(0.2f), s);
    }
    // `k` is how much it is on. Its knob is wider than high.
    static void PaintSwitch(Pen& pen, const Palette& c, float right, float y, float k, float s) {
        glyphs::Switch(pen, right, y, k, s, c.Ink(c.dark ? 0.22f : 0.15f), c.accent, c.dark);
    }
    static void PaintSearch(Pen& pen, const Palette& c, const D2D_RECT_F& r, float s) {
        const float round = (r.bottom - r.top) / 2;
        pen.Fill(r, round, c.Ink(c.dark ? 0.09f : 0.055f));
        pen.Stroke({r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f}, round, c.Ink(c.dark ? 0.09f : 0.07f), std::max(1.0f, std::floor(s)));
    }

    // Close, minimize and maximize, in the glass at the top left.
    static constexpr float kButtonsWidth = 84;
    D2D_RECT_F ButtonRect(int i) const {
        const float s = m_scale, x = (20 + i * buttons::kStep) * s, y = m_barTop + m_barHeight / 2, size = buttons::kSize * s;
        return {x, y - size / 2, x + size, y + size / 2};
    }

    HWND m_window = nullptr;
    float m_scale = 1;
    float m_barTop = 0, m_barHeight = 0;  // Where the buttons are, in pixels.
    bool m_active = true;
    InlineMenu m_menu;
    std::unique_ptr<AppSurface> m_surface;

   private:
    static constexpr UINT kNewWallpaper = WM_APP + 90;
    static constexpr float kCorner = 16;

    // A window that fills the screen, or a part of it, has straight corners.
    bool Round() const {
        static const auto arranged = (BOOL(WINAPI*)(HWND))(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "IsWindowArranged");
        return m_surface && m_surface->CanBeRound() && !IsZoomed(m_window) && !(arranged && arranged(m_window));
    }

    int ButtonAt(float x, float y) const {
        for (int i = 0; i < 3; i++) {
            const D2D_RECT_F r = ButtonRect(i);
            const float s = m_scale;
            if (x >= r.left - 4 * s && x < r.right + 5 * s && y >= r.top - 8 * s && y < r.bottom + 8 * s) {
                return i;
            }
        }
        return -1;
    }

    void PaintButtons(Pen& pen, const Palette& c) const {
        for (int i = 0; i < 3; i++) {
            const D2D_RECT_F r = ButtonRect(i);
            buttons::Paint(pen.t, i, (r.left + r.right) / 2, (r.top + r.bottom) / 2, m_scale, m_active || m_hotButton >= 0, m_hotButton >= 0,
                           m_pressedButton == i && m_hotButton == i, c.dark);
        }
    }

    bool Step(float dt) {
        const bool menu = m_menu.Animate(dt);
        m_dirty |= menu;
        const bool app = Animate(dt);
        m_contentDirty |= app;
        return menu || app;
    }

    void Draw() {
        if (IsIconic(m_window) || !m_surface || !m_ready) {
            m_dirty = false;
            return;
        }
        const Palette c = Colors();
        const float w = Width(), h = Height();
        AppSurface::Layers layers;
        layers.contentChanged = m_contentDirty;
        layers.onlyMoved = m_onlyMoved && !m_contentDirty;
        m_onlyMoved = false;
        layers.corner = Round() ? kCorner * m_scale : 0;
        layers.behind = m_behind ? m_behind->View(m_surface->Device(), c.dark) : nullptr;
        MONITORINFO monitor{sizeof(monitor)};
        POINT zero{};
        if (GetMonitorInfoW(MonitorFromWindow(m_window, MONITOR_DEFAULTTONEAREST), &monitor) && ClientToScreen(m_window, &zero)) {
            const RECT& m = monitor.rcMonitor;
            layers.desktop = {(float)(m.left - zero.x), (float)(m.top - zero.y), (float)(m.right - zero.x), (float)(m.bottom - zero.y)};
        }
        layers.content = [&](Pen& pen) {
            pen.Fill({0, 0, w, h}, 0, c.back);
            PaintContent(pen, c, w, h);
        };
        layers.pictures = [&](GlassPainter& painter) { PaintPictures(painter); };
        layers.panels = Panels(w, h);
        layers.chrome = [&](Pen& pen) {
            PaintChrome(pen, c, w, h);
            PaintButtons(pen, c);
            if (Round()) {
                // A thin edge, so that a dark window ends somewhere on a dark desktop.
                const float half = 0.5f * std::max(1.0f, std::floor(m_scale));
                pen.Stroke({half, half, w - half, h - half}, kCorner * m_scale - half, c.dark ? Color{1, 1, 1, 0.13f} : Color{0, 0, 0, 0.13f}, 2 * half);
            }
        };
        layers.sheetPanels = SheetPanels(w, h);
        layers.sheet = [&](Pen& pen) { PaintSheet(pen, c, w, h); };
        layers.sheetPictures = [&](GlassPainter& painter) { PaintSheetPictures(painter); };
        if (m_menu.Visible()) {
            layers.overlayPanels.push_back(m_menu.Panel());
            layers.overlay = [&](Pen& pen) { m_menu.Paint(pen, c); };
        }
        m_dirty = m_contentDirty = false;
        HRESULT hr = m_surface->Render(layers, m_scale, c);
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET || FAILED(hr)) {
            Log(Format(L"App drawing: 0x%08X", hr));
            Restart();
        }
    }
    // After the driver was updated, for example.
    void Restart() {
        LostSurface();
        m_surface = nullptr;  // A window can only have one at a time.
        m_surface = std::make_unique<AppSurface>();
        if (FAILED(m_surface->Init(m_window))) {
            m_surface = nullptr;
            SetTimer(m_window, 99, 1000, nullptr);
        }
        Invalidate();
    }

   protected:
    virtual void LostSurface() {}
    virtual void Relabel() {}  // The language may have changed.

   private:
    void ApplyTheme() {
        g_settings.Apply();
        BOOL dark = IsDark();
        DwmSetWindowAttribute(m_window, 20, &dark, sizeof(dark));
        Invalidate();
    }

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            auto* self = (AppWindow*)((CREATESTRUCTW*)lParam)->lpCreateParams;
            self->m_window = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)self);
        }
        auto* self = (AppWindow*)GetWindowLongPtrW(window, GWLP_USERDATA);
        return self ? self->OnMessage(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }

    LRESULT OnMessage(UINT message, WPARAM wParam, LPARAM lParam) {
        const float x = (float)GET_X_LPARAM(lParam), y = (float)GET_Y_LPARAM(lParam);
        switch (message) {
            case WM_NCCALCSIZE:
                if (wParam) {
                    // Everything but the title bar stays like Windows has it,
                    // with its shadow and edges to resize by.
                    auto& r = ((NCCALCSIZE_PARAMS*)lParam)->rgrc[0];
                    const LONG top = r.top;
                    DefWindowProcW(m_window, message, wParam, lParam);
                    r.top = top;
                    UINT edge = 0;
                    if (!IsZoomed(m_window) && m_surface && m_surface->CanBeRound() && SUCCEEDED(DwmGetWindowAttribute(m_window, 37, &edge, sizeof(edge))) && edge < 8) {
                        // The line that Windows keeps for its own edge is ours too.
                        r.left -= (LONG)edge, r.right += (LONG)edge, r.bottom += (LONG)edge;
                    }
                    if (IsZoomed(m_window)) {
                        const UINT dpi = GetDpiForWindow(m_window);
                        r.top += GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
                    }
                    return 0;
                }
                break;
            case WM_NCHITTEST: {
                const LRESULT hit = DefWindowProcW(m_window, message, wParam, lParam);
                if (hit != HTCLIENT) {
                    return hit;
                }
                POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ScreenToClient(m_window, &p);
                if (!IsZoomed(m_window) && p.y < 5 * m_scale) {
                    const float edge = 12 * m_scale;
                    return p.x < edge ? HTTOPLEFT : p.x > Width() - edge ? HTTOPRIGHT : HTTOP;
                }
                const float px = (float)p.x, py = (float)p.y;
                if (!m_menu.IsOpen() && ButtonAt(px, py) < 0 && IsCaption(px, py)) {
                    return HTCAPTION;
                }
                return HTCLIENT;
            }
            case kNewWallpaper:
                Invalidate(false);
                return 0;
            case WM_MOVE:
                // The desktop's colors at the side stay where they are.
                if (m_ready && m_surface && !IsIconic(m_window) && !IsZoomed(m_window)) {
                    m_onlyMoved = !m_dirty;
                    Draw();
                }
                return 0;
            case WM_NCACTIVATE:
                // -1 keeps Windows from drawing a title bar over ours.
                return DefWindowProcW(m_window, message, wParam, -1);
            case WM_ACTIVATE:
                m_active = LOWORD(wParam) != WA_INACTIVE;
                if (!m_active) {
                    m_menu.Close();
                }
                if (m_ready) {
                    Activated(m_active);
                }
                if (m_active && m_behind) {
                    m_behind->Refresh(m_behind, m_window, kNewWallpaper);
                }
                Invalidate();
                return 0;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                BeginPaint(m_window, &ps);
                EndPaint(m_window, &ps);
                Invalidate();
                return 0;
            }
            case WM_ERASEBKGND:
                return 1;
            case WM_GETMINMAXINFO: {
                // Never more than a small screen has.
                MONITORINFO mi{};
                mi.cbSize = sizeof(mi);
                GetMonitorInfoW(MonitorFromWindow(m_window, MONITOR_DEFAULTTONEAREST), &mi);
                ((MINMAXINFO*)lParam)->ptMinTrackSize = {std::min((LONG)(LeastSize().x * m_scale), mi.rcWork.right - mi.rcWork.left), std::min((LONG)(LeastSize().y * m_scale), mi.rcWork.bottom - mi.rcWork.top)};
                return 0;
            }
            case WM_SIZE:
                if (wParam == SIZE_MINIMIZED && m_surface) {
                    m_surface->Sleep();
                } else if (m_surface) {
                    if (!m_surface->Resize()) {
                        Restart();
                    }
                    m_menu.Close();
                    if (m_ready) {
                        Resized();
                    }
                    Invalidate();
                    Draw();  // At once, as Windows waits in a loop of its own.
                }
                return 0;
            case WM_DPICHANGED: {
                m_scale = LOWORD(wParam) / 96.0f;
                const RECT& r = *(const RECT*)lParam;
                SetWindowPos(m_window, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
                Resized();
                Invalidate();
                return 0;
            }
            case kSettingsChanged:
            case WM_SETTINGCHANGE:
                if (m_behind) {
                    m_behind->Refresh(m_behind, m_window, kNewWallpaper);
                }
                g_settings.Load();
                ApplyTheme();
                if (m_ready) {
                    Relabel();
                }
                return 0;
            case WM_SETCURSOR:
                if (LOWORD(lParam) == HTCLIENT) {
                    POINT p;
                    GetCursorPos(&p);
                    ScreenToClient(m_window, &p);
                    const bool arrow = m_menu.IsOpen() || ButtonAt((float)p.x, (float)p.y) >= 0;
                    SetCursor(arrow ? LoadCursorW(nullptr, IDC_ARROW) : Cursor((float)p.x, (float)p.y));
                    return TRUE;
                }
                break;
            case WM_LBUTTONDOWN:
            case WM_LBUTTONDBLCLK: {
                if (m_menu.IsOpen()) {
                    m_menuPressed = true;
                    return 0;
                }
                SetCapture(m_window);
                m_pressedButton = ButtonAt(x, y);
                if (m_pressedButton >= 0) {
                    return 0;
                }
                // Counts clicks itself, as Windows stops at two.
                const DWORD now = GetMessageTime();
                const bool near_ = std::fabs(x - m_clickX) < 5 * m_scale && std::fabs(y - m_clickY) < 5 * m_scale;
                m_clicks = near_ && now - m_clickTime < GetDoubleClickTime() ? m_clicks + 1 : 1;
                m_clickTime = now, m_clickX = x, m_clickY = y;
                m_pressed = true;
                MouseDown(x, y, m_clicks);
                return 0;
            }
            case WM_MOUSEMOVE: {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, m_window, 0};
                TrackMouseEvent(&track);
                if (m_menu.IsOpen()) {
                    if (m_menu.Move(x, y)) {
                        Invalidate(false);
                    }
                    return 0;
                }
                const int hot = m_pressed ? -1 : ButtonAt(x, y);
                if (hot != m_hotButton) {
                    m_hotButton = hot;
                    Invalidate(false);
                }
                MouseMove(x, y, m_pressed);
                return 0;
            }
            case WM_MOUSELEAVE:
                if (m_hotButton >= 0) {
                    m_hotButton = -1;
                    Invalidate(false);
                }
                MouseMove(-1, -1, false);
                return 0;
            case WM_LBUTTONUP: {
                if (m_menuPressed) {
                    m_menuPressed = false;
                    m_menu.Click(x, y);
                    Invalidate(false);
                    return 0;
                }
                const int button = m_pressedButton;
                const bool pressed = m_pressed;
                m_pressedButton = -1;
                m_pressed = false;
                ReleaseCapture();
                if (button >= 0 && ButtonAt(x, y) == button) {
                    PostMessageW(m_window, WM_SYSCOMMAND,
                                 button == 0   ? SC_CLOSE
                                 : button == 1 ? SC_MINIMIZE
                                 : IsZoomed(m_window) ? SC_RESTORE
                                                      : SC_MAXIMIZE,
                                 0);
                } else if (pressed) {
                    MouseUp(x, y);
                }
                return 0;
            }
            case WM_CAPTURECHANGED:
                if (m_pressed) {
                    m_pressed = false;
                    MouseUp(m_clickX, m_clickY);
                }
                return 0;
            case WM_RBUTTONUP:
                if (m_menu.IsOpen()) {
                    m_menu.Close();
                    Invalidate(false);
                } else {
                    RightClick(x, y);
                }
                return 0;
            case WM_MOUSEWHEEL:
            case WM_MOUSEHWHEEL: {
                const float steps = GET_WHEEL_DELTA_WPARAM(wParam) / 120.0f;
                if (m_menu.IsOpen()) {
                    m_menu.Wheel(steps);
                    Invalidate(false);
                } else {
                    Wheel(steps, message == WM_MOUSEHWHEEL);
                }
                return 0;
            }
            case WM_KEYDOWN:
                if (m_menu.IsOpen()) {
                    m_menu.Key(wParam);
                    Invalidate(false);
                } else {
                    Key(wParam);
                }
                return 0;
            case WM_SYSKEYDOWN:
                if (wParam == VK_F10 || wParam == VK_MENU) {
                    break;
                }
                if (wParam != VK_F4 && wParam != VK_SPACE) {
                    Key(wParam);
                }
                break;
            case WM_SYSCHAR:
                if (wParam != VK_SPACE) {
                    return 0;  // Alt with a letter would beep.
                }
                break;
            case WM_CHAR:
                if (!m_menu.IsOpen()) {
                    Char((wchar_t)wParam);
                }
                return 0;
            case WM_DROPFILES: {
                std::vector<std::wstring> files;
                const UINT n = DragQueryFileW((HDROP)wParam, 0xFFFFFFFF, nullptr, 0);
                for (UINT i = 0; i < n; i++) {
                    std::wstring path(DragQueryFileW((HDROP)wParam, i, nullptr, 0) + 1, L'\0');
                    DragQueryFileW((HDROP)wParam, i, path.data(), (UINT)path.size());
                    path.pop_back();
                    files.push_back(path);
                }
                DragFinish((HDROP)wParam);
                Dropped(files);
                return 0;
            }
            case WM_CLOSE:
                if (Closing()) {
                    DestroyWindow(m_window);
                }
                return 0;
            case WM_ENDSESSION:
                if (wParam) {
                    Closing();
                }
                return 0;
            case WM_DESTROY:
                m_surface = nullptr;
                m_gone = true;
                PostMessageW(nullptr, WM_NULL, 0, 0);
                return 0;
            case WM_TIMER:
                if (wParam == 99) {
                    KillTimer(m_window, 99);
                    Restart();
                    return 0;
                }
                break;
        }
        return Other(message, wParam, lParam);
    }

    std::wstring m_title;
    bool m_gone = false, m_onlyMoved = false;
    std::shared_ptr<Behind> m_behind;
    bool m_ready = false;  // The app has loaded what it shows.
    bool m_dirty = true, m_contentDirty = true, m_pressed = false, m_menuPressed = false;
    int m_hotButton = -1, m_pressedButton = -1, m_clicks = 0;
    DWORD m_clickTime = 0;
    float m_clickX = 0, m_clickY = 0;
};
