// What slides in at the top right: an alarm, a timer that's over, a reminder.
#pragma once
#include "../core/chime.h"
#include "../core/schedule.h"
#include "glass_icons.h"
#include "panel.h"

class Banner : public Panel {
   public:
    std::function<void(const schedule::Ring&, bool again)> onDone;  // `again`: a few minutes later.

    void Add(std::vector<schedule::Ring> rings) {
        for (auto& ring : rings) {
            m_waiting.push_back(std::move(ring));
        }
    }
    // While something fills the screen, `only` what was asked for comes: not news.
    void Look(const RECT& screen, float top, float scale, bool only) {
        if (IsOpen()) {
            // It doesn't ring forever.
            const double age = Seconds() - m_since;
            if (m_ring.kind == schedule::Ring::kUpdate) {
                return;  // Stays until someone says what to do.
            }
            if (age > (m_ring.kind == schedule::Ring::kNote ? 6 : m_ring.kind == schedule::Ring::kReminder ? 20 : m_ring.kind == schedule::Ring::kAlarm ? 300 : 60)) {
                Log(L"Nobody answered");
                Done(false);
            }
            return;
        }
        if (m_waiting.empty() || IsVisible()) {
            return;
        }
        const auto next = std::find_if(m_waiting.begin(), m_waiting.end(), [&](const schedule::Ring& ring) { return !only || ring.kind < schedule::Ring::kNote; });
        if (next == m_waiting.end()) {
            return;
        }
        m_ring = *next;
        m_waiting.erase(next);
        m_since = Seconds();
        const float s = scale, width = 360 * s, height = 92 * s;
        m_hot = -1;
        Show(screen.right - width - 14 * s, top, width, height, height, s, nullptr, false);
        if (!g_testDraw) {
            Log(Format(L"Rings: kind %d, at %d,%d, seen %d", m_ring.kind, (int)Origin().x, (int)Origin().y, IsWindowVisible(m_window)));
            if (m_ring.kind < schedule::Ring::kNote) {
                chime::Play(m_ring.kind == schedule::Ring::kAlarm || m_ring.kind == schedule::Ring::kTimer ? chime::kAlarm : chime::kBell);
            }
        }
    }

    // News isn't for when something fills the screen.
    void Later() {
        if (IsOpen() && m_ring.kind >= schedule::Ring::kNote) {
            m_waiting.insert(m_waiting.begin(), m_ring);
            Close(false);
        }
    }

   private:
    bool KeepsOpen() const override { return true; }
    float Radius() const override { return 26; }

    void Done(bool again) {
        chime::Stop();
        Close(false);
        if (onDone) {
            onDone(m_ring, again);
        }
    }
    int Buttons() const { return m_ring.kind == schedule::Ring::kNote ? 1 : 2; }
    D2D_RECT_F Button(int i) const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale, right = in.right - 14 * s, y = in.top + (Buttons() == 1 ? 46 : 28) * s + i * 36 * s;
        return {right - 92 * s, y - 14 * s, right, y + 14 * s};
    }
    void Paint(Pen& pen, Color ink, bool dark) override {
        const float s = m_scale;
        const D2D_RECT_F in = Inside();
        using Ring = schedule::Ring;
        const PCWSTR key = m_ring.kind == Ring::kReminder ? own::kReminders : m_ring.kind == Ring::kEvent ? own::kCalendar : m_ring.kind >= Ring::kNote ? own::kShell : own::kClock;
        const float size = std::round(46 * s), x = std::round(in.left + 16 * s), y = std::round(in.top + 23 * s);
        m_icons.Begin();
        m_icons.Paint(pen, OwnIcon(key), {x, y, x + size, y + size}, GlassLook::Now());
        const float left = x + size + 14 * s, right = Button(0).left - 10 * s;
        pen.Text(m_ring.title, {left, in.top + 20 * s, right, in.top + 44 * s}, 15 * s, ink, true);
        pen.Text(m_ring.text, {left, in.top + 43 * s, right, in.top + 65 * s}, 13 * s, {ink.r, ink.g, ink.b, ink.a * 0.68f});
        const PCWSTR names[2] = {m_ring.kind == Ring::kReminder ? T(L"Zrobione") : m_ring.kind == Ring::kEvent || m_ring.kind == Ring::kNote ? L"OK" : m_ring.kind == Ring::kUpdate ? T(L"Zainstaluj") : L"Stop",
                                 m_ring.kind == Ring::kTimer ? T(L"Powtórz") : m_ring.kind == Ring::kAlarm ? T(L"Drzemka") : m_ring.kind == Ring::kEvent ? T(L"Otwórz") : m_ring.kind == Ring::kUpdate ? T(L"Później") : T(L"Za 10 min")};
        for (int i = 0; i < Buttons(); i++) {
            const D2D_RECT_F r = Button(i);
            pen.Fill(r, 14 * s, i == 0 ? theme::With(theme::Accent(), i == m_hot ? 1.0f : 0.92f) : Color{ink.r, ink.g, ink.b, (dark ? 0.16f : 0.10f) + (i == m_hot ? 0.06f : 0)});
            pen.Text(names[i], r, 12.5f * s, i == 0 ? Color{1, 1, 1} : ink, false, Ui::Center);
        }
    }
    void Move(float x, float y, bool) override {
        const int hot = In(Button(0), x, y) ? 0 : Buttons() > 1 && In(Button(1), x, y) ? 1 : -1;
        if (hot != m_hot) {
            m_hot = hot;
            Repaint();
        }
    }
    void Up(float x, float y) override {
        const bool second = Buttons() > 1 && In(Button(1), x, y);
        if (In(Button(0), x, y) || second) {
            Done(second);
        }
    }
    bool OnGlass(float, float) const override { return true; }  // A click next to it doesn't close it.
    void Hidden() override { m_icons.Clear(); }

    std::vector<schedule::Ring> m_waiting;
    schedule::Ring m_ring{};
    GlassIcons m_icons;
    int m_hot = -1;
    double m_since = 0;
};
