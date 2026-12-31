// Asks for a line of text, for something on the desktop that has no window of its own.
#pragma once
#include "panel.h"

class PromptPanel : public Panel {
   public:
    void Ask(PCWSTR title, PCWSTR hint, const std::wstring& now, const RECT& screen, float scale, std::function<void(const std::wstring&)> done) {
        m_title = title, m_hint = hint, m_done = std::move(done);
        m_field.Set(now);
        m_field.SelectAll();
        m_hot = m_down = -1;
        const float s = scale, width = 400 * s;
        m_scale = scale;
        ComPtr<IDWriteTextLayout> layout;
        DWRITE_TEXT_METRICS metrics{};
        IDWriteTextFormat* font = Ui::Font(12.5f * s, false, Ui::Center, true);
        m_high = 36 * s;
        if (font && SUCCEEDED(Ui::DWrite()->CreateTextLayout(m_hint.c_str(), (UINT32)m_hint.size(), font, width - 40 * s, 1000, &layout)) && SUCCEEDED(layout->GetMetrics(&metrics))) {
            m_high = std::ceil(metrics.height);
        }
        const float height = 48 * s + m_high + 126 * s;
        Show(std::round((screen.left + screen.right - width) / 2), std::round(screen.top + (screen.bottom - screen.top - height) * 0.36f), width, height, height, s, GetForegroundWindow());
    }

   private:
    float Radius() const override { return 22; }
    void Hidden() override { m_done = nullptr; }

    D2D_RECT_F FieldAt() const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale, y = in.top + 58 * s + m_high;
        return {in.left + 20 * s, y, in.right - 20 * s, y + 36 * s};
    }
    D2D_RECT_F ButtonAt(int i) const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale, bottom = in.top + m_height - 16 * s, half = (in.right - in.left - 48 * s) / 2, x = in.left + 20 * s + i * (half + 8 * s);
        return {x, bottom - 34 * s, x + half, bottom};
    }
    int At(float x, float y) const { return In(ButtonAt(0), x, y) ? 0 : In(ButtonAt(1), x, y) ? 1 : In(FieldAt(), x, y) ? 2 : -1; }

    void Paint(Pen& pen, Color ink, bool dark) override {
        const D2D_RECT_F in = Inside();
        const float s = m_scale;
        auto faint = [&](float a) { return Color{ink.r, ink.g, ink.b, ink.a * a}; };
        pen.Text(m_title, {in.left + 20 * s, in.top + 18 * s, in.right - 20 * s, in.top + 42 * s}, 15.5f * s, ink, true, Ui::Center);
        ComPtr<IDWriteTextLayout> layout;
        IDWriteTextFormat* font = Ui::Font(12.5f * s, false, Ui::Center, true);
        if (font && SUCCEEDED(Ui::DWrite()->CreateTextLayout(m_hint.c_str(), (UINT32)m_hint.size(), font, in.right - in.left - 40 * s, m_high + 20 * s, &layout))) {
            layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
            pen.t->DrawTextLayout({in.left + 20 * s, in.top + 46 * s}, layout.Get(), pen.Ink(faint(0.70f)), D2D1_DRAW_TEXT_OPTIONS_NONE);
        }
        const D2D_RECT_F field = FieldAt();
        pen.Fill(field, 11 * s, dark ? Color{0, 0, 0, 0.26f} : Color{1, 1, 1, 0.62f});
        pen.Stroke(field, 11 * s, theme::With(theme::Ring(), 0.85f), 1.6f * s);
        Palette c = Palette::Now();
        c.ink = ink;
        m_field.Paint(pen, {field.left + 12 * s, field.top, field.right - 12 * s, field.bottom}, 14 * s, c, true, m_blink);
        const PCWSTR names[] = {T(L"Anuluj"), T(L"Gotowe")};
        for (int i = 0; i < 2; i++) {
            const D2D_RECT_F r = ButtonAt(i);
            const float more = m_down == i ? 0.10f : m_hot == i ? 0.05f : 0;
            pen.Fill(r, 17 * s, i ? Color{0.10f + more, 0.50f + more, 1.0f, 0.96f} : faint((dark ? 0.15f : 0.10f) + more));
            pen.Text(names[i], {r.left, r.top, r.right, r.bottom - s}, 13.5f * s, i ? Color{1, 1, 1} : ink, true, Ui::Center);
        }
    }
    void Tick() override {
        if (const bool blink = std::fmod(Seconds() - m_openedAt, 1.06) < 0.56; blink != m_blink && IsOpen()) {
            m_blink = blink;
            Repaint();
        }
    }
    void Finish() {
        const auto done = std::move(m_done);
        m_done = nullptr;
        const std::wstring text = m_field.text;
        Close();
        if (done && text.find_first_not_of(L' ') != std::wstring::npos) {
            done(text);
        }
    }
    void Down(float x, float y) override {
        m_down = At(x, y);
        if (m_down == 2) {
            m_field.Press(x, GetKeyState(VK_SHIFT) < 0);
        }
        Repaint();
    }
    void Move(float x, float y, bool pressed) override {
        if (pressed && m_down == 2) {
            m_field.DragTo(x);
            Repaint();
        } else if (const int hot = At(x, y); hot != m_hot) {
            m_hot = hot;
            Repaint();
        }
    }
    void Up(float x, float y) override {
        const int at = At(x, y), down = std::exchange(m_down, -1);
        Repaint();
        if (at == down && at == 1) {
            Finish();
        } else if (at == down && at == 0) {
            Close();
        }
    }
    void Key(WPARAM key) override {
        if (key == VK_RETURN) {
            Finish();
        } else if (m_field.Key(m_window, key)) {
            Repaint();
        }
    }
    void Char(wchar_t c) override {
        if (m_field.Char(c)) {
            Repaint();
        }
    }

    TextField m_field;
    std::wstring m_title, m_hint;
    std::function<void(const std::wstring&)> m_done;
    float m_high = 0;
    int m_hot = -1, m_down = -1;
    bool m_blink = true;
};
