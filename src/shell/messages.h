// Messages of other apps ("Save changes?"), shown on our glass. The one of Windows
// stays where it is, out of sight, and gets the answer. Only the plain ones, that
// are nothing but text and buttons: everything else stays as it is.
#pragma once
#include <deque>

#include "../apps/system_dialog.h"
#include "glass_icons.h"
#include "panel.h"

namespace messages {

struct Button {
    HWND window = nullptr;
    int id = 0;
    std::wstring text;
    wchar_t key = 0;  // The letter that was underlined.
};
struct Message {
    HWND window = nullptr, owner = nullptr;
    std::wstring title, text, app;
    std::vector<Button> buttons;
    int first = 0, cancel = -1;  // What Enter and Esc do.
    bool icon = false;
};

// Takes the "&" out, and says which letter was after it.
inline std::wstring Plain(const std::wstring& text, wchar_t* key = nullptr) {
    std::wstring out;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == L'&' && i + 1 < text.size()) {
            i++;
            if (key && text[i] != L'&') {
                *key = (wchar_t)towupper(text[i]);
            }
        }
        out += text[i];
    }
    return out;
}

// What only MessageBox makes.
inline bool MayBe(HWND window) {
    constexpr LONG kStyle = DS_MODALFRAME | DS_NOIDLEMSG | WS_CAPTION;
    return dialogs::ClassOf(window) == L"#32770" && (GetWindowLongW(window, GWL_STYLE) & kStyle) == kStyle && !(GetWindowLongW(window, GWL_STYLE) & (WS_THICKFRAME | WS_CHILD));
}
inline bool Read(HWND window, Message& m) {
    m = {};
    m.window = window, m.owner = GetWindow(window, GW_OWNER);
    std::vector<HWND> all;
    EnumChildWindows(window, [](HWND child, LPARAM list) {
        ((std::vector<HWND>*)list)->push_back(child);
        return TRUE;
    }, (LPARAM)&all);
    if (all.empty() || all.size() > 8) {
        return false;
    }
    const int first = (int)LOWORD(dialogs::Ask(window, DM_GETDEFID));
    for (HWND w : all) {
        const std::wstring name = dialogs::ClassOf(w);
        const int id = GetDlgCtrlID(w);
        const LONG style = GetWindowLongW(w, GWL_STYLE);
        if (name == L"Button") {
            const LONG kind = style & BS_TYPEMASK;
            if ((kind != BS_PUSHBUTTON && kind != BS_DEFPUSHBUTTON) || id < 1 || id > 11 || !IsWindowEnabled(w)) {
                return false;
            }
            Button b;
            b.window = w, b.id = id;
            b.text = Plain(dialogs::TextOf(w), &b.key);
            if (kind == BS_DEFPUSHBUTTON || id == first) {
                m.first = (int)m.buttons.size();
            }
            if (id == IDCANCEL) {
                m.cancel = (int)m.buttons.size();
            }
            m.buttons.push_back(std::move(b));
        } else if (name == L"Static" && (style & SS_TYPEMASK) == SS_ICON) {
            m.icon = true;
        } else if (name == L"Static" && (id & 0xFFFF) == 0xFFFF) {
            m.text = dialogs::TextOf(w);
        } else {
            return false;
        }
    }
    if (m.buttons.size() == 1) {
        m.cancel = 0;
    }
    m.title = dialogs::TextOf(window);
    return !m.buttons.empty() && m.buttons.size() <= 4 && !m.text.empty() && m.text.size() < 1500 && std::count(m.text.begin(), m.text.end(), L'\n') < 22;
}

}  // namespace messages

class MessagePanel : public Panel {
   public:
    std::function<std::shared_ptr<IconImage>(HWND)> iconOf;
    std::atomic<bool> off = false;

    // From the thread that hears of windows. When a part of it is made, it's not
    // seen yet, and then it never is.
    void Created(HWND child) {
        if (!g_settings.messages || off) {
            return;
        }
        const std::wstring name = dialogs::ClassOf(child);
        const HWND window = name == L"Button" || name == L"Static" ? GetAncestor(child, GA_PARENT) : nullptr;
        if (window && window != GetDesktopWindow() && !IsWindowVisible(window) && !GetPropW(window, dialogs::kLeave) && !GetPropW(window, dialogs::kHidden) && messages::MayBe(window)) {
            Take(window);
        }
    }
    void Shown(HWND window) {
        if (g_settings.messages && !off && !GetPropW(window, dialogs::kLeave) && !GetPropW(window, dialogs::kHidden) && messages::MayBe(window)) {
            Take(window);
        }
    }

