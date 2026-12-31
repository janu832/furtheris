// The bar at the top: menus of the active app on the left, the state of the PC
// on the right.
#pragma once
#include <map>

#include "island_face.h"
#include "popup.h"
#include "../shots/options.h"
#include "tray.h"
#include "weather_art.h"
#include "windows.h"

class MenuBar {
   public:
    enum Part { kTray, kMic, kWeather, kSearch, kLanguage, kSound, kNetwork, kBattery, kControls, kClock, kBluetooth, kStop, kParts };

    // Opens a menu below `x`, which is a point on the screen.
    std::function<void(MenuEntries, POINT, Ui::Align)> open;
    std::function<void()> closeMenu;
    std::function<bool()> menuOpen;
    std::function<MenuEntries()> ownMenu;
    std::function<void(const tray::Icon&, bool right, POINT at)> openPin;  // An app of the user.
    std::function<void()> showTray;
    std::function<void(POINT)> openBluetooth;  // Where its right corner goes, like that of the network.
    std::function<std::wstring(HWND)> nameOf;
    StatusWatcher* status = nullptr;

    HWND Window() const { return m_window; }
    RECT Area() const { return {m_origin.x, m_origin.y, m_origin.x + m_size.cx, m_origin.y + m_size.cy}; }
    int Height() const { return m_height; }
    // The island in the middle, which menus go around. In units of a 100% screen.
    void KeepFree(float width) {
        if (width != m_free) {
            m_free = width;
            m_layout = true;
        }
    }
    // 1 when it's on, 0 when it's off, -1 without any: then there's no sign of it.
    void SetBluetooth(int radio) {
        if (radio != m_bluetooth) {
            m_layout |= (radio < 0) != (m_bluetooth < 0);
            m_bluetooth = radio;
            m_paint = true;
        }
    }
    HWND Target() const { return m_target; }
    // Icons of apps that stay in the bar, to the left of the others.
    void SetPins(std::vector<tray::Icon> pins) {
        m_layout |= pins.size() != m_pins.size();
        // Some apps tell about their icon all the time, without another picture.
        m_paint |= !std::equal(pins.begin(), pins.end(), m_pins.begin(), m_pins.end(), [](const tray::Icon& a, const tray::Icon& b) { return a.picture == b.picture && a.ink == b.ink; });
        m_pins = std::move(pins);
    }

