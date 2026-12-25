// Where everything in the dock goes. Pure math, tested in tests/layout_test.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

struct DockMetrics {
    float icon = 54;
    float gap = 10;
    float pad = 10;       // Inside of the panel, on all sides.
    float magnify = 1.6f; // Size of the icon under the cursor.
    float range = 190;    // How far from the cursor icons grow.
};

struct DockSlot {
    float left, right;
    float Width() const { return right - left; }
};

struct DockLayout {
    std::vector<DockSlot> slots;
    float left = 0, right = 0;
};

// `x` stretched around `cursor`. The point under the cursor never moves, so
// icons don't slip away from under it, and what can be seen is what's hit.
inline float DockStretch(float x, float cursor, float range, float extra) {
    const float pi = 3.14159265f;
    float t = std::clamp(x - cursor, -range, range);
    return x + extra * (t / 2 + range / (2 * pi) * std::sin(pi * t / range));
}

// `presence` is 1 for an item that's fully there, and less while it appears.
// `width` is relative to an icon. `amount` is how much magnification is on.
inline DockLayout LayoutDock(const DockMetrics& m, const std::vector<float>& width,
                             const std::vector<float>& presence, float center, float cursor,
                             float amount) {
    float total = 2 * m.pad - m.gap;
    for (size_t i = 0; i < width.size(); i++) {
        total += (width[i] * m.icon + m.gap) * presence[i];
    }
    total = std::max(total, 2 * m.pad);

    DockLayout layout;
    const float extra = (m.magnify - 1) * amount;
    auto map = [&](float x) { return DockStretch(x, cursor, m.range, extra); };
    float x = center - total / 2;
    layout.left = map(x);
    layout.right = map(x + total);
    x += m.pad;
    for (size_t i = 0; i < width.size(); i++) {
        float w = width[i] * m.icon * presence[i];
        layout.slots.push_back({map(x), map(x + w)});
        x += w + m.gap * presence[i];
    }
    return layout;
}

// The item at `x`, or -1. Gaps belong to the closest item.
inline int DockHit(const DockLayout& layout, float x) {
    if (x < layout.left || x > layout.right || layout.slots.empty()) {
        return -1;
    }
    for (size_t i = 0; i + 1 < layout.slots.size(); i++) {
        if (x < (layout.slots[i].right + layout.slots[i + 1].left) / 2) {
            return (int)i;
        }
    }
    return (int)layout.slots.size() - 1;
}

// Where a dragged icon at `x` would go. Unlike a hit, also outside of the dock.
inline int DockTarget(const DockLayout& layout, float x) {
    int target = 0;
    for (size_t i = 0; i + 1 < layout.slots.size(); i++) {
        if (x > (layout.slots[i].right + layout.slots[i + 1].left) / 2) {
            target = (int)i + 1;
        }
    }
    return target;
}