    // For every frame.
    void Look(const RECT& screen, float scale) {
        if (off) {
            // A game has the screen: Windows shows them there.
            {
                std::lock_guard lock(m_mutex);
                for (HWND window : m_new) {
                    Leave(window);
                }
                m_new.clear();
            }
            Stop();
            m_waiting.clear();
            Close(false);
            return;
        }
        {
            std::lock_guard lock(m_mutex);
            for (HWND window : m_new) {
                m_waiting.push_back({window, Seconds()});
            }
            m_new.clear();
        }
        if (IsOpen()) {
            if (!IsWindow(m_message.window) || !IsWindowVisible(m_message.window)) {
                Close(false);  // The app has closed it by itself.
            } else {
                Stay();
            }
        }
        for (size_t i = 0; i < m_waiting.size(); i++) {
            const Waiting one = m_waiting[i];
            const double age = Seconds() - one.since;
            if (!IsWindow(one.window) || age > 20) {
                Leave(one.window);
                m_waiting.erase(m_waiting.begin() + i--);
            } else if (IsWindowVisible(one.window) && !IsVisible()) {
                m_waiting.erase(m_waiting.begin() + i--);
                messages::Message message;
                if (messages::Read(one.window, message) && GetPropW(one.window, dialogs::kHidden)) {
                    Open(std::move(message), screen, scale);
                } else {
                    Leave(one.window);
                }
            } else if (IsWindowVisible(one.window) && age > 1.5) {
                Leave(one.window);  // Another one is open. An app must never wait for what nobody sees.
                m_waiting.erase(m_waiting.begin() + i--);
            }
        }
    }
    void Stop() {
        for (const Waiting& one : m_waiting) {
            Leave(one.window);
        }
        if (IsOpen()) {
            Leave(m_message.window);
        }
    }

   private:
    struct Waiting {
        HWND window;
        double since;
    };

    void Take(HWND window) {
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        dialogs::Hide(window);
        if (!GetPropW(window, dialogs::kHidden)) {
            return;  // An app that runs as administrator.
        }
        std::lock_guard lock(m_mutex);
        m_new.push_back(window);
    }
    static void Leave(HWND window) {
        if (IsWindow(window)) {
            SetPropW(window, dialogs::kLeave, (HANDLE)1);
            dialogs::Unhide(window);
        }
    }