    bool Create() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"FurtherisMenuBar";
        RegisterClassExW(&wc);
        m_window = CreateWindowExW((g_testDraw ? 0 : WS_EX_NOREDIRECTIONBITMAP) | WS_EX_LAYERED | WS_EX_TOPMOST |
                                       WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                   wc.lpszClassName, L"Furtheris", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, this);
        if (m_window && !g_testDraw) {
            SetLayeredWindowAttributes(m_window, 0, 255, LWA_ALPHA);
        }
        return m_window != nullptr;
    }

    void Destroy() {
        m_surface = nullptr;
        if (m_window) {
            SetWindowLongPtrW(m_window, GWLP_USERDATA, 0);
            DestroyWindow(m_window);
            m_window = nullptr;
        }
    }

    void Place(const RECT& screen, float scale) {
        m_scale = scale;
        m_screen = screen;
        m_height = (int)std::round(30 * scale);
        m_origin = {screen.left, screen.top};
        m_size = {screen.right - screen.left, (LONG)(m_height + 10 * scale)};
        // The window itself is only as high as the bar, or its shadow would
        // take clicks.
        SetWindowPos(m_window, HWND_TOPMOST, m_origin.x, m_origin.y, m_size.cx, m_height, SWP_NOACTIVATE);
        m_size.cy = m_height;
        m_layout = m_dirty = true;
    }

    void Lost() {
        m_surface = nullptr;
        m_canvas.Reset();
        m_colored.Reset();
        m_pinned.Reset();
        m_paint = m_dirty = true;
    }
    void Invalidate() { m_dirty = true; }
    void Repaint() { m_paint = m_dirty = true; }
    void Relabel() {
        m_name.clear();
        m_target = nullptr;
        m_layout = true;
    }
    void Rearrange() { m_layout = true; }

    // The app that has the keyboard, checked a few times per second.
    void SetTarget(HWND window) {
        const std::wstring name = windows::IsDesktop(window) ? T(L"Pulpit") : nameOf(window);
        if (window == m_target && name == m_name) {
            return;
        }
        m_target = window;
        m_name = name;
        m_layout = true;
    }

    bool Step() {
        const Status now = status->Get();
        if (now != m_status) {
            m_layout |= (now.battery < 0) != (m_status.battery < 0) || now.microphone.empty() != m_status.microphone.empty();
            m_status = now;
            m_paint = true;
        }
        if (const double at = Seconds(); at > m_languageAt) {
            m_languageAt = at + 0.4;
            if (std::wstring language = LanguageOf(m_target); language != m_language) {
                m_language = std::move(language);
                m_layout = true;
            }
        }
        SYSTEMTIME t;
        GetLocalTime(&t);
        if (t.wMinute != m_minute) {
            m_minute = t.wMinute;
            WCHAR date[64] = L"", time[32] = L"";
            GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &t, L"ddd, d MMM", date, ARRAYSIZE(date), nullptr);
            GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &t, nullptr, time, ARRAYSIZE(time));
            m_clock = std::wstring(date) + L"   " + time;
            m_layout = true;
        }
        if (m_openItem >= 0 && !menuOpen()) {
            m_openItem = -1;
            m_paint = true;
        }
        if (m_layout) {
            Arrange();
        }
        return m_dirty || m_paint;
    }

    HRESULT Draw(Compositor& c) {
        m_dirty = false;
        const bool dark = IsDark();
        if (!m_surface || m_surface->size.cx != m_size.cx || m_surface->size.cy != m_size.cy) {
            HRESULT hr = c.Attach(m_window, m_size, m_surface);
            if (FAILED(hr)) {
                return hr;
            }
        }
        if (m_paint || m_paintedDark != dark) {
            m_paint = false;
            m_paintedDark = dark;
            m_canvas.Paint(c.Device(), (float)m_size.cx, (float)m_size.cy, [&](Pen& pen) { Paint(pen, dark); });
            const Item mic = m_items.empty() ? Item{} : m_items[m_titles.size() + kMic];
            if (mic.right > mic.left) {
                m_colored.Paint(c.Device(), mic.right - mic.left, (float)m_height, [&](Pen& pen) {
                    const float s = m_scale, w = m_colored.width, h = (float)m_height;
                    pen.Fill({2 * s, 4 * s, w - 2 * s, h - 4 * s}, h / 2 - 4 * s, {1.0f, 0.58f, 0.0f});
                    glyphs::Microphone(pen, w / 2, h / 2, 14 * s, {1, 1, 1});
                });
            } else {
                m_colored.Reset();
            }
            if (!g_settings.pinInk && FirstPin() < (int)m_items.size() && m_items.back().right > m_items.back().left) {
                m_pinsAt = m_items.back().left;
                m_pinned.Paint(c.Device(), m_items[FirstPin()].right - m_pinsAt, (float)m_height, [&](Pen& pen) {
                    for (int i = FirstPin(); i < (int)m_items.size(); i++) {
                        PaintPin(pen, m_pins[i - FirstPin()], (m_items[i].left + m_items[i].right) / 2 - m_pinsAt, nullptr);
                    }
                });
            } else {
                m_pinned.Reset();
            }
        }
        return c.Draw(*m_surface, m_origin, [&](ID3D11RenderTargetView* target, const RECT& area, const Backdrops& back) {
            const float s = m_scale;
            const D2D_RECT_F whole{0, 0, (float)m_size.cx, (float)m_size.cy};
            if (!g_settings.barGlass) {
                // Only the writing, right on the wallpaper.
                c.painter.Begin(c.Context(), target, area, dark);
                if (g_settings.barVeil) {
                    c.painter.Veil(whole, back.soft, 9 * s, dark, 1);
                }
                if (m_canvas.view) {
                    c.painter.Ink(whole, m_canvas.view.Get(), back.sharp, 5 * s, 1);
                }
                PutColored(c.painter);
                c.painter.End();
                return;
            }
            GlassStyle glass = Popup::FrostedGlass(s, dark);
            glass.radius = 1;
            glass.bevel = 9 * s;
            glass.depth = 12 * s * g_settings.refraction / 100;
            glass.blur = 9 * s;
            glass.shadow = 0;
            glass.tint[3] = dark ? 0.40f : 0.52f;
            c.painter.Begin(c.Context(), target, area, dark);
            // Only its lower edge is on the screen.
            c.painter.Glass({-60 * s, -60 * s, m_size.cx + 60 * s, (float)m_height}, glass, back.soft, 0, 1);
            if (m_canvas.view) {
                c.painter.Picture(whole, m_canvas.view.Get(), 1);
            }
            PutColored(c.painter);
            c.painter.End();
        });
    }

    void OpenSound() {
        MenuEntries entries;
        MenuEntry slider;
        slider.value = [this] {
            const Status now = status->Get();
            return now.muted ? 0.0f : std::max(0.0f, now.volume);
        };
        slider.change = [this](float v) { status->SetVolume(v); };
        entries.push_back(slider);
        entries.push_back(MenuEntry::Line());
        MenuEntry mute;
        mute.text = T(L"Wycisz");
        mute.checked = m_status.muted;
        mute.action = [this] { status->ToggleMute(); };
        entries.push_back(mute);
        MenuEntry more;
        more.text = T(L"Ustawienia dźwięku...");
        more.action = [] { windows::Open(L"ms-settings:sound"); };
        entries.push_back(more);
        OpenAt(m_titles.size() + kSound, std::move(entries));
    }

    // ---- The keyboard ----

    static std::wstring NameOf(HKL keys, LCTYPE what) {
        WCHAR locale[LOCALE_NAME_MAX_LENGTH] = L"", name[96] = L"";
        LCIDToLocaleName(MAKELCID(LOWORD(keys), SORT_DEFAULT), locale, ARRAYSIZE(locale), 0);
        GetLocaleInfoEx(locale, what, name, ARRAYSIZE(name));
        return name;
    }
    static std::vector<HKL> Keyboards() {
        HKL all[16];
        const int n = GetKeyboardLayoutList(ARRAYSIZE(all), all);
        return {all, all + std::clamp(n, 0, 16)};
    }
    // "PL". Empty if there's only one to choose from.
    static std::wstring LanguageOf(HWND window) {
        if (GetKeyboardLayoutList(0, nullptr) < 2) {
            return L"";
        }
        std::wstring name = NameOf(GetKeyboardLayout(window ? GetWindowThreadProcessId(window, nullptr) : 0), LOCALE_SISO639LANGNAME);
        CharUpperBuffW(name.data(), (DWORD)name.size());
        return name;
    }
    MenuEntries Languages() {
        MenuEntries entries;
        const HWND target = m_target;
        const HKL now = GetKeyboardLayout(target ? GetWindowThreadProcessId(target, nullptr) : 0);
        std::map<LANGID, int> seen;
        for (HKL keys : Keyboards()) {
            // Two of the same language, like "Programmer" and "214", have their own names.
            std::wstring name = NameOf(keys, LOCALE_SLOCALIZEDLANGUAGENAME);
            if (!name.empty()) {
                CharUpperBuffW(name.data(), 1);
            }
            if (const int n = ++seen[LOWORD(keys)]; n > 1) {
                name += Format(L" (%d)", n);
            }
            entries.push_back(Entry(name, [target, keys] {
                if (target) {
                    PostMessageW(target, WM_INPUTLANGCHANGEREQUEST, 0, (LPARAM)keys);
                }
            }, NameOf(keys, LOCALE_SISO639LANGNAME)));
            CharUpperBuffW(entries.back().hint.data(), (DWORD)entries.back().hint.size());
            entries.back().checked = keys == now;
        }
        entries.push_back(MenuEntry::Line());
        entries.push_back(Entry(T(L"Ustawienia klawiatury..."), [] { windows::Open(L"ms-settings:regionlanguage"); }));
        return entries;
    }

   private:
    int FirstPin() const { return (int)m_titles.size() + kParts; }
    void PaintPin(Pen& pen, const tray::Icon& icon, float x, const Color* ink) {
        const tray::Picture& p = ink && icon.ink ? *icon.ink : *icon.picture;
        std::vector<uint32_t> pixels = p.pixels;
        if (ink) {
            std::vector<BYTE> there;
            if (icon.ink) {
                for (uint32_t pixel : pixels) {
                    there.push_back((BYTE)(pixel >> 24));
                }
            } else {
                there = tray::InOneColor(p);
            }
            for (size_t i = 0; i < pixels.size(); i++) {
                const float a = there[i] * ink->a;
                pixels[i] = (uint32_t)std::lround(a) << 24 | (uint32_t)std::lround(a * ink->r) << 16 | (uint32_t)std::lround(a * ink->g) << 8 | (uint32_t)std::lround(a * ink->b);
            }
        }
        ComPtr<ID2D1Bitmap> bitmap;
        D2D1_BITMAP_PROPERTIES props{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
        if (SUCCEEDED(pen.t->CreateBitmap({(UINT)p.width, (UINT)p.height}, pixels.data(), p.width * 4, &props, &bitmap))) {
            const float size = std::round(16 * m_scale), left = std::round(x - size / 2), top = std::round((m_height - size) / 2);
            const D2D_RECT_F to{left, top, left + size, top + size};
            pen.t->DrawBitmap(bitmap.Get(), &to, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
        }
    }
    void PutColored(GlassPainter& painter) {
        if (m_pinned.view) {
            painter.Picture({m_pinsAt, 0, m_pinsAt + m_pinned.width, (float)m_height}, m_pinned.view.Get(), 1);
        }
        if (m_colored.view && !m_items.empty()) {
            const float x = std::round(m_items[m_titles.size() + kMic].left);
            painter.Picture({x, 0, x + m_colored.width, (float)m_height}, m_colored.view.Get(), 1);
        }
    }

    struct Item {
        float left = 0, right = 0;
    };

    void Arrange() {
        m_layout = false;
        m_paint = true;
        const float s = m_scale;
        HWND target = m_target;
        m_titles.clear();
        m_titles.push_back({L"", ownMenu});
        m_titles.push_back({m_name, [this, target] { return AppMenu(target); }});
        const bool desktop = windows::IsDesktop(target), explorer = desktop || windows::ClassOf(target) == L"CabinetWClass";
        if (!desktop) {
            for (auto& title : appmenu::Titles(target)) {
                m_titles.push_back(title);
            }
        }
        if (explorer) {
            m_titles.push_back({T(L"Idź"), [] { return GoMenu(); }});
        }
        if (!desktop) {
            m_titles.push_back({T(L"Okno"), [target] { return WindowMenu(target); }});
        }

        // From the right. On a narrow screen some are left out, as they'd be under the island.
        m_items.assign(m_titles.size() + kParts + m_pins.size(), {});
        float width[kParts]{};
        width[kClock] = Ui::Width(m_clock, 13 * s, true) + (news ? 32 : 20) * s;
        width[kControls] = 32 * s, width[kNetwork] = 32 * s, width[kSound] = 34 * s, width[kSearch] = 30 * s, width[kTray] = 28 * s;
        width[kBluetooth] = m_bluetooth >= 0 ? 28 * s : 0;
        width[kBattery] = m_status.battery >= 0 ? 34 * s : 0;
        width[kLanguage] = g_settings.keySign && !m_language.empty() ? 34 * s : 0;
        width[kWeather] = g_settings.weatherSign && report ? Ui::Width(weather::Degrees(report.temperature), 13 * s, true) + 36 * s : 0;
        width[kMic] = g_settings.micSign && !m_status.microphone.empty() ? 42 * s : 0;
        width[kStop] = recording ? 32 * s : 0;
        float room = m_free > 0 ? m_size.cx / 2.0f - (m_free / 2 + 16) * s : m_size.cx * 0.7f;
        for (Part part : {kClock, kControls, kStop, kTray, kMic, kBattery, kNetwork, kSound, kBluetooth, kSearch, kLanguage, kWeather}) {
            if (width[part] > room && part != kClock && part != kControls && part != kStop && part != kTray) {
                width[part] = 0;
            }
            room -= width[part];
        }
        float x = m_size.cx - 8 * s;
        for (Part part : {kClock, kControls, kBattery, kNetwork, kSound, kBluetooth, kLanguage, kSearch, kWeather, kMic, kTray, kStop}) {
            if (width[part] > 0) {
                Item& item = m_items[m_titles.size() + part];
                item.right = x;
                item.left = x -= width[part];
            }
        }
        if (g_film) {
            SetPropW(m_window, L"Tray", (HANDLE)(INT_PTR)(x + 14 * s));  // For the mouse of the film.
            const Item& quick = m_items[m_titles.size() + kControls];
            SetPropW(m_window, L"Quick", (HANDLE)(INT_PTR)((quick.left + quick.right) / 2));
        }
        // The menus on the left need some room too, or the island.
        const float most = m_free > 0 ? m_size.cx / 2.0f + (m_free / 2 + 60) * s : m_size.cx * 0.55f;
        for (int i = FirstPin(); i < (int)m_items.size() && x - 28 * s > most; i++) {
            m_items[i].right = x;
            m_items[i].left = x -= 28 * s;
        }

        const float limit = x - 20 * s;
        x = 8 * s;
        for (size_t i = 0; i < m_titles.size(); i++) {
            float width = i == 0 ? 34 * s : std::min(260 * s, Ui::Width(m_titles[i].text, 13 * s, i == 1) + 20 * s);
            if (const float half = (m_free / 2 + 8) * s, middle = m_size.cx / 2.0f; m_free > 0 && x + width > middle - half && x < middle + half) {
                x = middle + half;
            }
            if (x + width > limit) {
                break;
            }
            m_items[i] = {x, x + width};
            x += width;
        }
    }

    void Paint(Pen& pen, bool dark) {
        const float s = m_scale, h = (float)m_height, y = h / 2;
        const Color ink = dark ? Color{1, 1, 1, 0.95f} : Color{0.04f, 0.045f, 0.06f, 0.95f};
        for (int i = 0; i < (int)m_items.size(); i++) {
            const Item& item = m_items[i];
            if (item.right <= item.left) {
                continue;
            }
            const bool mic = i - (int)m_titles.size() == kMic;
            if (!mic && (i == m_openItem || i == m_hot)) {
                pen.Fill({item.left + 1 * s, 3 * s, item.right - 1 * s, h - 3 * s}, 8 * s,
                         {ink.r, ink.g, ink.b, i == m_openItem ? 0.20f : 0.10f});
            }
            const float x = (item.left + item.right) / 2;
            const int part = i - (int)m_titles.size();
            if (part >= kParts) {
                if (g_settings.pinInk) {
                    PaintPin(pen, m_pins[part - kParts], x, &ink);
                }
            } else if (i == 0) {
                glyphs::Logo(pen, x, y, 15 * s, ink);
            } else if (part < 0) {
                pen.Text(m_titles[i].text, {item.left + 6 * s, 0, item.right - 6 * s, h - 1}, 13 * s, ink, i == 1, Ui::Center);
            } else if (part == kClock) {
                pen.Text(m_clock, {item.left + (news ? 12 * s : 0), 0, item.right, h - 1}, 13 * s, ink, true, Ui::Center);
                if (news) {
                    pen.Dot(item.left + 11 * s, y, 3 * s, ink);
                }
            } else if (part == kWeather) {
                weather_art::Paint(pen, report.code, report.day, item.left + 16 * s, y, 21 * s, &ink);
                pen.Text(weather::Degrees(report.temperature), {item.left + 28 * s, 0, item.right, h - 1}, 13 * s, ink, true);
            } else if (part == kLanguage) {
                const float w = Ui::Width(m_language, 10.5f * s, true) / 2 + 4.5f * s;
                pen.Stroke({x - w, y - 7.5f * s, x + w, y + 7.5f * s}, 3.5f * s, ink, 1.3f * s);
                pen.Text(m_language, {x - w, y - 8 * s, x + w, y + 7 * s}, 10.5f * s, ink, true, Ui::Center);
            } else if (part == kSound && IslandFace::IsHeadphones(m_status.speakers)) {
                glyphs::Headphones(pen, x, y, 17 * s, ink, m_status.muted);
            } else if (part == kSound) {
                glyphs::Speaker(pen, x, y, 17 * s, ink, m_status.volume, m_status.muted);
            } else if (part == kBluetooth) {
                glyphs::Bluetooth(pen, x, y, 17 * s, {ink.r, ink.g, ink.b, ink.a * (m_bluetooth ? 1 : 0.38f)});
            } else if (part == kNetwork) {
                if (m_status.net == Status::Wired) {
                    glyphs::Ethernet(pen, x, y, 17 * s, ink);
                } else {
                    glyphs::Wifi(pen, x, y, 17 * s, ink, m_status.net == Status::Offline);
                }
            } else if (part == kBattery) {
                glyphs::Battery(pen, x, y, 17 * s, ink, m_status.battery, m_status.charging);
            } else if (part == kControls) {
                glyphs::Controls(pen, x, y, 16 * s, ink);
            } else if (part == kSearch) {
                glyphs::Loupe(pen, x, y, 16 * s, ink);
            } else if (part == kTray) {
                glyphs::Tray(pen, x, y, 16 * s, ink);
            } else if (part == kStop) {
                pen.Arc(x, y, 7.2f * s, 0, 2 * glyphs::kPi, ink, 1.4f * s);
                pen.Fill({x - 3.1f * s, y - 3.1f * s, x + 3.1f * s, y + 3.1f * s}, 1.1f * s, ink);
            }
        }
    }

    int At(int x) const {
        for (int i = 0; i < (int)m_items.size(); i++) {
            if (x >= m_items[i].left && x < m_items[i].right) {
                return i;
            }
        }
        return -1;
    }

    void OpenAt(size_t index, MenuEntries entries) {
        if (entries.empty()) {
            return;
        }
        const bool right = index >= m_titles.size();
        const float edge = right ? m_items[index].right : m_items[index].left;
        open(std::move(entries), {m_origin.x + (LONG)edge, m_origin.y + m_height + (LONG)(5 * m_scale)}, right ? Ui::Right : Ui::Left);
        m_openItem = (int)index;
        m_paint = true;
    }

    // Returns whether there's a menu there.
    bool OpenItem(int i) {
        if (i < 0) {
            return false;
        }
        if (i < (int)m_titles.size()) {
            OpenAt(i, m_titles[i].build());
            return true;
        }
        if (i - (int)m_titles.size() == kSound) {
            OpenSound();
            return true;
        }
        if (i - (int)m_titles.size() == kLanguage) {
            OpenAt(i, Languages());
            return true;
        }
        return false;
    }

    void ClickPin(int i, bool right) {
        const tray::Icon icon = m_pins[i - FirstPin()];
        POINT at;
        GetCursorPos(&at);
        if (icon.IsApp()) {
            openPin(icon, right, {m_origin.x + (LONG)m_items[i].left, m_origin.y + m_height + (LONG)(5 * m_scale)});
        } else if (icon.window) {
            tray::Host::Click(icon, right, at);
        }
    }
    void Click(int i) {
        if (i < 0) {
            closeMenu();
            return;
        }
        if (i >= FirstPin()) {
            closeMenu();
            ClickPin(i, false);
            return;
        }
        if (i == m_openItem && menuOpen()) {
            closeMenu();
            return;
        }
        if (OpenItem(i)) {
            return;
        }
        closeMenu();
        switch (i - (int)m_titles.size()) {
            case kStop:
                shots::StopRecording();
                break;
            case kTray:
                showTray();
                break;
            case kWeather:
                openWeather();
                break;
            case kMic:
                windows::Open(L"ms-settings:privacy-microphone");
                break;
            case kSearch:
                openSearch();
                break;
            case kControls:
                openControls({m_origin.x + (LONG)m_items[i].right + (LONG)(40 * m_scale), m_origin.y + m_height + (LONG)(7 * m_scale)});
                break;
            case kBluetooth:
                openBluetooth({m_origin.x + (LONG)m_items[i].right + (LONG)(40 * m_scale), m_origin.y + m_height + (LONG)(7 * m_scale)});
                break;
            case kNetwork:
                openNetwork({m_origin.x + (LONG)m_items[i].right + (LONG)(40 * m_scale), m_origin.y + m_height + (LONG)(7 * m_scale)});
                break;
            case kBattery:
                windows::Open(L"ms-settings:powersleep");
                break;
            case kClock:
                openNotes();
                break;
        }
    }

    MenuEntries AppMenu(HWND target) {
        MenuEntries entries;
        if (windows::IsDesktop(target)) {
            entries.push_back(Entry(T(L"Ustawienia ekranu"), [] { windows::Open(L"ms-settings:display"); }));
            entries.push_back(Entry(T(L"Personalizacja"), [] { windows::Open(L"ms-settings:personalization"); }));
            entries.push_back(MenuEntry::Line());
            entries.push_back(Entry(T(L"Menedżer zadań"), [] { windows::Open(L"taskmgr.exe"); }));
            return entries;
        }
        entries.push_back(Entry(T(L"Nowe okno"), [this, target] { newWindow(target); }));
        if (extra) {
            for (auto& entry : extra(target)) {
                entries.push_back(entry);
            }
        }
        entries.push_back(MenuEntry::Line());
        entries.push_back(Entry(T(L"Zamknij okno"), [target] { windows::Command(target, SC_CLOSE); }, L"Alt+F4"));
        entries.push_back(Entry(T(L"Zamknij wszystkie okna"), [this, target] { closeAll(target); }));
        return entries;
    }

    static MenuEntries WindowMenu(HWND target) {
        const LONG style = GetWindowLongW(target, GWL_STYLE);
        MenuEntries entries;
        auto add = [&](PCWSTR text, std::function<void()> action, bool enabled, PCWSTR hint = L"") {
            entries.push_back(Entry(text, std::move(action), hint));
            entries.back().enabled = enabled;
        };
        const bool sizable = (style & WS_THICKFRAME) != 0;
        add(T(L"Minimalizuj"), [target] { windows::Command(target, SC_MINIMIZE); }, style & WS_MINIMIZEBOX, L"Win+↓");
        add(IsZoomed(target) ? T(L"Przywróć") : T(L"Maksymalizuj"), [target] { windows::ToggleMaximize(target); },
            style & WS_MAXIMIZEBOX, L"Win+↑");
        entries.push_back(MenuEntry::Line());
        add(T(L"Lewa połowa"), [target] { windows::Place(target, 0, 0, 0.5f, 1); }, sizable);
        add(T(L"Prawa połowa"), [target] { windows::Place(target, 0.5f, 0, 1, 1); }, sizable);
        add(T(L"Górna połowa"), [target] { windows::Place(target, 0, 0, 1, 0.5f); }, sizable);
        add(T(L"Dolna połowa"), [target] { windows::Place(target, 0, 0.5f, 1, 1); }, sizable);
        add(T(L"Wyśrodkuj"), [target] { windows::Place(target, 0.15f, 0.08f, 0.85f, 0.92f); }, sizable);
        return entries;
    }

    static MenuEntries GoMenu() {
        MenuEntries entries;
        entries.push_back(Entry(T(L"Ten komputer"), [] { windows::Open(L"shell:MyComputerFolder"); }));
        entries.push_back(Entry(T(L"Pulpit"), [] { windows::Open(L"shell:Desktop"); }));
        entries.push_back(Entry(T(L"Dokumenty"), [] { windows::Open(L"shell:Personal"); }));
        entries.push_back(Entry(T(L"Pobrane"), [] { windows::Open(L"shell:Downloads"); }));
        entries.push_back(Entry(T(L"Obrazy"), [] { windows::Open(L"shell:My Pictures"); }));
        entries.push_back(MenuEntry::Line());
        entries.push_back(Entry(T(L"Kosz"), [] { windows::Open(L"shell:RecycleBinFolder"); }));
        return entries;
    }

   public:
    std::function<void()> openSearch, openNotes, openWeather;
    weather::Report report;
    void SetWeather(const weather::Report& now) {
        report = now;
        m_layout = true;
    }
    bool recording = false;  // There's a button to stop it.
    void SetRecording(bool on) {
        if (recording != on) {
            recording = on;
            m_layout = true;
        }
    }
    bool news = false;  // A dot next to the clock.
    void SetNews(bool on) {
        if (news != on) {
            news = on;
            m_layout = true;
        }
    }
    std::function<void(POINT)> openControls;  // Gets its top right corner.
    std::function<void(POINT)> openNetwork;   // The same.
    std::function<void(HWND)> newWindow, closeAll;
    std::function<MenuEntries(HWND)> extra;  // More for the menu of an app.

    static MenuEntry Entry(std::wstring text, std::function<void()> action, std::wstring hint = L"") {
        MenuEntry e;
        e.text = std::move(text);
        e.hint = std::move(hint);
        e.action = std::move(action);
        return e;
    }

   private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
        }
        auto* self = (MenuBar*)GetWindowLongPtrW(window, GWLP_USERDATA);
        if (message == WM_CLOSE && self) {
            return 0;  // Alt+F4 would end the window for good.
        }
        return self ? self->OnMessage(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }

    LRESULT OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        const int x = GET_X_LPARAM(lParam);
        switch (message) {
            case WM_MOUSEACTIVATE:
                return MA_NOACTIVATE;
            case WM_MOUSEMOVE: {
                const int hot = At(x);
                if (hot != m_hot) {
                    m_hot = hot;
                    m_paint = true;
                    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
                    TrackMouseEvent(&track);
                    // With a menu open, others open just by pointing at them.
                    if (m_openItem >= 0 && hot >= 0 && hot != m_openItem && menuOpen()) {
                        OpenItem(hot);
                    }
                }
                return 0;
            }
            case WM_MOUSELEAVE:
                m_hot = -1;
                m_paint = true;
                return 0;
            case WM_LBUTTONDOWN: {
                // The second click of a double click would close what the first one has opened.
                const int item = At(x);
                const double now = Seconds();
                if (item < 0 || item != m_clicked || now - m_clickedAt > 0.35) {
                    m_clicked = item, m_clickedAt = now;
                    Click(item);
                }
                return 0;
            }
            case WM_RBUTTONUP:
                if (At(x) - (int)m_titles.size() == kSound) {
                    status->ToggleMute();
                } else if (At(x) >= FirstPin()) {
                    closeMenu();
                    ClickPin(At(x), true);
                }
                return 0;
            case WM_MOUSEWHEEL: {
                POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ScreenToClient(window, &p);
                if (At(p.x) - (int)m_titles.size() == kSound && m_status.volume >= 0) {
                    status->SetVolume(status->Get().volume + GET_WHEEL_DELTA_WPARAM(wParam) / 120.0f * 0.04f);
                }
                return 0;
            }
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    HWND m_window = nullptr, m_target = nullptr;
    int m_clicked = -1;
    double m_clickedAt = 0;
    std::unique_ptr<Surface> m_surface;
    Canvas m_canvas, m_colored, m_pinned;
    std::vector<tray::Icon> m_pins;
    float m_pinsAt = 0;
    std::vector<MenuTitle> m_titles;
    std::vector<Item> m_items;
    std::wstring m_name, m_clock, m_language;
    double m_languageAt = 0;
    Status m_status;
    int m_minute = -1, m_height = 30, m_hot = -1, m_openItem = -1, m_bluetooth = -1;
    float m_scale = 1, m_free = 0;
    RECT m_screen{};
    POINT m_origin{};
    SIZE m_size{1, 1};
    bool m_dirty = true, m_paint = true, m_layout = true, m_paintedDark = false;
};
