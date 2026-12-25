// A calculator: a small one, one with functions, and one for measures.
#pragma once
#include "../shell/units.h"
#include "calc_model.h"
#include "ui_app.h"

class CalculatorApp : public UiApp {
   public:
    enum Mode { kBasic, kScience, kMeasures };

    bool Start(const std::wstring&) {
        if (!Create(L"FurtherisCalculator", T(L"Kalkulator"), 272, 446, L"Furtheris.Calculator")) {
            return false;
        }
        Begin();
        m_from.Set(L"1");
        return true;
    }
    void Again(const std::wstring&) { ToFront(); }

   private:
    enum Id { kMode = 1, kList, kField, kFromUnit, kToUnit, kSwap, kKeys = 20, kHistory = 100, kKinds = 300 };
    static constexpr Color kOrange{1.0f, 0.60f, 0.12f};

    V2 LeastSize() const override { return {m_mode == kScience ? 520.0f : 232.0f, 380}; }
    float BarHeight() const override { return 44; }

    // With the point of the language.
    static std::wstring Shown(const std::wstring& text) {
        std::wstring s = calc::Grouped(text);
        if (!IsPolish()) {
            std::replace(s.begin(), s.end(), L',', L'.');
        }
        return s;
    }

    void SetMode(Mode mode) {
        m_mode = mode;
        m_list = false;
        RECT r;
        GetWindowRect(m_window, &r);
        const int w = (int)((mode == kScience ? 560 : mode == kMeasures ? 340 : 272) * m_scale), h = (int)((mode == kScience ? 420 : 446) * m_scale);
        if (!IsZoomed(m_window)) {
            SetWindowPos(m_window, nullptr, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER);
        }
        Focus(mode == kMeasures ? &m_from : nullptr);
        Invalidate();
    }

    Palette Colors() const override {
        Palette p = Palette::Now();
        p.back = p.dark ? Color{0.125f, 0.127f, 0.135f} : Color{0.945f, 0.948f, 0.955f};
        p.bar = p.back;
        return p;
    }

    void Top(Pen& pen, const Palette& c, float w) override {
        const float s = m_scale, y = m_barHeight / 2;
        RoundButton(pen, c, w - 24 * s, y, 28 * s, kMode, [&](float x, float y0, Color ink) {
            for (int i = -1; i <= 1; i++) {
                pen.Dot(x + i * 5 * s, y0, 1.7f * s, ink);
            }
        }, [this, w] { Modes(w); });
        if (m_mode != kMeasures) {
            RoundButton(pen, c, w - 56 * s, y, 28 * s, kList, [&](float x, float y0, Color ink) {
                pen.Arc(x, y0, 6.4f * s, 0, 2 * glyphs::kPi, ink, 1.4f * s);
                pen.Path({{x, y0 - 3.4f * s}, {x, y0}, {x + 2.6f * s, y0 + 1.6f * s}}, false, ink, 1.4f * s);
            }, [this] { m_list = !m_list, m_scrollTo = 0, Invalidate(); }, m_list);
        }
    }
    void Modes(float w) {
        MenuEntries entries;
        const PCWSTR names[] = {T(L"Podstawowy"), T(L"Naukowy"), T(L"Przelicznik")};
        for (int i = 0; i < 3; i++) {
            MenuEntry e;
            e.text = names[i], e.checked = m_mode == i, e.hint = Format(L"Ctrl+%d", i + 1);
            e.action = [this, i] { SetMode((Mode)i); };
            entries.push_back(std::move(e));
        }
        OpenMenu(std::move(entries), w - 10 * m_scale, m_barHeight - 2 * m_scale, Ui::Right);
    }

