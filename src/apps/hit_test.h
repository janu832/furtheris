// Finds characters in laid out text. DirectWrite does it, but Wine's doesn't,
// where this is worked out from the widths of the characters.
#pragma once
#include "../glass/canvas.h"

namespace hit {

struct Clusters {
    std::vector<DWRITE_LINE_METRICS> rows;
    std::vector<DWRITE_CLUSTER_METRICS> clusters;

    explicit Clusters(IDWriteTextLayout* layout) {
        UINT32 n = 0;
        layout->GetLineMetrics(nullptr, 0, &n);
        rows.resize(n);
        if (n && FAILED(layout->GetLineMetrics(rows.data(), n, &n))) {
            rows.clear();
        }
        n = 0;
        layout->GetClusterMetrics(nullptr, 0, &n);
        clusters.resize(n);
        if (n && FAILED(layout->GetClusterMetrics(clusters.data(), n, &n))) {
            clusters.clear();
        }
    }
    // Calls `f(row, position, length, x, width)` until it returns true.
    template <class F>
    void Each(F&& f) const {
        size_t c = 0;
        int position = 0;
        for (size_t row = 0; row < rows.size(); row++) {
            const int end = position + (int)rows[row].length;
            float x = 0;
            while (c < clusters.size() && position < end) {
                if (f((int)row, position, (int)clusters[c].length, x, clusters[c].width)) {
                    return;
                }
                x += clusters[c].width;
                position += clusters[c].length;
                c++;
            }
            position = end;
        }
    }
};

// Where the left side of a character is, or the right side with `after`.
inline void PointOf(IDWriteTextLayout* layout, int at, bool after, float height, float& x, float& y) {
    DWRITE_HIT_TEST_METRICS metrics{};
    if (SUCCEEDED(layout->HitTestTextPosition((UINT32)at, after, &x, &y, &metrics))) {
        return;
    }
    x = y = 0;
    Clusters(layout).Each([&](int row, int position, int length, float left, float width) {
        if (at < position) {
            return true;
        }
        const bool inside = at < position + length;
        x = left + (inside && !after ? 0 : width);
        y = row * height;
        return inside;
    });
}

// The character closest to a point, or the place after it.
inline int PositionAt(IDWriteTextLayout* layout, float x, float y, float height, bool* trailing = nullptr) {
    BOOL after = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS metrics{};
    if (SUCCEEDED(layout->HitTestPoint(x, y, &after, &inside, &metrics))) {
        if (trailing) {
            *trailing = after != FALSE;
        }
        return (int)(metrics.textPosition + (after ? metrics.length : 0));
    }
    const Clusters all(layout);
    const int wanted = std::clamp((int)std::floor(y / height), 0, std::max(0, (int)all.rows.size() - 1));
    int result = 0;
    bool side = false;
    all.Each([&](int row, int position, int length, float left, float width) {
        if (row > wanted) {
            return true;
        }
        if (row == wanted) {
            side = x >= left + width / 2;
            result = side ? position + length : position;
            return x < left + width;
        }
        return false;
    });
    if (trailing) {
        *trailing = side;
    }
    return result;
}

}  // namespace hit
