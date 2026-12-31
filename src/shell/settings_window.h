// The settings: sections on the left, and one of them on the right. Everything
// changes at once, while it's being set.
#pragma once
#include <functional>

#include "../core/memory.h"
#include "../core/autostart.h"
#include "../core/settings.h"
#include "../core/window_buttons.h"
#include "../glass/canvas.h"
#include "look_art.h"
#include "glass_icons.h"
#include "icon_styles.h"
#include "glyphs.h"
#include "hot_corners.h"
#include "menus.h"

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

class SettingsWindow {
   public:
    enum Page { kLook, kDock, kWindows, kCursor, kWidgets, kApps, kGeneral, kPages };

    std::function<void()> onChange;
    std::function<void(MenuEntries, POINT)> openMenu;  // At a point on the screen, to the left of it.
    // While Windows moves the window, it has a message loop of its own.
    std::function<void(bool)> onModal;
    // Puts a widget at one of nine places, 0..2 from the left and the top.
    std::function<void()> onGallery, onFolder, onUpdates;

    SettingsWindow() {
        auto add = [&](Page page, int card, Row::Kind kind, PCWSTR name) -> Row& {
            Row row;
            row.kind = kind, row.name = name, row.page = page, row.card = card;
            m_rows.push_back(row);
            return m_rows.back();
        };
        auto toggle = [&](Page page, int card, PCWSTR name, bool Settings::*flag) -> Row& {
            Row& row = add(page, card, Row::Toggle, name);
            row.flag = flag;
            return row;
        };
        auto slider = [&](Page page, int card, PCWSTR name, PCWSTR unit, float Settings::*value, float lo, float hi) -> Row& {
            Row& row = add(page, card, Row::Slider, name);
            row.unit = unit, row.value = value, row.lo = lo, row.hi = hi;
            return row;
        };
        auto choice = [&](Page page, int card, PCWSTR name, int Settings::*value, const PCWSTR* names, int count) -> Row& {
            Row& row = add(page, card, Row::Choice, name);
            row.choice = value, row.names = names, row.hi = (float)count - 1;
            return row;
        };
        static const PCWSTR themes[] = {L"Auto", L"Jasny", L"Ciemny"}, languages[] = {L"Auto", L"Polski", L"English"};
        static const PCWSTR shapes[] = {L"Strzałka", L"Klasyczna", L"Kropla", L"Soczewka"};

        choice(kLook, 0, L"Motyw", &Settings::theme, themes, 3);
        add(kLook, 0, Row::Accents, L"Kolor motywu").choice = &Settings::accent;
        slider(kLook, 1, L"Przezroczystość szkła", L"%", &Settings::clearness, 0, 100);
        slider(kLook, 1, L"Załamanie szkła", L"%", &Settings::refraction, 0, 150);
        slider(kLook, 1, L"Krycie szkła w aplikacjach", L"%", &Settings::notepadGlass, 0, 100);
        toggle(kLook, 2, L"Tapeta Furtheris", &Settings::wallpaper);

        slider(kDock, 0, L"Rozmiar ikon", L" px", &Settings::size, 24, 80);
        slider(kDock, 0, L"Powiększenie", L"%", &Settings::magnify, 0, 100);
        static const PCWSTR icons[] = {L"Kolorowe", L"Ciemne", L"Przezroczyste", L"Zabarwione"};
        Row& style = add(kDock, 1, Row::Looks, L"");
        style.choice = &Settings::iconStyle, style.names = icons, style.hi = 3;
        toggle(kDock, 1, L"Ciemne ikony w ciemnym motywie", &Settings::iconDark);
        add(kDock, 1, Row::Tints, L"Kolor ikon").choice = &Settings::iconTint;
        static const PCWSTR sides[] = {L"Na dole", L"Po lewej", L"Po prawej"};
        choice(kDock, 2, L"Miejsce doku", &Settings::dockSide, sides, 3);
        toggle(kDock, 2, L"Chowaj dok automatycznie", &Settings::autoHide);
        toggle(kDock, 2, L"Przechodź na monitor, przy którym jest kursor", &Settings::followScreen);
        toggle(kDock, 2, L"Ukryj pasek zadań Windows", &Settings::hideTaskbar);
        add(kDock, 2, Row::Button, L"Dodaj folder do doku...").press = [this] { onFolder(); };

        static const PCWSTR effects[] = {L"Jak Windows", L"Wciąganie", L"Zmniejszanie"}, tabs[] = {L"Systemowe", L"Aplikacje", L"Okna"};
        choice(kWindows, 0, L"Minimalizowanie do doku", &Settings::minimize, effects, 3);
        toggle(kWindows, 0, L"Miniatury zminimalizowanych okien w doku", &Settings::minis);
        toggle(kWindows, 0, L"Okna z boku: reszta czeka przy krawędzi ekranu", &Settings::side);
        choice(kWindows, 1, L"Alt+Tab", &Settings::tabs, tabs, 3);
        toggle(kWindows, 1, L"Wszystkie okna pod Win+Tab", &Settings::overview);
        toggle(kWindows, 1, L"Historia schowka pod Win+V", &Settings::clips);
        static const PCWSTR corners[] = {L"Lewy górny róg ekranu", L"Prawy górny róg ekranu", L"Lewy dolny róg ekranu", L"Prawy dolny róg ekranu"};
        for (int i = 0; i < 4; i++) {
            add(kWindows, 2, Row::Menu, corners[i]).corner = i;
        }

        toggle(kCursor, 0, L"Szklany kursor", &Settings::cursor);
        choice(kCursor, 1, L"Kształt", &Settings::cursorStyle, shapes, 4).needs = &Settings::cursor;
        slider(kCursor, 1, L"Rozmiar", L" px", &Settings::cursorSize, 24, 160).needs = &Settings::cursor;
        slider(kCursor, 1, L"Rozmycie ruchu", L"%", &Settings::cursorBlur, 0, 100).needs = &Settings::cursor;

        add(kWidgets, 0, Row::Button, L"Dodaj widżety...").press = [this] { onGallery(); };
        toggle(kWidgets, 0, L"Wszystkie widżety pod Win+W", &Settings::gallery);

        toggle(kApps, 0, L"Własne programy zamiast programów Windows", &Settings::ownApps);
        toggle(kApps, 0, L"Pliki zamiast Eksploratora", &Settings::files);
        toggle(kApps, 0, L"Okna zapisu i wyboru plików", &Settings::dialogs);
        toggle(kApps, 0, L"Szklane komunikaty innych programów", &Settings::messages);
        toggle(kApps, 0, L"Ustawienia systemu pod Win+I", &Settings::system);
        toggle(kApps, 1, L"Szkło w Notatniku Windows", &Settings::notepad);
        toggle(kApps, 1, L"Szkło w Eksploratorze Windows", &Settings::explorer);
        toggle(kApps, 1, L"Ramki na pozostałych oknach", &Settings::frames);
        toggle(kApps, 1, L"Kółka też w Chrome, Discordzie i podobnych", &Settings::ownBars);

        choice(kGeneral, 0, L"Język", &Settings::language, languages, 3);
        add(kGeneral, 0, Row::Toggle, L"Uruchamiaj z Windowsem");
        toggle(kGeneral, 1, L"Pasek menu u góry", &Settings::menuBar);
        toggle(kGeneral, 1, L"Szklane tło paska menu", &Settings::barGlass).needs = &Settings::menuBar;
        toggle(kGeneral, 1, L"Miękkie rozmycie pod paskiem menu", &Settings::barVeil).needs = &Settings::menuBar;
        toggle(kGeneral, 1, L"Język klawiatury w pasku", &Settings::keySign).needs = &Settings::menuBar;
        toggle(kGeneral, 1, L"Pogoda w pasku", &Settings::weatherSign).needs = &Settings::menuBar;
        toggle(kGeneral, 1, L"Wyspa u góry ekranu", &Settings::island);
        static const PCWSTR shapes2[] = {L"Przy krawędzi", L"Pigułka"};
        choice(kGeneral, 1, L"Kształt wyspy", &Settings::islandShape, shapes2, 2).needs = &Settings::island;
        toggle(kGeneral, 1, L"Minutnik na wyspie", &Settings::islandTimers).needs = &Settings::island;
        toggle(kGeneral, 1, L"Powiadomienia na wyspie", &Settings::islandNotes).needs = &Settings::island;
        toggle(kGeneral, 1, L"Rozmowa z Discorda na wyspie", &Settings::islandCalls).needs = &Settings::island;
        toggle(kGeneral, 1, L"Karta AirPods, gdy otworzysz etui", &Settings::airpods);
        toggle(kGeneral, 1, L"Znaczek, gdy ktoś używa mikrofonu", &Settings::micSign).needs = &Settings::menuBar;
        toggle(kGeneral, 1, L"Ikony programów z zasobnika", &Settings::tray).needs = &Settings::menuBar;
        toggle(kGeneral, 1, L"Przypięte ikony w kolorze paska", &Settings::pinInk).needs = &Settings::tray;
        toggle(kGeneral, 2, L"Aplikacje pod klawiszem Win", &Settings::launchpad);
        toggle(kGeneral, 2, L"Powiadomienia i kalendarz pod zegarem", &Settings::notifications);
        toggle(kGeneral, 2, L"Szukanie pod Alt+Spacja", &Settings::search);
        toggle(kGeneral, 2, L"Tryb gry na pełnym ekranie", &Settings::gameMode);
        toggle(kGeneral, 2, L"Własne zrzuty ekranu i nagrywanie", &Settings::shots);
        static const PCWSTR seen[] = {L"Nigdy", L"Zrzuty", L"Zawsze"};
        choice(kGeneral, 2, L"Widoczne na zrzutach i nagraniach", &Settings::inScreenshots, seen, 3);
        toggle(kGeneral, 3, L"Sprawdzaj aktualizacje raz dziennie", &Settings::updates);
        add(kGeneral, 3, Row::Button, L"Sprawdź teraz").press = [this] { onUpdates(); };
        add(kGeneral, 4, Row::Button, L"Przywróć domyślne").press = [this] {
            g_settings = Settings();
            Changed(true);
        };
    }

