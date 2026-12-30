// The picture of the dock, independent of windows, so that it can be tested.
#pragma once
#include <map>

#include "../glass/canvas.h"
#include "../glass/compositor.h"
#include "apps.h"
#include "dock_layout.h"
#include "icon_art.h"
#include "window_shapes.h"

struct DockItem {
    AppItem app;
    bool separator = false;
    bool leaving = false;
    Spring presence;
    Spring shift;  // How far it still is from its new place, pixels.
    float pressed = 0;
    double launchedAt = 0;
    bool folder = false;  // Its path is what would be launched.
    HWND mini = nullptr;  // A minimized window, next to the bin. Its picture comes from Windows.
    float shape = 1.6f;   // How wide it is for its height.
    // Stays where it is.
    bool IsFixed() const { return separator || leaving || mini || folder || app.trash; }
};

struct DockFrame {
    float scale = 1;        // Of the monitor, 1 = 96 DPI.
    float width = 0, height = 0;
    DockMetrics metrics;    // In pixels.
    DockLayout layout;
    int hovered = -1;
    float label = 0;        // Opacity.
    bool dark = false;
    double time = 0;
    float refraction = 1;
    float clearness = 0;
    int iconStyle = icon_styles::kColor;
    icon_styles::Rgb iconTint{0.875f, 0.250f, 0.390f};
    float drop = 0;         // How far the dock has slid off the screen, pixels.
    int dragged = -1;       // An icon that follows the cursor.
    V2 dragAt{};            // Its center.
    bool dragOut = false;   // It would be removed.

    // Everything is laid out as if it was at the bottom: `x` goes along the edge of
    // the screen, and `y` towards it. This is where it really is in the window.
    DockSide side = DockSide::kBottom;
    Box Real(const Box& b) const {
        return side == DockSide::kBottom ? b : side == DockSide::kRight ? Box{b.top, b.left, b.bottom, b.right} : Box{height - b.bottom, b.left, height - b.top, b.right};
    }
    D2D_RECT_F Real(float left, float top, float right, float bottom) const {
        const Box b = Real(Box{left, top, right, bottom});
        return {b.left, b.top, b.right, b.bottom};
    }
    V2 Virtual(V2 p) const { return side == DockSide::kBottom ? p : side == DockSide::kRight ? V2{p.y, p.x} : V2{p.y, height - p.x}; }
    SIZE Window() const { return side == DockSide::kBottom ? SIZE{(LONG)width, (LONG)height} : SIZE{(LONG)height, (LONG)width}; }

    // The dock was designed with icons of 54 pixels.
    float Unit() const { return metrics.icon / 54; }
    float PanelBottom() const { return height - 8 * scale + drop; }
    float PanelTop() const { return PanelBottom() - metrics.icon - 2 * metrics.pad - 4 * Unit(); }
    float IconBottom() const { return PanelBottom() - metrics.pad - 4 * Unit(); }
    bool pictures = true;   // Whether Windows draws the minimized windows.

    // The picture of a minimized window, at the bottom of its place.
    Box MiniBox(const DockItem& item, const DockSlot& slot) const {
        const float left = slot.left + item.shift.x, w = slot.Width();
        return FitInto(Real({left, IconBottom() - w, left + w, IconBottom()}), item.shape, 1);
    }
};

class DockScene {
   public:
    DockScene(ID3D11Device* device, GlassPainter& painter) : m_device(device), m_painter(painter), m_icons(device, painter) {}

