// All apps on the whole screen, over the wallpaper.
#pragma once
#include "app_list.h"
#include "icon_art.h"
#include "panel.h"

class Launchpad : public Panel {
   public:
    std::function<void(const std::wstring& id)> launch;
    std::function<void(MenuEntries, POINT)> openMenu;
    std::function<void(const app_list::App&)> pin;  // To the dock.
    std::function<bool()> menuOpen;

    // Long before it's needed, as asking Windows for all apps takes a while.
    void Load() {
        m_loadedAt = Seconds();
        if (g_testDraw || g_film) {
            Pretend();
        } else {
            m_apps.Start();
        }
    }

    // `below` is how much room the dock takes.
    void Open(const RECT& screen, float below, float scale, HWND back) {
        if (IsOpen()) {
            Close();
            return;
        }
        LoadHidden();
        if (!m_loadedAt || Seconds() - m_loadedAt > 120) {
            Load();
        }
        m_scale = scale;
        m_below = below;
        m_field.Set(L"");
        m_field.placeholder = T(L"Szukaj aplikacji");
        m_page = m_hot = 0;
        m_pointed = -1;
        m_at = {};
        m_keys = false;
        m_wheel = 0;
        const float w = (float)(screen.right - screen.left), h = (float)(screen.bottom - screen.top);
        Show((float)screen.left, (float)screen.top, w, h, h, scale, back);
        Refresh();
    }

    // For who only wants to know what there is.
    const app_list::Loader& Apps() {
        if (!m_loadedAt) {
            Load();
        }
        return m_apps;
    }
    std::shared_ptr<IconImage> IconOf(const std::wstring& id) const { return m_apps.IconOf(id); }

   private:
    static constexpr float kField = 34, kTop = 96;

    // ---- What's on it ----

    void Pretend() {
        std::vector<app_list::App> apps;
        for (const own::App& one : own::All()) {
            const std::wstring key = one.key;
            if (key == own::kAll) {
                continue;
            }
            app_list::App app;
            app.name = own::NameOf(key), app.plain = search::Plain(app.name), app.id = key, app.ours = true;
            app.icon = PrepareIcon(256, 256, own::DrawIcon(key));
            apps.push_back(app);
        }
        const std::string names = ReadFileText(DataFolder() + L"\\apps.names"), icons = ReadFileText(DataFolder() + L"\\apps.icons", 1 << 28);
        constexpr size_t kIcon = 256 * 256 * 4;
        for (size_t at = 0, i = 0; at < names.size() || (names.empty() && i < 60); i++) {
            const size_t end = std::min(names.find('\n', at), names.size());
            app_list::App app;
            app.name = names.empty() ? Format(L"Aplikacja %d", (int)i + 1) : Wide(names.substr(at, end - at));
            app.plain = search::Plain(app.name), app.id = app.name;
            const size_t count = icons.size() / kIcon;
            if (count) {
                std::vector<uint32_t> pixels(256 * 256);
                memcpy(pixels.data(), icons.data() + i % count * kIcon, kIcon);
                app.icon = PrepareIcon(256, 256, std::move(pixels));
            }
            apps.push_back(app);
            at = end + 1;
        }
        m_apps.Pretend(std::move(apps));
    }

    static std::wstring HiddenFile() { return DataFolder() + L"\\apps-hidden.txt"; }
    void LoadHidden() {
        m_hidden.clear();
        const std::string text = ReadFileText(HiddenFile());
        for (size_t at = 0; at < text.size();) {
            const size_t end = std::min(text.find('\n', at), text.size());
            m_hidden.insert(Wide(text.substr(at, end - at)));
            at = end + 1;
        }
    }
    void Hide(const std::wstring& id) {
        m_hidden.insert(id);
        std::string text;
        for (auto& one : m_hidden) {
            text += Utf8(one) + "\n";
        }
        WriteFileText(HiddenFile(), text, false);
        Refresh();
    }