    void Page(Pen& pen, const Palette& c, float w, float h) override {
        m_full = 0;
        if (m_mode == kMeasures) {
            Measures(pen, c, w, h);
            return;
        }
        const float s = m_scale, pad = 12 * s, gap = 8 * s;
        const int columns = m_mode == kScience ? 8 : 4, rows = 5;
        const float low = std::min((h - m_barHeight - 96 * s - pad) / rows, 62 * s), kh = std::max(30 * s, low - gap), kw = (w - 2 * pad - gap * (columns - 1)) / columns;
        const float keys = h - pad - rows * (kh + gap) + gap;
        if (m_list) {
            Past(pen, c, w, h);
            return;
        }
        // What's typed gets smaller, so that all of it can be seen.
        const std::wstring text = Shown(m_model.text), over = m_model.result ? Shown(m_model.before) + L" =" : m_model.Preview().empty() ? L"" : L"= " + Shown(m_model.Preview());
        float size = std::min(52 * s, (keys - m_barHeight) * 0.46f);
        if (const float wide = Ui::Width(text, size); wide > w - 2 * pad - 8 * s) {
            size = std::max(15 * s, size * (w - 2 * pad - 8 * s) / wide);
        }
        pen.Text(over, {pad, m_barHeight, w - pad - 4 * s, m_barHeight + 26 * s}, 15 * s, c.Ink(0.50f), false, Ui::Right);
        pen.Text(m_model.wrong ? T(L"Błąd") : text, {pad, m_barHeight + 20 * s, w - pad - 4 * s, keys - 6 * s}, m_model.wrong ? 34 * s : size, c.Ink(0.96f), false, Ui::Right);

        static const PCWSTR basic[5][4] = {{L"C", L"±", L"%", L"÷"}, {L"7", L"8", L"9", L"×"}, {L"4", L"5", L"6", L"−"}, {L"1", L"2", L"3", L"+"}, {L"0", L",", L"back", L"="}};
        static const PCWSTR science[5][4] = {{L"(", L")", L"deg", L"!"}, {L"sin", L"cos", L"tan", L"π"}, {L"asin", L"acos", L"atan", L"e"}, {L"ln", L"log", L"√", L"1/x"}, {L"x²", L"xʸ", L"", L""}};
        int id = kKeys;
        for (int row = 0; row < rows; row++) {
            for (int i = 0; i < columns; i++, id++) {
                const bool own = columns == 8 && i < 4;
                PCWSTR key = own ? science[row][i] : basic[row][columns == 8 ? i - 4 : i];
                if (!key[0]) {
                    continue;
                }
                const D2D_RECT_F r{pad + i * (kw + gap), keys + row * (kh + gap), pad + i * (kw + gap) + kw, keys + row * (kh + gap) + kh};
                const int column = columns == 8 ? i - 4 : i;
                const bool sign = !own && column == 3, upper = own || (row == 0 && !sign);
                const float more = IsDown(id) || (m_flash == key && Seconds() < m_flashUntil) ? 0.16f : IsHot(id) ? 0.06f : 0;
                const Color back = sign ? Color{kOrange.r, kOrange.g + more * 0.6f, kOrange.b + more} : c.dark ? Color{1, 1, 1, (upper ? 0.20f : 0.11f) + more} : upper ? Color{0, 0, 0, 0.11f + more} : Color{1, 1, 1, 1.0f - more};
                pen.Fill(r, std::min(kh, kw) / 2, back);
                const float x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
                const Color ink = sign ? Color{1, 1, 1} : c.Ink(0.95f);
                if (wcscmp(key, L"back") == 0) {
                    pen.Path({{x - 10 * s, y}, {x - 4 * s, y - 7 * s}, {x + 10 * s, y - 7 * s}, {x + 10 * s, y + 7 * s}, {x - 4 * s, y + 7 * s}}, true, ink, 1.5f * s);
                    Cross(pen, x + 2.6f * s, y, 2.8f * s, ink, 1.5f * s);
                } else {
                    const std::wstring name = wcscmp(key, L"deg") == 0 ? (calc::g_degrees ? L"deg" : L"rad") : wcscmp(key, L"C") == 0 && m_model.text != L"0" ? L"C" : wcscmp(key, L"C") == 0 ? L"AC" : wcscmp(key, L",") == 0 && !IsPolish() ? L"." : wcsncmp(key, L"a", 1) == 0 ? std::wstring(key + 1) + L"⁻¹" : key;
                    pen.Text(name, r, (sign ? 24.0f : own ? 15.0f : 20.0f) * s, ink, false, Ui::Center);
                }
                Area(r, id, [this, key] { Press(key); });
            }
        }
    }
    void Press(const std::wstring& key) {
        if (key == L"deg") {
            calc::g_degrees = !calc::g_degrees;
        } else {
            m_model.Press(key);
        }
        m_flash = key;
        m_flashUntil = Seconds() + 0.12;
        Tick(130);
        Invalidate();
    }
    void Ticked() override {
        StopTick();
        Invalidate();
    }

