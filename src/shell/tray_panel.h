// The list of icons that apps keep in the corner of the taskbar. A pin puts one in the
// menu bar, and any other app can be found and put there too.
#pragma once
#include "app_list.h"
#include "icon_styles.h"
#include "search_model.h"
#include "tray.h"

namespace tray {

// An app as an icon for the bar, with its picture in both looks.
inline Icon FromApp(std::wstring key, std::wstring launch, std::wstring name, const std::shared_ptr<IconImage>& image) {
    Icon app;
    app.key = std::move(key), app.launch = std::move(launch), app.tip = std::move(name);
    if (image) {
        const std::vector<uint32_t> pixels = image->packed ? image->packed->Unpack() : image->pixels;
        app.picture = Fit(pixels, image->size);
        if (app.picture && image->fullBleed) {
            // A whole tile gets the round corners that it has in the dock.
            for (int i = 0; i < 32 * 32; i++) {
                const float x = std::max(0.0f, std::fabs(i % 32 - 15.5f) - 8), y = std::max(0.0f, std::fabs(i / 32 - 15.5f) - 8), keep = std::clamp(8.5f - std::hypot(x, y), 0.0f, 1.0f);
                uint32_t& pixel = app.picture->pixels[i];
                uint32_t out = 0;
                for (int k = 0; k < 32; k += 8) {
                    out |= (uint32_t)std::lround((pixel >> k & 255) * keep) << k;
                }
                pixel = out;
            }
        }
        const icon_styles::Glyph white = icon_styles::Look(*image, 2);
        app.ink = Fit(white.pixels, white.size);
        if (!app.ink && app.picture) {
            app.ink = app.picture;
        }
    }
    return app;
}

}  // namespace tray

class TrayPanel : public Panel {
   public:
    tray::Host* host = nullptr;
    tray::Pins* pins = nullptr;
    std::function<void()> showTaskbar, onPins;
    std::function<const app_list::Loader&()> apps;
    std::function<void(tray::Icon&)> identify;  // Finds out how its windows are known.
    std::function<void(const tray::Icon&, bool right, POINT at)> openApp;

    void Open(float x, float y, const RECT& screen, float scale, HWND back) {
        m_hot = m_down = kNone;
        m_scale = scale;
        m_field.Set(L"");
        m_field.placeholder = T(L"Dodaj aplikację do paska");
        m_typedAt = Seconds();
        m_most = std::clamp((int)((screen.bottom - y - 8 * scale) / scale - 74 - kField) / (int)kRow, 4, kMost);
        Fill();
        const float w = kWidth * scale;
        Show(std::clamp(x - w / 2, screen.left + 10 * scale, screen.right - w - 10 * scale), y, w, High(), (kRow * kMost + 74 + kField) * scale, scale, back);
    }
    bool Escape() override {
        if (m_field.text.empty()) {
            return false;
        }
        m_field.Set(L"");
        Typed(L" ");
        return true;
    }