    void Refresh() {
        m_serial = m_apps.Serial();
        const std::wstring typed = search::Plain(m_field.text);
        struct Scored {
            int score;
            app_list::App app;
        };
        std::vector<Scored> found;
        for (auto& app : m_apps.Get()) {
            if (g_settings.ownApps && !app.ours && own::InsteadOf(app.id)) {
                continue;  // Ours is there.
            }
            if (typed.empty()) {
                if (!app.tool && !m_hidden.contains(app.id)) {
                    found.push_back({0, std::move(app)});
                }
            } else if (const int score = search::Score(app.plain, typed)) {
                found.push_back({score - (app.tool ? 10 : 0), std::move(app)});
            }
        }
        if (!typed.empty()) {
            std::stable_sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.score > b.score; });
        }
        m_shownApps.clear();
        for (auto& one : found) {
            m_shownApps.push_back(std::move(one.app));
        }
        m_hot = std::clamp(m_hot, 0, std::max(0, (int)m_shownApps.size() - 1));
        m_page = std::clamp(m_page, 0, Pages() - 1);
        Repaint();
    }

    // ---- Where everything is ----

    struct Grid {
        int columns = 7, rows = 5;
        float left = 0, top = 0, w = 0, h = 0, icon = 0;
    };
    Grid Measure() const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale, width = in.right - in.left, top = in.top + kTop * s, bottom = in.bottom - m_below - 40 * s;
        Grid g;
        const float all = std::min(width - 80 * s, std::max(width * 0.80f, std::min(width - 80 * s, 1240 * s)));
        g.columns = std::clamp((int)(all / (150 * s)), 4, 7);
        g.rows = std::clamp((int)((bottom - top) / (138 * s)), 2, 5);
        g.w = std::min(all / g.columns, 230 * s), g.h = std::min((bottom - top) / g.rows, 190 * s);
        g.left = (in.left + in.right - g.w * g.columns) / 2;
        g.top = top + (bottom - top - g.h * g.rows) / 2;
        g.icon = std::clamp(std::min(g.w * 0.56f, g.h * 0.58f), 48 * s, 104 * s);
        return g;
    }
    int PerPage() const {
        const Grid g = Measure();
        return g.columns * g.rows;
    }
    int Pages() const { return std::max(1, ((int)m_shownApps.size() + PerPage() - 1) / PerPage()); }

    // The icon of an app, while its page is somewhere on the screen.
    D2D_RECT_F IconRect(int i, const Grid& g) const {
        const int on = g.columns * g.rows, page = i / on, cell = i % on;
        const D2D_RECT_F in = Inside();
        const float x = g.left + g.w * (cell % g.columns + 0.5f) + (page - m_at.x) * (in.right - in.left);
        const float y = g.top + g.h * (cell / g.columns) + (g.h - g.icon - 30 * m_scale) / 2;
        return {std::round(x - g.icon / 2), std::round(y), std::round(x - g.icon / 2) + g.icon, std::round(y) + g.icon};
    }
    D2D_RECT_F CellRect(int i, const Grid& g) const {
        const D2D_RECT_F r = IconRect(i, g);
        return {r.left - 14 * m_scale, r.top - 10 * m_scale, r.right + 14 * m_scale, r.bottom + 32 * m_scale};
    }
    D2D_RECT_F FieldRect() const {
        const D2D_RECT_F in = Inside();
        const float x = (in.left + in.right) / 2, w = 130 * m_scale, y = in.top + 48 * m_scale;
        return {x - w, y, x + w, y + kField * m_scale};
    }
    D2D_RECT_F Dot(int page, const Grid& g) const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale, x = (in.left + in.right) / 2 + (page - (Pages() - 1) / 2.0f) * 20 * s, y = g.top + g.h * g.rows + 16 * s;
        return {x - 10 * s, y - 12 * s, x + 10 * s, y + 12 * s};
    }
    int AppAt(float x, float y) const {
        const Grid g = Measure();
        const int on = g.columns * g.rows;
        for (int i = m_page * on; i < std::min((int)m_shownApps.size(), (m_page + 1) * on); i++) {
            if (In(CellRect(i, g), x, y)) {
                return i;
            }
        }
        return -1;
    }

    // ---- How it looks ----

    // It all comes closer while it opens.
    float Zoom() const override { return 1 + 0.10f * (1 - std::clamp(Shown(), 0.0f, 1.0f)); }
    D2D_RECT_F Zoomed(const D2D_RECT_F& r) const {
        const D2D_RECT_F in = Inside();
        const float k = Zoom(), x = (in.left + in.right) / 2, y = (in.top + in.bottom) / 2;
        return {x + (r.left - x) * k, y + (r.top - y) * k, x + (r.right - x) * k, y + (r.bottom - y) * k};
    }

    void Glasses(GlassPainter& painter, const Backdrops& back, const D2D_RECT_F&, bool dark, float slide, float opacity) override {
        const float s = m_scale;
        const D2D_RECT_F in = Inside();
        // The wallpaper gets calm, and a little darker or brighter.
        GlassStyle calm;
        calm.radius = 1, calm.bevel = 1, calm.depth = 0, calm.shadow = 0, calm.highlight = 0;
        calm.blur = 30 * s;
        const float colors[2][4] = {{0.97f, 0.98f, 1.0f, 0.44f}, {0.03f, 0.035f, 0.05f, 0.46f}};
        std::copy(colors[dark], colors[dark] + 4, calm.tint);
        painter.Glass({in.left - 20 * s, in.top - 20 * s, in.right + 20 * s, in.bottom + 20 * s}, calm, back.soft, 0, opacity);

        GlassStyle field = Popup::FrostedGlass(s, dark, 1);
        field.radius = kField / 2 * s, field.corner = 2, field.bevel = 9 * s, field.depth = 14 * s * g_settings.refraction / 100;
        field.shadow = 0.16f;
        D2D_RECT_F r = Zoomed(FieldRect());
        r.top += slide, r.bottom += slide;
        painter.Glass(r, field, back.sharp, 12 * s, opacity);
    }

    void Paint(Pen& pen, Color ink, bool) override {
        const float s = m_scale;
        const Grid g = Measure();
        const D2D_RECT_F in = Inside(), field = FieldRect();
        auto faint = [&](float a) { return Color{ink.r, ink.g, ink.b, ink.a * a}; };
        glyphs::Loupe(pen, field.left + 19 * s, (field.top + field.bottom) / 2, 16 * s, faint(0.7f));
        m_field.Paint(pen, {field.left + 36 * s, field.top, field.right - 14 * s, field.bottom}, 14.5f * s, Palette::Now(), true, m_blink);
        if (m_shownApps.empty()) {
            const float y = (in.top + in.bottom) / 2;
            pen.Text(m_apps.Serial() ? T(L"Nic nie znaleziono") : T(L"Szukam aplikacji..."), {in.left, y - 20 * s, in.right, y + 20 * s}, 18 * s, faint(0.6f), false, Ui::Center);
            return;
        }
        for (int i = 0; i < (int)m_shownApps.size(); i++) {
            const D2D_RECT_F r = IconRect(i, g);
            if (r.right < in.left - g.w || r.left > in.right + g.w) {
                continue;
            }
            if ((m_keys && i == m_hot) || i == m_pointed) {
                pen.Fill(CellRect(i, g), 18 * s, faint(m_keys && i == m_hot ? 0.20f : 0.10f));
            }
            const float x = (r.left + r.right) / 2;
            pen.Text(m_shownApps[i].name, {x - g.w / 2 + 5 * s, r.bottom + 6 * s, x + g.w / 2 - 5 * s, r.bottom + 28 * s}, 13 * s, ink, false, Ui::Center);
        }
        for (int i = 0; Pages() > 1 && i < Pages(); i++) {
            const D2D_RECT_F r = Dot(i, g);
            pen.Dot((r.left + r.right) / 2, (r.top + r.bottom) / 2, 3.6f * s, faint(i == m_page ? 0.95f : 0.35f));
        }
    }

    void Prepare(Compositor& c) override {
        if (!m_art || m_artDevice != c.Device()) {
            m_artDevice = c.Device();
            m_art = std::make_unique<IconArt>(c.Device(), c.painter);
        }
        const Grid g = Measure();
        const D2D_RECT_F in = Inside();
        m_visible.clear();
        for (int i = 0; i < (int)m_shownApps.size(); i++) {
            const D2D_RECT_F r = IconRect(i, g);
            if (r.right > in.left && r.left < in.right && m_shownApps[i].icon) {
                m_visible.push_back({Zoomed(r), m_art->Get(c.Context(), m_shownApps[i].icon, icon_styles::Current()), m_shownApps[i].icon, i == m_down ? 1.0f : 0.0f});
            }
        }
    }
    void Pictures(GlassPainter&, float slide, float opacity) override {
        const auto& tint = clock_face::kTints[g_settings.iconTint];
        const IconLook look{IsDark(), g_settings.refraction / 100, icon_styles::Current(), g_settings.iconTint ? icon_styles::Rgb{tint.r, tint.g, tint.b} : icon_styles::WindowsColor()};
        for (auto& one : m_visible) {
            if (one.texture) {
                D2D_RECT_F r = one.r;
                r.top += slide, r.bottom += slide;
                m_art->Draw(r, look, m_back, *one.texture, *one.image, one.pressed, opacity);
            }
        }
    }
    void Behind(const Backdrops& back) override { m_back = back.soft; }
    void PicturesLost() override {
        m_visible.clear();
        m_art = nullptr;
    }
    void Hidden() override {
        PicturesLost();
        m_shownApps.clear();
    }

    // ---- Time, the mouse and the keyboard ----

    bool KeepsOpen() const override { return menuOpen(); }
    void Tick() override {
        const double now = Seconds();
        const float dt = std::clamp((float)(now - m_tickAt), 0.0005f, 0.05f);
        m_tickAt = now;
        if (IsOpen() && m_apps.Serial() != m_serial && now > m_refreshAt) {
            m_refreshAt = now + 0.1;  // Icons come one after another.
            Refresh();
        }
        if (!m_at.IsAt((float)m_page, 0.0006f)) {
            m_at.Step((float)m_page, 190, 26, dt);
            Repaint();
        } else if (m_at.x != m_page) {
            m_at = {(float)m_page, 0};
            Repaint();
        }
        const bool blink = std::fmod(now - m_typedAt, 1.06) < 0.53;
        if (blink != m_blink) {
            m_blink = blink;
            Repaint();
        }
    }
    void Turn(int by) {
        const int page = std::clamp(m_page + by, 0, Pages() - 1);
        if (page != m_page) {
            m_page = page;
            m_hot = page * PerPage();
            m_pointed = -1;
            Repaint();
        }
    }
    bool OnGlass(float, float) const override { return true; }
    void Down(float x, float y) override {
        m_downX = x;
        m_down = AppAt(x, y);
        if (In(FieldRect(), x, y)) {
            m_field.Press(x, false);
        }
        Repaint();
    }
    void Move(float x, float y, bool pressed) override {
        const int at = pressed ? -1 : AppAt(x, y);
        if (at != m_pointed) {
            m_pointed = at;
            m_keys = m_keys && at < 0;
            Repaint();
        }
        if (pressed && std::fabs(x - m_downX) > 60 * m_scale) {  // Pushing the page aside.
            Turn(x < m_downX ? 1 : -1);
            m_downX = x;
            m_down = -2;
        }
    }
    void Up(float x, float y) override {
        const int down = std::exchange(m_down, -1);
        const Grid g = Measure();
        for (int i = 0; i < Pages(); i++) {
            if (In(Dot(i, g), x, y)) {
                Turn(i - m_page);
                return;
            }
        }
        if (down >= 0 && down == AppAt(x, y)) {
            Choose(down);
        } else if (down == -1 && !In(FieldRect(), x, y)) {
            Close();
        }
        Repaint();
    }
    void Menu(float x, float y) override {
        const int i = AppAt(x, y);
        if (i < 0) {
            return;
        }
        const app_list::App app = m_shownApps[i];
        auto entry = [](PCWSTR text, std::function<void()> action) {
            MenuEntry e;
            e.text = text, e.action = std::move(action);
            return e;
        };
        MenuEntries entries{entry(T(L"Otwórz"), [this, id = app.id] { Choose(id); }), entry(T(L"Zostaw w doku"), [this, app] { pin(app); })};
        if (!app.ours) {
            entries.push_back(MenuEntry::Line());
            entries.push_back(entry(T(L"Ukryj tutaj"), [this, id = app.id] { Hide(id); }));
        }
        openMenu(std::move(entries), {Origin().x + (LONG)x, Origin().y + (LONG)y});
    }
    void Choose(int i) {
        if (i >= 0 && i < (int)m_shownApps.size()) {
            Choose(m_shownApps[i].id);
        }
    }
    void Choose(const std::wstring& id) {
        Close(false);
        launch(id);
    }
    void Wheel(float, float, float steps) override {
        m_wheel += steps;
        // One page for each push, also on a touchpad that sends many small ones.
        if (std::fabs(m_wheel) >= 1 && Seconds() - m_turnedAt > 0.22) {
            Turn(m_wheel < 0 ? 1 : -1);
            m_turnedAt = Seconds();
            m_wheel = 0;
        }
    }
    void Key(WPARAM key) override {
        m_typedAt = Seconds();
        const Grid g = Measure();
        const int on = g.columns * g.rows, last = (int)m_shownApps.size() - 1;
        int hot = m_hot;
        switch (key) {
            case VK_RETURN:
                Choose(m_hot);
                return;
            case VK_NEXT: Turn(1); return;
            case VK_PRIOR: Turn(-1); return;
            case VK_DOWN: hot = m_keys ? hot + g.columns : hot; break;
            case VK_UP: hot = m_keys ? hot - g.columns : hot; break;
            case VK_RIGHT: hot = m_keys ? hot + 1 : hot; break;
            case VK_LEFT: hot = m_keys ? hot - 1 : hot; break;
            default: {
                const std::wstring before = m_field.text;
                if (m_field.Key(Window(), key)) {
                    Typed(before);
                }
                return;
            }
        }
        m_keys = true;
        m_hot = std::clamp(hot, 0, std::max(0, last));
        m_page = m_hot / on;
        Repaint();
    }
    void Char(wchar_t c) override {
        const std::wstring before = m_field.text;
        if (m_field.Char(c)) {
            Typed(before);
        }
    }
    void Typed(const std::wstring& before) {
        m_typedAt = Seconds();
        if (m_field.text != before) {
            m_page = m_hot = 0;
            m_at = {};
            m_keys = !m_field.text.empty();
            Refresh();
        }
        Repaint();
    }

    struct Visible {
        D2D_RECT_F r;
        IconArt::Texture* texture;
        std::shared_ptr<IconImage> image;
        float pressed;
    };
    app_list::Loader m_apps;
    std::vector<app_list::App> m_shownApps;
    std::vector<Visible> m_visible;
    std::set<std::wstring> m_hidden;
    std::unique_ptr<IconArt> m_art;
    ID3D11Device* m_artDevice = nullptr;
    Backdrop m_back;
    TextField m_field;
    Spring m_at;  // The page that's on the screen now.
    unsigned m_serial = 0;
    int m_page = 0, m_hot = 0, m_pointed = -1, m_down = -1;
    bool m_keys = false, m_blink = true;
    float m_below = 0, m_downX = 0, m_wheel = 0;
    double m_loadedAt = 0, m_tickAt = 0, m_refreshAt = 0, m_typedAt = 0, m_turnedAt = 0;
};