    ~SettingsWindow() {
        if (m_window) {
            DestroyWindow(m_window);
        }
    }

    HWND Window() const { return m_window; }
    std::function<void()> onCreate;

    // ---- It's of glass, so the shell draws it together with the dock ----

    bool IsVisible() const { return m_window && IsWindowVisible(m_window) && !IsIconic(m_window); }
    RECT Area() const {
        RECT r{};
        if (IsVisible()) {
            GetClientRect(m_window, &r);
            MapWindowPoints(m_window, nullptr, (POINT*)&r, 2);
        }
        return r;
    }
    bool Step() const { return m_dirty && IsVisible(); }
    void Invalidate() { m_dirty = true; }
    void Lost() {
        m_surface = nullptr;
        m_canvas.Reset();
        m_paint = m_dirty = true;
    }

    HRESULT Draw(Compositor& c) {
        m_dirty = false;
        const RECT area = Area();
        const SIZE size{area.right - area.left, area.bottom - area.top};
        if (size.cx <= 0 || size.cy <= 0) {
            return S_OK;
        }
        if (!m_surface || m_surface->size.cx != size.cx || m_surface->size.cy != size.cy) {
            HRESULT hr = c.Attach(m_window, size, m_surface);
            if (FAILED(hr)) {
                return hr;
            }
        }
        if (m_paint || !m_canvas.view) {
            m_paint = false;
            m_canvas.Paint(c.Device(), (float)size.cx, (float)size.cy, [&](Pen& pen) {
                pen.t->SetDpi(96 * m_scale, 96 * m_scale);
                Paint(pen);
            });
        }
        return c.Draw(*m_surface, {area.left, area.top}, [&](ID3D11RenderTargetView* target, const RECT& at, const Backdrops& back) {
            const D2D_RECT_F whole{0, 0, (float)size.cx, (float)size.cy};
            c.painter.Begin(c.Context(), target, at, IsDark());
            Glasses(c.painter, back, whole);
            if (m_canvas.view) {
                c.painter.Picture({0, 0, m_canvas.width, m_canvas.height}, m_canvas.view.Get(), 1);
            }
            c.painter.End();
        });
    }

    bool notepadCrashed = false, notepadOlder = false;    // Older: has our part from before an update.
    bool explorerCrashed = false, explorerOlder = false;
    bool cursorCrashed = false, cursorOther = false;      // Other: the mod for Windhawk is on.
    bool searchTaken = false;                             // Another app has Alt+Space.