   protected:
    void Tick() override {
        if (!IsOpen()) {
            return;
        }
        // The icons of apps come one by one.
        if (host->Serial() != m_serial || (!m_field.text.empty() && apps().Serial() != m_appSerial && Seconds() > m_fillAt)) {
            // One that comes or goes meanwhile mustn't take the click of another.
            auto pressed = [&] { return m_down >= 0 && m_down < Count() ? m_rows[m_down].key + L"|" + m_rows[m_down].icon.launch + L"|" + NameOf(m_rows[m_down].icon) : std::wstring(); };
            const std::wstring was = pressed();
            Fill();
            if (m_down != kTaskbar && pressed() != was) {
                m_down = kNone;
            }
            Grow(High());
            Repaint();
        }
        if (const bool blink = std::fmod(Seconds() - m_typedAt, 1.06) < 0.56; blink != m_blink) {
            m_blink = blink;
            Repaint();
        }
    }
    void Hidden() override {
        m_rows.clear();
        m_made.clear();
    }
    void Paint(Pen& pen, Color ink, bool) override {
        const D2D_RECT_F in = Inside(), field = Field();
        const float s = m_scale;
        auto tone = [&](float a) { return Color{ink.r, ink.g, ink.b, a}; };
        pen.Fill(field, 10 * s, tone(0.08f));
        glyphs::Loupe(pen, field.left + 17 * s, (field.top + field.bottom) / 2, 14 * s, tone(0.6f));
        m_field.Paint(pen, {field.left + 31 * s, field.top, field.right - 10 * s, field.bottom}, 13 * s, Palette::Now(), true, m_blink);
        for (int i = 0; i < Count(); i++) {
            const tray::Icon& icon = m_rows[i].icon;
            const D2D_RECT_F r = Row(i);
            const float y = (r.top + r.bottom) / 2;
            if (i == m_hot) {
                pen.Fill(r, 9 * s, tone(i == m_down ? 0.17f : 0.10f));
            }
            if (icon.picture) {
                const tray::Picture& p = *icon.picture;
                const float half = 9 * s;
                ComPtr<ID2D1Bitmap> bitmap;
                D2D1_BITMAP_PROPERTIES props{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
                if (SUCCEEDED(pen.t->CreateBitmap({(UINT)p.width, (UINT)p.height}, p.pixels.data(), p.width * 4, &props, &bitmap))) {
                    const D2D_RECT_F to{std::round(r.left + 10 * s), std::round(y - half), std::round(r.left + 10 * s) + 2 * half, std::round(y - half) + 2 * half};
                    pen.t->DrawBitmap(bitmap.Get(), &to, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
                }
            }
            const bool pinned = IsPinned(m_rows[i]);
            if (pinned || i == m_hot) {
                const D2D_RECT_F to = PinOf(i);
                const bool hot = i == m_hot && (m_onPin || Adds(i));
                if (hot) {
                    pen.Fill(to, 7 * s, tone(0.14f));
                }
                glyphs::Pin(pen, (to.left + to.right) / 2, (to.top + to.bottom) / 2, 15 * s, tone(pinned || hot ? 0.95f : 0.45f), pinned);
            }
            pen.Text(NameOf(icon), {r.left + 38 * s, r.top, r.right - 38 * s, r.bottom - s}, 13 * s, tone(0.93f));
        }
        if (!Count()) {
            const float top = field.bottom + 8 * s;
            pen.Text(m_field.text.empty() ? T(L"Żaden program nic tu nie ma") : T(L"Nic nie znaleziono"), {in.left + 18 * s, top, in.right - 12 * s, top + kRow * s}, 13 * s, tone(0.55f));
        }
        const D2D_RECT_F last = Row(kTaskbar);
        pen.Line(in.left + 16 * s, last.top - 5 * s, in.right - 16 * s, last.top - 5 * s, tone(0.12f), 1);
        if (m_hot == kTaskbar) {
            pen.Fill(last, 9 * s, tone(0.10f));
        }
        pen.Text(T(L"Pokaż pasek zadań Windows"), {last.left + 10 * s, last.top, last.right, last.bottom - s}, 13 * s, tone(0.72f));
    }
    void Down(float x, float y) override {
        m_down = At(x, y);
        m_downPin = OnPin(m_down, x, y);
        if (In(Field(), x, y)) {
            m_field.Press(x, false);
        }
        Repaint();
    }
    void Move(float x, float y, bool) override {
        const int hot = At(x, y);
        if (const bool onPin = OnPin(hot, x, y); hot != m_hot || onPin != m_onPin) {
            m_hot = hot;
            m_onPin = onPin;
            Repaint();
        }
    }
    void Up(float x, float y) override {
        const int at = At(x, y), down = std::exchange(m_down, (int)kNone);
        Repaint();
        if (at != down || at == kNone) {
            return;
        }
        const bool onPin = OnPin(at, x, y);
        if (onPin == m_downPin) {
            onPin || Adds(at) ? Toggle(at) : Use(at, false);
        }
    }
    void Menu(float x, float y) override {
        if (const int at = At(x, y); at >= 0 && at != kTaskbar && !Adds(at)) {
            Use(at, true);
        }
    }
    void Key(WPARAM key) override {
        const int step = key == VK_DOWN ? 1 : key == VK_UP ? -1 : 0;
        if (step) {
            if (Count()) {
                m_hot = m_hot < 0 || m_hot == kTaskbar ? (step > 0 ? 0 : Count() - 1) : std::clamp(m_hot + step, 0, Count() - 1);
                Repaint();
            }
        } else if (key == VK_RETURN) {
            if (m_hot >= 0 && m_hot < Count()) {
                Adds(m_hot) ? Toggle(m_hot) : Use(m_hot, false);
            }
        } else {
            const std::wstring before = m_field.text;
            if (m_field.Key(m_window, key)) {
                Typed(before);
            }
        }
    }
    void Char(wchar_t c) override {
        const std::wstring before = m_field.text;
        if (m_field.Char(c)) {
            Typed(before);
        }
    }

   private:
    static constexpr float kWidth = 280, kRow = 34, kField = 42;
    static constexpr int kMost = 14, kFound = 8, kTaskbar = 1000, kNone = -1;
    struct Line {
        tray::Icon icon;
        std::wstring key;  // Of one from the corner.
    };

    // What was pinned and what's there, or what was searched for.
    void Fill() {
        m_serial = host->Serial();
        m_fillAt = Seconds() + 0.25;
        const std::wstring typed = search::Plain(m_field.text);
        std::vector<Line> icons;
        const std::vector<tray::Icon> all = host->Get();
        const std::vector<std::wstring> keys = tray::Pins::Keys(all);
        for (size_t i = 0; i < all.size(); i++) {
            if (typed.empty() || search::Score(search::Plain(NameOf(all[i])), typed)) {
                icons.push_back({all[i], keys[i]});
            }
        }
        m_rows.clear();
        if (typed.empty()) {
            for (const tray::Icon& icon : pins->Of({})) {
                m_rows.push_back({icon, L""});
            }
        } else {
            m_appSerial = apps().Serial();
            std::vector<std::pair<int, app_list::App>> found;
            for (auto& app : apps().Get()) {
                if (g_settings.ownApps && !app.ours && own::InsteadOf(app.id)) {
                    continue;
                }
                if (const int score = search::Score(app.plain, typed)) {
                    found.push_back({score - (app.tool ? 10 : 0), std::move(app)});
                }
            }
            std::stable_sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.first > b.first; });
            for (size_t i = 0; i < found.size() && i < kFound; i++) {
                const app_list::App& app = found[i].second;
                tray::Icon& made = m_made[app.id];
                if (!made.picture) {
                    made = tray::FromApp(L"", app.ours ? app.id : L"shell:AppsFolder\\" + app.id, app.name, app.icon);
                }
                m_rows.push_back({made, L""});
            }
        }
        m_rows.insert(m_rows.end(), icons.begin(), icons.end());
        if (m_hot >= Count() && m_hot != kTaskbar) {
            m_hot = kNone;
        }
    }
    void Typed(const std::wstring& before) {
        m_typedAt = Seconds();
        if (m_field.text != before) {
            m_hot = kNone;
            Fill();
            m_hot = m_field.text.empty() || !Count() ? (int)kNone : 0;
            m_onPin = false;
            Grow(High());
        }
        Repaint();
    }

