// Text and simple shapes, drawn with Direct2D.
#pragma once
#include <d2d1_1.h>
#include <d2d1helper.h>
#include <dwrite.h>

#include <map>
#include <tuple>

#include "../core/base.h"

struct Color {
    float r, g, b, a = 1;
};

// The color that runs through all of it: what's chosen or on, what's under the mouse, what has the focus.
namespace theme {
struct Look {
    PCWSTR name;
    Color accent, onWhite, ring, soft, vivid;  // White text is on the first; the second is text on white, the last three are on dark.
};
inline constexpr Look kLooks[] = {
    {L"Różowy", {0.875f, 0.250f, 0.390f}, {0.800f, 0.150f, 0.310f}, {0.970f, 0.520f, 0.600f}, {1.000f, 0.640f, 0.690f}, {0.98f, 0.36f, 0.52f}},
    {L"Pomarańczowy", {0.800f, 0.370f, 0.080f}, {0.700f, 0.310f, 0.040f}, {0.980f, 0.640f, 0.340f}, {1.000f, 0.740f, 0.520f}, {1.00f, 0.60f, 0.22f}},
    {L"Zielony", {0.120f, 0.550f, 0.320f}, {0.060f, 0.460f, 0.250f}, {0.420f, 0.800f, 0.550f}, {0.560f, 0.880f, 0.660f}, {0.30f, 0.80f, 0.48f}},
    {L"Morski", {0.050f, 0.530f, 0.600f}, {0.020f, 0.430f, 0.500f}, {0.360f, 0.770f, 0.840f}, {0.520f, 0.860f, 0.920f}, {0.24f, 0.76f, 0.84f}},
    {L"Niebieski", {0.170f, 0.460f, 0.920f}, {0.100f, 0.380f, 0.820f}, {0.500f, 0.710f, 1.000f}, {0.640f, 0.790f, 1.000f}, {0.36f, 0.62f, 1.00f}},
    {L"Fioletowy", {0.520f, 0.370f, 0.900f}, {0.430f, 0.270f, 0.800f}, {0.730f, 0.630f, 1.000f}, {0.800f, 0.730f, 1.000f}, {0.66f, 0.52f, 1.00f}},
    {L"Grafitowy", {0.420f, 0.450f, 0.510f}, {0.320f, 0.350f, 0.410f}, {0.680f, 0.710f, 0.770f}, {0.780f, 0.810f, 0.860f}, {0.72f, 0.75f, 0.81f}}};
inline constexpr int kLookCount = ARRAYSIZE(kLooks);
inline const Look& Now() { return kLooks[std::clamp((int)g_accent, 0, kLookCount - 1)]; }
inline Color Accent() { return Now().accent; }
inline Color OnWhite() { return Now().onWhite; }
inline Color Ring() { return Now().ring; }
inline Color Soft() { return Now().soft; }
inline constexpr Color kFull{1.000f, 0.560f, 0.140f};  // Nearly nothing left. Red would look like the rose.
inline constexpr Color With(Color c, float a) { return {c.r, c.g, c.b, a}; }
}  // namespace theme

// Direct2D things shared by everything on a thread.
struct Ui {
    static ID2D1Factory* D2d() {
        static thread_local ComPtr<ID2D1Factory> factory;
        if (!factory) {
            D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, IID_PPV_ARGS(&factory));
        }
        return factory.Get();
    }
    static IDWriteFactory* DWrite() {
        static thread_local ComPtr<IDWriteFactory> factory;
        if (!factory) {
            DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                (IUnknown**)factory.GetAddressOf());
        }
        return factory.Get();
    }
    static ID2D1StrokeStyle* Round() {
        static thread_local ComPtr<ID2D1StrokeStyle> style;
        if (!style && D2d()) {
            D2D1_STROKE_STYLE_PROPERTIES props{};
            props.startCap = props.endCap = props.dashCap = D2D1_CAP_STYLE_ROUND;
            props.lineJoin = D2D1_LINE_JOIN_ROUND;
            props.miterLimit = 1;
            D2d()->CreateStrokeStyle(&props, nullptr, 0, &style);
        }
        return style.Get();
    }

    enum Align { Left, Center, Right };

    static IDWriteTextFormat* Font(float size, bool bold = false, Align align = Left, bool wrap = false,
                                   PCWSTR family = L"Segoe UI Variable Text") {
        static thread_local std::map<std::tuple<int, bool, int, bool, std::wstring>, ComPtr<IDWriteTextFormat>> fonts;
        auto& font = fonts[{(int)std::lround(size * 16), bold, align, wrap, family}];
        if (!font && DWrite() &&
            SUCCEEDED(DWrite()->CreateTextFormat(family, nullptr,
                                                 bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                                 DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us",
                                                 &font))) {
            font->SetTextAlignment(align == Left     ? DWRITE_TEXT_ALIGNMENT_LEADING
                                   : align == Center ? DWRITE_TEXT_ALIGNMENT_CENTER
                                                     : DWRITE_TEXT_ALIGNMENT_TRAILING);
            font->SetParagraphAlignment(wrap ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            if (!wrap) {
                font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
                ComPtr<IDWriteInlineObject> dots;
                DWrite()->CreateEllipsisTrimmingSign(font.Get(), &dots);
                font->SetTrimming(&trimming, dots.Get());
            }
        }
        return font.Get();
    }

    static float Width(const std::wstring& text, float size, bool bold = false) {
        ComPtr<IDWriteTextLayout> layout;
        DWRITE_TEXT_METRICS metrics{};
        IDWriteTextFormat* font = Font(size, bold);
        if (!font || FAILED(DWrite()->CreateTextLayout(text.c_str(), (UINT32)text.size(), font, 10000, 1000, &layout)) ||
            FAILED(layout->GetMetrics(&metrics))) {
            return text.size() * size * 0.55f;
        }
        return metrics.widthIncludingTrailingWhitespace;
    }
};

