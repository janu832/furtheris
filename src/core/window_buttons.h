// How the buttons of a window look, the same everywhere: in the windows of our
// own apps, above the title bars of other apps, and inside of them.
#pragma once
#include <d2d1.h>
#include <wrl/client.h>

#include <algorithm>

namespace buttons {

using Microsoft::WRL::ComPtr;

inline constexpr float kSize = 14, kStep = 24;  // At 100%.
inline constexpr float kSignColor[3] = {0, 0, 0}, kSignAlpha = 0.58f;

struct Rgb {
    float r, g, b;
};
// Close, minimize and maximize, from the top to the bottom. A bit lighter below.
inline constexpr Rgb kTop[3] = {{1.0f, 0.43f, 0.39f}, {0.985f, 0.735f, 0.16f}, {0.38f, 0.81f, 0.19f}};
inline constexpr Rgb kBottom[3] = {{0.95f, 0.53f, 0.50f}, {0.995f, 0.82f, 0.25f}, {0.59f, 0.85f, 0.46f}};
inline constexpr float kSignSize = 3.0f, kSignWidth = 1.35f;

inline Rgb At(int i, float y) {  // `y` from 0 at the top to 1.
    y = std::clamp(y, 0.0f, 1.0f);
    const Rgb &a = kTop[i], &b = kBottom[i];
    return {a.r + (b.r - a.r) * y, a.g + (b.g - a.g) * y, a.b + (b.b - a.b) * y};
}

// Its sign is only there while the mouse is over the group. One of a window
// that isn't in use is grey.
inline void Paint(ID2D1RenderTarget* t, int i, float x, float y, float s, bool lit, bool sign, bool pressed, bool dark) {
    const float r = kSize / 2 * s;
    const D2D1_ELLIPSE circle{{x, y}, r, r};
    ComPtr<ID2D1SolidColorBrush> plain;
    const float ink = dark ? 1.0f : 0.0f;
    D2D1_COLOR_F color{ink, ink, ink, dark ? 0.22f : 0.17f};
    if (FAILED(t->CreateSolidColorBrush(&color, nullptr, &plain))) {
        return;
    }
    if (!lit) {
        t->FillEllipse(&circle, plain.Get());
        return;
    }
    const float k = pressed ? 0.78f : 1.0f;
    const Rgb &a = kTop[i], &b = kBottom[i];
    const D2D1_GRADIENT_STOP stops[] = {{0, {a.r * k, a.g * k, a.b * k, 1}}, {1, {b.r * k, b.g * k, b.b * k, 1}}};
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1LinearGradientBrush> fill;
    const D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES line{{0, y - r}, {0, y + r}};
    if (FAILED(t->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &collection)) ||
        FAILED(t->CreateLinearGradientBrush(&line, nullptr, collection.Get(), &fill))) {
        return;
    }
    t->FillEllipse(&circle, fill.Get());
    if (!sign) {
        return;
    }
    color = {kSignColor[0], kSignColor[1], kSignColor[2], kSignAlpha};
    plain->SetColor(&color);
    const float d = kSignSize * s, w = kSignWidth * s;
    if (i == 0) {
        t->DrawLine({x - d * 0.8f, y - d * 0.8f}, {x + d * 0.8f, y + d * 0.8f}, plain.Get(), w);
        t->DrawLine({x - d * 0.8f, y + d * 0.8f}, {x + d * 0.8f, y - d * 0.8f}, plain.Get(), w);
    } else if (i == 1) {
        t->DrawLine({x - d * 1.15f, y}, {x + d * 1.15f, y}, plain.Get(), w);
    } else {
        // Two corners that point away from each other.
        ComPtr<ID2D1Factory> factory;
        t->GetFactory(&factory);
        for (float side : {-1.0f, 1.0f}) {
            ComPtr<ID2D1PathGeometry> path;
            ComPtr<ID2D1GeometrySink> sink;
            if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) {
                return;
            }
            const float e = d * 0.92f, in = e - d * 1.45f;
            sink->BeginFigure({x + side * e, y + side * e}, D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine({x + side * in, y + side * e});
            sink->AddLine({x + side * e, y + side * in});
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            if (SUCCEEDED(sink->Close())) {
                t->FillGeometry(path.Get(), plain.Get());
            }
        }
    }
}

}  // namespace buttons