    void Show(int page = -1) {
        if (!m_window && !Create()) {
            return;
        }
        if (page >= 0) {
            Go(page);
        }
        m_autostart = autostart::IsOn();
        for (Row& row : m_rows) {
            row.knob = {IsOn(row) ? 1.0f : 0.0f, 0};
        }
        Measure();
        SetTimer(m_window, kSlowTimer, 2000, nullptr);
        ShowWindow(m_window, SW_SHOWNORMAL);
        if (!SetForegroundWindow(m_window)) {
            // Asked for by another program. At least it's seen.
            for (HWND after : {HWND_TOPMOST, HWND_NOTOPMOST}) {
                SetWindowPos(m_window, after, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
        }
    }

    // The clock was moved, for example.
    void Refresh() {
        if (m_window) {
            InvalidateRect(m_window, nullptr, FALSE);
        }
    }

   private:
    struct Row {
        enum Kind { Slider, Choice, Toggle, Button, Looks, Tints, Accents, Menu } kind = Toggle;
        PCWSTR name = L"", unit = L"";
        int page = 0, card = 0;
        int corner = -1;  // Of the screen.
        float Settings::*value = nullptr;
        bool Settings::*flag = nullptr;  // Null for starting with Windows, which isn't in our file.
        int Settings::*choice = nullptr;
        bool Settings::*needs = nullptr;  // Only of use when that's on.
        const PCWSTR* names = nullptr;
        std::function<void()> press;
        float lo = 0, hi = 0;
        // Where it is, when its page is shown.
        bool shown = false;
        float top = 0, bottom = 0;
        Spring knob;
    };
    static constexpr float kWidth = 760, kHeight = 716, kSide = 204, kCorner = 16;  // Of the window, and of its left part.
    static constexpr float kLeft = kSide + 26, kRight = kWidth - 26, kPad = 16;  // Of the cards, and inside of them.
    static constexpr float kRow = 44, kTrack = 190, kHead = 18, kFirst = 146;  // The card with the name of the page, and what follows.
    static constexpr UINT_PTR kSlowTimer = 1, kFastTimer = 2;

    // ---- What's where ----

    void Layout() {
        float y = kFirst - m_scroll.x;
        int card = -1;
        for (Row& row : m_rows) {
            row.shown = row.page == m_page && (row.flag != &Settings::iconDark || g_settings.iconStyle == icon_styles::kColor) &&
                        (row.choice != &Settings::iconTint || g_settings.iconStyle == icon_styles::kTinted);
            if (!row.shown) {
                continue;
            }
            if (card >= 0 && row.card != card) {
                y += 14;
            }
            card = row.card;
            row.top = y;
            y += row.kind == Row::Looks ? 12 + 104.0f * ((int)row.hi / 4 + 1) : Hint(row)[0] ? 56 : kRow;
            row.bottom = y;
        }
        m_most = std::max(0.0f, y + m_scroll.x + kHead - kHeight);
        m_scrollTo = std::clamp(m_scrollTo, 0.0f, m_most);
    }
    void ScrollTo(float to) {
        m_scrollTo = std::clamp(to, 0.0f, m_most);
        m_scrolledAt = Seconds();
        InvalidateRect(m_window, nullptr, FALSE);
    }
    // So that what was chosen with the keyboard can be seen.
    void Reveal(int i) {
        if (i >= 0 && m_rows[i].shown) {
            const Row& row = m_rows[i];
            const float up = row.top + m_scroll.x - 70, down = row.bottom + m_scroll.x + 26 - kHeight;
            ScrollTo(m_scrollTo > up ? up : m_scrollTo < down ? down : m_scrollTo);
        }
    }
    // The thin bar at the edge, if there's more than fits.
    D2D_RECT_F Bar() const {
        if (m_most <= 0) {
            return {};
        }
        const float room = kHeight - 16, length = room * kHeight / (kHeight + m_most), top = 8 + (room - length) * std::clamp(m_scroll.x / m_most, 0.0f, 1.0f);
        return {kWidth - 10, top, kWidth - 5, top + length};
    }

    // Whether it's on the same card as the row above it.
    bool Continues(size_t i) const {
        for (size_t k = i; k-- > 0;) {
            if (m_rows[k].shown) {
                return m_rows[k].card == m_rows[i].card;
            }
        }
        return false;
    }

    bool IsOn(const Row& row) const { return row.flag ? g_settings.*row.flag : row.kind == Row::Toggle && m_autostart; }
    bool IsUsable(const Row& row) const { return !row.needs || g_settings.*row.needs; }

    // Only what one has to know.
    PCWSTR Hint(const Row& row) const {
        if (row.choice == &Settings::inScreenshots && g_settings.inScreenshots == 2 && Eye::s_failed) {
            return T(L"Szkło załamuje wtedy tylko tapetę");
        }
        if (row.kind != Row::Toggle) {
            return L"";
        }
        const bool on = IsOn(row);
        return row.flag == &Settings::search && on && searchTaken         ? T(L"Skrót zajął inny program")
               : row.flag == &Settings::notepad && !on && notepadCrashed   ? T(L"Wyłączone, bo Notatnik przestał działać")
               : row.flag == &Settings::notepad && on && notepadOlder      ? T(L"Zamknij wszystkie okna Notatnika i otwórz go")
               : row.flag == &Settings::explorer && !on && explorerCrashed ? T(L"Wyłączone, bo Eksplorator przestał działać")
               : row.flag == &Settings::explorer && on && explorerOlder    ? T(L"Nowy wygląd po ponownym uruchomieniu komputera")
               : row.flag == &Settings::cursor && !on && cursorCrashed     ? T(L"Wyłączony, bo przestał działać")
               : row.flag == &Settings::cursor && on && cursorOther        ? T(L"Czeka, bo działa taki sam kursor z Windhawka")
                                                                           : L"";
    }

    static PCWSTR PageName(int page) {
        const PCWSTR names[] = {T(L"Wygląd"), T(L"Dok"), T(L"Okna"), T(L"Kursor"), T(L"Widżety"), T(L"Aplikacje"), T(L"Ogólne")};
        return names[page];
    }

    static D2D_RECT_F PageRect(int page) { return {12, 60.0f + page * 38, kSide - 12, 60.0f + page * 38 + 34}; }

    static D2D_RECT_F ChoiceButton(const Row& row, int i) {
        const float count = row.hi + 1, w = count > 3 ? 84 : row.choice == &Settings::minimize ? 96 : 78, left = kRight - kPad - count * w + i * w, y = (row.top + row.bottom) / 2;
        return {left, y - 14, left + w, y + 14};
    }
    static D2D_RECT_F LookTile(const Row& row, int i) {
        const float gap = 12, w = (kRight - kLeft - 2 * kPad - 3 * gap) / 4, left = kLeft + kPad + i % 4 * (w + gap), top = row.top + 14 + i / 4 * 104;
        return {left, top, left + w, top + 70};
    }
    static int Dots(const Row& row) { return row.kind == Row::Accents ? theme::kLookCount : clock_face::kTintCount; }
    static V2 TintDot(const Row& row, int i) {
        return {kRight - kPad - 13 - (Dots(row) - 1 - i) * 33.0f, (row.top + row.bottom) / 2};
    }
    static float TrackLeft() { return kRight - kPad - 58 - kTrack; }

    int RowAt(float x, float y) const {
        for (int i = 0; i < (int)m_rows.size(); i++) {
            if (m_rows[i].shown && x >= kLeft && x < kRight && y >= m_rows[i].top && y < m_rows[i].bottom) {
                return i;
            }
        }
        return -1;
    }
    static int PageAt(float x, float y) {
        for (int i = 0; i < kPages; i++) {
            const D2D_RECT_F r = PageRect(i);
            if (x >= r.left && x < r.right && y >= r.top - 2 && y < r.bottom + 2) {
                return i;
            }
        }
        return -1;
    }
    // Close and minimize.
    static int ButtonAt(float x, float y) {
        return y < 14 || y > 38 || x < 15 || x > 63 ? -1 : x < 39 ? 0 : 1;
    }

    // ---- The window ----

    // Smaller than usual if the screen is too low for it.
    float ScaleFor(UINT dpi, const RECT& work) const { return std::min(dpi / 96.0f, (work.bottom - work.top - 8) / kHeight); }

    static SIZE Outer(float scale, UINT dpi) {
        const LONG w = (LONG)std::ceil(kWidth * scale), h = (LONG)std::ceil(kHeight * scale);
        RECT r{0, 0, w, h};
        AdjustWindowRectExForDpi(&r, kStyle, FALSE, 0, dpi);
        return {r.right - r.left, r.bottom};  // There's no title bar.
    }

    bool Create() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1));
        wc.lpszClassName = L"FurtherisSettings";
        RegisterClassExW(&wc);

        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        HMONITOR monitor = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
        GetMonitorInfoW(monitor, &mi);
        UINT dpi = 96, ignored;
        GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &ignored);
        m_scale = ScaleFor(dpi, mi.rcWork);
        const SIZE size = Outer(m_scale, dpi);
        const int x = (mi.rcWork.left + mi.rcWork.right - size.cx) / 2;
        const int y = std::max((int)mi.rcWork.top, (int)(mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - size.cy) / 2));
        m_window = CreateWindowExW(g_testDraw ? WS_EX_LAYERED | WS_EX_APPWINDOW : WS_EX_NOREDIRECTIONBITMAP, wc.lpszClassName, T(L"Ustawienia Furtheris"), g_testDraw ? WS_POPUP | WS_MINIMIZEBOX : kStyle, x, y, size.cx, size.cy, nullptr, nullptr,
                                   wc.hInstance, this);
        if (m_window) {
            // The line that Windows draws around it would follow smaller corners.
            const COLORREF none = 0xFFFFFFFE;
            DwmSetWindowAttribute(m_window, 34, &none, sizeof(none));
            SetWindowPos(m_window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            Layout();
            ApplyTheme();
            if (onCreate) {
                onCreate();
            }
        }
        return m_window != nullptr;
    }

    // The screen has another size: all of the window stays on it.
    void Fit() {
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        RECT r;
        if (IsIconic(m_window) || !GetWindowRect(m_window, &r) || !GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &mi)) {
            return;
        }
        const UINT dpi = GetDpiForWindow(m_window);
        m_scale = ScaleFor(dpi, mi.rcWork);
        const SIZE size = Outer(m_scale, dpi);
        const LONG x = std::max(mi.rcWork.left, std::min(r.left, mi.rcWork.right - size.cx)), y = std::max(mi.rcWork.top, std::min(r.top, mi.rcWork.bottom - size.cy));
        SetWindowPos(m_window, nullptr, x, y, size.cx, size.cy, SWP_NOZORDER | SWP_NOACTIVATE);
        Layout();
        InvalidateRect(m_window, nullptr, FALSE);
    }

    void ApplyTheme() {
        BOOL dark = IsDark();
        DwmSetWindowAttribute(m_window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
        InvalidateRect(m_window, nullptr, FALSE);
    }

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
        }
        auto* self = (SettingsWindow*)GetWindowLongPtrW(window, GWLP_USERDATA);
        return self ? self->OnMessage(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }

    LRESULT OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        const float x = GET_X_LPARAM(lParam) / m_scale, y = GET_Y_LPARAM(lParam) / m_scale;
        switch (message) {
            case WM_PAINT:
                ValidateRect(window, nullptr);
                m_paint = m_dirty = true;  // It's drawn with the next frame of the shell.
                return 0;
            case WM_MOVE:
                m_dirty = true;  // Something else is behind it.
                break;
            case WM_NCACTIVATE:
                // Without redrawing a frame that isn't there.
                return DefWindowProcW(window, message, wParam, -1);
            case WM_ERASEBKGND:
                return 1;
            case WM_NCCALCSIZE:
                if (wParam) {
                    // Everything but the title bar stays like Windows has it.
                    auto& r = ((NCCALCSIZE_PARAMS*)lParam)->rgrc[0];
                    const LONG top = r.top;
                    DefWindowProcW(window, message, wParam, lParam);
                    r.top = top;
                    UINT edge = 0;
                    if (!g_testDraw && SUCCEEDED(DwmGetWindowAttribute(window, 37, &edge, sizeof(edge))) && edge < 8) {
                        r.left -= (LONG)edge, r.right += (LONG)edge, r.bottom += (LONG)edge;
                    }
                    return 0;
                }
                break;
            case WM_NCHITTEST: {
                POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ScreenToClient(window, &p);
                const float px = p.x / m_scale, py = p.y / m_scale;
                return py >= 0 && py < 52 && ButtonAt(px, py) < 0 && RowAt(px, py) < 0 && px < kWidth - 14 ? HTCAPTION : HTCLIENT;
            }
            case WM_GETMINMAXINFO:
                if (m_window) {
                    const SIZE size = Outer(m_scale, GetDpiForWindow(window));
                    auto* info = (MINMAXINFO*)lParam;
                    info->ptMinTrackSize = info->ptMaxTrackSize = {size.cx, size.cy};
                }
                return 0;
            case WM_LBUTTONDOWN: {
                m_showFocus = false;
                m_button = ButtonAt(x, y);
                const int page = PageAt(x, y), row = RowAt(x, y);
                if (const D2D_RECT_F bar = Bar(); bar.right > 0 && x >= kWidth - 14) {
                    if (y < bar.top || y > bar.bottom) {
                        ScrollTo(m_scrollTo + (y < bar.top ? -0.8f : 0.8f) * kHeight);
                    } else {
                        m_barFrom = y - bar.top;
                        SetCapture(window);
                    }
                } else if (page >= 0) {
                    m_focus = -1;
                    Go(page);
                } else if (m_button >= 0) {
                    SetCapture(window);
                } else if (row >= 0 && IsUsable(m_rows[row])) {
                    m_down = m_focus = row;
                    SetCapture(window);
                    if (m_rows[row].kind == Row::Slider) {
                        if (x < TrackLeft() - 14) {
                            m_down = -1;  // On its name.
                            ReleaseCapture();
                        } else {
                            Slide(row, x);
                        }
                    }
                }
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            }
            case WM_MOUSEMOVE: {
                if (m_down >= 0 && m_rows[m_down].kind == Row::Slider) {
                    Slide(m_down, x);
                }
                if (const D2D_RECT_F bar = Bar(); m_barFrom >= 0 && bar.right > 0) {
                    const float room = kHeight - 16 - (bar.bottom - bar.top);
                    ScrollTo((y - m_barFrom - 8) * m_most / std::max(room, 1.0f));
                    m_scroll = {m_scrollTo, 0};
                    Layout();
                }
                const int hot = PageAt(x, y), button = ButtonAt(x, y);
                if (hot != m_hot || button != m_hotButton) {
                    m_hot = hot;
                    m_hotButton = button;
                    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
                    TrackMouseEvent(&track);
                    InvalidateRect(window, nullptr, FALSE);
                }
                return 0;
            }
            case WM_MOUSELEAVE:
                m_hot = m_hotButton = -1;
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            case WM_LBUTTONUP: {
                const int pressed = m_down, button = m_button;
                ReleaseCapture();
                if (button >= 0 && button == ButtonAt(x, y)) {
                    if (button == 0) {
                        DestroyWindow(window);
                    } else {
                        ShowWindow(window, SW_MINIMIZE);
                    }
                } else if (pressed >= 0 && pressed == RowAt(x, y)) {
                    Press(pressed, x, y);
                }
                return 0;
            }
            case WM_MOUSEWHEEL:
                if (m_down < 0) {
                    ScrollTo(m_scrollTo - GET_WHEEL_DELTA_WPARAM(wParam) / 120.0f * 72);
                }
                return 0;
            case WM_CAPTURECHANGED:
                m_button = -1;
                m_barFrom = -1;
                if (m_down >= 0) {
                    m_down = -1;
                    g_settings.Save();
                    InvalidateRect(window, nullptr, FALSE);
                }
                return 0;
            case WM_TIMER:
                if (wParam == kSlowTimer) {
                    Measure();
                    Layout();
                } else {
                    InvalidateRect(window, nullptr, FALSE);
                }
                return 0;
            case WM_KEYDOWN:
                OnKey(wParam);
                return 0;
            case WM_SETTINGCHANGE:
                if (wParam == SPI_SETWORKAREA && Seconds() < m_fitUntil) {
                    Fit();  // The menu bar and the dock have their room again.
                }
                ApplyTheme();
                return 0;
            case WM_DISPLAYCHANGE:
                m_fitUntil = Seconds() + 5;
                Fit();
                return 0;
            case WM_SIZE:
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            case WM_DPICHANGED: {
                const RECT& r = *(const RECT*)lParam;
                MONITORINFO mi{};
                mi.cbSize = sizeof(mi);
                GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &mi);
                m_scale = ScaleFor(LOWORD(wParam), mi.rcWork);
                const SIZE size = Outer(m_scale, LOWORD(wParam));
                SetWindowPos(window, nullptr, r.left, r.top, size.cx, size.cy, SWP_NOZORDER | SWP_NOACTIVATE);
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            }
            case WM_ENTERSIZEMOVE:
            case WM_EXITSIZEMOVE:
                if (onModal) {
                    onModal(message == WM_ENTERSIZEMOVE);
                }
                return 0;
            case WM_DESTROY:
                m_window = nullptr;
                Lost();
                return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    // ---- What's done ----

    void Go(int page) {
        if (page != m_page) {
            m_page = page;
            m_scroll = {}, m_scrollTo = 0;
            m_down = m_focus = -1;
        }
        Layout();
        if (m_window) {
            InvalidateRect(m_window, nullptr, FALSE);
        }
    }

    void OnKey(WPARAM key) {
        const bool back = GetKeyState(VK_SHIFT) < 0;
        const int step = key == VK_LEFT || key == VK_DOWN ? -1 : key == VK_RIGHT || key == VK_UP ? 1 : 0;
        if (key == VK_ESCAPE) {
            DestroyWindow(m_window);
            return;
        }
        if (key == VK_NEXT || key == VK_PRIOR || key == VK_HOME || key == VK_END) {
            ScrollTo(key == VK_HOME ? 0 : key == VK_END ? m_most : m_scrollTo + (key == VK_NEXT ? 0.8f : -0.8f) * kHeight);
            return;
        }
        if (key == VK_TAB && GetKeyState(VK_CONTROL) < 0) {
            Go((m_page + (back ? kPages - 1 : 1)) % kPages);
        } else if (key == VK_TAB) {
            // From the sections through all rows, and around.
            const int count = (int)m_rows.size() + 1;
            do {
                m_focus = (m_focus + 1 + (back ? count - 1 : 1)) % count - 1;
            } while (m_focus >= 0 && (!m_rows[m_focus].shown || !IsUsable(m_rows[m_focus])));
            Reveal(m_focus);
        } else if (m_focus < 0) {
            if (!step) {
                return;
            }
            const int page = m_page + (key == VK_UP || key == VK_LEFT ? -1 : 1);
            Go(std::clamp(page, 0, kPages - 1));
        } else {
            const Row& row = m_rows[m_focus];
            const bool press = key == VK_SPACE || key == VK_RETURN;
            if (step && row.kind == Row::Slider) {
                Set(m_focus, g_settings.*row.value + step * (row.hi > 90 ? 5.0f : 2.0f));
                g_settings.Save();
            } else if (step && row.kind == Row::Choice) {
                g_settings.*row.choice = std::clamp(g_settings.*row.choice + step, 0, (int)row.hi);
                Changed(true);
            } else if (step && row.kind == Row::Looks) {
                g_settings.*row.choice = std::clamp(g_settings.*row.choice + step, 0, (int)row.hi);
                Changed(true);
            } else if (step && (row.kind == Row::Tints || row.kind == Row::Accents)) {
                g_settings.*row.choice = std::clamp(g_settings.*row.choice + step, 0, Dots(row) - 1);
                Changed(true);
            } else if (press && (row.kind == Row::Toggle || row.kind == Row::Button || row.kind == Row::Menu)) {
                Press(m_focus, kLeft + kPad + 10, (row.top + row.bottom) / 2);
            } else {
                return;
            }
        }
        m_showFocus = true;
        InvalidateRect(m_window, nullptr, FALSE);
    }

    void Press(int i, float x, float y) {
        const Row& row = m_rows[i];
        auto within = [&](const D2D_RECT_F& r) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; };
        if (row.kind == Row::Toggle) {
            if (row.flag) {
                g_settings.*row.flag = !(g_settings.*row.flag);
            } else {
                autostart::Set(!m_autostart);
                m_autostart = autostart::IsOn();
            }
            Changed(true);
        } else if (row.kind == Row::Choice) {
            for (int k = 0; k <= (int)row.hi; k++) {
                if (within(ChoiceButton(row, k))) {
                    g_settings.*row.choice = k;
                    Changed(true);
                }
            }
        } else if (row.kind == Row::Menu && openMenu) {
            MenuEntries entries;
            for (int k = 0; k < hot_corners::kActions; k++) {
                MenuEntry e;
                e.text = T(hot_corners::kNames[k]);
                e.checked = g_settings.corners[row.corner] == k;
                e.action = [this, corner = row.corner, k] {
                    g_settings.corners[corner] = k;
                    Changed(true);
                };
                entries.push_back(std::move(e));
                if (k == 0) {
                    entries.push_back(MenuEntry::Line());
                }
            }
            POINT at{(LONG)((kRight - kPad) * m_scale), (LONG)((row.bottom - 8) * m_scale)};
            ClientToScreen(m_window, &at);
            openMenu(std::move(entries), at);
        } else if (row.kind == Row::Looks) {
            for (int k = 0; k <= (int)row.hi; k++) {
                D2D_RECT_F r = LookTile(row, k);
                r.bottom += 28;  // And its name.
                if (within(r)) {
                    g_settings.*row.choice = k;
                    Changed(true);
                }
            }
        } else if (row.kind == Row::Tints || row.kind == Row::Accents) {
            for (int k = 0; k < Dots(row); k++) {
                if (std::fabs(x - TintDot(row, k).x) < 16.5f) {
                    g_settings.*row.choice = k;
                    Changed(true);
                }
            }
        } else if (row.kind == Row::Button && x < kLeft + kPad + 170) {  // On its text.
            const auto press = row.press;
            press();
        }
    }

    void Slide(int i, float x) {
        const Row& row = m_rows[i];
        const float part = std::clamp((x - TrackLeft()) / kTrack, 0.0f, 1.0f);
        Set(i, row.lo + part * (row.hi - row.lo));
    }

    void Set(int i, float value) {
        const Row& row = m_rows[i];
        value = std::round(std::clamp(value, row.lo, row.hi));
        if (value != g_settings.*row.value) {
            g_settings.*row.value = value;
            Changed(false);
        }
    }

    void Changed(bool save) {
        if (save) {
            g_settings.Save();
        }
        if (onChange) {
            onChange();
        }
        if (m_window) {
            SetWindowTextW(m_window, T(L"Ustawienia Furtheris"));
            Layout();
            ApplyTheme();
        }
    }

    void Measure() {
        const std::wstring text = std::wstring(L"Furtheris ") + kVersion + (g_studio ? L"" : Format(L"  ·  %d MB", (int)(memory::OfFurtheris() >> 20)));
        if (text != m_memory) {
            m_memory = text;
            InvalidateRect(m_window, nullptr, FALSE);
        }
    }

    // ---- What it looks like ----

    struct Colors {
        bool dark;
        Color accent = theme::Accent(), ring = theme::Ring();
        Color Ink(float a) const { return dark ? Color{1, 1, 1, a} : Color{0.04f, 0.05f, 0.08f, a}; }
    };

    static void PageGlyph(Pen& pen, int page, float x, float y, Color c) {
        switch (page) {
            case kLook:
                glyphs::Contrast(pen, x, y, 15, c);
                break;
            case kDock:
                pen.Stroke({x - 6.5f, y - 5, x + 6.5f, y + 5}, 2.6f, c, 1.3f);
                for (float dx : {-3.2f, 0.0f, 3.2f}) {
                    pen.Fill({x + dx - 1, y + 1.2f, x + dx + 1, y + 3.2f}, 0.6f, c);
                }
                break;
            case kWindows:
                glyphs::Overview(pen, x, y, 15, c);
                break;
            case kCursor:
                pen.Path({{x - 4.4f, y - 5.2f}, {x + 5.6f, y - 0.9f}, {x + 0.9f, y + 0.9f}, {x - 1, y + 5.6f}}, true, c, 0);
                pen.Path({{x - 4.4f, y - 5.2f}, {x + 5.6f, y - 0.9f}, {x + 0.9f, y + 0.9f}, {x - 1, y + 5.6f}}, true, c, 1.4f);
                break;
            case kWidgets:
                pen.Arc(x, y, 5.8f, 0, 2 * glyphs::kPi, c, 1.4f);
                pen.Path({{x, y - 3.4f}, {x, y + 0.2f}, {x + 2.5f, y + 1.6f}}, false, c, 1.4f);
                break;
            case kApps:
                pen.Stroke({x - 6.2f, y - 5, x + 6.2f, y + 5}, 2.4f, c, 1.3f);
                pen.Line(x - 6, y - 1.8f, x + 6, y - 1.8f, c, 1.2f);
                break;
            default:
                glyphs::Gear(pen, x, y, 14, c);
        }
    }

    static Color PageColor(int page) {
        static const Color tiles[] = {{0.52f, 0.40f, 0.95f}, {0.22f, 0.52f, 0.96f}, {0.36f, 0.42f, 0.92f}, {0.16f, 0.66f, 0.72f},
                                      {0.98f, 0.56f, 0.22f}, {0.92f, 0.36f, 0.55f}, {0.47f, 0.50f, 0.56f}};
        return tiles[page];
    }

    // What the page is about.
    void PaintHead(Pen& pen, const Colors& c) {
        const PCWSTR about[] = {T(L"Jasny albo ciemny motyw i to, jak bardzo widać przez szkło."), T(L"Rozmiar, styl ikon i chowanie doku."),
                                T(L"Minimalizowanie, przełączanie okien i rogi ekranu."),
                                T(L"Szklana strzałka, która rozmywa się w ruchu."), T(L"To, co leży na pulpicie. Prawy przycisk na widżecie zmienia jego wygląd."),
                                T(L"Które programy Windows mają wyglądać jak reszta."), T(L"Język, start z Windowsem, pasek menu i skróty.")};
        const float x = (kLeft + kRight) / 2, y = kHead + 34 - m_scroll.x;
        const Color tile = PageColor(m_page);
        const D2D_RECT_F place{x - 23, y - 23, x + 23, y + 23};
        const GlassLook look = GlassLook::Now();
        glass_tile::Back(pen, place, look, &tile);
        D2D1_MATRIX_3X2_F was, larger{};
        pen.t->GetTransform(&was);
        const float k = 1.85f;
        larger._11 = larger._22 = k, larger._31 = x * (1 - k), larger._32 = y * (1 - k);
        pen.t->SetTransform(&larger);
        PageGlyph(pen, m_page, x, y, look.Ink(tile));
        pen.t->SetTransform(&was);
        glass_tile::Shine(pen, place, look);
        pen.Text(PageName(m_page), {kLeft, y + 22, kRight, y + 52}, 19, c.Ink(0.95f), true, Ui::Center);
        pen.Text(about[m_page], {kLeft + 10, y + 49, kRight - 10, y + 71}, 12.5f, c.Ink(0.55f), false, Ui::Center);
    }

    void PaintSide(Pen& pen, const Colors& c) {
        // The last one is there, but this window has only one size.
        for (int i = 0; i < 3; i++) {
            buttons::Paint(pen.t, i, 27 + i * buttons::kStep, 26, 1, i < 2, i < 2 && m_hotButton >= 0, m_button == i && m_hotButton == i, c.dark);
        }
        for (int i = 0; i < kPages; i++) {
            const D2D_RECT_F r = PageRect(i);
            const float y = (r.top + r.bottom) / 2;
            if (i == m_page) {
                pen.Fill(r, 8, c.Ink(c.dark ? 0.17f : 0.11f));
            } else if (i == m_hot) {
                pen.Fill(r, 8, c.Ink(0.05f));
            }
            if (m_showFocus && m_focus < 0 && i == m_page) {
                pen.Stroke({r.left + 1, r.top + 1, r.right - 1, r.bottom - 1}, 9, c.ring, 2);
            }
            const D2D_RECT_F place{r.left + 8, y - 11, r.left + 30, y + 11};
            const GlassLook look = GlassLook::Now();
            const Color color = PageColor(i);
            glass_tile::Back(pen, place, look, &color);
            PageGlyph(pen, i, r.left + 19, y, look.Ink(color));
            glass_tile::Shine(pen, place, look);
            pen.Text(PageName(i), {r.left + 40, r.top, r.right - 6, r.bottom}, 14, c.Ink(0.92f));
        }
        pen.Text(m_memory, {20, kHeight - 38, kSide - 10, kHeight - 14}, 12, c.Ink(0.42f));
    }

    // Two icons on a dock, in one of the styles.
    static void PaintIcons(Pen& pen, int style, float x, float y) {
        using namespace icon_styles;
        pen.Fill({x - 45, y - 23, x + 45, y + 23}, 13, {1, 1, 1, 0.20f});
        pen.Stroke({x - 45, y - 23, x + 45, y + 23}, 13, {1, 1, 1, 0.50f}, 1);
        const auto& own = clock_face::kTints[g_settings.iconTint];
        const Rgb tint = g_settings.iconTint ? Rgb{own.r, own.g, own.b} : WindowsColor();
        const float up = 0.95f / std::max({tint.r, tint.g, tint.b, 0.05f});
        const Color inked{std::min(1.0f, tint.r * up) * 0.8f + 0.2f, std::min(1.0f, tint.g * up) * 0.8f + 0.2f, std::min(1.0f, tint.b * up) * 0.8f + 0.2f};
        for (int i = 0; i < 2; i++) {
            const float at = x + (i ? 20.0f : -20.0f);
            const Color own2 = i ? Color{0.16f, 0.72f, 0.42f} : Color{0.20f, 0.50f, 0.96f}, night{0.11f, 0.115f, 0.13f};
            const Color tile = style == kColor ? own2 : style == kClear ? Color{1, 1, 1, 0.30f} : night;
            const Color sign = style == kDark ? Color{own2.r + 0.12f, own2.g + 0.12f, own2.b + 0.04f} : style == kTinted ? inked : Color{1, 1, 1};
            pen.Fill({at - 16, y - 16, at + 16, y + 16}, 9.5f, tile);
            pen.Stroke({at - 16, y - 16, at + 16, y + 16}, 9.5f, {1, 1, 1, style == kClear ? 0.55f : 0.16f}, 1);
            if (i) {
                music::PaintNote(pen, at - 0.5f, y + 1, 30, sign);
            } else {
                pen.Fill({at - 9, y - 8, at + 9, y + 5}, 5, sign);
                pen.Path({{at - 5, y + 3}, {at - 5, y + 10}, {at + 2, y + 4}}, true, sign, 0);
            }
        }
    }

    // A small picture of each style, on something like a wallpaper.
    void PaintLook(Pen& pen, const Colors& c, const D2D_RECT_F& r, int style, bool on) {
        look_art::Wallpaper(pen, r, 10);
        PaintIcons(pen, style, (r.left + r.right) / 2, (r.top + r.bottom) / 2);
        if (on) {
            pen.Stroke({r.left - 3, r.top - 3, r.right + 3, r.bottom + 3}, 13, c.accent, 2.2f);
        }
    }

    // Returns whether it still moves.
    bool PaintRow(Pen& pen, const Colors& c, Row& row, bool focus, float dt) {
        const float y = (row.top + row.bottom) / 2, left = kLeft + kPad, right = kRight - kPad;
        const float use = IsUsable(row) ? 1.0f : 0.38f;
        bool moves = false;
        auto ink = [&](float a) { return c.Ink(a * use); };
        const PCWSTR hint = Hint(row);
        const std::wstring name = row.name[0] ? T(row.name) : L"";
        if (hint[0]) {
            pen.Text(name, {left, y - 22, right - 60, y + 2}, 14, ink(0.92f));
            pen.Text(hint, {left, y, right - 60, y + 20}, 12, ink(0.52f));
        } else if (row.kind != Row::Button) {
            pen.Text(name, {left, row.top, right - 60, row.bottom}, 14, ink(0.92f));
        }
        const Color accent{c.accent.r, c.accent.g, c.accent.b, use};
        switch (row.kind) {
            case Row::Slider: {
                const float value = g_settings.*row.value, from = TrackLeft(), to = from + kTrack;
                const float knob = from + kTrack * std::clamp((value - row.lo) / (row.hi - row.lo), 0.0f, 1.0f);
                pen.Text(Format(L"%d", (int)value) + row.unit, {to, row.top, right, row.bottom}, 13, ink(0.55f), false, Ui::Right);
                pen.Fill({from, y - 2, to, y + 2}, 2, ink(0.15f));
                pen.Fill({from, y - 2, std::max(knob, from + 4), y + 2}, 2, accent);
                pen.Dot(knob, y + 1, 9.5f, {0, 0, 0, 0.18f});
                pen.Dot(knob, y, 9, {1, 1, 1, c.dark && use < 1 ? 0.6f : 1.0f});
                pen.Arc(knob, y, 9, 0, 2 * glyphs::kPi, {0, 0, 0, 0.10f}, 1);
                if (focus) {
                    pen.Arc(knob, y, 12, 0, 2 * glyphs::kPi, c.ring, 2);
                }
                break;
            }
            case Row::Choice: {
                const D2D_RECT_F a = ChoiceButton(row, 0), b = ChoiceButton(row, (int)row.hi);
                pen.Fill({a.left, a.top, b.right, b.bottom}, 9, ink(0.075f));
                for (int k = 0; k <= (int)row.hi; k++) {
                    const D2D_RECT_F r = ChoiceButton(row, k);
                    const bool on = g_settings.*row.choice == k;
                    if (on) {
                        pen.Fill({r.left + 2, r.top + 3, r.right - 2, r.bottom - 1}, 7, {0, 0, 0, 0.10f});
                        pen.Fill({r.left + 2, r.top + 2, r.right - 2, r.bottom - 2}, 7, c.dark ? Color{1, 1, 1, 0.20f * use} : Color{1, 1, 1});
                    }
                    pen.Text(T(row.names[k]), r, 13, ink(on ? 0.95f : 0.66f), false, Ui::Center);
                }
                if (focus) {
                    pen.Stroke({a.left - 3, a.top - 3, b.right + 3, b.bottom + 3}, 11, c.ring, 2);
                }
                break;
            }
            case Row::Menu: {
                pen.Text(T(hot_corners::kNames[g_settings.corners[row.corner]]), {left + 160, row.top, right - 18, row.bottom}, 13, ink(0.60f), false, Ui::Right);
                pen.Path({{right - 11, y - 1.5f}, {right - 7, y + 2.5f}, {right - 3, y - 1.5f}}, false, ink(0.50f), 1.4f);
                if (focus) {
                    pen.Stroke({kLeft + 5, row.top + 4, kRight - 5, row.bottom - 4}, 10, c.ring, 2);
                }
                break;
            }
            case Row::Toggle: {
                const float target = IsOn(row) ? 1.0f : 0.0f;
                if (row.knob.IsAt(target, 0.01f)) {
                    row.knob = {target, 0};
                } else {
                    row.knob.Step(target, 520, 42, dt);
                    moves = true;
                }
                const float k = std::clamp(row.knob.x, 0.0f, 1.0f);
                const D2D_RECT_F track{right - 40, y - 9.5f, right, y + 9.5f};
                glyphs::Switch(pen, right, y, k, 1, ink(c.dark ? 0.22f : 0.15f), c.accent, c.dark, use);
                if (focus) {
                    pen.Stroke({track.left - 3, track.top - 3, track.right + 3, track.bottom + 3}, 12.5f, c.ring, 2);
                }
                break;
            }
            case Row::Looks:
                for (int k = 0; k <= (int)row.hi; k++) {
                    const D2D_RECT_F r = LookTile(row, k);
                    const bool on = g_settings.*row.choice == k;
                    PaintLook(pen, c, r, k, on && use == 1);
                    if (use < 1) {
                        pen.Fill(r, 10, c.dark ? Color{0.10f, 0.13f, 0.18f, 0.62f} : Color{1, 1, 1, 0.62f});
                    }
                    pen.Text(T(row.names[k]), {r.left, r.bottom + 6, r.right, r.bottom + 26}, 12.5f, ink(on ? 0.95f : 0.60f), false, Ui::Center);
                }
                if (focus) {
                    pen.Stroke({kLeft + 5, row.top + 5, kRight - 5, row.bottom - 3}, 12, c.ring, 2);
                }
                break;
            case Row::Tints:
                for (int k = 0; k < clock_face::kTintCount; k++) {
                    const clock_face::Tint& tint = clock_face::kTints[k];
                    const V2 at = TintDot(row, k);
                    if (k == 0) {
                        // Clear glass.
                        pen.Dot(at.x, at.y, 10.5f, ink(0.08f));
                        pen.Line(at.x - 5, at.y + 5, at.x + 5, at.y - 5, ink(0.45f), 1.4f);
                    } else {
                        pen.Dot(at.x, at.y, 10.5f, {tint.r, tint.g, tint.b, use});
                    }
                    pen.Arc(at.x, at.y, 10.5f, 0, 2 * glyphs::kPi, ink(0.22f), 1);
                    if (g_settings.*row.choice == k) {
                        pen.Arc(at.x, at.y, 14, 0, 2 * glyphs::kPi, focus ? c.ring : accent, 2.2f);
                    }
                }
                break;
            case Row::Accents:
                pen.Text(T(theme::Now().name), {left + 120, row.top, TintDot(row, 0).x - 24, row.bottom}, 13, ink(0.55f), false, Ui::Right);
                for (int k = 0; k < theme::kLookCount; k++) {
                    const V2 at = TintDot(row, k);
                    pen.Dot(at.x, at.y, 10.5f, theme::kLooks[k].accent);
                    pen.Arc(at.x, at.y, 10.5f, 0, 2 * glyphs::kPi, ink(0.22f), 1);
                    if (g_settings.accent == k) {
                        pen.Arc(at.x, at.y, 14, 0, 2 * glyphs::kPi, focus ? c.ring : accent, 2.2f);
                    }
                }
                break;
            case Row::Button:
                {
                    const Color link = c.dark ? theme::Soft() : c.accent;
                    pen.Text(name, {left, row.top, right, row.bottom}, 14, {link.r, link.g, link.b, &row == m_pressed ? 0.6f : 1.0f});
                }
                if (focus) {
                    pen.Stroke({kLeft + 3, row.top + 3, kRight - 3, row.bottom - 3}, 10, c.ring, 2);
                }
                break;
        }
        return moves;
    }

    // From its first to its last row, for each card on this page.
    std::vector<D2D_RECT_F> Cards() const {
        std::vector<D2D_RECT_F> cards{{kLeft, kHead - m_scroll.x, kRight, kFirst - 14 - m_scroll.x}};
        for (size_t i = 0; i < m_rows.size(); i++) {
            if (!m_rows[i].shown || Continues(i)) {
                continue;
            }
            float bottom = m_rows[i].bottom;
            for (const Row& row : m_rows) {
                bottom = row.shown && row.card == m_rows[i].card ? row.bottom : bottom;
            }
            cards.push_back({kLeft, m_rows[i].top, kRight, bottom});
        }
        return cards;
    }

    // Tinted glass for the window. What's on it is flat, like in our apps.
    void Glasses(GlassPainter& painter, const Backdrops& back, const D2D_RECT_F& whole) const {
        const float s = m_scale, bend = g_settings.refraction / 100, cover = g_settings.notepadGlass / 100;
        const bool dark = IsDark();
        GlassStyle glass;
        glass.radius = kCorner * s;
        glass.highlight = 0.5f;
        glass.bevel = 16 * s;
        glass.depth = 26 * s * bend;
        glass.dispersion = 0.10f * bend;
        glass.blur = 12 * s;
        glass.shadow = 0;
        const float window[2][4] = {{0.90f, 0.945f, 1.0f, 0.34f + 0.28f * cover}, {0.035f, 0.065f, 0.115f, 0.36f + 0.28f * cover}};
        std::copy(window[dark], window[dark] + 4, glass.tint);
        painter.Glass(whole, glass, back.soft, 0, 1);

        const float ink = 1, part = dark ? 0.085f : 0.50f, deep = dark ? 0.20f : 0.16f;
        painter.Solid({0, 0, kSide * s, whole.bottom}, 0, dark ? 0.0f : 1.0f, dark ? 0.0f : 1.0f, dark ? 0.0f : 1.0f, deep);
        const float hair = std::max(1.0f, std::floor(s));
        painter.Solid({kSide * s - hair, 0, kSide * s, whole.bottom}, 0, 0, 0, 0, dark ? 0.25f : 0.08f);
        for (const D2D_RECT_F& r : Cards()) {
            painter.Solid({r.left * s, r.top * s, r.right * s, r.bottom * s}, 13 * s, ink, ink, ink, part);
        }
        if (dark) {
            painter.Corners(whole, kCorner * s, s, {0.30f, 0.33f, 0.36f});
        } else {
            painter.Corners(whole, kCorner * s, s, {0.86f, 0.89f, 0.93f});
        }
    }

    void Paint(Pen& pen) {
        const double now = Seconds();
        const float dt = std::clamp((float)(now - m_paintedAt), 0.001f, 0.03f);
        m_paintedWas = m_paintedAt, m_paintedAt = now;
        Colors c;
        c.dark = IsDark();
        m_pressed = m_down >= 0 ? &m_rows[m_down] : nullptr;
        bool moves = false;
        if (m_scroll.x != m_scrollTo) {
            if (m_scroll.IsAt(m_scrollTo, 0.3f)) {
                m_scroll = {m_scrollTo, 0};
            } else {
                m_scroll.Step(m_scrollTo, 420, 41, std::clamp((float)(now - m_paintedWas), 0.001f, 0.12f));
                moves = true;
            }
            Layout();
        }

        PaintSide(pen, c);
        PaintHead(pen, c);
        {
            for (int i = 0; i < (int)m_rows.size(); i++) {
                Row& row = m_rows[i];
                if (!row.shown) {
                    continue;
                }
                if (Continues(i)) {
                    pen.Fill({kLeft + kPad, row.top - 0.5f, kRight - kPad, row.top + 0.5f}, 0, c.Ink(0.065f));
                }
                moves |= PaintRow(pen, c, row, m_showFocus && m_focus == i, dt);
            }
        }
        if (const D2D_RECT_F bar = Bar(); bar.right > 0) {
            pen.Fill(bar, 2.5f, c.Ink(m_barFrom >= 0 || now - m_scrolledAt < 0.8 ? 0.42f : 0.24f));
        }
        if (moves != m_moves) {
            m_moves = moves;
            if (moves) {
                SetTimer(m_window, kFastTimer, 10, nullptr);
            } else {
                KillTimer(m_window, kFastTimer);
            }
        }
    }

    static constexpr DWORD kStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX;

    HWND m_window = nullptr;
    std::wstring m_memory;
    std::vector<Row> m_rows;
    const Row* m_pressed = nullptr;
    float m_scale = 1;
    double m_fitUntil = 0;
    double m_paintedAt = 0, m_paintedWas = 0;
    bool m_showFocus = false, m_autostart = false, m_moves = false;
    Spring m_scroll;
    float m_scrollTo = 0, m_most = 0, m_barFrom = -1;  // What's above the window; where the bar was taken.
    double m_scrolledAt = 0;
    int m_page = 0, m_down = -1, m_focus = -1, m_hot = -1, m_button = -1, m_hotButton = -1;
    std::unique_ptr<Surface> m_surface;
    Canvas m_canvas;
    bool m_paint = true, m_dirty = true;
};