    void Draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, const RECT& area,
              const DockFrame& f, const std::vector<DockItem>& items, const Backdrop& back) {
        // Made before drawing, as it draws to textures of its own.
        Label* label = f.hovered >= 0 && f.label > 0.01f && !items[f.hovered].separator
                           ? GetLabel(items[f.hovered].app.name, f.scale, f.dark)
                           : nullptr;
        std::vector<IconArt::Texture*> icons;
        const IconLook look{f.dark, f.refraction, f.iconStyle, f.iconTint};
        for (auto& item : items) {
            icons.push_back(m_icons.Get(context, item.app.icon, f.iconStyle));
        }

        const float s = f.scale;
        m_painter.Begin(context, target, area, f.dark);
        const float u = f.Unit();
        GlassStyle glass;
        glass.radius = 25 * u;
        glass.bevel = 17 * u;
        glass.depth = 30 * u * f.refraction;
        glass.dispersion *= f.refraction;
        glass.blur = 2.6f * u;
        SetTint(glass, f.dark);
        glass.Clear(f.clearness);
        m_painter.Glass(f.Real(f.layout.left, f.PanelTop(), f.layout.right, f.PanelBottom()), glass, back, 26 * u, 1);

        for (size_t i = 0; i < items.size(); i++) {
            const DockItem& item = items[i];
            const DockSlot& slot = f.layout.slots[i];
            const float shown = std::clamp(item.presence.x, 0.0f, 1.0f);
            const float shift = item.shift.x;
            const float middle = (slot.left + slot.right) / 2 + shift;
            if ((int)i == f.dragged) {
                continue;
            }
            if (item.separator) {
                float half = std::max(0.5f, std::round(s) / 2);
                m_painter.Solid(f.Real(middle - half, f.PanelTop() + 14 * u, middle + half, f.PanelBottom() - 14 * u), half,
                                f.dark ? 1.0f : 0.0f, f.dark ? 1.0f : 0.0f, f.dark ? 1.0f : 0.0f,
                                (f.dark ? 0.28f : 0.20f) * shown);
                continue;
            }
            float size = slot.Width();
            if (item.mini) {
                const Box b = f.MiniBox(item, slot);
                if (!f.pictures && size > 2) {
                    m_painter.Solid({b.left, b.top, b.right, b.bottom}, 3 * u, 0.93f, 0.94f, 0.96f, shown);
                    m_painter.Solid({b.left, b.top, b.right, b.top + b.H() * 0.16f}, 3 * u, 0.55f, 0.60f, 0.70f, shown);
                }
                continue;
            }
            if (size > 2 && icons[i]) {
                float bottom = f.IconBottom() - Bounce(item, f.time) * f.metrics.icon;
                m_icons.Draw(f.Real(slot.left + shift, bottom - size, slot.right + shift, bottom), look, back, *icons[i], *item.app.icon, item.pressed, shown);
            }
            if (!item.app.windows.empty()) {
                float r = std::max(1.3f * s, 2.1f * u), y = f.PanelBottom() - 5.6f * u;
                float c = f.dark ? 1.0f : 0.1f;
                m_painter.Solid(f.Real(middle - r, y - r, middle + r, y + r), r, c, c, c, 0.85f * shown);
            }
        }

        if (f.dragged >= 0 && f.dragged < (int)items.size() && icons[f.dragged]) {
            const float half = f.metrics.icon * 0.56f;
            m_icons.Draw(f.Real(f.dragAt.x - half, f.dragAt.y - half, f.dragAt.x + half, f.dragAt.y + half), look, back, *icons[f.dragged],
                     *items[f.dragged].app.icon, 0, f.dragOut ? 0.5f : 0.95f);
        }

        if (label) {
            const DockSlot& slot = f.layout.slots[f.hovered];
            float middle = (slot.left + slot.right) / 2;
            float bottom = f.IconBottom() - slot.Width() - 10 * s;
            float w = label->width + 24 * s, h = 28 * s;
            float left = std::round(std::clamp(middle - w / 2, 4 * s, std::max(4 * s, f.width - w - 4 * s)));
            float top = std::round(bottom - h);
            if (f.side != DockSide::kBottom) {
                left = std::round(f.side == DockSide::kRight ? bottom - w : f.height - bottom), top = std::round(middle - h / 2);
            }
            GlassStyle pill = glass;
            pill.radius = h / 2;
            pill.bevel = 9 * s;
            pill.depth = 12 * s * f.refraction;
            pill.blur = 5 * s;
            pill.tint[3] = f.dark ? 0.46f : 0.52f;
            m_painter.Glass({left, top, left + w, top + h}, pill, back, 10 * s, f.label);
            float tx = left + std::round((w - label->width) / 2), ty = top + std::round((h - label->height) / 2);
            m_painter.Picture({tx, ty, tx + label->width, ty + label->height}, label->canvas.view.Get(), f.label);
        }
        m_painter.End();
    }

    // Everything that `Draw` draws is in here.
    static RECT Extent(const DockFrame& f, const std::vector<DockItem>& items) {
        const float s = f.scale, u = f.Unit();
        Box all{f.layout.left - 30 * u, f.PanelTop() - 30 * u, f.layout.right + 30 * u, f.height};
        for (size_t i = 0; i < items.size() && i < f.layout.slots.size(); i++) {
            const DockSlot& slot = f.layout.slots[i];
            const float size = slot.Width(), more = size * 0.2f + 2, shift = items[i].shift.x;
            all.left = std::min(all.left, slot.left + shift - more), all.right = std::max(all.right, slot.right + shift + more);
            all.top = std::min(all.top, f.IconBottom() - Bounce(items[i], f.time) * f.metrics.icon - size - more);
            if ((int)i == f.hovered && f.label > 0) {
                // A long name can be wider than the dock.
                const float half = f.side == DockSide::kBottom ? 260 * s : 40 * s, away = f.side == DockSide::kBottom ? 0 : 520 * s;
                all.left = std::min(all.left, (slot.left + slot.right) / 2 - half), all.right = std::max(all.right, (slot.left + slot.right) / 2 + half);
                all.top = std::min(all.top, f.IconBottom() - size - 54 * s - away);
            }
        }
        if (f.dragged >= 0) {
            const float half = f.metrics.icon * 0.8f;
            all = {std::min(all.left, f.dragAt.x - half), std::min(all.top, f.dragAt.y - half), std::max(all.right, f.dragAt.x + half), std::max(all.bottom, f.dragAt.y + half)};
        }
        const Box r = f.Real(all);
        return {(LONG)std::floor(r.left), (LONG)std::floor(r.top), (LONG)std::ceil(r.right), (LONG)std::ceil(r.bottom)};
    }

    // The icons of apps on their minimized windows, which are above the dock.
    void DrawBadges(const DockFrame& f, const std::vector<DockItem>& items, const Backdrop& back) {
        const IconLook look{f.dark, f.refraction, f.iconStyle, f.iconTint};
        for (size_t i = 0; i < items.size() && i < f.layout.slots.size(); i++) {
            if (const Badge badge = BadgeOf(f, items[i], i); badge.icon) {
                m_icons.Draw(badge.r, look, back, *badge.icon, *items[i].app.icon, 0, std::clamp(items[i].presence.x, 0.0f, 1.0f));
            }
        }
    }
    // Made before drawing, like the other icons.
    void PrepareBadges(ID3D11DeviceContext* context, const DockFrame& f, const std::vector<DockItem>& items) {
        for (const DockItem& item : items) {
            if (item.mini && item.app.icon) {
                m_icons.Get(context, item.app.icon, f.iconStyle);
            }
        }
        m_context = context;
    }

    // Jumps while an app starts. In icon sizes.
    static float Bounce(const DockItem& item, double now) {
        double t = now - item.launchedAt;
        if (item.launchedAt == 0 || t < 0 || t > 2.4) {
            return 0;
        }
        return (float)(0.36 * std::fabs(std::sin(t / 0.6 * 3.14159265)));
    }

   private:
    struct Badge {
        IconArt::Texture* icon = nullptr;
        D2D_RECT_F r{};
    };
    Badge BadgeOf(const DockFrame& f, const DockItem& item, size_t i) {
        if (!item.mini || !item.app.icon) {
            return {};
        }
        const Box b = f.MiniBox(item, f.layout.slots[i]);
        const float size = f.layout.slots[i].Width() * 0.46f, x = b.right - size * 0.72f, y = b.bottom - size * 0.66f;
        return {m_icons.Get(m_context, item.app.icon, f.iconStyle), {x, y, x + size, y + size}};
    }
    ID3D11DeviceContext* m_context = nullptr;

    struct Label {
        Canvas canvas;
        float width = 0, height = 0;
    };

    static void SetTint(GlassStyle& glass, bool dark) {
        const float colors[2][4] = {{1.0f, 1.0f, 1.0f, 0.17f}, {0.055f, 0.06f, 0.075f, 0.30f}};
        std::copy(colors[dark], colors[dark] + 4, glass.tint);
    }

    Label* GetLabel(const std::wstring& text, float scale, bool dark) {
        std::wstring key = Format(L"%.2f %d ", scale, dark) + text;
        auto found = m_labels.find(key);
        if (found != m_labels.end()) {
            return &found->second;
        }
        if (m_labels.size() > 60) {
            m_labels.clear();
        }
        const std::wstring shown = text.size() > 48 ? text.substr(0, 47) + L"…" : text;
        Label label;
        const float size = 13 * scale, c = dark ? 1.0f : 0.08f;
        label.width = std::ceil(Ui::Width(shown, size, true)) + 4;
        label.height = std::ceil(size * 1.5f);
        if (!label.canvas.Paint(m_device, label.width, label.height, [&](Pen& pen) {
                pen.Text(shown, {0, 0, label.width, label.height}, size, {c, c, c}, true, Ui::Center);
            })) {
            return nullptr;
        }
        return &(m_labels[key] = std::move(label));
    }

    ID3D11Device* m_device;
    GlassPainter& m_painter;
    IconArt m_icons;
    std::map<std::wstring, Label> m_labels;
};
