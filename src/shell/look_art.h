// Small pictures of what the clock and the music can look like, to choose from.
#pragma once
#include "../widgets/clock_face.h"
#include "../widgets/music_face.h"
#include "glyphs.h"

namespace look_art {

// Something like one.
inline void Wallpaper(Pen& pen, const D2D_RECT_F& r, float radius) {
    const D2D1_GRADIENT_STOP stops[] = {{0, {0.99f, 0.62f, 0.44f, 1}}, {0.5f, {0.80f, 0.33f, 0.62f, 1}}, {1, {0.27f, 0.24f, 0.66f, 1}}};
    ComPtr<ID2D1GradientStopCollection> list;
    ComPtr<ID2D1LinearGradientBrush> brush;
    pen.Fill(r, radius, {0.62f, 0.32f, 0.62f});
    if (SUCCEEDED(pen.t->CreateGradientStopCollection(stops, 3, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &list))) {
        const D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES line{{r.left, r.top}, {r.left + 0.33f * (r.right - r.left), r.bottom}};
        if (SUCCEEDED(pen.t->CreateLinearGradientBrush(&line, nullptr, list.Get(), &brush))) {
            const D2D1_ROUNDED_RECT shape{r, radius, radius};
            pen.t->FillRoundedRectangle(&shape, brush.Get());
        }
    }
}

// About 90 wide and 56 high, around its middle.
inline void Clock(Pen& pen, int look, float x, float y) {
    auto digits = [&](PCWSTR text, float cy, float size, Color color) {
        pen.Text(text, {x - 60, cy - size, x + 60, cy + size}, size, color, true, Ui::Center);
    };
    if (look == clock_face::kGlass) {
        digits(L"10:09", y + 1.2f, 30, {0, 0, 0, 0.18f});
        digits(L"10:09", y, 30, {1, 1, 1, 0.55f});
    } else if (look == clock_face::kStacked) {
        digits(L"10", y - 13, 28, {1, 1, 1, 0.55f});
        digits(L"09", y + 13, 28, {1, 1, 1, 0.55f});
    } else if (look == clock_face::kDial) {
        pen.Dot(x, y, 26, {0.10f, 0.08f, 0.16f, 0.45f});
        pen.Arc(x, y, 26, 0, 2 * glyphs::kPi, {1, 1, 1, 0.65f}, 1.2f);
        for (int i = 0; i < 12; i++) {
            const float a = i * glyphs::kPi / 6;
            pen.Line(x + std::sin(a) * 21, y - std::cos(a) * 21, x + std::sin(a) * 19, y - std::cos(a) * 19, {1, 1, 1, 0.8f}, 1.3f);
        }
        pen.Line(x, y, x - 9.5f, y - 5.6f, {1, 1, 1}, 2.6f);
        pen.Line(x, y, x + 13.5f, y - 8, {1, 1, 1}, 2.6f);
        pen.Line(x, y, x - 9, y + 13, {clock_face::kSecond.r, clock_face::kSecond.g, clock_face::kSecond.b}, 1.2f);
    } else {
        pen.Fill({x - 41, y - 23, x + 41, y + 23}, 11, {0.10f, 0.08f, 0.16f, 0.45f});
        pen.Stroke({x - 41, y - 23, x + 41, y + 23}, 11, {1, 1, 1, 0.45f}, 1);
        digits(L"10:09", y, 23, {1, 1, 1});
    }
}
inline void Player(Pen& pen, int look, float x, float y) {
    const Color back{0.10f, 0.08f, 0.16f, 0.45f}, edge{1, 1, 1, 0.45f}, art{0.99f, 0.76f, 0.36f}, mood{0.52f, 0.31f, 0.13f}, white{1, 1, 1}, faint{1, 1, 1, 0.45f};
    if (look == 0) {
        pen.Fill({x - 46, y - 19, x + 46, y + 19}, 9, back);
        pen.Stroke({x - 46, y - 19, x + 46, y + 19}, 9, edge, 1);
        pen.Fill({x - 42, y - 15, x - 12, y + 15}, 6, art);
        pen.Line(x - 4, y - 9, x + 26, y - 9, white, 2.6f);
        pen.Line(x - 4, y - 1, x + 38, y - 1, faint, 1.8f);
        pen.Line(x - 4, y - 1, x + 12, y - 1, white, 1.8f);
        for (int i = -1; i <= 1; i++) {
            glyphs::Media(pen, i, x + 17 + i * 13.0f, y + 9, 9, white);
        }
    } else if (look == 1) {
        pen.Fill({x - 28, y - 28, x + 28, y + 28}, 9, art);
        pen.Fill({x - 25, y + 4, x + 25, y + 25}, 7, {0.10f, 0.08f, 0.16f, 0.55f});
        pen.Stroke({x - 25, y + 4, x + 25, y + 25}, 7, edge, 1);
        for (int i = -1; i <= 1; i++) {
            glyphs::Media(pen, i, x + i * 13.0f, y + 14.5f, 9, white);
        }
    } else if (look == 2) {
        pen.Dot(x, y, 28, back);
        pen.Dot(x, y, 20, art);
        pen.Arc(x, y, 24, 0, 2 * glyphs::kPi, faint, 1.6f);
        pen.Arc(x, y, 24, -glyphs::kPi / 2, 1.1f, white, 1.9f);
        glyphs::Media(pen, 0, x + 0.5f, y, 13, white);
    } else if (look == 4) {
        pen.Fill({x - 25, y - 25, x + 25, y + 25}, 9, mood);
        pen.Fill({x - 20, y - 20, x + 3, y + 3}, 5, art);
        pen.Dot(x + 14, y - 14, 5.5f, {1, 1, 1, 0.35f});
        pen.Line(x - 18, y + 11, x + 12, y + 11, white, 2.6f);
        pen.Line(x - 18, y + 17.5f, x + 3, y + 17.5f, faint, 1.8f);
    } else if (look == 5) {
        pen.Fill({x - 48, y - 23, x + 48, y + 23}, 9, mood);
        pen.Fill({x - 43, y - 18, x - 7, y + 18}, 6, art);
        pen.Line(x + 1, y - 13, x + 30, y - 13, white, 2.6f);
        pen.Line(x + 1, y - 2, x + 41, y - 2, faint, 1.8f);
        pen.Line(x + 1, y - 2, x + 16, y - 2, white, 1.8f);
        for (int i = -1; i <= 1; i++) {
            glyphs::Media(pen, i, x + 21 + i * 13.0f, y + 11, 9, white);
        }
    } else if (look == 6) {
        pen.Fill({x - 31, y - 31, x + 31, y + 31}, 9, mood);
        pen.Fill({x - 15, y - 26, x + 15, y + 4}, 5, art);
        pen.Line(x - 11, y + 10, x + 11, y + 10, white, 2.4f);
        pen.Line(x - 24, y + 16, x + 24, y + 16, faint, 1.6f);
        for (int i = -1; i <= 1; i++) {
            glyphs::Media(pen, i, x + i * 11.0f, y + 23, 7.5f, white);
        }
    } else {
        pen.Fill({x - 46, y - 12, x + 46, y + 12}, 12, back);
        pen.Stroke({x - 46, y - 12, x + 46, y + 12}, 12, edge, 1);
        pen.Dot(x - 34, y, 9, art);
        pen.Line(x - 19, y, x + 2, y, white, 2.6f);
        for (int i = -1; i <= 1; i++) {
            glyphs::Media(pen, i, x + 25 + i * 12.0f, y, 9, white);
        }
    }
}

inline constexpr PCWSTR kClocks[clock_face::kLooks] = {L"Szkło", L"Pionowo", L"Tarcza", L"Karta"}, kPlayers[music_face::kLooks] = {L"Karta", L"Okładka", L"Krążek", L"Pasek", L"Mały", L"Średni", L"Duży"};
inline constexpr PCWSTR kTints[clock_face::kTintCount] = {L"Bez koloru", L"Biały", L"Grafitowy", L"Niebieski", L"Fioletowy", L"Różowy", L"Pomarańczowy", L"Zielony"};

}  // namespace look_art