    void Open(messages::Message message, const RECT& screen, float scale) {
        m_message = std::move(message);
        m_answered = false;
        m_icon = iconOf ? iconOf(m_message.owner ? m_message.owner : m_message.window) : nullptr;
        m_scale = scale;
        m_focus = m_message.first, m_hot = m_down = -1;
        m_keys = false;
        const float s = scale;
        float widest = 0;
        for (auto& b : m_message.buttons) {
            widest = std::max(widest, Ui::Width(b.text, 13.5f * s, true));
        }
        m_beside = m_message.buttons.size() == 2 && widest < 112 * s;
        const bool lot = m_message.text.size() > 220;
        const float width = (lot ? 420 : 300) * s, inner = width - 40 * s;
        m_titleHigh = std::min(High(m_message.title, 15 * s, true, inner), 60 * s);
        m_textHigh = High(m_message.text, 13 * s, false, inner);
        const float rows = m_beside ? 1.0f : (float)m_message.buttons.size();
        const float height = (m_icon ? 92 : 22) * s + m_titleHigh + 6 * s + m_textHigh + 18 * s + rows * 40 * s + 12 * s;
        if (height > screen.bottom - screen.top - 80 * s) {
            Leave(m_message.window);
            return;
        }
        // Over the window that asks.
        RECT r{};
        HWND over = m_message.owner && IsWindowVisible(m_message.owner) && !IsIconic(m_message.owner) ? m_message.owner : m_message.window;
        GetWindowRect(over, &r);
        const float x = std::clamp((r.left + r.right) / 2.0f - width / 2, screen.left + 12 * s, screen.right - width - 12 * s);
        const float y = std::clamp((r.top + r.bottom) / 2.0f - height * 0.55f, screen.top + 40 * s, screen.bottom - height - 12 * s);
        const bool front = GetForegroundWindow() == m_message.window || GetForegroundWindow() == m_message.owner;
        m_top = true;
        Show(x, y, width, height, height, s, nullptr, front);
        m_front = GetForegroundWindow();
    }
    static float High(const std::wstring& text, float size, bool bold, float width) {
        ComPtr<IDWriteTextLayout> layout;
        DWRITE_TEXT_METRICS metrics{};
        IDWriteTextFormat* font = Ui::Font(size, bold, Ui::Center, true);
        if (!font || FAILED(Ui::DWrite()->CreateTextLayout(text.c_str(), (UINT32)text.size(), font, width, 4000, &layout)) || FAILED(layout->GetMetrics(&metrics))) {
            return size * 1.4f;
        }
        return std::ceil(metrics.height);
    }
    // In front with its app, and behind the others when they are.
    void Stay() {
        const HWND front = GetForegroundWindow();
        if (front == m_front || !front) {
            return;
        }
        m_front = front;
        if (front == m_window) {
            return;
        }
        DWORD its = 0, active = 0;
        GetWindowThreadProcessId(m_message.window, &its);
        GetWindowThreadProcessId(front, &active);
        if (its == active) {
            SetWindowPos(m_window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            m_top = true;
            if (front == m_message.window) {
                SetForegroundWindow(m_window);
                SetFocus(m_window);
            }
        } else if (m_top && active != GetCurrentProcessId()) {
            m_top = false;
            SetWindowPos(m_window, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            SetWindowPos(m_window, front, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
    }

    bool KeepsOpen() const override { return true; }
    float Radius() const override { return 22; }
    bool OnGlass(float, float) const override { return true; }  // A click next to it doesn't answer.
    // However it was closed: without an answer, the one of Windows comes back.
    void Closed() override {
        if (!m_answered) {
            Leave(m_message.window);
        }
    }
    void Dismiss() override { Escape(); }
    void Hidden() override {
        m_icons.Clear();
        m_icon = nullptr;
    }

    D2D_RECT_F ButtonAt(int i) const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale, bottom = in.top + m_height - 16 * s;
        if (m_beside) {
            // What's done by Enter is on the right.
            const int column = i == m_message.first ? 1 : 0;
            const float half = (in.right - in.left - 32 * s - 8 * s) / 2, x = in.left + 16 * s + column * (half + 8 * s);
            return {x, bottom - 34 * s, x + half, bottom};
        }
        // And on top.
        const int row = i == m_message.first ? 0 : i < m_message.first ? i + 1 : i;
        const float y = bottom - ((int)m_message.buttons.size() - row) * 40 * s + 6 * s;
        return {in.left + 16 * s, y, in.right - 16 * s, y + 34 * s};
    }
    int At(float x, float y) const {
        for (int i = 0; i < (int)m_message.buttons.size(); i++) {
            if (In(ButtonAt(i), x, y)) {
                return i;
            }
        }
        return -1;
    }
    void Paint(Pen& pen, Color ink, bool dark) override {
        const D2D_RECT_F in = Inside();
        const float s = m_scale;
        float y = in.top + 20 * s;
        if (m_icon) {
            const float x = std::round((in.left + in.right) / 2 - 29 * s);
            m_icons.Begin();
            m_icons.Paint(pen, m_icon, {x, y, x + 58 * s, y + 58 * s}, GlassLook::Now());
            y += 70 * s;
        }
        Wrapped(pen, m_message.title, {in.left + 20 * s, y, in.right - 20 * s, y + m_titleHigh}, 15 * s, ink, true);
        y += m_titleHigh + 6 * s;
        Wrapped(pen, m_message.text, {in.left + 20 * s, y, in.right - 20 * s, y + m_textHigh}, 13 * s, {ink.r, ink.g, ink.b, ink.a * 0.80f}, false);
        for (int i = 0; i < (int)m_message.buttons.size(); i++) {
            const D2D_RECT_F r = ButtonAt(i);
            const bool main = i == m_message.first;
            const float more = m_down == i ? 0.10f : m_hot == i ? 0.05f : 0;
            pen.Fill(r, 17 * s, main ? Color{0.10f + more, 0.50f + more, 1.0f, 0.96f} : Color{ink.r, ink.g, ink.b, (dark ? 0.15f : 0.10f) + more});
            if (m_keys && i == m_focus) {
                pen.Stroke({r.left - 2 * s, r.top - 2 * s, r.right + 2 * s, r.bottom + 2 * s}, 19 * s, theme::With(theme::Ring(), 0.8f), 2 * s);
            }
            pen.Text(m_message.buttons[i].text, {r.left, r.top, r.right, r.bottom - s}, 13.5f * s, main ? Color{1, 1, 1} : ink, true, Ui::Center);
        }
    }
    static void Wrapped(Pen& pen, const std::wstring& text, const D2D_RECT_F& r, float size, Color c, bool bold) {
        ComPtr<IDWriteTextLayout> layout;
        IDWriteTextFormat* font = Ui::Font(size, bold, Ui::Center, true);
        if (font && SUCCEEDED(Ui::DWrite()->CreateTextLayout(text.c_str(), (UINT32)text.size(), font, r.right - r.left, r.bottom - r.top + size, &layout))) {
            layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
            pen.t->DrawTextLayout({r.left, r.top}, layout.Get(), pen.Ink(c), D2D1_DRAW_TEXT_OPTIONS_NONE);
        }
    }

    void Answer(int i) {
        if (i < 0 || i >= (int)m_message.buttons.size()) {
            return;
        }
        const messages::Message message = m_message;
        m_answered = true;
        Close(false);
        // Like a click on it. The app may go on in front after that.
        DWORD pid = 0;
        GetWindowThreadProcessId(message.window, &pid);
        AllowSetForegroundWindow(pid);
        if (message.owner) {
            SetForegroundWindow(message.owner);
        }
        PostMessageW(message.window, WM_COMMAND, MAKEWPARAM(message.buttons[i].id, BN_CLICKED), (LPARAM)message.buttons[i].window);
    }
    void Down(float x, float y) override {
        m_down = At(x, y);
        if (GetForegroundWindow() != m_window) {
            SetForegroundWindow(m_window);
        }
        Repaint();
    }
    void Move(float x, float y, bool) override {
        if (const int hot = At(x, y); hot != m_hot) {
            m_hot = hot;
            Repaint();
        }
    }
    void Up(float x, float y) override {
        const int at = At(x, y), down = std::exchange(m_down, -1);
        Repaint();
        if (at >= 0 && at == down) {
            Answer(at);
        }
    }
    void Key(WPARAM key) override {
        const int n = (int)m_message.buttons.size();
        if (key == VK_RETURN || key == VK_SPACE) {
            Answer(m_keys ? m_focus : m_message.first);
        } else if (key == VK_TAB || key == VK_LEFT || key == VK_RIGHT || key == VK_UP || key == VK_DOWN) {
            const bool back = key == VK_LEFT || key == VK_UP || (key == VK_TAB && GetKeyState(VK_SHIFT) < 0);
            m_focus = (m_focus + (back ? n - 1 : 1)) % n;
            m_keys = true;
            Repaint();
        }
    }
    void Char(wchar_t c) override {
        for (int i = 0; i < (int)m_message.buttons.size(); i++) {
            if (m_message.buttons[i].key && m_message.buttons[i].key == (wchar_t)towupper(c)) {
                Answer(i);
                return;
            }
        }
    }
    LRESULT Other(HWND window, UINT message, WPARAM wParam, LPARAM lParam) override { return DefWindowProcW(window, message, wParam, lParam); }

   public:
    // Esc, which closes other panels.
    bool Escape() override {
        if (m_message.cancel >= 0) {
            Answer(m_message.cancel);
        }
        return true;
    }

   private:
    std::mutex m_mutex;
    std::vector<HWND> m_new;
    std::vector<Waiting> m_waiting;
    messages::Message m_message;
    std::shared_ptr<IconImage> m_icon;
    GlassIcons m_icons;
    HWND m_front = nullptr;
    float m_titleHigh = 0, m_textHigh = 0;
    int m_focus = 0, m_hot = -1, m_down = -1;
    bool m_answered = false;
    bool m_beside = false, m_keys = false, m_top = true;
};