    // What's found is there to be put in the bar, not to be opened.
    bool Adds(int i) const { return i >= 0 && i < Count() && m_rows[i].icon.IsApp() && !m_field.text.empty(); }
    bool IsPinned(const Line& line) const { return line.icon.IsApp() ? pins->AppLike(line.icon) != nullptr : pins->Has(line.key); }
    void Toggle(int i) {
        if (m_rows[i].icon.IsApp()) {
            tray::Icon app = m_rows[i].icon;
            if (!pins->AppLike(app)) {
                identify(app);
            }
            pins->ToggleApp(app);
        } else {
            pins->Toggle(m_rows[i].key);
        }
        onPins();
        if (m_field.text.empty()) {
            Fill();
            Grow(High());
        }
        Repaint();
    }

    int Count() const { return std::min((int)m_rows.size(), m_most); }
    float High() const { return (std::max(1, Count()) * kRow + 16 + 9 + kRow + kField) * m_scale; }
    D2D_RECT_F Field() const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale;
        return {in.left + 10 * s, in.top + 10 * s, in.right - 10 * s, in.top + kField * s};
    }
    D2D_RECT_F Row(int i) const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale, y = in.top + (8 + kField) * s + (i == kTaskbar ? std::max(1, Count()) * kRow + 9 : i * kRow) * s;
        return {in.left + 8 * s, y, in.right - 8 * s, y + kRow * s};
    }
    D2D_RECT_F PinOf(int i) const {
        const D2D_RECT_F r = Row(i);
        const float s = m_scale;
        return {r.right - 32 * s, r.top + 4 * s, r.right - 5 * s, r.bottom - 4 * s};
    }
    bool OnPin(int i, float x, float y) const { return i >= 0 && i < Count() && x >= PinOf(i).left && y >= Row(i).top && y < Row(i).bottom; }
    int At(float x, float y) const {
        for (int i = 0; i < Count(); i++) {
            if (In(Row(i), x, y)) {
                return i;
            }
        }
        return In(Row(kTaskbar), x, y) ? kTaskbar : kNone;
    }
    static std::wstring NameOf(const tray::Icon& icon) {
        std::wstring name = icon.tip.substr(0, icon.tip.find_first_of(L"\r\n"));
        if (name.empty()) {
            name = FileName(icon.path);
            name = name.substr(0, name.rfind(L'.'));
        }
        return name;
    }
    void Use(int i, bool right) {
        if (i == kTaskbar) {
            Close(false);
            showTaskbar();
            return;
        }
        const tray::Icon icon = m_rows[i].icon;
        POINT at;
        GetCursorPos(&at);
        Close(false);
        if (icon.IsApp()) {
            openApp(icon, right, at);
        } else if (icon.window) {
            tray::Host::Click(icon, right, at);
        }
    }

    std::vector<Line> m_rows;
    std::map<std::wstring, tray::Icon> m_made;  // Pictures of what was found.
    TextField m_field;
    double m_typedAt = 0, m_fillAt = 0;
    bool m_onPin = false, m_downPin = false, m_blink = true;
    unsigned m_serial = 0, m_appSerial = 0;
    int m_hot = kNone, m_down = kNone, m_most = kMost;
};