    void Past(Pen& pen, const Palette& c, float w, float h) {
        const float s = m_scale;
        if (m_model.history.empty()) {
            pen.Text(T(L"Tu pojawią się obliczenia"), {10 * s, m_barHeight, w - 10 * s, h - 40 * s}, 13.5f * s, c.Ink(0.5f), false, Ui::Center);
            return;
        }
        float y = m_barHeight + 4 * s - m_scroll.x;
        for (int i = 0; i < (int)m_model.history.size(); i++) {
            const D2D_RECT_F r{10 * s, y, w - 10 * s, y + 52 * s};
            if (IsHot(kHistory + i)) {
                pen.Fill(r, 10 * s, c.Ink(0.07f));
            }
            pen.Text(Shown(m_model.history[i].first), {r.left + 10 * s, y + 4 * s, r.right - 10 * s, y + 24 * s}, 12.5f * s, c.Ink(0.5f), false, Ui::Right);
            pen.Text(Shown(m_model.history[i].second), {r.left + 10 * s, y + 20 * s, r.right - 10 * s, y + 48 * s}, 19 * s, c.Ink(0.92f), false, Ui::Right);
            Area(r, kHistory + i, [this, i] {
                m_model.text = m_model.history[i].second, m_model.before = m_model.history[i].first, m_model.result = true;
                m_list = false;
                Invalidate();
            });
            y += 56 * s;
        }
        m_full = y + m_scroll.x + 10 * s;
    }

    // ---- Measures ----

    static PCWSTR KindName(int kind) {
        const PCWSTR names[] = {T(L"Długość"), T(L"Masa"), T(L"Temperatura"), T(L"Objętość"), T(L"Powierzchnia"), T(L"Prędkość"), T(L"Dane"), T(L"Czas"), T(L"Energia"), T(L"Ciśnienie"), T(L"Moc")};
        return names[kind];
    }
    void SetKind(int kind) {
        const auto& all = units::All();
        m_a = m_b = -1;
        for (int i = 0; i < (int)all.size() && m_b < 0; i++) {
            if (all[i].kind == kind) {
                m_a < 0 ? m_a = i : m_b = m_a + all[m_a].partner;
            }
        }
        Invalidate();
    }
    void Measures(Pen& pen, const Palette& c, float w, float h) {
        (void)h;
        const float s = m_scale, pad = 18 * s;
        const auto& all = units::All();
        float y = m_barHeight + 6 * s;
        // What's measured.
        const D2D_RECT_F kind{pad, y, w - pad, y + 34 * s};
        pen.Fill(kind, 17 * s, c.Ink(IsHot(kKinds) ? 0.12f : 0.07f));
        pen.Text(KindName(all[m_a].kind), kind, 14 * s, c.Ink(0.92f), true, Ui::Center);
        Area(kind, kKinds, [this, w, y, s] {
            MenuEntries entries;
            for (int i = 0; i < 11; i++) {
                MenuEntry e;
                e.text = KindName(i), e.checked = units::All()[m_a].kind == i, e.action = [this, i] { SetKind(i); };
                entries.push_back(std::move(e));
            }
            OpenMenu(std::move(entries), w / 2, y + 38 * s, Ui::Center);
        });
        y += 56 * s;
        std::wstring number = m_from.text;
        std::replace(number.begin(), number.end(), L',', L'.');
        std::erase(number, L' ');
        const double value = wcstod(number.c_str(), nullptr), base = (value + all[m_a].shift) * all[m_a].factor, out = base / all[m_b].factor - all[m_b].shift;
        for (int i = 0; i < 2; i++) {
            const D2D_RECT_F card{pad, y, w - pad, y + 96 * s};
            pen.Fill(card, 18 * s, c.dark ? Color{1, 1, 1, 0.08f} : Color{1, 1, 1});
            int& unit = i ? m_b : m_a;
            const std::wstring sign = all[unit].sign;
            const D2D_RECT_F pick{card.left + 14 * s, y + 10 * s, card.left + 14 * s + Ui::Width(sign, 14 * s) + 38 * s, y + 38 * s};
            pen.Fill(pick, 14 * s, c.Ink(IsHot(kFromUnit + i) ? 0.14f : 0.08f));
            pen.Text(sign, {pick.left + 12 * s, pick.top, pick.right, pick.bottom}, 14 * s, c.Ink(0.92f));
            pen.Path({{pick.right - 18 * s, y + 22.5f * s}, {pick.right - 14 * s, y + 26.5f * s}, {pick.right - 10 * s, y + 22.5f * s}}, false, c.Ink(0.55f), 1.4f * s);
            Area(pick, kFromUnit + i, [this, &unit, pick] {
                MenuEntries entries;
                const auto& list = units::All();
                for (int k = 0; k < (int)list.size(); k++) {
                    if (list[k].kind == list[unit].kind) {
                        MenuEntry e;
                        e.text = list[k].sign, e.checked = k == unit, e.action = [this, &unit, k] { unit = k, Invalidate(); };
                        entries.push_back(std::move(e));
                    }
                }
                OpenMenu(std::move(entries), pick.left, pick.bottom + 4 * m_scale, Ui::Left);
            });
            if (i == 0) {
                PaintField(pen, c, m_from, {card.left + 16 * s, y + 44 * s, card.right - 14 * s, y + 88 * s}, 30 * s, kField, false);
            } else {
                pen.Text(Shown(units::Number(out)), {card.left + 16 * s, y + 44 * s, card.right - 14 * s, y + 88 * s}, 30 * s, c.accent);
            }
            y += 124 * s;
        }
        RoundButton(pen, c, w / 2, y - 138 * s, 34 * s, kSwap, [&](float x, float y0, Color ink) {
            for (int k = -1; k <= 1; k += 2) {
                const float at = x + k * 4 * s;
                pen.Line(at, y0 - 6 * s, at, y0 + 6 * s, ink, 1.6f * s);
                pen.Path({{at - 3 * s, y0 + k * 3 * s}, {at, y0 + k * 6 * s}, {at + 3 * s, y0 + k * 3 * s}}, false, ink, 1.6f * s);
            }
        }, [this] { std::swap(m_a, m_b), Invalidate(); });
        m_full = 0;
    }
    void FieldChanged(TextField&) override { Invalidate(); }

