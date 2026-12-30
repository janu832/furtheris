// Text and simple shapes, drawn with Direct2D.
#pragma once
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>

#include <map>
#include <tuple>

#include "../core/base.h"

struct Color {
    float r, g, b, a = 1;
};

// The rose that runs through all of it: what's chosen or on, what's under the mouse, what has the focus.
namespace theme {
inline constexpr Color kAccent{0.875f, 0.250f, 0.390f}, kAccentOnWhite{0.800f, 0.150f, 0.310f}, kRing{0.970f, 0.520f, 0.600f}, kSoft{1.000f, 0.640f, 0.690f};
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
    explicit Pen(ID2D1RenderTarget* target) : t(target) {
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

    ID2D1RenderTarget* t;

   private:
    ComPtr<ID2D1SolidColorBrush> m_brush;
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
        if (!m_target || w != width || h != height || device != m_device) {
            D3D11_TEXTURE2D_DESC td{};
            td.Width = (UINT)w, td.Height = (UINT)h;
            td.MipLevels = td.ArraySize = 1;
            td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            td.SampleDesc.Count = 1;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
            D2D1_RENDER_TARGET_PROPERTIES props{};
            props.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
            props.dpiX = props.dpiY = 96;
            ComPtr<IDXGISurface> surface;
            texture = nullptr;
            m_target = nullptr;
            view = nullptr;
            HRESULT hr = device->CreateTexture2D(&td, nullptr, &texture);
            if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(texture.Get(), nullptr, &view);
            if (SUCCEEDED(hr)) hr = texture.As(&surface);
            if (SUCCEEDED(hr)) hr = Ui::D2d()->CreateDxgiSurfaceRenderTarget(surface.Get(), &props, &m_target);
            if (FAILED(hr)) {
                m_target = nullptr;
                view = nullptr;
                return false;
            }
            width = w, height = h;
            m_device = device;
        }
        m_target->BeginDraw();
        D2D1_COLOR_F clear{0, 0, 0, 0};
        m_target->Clear(&clear);
        {
            Pen pen(m_target.Get());
            draw(pen);
        }
        if (FAILED(m_target->EndDraw())) {
            Reset();
            return false;
        }
        return true;
    }
    void Reset() {
        m_target = nullptr;
        view = nullptr;
        texture = nullptr;
    }

   private:
    ID3D11Device* m_device = nullptr;
    ComPtr<ID2D1RenderTarget> m_target;
};