// Wraps a render target with shorter ways to draw.
class Pen {
   public:
    // Bitmaps can be used again with the same `serial`, unless it's 0.
    explicit Pen(ID2D1RenderTarget* target, unsigned serial = 0) : serial(serial), t(target) {
        D2D1_COLOR_F black{0, 0, 0, 1};
        t->CreateSolidColorBrush(&black, nullptr, &m_brush);
        t->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    }
    ID2D1Brush* Ink(Color c) {
        D2D1_COLOR_F color{c.r, c.g, c.b, c.a};
        m_brush->SetColor(&color);
        return m_brush.Get();
    }
    void Fill(const D2D_RECT_F& r, float radius, Color c) {
        D2D1_ROUNDED_RECT shape{r, radius, radius};
        t->FillRoundedRectangle(&shape, Ink(c));
    }
    void Stroke(const D2D_RECT_F& r, float radius, Color c, float width) {
        D2D1_ROUNDED_RECT shape{r, radius, radius};
        t->DrawRoundedRectangle(&shape, Ink(c), width);
    }
    void Line(float x0, float y0, float x1, float y1, Color c, float width) {
        t->DrawLine({x0, y0}, {x1, y1}, Ink(c), width, Ui::Round());
    }
    void Dot(float x, float y, float r, Color c) {
        D2D1_ELLIPSE e{{x, y}, r, r};
        t->FillEllipse(&e, Ink(c));
    }
    void Arc(float x, float y, float r, float from, float to, Color c, float width) {
        const int steps = std::max(3, (int)std::ceil(std::fabs(to - from) / 0.18f));
        std::vector<D2D1_POINT_2F> points;
        for (int i = 0; i <= steps; i++) {
            float a = from + (to - from) * i / steps;
            points.push_back({x + r * std::cos(a), y + r * std::sin(a)});
        }
        Path(points, false, c, width);
    }
    // Filled if `width` is 0.
    void Path(const std::vector<D2D1_POINT_2F>& points, bool closed, Color c, float width) {
        ComPtr<ID2D1PathGeometry> geometry;
        ComPtr<ID2D1GeometrySink> sink;
        if (points.size() < 2 || FAILED(Ui::D2d()->CreatePathGeometry(&geometry)) || FAILED(geometry->Open(&sink))) {
            return;
        }
        sink->BeginFigure(points[0], width > 0 ? D2D1_FIGURE_BEGIN_HOLLOW : D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLines(points.data() + 1, (UINT32)points.size() - 1);
        sink->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
        if (FAILED(sink->Close())) {
            return;
        }
        if (width > 0) {
            t->DrawGeometry(geometry.Get(), Ink(c), width, Ui::Round());
        } else {
            t->FillGeometry(geometry.Get(), Ink(c));
        }
    }
    void Text(const std::wstring& text, const D2D_RECT_F& r, float size, Color c, bool bold = false,
              Ui::Align align = Ui::Left, bool wrap = false) {
        if (IDWriteTextFormat* font = Ui::Font(size, bold, align, wrap); font && r.right > r.left) {
            t->DrawText(text.c_str(), (UINT32)text.size(), font, &r, Ink(c), D2D1_DRAW_TEXT_OPTIONS_CLIP,
                        DWRITE_MEASURING_MODE_NATURAL);
        }
    }

    unsigned serial;
    ID2D1RenderTarget* t;

   private:
    ComPtr<ID2D1SolidColorBrush> m_brush;
};

// Draws for all pictures on a graphics card. One for each of them would have its own
// letters, brushes and buffers on the card.
class Plotter {
   public:
    // For `device`, unless it draws something else right now.
    static ComPtr<ID2D1DeviceContext> For(ID3D11Device* device) {
        Plotter& one = Mine();
        if (one.m_busy) {
            return Make(device);
        }
        if (one.m_device != device || !one.m_context) {
            one.m_kept.clear();
            one.m_context = Make(device);
            one.m_device = device;
            one.m_serial++;
        }
        return one.m_context;
    }
    static unsigned Serial(ID2D1DeviceContext* context) { return Mine().m_context.Get() == context ? Mine().m_serial : 0; }
    // Before the graphics card is left alone, as this would keep it.
    static void Drop(ID3D11Device* device) {
        Plotter& one = Mine();
        if (one.m_device == device) {
            one.m_kept.clear();
            one.m_context = nullptr;
            one.m_device = nullptr;
        }
    }
    // Small bitmaps of the shared one, by what they're made of. Gone along with it.
    using Bitmaps = std::map<std::vector<float>, ComPtr<ID2D1Bitmap>>;
    static Bitmaps* Kept() { return &Mine().m_kept; }
    struct Use {
        Use() : before(std::exchange(Mine().m_busy, true)) {}
        ~Use() { Mine().m_busy = before; }
        const bool before;
    };

