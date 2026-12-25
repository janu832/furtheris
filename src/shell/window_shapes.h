// Where windows go in the overview, and how one is pulled into the dock.
// Pure math, tested in tests/shapes_test.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

struct Box {
    float left = 0, top = 0, right = 0, bottom = 0;
    float W() const { return right - left; }
    float H() const { return bottom - top; }
    float X() const { return (left + right) / 2; }
    float Y() const { return (top + bottom) / 2; }
};

// Puts windows next to each other, all made smaller by the same amount, close to
// where they were. `below` is the room for a name under each.
inline std::vector<Box> SpreadWindows(const std::vector<Box>& windows, const Box& area, float gap, float below, float most = 0.86f) {
    const int n = (int)windows.size();
    std::vector<Box> best(n);
    if (!n) {
        return best;
    }
    std::vector<int> order(n);
    for (int i = 0; i < n; i++) {
        order[i] = i;
    }
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return windows[a].Y() < windows[b].Y(); });
    float scale = 0;
    for (int rows = 1; rows <= n; rows++) {
        std::vector<std::vector<int>> all(rows);
        for (int i = 0; i < n; i++) {
            all[i * rows / n].push_back(order[i]);
        }
        float widest = 0, height = 0, s = most;
        for (auto& row : all) {
            std::stable_sort(row.begin(), row.end(), [&](int a, int b) { return windows[a].X() < windows[b].X(); });
            float w = 0, h = 0;
            for (int i : row) {
                w += windows[i].W(), h = std::max(h, windows[i].H());
            }
            s = std::min(s, (area.W() - gap * ((float)row.size() - 1)) / std::max(1.0f, w));
            widest = std::max(widest, w), height += h;
        }
        s = std::min(s, (area.H() - gap * (rows - 1) - below * rows) / std::max(1.0f, height));
        if (s <= scale) {
            continue;
        }
        scale = s;
        float y = area.top + (area.H() - height * s - gap * (rows - 1) - below * rows) / 2;
        for (auto& row : all) {
            float w = gap * ((float)row.size() - 1), h = 0;
            for (int i : row) {
                w += windows[i].W() * s, h = std::max(h, windows[i].H() * s);
            }
            float x = area.left + (area.W() - w) / 2;
            for (int i : row) {
                const float cw = windows[i].W() * s, ch = windows[i].H() * s, top = y + (h - ch) / 2;
                best[i] = {x, top, x + cw, top + ch};
                x += cw + gap;
            }
            y += h + gap + below;
        }
    }
    return best;
}

// A part of a window while it's pulled into the dock: `from` and `to` are how far
// it is along the window, 0..1, away from the dock and towards it.
struct Strip {
    Box place;
    float from = 0, to = 0;
};

enum class DockSide { kBottom, kLeft, kRight };

inline float Smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// `t` goes from 0, the window at its place, to 1, all of it in `goal`.
inline std::vector<Strip> PullWindow(const Box& window, const Box& goal, float t, int count, DockSide side = DockSide::kBottom) {
    // Along is towards the dock, across is to its sides.
    const bool down = side == DockSide::kBottom;
    const float sign = side == DockSide::kLeft ? -1.0f : 1.0f;
    auto along = [&](const Box& b, bool end) { return down ? (end ? b.bottom : b.top) : sign > 0 ? (end ? b.right : b.left) : (end ? -b.left : -b.right); };
    auto across = [&](const Box& b, bool end) { return down ? (end ? b.right : b.left) : (end ? b.bottom : b.top); };
    const float u0 = along(window, false), u1 = along(window, true), g0 = along(goal, false), g1 = along(goal, true);
    const float bend = Smooth(t / 0.5f), room = std::max(1.0f, g0 - u0);
    auto at = [&](float part) {
        const float fall = Smooth((t - 0.16f - 0.30f * (1 - part)) / 0.54f);
        const float was = u0 + (u1 - u0) * part, will = g0 + (g1 - g0) * part;
        return was + (will - was) * fall;
    };
    auto edge = [&](float u, bool end) {
        // The last bit is exact, wherever the goal is.
        const float k = std::max(Smooth((u - u0) / room) * bend, Smooth((t - 0.75f) / 0.25f));
        return across(window, end) + (across(goal, end) - across(window, end)) * k;
    };
    std::vector<Strip> strips(count);
    float last = at(0);
    for (int i = 0; i < count; i++) {
        Strip& s = strips[i];
        s.from = (float)i / count, s.to = (float)(i + 1) / count;
        const float a = last, b = std::max(a, at(s.to)), middle = (a + b) / 2, lo = edge(middle, false), hi = edge(middle, true);
        last = b;
        s.place = down ? Box{lo, a, hi, b} : sign > 0 ? Box{a, lo, b, hi} : Box{-b, lo, -a, hi};
    }
    return strips;
}

// The biggest picture of that shape in a square, in its middle.
inline Box FitInto(const Box& r, float width, float height) {
    if (width <= 0 || height <= 0) {
        return r;
    }
    const float k = std::min(r.W() / width, r.H() / height), w = width * k / 2, h = height * k / 2;
    return {r.X() - w, r.Y() - h, r.X() + w, r.Y() + h};
}
