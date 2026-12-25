// What Alt+Tab shows: the apps, or their windows, with the last used ones first.
#pragma once
#include "glass_icons.h"
#include "panel.h"

class Switcher : public Panel {
   public:
    struct One {
        std::wstring name;
        std::shared_ptr<IconImage> icon;
        std::vector<HWND> windows;  // The one to go to is the first.
    };
    std::function<void(const One&)> choose;

    // The first press only waits: when Alt is let go of quickly, nothing's shown.
    void Go(int step, std::vector<One> all, const RECT& screen, float scale) {
        if (!m_waiting && !IsOpen()) {
            m_all = std::move(all);
            m_waiting = true;
            m_pressedAt = Seconds();
            m_screen = screen;
            m_newScale = scale;
            m_hot = 0;
        } else if (m_waiting) {
            Open();
        }
        Turn(step);
    }
    bool IsActive() const { return m_waiting || IsOpen(); }
    void Turn(int step) {
        if (const int n = (int)m_all.size()) {
            m_hot = ((m_hot + step) % n + n) % n;
            Repaint();
        }
    }
    // Alt was let go of.
    void Commit() {
        if (!IsActive()) {
            return;
        }
        const bool any = m_hot >= 0 && m_hot < (int)m_all.size();
        const One chosen = any ? m_all[m_hot] : One{};
        Cancel();
        if (any && choose) {
            choose(chosen);
        }
    }
    void Cancel() {
        m_waiting = false;
        Close(false);
    }
    void Look() {
        if (m_waiting && Seconds() - m_pressedAt > 0.14) {
            Open();
        }
    }

   private:
    static constexpr float kPad = 18;

    void Open() {
        m_waiting = false;
        if (m_all.empty()) {
            return;
        }
        const float s = m_newScale, room = (m_screen.right - m_screen.left) - 80 * s;
        m_tile = std::min(104 * s, (room - 2 * kPad * s) / m_all.size());
        const float width = std::max(m_tile * m_all.size() + 2 * kPad * s, 220 * s), height = m_tile + 2 * kPad * s + 20 * s;
        Show((m_screen.left + m_screen.right - width) / 2, (m_screen.top + m_screen.bottom - height) / 2, width, height, height, s, nullptr, false);
    }
    bool KeepsOpen() const override { return true; }
    float Radius() const override { return 34; }

    D2D_RECT_F Tile(int i) const {
        const D2D_RECT_F in = Inside();
        const float left = (in.left + in.right - m_tile * m_all.size()) / 2 + i * m_tile, top = in.top + kPad * m_scale;
        return {left, top, left + m_tile, top + m_tile};
    }
    void Paint(Pen& pen, Color ink, bool) override {
        const float s = m_scale;
        const GlassLook look = GlassLook::Now();
        const D2D_RECT_F in = Inside();
        m_icons.Begin();
        for (int i = 0; i < (int)m_all.size(); i++) {
            const D2D_RECT_F r = Tile(i);
            if (i == m_hot) {
                pen.Fill({r.left + 1 * s, r.top + 1 * s, r.right - 1 * s, r.bottom - 1 * s}, 22 * s, {ink.r, ink.g, ink.b, 0.16f});
            }
            const float size = std::round(m_tile * 0.74f), x = std::round((r.left + r.right - size) / 2), y = std::round((r.top + r.bottom - size) / 2);
            if (!m_all[i].icon || !m_icons.Paint(pen, m_all[i].icon, {x, y, x + size, y + size}, look)) {
                pen.Fill({x, y, x + size, y + size}, size * 0.23f, {0.5f, 0.55f, 0.65f, 0.35f});
            }
        }
        if (m_hot >= 0 && m_hot < (int)m_all.size()) {
            // Under its icon, but always inside.
            const D2D_RECT_F r = Tile(m_hot);
            const std::wstring& name = m_all[m_hot].name;
            const float w = std::min(Ui::Width(name, 14 * s) + 8 * s, in.right - in.left - 2 * kPad * s), middle = (r.left + r.right) / 2;
            const float left = std::clamp(middle - w / 2, in.left + kPad * s, std::max(in.left + kPad * s, in.right - kPad * s - w));
            pen.Text(name, {left, r.bottom + 3 * s, left + w, r.bottom + 27 * s}, 14 * s, ink, false, Ui::Center);
        }
    }
    int At(float x, float y) const {
        for (int i = 0; i < (int)m_all.size(); i++) {
            if (In(Tile(i), x, y)) {
                return i;
            }
        }
        return -1;
    }
    void Move(float x, float y, bool) override {
        const bool moved = (x != m_x || y != m_y) && m_x > -1e5f;
        m_x = x, m_y = y;
        if (const int at = At(x, y); moved && at >= 0 && at != m_hot && Seconds() - m_openedAt > 0.2) {
            m_hot = at;
            Repaint();
        }
    }
    void Up(float x, float y) override {
        if (const int at = At(x, y); at >= 0) {
            m_hot = at;
            Commit();
        }
    }
    void Closed() override { m_waiting = false; }
    void Hidden() override {
        m_icons.Clear();
        m_all.clear();
        m_x = m_y = -1e6f;
    }

    std::vector<One> m_all;
    GlassIcons m_icons;
    RECT m_screen{};
    float m_newScale = 1, m_tile = 0, m_x = -1e6f, m_y = -1e6f;
    int m_hot = 0;
    bool m_waiting = false;
    double m_pressedAt = 0;
};