   private:
    static Plotter& Mine() {
        static thread_local Plotter one;
        return one;
    }
    static ComPtr<ID2D1DeviceContext> Make(ID3D11Device* device) {
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<ID2D1Factory1> factory;
        ComPtr<ID2D1Device> card;
        ComPtr<ID2D1DeviceContext> context;
        if (!Ui::D2d() || FAILED(Ui::D2d()->QueryInterface(IID_PPV_ARGS(&factory))) || FAILED(device->QueryInterface(IID_PPV_ARGS(&dxgi))) ||
            FAILED(factory->CreateDevice(dxgi.Get(), &card)) || FAILED(card->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context))) {
            return nullptr;
        }
        context->SetDpi(96, 96);
        return context;
    }
    ID3D11Device* m_device = nullptr;
    ComPtr<ID2D1DeviceContext> m_context;
    bool m_busy = false;
    unsigned m_serial = 0;
    Bitmaps m_kept;
};

// A transparent picture that shaders can put on glass.
class Canvas {
   public:
    ComPtr<ID3D11ShaderResourceView> view;
    ComPtr<ID3D11Texture2D> texture;
    float width = 0, height = 0;

    template <class F>
    bool Paint(ID3D11Device* device, float w, float h, F&& draw) {
        w = std::max(1.0f, std::ceil(w)), h = std::max(1.0f, std::ceil(h));
        const ComPtr<ID2D1DeviceContext> context = Plotter::For(device);
        if (!context) {
            return false;
        }
        const Plotter::Use use;
        if (!texture || w != width || h != height || device != m_device) {
            D3D11_TEXTURE2D_DESC td{};
            td.Width = (UINT)w, td.Height = (UINT)h;
            td.MipLevels = td.ArraySize = 1;
            td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            td.SampleDesc.Count = 1;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
            Reset();
            HRESULT hr = device->CreateTexture2D(&td, nullptr, &texture);
            if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(texture.Get(), nullptr, &view);
            if (FAILED(hr)) {
                Reset();
                return false;
            }
            width = w, height = h;
            m_device = device;
        }
        ComPtr<IDXGISurface> surface;
        ComPtr<ID2D1Bitmap1> target;
        D2D1_BITMAP_PROPERTIES1 props{};
        props.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
        props.dpiX = props.dpiY = 96;
        props.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET;
        if (FAILED(texture.As(&surface)) || FAILED(context->CreateBitmapFromDxgiSurface(surface.Get(), &props, &target))) {
            Plotter::Drop(device);
            Reset();
            return false;
        }
        context->SetTarget(target.Get());
        context->SetDpi(96, 96);  // It's shared, and the last one may have drawn in another scale.
        context->BeginDraw();
        const D2D1_MATRIX_3X2_F straight{{{1, 0, 0, 1, 0, 0}}};
        context->SetTransform(&straight);
        const D2D1_COLOR_F clear{0, 0, 0, 0};
        context->Clear(&clear);
        {
            Pen pen(context.Get(), Plotter::Serial(context.Get()));
            draw(pen);
        }
        const HRESULT hr = context->EndDraw();
        context->SetTarget(nullptr);
        if (FAILED(hr)) {
            Plotter::Drop(device);  // The next one gets a new one.
            Reset();
            return false;
        }
        return true;
    }
    void Reset() {
        view = nullptr;
        texture = nullptr;
    }

   private:
    ID3D11Device* m_device = nullptr;
};