    // ---- Keys ----

    void PressedKey(WPARAM key) override {
        const bool ctrl = KeyDown(VK_CONTROL);
        if (ctrl && key >= '1' && key <= '3') {
            SetMode((Mode)(key - '1'));
        } else if (m_mode == kMeasures) {
            return;
        } else if (ctrl && key == 'C') {
            SetClipboardText(m_window, m_model.text);
        } else if (ctrl && key == 'V') {
            for (wchar_t ch : GetClipboardText(m_window).substr(0, 60)) {
                Type(ch);
            }
        } else if (key == VK_RETURN) {
            Press(L"=");
        } else if (key == VK_BACK) {
            Press(L"back");
        } else if (key == VK_ESCAPE || key == VK_DELETE) {
            m_list ? (void)(m_list = false, Invalidate()) : Press(L"C");
        }
    }
    void Char(wchar_t ch) override {
        if (m_mode == kMeasures) {
            // Only numbers.
            if (iswdigit(ch) || ch == L',' || ch == L'.' || ch == L'-') {
                UiApp::Char(ch);
            }
        } else if (!KeyDown(VK_CONTROL)) {
            Type(ch);
        }
    }
    void Type(wchar_t ch) {
        const std::wstring key = ch == L'*' ? L"×" : ch == L'/' || ch == L':' ? L"÷" : ch == L'-' ? L"−" : ch == L'.' ? L"," : std::wstring(1, ch);
        if (key.find_first_of(L"0123456789,+−×÷^()%!=π") == 0) {
            m_list = false;
            Press(key);
        }
    }
    void Relabel() override { SetTitle(T(L"Kalkulator")); }

    calc::Model m_model;
    Mode m_mode = kBasic;
    bool m_list = false;
    TextField m_from;
    int m_a = 1, m_b = 8;
    std::wstring m_flash;
    double m_flashUntil = 0;
};
