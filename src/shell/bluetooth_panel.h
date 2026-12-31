// What opens from the sign of Bluetooth in the menu bar, like the one of a Mac: a
// switch, the devices, and the way to the settings. A click on a device connects it.
#pragma once
#include "airpods_card.h"

namespace glyphs {

// All of them about `s` wide, like the ones in glyphs.h.
inline void Pods(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    for (float d : {-1.0f, 1.0f}) {
        p.Dot(x + d * 4.0f * u, y - 2.8f * u, 3.1f * u, c);
        p.Line(x + d * 5.6f * u, y - 2.4f * u, x + d * 5.6f * u, y + 5.6f * u, c, 2.4f * u);
    }
}
inline void Phone(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Stroke({x - 4.2f * u, y - 7.2f * u, x + 4.2f * u, y + 7.2f * u}, 2.0f * u, c, 1.4f * u);
    p.Line(x - 1.3f * u, y - 5.0f * u, x + 1.3f * u, y - 5.0f * u, c, 1.2f * u);
}
inline void Mouse(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Stroke({x - 4.4f * u, y - 6.8f * u, x + 4.4f * u, y + 6.8f * u}, 4.4f * u, c, 1.4f * u);
    p.Line(x, y - 4.0f * u, x, y - 1.6f * u, c, 1.5f * u);
}
inline void Keys(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Stroke({x - 7.2f * u, y - 4.6f * u, x + 7.2f * u, y + 4.6f * u}, 1.8f * u, c, 1.3f * u);
    for (int i = -2; i <= 2; i++) {
        p.Dot(x + i * 2.4f * u, y - 1.6f * u, 0.72f * u, c);
    }
    p.Line(x - 3 * u, y + 1.9f * u, x + 3 * u, y + 1.9f * u, c, 1.3f * u);
}
inline void Gamepad(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Stroke({x - 7.2f * u, y - 4.2f * u, x + 7.2f * u, y + 4.2f * u}, 4.2f * u, c, 1.3f * u);
    p.Line(x - 4.8f * u, y, x - 1.8f * u, y, c, 1.2f * u);
    p.Line(x - 3.3f * u, y - 1.5f * u, x - 3.3f * u, y + 1.5f * u, c, 1.2f * u);
    p.Dot(x + 2.4f * u, y + 1.0f * u, 0.85f * u, c);
    p.Dot(x + 4.4f * u, y - 1.0f * u, 0.85f * u, c);
}
inline void Laptop(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Stroke({x - 5.4f * u, y - 5.0f * u, x + 5.4f * u, y + 2.6f * u}, 1.4f * u, c, 1.3f * u);
    p.Line(x - 7.2f * u, y + 4.8f * u, x + 7.2f * u, y + 4.8f * u, c, 1.4f * u);
}
inline void Loudspeaker(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Stroke({x - 4.6f * u, y - 7.0f * u, x + 4.6f * u, y + 7.0f * u}, 2.0f * u, c, 1.3f * u);
    p.Arc(x, y + 2.2f * u, 2.3f * u, 0, 2 * kPi, c, 1.3f * u);
    p.Dot(x, y - 3.6f * u, 1.0f * u, c);
}
inline void Watch(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Stroke({x - 4.0f * u, y - 4.4f * u, x + 4.0f * u, y + 4.4f * u}, 1.9f * u, c, 1.3f * u);
    for (float d : {-1.0f, 1.0f}) {
        p.Line(x - 2.0f * u, y + d * 6.8f * u, x + 2.0f * u, y + d * 6.8f * u, c, 1.5f * u);
    }
}
inline void Device(Pen& p, const bluetooth::Device& d, float x, float y, float s, Color c) {
    using bluetooth::Kind;
    if (d.IsPods() && airpods::HasCase(airpods::ShapeOf(d.product, d.name))) {
        Pods(p, x, y, s, c);
        return;
    }
    switch (d.kind) {
        case Kind::kHeadphones: Headphones(p, x, y, s, c, false); break;
        case Kind::kSpeaker: Loudspeaker(p, x, y, s, c); break;
        case Kind::kPhone: Phone(p, x, y, s, c); break;
        case Kind::kComputer: Laptop(p, x, y, s, c); break;
        case Kind::kMouse: Mouse(p, x, y, s, c); break;
        case Kind::kKeyboard: Keys(p, x, y, s, c); break;
        case Kind::kGamepad: Gamepad(p, x, y, s, c); break;
        case Kind::kWatch: Watch(p, x, y, s, c); break;
        default: Bluetooth(p, x, y, s, c); break;
    }
}

}  // namespace glyphs

