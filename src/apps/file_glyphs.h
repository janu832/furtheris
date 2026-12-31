// Our own folder, and small icons for places and views.
#pragma once
#include "../glass/canvas.h"

namespace glyphs {

enum class Place { Desktop, Documents, Downloads, Pictures, Music, Videos, Computer, Drive, Bin, Folder, Cloud, AirDrop };

inline void Folder(Pen& p, const D2D_RECT_F& r, float opacity = 1) {
    const float w = r.right - r.left, u = w / 64;
    const float l = r.left + 3 * u, t = r.top + 9 * u, R = r.right - 3 * u, b = r.bottom - 8 * u;
    const Color back{0.74f, 0.20f, 0.33f, opacity}, front{0.95f, 0.47f, 0.55f, opacity}, shine{1, 1, 1, 0.35f * opacity};
    p.Fill({l, t, l + 27 * u, t + 18 * u}, 5 * u, back);
    p.Fill({l, t + 6 * u, R, b - 4 * u}, 6 * u, back);
    p.Fill({l, t + 13 * u, R, b}, 6.5f * u, front);
    if (w > 28) {
        p.Fill({l + 2 * u, t + 14 * u, R - 2 * u, t + 15.4f * u}, 0.7f * u, shine);
    }
}

// A sheet with the type of the file, until its own icon is there.
inline void Document(Pen& p, const D2D_RECT_F& r, std::wstring type, float opacity = 1) {
    static const Color colors[] = {{0.36f, 0.56f, 0.93f}, {0.20f, 0.68f, 0.58f}, {0.93f, 0.52f, 0.32f}, {0.60f, 0.46f, 0.90f}, {0.88f, 0.38f, 0.52f}, {0.42f, 0.50f, 0.62f}};
    size_t mix = 0;
    for (wchar_t c : type) {
        mix = mix * 31 + c;
    }
    Color mark = type.empty() ? colors[5] : colors[mix % 5];
    mark.a = opacity;
    const float u = (r.right - r.left) / 64, l = r.left + 11 * u, t = r.top + 3 * u, R = r.right - 11 * u, b = r.bottom - 3 * u, fold = 13 * u;
    const std::vector<D2D1_POINT_2F> sheet{{l, t}, {R - fold, t}, {R, t + fold}, {R, b}, {l, b}};
    p.Path(sheet, true, {0, 0, 0, 0.16f * opacity}, 5 * u);
    p.Path(sheet, true, {0.99f, 0.99f, 1.0f, opacity}, 0);
    p.Path(sheet, true, {0.99f, 0.99f, 1.0f, opacity}, 2.4f * u);
    p.Path({{R - fold, t}, {R - fold, t + fold}, {R, t + fold}}, true, {0.84f, 0.87f, 0.92f, opacity}, 0);
    CharUpperBuffW(type.data(), (DWORD)type.size());
    if (r.right - r.left > 30 && !type.empty() && type.size() <= 5) {
        p.Fill({l + 4 * u, b - 21 * u, R - 4 * u, b - 6 * u}, 3.5f * u, mark);
        p.Text(type, {l + 2 * u, b - 21 * u, R - 2 * u, b - 6 * u}, 10 * u, {1, 1, 1, opacity}, true, Ui::Center);
    } else {
        p.Fill({l + 7 * u, b - 18 * u, R - 7 * u, b - 10 * u}, 3 * u, mark);
    }
}

inline void Drive(Pen& p, const D2D_RECT_F& r, float used) {
    const float u = (r.right - r.left) / 64;
    const float l = r.left + 5 * u, R = r.right - 5 * u, t = r.top + 16 * u, b = r.bottom - 14 * u;
    p.Fill({l, t, R, b}, 7 * u, {0.52f, 0.57f, 0.66f});
    p.Fill({l, t, R, b - 13 * u}, 7 * u, {0.80f, 0.84f, 0.90f});
    p.Fill({l + 6 * u, b - 8.4f * u, R - 16 * u, b - 4.8f * u}, 1.8f * u, {0, 0, 0, 0.25f});
    if (used > 0) {
        const Color c = used > 0.92f ? theme::kFull : theme::Ring();
        p.Fill({l + 6 * u, b - 8.4f * u, l + 6 * u + std::max(3.6f * u, (R - l - 22 * u) * std::min(1.0f, used)), b - 4.8f * u}, 1.8f * u, c);
    }
    p.Dot(R - 7 * u, b - 6.6f * u, 2 * u, {0.45f, 0.90f, 0.62f});
}

inline void PlaceIcon(Pen& p, Place place, float x, float y, float s, Color c) {
    const float u = s / 16, w = 1.35f * u;
    switch (place) {
        case Place::Desktop:
        case Place::Computer:
            p.Stroke({x - 6.6f * u, y - 5.6f * u, x + 6.6f * u, y + 3.2f * u}, 1.8f * u, c, w);
            p.Line(x - 2.8f * u, y + 6 * u, x + 2.8f * u, y + 6 * u, c, w);
            if (place == Place::Desktop) {
                p.Line(x - 3.6f * u, y + 0.8f * u, x + 3.6f * u, y + 0.8f * u, c, w);
            } else {
                p.Line(x, y + 3.4f * u, x, y + 5.8f * u, c, w);
            }
            break;
        case Place::Documents:
            p.Path({{x - 4.6f * u, y - 6.4f * u}, {x + 1.4f * u, y - 6.4f * u}, {x + 4.6f * u, y - 3.2f * u}, {x + 4.6f * u, y + 6.4f * u}, {x - 4.6f * u, y + 6.4f * u}},
                   true, c, w);
            p.Line(x - 2 * u, y - 0.4f * u, x + 2 * u, y - 0.4f * u, c, w);
            p.Line(x - 2 * u, y + 2.8f * u, x + 1.2f * u, y + 2.8f * u, c, w);
            break;
        case Place::Downloads:
            p.Line(x, y - 6 * u, x, y + 2.2f * u, c, w);
            p.Path({{x - 3.4f * u, y - 1 * u}, {x, y + 2.4f * u}, {x + 3.4f * u, y - 1 * u}}, false, c, w);
            p.Path({{x - 6 * u, y + 2.6f * u}, {x - 6 * u, y + 5.8f * u}, {x + 6 * u, y + 5.8f * u}, {x + 6 * u, y + 2.6f * u}}, false, c, w);
            break;
        case Place::Pictures:
            p.Stroke({x - 6.4f * u, y - 5.4f * u, x + 6.4f * u, y + 5.4f * u}, 2 * u, c, w);
            p.Dot(x - 2.8f * u, y - 1.8f * u, 1.2f * u, c);
            p.Path({{x - 5.6f * u, y + 4 * u}, {x - 1.6f * u, y + 0.8f * u}, {x + 0.6f * u, y + 2.6f * u}, {x + 3 * u, y - 0.4f * u}, {x + 6 * u, y + 2.8f * u}}, false, c, w);
            break;
        case Place::Music:
            p.Dot(x - 3.2f * u, y + 4.6f * u, 2 * u, c);
            p.Dot(x + 4 * u, y + 3.2f * u, 2 * u, c);
            p.Path({{x - 1.4f * u, y + 4.4f * u}, {x - 1.4f * u, y - 4.6f * u}, {x + 5.8f * u, y - 6 * u}, {x + 5.8f * u, y + 3 * u}}, false, c, w);
            break;
        case Place::Videos:
            p.Stroke({x - 6.4f * u, y - 5 * u, x + 6.4f * u, y + 5 * u}, 2 * u, c, w);
            p.Path({{x - 1.8f * u, y - 2.6f * u}, {x + 2.8f * u, y}, {x - 1.8f * u, y + 2.6f * u}}, true, c, 0);
            break;
        case Place::AirDrop:
            for (int i = 0; i < 2; i++) {
                p.Arc(x, y + 0.6f * u, (3.4f + 3.2f * i) * u, 2.5f, 6.92f, c, w);
            }
            p.Path({{x, y + 1.6f * u}, {x - 2.8f * u, y + 6 * u}, {x + 2.8f * u, y + 6 * u}}, true, c, 0);
            break;
        case Place::Drive:
            p.Stroke({x - 6.4f * u, y - 3.6f * u, x + 6.4f * u, y + 3.6f * u}, 2 * u, c, w);
            p.Dot(x + 3.6f * u, y, 0.95f * u, c);
            p.Line(x - 3.8f * u, y, x + 0.4f * u, y, c, w);
            break;
        case Place::Bin:
            p.Line(x - 5.6f * u, y - 4 * u, x + 5.6f * u, y - 4 * u, c, w);
            p.Path({{x - 2 * u, y - 4.2f * u}, {x - 1.6f * u, y - 6.2f * u}, {x + 1.6f * u, y - 6.2f * u}, {x + 2 * u, y - 4.2f * u}}, false, c, w);
            p.Path({{x - 4.4f * u, y - 3.8f * u}, {x - 3.7f * u, y + 6.2f * u}, {x + 3.7f * u, y + 6.2f * u}, {x + 4.4f * u, y - 3.8f * u}}, false, c, w);
            break;
        case Place::Folder:
            p.Path({{x - 6.2f * u, y + 5 * u}, {x - 6.2f * u, y - 5 * u}, {x - 1.6f * u, y - 5 * u}, {x, y - 3 * u}, {x + 6.2f * u, y - 3 * u}, {x + 6.2f * u, y + 5 * u}},
                   true, c, w);
            break;
        case Place::Cloud:
            p.Arc(x - 3.2f * u, y + 1.6f * u, 2.8f * u, 1.57f, 4.5f, c, w);
            p.Arc(x + 0.4f * u, y - 0.8f * u, 4 * u, 3.5f, 6.0f, c, w);
            p.Arc(x + 4.2f * u, y + 1.8f * u, 2.6f * u, -1.4f, 1.57f, c, w);
            p.Line(x - 3.2f * u, y + 4.4f * u, x + 4.2f * u, y + 4.4f * u, c, w);
            break;
    }
}

inline void ViewIcon(Pen& p, int view, float x, float y, float s, Color c) {
    const float u = s / 16, w = 1.35f * u;
    if (view == 0) {
        for (float dx : {-3.3f, 3.3f}) {
            for (float dy : {-3.3f, 3.3f}) {
                p.Stroke({x + (dx - 2.1f) * u, y + (dy - 2.1f) * u, x + (dx + 2.1f) * u, y + (dy + 2.1f) * u}, 1.1f * u, c, w);
            }
        }
    } else if (view == 1) {
        for (float dy : {-4.2f, 0.0f, 4.2f}) {
            p.Dot(x - 5 * u, y + dy * u, 0.9f * u, c);
            p.Line(x - 1.8f * u, y + dy * u, x + 5.6f * u, y + dy * u, c, w);
        }
    } else {
        p.Stroke({x - 6 * u, y - 5 * u, x + 6 * u, y + 5 * u}, 1.8f * u, c, w);
        p.Line(x - 2 * u, y - 5 * u, x - 2 * u, y + 5 * u, c, w);
        p.Line(x + 2 * u, y - 5 * u, x + 2 * u, y + 5 * u, c, w);
    }
}

}  // namespace glyphs
