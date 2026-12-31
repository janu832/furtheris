// What the smaller apps share: things to press that are told where they are while
// they're painted, scrolling, and a list at the side.
#pragma once
#include "app_window.h"

class UiApp : public AppWindow {
   protected:
    // ---- What an app of this kind does ----
    virtual void Page(Pen& pen, const Palette& c, float w, float h) = 0;  // In pixels, scrolled by m_scroll.x.
    virtual void Top(Pen&, const Palette&, float /*w*/) {}                // Above it, doesn't scroll.
    virtual bool Moves(float) { return false; }                           // Every frame. Whether it goes on.
    virtual void Pressed(float, float, int) {}                            // Where there's nothing to press.
    virtual void DraggedTo(float, float) {}
    virtual void Released() {}
    virtual float Side() const { return 0; }                              // How wide the list at the side is.
    virtual float BarHeight() const { return 52; }
    virtual bool HasBar() const { return true; }                          // What scrolls goes under it.
    virtual bool Scrolls(float, float) const { return true; }
    virtual void PressedKey(WPARAM) {}

    // ---- Things to press ----
    struct Spot {
        D2D_RECT_F r;
        int id;
        std::function<void()> action, menu;
        bool text = false;
    };
    static bool In(const D2D_RECT_F& r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
    Spot& Area(const D2D_RECT_F& r, int id, std::function<void()> action, std::function<void()> menu = nullptr) {
        m_spots.push_back({r, id, std::move(action), std::move(menu)});
        return m_spots.back();
    }
    bool IsHot(int id) const { return m_hot == id && (m_down < 0 || m_down == id); }
    bool IsDown(int id) const { return m_down == id && m_hot == id; }

    // A round button with a sign that `draw` draws around its middle.
    template <class F>
    void RoundButton(Pen& pen, const Palette& c, float x, float y, float size, int id, F&& draw, std::function<void()> action, bool on = false, bool enabled = true) {
        const D2D_RECT_F r{x - size / 2, y - size / 2, x + size / 2, y + size / 2};
        if (on || (enabled && IsHot(id))) {
            pen.Fill(r, size / 2, on ? Color{c.accent.r, c.accent.g, c.accent.b, 0.95f} : c.Ink(IsDown(id) ? 0.18f : 0.10f));
        }
        draw(x, y, on ? Color{1, 1, 1} : c.Ink(enabled ? 0.85f : 0.28f));
        if (enabled) {
            Area(r, id, std::move(action));
        }
    }
    // A pill with words on it. `strong` is for what's done most.
    float PillButton(Pen& pen, const Palette& c, const std::wstring& text, float x, float y, int id, std::function<void()> action, bool strong = false, float least = 0, Ui::Align align = Ui::Left) {
        const float s = m_scale, w = std::max(least, Ui::Width(text, 13.5f * s) + 30 * s), h = 30 * s;
        const float left = std::round(align == Ui::Left ? x : align == Ui::Right ? x - w : x - w / 2);
        const D2D_RECT_F r{left, std::round(y - h / 2), std::round(left + w), std::round(y + h / 2)};
        const float more = IsDown(id) ? 0.08f : IsHot(id) ? 0.04f : 0;
        pen.Fill(r, h / 2, strong ? Color{c.accent.r + more, c.accent.g + more, c.accent.b} : c.Ink((c.dark ? 0.13f : 0.07f) + more));
        pen.Text(text, r, 13.5f * s, strong ? Color{1, 1, 1} : c.Ink(0.92f), false, Ui::Center);
        Area(r, id, std::move(action));
        return w;
    }
    // Several names of which one is chosen, around `x`.
    void Segments(Pen& pen, const Palette& c, const std::vector<std::wstring>& names, int chosen, float x, float y, int id, std::function<void(int)> choose, float least = 0) {
        const float s = m_scale, h = 30 * s;
        float each = least;
        for (auto& name : names) {
            each = std::max(each, Ui::Width(name, 13 * s) + 28 * s);
        }
        const float left = std::round(x - each * names.size() / 2);
        pen.Fill({left, y - h / 2, left + each * names.size(), y + h / 2}, h / 2, c.Ink(c.dark ? 0.09f : 0.06f));
        for (int i = 0; i < (int)names.size(); i++) {
            const D2D_RECT_F r{left + i * each, y - h / 2, left + (i + 1) * each, y + h / 2};
            if (i == chosen) {
                pen.Fill({r.left + 2 * s, r.top + 2 * s, r.right - 2 * s, r.bottom - 2 * s}, h / 2 - 2 * s, c.dark ? Color{1, 1, 1, 0.20f} : Color{1, 1, 1});
            } else if (IsHot(id + i)) {
                pen.Fill({r.left + 2 * s, r.top + 2 * s, r.right - 2 * s, r.bottom - 2 * s}, h / 2 - 2 * s, c.Ink(0.05f));
            }
            pen.Text(names[i], r, 13 * s, c.Ink(i == chosen ? 0.95f : 0.70f), i == chosen, Ui::Center);
            Area(r, id + i, [choose, i] { choose(i); });
        }
    }
    static void Plus(Pen& pen, float x, float y, float size, Color ink, float width) {
        pen.Line(x - size, y, x + size, y, ink, width);
        pen.Line(x, y - size, x, y + size, ink, width);
    }
    static void Cross(Pen& pen, float x, float y, float size, Color ink, float width) {
        pen.Line(x - size, y - size, x + size, y + size, ink, width);
        pen.Line(x - size, y + size, x + size, y - size, ink, width);
    }

    // ---- A field to type in ----
    void PaintField(Pen& pen, const Palette& c, TextField& field, const D2D_RECT_F& r, float size, int id, bool frame = true) {
        const float s = m_scale;
        const bool focus = m_focus == &field;
        if (frame) {
            pen.Fill(r, 8 * s, c.Ink(c.dark ? 0.08f : 0.05f));
            if (focus) {
                pen.Stroke({r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f}, 8 * s, {c.accent.r, c.accent.g, c.accent.b, 0.85f}, 1.6f * s);
            }
        }
        const float in = frame ? 10 * s : 0;
        field.Paint(pen, {r.left + in, r.top, r.right - in, r.bottom}, size, c, focus && m_active, m_blink);
        Spot& spot = Area(r, id, nullptr);
        spot.text = true;
        m_fields.push_back({r, &field});
    }
    void Focus(TextField* field) {
        if (m_focus != field) {
            TextField* was = m_focus;
            m_focus = field;
            if (was) {
                LeftField(*was);
            }
            Invalidate();
        }
        m_blinkAt = Seconds();
        m_blink = true;
    }
    virtual void FieldChanged(TextField&) {}
    virtual void LeftField(TextField&) {}
    virtual bool FieldKey(TextField&, WPARAM) { return false; }  // Whether it was used.

    // ---- Scrolling ----
    Spring m_scroll;
    float m_scrollTo = 0, m_full = 0;  // `m_full` is how high all of it is, set while painting.
    void KeepScroll() { m_scrollTo = std::clamp(m_scrollTo, 0.0f, std::max(0.0f, m_full - Height())); }

    void Tick(UINT ms) { SetTimer(m_window, kTick, ms, nullptr); }
    void StopTick() { KillTimer(m_window, kTick); }
    virtual void Ticked() {}

    TextField* m_focus = nullptr;
    bool m_blink = true;

    std::vector<GlassPanel> Panels(float w, float h) override {
        std::vector<GlassPanel> panels;
        m_barTop = 0, m_barHeight = BarHeight() * m_scale;
        if (Side() > 0) {
            panels.push_back(GlassPanel::Flat(GlassPanel::Side, {0, 0, Side() * m_scale, h}));
        }
        if (HasBar()) {
            panels.push_back(GlassPanel::Flat(GlassPanel::Bar, {Side() * m_scale, 0, w, m_barHeight}));
        }
        return panels;
    }
    void PaintContent(Pen& pen, const Palette& c, float w, float h) override {
        m_barTop = 0, m_barHeight = BarHeight() * m_scale;
        m_spots.clear();
        m_fields.clear();
        Page(pen, c, w, h);
        // What's below the bar can't be pressed there.
        for (Spot& spot : m_spots) {
            spot.r.top = std::max(spot.r.top, m_barHeight);
        }
        m_pageSpots = m_spots.size();
    }
    void PaintChrome(Pen& pen, const Palette& c, float w, float) override {
        m_spots.resize(std::min(m_spots.size(), m_pageSpots));
        Top(pen, c, w);
    }

    bool Animate(float dt) override {
        KeepScroll();
        bool goes = Moves(dt);
        if (!m_scroll.IsAt(m_scrollTo, 0.3f)) {
            m_scroll.Step(m_scrollTo, 520, 46, dt);
            goes = true;
        } else if (m_scroll.x != m_scrollTo) {
            m_scroll = {m_scrollTo, 0};
            goes = true;
        }
        return goes;
    }
    bool IsCaption(float x, float y) override {
        return y < m_barHeight && std::none_of(m_spots.begin(), m_spots.end(), [&](const Spot& spot) { return In(spot.r, x, y); });
    }
    void MouseDown(float x, float y, int clicks) override {
        for (auto& [r, field] : m_fields) {
            if (In(r, x, y)) {
                Focus(field);
                clicks > 1 ? field->SelectAll() : field->Press(x, KeyDown(VK_SHIFT));
                m_selecting = true;
                Invalidate();
                return;
            }
        }
        m_down = At(x, y);
        if (m_down < 0) {
            Focus(nullptr);
            Pressed(x, y, clicks);
        }
        Invalidate();
    }
    void MouseMove(float x, float y, bool pressed) override {
        if (pressed && m_selecting && m_focus) {
            m_focus->DragTo(x);
            Invalidate();
            return;
        }
        if (pressed && m_down < 0) {
            DraggedTo(x, y);
        }
        const int hot = At(x, y);
        if (hot != m_hot) {
            m_hot = hot;
            Invalidate();
        }
        m_mouse = {x, y};
    }
    void MouseUp(float x, float y) override {
        const int down = std::exchange(m_down, -1);
        const bool selecting = std::exchange(m_selecting, false);
        Released();
        Invalidate();
        if (down >= 0 && !selecting && At(x, y) == down) {
            for (size_t i = m_spots.size(); i-- > 0;) {
                if (m_spots[i].id == down && In(m_spots[i].r, x, y)) {
                    if (const auto action = m_spots[i].action) {
                        action();  // It may paint, which makes new ones.
                    }
                    break;
                }
            }
        }
    }
    void RightClick(float x, float y) override {
        for (size_t i = m_spots.size(); i-- > 0;) {
            if (m_spots[i].menu && In(m_spots[i].r, x, y)) {
                const auto menu = m_spots[i].menu;
                m_mouse = {x, y};
                menu();
                return;
            }
        }
    }
    void Wheel(float steps, bool sideways) override {
        if (!sideways && Scrolls(m_mouse.x, m_mouse.y)) {
            m_scrollTo -= steps * 90 * m_scale;
            KeepScroll();
            Invalidate();
        }
    }
    void Key(WPARAM key) override {
        if (m_focus) {
            if (FieldKey(*m_focus, key)) {
                Invalidate();
                return;
            }
            const std::wstring before = m_focus->text;
            if (m_focus->Key(m_window, key)) {
                if (m_focus->text != before) {
                    FieldChanged(*m_focus);
                }
                m_blinkAt = Seconds(), m_blink = true;
                Invalidate();
                return;
            }
        }
        // What's typed isn't a shortcut: AltGr with N is a letter, and so is a T in a field.
        if ((KeyDown(VK_CONTROL) && KeyDown(VK_MENU)) || (m_focus && !KeyDown(VK_CONTROL) && MapVirtualKeyW((UINT)key, MAPVK_VK_TO_CHAR) >= 32)) {
            return;
        }
        if (KeyDown(VK_CONTROL) && key == 'W') {
            PostMessageW(m_window, WM_CLOSE, 0, 0);
            return;
        }
        PressedKey(key);
    }
    void Char(wchar_t ch) override {
        if (m_focus && !(KeyDown(VK_CONTROL) && !KeyDown(VK_MENU)) && m_focus->Char(ch)) {
            FieldChanged(*m_focus);
            m_blinkAt = Seconds(), m_blink = true;
            Invalidate();
        }
    }
    HCURSOR Cursor(float x, float y) override {
        for (auto& [r, field] : m_fields) {
            if (In(r, x, y)) {
                return LoadCursorW(nullptr, IDC_IBEAM);
            }
        }
        return LoadCursorW(nullptr, IDC_ARROW);
    }
    LRESULT Other(UINT message, WPARAM wParam, LPARAM lParam) override {
        if (message == WM_TIMER && wParam == kTick) {
            Ticked();
            return 0;
        }
        if (message == WM_TIMER && wParam == kBlink) {
            const bool blink = std::fmod(Seconds() - m_blinkAt, 1.06) < 0.53;
            if (blink != m_blink && m_focus) {
                Invalidate();
            }
            m_blink = blink;
            return 0;
        }
        return AppWindow::Other(message, wParam, lParam);
    }
    // After the window was made.
    void Begin() { SetTimer(m_window, kBlink, 265, nullptr); }
    void ToFront() {
        ShowWindow(m_window, IsIconic(m_window) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(m_window);
    }

    V2 m_mouse{-1, -1};

   private:
    static constexpr UINT_PTR kTick = 71, kBlink = 72;
    int At(float x, float y) const {
        for (size_t i = m_spots.size(); i-- > 0;) {
            if (In(m_spots[i].r, x, y)) {
                return m_spots[i].id;
            }
        }
        return -1;
    }
    std::vector<Spot> m_spots;
    std::vector<std::pair<D2D_RECT_F, TextField*>> m_fields;
    size_t m_pageSpots = 0;
    int m_hot = -1, m_down = -1;
    bool m_selecting = false;
    double m_blinkAt = 0;
};