class BluetoothPanel : public Panel {
   public:
    bluetooth::Watcher* bluetooth = nullptr;
    std::function<void()> openCard;  // The one of AirPods, for all of their batteries.

    // `x` and `y` are its top right corner.
    void Open(float x, float y, const RECT& screen, float scale, HWND back) {
        m_scale = scale;
        m_hot = m_down = kNone;
        m_first = 0;
        bluetooth->Look(true);
        Take();
        m_on = {m_state.radio == 1 ? 1.0f : 0.0f, 0};
        m_most = std::clamp((int)(((screen.bottom - y) / scale - 20 - kHead - kFoot) / kRow), 3, 10);
        const float w = kWidth * scale;
        Show(std::clamp(x - w, screen.left + 12 * scale, screen.right - w - 12 * scale), y, w, High(), (kHead + kFoot + kRow * m_most) * scale, scale, back);
    }

   private:
    static constexpr float kWidth = 306, kHead = 48, kRow = 36, kFoot = 48;
    enum { kNone = -1, kSwitch = 1000, kSettings };

    void Take() {
        m_serial = bluetooth->Serial();
        m_state = bluetooth->Get();
        m_first = std::clamp(m_first, 0, std::max(0, (int)m_state.devices.size() - m_most));
    }
    int Count() const { return m_state.radio == 1 ? std::min(m_most, (int)m_state.devices.size()) : 0; }
    const bluetooth::Device& At(int row) const { return m_state.devices[m_first + row]; }
    // A line instead of the devices.
    PCWSTR Nothing() const {
        return m_state.radio < 0 ? T(L"Ten komputer nie ma Bluetootha") : m_state.radio == 1 && m_state.devices.empty() ? T(L"Brak sparowanych urządzeń") : nullptr;
    }
    float High() const { return (kHead + kFoot + kRow * (Nothing() ? 1 : Count())) * m_scale - (Count() || Nothing() ? 0 : 6 * m_scale); }
    void Closed() override { bluetooth->Look(false); }
    void Hidden() override { m_state = {}; }

    void Tick() override {
        if (!IsOpen()) {
            return;
        }
        const double now = Seconds();
        if (bluetooth->Serial() != m_serial) {
            // Another one mustn't take the click that's going on.
            const uint64_t pressed = m_down >= 0 && m_down < Count() ? At(m_down).address : 0;
            Take();
            if (pressed && (m_down >= Count() || At(m_down).address != pressed)) {
                m_down = kNone;
            }
            Grow(High());
            Repaint();
        }
        const float on = m_state.radio == 1 ? 1.0f : 0.0f;
        if (m_on.x != on) {
            m_on.Step(on, 900, 60, (float)std::clamp(now - m_steppedAt, 0.0, 0.05));
            if (m_on.IsAt(on, 0.01f)) {
                m_on = {on, 0};
            }
            Repaint();
        }
        m_steppedAt = now;
        if (!m_state.busy.empty() && now - m_paintedAt > 0.03) {
            Repaint();
        }
    }

    D2D_RECT_F Switch() const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale;
        return {in.right - 60 * s, in.top + 12 * s, in.right - 12 * s, in.top + 38 * s};
    }
    D2D_RECT_F Row(int i) const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale, y = in.top + (kHead + i * kRow) * s;
        return {in.left + 6 * s, y, in.right - 6 * s, y + kRow * s};
    }
    D2D_RECT_F Last() const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale, bottom = in.top + High();
        return {in.left + 6 * s, bottom - 38 * s, in.right - 6 * s, bottom - 7 * s};
    }
    // Shows more about AirPods whose batteries are known.
    bool HasMore(int i) const { return i >= 0 && i < Count() && m_state.Pods() && m_state.Pods()->address == At(i).address; }
    D2D_RECT_F More(int i) const {
        const D2D_RECT_F r = Row(i);
        return {r.right - 30 * m_scale, r.top, r.right, r.bottom};
    }

    void Paint(Pen& pen, Color ink, bool dark) override {
        const float s = m_scale;
        const D2D_RECT_F in = Inside();
        m_paintedAt = Seconds();
        auto tone = [&](float a) { return Color{ink.r, ink.g, ink.b, ink.a * a}; };
        pen.Text(L"Bluetooth", {in.left + 16 * s, in.top + 11 * s, in.right - 70 * s, in.top + 38 * s}, 14.5f * s, ink, true);
        if (m_state.radio >= 0) {
            glyphs::Switch(pen, in.right - 16 * s, in.top + 25 * s, m_on.x, s, tone(dark ? 0.22f : 0.16f), theme::Accent(), dark);
        }
        if (const PCWSTR text = Nothing()) {
            const D2D_RECT_F r = Row(0);
            pen.Text(text, {r.left + 10 * s, r.top, r.right - 8 * s, r.bottom - 4 * s}, 13 * s, tone(0.55f));
        }
        for (int i = 0; i < Count(); i++) {
            const bluetooth::Device& d = At(i);
            const D2D_RECT_F r = Row(i);
            const float y = (r.top + r.bottom) / 2, x = r.left + 23 * s;
            if (i == m_hot) {
                pen.Fill({r.left, r.top + s, r.right, r.bottom - s}, 10 * s, tone(i == m_down ? 0.16f : 0.09f));
            }
            pen.Dot(x, y, 13 * s, d.connected ? theme::OnWhite() : tone(dark ? 0.16f : 0.11f));
            glyphs::Device(pen, d, x, y, 15 * s, d.connected ? Color{1, 1, 1} : tone(0.90f));
            const bool busy = m_state.busy.count(d.address), failed = m_state.failed.count(d.address), more = HasMore(i);
            float right = r.right - (more ? 30 : 12) * s;
            if (busy) {
                AirPodsCard::Spinner(pen, right - 8 * s, y, s, tone(0.70f), m_paintedAt);
                right -= 24 * s;
            } else if (const int percent = PercentOf(d); d.connected && percent >= 0) {
                glyphs::Battery(pen, right - 10 * s, y, 15 * s, tone(0.80f), percent, false);
                pen.Text(Format(L"%d%%", percent), {right - 66 * s, r.top, right - 25 * s, r.bottom - s}, 12.5f * s, tone(0.65f), false, Ui::Right);
                right -= 66 * s;
            }
            if (more) {
                const D2D_RECT_F at = More(i);
                if (i == m_hot && m_onMore) {
                    pen.Fill({at.left + 3 * s, y - 12 * s, at.right - 4 * s, y + 12 * s}, 8 * s, tone(0.12f));
                }
                glyphs::Chevron(pen, (at.left + at.right) / 2, y, 13 * s, tone(0.60f), false);
            }
            const float left = x + 23 * s;
            if (failed) {
                pen.Text(d.name, {left, y - 17 * s, right, y + 1 * s}, 13.5f * s, ink);
                pen.Text(d.IsAudio() ? T(L"Nie udało się połączyć") : T(L"Połączy się samo, gdy je włączysz"), {left, y - 1 * s, right, y + 16 * s}, 11.5f * s, tone(0.60f));
            } else {
                pen.Text(d.name, {left, r.top, right, r.bottom - s}, 13.5f * s, ink);
            }
        }
        const D2D_RECT_F last = Last();
        pen.Line(in.left + 16 * s, last.top - 5 * s, in.right - 16 * s, last.top - 5 * s, tone(0.12f), 1);
        if (m_hot == kSettings) {
            pen.Fill(last, 9 * s, tone(m_down == kSettings ? 0.16f : 0.09f));
        }
        pen.Text(T(L"Ustawienia Bluetooth..."), {last.left + 10 * s, last.top, last.right, last.bottom - s}, 13.5f * s, ink);
    }
    int PercentOf(const bluetooth::Device& d) const {
        const bluetooth::Device* pods = m_state.Pods();
        return pods && pods->address == d.address && m_state.pods.Lowest() >= 0 ? m_state.pods.Lowest() : d.battery;
    }

    int Under(float x, float y) const {
        if (m_state.radio >= 0 && In(Switch(), x, y)) {
            return kSwitch;
        }
        for (int i = 0; i < Count(); i++) {
            if (In(Row(i), x, y)) {
                return i;
            }
        }
        return In(Last(), x, y) ? kSettings : kNone;
    }
    void Move(float x, float y, bool) override {
        const int hot = Under(x, y);
        const bool onMore = HasMore(hot) && In(More(hot), x, y);
        if (hot != m_hot || onMore != m_onMore) {
            m_hot = hot, m_onMore = onMore;
            Repaint();
        }
    }
    void Down(float x, float y) override {
        m_down = Under(x, y);
        m_downMore = HasMore(m_down) && In(More(m_down), x, y);
        Repaint();
    }
    void Up(float x, float y) override {
        const int down = std::exchange(m_down, (int)kNone);
        Repaint();
        if (down != kNone && down == Under(x, y) && m_downMore == (HasMore(down) && In(More(down), x, y))) {
            Use(down, m_downMore);
        }
    }
    void Use(int what, bool more) {
        if (what == kSwitch) {
            bluetooth->Toggle();
        } else if (what == kSettings) {
            Close(false);
            windows::Open(L"ms-settings:bluetooth");
        } else if (more) {
            Close();
            openCard();
        } else if (what >= 0 && what < Count()) {
            const bluetooth::Device& d = At(what);
            if (!(d.connected && d.lowEnergy)) {
                bluetooth->Connect(d.address, !d.connected);
            }
        }
    }
    void Wheel(float, float, float steps) override {
        const int first = std::clamp(m_first - (int)std::lround(steps), 0, std::max(0, (int)m_state.devices.size() - m_most));
        if (first != m_first && m_state.radio == 1) {
            m_first = first;
            m_down = kNone;
            Repaint();
        }
    }
    void Key(WPARAM key) override {
        std::vector<int> all;
        if (m_state.radio >= 0) {
            all.push_back(kSwitch);
        }
        for (int i = 0; i < Count(); i++) {
            all.push_back(i);
        }
        all.push_back(kSettings);
        const int at = (int)(std::find(all.begin(), all.end(), m_hot) - all.begin()), count = (int)all.size();
        if (key == VK_DOWN || key == VK_UP) {
            m_hot = all[at == count ? (key == VK_DOWN ? 0 : count - 1) : (at + (key == VK_DOWN ? 1 : count - 1)) % count];
            m_onMore = false;
            Repaint();
        } else if ((key == VK_RETURN || key == VK_SPACE) && m_hot != kNone) {
            Use(m_hot, false);
        } else if (key == VK_RIGHT && HasMore(m_hot)) {
            Use(m_hot, true);
        }
    }

    bluetooth::State m_state;
    Spring m_on;
    int m_first = 0, m_most = 10, m_hot = kNone, m_down = kNone;
    bool m_onMore = false, m_downMore = false;
    unsigned m_serial = 0;
    double m_paintedAt = 0, m_steppedAt = 0;
};
