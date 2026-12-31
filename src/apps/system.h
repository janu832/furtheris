// Settings of Windows, arranged like on a Mac: everything there is at the left,
// one part of it at the right. It changes Windows itself. What only Windows can
// change has an arrow that leads out, and opens the right page there.
#pragma once
#include "../shell/controls.h"
#include "../widgets/clock_face.h"
#include "app_window.h"
#include "file_glyphs.h"
#include "../shell/glass_icons.h"
#include "../core/bluetooth.h"
#include "../core/displays.h"
#include "../core/focus.h"
#include "../core/night_light.h"
#include "../shell/mixer.h"
#include "settings_backend.h"
#include "thumbs.h"

class System : public AppWindow {
   public:
    enum Page { kNetwork, kBluetooth, kNotifications, kSound, kPower, kAbout, kEase, kLook, kDesktop, kDisplays, kWallpaper, kMouse, kKeyboard,
                kTime, kApps, kStart, kDisk, kUpdate, kPrivacy, kAccount, kFurtheris,
                kWifi, kGeneral, kFocus, kLock, kUsers, kTouchpad, kPrinters, kLanguage, kPages,
                // Behind another one. Some are about one thing only, like an app.
                kNotifier, kAccess, kVpn, kProxy, kHotspot, kFonts, kStartMenu, kDefaults, kLayouts, kTyping, kCaptions, kHistory, kNight, kWindows, kGames, kAll };
    static_assert(kDisplays == 9 && kAccount == 19 && kWifi == 21 && kLanguage == 28 && kNotifier == 30 && kGames == 44, "settings_links.h has these numbers too");

    bool Start(const std::wstring& page) {
        m_barTop = 10 * m_scale;
        if (!Create(L"FurtherisSystem", T(L"Ustawienia"), 960, 690, L"Furtheris.System")) {
            return false;
        }
        m_search.placeholder = T(L"Szukaj");
        m_about = sys::AboutThis();
        m_controls.Start(MonitorFromWindow(m_window, MONITOR_DEFAULTTOPRIMARY));
        m_thumbs.Start(m_window, kThumbs);
        m_hasPad = sys::ReadTouchpad(m_pad);
        const Page asked = page.empty() ? kLook : Asked(page);
        Go(asked, m_what);
        SetTimer(m_window, kBlink, 530, nullptr);
        SetTimer(m_window, kLive, 1000, nullptr);
        return true;
    }
    void Again(const std::wstring& page) {
        if (!page.empty()) {
            const Page asked = Asked(page);
            Go(asked, m_what);
        }
        ShowWindow(m_window, IsIconic(m_window) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(m_window);
    }

   private:
    // "12", or "31 webcam" for one that is about something.
    Page Asked(const std::wstring& text) {
        const int page = _wtoi(text.c_str());
        const size_t space = text.find(L' ');
        m_what = space == std::wstring::npos ? L"" : text.substr(space + 1);
        const bool needs = page == kNotifier || page == kAccess;
        return page < 0 || page >= kAll || page == kPages || (needs && m_what.empty()) ? kLook : (Page)page;
    }
    static constexpr UINT_PTR kBlink = 1, kLive = 2, kCount = 3;
    static constexpr UINT kThumbs = WM_APP + 1, kLoaded = WM_APP + 2, kDone = WM_APP + 3;
    static constexpr float kSide = 255, kMost = 640;

    // Signs of things that aren't pages.
    enum Sign { kSignPin = 100, kSignCamera, kSignMicrophone, kSignScreen, kSignFiles, kSignContacts, kSignCalendar, kSignShield };

    struct Row {
        enum Kind { Toggle, Slider, Menu, Info, Link, Button, Check, Title, Note, Wall, Bar, Hero, Screens, Theme, Head, Dots, Space } kind = Info;
        std::wstring name, hint, value;
        std::function<bool()> on;
        std::function<void(bool)> turn;
        std::function<float()> get;       // 0..1
        std::function<void(float)> set;
        std::function<std::wstring()> say;
        std::vector<std::wstring> items;
        int chosen = 0;
        std::function<void(int)> choose;
        std::function<void()> action;
        float part = 0;
        int icon = -1;
        std::function<void()> done;     // Of a slider, when it's let go.
        std::wstring picture;           // Before the name: of an app or a file.
        int sign = -1;                  // Or one that is ours.
        bool out = false;               // Leads to a window of Windows.
        bool first = false, last = false;  // Of a card.
        float top = 0, bottom = 0;
        Spring knob;
    };

    // ---- All there is ----

    static const std::vector<Page>& Order() {
        // Like on a Mac.
        static const std::vector<Page> order{kWifi, kBluetooth, kNetwork, kPower, kPages, kGeneral, kEase, kLook, kDesktop, kDisplays, kWallpaper, kPages,
                                             kNotifications, kSound, kFocus, kPages, kLock, kPrivacy, kAccount, kUsers, kPages,
                                             kKeyboard, kMouse, kTouchpad, kPrinters, kPages, kFurtheris};
        return order;
    }
    static PCWSTR NameOf(int page) {
        switch (page) {
            case kNetwork: return T(L"Sieć");
            case kBluetooth: return L"Bluetooth";
            case kNotifications: return T(L"Powiadomienia");
            case kSound: return T(L"Dźwięk");
            case kPower: return T(L"Energia");
            case kAbout: return T(L"Ten komputer");
            case kEase: return T(L"Dostępność");
            case kLook: return T(L"Wygląd");
            case kDesktop: return T(L"Pulpit i dok");
            case kDisplays: return T(L"Ekrany");
            case kWallpaper: return T(L"Tapeta");
            case kMouse: return T(L"Mysz");
            case kKeyboard: return T(L"Klawiatura");
            case kTime: return T(L"Data i godzina");
            case kApps: return T(L"Aplikacje");
            case kStart: return T(L"Rzeczy otwierane");
            case kDisk: return T(L"Miejsce na dysku");
            case kUpdate: return T(L"Uaktualnienia");
            case kPrivacy: return T(L"Prywatność i ochrona");
            case kAccount: return T(L"Hasło i logowanie");
            case kWifi: return L"Wi-Fi";
            case kGeneral: return T(L"Ogólne");
            case kFocus: return T(L"Skupienie");
            case kLock: return T(L"Ekran blokady");
            case kUsers: return T(L"Użytkownicy");
            case kTouchpad: return T(L"Gładzik");
            case kPrinters: return T(L"Drukarki i skanery");
            case kLanguage: return T(L"Język i region");
            case kNotifier: return T(L"Powiadomienia");
            case kAccess: return T(L"Prywatność i ochrona");
            case kVpn: return L"VPN";
            case kProxy: return T(L"Serwer proxy");
            case kHotspot: return T(L"Hotspot");
            case kFonts: return T(L"Czcionki");
            case kStartMenu: return T(L"Menu Start");
            case kDefaults: return T(L"Aplikacje domyślne");
            case kLayouts: return T(L"Dodaj układ klawiatury");
            case kTyping: return T(L"Pisanie");
            case kCaptions: return T(L"Napisy");
            case kHistory: return T(L"Historia uaktualnień");
            case kNight: return T(L"Światło nocne");
            case kWindows: return T(L"Okna");
            case kGames: return T(L"Gry");
            default: return L"Furtheris";
        }
    }
    // Those without it have a picture there.
    static bool HasHead(int page) { return page != kWallpaper && page != kFurtheris && page < kPages && ParentOf(page) < 0; }
    // Behind which other one it is, or -1.
    static int ParentOf(int page) {
        switch (page) {
            case kAbout: case kUpdate: case kDisk: case kStart: case kTime: case kLanguage: case kApps: return kGeneral;
            case kNotifier: return kNotifications;
            case kAccess: return kPrivacy;
            case kVpn: case kProxy: case kHotspot: return kNetwork;
            case kFonts: case kStartMenu: return kLook;
            case kDefaults: return kApps;
            case kLayouts: case kTyping: return kKeyboard;
            case kCaptions: return kEase;
            case kHistory: return kUpdate;
            case kNight: return kDisplays;
            case kWindows: case kGames: return kDesktop;
            default: return -1;
        }
    }
    // The one in the list at the side.
    static int SideOf(int page) {
        while (ParentOf(page) >= 0) {
            page = ParentOf(page);
        }
        return page;
    }
    std::wstring Title() const;
    static PCWSTR About(int page) {
        switch (page) {
            case kNetwork: return T(L"Połączenie z internetem, VPN i udostępnianie.");
            case kWifi: return T(L"Sieci bezprzewodowe w pobliżu.");
            case kGeneral: return T(L"Najważniejsze ustawienia komputera: uaktualnienia, miejsce, język i inne.");
            case kFocus: return T(L"Wycisza powiadomienia, gdy chcesz się skupić.");
            case kLock: return T(L"Co się dzieje, gdy odchodzisz od komputera.");
            case kUsers: return T(L"Osoby, które korzystają z tego komputera.");
            case kTouchpad: return T(L"Stukanie, przewijanie i gesty.");
            case kPrinters: return T(L"Drukarki, ich kolejki i to, która jest domyślna.");
            case kBluetooth: return T(L"Słuchawki, myszy i inne urządzenia bez kabla.");
            case kNotifications: return T(L"Co i kiedy może Ci przerywać.");
            case kSound: return T(L"Głośność oraz to, skąd i dokąd idzie dźwięk.");
            case kPower: return T(L"Kiedy gaśnie ekran i zasypia komputer.");
            case kEase: return T(L"Obraz, tekst i ruch, które łatwiej odczytać.");
            case kLook: return T(L"Jasny albo ciemny motyw i kolory.");
            case kDesktop: return T(L"Dok, pasek menu, widżety i ikony na pulpicie.");
            case kDisplays: return T(L"Rozdzielczość, odświeżanie i skala.");
            case kMouse: return T(L"Szybkość wskaźnika, przewijanie i przyciski.");
            case kKeyboard: return T(L"Powtarzanie klawiszy i języki pisania.");
            case kTime: return T(L"Zegar, strefa czasowa i zapis daty.");
            case kApps: return T(L"Zainstalowane programy i to, ile zajmują.");
            case kStart: return T(L"Programy, które włączają się razem z Windowsem.");
            case kDisk: return T(L"Co zajmuje miejsce i ile go zostało.");
            case kUpdate: return T(L"Wersja systemu i nowe poprawki.");
            case kPrivacy: return T(L"Do czego programy mają dostęp i co chroni komputer.");
            case kAccount: return T(L"Jak się logujesz do komputera.");
            default: return L"";
        }
    }
    // How much of the name is at the top: none while the one below can be seen.
    float NameShown() const { return HasHead(m_page) ? std::clamp((m_scroll.x / m_scale - 100) / 26, 0.0f, 1.0f) : 1; }
    static Color ColorOf(int page) {
        static const Color blue{0.22f, 0.52f, 0.96f}, teal{0.16f, 0.66f, 0.72f}, red{0.93f, 0.36f, 0.42f}, pink{0.92f, 0.36f, 0.58f}, green{0.26f, 0.72f, 0.48f},
            grey{0.47f, 0.50f, 0.56f}, violet{0.52f, 0.40f, 0.95f}, orange{0.98f, 0.56f, 0.22f}, dark{0.22f, 0.24f, 0.30f};
        switch (page) {
            case kNetwork: case kBluetooth: case kPrivacy: case kEase: case kWifi: case kLanguage: case kVpn: case kUsers: case kSignPin: case kSignFiles: case kSignScreen: case kSignShield: return blue;
            case kNotifications: case kSignCalendar: return red;
            case kSound: return pink;
            case kPower: case kHotspot: case kSignCamera: return green;
            case kLook: case kAccount: case kFocus: case kGames: return violet;
            case kDesktop: case kFurtheris: case kLock: case kFonts: case kCaptions: return dark;
            case kDisplays: case kWallpaper: return teal;
            case kStart: case kDisk: case kNight: case kSignMicrophone: case kSignContacts: return orange;
            default: return grey;
        }
    }
    // The icon of a page on a piece of glass: one that we come with, or a drawn one.
    void PaintPageIcon(Pen& pen, int page, const D2D_RECT_F& r) {
        const GlassLook look = GlassLook::Now();
        auto picked = [&](std::initializer_list<PCWSTR> names) { return m_art.Paint(pen, names, r, look); };
        bool there = false;
        switch (page) {
            case kNetwork: there = picked({L"Network"}); break;
            case kWifi: there = picked({L"Wi-Fi"}); break;
            case kGeneral: there = picked({L"Settings"}); break;
            case kTime: there = picked({L"Date and Time", L"Clock"}); break;
            case kSignCalendar: there = picked({L"Calendar"}); break;
            case kSignFiles: there = picked({L"Folder"}); break;
            case kBluetooth: there = picked({L"Bluetooth"}); break;
            case kNotifications: there = picked({L"Notifications"}); break;
            case kSound: there = picked({L"Sound"}); break;
            case kPower: there = picked({L"Battery", L"Energy"}); break;
            case kAbout: there = picked({L"About"}); break;
            case kEase: there = picked({L"Accessibility"}); break;
            case kLook: there = picked({L"Appearance"}); break;
            case kDesktop: there = picked({L"Dock", L"Desktop"}); break;
            case kDisplays: there = picked({L"Displays", L"Display"}); break;
            case kWallpaper: there = picked({L"Wallpaper"}); break;
            case kMouse: there = picked({L"Mouse"}); break;
            case kKeyboard: there = picked({L"Keyboard"}); break;
            case kApps: there = picked({L"Apps"}); break;
            case kStart: there = picked({L"Startup", L"Launchpad"}); break;
            case kDisk: there = picked({L"Storage", L"Disk"}); break;
            case kUpdate: there = picked({L"Update"}); break;
            case kPrivacy: there = picked({L"Privacy"}); break;
            default: break;
        }
        if (!there) {
            const float size = r.right - r.left;
            const Color color = ColorOf(page);
            glass_tile::Back(pen, r, look, &color);
            PaintSign(pen, page, (r.left + r.right) / 2, (r.top + r.bottom) / 2, size * 0.655f, look.Ink(color));
            glass_tile::Shine(pen, r, look);
        }
    }
    static void PaintSign(Pen& pen, int page, float x, float y, float s, Color c);
    static void PaintGlyph(Pen& pen, int page, float x, float y, float s, Color c) {
        const float u = s / 16, w = 1.4f * u;
        auto line = [&](float a, float b, float d, float e) { pen.Line(x + a * u, y + b * u, x + d * u, y + e * u, c, w); };
        auto box = [&](float a, float b, float d, float e, float r) { pen.Stroke({x + a * u, y + b * u, x + d * u, y + e * u}, r * u, c, w); };
        switch (page) {
            case kWifi: glyphs::Wifi(pen, x, y, s, c, false); break;
            case kNetwork: case kLanguage: glyphs::Globe(pen, x, y, s, c); break;
            case kBluetooth: glyphs::Bluetooth(pen, x, y, s, c); break;
            case kNotifications:
                pen.Path({{x - 5 * u, y + 3 * u}, {x - 3.6f * u, y + 1.2f * u}, {x - 3.4f * u, y - 2.4f * u}, {x, y - 5.6f * u}, {x + 3.4f * u, y - 2.4f * u},
                          {x + 3.6f * u, y + 1.2f * u}, {x + 5 * u, y + 3 * u}}, true, c, w);
                pen.Dot(x, y + 5.4f * u, 1.3f * u, c);
                break;
            case kSound: glyphs::Speaker(pen, x - u, y, s * 0.92f, c, 0.6f, false); break;
            case kPower: glyphs::Battery(pen, x, y, s * 0.82f, c, 70, false); break;
            case kAbout: case kDisplays:
                box(-6.4f, -5.4f, 6.4f, 3.2f, 1.8f), line(-2.6f, 5.8f, 2.6f, 5.8f);
                break;
            case kEase:
                pen.Arc(x, y, 6.4f * u, 0, 2 * glyphs::kPi, c, w), pen.Dot(x, y - 3.2f * u, 1.2f * u, c);
                line(-3, -0.8f, 3, -0.8f), line(0, -0.8f, 0, 1.4f), line(0, 1.4f, -1.8f, 4.2f), line(0, 1.4f, 1.8f, 4.2f);
                break;
            case kLook: glyphs::Contrast(pen, x, y, s, c); break;
            case kDesktop:
                box(-6.6f, -5.2f, 6.6f, 5.2f, 2.2f);
                pen.Fill({x - 4 * u, y + 1.4f * u, x + 4 * u, y + 3.6f * u}, u, c);
                break;
            case kWallpaper: glyphs::PlaceIcon(pen, glyphs::Place::Pictures, x, y, s, c); break;
            case kMouse: box(-3.8f, -6.2f, 3.8f, 6.2f, 3.8f), line(0, -3.6f, 0, -1.4f); break;
            case kKeyboard:
                box(-7, -4.4f, 7, 4.4f, 1.8f);
                for (float a : {-4.2f, -1.4f, 1.4f, 4.2f}) pen.Dot(x + a * u, y - 1.4f * u, 0.8f * u, c);
                line(-3, 1.8f, 3, 1.8f);
                break;
            case kTime:
                pen.Arc(x, y, 6 * u, 0, 2 * glyphs::kPi, c, w);
                pen.Path({{x, y - 3.4f * u}, {x, y + 0.2f * u}, {x + 2.5f * u, y + 1.6f * u}}, false, c, w);
                break;
            case kApps: glyphs::ViewIcon(pen, 0, x, y, s * 0.92f, c); break;
            case kStart:
                pen.Arc(x, y + 0.6f * u, 5.2f * u, -0.95f, 4.09f, c, w), line(0, -6, 0, -0.6f);
                break;
            case kDisk: glyphs::PlaceIcon(pen, glyphs::Place::Drive, x, y, s, c); break;
            case kUpdate:
                pen.Arc(x, y, 5.4f * u, -2.4f, 1.4f, c, w);
                pen.Path({{x - 5.8f * u, y - 5.6f * u}, {x - 4 * u, y - 3.4f * u}, {x - 1.2f * u, y - 4.2f * u}}, false, c, w);
                break;
            case kPrivacy: glyphs::Lock(pen, x, y - 0.6f * u, s * 0.92f, c); break;
            case kAccount:
                pen.Dot(x, y - 2.6f * u, 2.8f * u, c);
                pen.Arc(x, y + 6.4f * u, 5 * u, -glyphs::kPi + 0.25f, -0.25f, c, 2.6f * u);
                break;
            default: glyphs::Logo(pen, x, y, s * 0.86f, c);
        }
    }

    // What one may look for, and where it is.
    static std::vector<std::pair<PCWSTR, int>> Words() {
        return {{T(L"Tryb ciemny"), kLook}, {T(L"Przezroczystość"), kLook}, {T(L"Paski przewijania"), kLook}, {T(L"Kolor akcentu"), kLook}, {T(L"Czcionki"), kFonts}, {T(L"Menu Start"), kStartMenu},
                {T(L"Rozdzielczość"), kDisplays}, {T(L"Skala"), kDisplays}, {T(L"Odświeżanie"), kDisplays}, {T(L"Jasność"), kDisplays}, {T(L"Światło nocne"), kNight}, {T(L"Obrót"), kDisplays}, {L"HDR", kDisplays},
                {T(L"Głośność"), kSound}, {T(L"Głośniki i słuchawki"), kSound}, {T(L"Mikrofon"), kSound}, {T(L"Balans"), kSound}, {T(L"Dźwięk ostrzeżeń"), kSound},
                {T(L"Szybkość wskaźnika"), kMouse}, {T(L"Przewijanie"), kMouse}, {T(L"Przyciski myszy"), kMouse}, {T(L"Rozmiar wskaźnika"), kEase},
                {T(L"Powtarzanie klawiszy"), kKeyboard}, {T(L"Układ klawiatury"), kKeyboard}, {T(L"Autokorekta"), kTyping}, {T(L"Historia schowka"), kTyping}, {T(L"Uśpienie"), kPower}, {T(L"Wyłączanie ekranu"), kLock},
                {T(L"Tryb zasilania"), kPower}, {T(L"Hasło Wi-Fi"), kWifi}, {T(L"Adres IP"), kNetwork}, {L"DNS", kNetwork}, {L"VPN", kVpn}, {T(L"Serwer proxy"), kProxy}, {T(L"Hotspot"), kHotspot},
                {T(L"Zegar 24-godzinny"), kTime}, {T(L"Strefa czasowa"), kTime}, {T(L"Data i godzina"), kTime}, {T(L"Język i region"), kLanguage}, {T(L"Zapis daty"), kLanguage},
                {T(L"Aplikacje"), kApps}, {T(L"Odinstaluj"), kApps}, {T(L"Aplikacje domyślne"), kDefaults}, {T(L"Przeglądarka"), kDefaults}, {T(L"Rzeczy otwierane"), kStart},
                {T(L"Miejsce na dysku"), kDisk}, {T(L"Opróżnij kosz"), kDisk}, {T(L"Pliki tymczasowe"), kDisk}, {T(L"Uaktualnienia"), kUpdate},
                {T(L"Rozmiar doku"), kDesktop}, {T(L"Okna obok siebie"), kWindows}, {T(L"Tryb gry"), kGames}, {T(L"Animacje"), kEase}, {T(L"Lupa"), kEase}, {T(L"Filtry kolorów"), kEase}, {T(L"Napisy"), kCaptions},
                {T(L"Nie przeszkadzać"), kFocus}, {T(L"Wygaszacz"), kLock}, {T(L"Ten komputer"), kAbout}, {T(L"Nazwa komputera"), kAbout}, {T(L"Procesor i pamięć"), kAbout},
                {T(L"Kamera i mikrofon"), kPrivacy}, {T(L"Lokalizacja"), kPrivacy}, {T(L"Zapora"), kPrivacy}};
    }

    // ---- What a part consists of ----

    Row& Add(Row::Kind kind, std::wstring name, bool newCard = false) {
        Row row;
        row.kind = kind;
        row.name = std::move(name);
        const bool plain = kind == Row::Title || kind == Row::Note || kind == Row::Wall || kind == Row::Hero || kind == Row::Screens || kind == Row::Theme || kind == Row::Head;
        const bool after = m_rows.empty() || m_rows.back().last;
        row.first = plain || newCard || after;
        if (row.first && !m_rows.empty()) {
            m_rows.back().last = true;
        }
        row.last = plain;
        m_rows.push_back(std::move(row));
        return m_rows.back();
    }
    Row& Toggle(std::wstring name, std::function<bool()> on, std::function<void(bool)> turn, bool newCard = false) {
        Row& row = Add(Row::Toggle, std::move(name), newCard);
        row.on = std::move(on), row.turn = std::move(turn);
        row.knob.x = row.on() ? 1.0f : 0.0f;
        return row;
    }
    Row& Slider(std::wstring name, std::function<float()> get, std::function<void(float)> set, std::function<std::wstring()> say = {}, bool newCard = false) {
        Row& row = Add(Row::Slider, std::move(name), newCard);
        row.get = std::move(get), row.set = std::move(set), row.say = std::move(say);
        return row;
    }
    Row& Menu(std::wstring name, std::vector<std::wstring> items, int chosen, std::function<void(int)> choose, bool newCard = false) {
        Row& row = Add(Row::Menu, std::move(name), newCard);
        row.items = std::move(items), row.chosen = chosen, row.choose = std::move(choose);
        return row;
    }
    Row& Info(std::wstring name, std::wstring value, bool newCard = false) {
        Row& row = Add(Row::Info, std::move(name), newCard);
        row.value = std::move(value);
        return row;
    }
    // A page that only Windows has.
    Row& Windows(std::wstring name, PCWSTR page, bool newCard = false) {
        Row& row = Add(Row::Link, std::move(name), newCard);
        row.out = true;
        row.action = [page] { ShellExecuteW(nullptr, nullptr, page, nullptr, nullptr, SW_SHOWNORMAL); };
        return row;
    }
    // Another page of ours.
    Row& Leads(std::wstring name, Page page, std::wstring what = L"", bool newCard = false) {
        Row& row = Add(Row::Link, std::move(name), newCard);
        row.action = [this, page, what] { Go(page, what); };
        return row;
    }
    Row& Push(std::wstring name, std::wstring button, std::function<void()> action, bool newCard = false) {
        Row& row = Add(Row::Button, std::move(name), newCard);
        row.value = std::move(button), row.action = std::move(action);
        return row;
    }
    // For numbers of the registry that are only on or off.
    Row& Flag(std::wstring name, PCWSTR key, PCWSTR value, bool otherwise = true, bool newCard = false, bool reversed = false) {
        return Toggle(std::move(name), [=] { return (sys::Number(HKEY_CURRENT_USER, key, value, otherwise != reversed) != 0) != reversed; },
                      [=](bool on) { sys::SetNumber(HKEY_CURRENT_USER, key, value, on != reversed); }, newCard);
    }
    void Say(std::wstring text) { Add(Row::Note, std::move(text)); }
    void Heading(std::wstring text) { Add(Row::Title, std::move(text)); }

    void Build() {
        std::map<std::wstring, Spring> knobs;
        for (auto& row : m_rows) {
            if (row.kind == Row::Toggle) {
                knobs[row.name] = row.knob;
            }
        }
        m_rows.clear();
        if (HasHead(m_page)) {
            Row& head = Add(Row::Head, NameOf(m_page));
            head.hint = About(m_page);
        }
        switch (m_page) {
            case kLook: BuildLook(); break;
            case kDesktop: BuildDesktop(); break;
            case kDisplays: BuildDisplays(); break;
            case kWallpaper: BuildWallpaper(); break;
            case kSound: BuildSound(); break;
            case kNetwork: case kWifi: BuildNetwork(); break;
            case kBluetooth: BuildBluetooth(); break;
            case kPower: BuildPower(); break;
            case kMouse: BuildMouse(); break;
            case kKeyboard: BuildKeyboard(); break;
            case kTime: BuildTime(); break;
            case kApps: BuildApps(); break;
            case kStart: BuildStart(); break;
            case kDisk: BuildDisk(); break;
            case kEase: BuildEase(); break;
            case kAbout: BuildAbout(); break;
            default: BuildMore(); break;
        }
        // A heading with nothing under it, as this computer has no such thing.
        for (size_t i = m_rows.size(); i-- > 0;) {
            if (m_rows[i].kind == Row::Title && (i + 1 == m_rows.size() || m_rows[i + 1].kind == Row::Title)) {
                m_rows.erase(m_rows.begin() + i);
            }
        }
        if (!m_rows.empty()) {
            m_rows.back().last = true;
        }
        for (auto& row : m_rows) {
            if (auto at = knobs.find(row.name); row.kind == Row::Toggle && at != knobs.end()) {
                row.knob = at->second;
            }
        }
        m_focus = std::min(m_focus, (int)m_rows.size() - 1);
        m_down = -1;
        Invalidate();
    }

    void BuildLook() {
        Add(Row::Theme, L"");
        g_settings.Load();
        Add(Row::Dots, T(L"Kolor akcentu"), true);
        Toggle(T(L"Przezroczystość"), sys::IsClear, sys::SetClear);
        Toggle(T(L"Zawsze pokazuj paski przewijania"), [] { return sys::Number(HKEY_CURRENT_USER, L"Control Panel\\Accessibility", L"DynamicScrollbars", 1) == 0; },
               [](bool on) { sys::SetNumber(HKEY_CURRENT_USER, L"Control Panel\\Accessibility", L"DynamicScrollbars", !on); });
        Leads(T(L"Czcionki"), kFonts, L"", true);
        Leads(T(L"Menu Start"), kStartMenu);
    }

    // The dock and the clock are Furtheris's, which reads them from its file.
    void Own(const std::function<void(Settings&)>& change) {
        g_settings.Load();
        change(g_settings);
        g_settings.Save();
        if (HWND dock = FindWindowW(L"FurtherisDock", nullptr)) {
            PostMessageW(dock, WM_APP + 31, 0, 0);
        }
    }
    void OwnSlider(PCWSTR name, float Settings::*value, float lo, float hi, PCWSTR unit) {
        Slider(name, [=] { return (g_settings.*value - lo) / (hi - lo); }, [=, this](float x) { Own([&](Settings& s) { s.*value = std::round(lo + x * (hi - lo)); }); },
               [=] { return Format(L"%d", (int)(g_settings.*value)) + unit; });
    }
    void OwnToggle(PCWSTR name, bool Settings::*flag, bool newCard = false) {
        Toggle(name, [=] { return g_settings.*flag; }, [=, this](bool on) { Own([&](Settings& s) { s.*flag = on; }); }, newCard);
    }
    void BuildDesktop() {
        g_settings.Load();
        Heading(T(L"Dok"));
        OwnSlider(T(L"Rozmiar"), &Settings::size, 24, 80, L" px");
        OwnSlider(T(L"Powiększenie"), &Settings::magnify, 0, 100, L"%");
        Menu(T(L"Styl ikon"), {T(L"Kolorowe"), T(L"Ciemne"), T(L"Przezroczyste"), T(L"Zabarwione")}, g_settings.iconStyle,
             [this](int i) { Own([i](Settings& s) { s.iconStyle = i; }); });
        OwnToggle(T(L"Chowaj dok automatycznie"), &Settings::autoHide, true);
        OwnToggle(T(L"Ukryj pasek zadań Windows"), &Settings::hideTaskbar);
        OwnToggle(T(L"Pasek menu u góry"), &Settings::menuBar);
        Heading(T(L"Pulpit"));
        OwnToggle(T(L"Zegar"), &Settings::clock);
        OwnToggle(T(L"Muzyka"), &Settings::music);
        constexpr PCWSTR key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
        Toggle(T(L"Ikony na pulpicie"), [] { return sys::Number(HKEY_CURRENT_USER, key, L"HideIcons", 0) == 0; }, [](bool on) {
            if ((sys::Number(HKEY_CURRENT_USER, key, L"HideIcons", 0) == 0) != on) {
                // The command from the menu of the desktop.
                HWND view = FindWindowExW(FindWindowW(L"Progman", nullptr), nullptr, L"SHELLDLL_DefView", nullptr);
                for (HWND w = nullptr; !view && (w = FindWindowExW(nullptr, w, L"WorkerW", nullptr));) {
                    view = FindWindowExW(w, nullptr, L"SHELLDLL_DefView", nullptr);
                }
                PostMessageW(view, WM_COMMAND, 0x7402, 0);
            }
        });
        Row& more = Add(Row::Link, T(L"Wygląd widżetów"));
        more.action = [this] { OpenFurtheris(3); };
        Heading(T(L"Okna i aplikacje"));
        OwnToggle(T(L"Okna z boku"), &Settings::side);
        Leads(T(L"Okna obok siebie"), kWindows);
        std::wstring browser = sys::OpenedBy(L"http");
        Leads(T(L"Domyślna przeglądarka"), kDefaults).value = browser;
        Leads(T(L"Gry"), kGames);
    }
    void OpenFurtheris(int page) {
        if (HWND dock = FindWindowW(L"FurtherisDock", nullptr)) {
            DWORD pid = 0;
            GetWindowThreadProcessId(dock, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(dock, WM_APP + 30, (WPARAM)page, 0);
        }
    }

    void BuildDisplays() {
        if (m_controls.Get().brightness >= 0) {
            Slider(T(L"Jasność"), [this] { return std::max(0.0f, m_controls.Get().brightness); }, [this](float x) { m_controls.SetBrightness(x); },
                   [this] { return Format(L"%d%%", (int)std::lround(std::max(0.0f, m_controls.Get().brightness) * 100)); });
        }
        std::vector<sys::Display> displays;
        {
            std::lock_guard lock(m_data->mutex);
            displays = m_data->displays;
        }
        if (displays.size() > 1) {
            Add(Row::Screens, L"");
        }
        for (auto& d : displays) {
            Heading(d.name + (d.primary && displays.size() > 1 ? std::wstring(L"  ·  ") + T(L"główny") : L""));
            std::vector<std::wstring> sizes, rates, scales;
            std::vector<sys::Mode> bySize, byRate;
            int size = 0, rate = 0, scale = 0;
            for (auto& m : d.modes) {
                if (std::none_of(bySize.begin(), bySize.end(), [&](auto& o) { return o.w == m.w && o.h == m.h; })) {
                    if (m.w == d.now.w && m.h == d.now.h) {
                        size = (int)bySize.size();
                    }
                    bySize.push_back(m);
                    sizes.push_back(Format(L"%u × %u", m.w, m.h));
                }
                if (m.w == d.now.w && m.h == d.now.h) {
                    if (m.hz == d.now.hz) {
                        rate = (int)byRate.size();
                    }
                    byRate.push_back(m);
                    rates.push_back(Format(L"%u Hz", m.hz));
                }
            }
            Menu(T(L"Rozdzielczość"), sizes, size, [this, d, bySize](int i) { TryMode(d, bySize[i]); });
            Menu(T(L"Odświeżanie"), rates, rate, [this, d, byRate](int i) { TryMode(d, byRate[i]); });
            BuildScreen(d, displays.size() > 1);
            for (int one : d.scales) {
                if (one == d.scale) {
                    scale = (int)scales.size();
                }
                scales.push_back(Format(L"%d%%", one) + (one == d.recommended ? std::wstring(L"  ·  ") + T(L"zalecana") : L""));
            }
            if (!scales.empty()) {
                Menu(T(L"Skala"), scales, scale, [this, d](int i) {
                    sys::SetScale(d, d.scales[i]);
                    Load();
                });
            }
        }
        BuildScreens(displays);
    }
    // Back by itself if one can't see anything then.
    void TryMode(const sys::Display& d, const sys::Mode& mode) {
        if (mode == d.now || !sys::SetMode(d.device, mode)) {
            return;
        }
        m_turned = -1;
        m_asking = Ask::Mode;
        m_before = d.now, m_beforeOn = d.device;
        m_seconds = 12;
        SetTimer(m_window, kCount, 1000, nullptr);
        Load();
    }

    void BuildWallpaper() {
        Add(Row::Hero, L"");
        Row& pick = Add(Row::Button, T(L"Własne zdjęcie"), true);
        pick.value = T(L"Wybierz...");
        pick.action = [this] { PickWallpaper(); };
        const std::vector<std::wstring> how{T(L"Wypełnij"), T(L"Dopasuj"), T(L"Rozciągnij"), T(L"Sąsiadująco"), T(L"Wyśrodkuj"), T(L"Na wszystkie ekrany")};
        static const DESKTOP_WALLPAPER_POSITION positions[] = {DWPOS_FILL, DWPOS_FIT, DWPOS_STRETCH, DWPOS_TILE, DWPOS_CENTER, DWPOS_SPAN};
        ComPtr<IDesktopWallpaper> wall = Wall();
        DESKTOP_WALLPAPER_POSITION now = DWPOS_FILL;
        if (wall) {
            wall->GetPosition(&now);
        }
        Menu(T(L"Dopasowanie"), how, (int)(std::find(std::begin(positions), std::end(positions), now) - std::begin(positions)) % 6, [](int i) {
            if (ComPtr<IDesktopWallpaper> w = Wall()) {
                w->SetPosition(positions[i]);
            }
        });
        BuildSlides();
        Heading(T(L"Z Windows"));
        Add(Row::Wall, L"");

    }
    static ComPtr<IDesktopWallpaper> Wall() {
        ComPtr<IDesktopWallpaper> wall;
        CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&wall));
        return wall;
    }
    void SetWallpaper(const std::wstring& path) {
        if (ComPtr<IDesktopWallpaper> wall = Wall()) {
            wall->SetWallpaper(nullptr, path.c_str());
        }
        m_wallpaper = path;
        Invalidate();
    }
    void PickWallpaper() {
        ComPtr<IFileOpenDialog> dialog;
        const COMDLG_FILTERSPEC types[] = {{T(L"Obrazy"), L"*.jpg;*.jpeg;*.png;*.bmp;*.webp;*.heic;*.tif"}};
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
            return;
        }
        dialog->SetFileTypes(1, types);
        ComPtr<IShellItem> item;
        PWSTR path = nullptr;
        const DuringDialog alive;
        if (SUCCEEDED(dialog->Show(m_window)) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            SetWallpaper(path);
        }
        CoTaskMemFree(path);
    }

    void BuildSound() {
        std::vector<sys::SoundDevice> out, in;
        {
            std::lock_guard lock(m_data->mutex);
            out = m_data->speakers, in = m_data->microphones;
        }
        auto volume = [this](EDataFlow flow, PCWSTR name) {
            Slider(name, [this, flow] { return m_volume[flow]; }, [this, flow](float x) {
                m_volume[flow] = x;
                if (auto v = sys::VolumeOf(flow)) {
                    v->SetMasterVolumeLevelScalar(x, nullptr);
                    v->SetMute(FALSE, nullptr);
                }
            }, [this, flow] { return Format(L"%d%%", (int)std::lround(m_volume[flow] * 100)); });
        };
        auto list = [this](const std::vector<sys::SoundDevice>& devices) {
            for (size_t i = 0; i < devices.size(); i++) {
                Row& row = Add(Row::Check, devices[i].name, i == 0);
                row.chosen = devices[i].current;
                row.action = [this, id = devices[i].id] {
                    sys::UseSoundDevice(id);
                    Load();
                };
            }
        };
        ReadVolumes();
        Heading(T(L"Wyjście"));
        if (!out.empty()) {
            volume(eRender, T(L"Głośność"));
            Toggle(T(L"Wycisz"), [this] { return m_muted; }, [this](bool on) {
                m_muted = on;
                if (auto v = sys::VolumeOf(eRender)) {
                    v->SetMute(on, nullptr);
                }
            });
        }
        list(out);
        Heading(T(L"Wejście"));
        if (!in.empty()) {
            volume(eCapture, T(L"Czułość mikrofonu"));
        }
        list(in);
        BuildSounds();
    }
    void ReadVolumes() {
        for (EDataFlow flow : {eRender, eCapture}) {
            if (auto v = sys::VolumeOf(flow)) {
                BOOL muted = FALSE;
                v->GetMasterVolumeLevelScalar(&m_volume[flow]);
                if (flow == eRender && SUCCEEDED(v->GetMute(&muted))) {
                    m_muted = muted;
                }
            }
        }
    }

    void BuildNetwork() {
        sys::NetworkState net;
        {
            std::lock_guard lock(m_data->mutex);
            net = m_data->network;
        }
        const int wifi = m_controls.Get().wifi;
        if (m_page == kNetwork) {
            BuildNetworkMore(net);
            return;
        }
        if (net.hasWifi || wifi >= 0) {
            Toggle(L"Wi-Fi", [this] { return m_controls.Get().wifi == 1; }, [this](bool) {
                m_controls.Do(Controls::kWifi);
                SetTimer(m_window, kLive, 1000, nullptr);
            });
            bool first = true, other = false;
            for (auto& n : net.networks) {
                if (!n.connected && !n.known && !other) {
                    other = true;
                    Heading(T(L"Inne sieci"));
                }
                Row& row = Add(Row::Check, n.name, first);
                first = false;
                row.icon = n.signal;
                row.chosen = n.connected;
                if (n.connected) {
                    m_tried.erase(n.name);
                }
                row.hint = n.connected ? T(L"Połączono") : n.known ? T(L"Zapamiętana") : L"";
                row.part = n.secure ? 1.0f : 0.0f;
                row.action = [this, n] { Join(n); };
            }
            if (net.denied) {
                Row& row = Leads(T(L"Windows pokaże sieci po włączeniu lokalizacji"), kAccess, L"location", true);
                row.hint = L"";
            }
        }
        if (!net.hasWifi && wifi < 0 && m_data->loaded) {
            Info(T(L"Ten komputer nie ma Wi-Fi"), L"", true);
        }
        Leads(T(L"Szczegóły połączenia"), kNetwork, L"", true);
    }
    void Join(const sys::Network& n) {
        if (n.connected) {
            sys::Wlan().Disconnect();
            Load();
        } else if (!n.secure || (n.known && !(n.phrase && m_tried.contains(n.name)))) {
            m_tried.insert(n.name);
            sys::Wlan().Connect(n, L"");
            Load();
        } else {
            // Also when it's known but didn't connect: a wrong password is kept by Windows too.
            m_asking = Ask::Password;
            m_joining = n;
            m_failed = n.known;
            m_joining.known = false;
            m_password.Set(L"");
            m_password.placeholder = T(L"Hasło");
            Invalidate();
        }
    }

    void BuildBluetooth();
    void LookNearby();

    void PowerMenu(PCWSTR name, const GUID& group, const GUID& what, bool battery, bool newCard = false) {
        static const int minutes[] = {1, 2, 3, 5, 10, 15, 20, 30, 45, 60, 120, 180, 300, 0};
        const int now = sys::PowerSeconds(group, what, battery);
        if (now < 0) {
            return;
        }
        std::vector<std::wstring> items;
        std::vector<int> seconds;
        int chosen = -1;
        for (int m : minutes) {
            if (chosen < 0 && (m == 0 ? true : now && now < m * 60)) {
                if (m * 60 != now) {
                    chosen = (int)items.size();  // One of its own.
                    items.push_back(Format(T(L"%d min"), now / 60));
                    seconds.push_back(now);
                }
            }
            if (m * 60 == now) {
                chosen = (int)items.size();
            }
            items.push_back(m == 0 ? T(L"Nigdy") : m >= 60 ? Format(T(L"%d godz."), m / 60) : Format(T(L"%d min"), m));
            seconds.push_back(m * 60);
        }
        Menu(name, items, std::max(0, chosen), [this, &group, &what, battery, seconds](int i) {
            sys::SetPowerSeconds(group, what, battery, seconds[i]);
            Build();
        }, newCard);
    }
    void BuildPower() {
        SYSTEM_POWER_STATUS power{};
        const bool battery = GetSystemPowerStatus(&power) && !(power.BatteryFlag & 128) && power.BatteryLifePercent <= 100;
        if (battery) {
            Info(T(L"Bateria"), Format(L"%d%%", power.BatteryLifePercent) + (power.ACLineStatus == 1 ? T(L", ładuje się") : L""));
            Heading(T(L"Na baterii"));
            PowerMenu(T(L"Wyłącz ekran po"), sys::kVideo, sys::kVideoOff, true);
            PowerMenu(T(L"Uśpij komputer po"), sys::kSleep, sys::kStandby, true);
            Heading(T(L"Pod prądem"));
        }
        PowerMenu(T(L"Wyłącz ekran po"), sys::kVideo, sys::kVideoOff, false);
        PowerMenu(T(L"Uśpij komputer po"), sys::kSleep, sys::kStandby, false);
        BuildPowerMore(battery);
    }

    void BuildMouse() {
        Slider(T(L"Szybkość wskaźnika"), [] { return (sys::Parameter<int>(SPI_GETMOUSESPEED, 10) - 1) / 19.0f; },
               [](float x) { sys::Keep(SPI_SETMOUSESPEED, 0, (void*)(ULONG_PTR)std::lround(1 + x * 19)); });
        Toggle(T(L"Przyspieszenie wskaźnika"), [] {
            int m[3]{};
            SystemParametersInfoW(SPI_GETMOUSE, 0, m, 0);
            return m[2] != 0;
        }, [](bool on) {
            int m[3] = {on ? 6 : 0, on ? 10 : 0, on ? 1 : 0};
            sys::Keep(SPI_SETMOUSE, 0, m);
        });
        Slider(T(L"Szybkość podwójnego kliknięcia"), [] { return std::clamp((900 - (int)GetDoubleClickTime()) / 700.0f, 0.0f, 1.0f); },
               [](float x) { sys::Keep(SPI_SETDOUBLECLICKTIME, (UINT)std::lround(900 - x * 700), nullptr); });
        Menu(T(L"Główny przycisk"), {T(L"Lewy"), T(L"Prawy")}, GetSystemMetrics(SM_SWAPBUTTON) ? 1 : 0, [this](int i) {
            sys::Keep(SPI_SETMOUSEBUTTONSWAP, (UINT)i, nullptr);
            Build();
        }, true);
        Slider(T(L"Przewijanie"), [] { return (std::clamp(sys::Parameter<int>(SPI_GETWHEELSCROLLLINES, 3), 1, 20) - 1) / 19.0f; },
               [](float x) { sys::Keep(SPI_SETWHEELSCROLLLINES, (UINT)std::lround(1 + x * 19), nullptr); },
               [] { return files::Count(std::clamp(sys::Parameter<int>(SPI_GETWHEELSCROLLLINES, 3), 1, 20), T(L"wiersz"), T(L"wiersze"), T(L"wierszy")); });
        Row& cursor = Add(Row::Link, T(L"Szklany kursor Furtheris"), true);
        cursor.action = [this] { OpenFurtheris(2); };
        Leads(T(L"Rozmiar wskaźnika Windows"), kEase);
        if (m_hasPad) {
            Leads(T(L"Gładzik"), kTouchpad);
        } else {
            Windows(T(L"Gładzik"), L"ms-settings:devices-touchpad");
        }
    }

    void BuildKeyboard() {
        Slider(T(L"Szybkość powtarzania"), [] { return std::clamp(sys::Parameter<DWORD>(SPI_GETKEYBOARDSPEED, 31) / 31.0f, 0.0f, 1.0f); },
               [](float x) { sys::Keep(SPI_SETKEYBOARDSPEED, (UINT)std::lround(x * 31), nullptr); });
        Menu(T(L"Powtarzaj po"), {T(L"Bardzo krótko"), T(L"Krótko"), T(L"Długo"), T(L"Bardzo długo")}, std::clamp(sys::Parameter<int>(SPI_GETKEYBOARDDELAY, 1), 0, 3),
             [this](int i) {
                 sys::Keep(SPI_SETKEYBOARDDELAY, (UINT)i, nullptr);
                 Build();
             });
        Slider(T(L"Miganie kursora tekstu"), [] { return std::clamp((1200 - (int)std::min(GetCaretBlinkTime(), 1200u)) / 1000.0f, 0.0f, 1.0f); }, [](float x) {
            const UINT time = (UINT)std::lround(1200 - x * 1000);
            SetCaretBlinkTime(time);
            const std::wstring text = Format(L"%u", time);
            RegSetKeyValueW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"CursorBlinkRate", REG_SZ, text.c_str(), (DWORD)(text.size() + 1) * sizeof(WCHAR));
        });
        Heading(T(L"Układy klawiatury"));
        BuildLayoutsInUse();
    }

    void BuildTime() {
        SYSTEMTIME now;
        GetLocalTime(&now);
        WCHAR text[128] = L"";
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &now, nullptr, text, ARRAYSIZE(text));
        Info(T(L"Godzina"), text);
        Info(T(L"Data"), clock_face::DateText(now, L"dddd, d MMMM yyyy"));
        TIME_ZONE_INFORMATION zone{};
        const DWORD part = GetTimeZoneInformation(&zone);
        const std::wstring zoneName = part == TIME_ZONE_ID_DAYLIGHT ? zone.DaylightName : zone.StandardName;
        BuildZone(zoneName);
        auto format = [] {
            WCHAR t[80] = L"";
            GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SSHORTTIME, t, ARRAYSIZE(t));
            return std::wstring(t);
        };
        Toggle(T(L"Zegar 24-godzinny"), [format] { return format().find(L'H') != std::wstring::npos; }, [](bool on) {
            SetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_SSHORTTIME, on ? L"HH:mm" : L"h:mm tt");
            SetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_STIMEFORMAT, on ? L"HH:mm:ss" : L"h:mm:ss tt");
            sys::Tell(L"intl");
        }, true);
        BuildTimeMore();
    }

    void BuildApps() {
        std::vector<sys::Installed> apps;
        {
            std::lock_guard lock(m_data->mutex);
            apps = m_data->apps;
        }
        Leads(T(L"Aplikacje domyślne"), kDefaults).sign = kApps;
        Leads(T(L"Rzeczy otwierane"), kStart).sign = kStart;
        if (!apps.empty()) {
            Heading(files::Count(apps.size(), T(L"program"), T(L"programy"), T(L"programów")));
        }
        for (auto& app : apps) {
            Row& row = Add(Row::Button, app.name);
            row.hint = app.publisher + (app.size ? (app.publisher.empty() ? L"" : L"  ·  ") + files::FormatSize(app.size) : L"");
            row.value = T(L"Odinstaluj...");
            row.action = [this, app] {
                Question(Format(T(L"Odinstalować „%s”?"), app.name.c_str()), T(L"Otworzy się deinstalator tego programu."), T(L"Odinstaluj"), [app] {
                    return std::wstring(sys::Uninstall(app) ? L"" : T(L"Nie udało się uruchomić deinstalatora."));
                });
            };
        }
        BuildStoreApps();
    }

    void BuildStart() {
        const std::vector<sys::Starter> all = sys::Starters();
        for (auto& one : all) {
            std::wstring name = one.name;
            if (one.folder && name.find_last_of(L'.') != std::wstring::npos) {
                name = name.substr(0, name.find_last_of(L'.'));
            }
            auto state = std::make_shared<bool>(one.on);
            Toggle(name, [state] { return *state; }, [state, one](bool on) {
                *state = on;
                sys::SetStarter(one, on);
            });
        }
        if (all.empty()) {
            Info(T(L"Nic nie otwiera się samo"), L"");
        }
        BuildSharedStart();
    }

    void BuildDisk() {
        for (auto& drive : files::Drives()) {
            if (!drive.total) {
                continue;
            }
            Row& row = Add(Row::Bar, drive.name, true);
            row.part = 1 - (float)((double)drive.free / drive.total);
            row.value = files::FormatSize(drive.free) + T(L" wolne") + L" / " + files::FormatSize(drive.total);
        }
        SHQUERYRBINFO bin{};
        bin.cbSize = sizeof(bin);
        if (SUCCEEDED(SHQueryRecycleBinW(nullptr, &bin))) {
            Row& row = Add(Row::Button, T(L"Kosz"), true);
            row.hint = bin.i64NumItems ? files::FormatSize((unsigned long long)bin.i64Size) : T(L"Pusty");
            row.value = T(L"Opróżnij...");
            row.action = [this] {
                SHEmptyRecycleBinW(m_window, nullptr, 0);
                Build();
            };
        }
        BuildDiskMore();
    }

    void BuildEase() {
        Toggle(T(L"Animacje w oknach"), [] { return sys::Parameter<BOOL>(SPI_GETCLIENTAREAANIMATION, TRUE) != FALSE; },
               [](bool on) { sys::Keep(SPI_SETCLIENTAREAANIMATION, 0, (void*)(ULONG_PTR)on); });
        Toggle(T(L"Cień pod kursorem"), [] { return sys::Parameter<BOOL>(SPI_GETCURSORSHADOW, TRUE) != FALSE; },
               [](bool on) { sys::Keep(SPI_SETCURSORSHADOW, 0, (void*)(ULONG_PTR)on); });
        Slider(T(L"Grubość kursora tekstu"), [] { return (std::clamp(sys::Parameter<DWORD>(SPI_GETCARETWIDTH, 1), 1ul, 10ul) - 1) / 9.0f; },
               [](float x) { sys::Keep(SPI_SETCARETWIDTH, 0, (void*)(ULONG_PTR)std::lround(1 + x * 9)); },
               [] { return Format(L"%u px", sys::Parameter<DWORD>(SPI_GETCARETWIDTH, 1)); });
        Toggle(T(L"Klawisze trwałe po pięciu naciśnięciach Shift"), [] {
            STICKYKEYS keys{sizeof(keys), 0};
            SystemParametersInfoW(SPI_GETSTICKYKEYS, sizeof(keys), &keys, 0);
            return (keys.dwFlags & SKF_HOTKEYACTIVE) != 0;
        }, [](bool on) {
            STICKYKEYS keys{sizeof(keys), 0};
            SystemParametersInfoW(SPI_GETSTICKYKEYS, sizeof(keys), &keys, 0);
            keys.dwFlags = on ? keys.dwFlags | SKF_HOTKEYACTIVE : keys.dwFlags & ~SKF_HOTKEYACTIVE;
            sys::Keep(SPI_SETSTICKYKEYS, sizeof(keys), &keys);
        }, true);
        BuildEaseMore();
    }

    void BuildAbout() {
        Add(Row::Hero, m_about.computer);
        Info(T(L"Procesor"), m_about.processor);
        Info(T(L"Pamięć"), Format(L"%.0f GB", std::ceil(m_about.memory / (double)(1 << 30))));
        Info(T(L"Karta graficzna"), m_about.graphics);
        Info(L"Windows", m_about.windows, true);
        Info(T(L"Kompilacja"), m_about.build);
        const ULONGLONG minutes = GetTickCount64() / 60000;
        Info(T(L"Włączony od"), minutes >= 1440 ? Format(T(L"%d dni %d godz."), (int)(minutes / 1440), (int)(minutes / 60 % 24))
                                                : Format(T(L"%d godz. %d min"), (int)(minutes / 60), (int)(minutes % 60)));
        BuildAboutMore();
        Windows(T(L"Odzyskiwanie i przywracanie"), L"ms-settings:recovery");
    }

    // The rest is in settings_pages.h.
    struct Access {
        std::wstring what, name;
        int sign;
    };
    static std::vector<Access> Accesses();
    static std::wstring AccessName(const std::wstring& what);
    void BuildMore();
    void BuildScreens(const std::vector<sys::Display>& displays);
    void BuildScreen(const sys::Display& d, bool several);
    void BuildSlides();
    void BuildSounds();
    void BuildNetworkMore(const sys::NetworkState& net);
    void BuildPowerMore(bool battery);
    void BuildLayoutsInUse();
    void BuildZone(const std::wstring& name);
    void BuildTimeMore();
    void BuildStoreApps();
    void BuildSharedStart();
    void BuildDiskMore();
    void BuildEaseMore();
    void BuildAboutMore();
    void BuildGeneral();
    void BuildNotifications();
    void BuildNotifier();
    void BuildFocus();
    void BuildLock();
    void BuildUsers();
    void BuildAccount();
    void BuildTouchpad();
    void BuildPrinters();
    void BuildLanguage();
    void BuildPrivacy();
    void BuildAccess();
    void BuildVpn();
    void BuildProxy();
    void BuildHotspot();
    void BuildFonts();
    void BuildStartMenu();
    void BuildDefaults();
    void BuildLayouts();
    void BuildTyping();
    void BuildCaptions();
    void BuildUpdate();
    void BuildHistory();
    void BuildNight();
    void BuildWindows();
    void BuildGames();
    void Later(std::function<std::wstring()> work);
    void ForAll(const std::wstring& what, const std::wstring& value, const std::wstring& more = L"");
    void PickLockPicture();
    void PickFont();
    void PickSlides();

    // ---- Slow answers, from another thread ----

    struct Data {
        std::mutex mutex;
        std::vector<sys::SoundDevice> speakers, microphones;
        std::vector<sys::Display> displays;
        std::vector<sys::Installed> apps;
        std::vector<bluetooth::Device> devices, nearby;
        std::atomic<bool> searching = false;
        std::vector<std::wstring> walls;
        sys::NetworkState network;
        std::vector<sys::Notifier> notifiers;
        std::vector<sys::Allowed> allowed;
        sys::Safety safety;
        std::vector<sys::Vpn> vpns;
        std::vector<sys::AdapterDns> dns;
        sys::Hotspot hotspot;
        std::vector<sys::FontFamily> fonts;
        std::vector<sys::StoreApp> store;
        std::vector<sys::StoreStarter> storeStarters;
        std::vector<sys::Layout> layouts;
        std::vector<sys::Zone> zones;
        std::vector<sys::Region> regions;
        std::vector<sys::Printer> printers;
        std::vector<sys::Person> people;
        sys::Updates updates;
        sys::Space space;
        std::vector<std::wstring> said;  // By what was done meanwhile.
        std::atomic<bool> looking = false, counting = false, gone = false;
        std::atomic<int> working = 0;
        std::atomic<bool> loaded = false;
        std::atomic<int> running = 0;
    };
    void Load() {
        const Page page = m_page;
        static const std::set<int> slow{kSound, kDisplays, kApps, kBluetooth, kNetwork, kWifi, kWallpaper, kNotifications, kAccess, kPrivacy, kVpn, kHotspot, kFonts, kStart,
                                        kLayouts, kTime, kLanguage, kPrinters, kUsers, kHistory};
        if (!slow.contains(page)) {
            return;
        }
        m_data->running++;
        std::thread([data = m_data, page, window = m_window, first = !m_scanned, what = m_what] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            auto put = [&](auto Data::*where, auto&& what) {
                std::lock_guard lock(data->mutex);
                (*data).*where = std::move(what);
            };
            if (page == kSound) {
                put(&Data::speakers, sys::SoundDevices(eRender));
                put(&Data::microphones, sys::SoundDevices(eCapture));
            } else if (page == kDisplays) {
                put(&Data::displays, sys::Displays());
            } else if (page == kApps) {
                put(&Data::apps, sys::InstalledApps());
                put(&Data::store, sys::StoreApps());
            } else if (page == kBluetooth) {
                put(&Data::devices, bluetooth::Paired());
            } else if (LoadMore(*data, page, what)) {
                // Done.
            } else if (page == kNetwork || page == kWifi) {
                if (page == kNetwork) {
                    put(&Data::dns, sys::AdaptersDns());
                    put(&Data::vpns, sys::Vpns());
                }
                sys::NetworkState net;
                sys::Wlan wlan;
                net.adapters = sys::Adapters();
                net.hasWifi = wlan.there;
                if (wlan.there) {
                    if (first) {
                        wlan.Scan();
                    }
                    net.denied = wlan.List(net.networks) == ERROR_ACCESS_DENIED;
                }
                put(&Data::network, std::move(net));
            } else {
                std::vector<std::wstring> walls;
                WCHAR windows[MAX_PATH];
                GetWindowsDirectoryW(windows, MAX_PATH);
                std::vector<std::wstring> folders{std::wstring(windows) + L"\\Web\\Wallpaper", std::wstring(windows) + L"\\Web\\Screen"};
                for (size_t i = 0; i < folders.size() && i < 40 && walls.size() < 60; i++) {
                    files::Each(std::wstring(folders[i]), [&](const WIN32_FIND_DATAW& found) {
                        const std::wstring path = files::Join(folders[i], found.cFileName);
                        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                            folders.push_back(path);
                        } else if (Thumbs::IsImage(files::FromFind(folders[i], found).Extension())) {
                            walls.push_back(path);
                        }
                        return true;
                    });
                }
                put(&Data::walls, std::move(walls));
            }
            data->loaded = true;
            data->running--;
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
            PostMessageW(window, kLoaded, page, 0);
        }).detach();
    }

    static bool LoadMore(Data& data, int page, const std::wstring& what);

    // ---- Where everything is ----

    static bool In(const D2D_RECT_F& r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
    float Left() const { return kSide * m_scale; }
    // The cards don't get wider than one can read easily.
    void Cards(float& left, float& right) const {
        const float s = m_scale, l = Left() + 22 * s, r = Width() - 22 * s, extra = std::max(0.0f, r - l - kMost * s) / 2;
        left = l + extra, right = r - extra;
    }
    int WallsInRow() const { return 3; }
    float NoteHeight(const std::wstring& text, float width) const;
    D2D_RECT_F Dot(int i, const Row& row, float right) const;
    void PaintSpace(Pen& pen, const Palette& c, const Row& row, float left, float top, float right);
    float WallHeight() const {
        float left, right;
        Cards(left, right);
        return (right - left - 2 * 12 * m_scale) / 3 * 0.62f + 12 * m_scale;
    }

    void Arrange() {
        const float s = m_scale;
        float left, right, y = 68 * s;
        Cards(left, right);
        for (auto& row : m_rows) {
            if (row.first && &row != &m_rows[0]) {
                y += row.kind == Row::Title ? 10 * s : 14 * s;
            }
            float high = 42;
            switch (row.kind) {
                case Row::Title: high = 26; break;
                case Row::Bar: high = 66; break;
                case Row::Space: high = 118; break;
                case Row::Dots: high = 54; break;
                case Row::Note: high = NoteHeight(row.name, right - left) / s; break;
                case Row::Theme: high = 150; break;
                case Row::Screens: high = 190; break;
                case Row::Head: high = 160; break;
                case Row::Hero: high = m_page == kWallpaper ? 236.0f : 150.0f; break;
                case Row::Wall: {
                    std::lock_guard lock(m_data->mutex);
                    high = ((m_data->walls.size() + 2) / 3) * WallHeight() / s;
                    break;
                }
                default: high = row.hint.empty() ? 42 : 54;
            }
            row.top = y;
            row.bottom = y + high * s;
            y = row.bottom;
            if (row.kind == Row::Title) {
                y -= 10 * s;  // Close to its card.
            }
        }
        m_full = y + 24 * s;
        m_scrollTo = std::clamp(m_scrollTo, 0.0f, std::max(0.0f, m_full - Height()));
    }

    Palette Colors() const override {
        Palette c = Palette::Now();
        if (!c.dark) {
            // The cards are white here, and what's around them isn't.
            c.back = c.bar = {0.957f, 0.957f, 0.962f};
            c.pill = {0.995f, 0.995f, 1.0f};
        }
        return c;
    }
    std::vector<GlassPanel> Panels(float w, float h) override {
        const float s = m_scale;
        m_barTop = 10 * s, m_barHeight = 40 * s;
        m_sideRect = {0, 0, kSide * s, h};
        m_navRect = {Left() + 9 * s, 10 * s, Left() + 89 * s, 50 * s};
        m_backRect = {m_navRect.left, m_navRect.top, m_navRect.left + 40 * s, m_navRect.bottom};
        m_forwardRect = {m_navRect.left + 40 * s, m_navRect.top, m_navRect.right, m_navRect.bottom};
        m_searchRect = {11 * s, 62 * s, m_sideRect.right - 11 * s, 93 * s};
        // The list at the side.
        m_entries.clear();
        float y = m_searchRect.bottom + 12 * s;
        auto entry = [&](int page, std::wstring name, std::wstring under, float high) {
            m_entries.push_back({{m_sideRect.left + 11 * s, y, m_sideRect.right - 11 * s, y + high * s}, page, std::move(name), std::move(under)});
            y += (high + 1) * s;
        };
        if (m_search.text.find_first_not_of(L' ') == std::wstring::npos) {
            entry(kAccount, m_about.user, T(L"Konto"), 46);
            m_entries.back().user = true;
            y += 8 * s;
            for (int page : Order()) {
                if (page == kPages) {
                    y += 12 * s;
                } else if (page != kTouchpad || m_hasPad) {
                    entry(page, NameOf(page), L"", 34);
                }
            }
        } else {
            std::vector<int> there;
            for (int page : Order()) {
                if (page != kPages && (page != kTouchpad || m_hasPad) && files::MatchesName(NameOf(page), m_search.text)) {
                    entry(page, NameOf(page), L"", 34);
                    there.push_back(page);
                }
            }
            for (auto& [word, page] : Words()) {
                if (files::MatchesName(word, m_search.text)) {
                    entry(page, word, NameOf(page), 42);
                }
            }
        }
        m_sideMax = std::max(0.0f, y - (m_sideRect.bottom - 10 * s));
        if (m_reveal) {
            // The part that is open is always in sight.
            m_reveal = false;
            for (auto& e : m_entries) {
                if (e.page == SideOf(m_page) && !e.user) {
                    m_sideScroll = std::clamp(m_sideScroll, e.r.bottom - m_sideRect.bottom + 24 * s, std::max(0.0f, e.r.top - m_searchRect.bottom - 24 * s));
                }
            }
        }
        m_sideScroll = std::clamp(m_sideScroll, 0.0f, m_sideMax);
        for (auto& e : m_entries) {
            e.r.top -= m_sideScroll, e.r.bottom -= m_sideScroll;
        }
        return {GlassPanel::Flat(GlassPanel::Side, m_sideRect), GlassPanel::Flat(GlassPanel::Bar, {m_sideRect.right, 0, w, 58 * s}),
                GlassPanel::Flat(GlassPanel::Pill, m_navRect)};
    }

    // ---- What it looks like ----

    D2D_RECT_F MenuButton(const Row& row, float right) const {
        const float s = m_scale, y = (row.top + row.bottom) / 2 - m_scroll.x;
        const std::wstring text = row.kind == Row::Button ? row.value : row.items.empty() ? L"" : row.items[std::clamp(row.chosen, 0, (int)row.items.size() - 1)];
        const float width = std::min(Ui::Width(text, 13.5f * s) + (row.kind == Row::Button ? 26 : 42) * s, 300 * s);
        return {right - 12 * s - width, y - 14 * s, right - 12 * s, y + 14 * s};
    }
    void Track(float right, float& from, float& to) const { from = right - 286 * m_scale, to = right - 86 * m_scale; }

    void PaintContent(Pen& pen, const Palette& c, float, float h) override {
        const float s = m_scale;
        float left, right;
        m_draws.clear();
        m_thumbs.Begin();
        m_art.Begin();
        Arrange();
        Cards(left, right);
        for (size_t i = 0; i < m_rows.size(); i++) {
            const Row& row = m_rows[i];
            if (row.kind == Row::Title || row.kind == Row::Wall || row.kind == Row::Note || !row.first) {
                continue;
            }
            size_t end = i;
            while (!m_rows[end].last && end + 1 < m_rows.size()) {
                end++;
            }
            const D2D_RECT_F r{left, row.top - m_scroll.x, right, m_rows[end].bottom - m_scroll.x};
            if (r.bottom > 0 && r.top < h) {
                pen.Fill(r, 13 * s, c.card);
            }
        }
        for (size_t i = 0; i < m_rows.size(); i++) {
            Row& row = m_rows[i];
            const float top = row.top - m_scroll.x, bottom = row.bottom - m_scroll.x;
            if (bottom < 0 || top > h) {
                continue;
            }
            if (!row.first && row.kind != Row::Title) {
                pen.Fill({left + 12 * s, top - 0.5f * s, right - 12 * s, top + 0.5f * s}, 0, c.line);
            }
            PaintRow(pen, c, row, (int)i, left, top, right, bottom);
        }
        if (m_page == kFurtheris) {
            pen.Text(T(L"Ustawienia Furtheris są w osobnym oknie"), {left, 80 * s, right, 120 * s}, 14 * s, c.Ink(0.5f), false, Ui::Center);
        }
    }

    void PaintRow(Pen& pen, const Palette& c, Row& row, int index, float left, float top, float right, float bottom) {
        const float s = m_scale, y = (top + bottom) / 2, in = left + 13 * s;
        const bool focus = m_showFocus && m_focus == index, hot = m_hotRow == index;
        const Color ring = theme::Ring();
        const bool leads = row.picture.size() || row.sign >= 0;
        if (leads && row.kind != Row::Head) {
            const D2D_RECT_F at{in, std::round(y - 13 * s), in + 26 * s, std::round(y - 13 * s) + 26 * s};
            row.sign >= 0 ? PaintPageIcon(pen, row.sign, at) : Picture(row.picture, at, 64);
        }
        auto name = [&](float from, float until) {
            from += leads ? 38 * s : 0;
            if (row.hint.empty()) {
                pen.Text(row.name, {from, top, until, bottom}, 14 * s, c.Ink(0.94f));
            } else {
                pen.Text(row.name, {from, y - 20 * s, until, y + 1 * s}, 13.5f * s, c.Ink(0.92f));
                pen.Text(row.hint, {from, y, until, y + 19 * s}, 11.5f * s, c.Ink(0.5f));
            }
        };
        switch (row.kind) {
            case Row::Head: {
                const float x = (left + right) / 2, icon = top + 54 * s, half = 27 * s;
                PaintPageIcon(pen, m_page, {x - half, icon - half, x + half, icon + half});
                pen.Text(row.name, {left, icon + 34 * s, right, icon + 70 * s}, 24 * s, c.Ink(0.95f), true, Ui::Center);
                pen.Text(row.hint, {left, icon + 67 * s, right, icon + 89 * s}, 13 * s, c.Ink(0.6f), false, Ui::Center);
                break;
            }
            case Row::Title:
                pen.Text(row.name, {left + 4 * s, top - 4 * s, right, bottom - 10 * s}, 13 * s, c.Ink(0.62f), true);
                break;
            case Row::Note:
                pen.Text(row.name, {left + 4 * s, top, right - 4 * s, bottom}, 12 * s, c.Ink(0.55f), false, Ui::Left, true);
                break;
            case Row::Dots:
                name(in, right - 250 * s);
                for (int i = 0; i < theme::kLookCount; i++) {
                    const D2D_RECT_F dot = Dot(i, row, right);
                    const float x = (dot.left + dot.right) / 2, at = (dot.top + dot.bottom) / 2 - m_scroll.x;
                    pen.Dot(x, at, 9 * s, theme::kLooks[i].vivid);
                    if (i == g_settings.accent) {
                        pen.Dot(x, at, 3.4f * s, {1, 1, 1});
                        pen.Arc(x, at, 12 * s, 0, 2 * glyphs::kPi, focus ? ring : c.Ink(0.35f), 1.6f * s);
                    }
                }
                break;
            case Row::Space: PaintSpace(pen, c, row, left, top, right); break;
            case Row::Info: {
                const float width = std::min(Ui::Width(row.name, 14 * s) + (leads ? 58 : 20) * s, (right - left) * (row.value.empty() ? 1 : 0.6f));
                name(in, in + width);
                pen.Text(row.value, {in + width, top, right - 14 * s, bottom}, 13 * s, c.Ink(0.56f), false, Ui::Right);
                break;
            }
            case Row::Toggle: {
                name(in, right - 64 * s);
                const float x0 = right - 52 * s, x1 = right - 12 * s;
                PaintSwitch(pen, c, x1, y, std::clamp(row.knob.x, 0.0f, 1.0f), s);
                if (focus) {
                    pen.Stroke({x0 - 3 * s, y - 12.5f * s, x1 + 3 * s, y + 12.5f * s}, 12.5f * s, ring, 2 * s);
                }
                break;
            }
            case Row::Slider: {
                float from, to;
                Track(right, from, to);
                name(in, from - 16 * s);
                const float at = from + (to - from) * std::clamp(row.get(), 0.0f, 1.0f);
                pen.Fill({from, y - 2 * s, to, y + 2 * s}, 2 * s, c.Ink(0.15f));
                pen.Fill({from, y - 2 * s, std::max(at, from + 4 * s), y + 2 * s}, 2 * s, c.accent);
                pen.Dot(at, y + s, 9.5f * s, {0, 0, 0, 0.18f});
                pen.Dot(at, y, 9 * s, {1, 1, 1});
                if (!c.dark) {
                    pen.Arc(at, y, 9 * s, 0, 2 * glyphs::kPi, {0, 0, 0, 0.16f}, s);
                }
                if (focus) {
                    pen.Arc(at, y, 12 * s, 0, 2 * glyphs::kPi, ring, 2 * s);
                }
                if (row.say) {
                    pen.Text(row.say(), {to, top, right - 14 * s, bottom}, 12.5f * s, c.Ink(0.55f), false, Ui::Right);
                }
                break;
            }
            case Row::Menu:
            case Row::Button: {
                const D2D_RECT_F r = MenuButton(row, right);
                name(in, r.left - 12 * s);
                if (row.kind == Row::Menu) {
                    // Only the round part looks like a button, but all of it is.
                    const float x = r.right - 11 * s;
                    if (hot) {
                        pen.Fill(r, 14 * s, c.Ink(0.06f));
                    }
                    pen.Dot(x, y, 11 * s, c.Ink(c.dark ? 0.10f : 0.08f));
                    pen.Text(row.items.empty() ? L"" : row.items[std::clamp(row.chosen, 0, (int)row.items.size() - 1)], {r.left + 12 * s, r.top, r.right - 28 * s, r.bottom},
                             13.5f * s, c.Ink(0.92f));
                    pen.Path({{x - 3 * s, y - 2.2f * s}, {x, y - 5 * s}, {x + 3 * s, y - 2.2f * s}}, false, c.Ink(0.85f), 1.4f * s);
                    pen.Path({{x - 3 * s, y + 2.2f * s}, {x, y + 5 * s}, {x + 3 * s, y + 2.2f * s}}, false, c.Ink(0.85f), 1.4f * s);
                } else {
                    pen.Fill(r, 14 * s, c.Ink(hot ? 0.17f : c.dark ? 0.11f : 0.08f));
                    pen.Text(row.value, r, 13 * s, c.Ink(0.9f), false, Ui::Center);
                }
                if (focus) {
                    pen.Stroke({r.left - 2 * s, r.top - 2 * s, r.right + 2 * s, r.bottom + 2 * s}, 16 * s, ring, 2 * s);
                }
                break;
            }
            case Row::Link:
                name(in, right - 36 * s - (row.value.empty() ? 0 : 200 * s));
                pen.Text(row.value, {right - 230 * s, top, right - 36 * s, bottom}, 13 * s, c.Ink(0.56f), false, Ui::Right);
                if (hot || focus) {
                    pen.Fill({left + 5 * s, top + 4 * s, right - 5 * s, bottom - 4 * s}, 9 * s, c.Ink(0.05f));
                }
                if (row.out) {
                    // An arrow that leads out, as it opens a window of Windows.
                    const float x = right - 21 * s, k = 3.6f * s;
                    pen.Line(x - k, y + k, x + k, y - k, c.Ink(0.4f), 1.4f * s);
                    pen.Path({{x - k * 0.6f, y - k}, {x + k, y - k}, {x + k, y + k * 0.6f}}, false, c.Ink(0.4f), 1.4f * s);
                } else {
                    glyphs::Chevron(pen, right - 20 * s, y, 14 * s, c.Ink(0.4f), false);
                }
                break;
            case Row::Check: {
                if (hot || focus) {
                    pen.Fill({left + 5 * s, top + 4 * s, right - 5 * s, bottom - 4 * s}, 9 * s, c.Ink(0.05f));
                }
                if (row.chosen) {
                    glyphs::Check(pen, in + 6 * s, y, 15 * s, c.accent);
                }
                name(in + 24 * s, right - 70 * s);
                if (row.icon >= 0) {
                    glyphs::Wifi(pen, right - 26 * s, y, 15 * s, c.Ink(row.icon > 55 ? 0.8f : row.icon > 30 ? 0.55f : 0.32f), false);
                    if (row.part > 0) {
                        glyphs::Lock(pen, right - 52 * s, y - 1 * s, 11 * s, c.Ink(0.45f));
                    }
                }
                break;
            }
            case Row::Bar: {
                pen.Text(row.name, {in, top + 10 * s, right, top + 32 * s}, 13.5f * s, c.Ink(0.92f));
                pen.Text(row.value, {in, top + 10 * s, right - 14 * s, top + 32 * s}, 12.5f * s, c.Ink(0.55f), false, Ui::Right);
                const D2D_RECT_F bar{in, top + 40 * s, right - 14 * s, top + 52 * s};
                pen.Fill(bar, 6 * s, c.Ink(0.12f));
                pen.Fill({bar.left, bar.top, bar.left + std::max(12 * s, (bar.right - bar.left) * row.part), bar.bottom}, 6 * s,
                         row.part > 0.92f ? theme::kFull : c.accent);
                break;
            }
            case Row::Theme: PaintThemes(pen, c, left, top, right); break;
            case Row::Screens: PaintScreens(pen, c, left, top, right, bottom); break;
            case Row::Wall: PaintWalls(left, top); break;
            case Row::Hero:
                if (m_page == kWallpaper) {
                    const float high = bottom - top - 28 * s, wide = high * 16 / 9, x = (left + right) / 2;
                    const D2D_RECT_F r{x - wide / 2, top + 14 * s, x + wide / 2, bottom - 14 * s};
                    pen.Fill({r.left - 4 * s, r.top - 4 * s, r.right + 4 * s, r.bottom + 4 * s}, 6 * s, {0.05f, 0.055f, 0.07f});
                    Picture(m_wallpaper, r, 1024);
                } else {
                    const float x = (left + right) / 2;
                    pen.Stroke({x - 44 * s, top + 22 * s, x + 44 * s, top + 78 * s}, 9 * s, c.Ink(0.75f), 3 * s);
                    pen.Fill({x - 37 * s, top + 29 * s, x + 37 * s, top + 71 * s}, 4 * s, {c.accent.r, c.accent.g, c.accent.b, 0.55f});
                    pen.Line(x - 20 * s, top + 88 * s, x + 20 * s, top + 88 * s, c.Ink(0.75f), 3.4f * s);
                    pen.Text(row.name, {left, top + 100 * s, right, top + 132 * s}, 18 * s, c.Ink(0.95f), true, Ui::Center);
                }
                break;
            default: break;
        }
    }

    D2D_RECT_F ThemeTile(int i, float left, float top, float right) const {
        const float s = m_scale, w = 150 * s, gap = 36 * s, x = (left + right) / 2 + (i ? gap / 2 : -gap / 2 - w);
        return {x, top + 16 * s, x + w, top + 110 * s};
    }
    void PaintThemes(Pen& pen, const Palette& c, float left, float top, float right) {
        const float s = m_scale;
        const bool light = sys::IsLight();
        for (int i = 0; i < 2; i++) {
            const D2D_RECT_F r = ThemeTile(i, left, top, right);
            const bool on = (i == 0) == light;
            // A small desktop with a window and a dock on it.
            pen.Fill(r, 10 * s, i ? Color{0.40f, 0.10f, 0.18f} : Color{0.97f, 0.72f, 0.75f});
            const Color back = i ? Color{0.157f, 0.157f, 0.157f} : Color{1, 1, 1}, side = i ? Color{0.11f, 0.13f, 0.16f} : Color{0.89f, 0.91f, 0.94f};
            const D2D_RECT_F window{r.left + 22 * s, r.top + 16 * s, r.right - 22 * s, r.bottom - 22 * s};
            pen.Fill(window, 6 * s, back);
            pen.Fill({window.left, window.top, window.left + 34 * s, window.bottom}, 6 * s, side);
            pen.Fill({window.left + 28 * s, window.top, window.left + 34 * s, window.bottom}, 0, side);
            for (int k = 0; k < 3; k++) {
                const buttons::Rgb light = buttons::At(k, 0.3f);
                pen.Dot(window.left + (8 + k * 6) * s, window.top + 8 * s, 1.9f * s, {light.r, light.g, light.b});
            }
            const Color ink = i ? Color{1, 1, 1, 0.35f} : Color{0, 0, 0, 0.28f};
            for (int k = 0; k < 3; k++) {
                pen.Line(window.left + 44 * s, window.top + (16 + k * 9) * s, window.right - (14 + k * 10) * s, window.top + (16 + k * 9) * s, ink, 2.4f * s);
            }
            pen.Fill({(r.left + r.right) / 2 - 26 * s, r.bottom - 16 * s, (r.left + r.right) / 2 + 26 * s, r.bottom - 6 * s}, 4 * s, {1, 1, 1, i ? 0.25f : 0.55f});
            if (on) {
                pen.Stroke({r.left - 4 * s, r.top - 4 * s, r.right + 4 * s, r.bottom + 4 * s}, 14 * s, c.accent, 2.6f * s);
            }
            pen.Text(i ? T(L"Ciemny") : T(L"Jasny"), {r.left, r.bottom + 8 * s, r.right, r.bottom + 28 * s}, 13 * s, c.Ink(on ? 0.95f : 0.6f), on, Ui::Center);
        }
    }

    // How the screens stand next to each other. They can be dragged.
    void PaintScreens(Pen& pen, const Palette& c, float left, float top, float right, float bottom);
    struct Placing {
        std::vector<sys::Place> places;
        std::vector<std::wstring> names;
        std::wstring main;
        int held = -1;
        V2 from{}, moved{};
    } m_placing;
    // What one pixel there is here, and where the middle of all of them is.
    struct Plan {
        float k = 0, x = 0, y = 0;
    } m_plan;
    void HoldScreen(float x, float y);
    void DropScreen();

    struct Drawn {
        D2D_RECT_F r;
        ComPtr<ID3D11ShaderResourceView> view;
    };
    // A picture that fills `r`, as good as its own shape allows.
    void Picture(const std::wstring& path, const D2D_RECT_F& r, int size) {
        if (path.empty()) {
            return;
        }
        FileEntry e;
        e.path = path;
        e.name = files::NameOf(path);
        const Thumbs::Picture* picture = m_thumbs.Get(m_surface->Device(), e, size, true);
        if (picture && picture->view) {
            const float w = r.right - r.left, h = r.bottom - r.top, k = std::min(w / picture->width, h / picture->height);
            const float pw = picture->width * k, ph = picture->height * k, x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
            m_draws.push_back({{std::round(x - pw / 2), std::round(y - ph / 2), std::round(x + pw / 2), std::round(y + ph / 2)}, picture->view});
        }
    }
    D2D_RECT_F WallTile(size_t i, float left, float top) const {
        float l, r;
        Cards(l, r);
        const float s = m_scale, w = (r - l - 24 * s) / 3, x = left + (i % 3) * (w + 12 * s), y = top + (i / 3) * WallHeight();
        return {x, y, x + w, y + w * 0.62f};
    }
    void PaintWalls(float left, float top) {
        std::vector<std::wstring> walls;
        {
            std::lock_guard lock(m_data->mutex);
            walls = m_data->walls;
        }
        for (size_t i = 0; i < walls.size(); i++) {
            const D2D_RECT_F r = WallTile(i, left, top);
            if (r.bottom > 0 && r.top < Height()) {
                Picture(walls[i], r, 384);
            }
        }
    }
    void PaintPictures(GlassPainter& painter) override {
        for (auto& draw : m_draws) {
            painter.Picture(draw.r, draw.view.Get(), 1);
        }
        m_draws.clear();
        m_thumbs.End();
    }

    void PaintChrome(Pen& pen, const Palette& c, float, float) override {
        const float s = m_scale;
        m_art.Begin();
        PaintNav(pen, c, {m_backRect, m_forwardRect}, {m_at > 0, m_at + 1 < (int)m_history.size()}, m_hotNav, s);
        if (m_scroll.x > 12 * s) {
            pen.Fill({m_sideRect.right, 58 * s, Width(), 58 * s + std::max(1.0f, std::floor(s))}, 0, c.Ink(0.10f * std::clamp((m_scroll.x / s - 12) / 20, 0.0f, 1.0f)));
        }
        pen.Text(Title(), {m_navRect.right + 16 * s, m_navRect.top, Width() - 16 * s, m_navRect.bottom}, 16 * s, c.Ink(0.95f * std::clamp(NameShown() * 2 - 1, 0.0f, 1.0f)), true);

        PaintSearch(pen, c, m_searchRect, s);
        glyphs::Loupe(pen, m_searchRect.left + 18 * s, (m_searchRect.top + m_searchRect.bottom) / 2, 15 * s, c.Ink(0.65f));
        m_search.Paint(pen, {m_searchRect.left + 34 * s, m_searchRect.top, m_searchRect.right - 12 * s, m_searchRect.bottom}, 14 * s, c, m_searching && m_active, m_blink);

        D2D_RECT_F clip{m_sideRect.left, m_searchRect.bottom + 6 * s, m_sideRect.right, m_sideRect.bottom - 6 * s};
        pen.t->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_ALIASED);
        for (size_t i = 0; i < m_entries.size(); i++) {
            const Entry& e = m_entries[i];
            const float y = (e.r.top + e.r.bottom) / 2;
            const bool here = e.page == SideOf(m_page) && !(m_entries[0].user && i == 0) && e.under.empty();
            if (here) {
                pen.Fill(e.r, 8 * s, c.Ink(c.dark ? 0.185f : 0.12f));
            } else if (m_hotEntry == (int)i) {
                pen.Fill(e.r, 8 * s, c.Ink(0.06f));
            }
            if (m_showFocus && m_focus < 0 && here) {
                pen.Stroke({e.r.left + s, e.r.top + s, e.r.right - s, e.r.bottom - s}, 8 * s, theme::Ring(), 2 * s);
            }
            if (e.user) {
                pen.Dot(e.r.left + 25 * s, y, 17 * s, {0.52f, 0.40f, 0.95f});
                std::wstring letter = e.name.substr(0, 1);
                CharUpperBuffW(letter.data(), (DWORD)letter.size());
                pen.Text(letter, {e.r.left + 8 * s, y - 17 * s, e.r.left + 42 * s, y + 17 * s}, 17 * s, {1, 1, 1}, true, Ui::Center);
                pen.Text(e.name, {e.r.left + 52 * s, y - 18 * s, e.r.right, y + 2 * s}, 13.5f * s, c.Ink(0.95f), true);
                pen.Text(e.under, {e.r.left + 52 * s, y - 1 * s, e.r.right, y + 18 * s}, 11.5f * s, c.Ink(0.55f));
                continue;
            }
            PaintPageIcon(pen, e.page, {e.r.left + 9 * s, y - 11 * s, e.r.left + 31 * s, y + 11 * s});
            if (e.under.empty()) {
                pen.Text(e.name, {e.r.left + 40 * s, e.r.top, e.r.right - 4 * s, e.r.bottom}, 14 * s, c.Ink(0.95f));
            } else {
                pen.Text(e.name, {e.r.left + 40 * s, y - 18 * s, e.r.right - 4 * s, y + 2 * s}, 13.5f * s, c.Ink(0.93f));
                pen.Text(e.under, {e.r.left + 40 * s, y - 1 * s, e.r.right - 4 * s, y + 17 * s}, 11.5f * s, c.Ink(0.5f));
            }
        }
        pen.t->PopAxisAlignedClip();
    }

    // ---- Questions in front of it ----

    enum class Ask { Nothing, Mode, Password, Form };

    // A question of any kind, with fields to fill in or without.
    struct Form {
        std::wstring title, note, yes, error;
        struct Field {
            std::wstring name;
            TextField text;
            bool secret = false;
        };
        std::vector<Field> fields;
        std::function<std::wstring()> done;  // What's wrong, or nothing.
        int at = 0;
        float High() const { return (note.size() > 110 ? 82.0f : 74.0f) + fields.size() * 21; }
    } m_form;
    void Question(std::wstring title, std::wstring note, std::wstring yes, std::function<std::wstring()> done) {
        m_form = {std::move(title), std::move(note), std::move(yes), L"", {}, std::move(done), 0};
        m_asking = Ask::Form;
        Invalidate();
    }
    void Fill(std::wstring title, std::wstring note, std::wstring yes, std::vector<std::tuple<std::wstring, std::wstring, bool>> fields, std::function<std::wstring()> done) {
        Question(std::move(title), std::move(note), std::move(yes), std::move(done));
        for (auto& [name, value, secret] : fields) {
            Form::Field field;
            field.name = name, field.secret = secret;
            field.text.Set(value);
            field.text.SelectAll();
            m_form.fields.push_back(std::move(field));
        }
    }
    std::wstring Written(size_t i) const { return i < m_form.fields.size() ? m_form.fields[i].text.text : L""; }
    D2D_RECT_F FieldRect(size_t i) const {
        const float s = m_scale;
        const D2D_RECT_F r = SheetRect();
        const float y = r.bottom - 60 * s - (m_form.fields.size() - i) * 42 * s;
        return {r.left + 140 * s, y, r.right - 18 * s, y + 32 * s};
    }
    void PaintForm(Pen& pen, const Palette& c);

    D2D_RECT_F SheetRect() const {
        const float s = m_scale, x = Width() / 2, y = Height() / 2, h = m_asking == Ask::Form ? m_form.High() : m_asking == Ask::Password ? 92.0f : 78.0f;
        return {x - 190 * s, y - h * s, x + 190 * s, y + h * s};
    }
    // Something to read, with nothing to cancel.
    bool OnlyYes() const { return m_asking == Ask::Form && m_form.yes == T(L"OK"); }
    D2D_RECT_F SheetButton(int i) const {
        const float s = m_scale;
        const D2D_RECT_F r = SheetRect();
        return i ? D2D_RECT_F{r.right - 130 * s, r.bottom - 48 * s, r.right - 16 * s, r.bottom - 16 * s}
                 : D2D_RECT_F{r.right - 252 * s, r.bottom - 48 * s, r.right - 138 * s, r.bottom - 16 * s};
    }
    std::vector<GlassPanel> SheetPanels(float, float) override {
        return m_asking == Ask::Nothing ? std::vector<GlassPanel>{} : std::vector<GlassPanel>{{SheetRect(), 22 * m_scale, 1.9f, 1}};
    }
    void PaintSheet(Pen& pen, const Palette& c, float, float) override {
        const float s = m_scale;
        const D2D_RECT_F r = SheetRect();
        const bool mode = m_asking == Ask::Mode;
        if (m_asking == Ask::Form) {
            PaintForm(pen, c);
            return;
        }
        pen.Text(mode ? T(L"Zostawić te ustawienia ekranu?") : m_joining.name, {r.left + 20 * s, r.top + 14 * s, r.right - 20 * s, r.top + 42 * s}, 15 * s, c.Ink(0.95f), true);
        pen.Text(mode ? Format(T(L"Za %d s wrócą poprzednie."), m_seconds) : m_failed ? T(L"Nie udało się połączyć. Sprawdź hasło.") : T(L"Ta sieć wymaga hasła."),
                 {r.left + 20 * s, r.top + 42 * s, r.right - 20 * s, r.top + 66 * s}, 13 * s, c.Ink(0.65f));
        if (!mode) {
            const D2D_RECT_F field{r.left + 18 * s, r.top + 78 * s, r.right - 18 * s, r.top + 112 * s};
            pen.Fill(field, 10 * s, c.dark ? Color{0, 0, 0, 0.3f} : Color{1, 1, 1, 0.8f});
            pen.Stroke(field, 10 * s, c.accent, 1.6f * s);
            m_password.Paint(pen, {field.left + 12 * s, field.top, field.right - 10 * s, field.bottom}, 14 * s, c, m_active, m_blink);
        }
        for (int i = 0; i < 2; i++) {
            const D2D_RECT_F b = SheetButton(i);
            pen.Fill(b, 10 * s, i ? c.accent : c.Ink(0.12f));
            pen.Text(i ? (mode ? T(L"Zostaw") : T(L"Połącz")) : (mode ? T(L"Przywróć") : T(L"Anuluj")), b, 13 * s, i ? Color{1, 1, 1} : c.Ink(0.9f), i == 1, Ui::Center);
        }
    }
    void Answer(bool yes) {
        const Ask what = m_asking;
        KillTimer(m_window, kCount);
        if (what == Ask::Form) {
            const auto done = m_form.done;  // It can ask something else.
            m_form.error = yes ? done() : L"";
            if (m_form.error.empty() && m_asking == Ask::Form) {
                m_asking = Ask::Nothing;
                m_form = {};
                Build();
            }
        } else if (what == Ask::Mode) {
            m_asking = Ask::Nothing;
            if (!yes) {
                m_turned >= 0 ? sys::Turn(m_beforeOn, m_turned) : sys::SetMode(m_beforeOn, m_before);
            }
            Load();
        } else if (what == Ask::Password) {
            if (yes) {
                m_failed = m_password.text.size() < 8 || !sys::Wlan().Connect(m_joining, m_password.text);
                if (m_failed) {
                    Invalidate();
                    return;
                }
            }
            if (yes) {
                m_tried.insert(m_joining.name);
            }
            m_failed = false;
            m_password.Set(L"");
            m_asking = Ask::Nothing;
            Load();
        }
        Invalidate();
    }

    // ---- The mouse and the keyboard ----

    void Go(Page page, std::wstring what = L"", bool remember = true) {
        if (page == kFurtheris) {
            OpenFurtheris(0);
            return;
        }
        const float before = m_scroll.x;
        if (m_at >= 0 && m_at < (int)m_history.size()) {
            m_history[m_at].scroll = before;
        }
        m_page = page;
        m_what = std::move(what);
        m_scroll = {}, m_scrollTo = 0;
        m_reveal = true;
        m_focus = m_hotRow = m_down = -1;
        m_sliding = m_late = false;
        m_scanned = m_looked = false;
        m_data->loaded = false;
        if (page == kWallpaper) {
            WCHAR path[MAX_PATH] = L"";
            SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0);
            m_wallpaper = path;
        }
        if (remember) {
            m_history.resize(std::min(m_history.size(), (size_t)(m_at + 1)));
            if (m_history.empty() || m_history.back().page != page || m_history.back().what != m_what) {
                m_history.push_back({page, m_what, 0});
            }
            m_at = (int)m_history.size() - 1;
        }
        SetTitle(Title());
        Build();
        Load();
        m_scanned = true;
    }
    void Back(int step) {
        if (m_at + step >= 0 && m_at + step < (int)m_history.size()) {
            m_history[m_at].scroll = m_scroll.x;
            m_at += step;
            const Been there = m_history[m_at];
            const int at = std::exchange(m_at, -1);  // So that it doesn't write there.
            Go(there.page, there.what, false);
            m_at = at;
            m_scroll = {there.scroll, 0}, m_scrollTo = there.scroll;
        }
    }

    int RowAt(float x, float y) const {
        float left, right;
        Cards(left, right);
        if (x < left || x >= right || In(m_navRect, x, y)) {
            return -1;
        }
        for (size_t i = 0; i < m_rows.size(); i++) {
            if (y + m_scroll.x >= m_rows[i].top && y + m_scroll.x < m_rows[i].bottom && m_rows[i].kind != Row::Title && m_rows[i].kind != Row::Head && m_rows[i].kind != Row::Info) {
                return (int)i;
            }
        }
        return -1;
    }
    int EntryAt(float x, float y) const {
        if (!In(m_sideRect, x, y) || y < m_searchRect.bottom + 6 * m_scale) {
            return -1;
        }
        for (size_t i = 0; i < m_entries.size(); i++) {
            if (In(m_entries[i].r, x, y)) {
                return (int)i;
            }
        }
        return -1;
    }

    bool IsCaption(float x, float y) override {
        return m_asking == Ask::Nothing && y < 52 * m_scale && !In(m_backRect, x, y) && !In(m_forwardRect, x, y);
    }
    void MouseDown(float x, float y, int clicks) override {
        m_showFocus = false;
        if (m_asking != Ask::Nothing) {
            for (int i = OnlyYes(); i < 2; i++) {
                if (In(SheetButton(i), x, y)) {
                    Answer(i == 1);
                    return;
                }
            }
            for (size_t i = 0; m_asking == Ask::Form && i < m_form.fields.size(); i++) {
                if (In(FieldRect(i), x, y)) {
                    m_form.at = (int)i;
                    m_form.fields[i].text.Press(x, false);
                }
            }
            m_password.Press(x, false);
            Invalidate(false);
            return;
        }
        m_searching = In(m_searchRect, x, y);
        if (m_searching) {
            clicks > 1 ? m_search.SelectAll() : m_search.Press(x, KeyDown(VK_SHIFT));
            m_blink = true;
        } else if (In(m_backRect, x, y) || In(m_forwardRect, x, y)) {
            Back(In(m_backRect, x, y) ? -1 : 1);
        } else if (const int entry = EntryAt(x, y); entry >= 0) {
            Go((Page)m_entries[entry].page, std::wstring());
        } else if (const int row = RowAt(x, y); row >= 0) {
            float left, right, from, to;
            Cards(left, right);
            Track(right, from, to);
            m_down = row;
            if (m_rows[row].kind == Row::Screens) {
                HoldScreen(x, y);
            }
            if (m_rows[row].kind == Row::Slider) {
                m_sliding = x > from - 14 * m_scale && x < to + 14 * m_scale;
                Slide(x);
            }
        }
        Invalidate();
    }
    void Slide(float x) {
        if (m_sliding && m_down >= 0) {
            float left, right, from, to;
            Cards(left, right);
            Track(right, from, to);
            const auto set = m_rows[m_down].set;
            set(std::clamp((x - from) / (to - from), 0.0f, 1.0f));
            Invalidate();
        }
    }
    void MouseMove(float x, float y, bool pressed) override {
        if (pressed) {
            if (m_placing.held >= 0) {
                m_placing.moved = {x - m_placing.from.x, y - m_placing.from.y};
                Invalidate();
            }
            Slide(x);
            return;
        }
        if (m_asking != Ask::Nothing) {
            return;
        }
        const int entry = EntryAt(x, y), nav = In(m_backRect, x, y) ? 0 : In(m_forwardRect, x, y) ? 1 : -1;
        const int row = EntryAt(x, y) < 0 ? RowAt(x, y) : -1;
        if (entry != m_hotEntry || row != m_hotRow || nav != m_hotNav) {
            const bool content = row != m_hotRow;
            m_hotEntry = entry, m_hotRow = row, m_hotNav = nav;
            Invalidate(content);
        }
    }
    void MouseUp(float x, float y) override {
        const int pressed = m_down;
        const bool sliding = m_sliding;
        m_down = -1;
        m_sliding = false;
        if (m_placing.held >= 0) {
            DropScreen();
            return;
        }
        if (sliding && pressed >= 0 && pressed < (int)m_rows.size()) {
            if (const auto done = m_rows[pressed].done) {
                done();
            }
        }
        if (pressed >= 0 && !sliding && pressed == RowAt(x, y)) {
            Press(pressed, x, y);
        }
    }
    // Windows tells about a change while it's made, and then all rows are built
    // again. So what does it can't be the one in the row.
    static void Turn(const Row& row) {
        const auto turn = row.turn;
        turn(!row.on());
    }
    void Press(int index, float x, float y) {
        float left, right;
        Cards(left, right);
        Row& row = m_rows[index];
        switch (row.kind) {
            case Row::Toggle: Turn(row); break;
            case Row::Link:
            case Row::Check:
                if (auto action = row.action) {
                    action();
                }
                break;
            case Row::Button:
                if (auto action = row.action; action && In(MenuButton(row, right), x, y)) {
                    action();
                }
                break;
            case Row::Menu:
                if (In(MenuButton(row, right), x, y)) {
                    OpenChoices(index);
                }
                break;
            case Row::Theme:
                for (int i = 0; i < 2; i++) {
                    if (In(ThemeTile(i, left, row.top - m_scroll.x, right), x, y)) {
                        sys::SetLight(i == 0);
                        break;  // The rows are new ones now.
                    }
                }
                break;
            case Row::Dots:
                for (int i = 0; i < theme::kLookCount; i++) {
                    D2D_RECT_F dot = Dot(i, row, right);
                    dot.top -= m_scroll.x, dot.bottom -= m_scroll.x;
                    if (In(dot, x, y)) {
                        ChooseAccent(i);
                        break;
                    }
                }
                break;
            case Row::Wall: {
                std::vector<std::wstring> walls;
                {
                    std::lock_guard lock(m_data->mutex);
                    walls = m_data->walls;
                }
                for (size_t i = 0; i < walls.size(); i++) {
                    if (In(WallTile(i, left, row.top - m_scroll.x), x, y)) {
                        SetWallpaper(walls[i]);
                        m_scrollTo = 0;
                        break;
                    }
                }
                break;
            }
            default: break;
        }
        Invalidate();
    }
    void ChooseAccent(int i);
    void OpenChoices(int index) {
        float left, right;
        Cards(left, right);
        const Row& row = m_rows[index];
        const D2D_RECT_F r = MenuButton(row, right);
        MenuEntries entries;
        for (int i = 0; i < (int)row.items.size(); i++) {
            MenuEntry e;
            e.text = row.items[i];
            e.checked = i == row.chosen;
            e.action = [this, index, i] {
                if (index < (int)m_rows.size()) {
                    m_rows[index].chosen = i;
                    if (auto choose = m_rows[index].choose) {
                        choose(i);
                    }
                }
                Invalidate();
            };
            entries.push_back(std::move(e));
        }
        OpenMenu(std::move(entries), r.right, r.bottom + 4 * m_scale, Ui::Right);
    }
    void Wheel(float steps, bool sideways) override {
        POINT p;
        GetCursorPos(&p);
        ScreenToClient(m_window, &p);
        if (sideways) {
            return;
        }
        if (In(m_sideRect, (float)p.x, (float)p.y)) {
            m_sideScroll = std::clamp(m_sideScroll - steps * 60 * m_scale, 0.0f, m_sideMax);
            Invalidate(false);
        } else {
            m_scrollTo -= steps * 90 * m_scale;
            Invalidate();
        }
    }
    bool Animate(float dt) override {
        bool moving = false;
        m_scrollTo = std::clamp(m_scrollTo, 0.0f, std::max(0.0f, m_full - Height()));
        if (!m_scroll.IsAt(m_scrollTo, 0.3f)) {
            m_scroll.Step(m_scrollTo, 520, 46, dt);
            moving = true;
        } else if (m_scroll.x != m_scrollTo) {
            m_scroll = {m_scrollTo, 0};
            Invalidate();
        }
        for (auto& row : m_rows) {
            if (row.kind == Row::Toggle) {
                const float to = row.on() ? 1.0f : 0.0f;
                if (!row.knob.IsAt(to, 0.01f)) {
                    row.knob.Step(to, 520, 42, dt);
                    moving = true;
                } else if (row.knob.x != to) {
                    row.knob = {to, 0};
                    Invalidate();
                }
            }
        }
        return moving;
    }
    HCURSOR Cursor(float x, float y) override { return LoadCursorW(nullptr, m_asking == Ask::Nothing && In(m_searchRect, x, y) ? IDC_IBEAM : IDC_ARROW); }

    void Key(WPARAM key) override {
        m_blink = true;
        if (m_asking != Ask::Nothing) {
            if (key == VK_RETURN || key == VK_ESCAPE) {
                Answer(key == VK_RETURN);
            } else if (m_asking == Ask::Form && !m_form.fields.empty()) {
                const int n = (int)m_form.fields.size();
                if (key == VK_TAB || key == VK_DOWN || key == VK_UP) {
                    m_form.at = (m_form.at + (key == VK_UP || (key == VK_TAB && KeyDown(VK_SHIFT)) ? n - 1 : 1)) % n;
                    m_form.fields[m_form.at].text.SelectAll();
                } else {
                    m_form.fields[m_form.at].text.Key(m_window, key);
                }
                Invalidate(false);
            } else if (m_asking == Ask::Password) {
                m_password.Key(m_window, key);
                Invalidate(false);
            }
            return;
        }
        if (KeyDown(VK_MENU) && (key == VK_LEFT || key == VK_RIGHT)) {
            Back(key == VK_LEFT ? -1 : 1);
            return;
        }
        if (KeyDown(VK_CONTROL) && key == 'F') {
            m_searching = true;
            m_search.SelectAll();
            Invalidate(false);
            return;
        }
        if (KeyDown(VK_CONTROL) && key == 'W') {
            PostMessageW(m_window, WM_CLOSE, 0, 0);
            return;
        }
        if (m_searching) {
            if (key == VK_ESCAPE) {
                m_search.Set(L"");
                m_searching = false;
            } else if (key == VK_RETURN && !m_entries.empty()) {
                Go((Page)m_entries[0].page);
            } else if (key == VK_TAB || key == VK_DOWN) {
                m_searching = false;
            } else {
                m_search.Key(m_window, key);
            }
            Invalidate(false);
            return;
        }
        auto usable = [&](int i) {
            const Row::Kind k = m_rows[i].kind;
            return k == Row::Toggle || k == Row::Slider || k == Row::Menu || k == Row::Button || k == Row::Link || k == Row::Check || k == Row::Dots;
        };
        const int n = (int)m_rows.size(), step = key == VK_LEFT || key == VK_DOWN ? -1 : key == VK_RIGHT || key == VK_UP ? 1 : 0;
        if (key == VK_TAB) {
            const bool back = KeyDown(VK_SHIFT);
            do {
                m_focus = (m_focus + 1 + (back ? n : 1)) % (n + 1) - 1;
            } while (m_focus >= 0 && !usable(m_focus));
            if (m_focus >= 0) {
                m_scrollTo = std::clamp(m_scrollTo, m_rows[m_focus].bottom - Height() + 20 * m_scale, std::max(0.0f, m_rows[m_focus].top - 70 * m_scale));
            }
        } else if (key == VK_ESCAPE) {
            m_focus = -1;
        } else if (key == VK_PRIOR || key == VK_NEXT) {
            m_scrollTo += (key == VK_NEXT ? 1 : -1) * (Height() - 100 * m_scale);
        } else if (m_focus < 0 && step) {
            // Through the parts at the side.
            std::vector<int> pages;
            for (int page : Order()) {
                if (page != kPages && page != kFurtheris && (page != kTouchpad || m_hasPad)) {
                    pages.push_back(page);
                }
            }
            const int at = (int)(std::find(pages.begin(), pages.end(), SideOf(m_page)) - pages.begin());
            Go((Page)pages[std::clamp(at + (key == VK_DOWN || key == VK_RIGHT ? 1 : -1), 0, (int)pages.size() - 1)]);
        } else if (m_focus >= 0 && step && m_rows[m_focus].kind == Row::Dots) {
            ChooseAccent(std::clamp(g_settings.accent + step, 0, theme::kLookCount - 1));
        } else if (m_focus >= 0 && step && m_rows[m_focus].kind == Row::Slider) {
            const auto set = m_rows[m_focus].set, done = std::function<void(float)>([after = m_rows[m_focus].done](float) {
                if (after) {
                    after();
                }
            });
            set(std::clamp(m_rows[m_focus].get() + step * 0.05f, 0.0f, 1.0f));
            done(0);
        } else if (m_focus >= 0 && (key == VK_SPACE || key == VK_RETURN)) {
            Row& row = m_rows[m_focus];
            if (row.kind == Row::Toggle) {
                Turn(row);
            } else if (row.kind == Row::Menu) {
                OpenChoices(m_focus);
            } else if (auto action = row.action) {
                action();
            }
        } else {
            return;
        }
        m_showFocus = true;
        Invalidate();
    }
    void Char(wchar_t c) override {
        if (KeyDown(VK_CONTROL) && !KeyDown(VK_MENU)) {
            return;
        }
        if (m_asking == Ask::Form) {
            if (!m_form.fields.empty()) {
                m_form.fields[m_form.at].text.Char(c);
            }
        } else if (m_asking == Ask::Password) {
            m_password.Char(c);
        } else if (m_asking == Ask::Nothing && (m_searching || (c > 32 && m_focus < 0))) {
            m_searching = true;
            m_search.Char(c);
            m_sideScroll = 0;
        }
        Invalidate(false);
    }

    // ---- From Windows ----

    void Relabel() override {
        m_search.placeholder = T(L"Szukaj");
        SetTitle(Title());
        if (m_page == kWallpaper) {
            WCHAR path[MAX_PATH] = L"";
            SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0);
            m_wallpaper = path;
        }
        if (m_down < 0 && !m_menu.IsOpen()) {
            Build();
        }
    }
    void LostSurface() override { m_thumbs.Clear(); }
    bool Closing() override {
        if (m_asking == Ask::Mode) {
            Answer(false);
        }
        m_controls.Stop();
        m_mixer.Stop();
        m_data->gone = true;
        return true;
    }
    LRESULT Other(UINT message, WPARAM wParam, LPARAM lParam) override {
        switch (message) {
            case WM_TIMER:
                if (wParam == kBlink) {
                    if (m_searching || m_asking == Ask::Password || (m_asking == Ask::Form && !m_form.fields.empty())) {
                        m_blink = g_film || !m_blink;
                        Invalidate(false);
                    }
                } else if (wParam == kCount) {
                    if (--m_seconds <= 0) {
                        Answer(false);
                    }
                    Invalidate(false);
                } else if (wParam == kLive) {
                    Live();
                }
                return 0;
            case kThumbs:
                if (m_thumbs.Arrived()) {
                    Invalidate();
                }
                return 0;
            case kLoaded:
                if ((Page)wParam == m_page) {
                    m_late = m_down >= 0 || m_menu.IsOpen();
                    if (!m_late) {
                        Build();
                    }
                }
                return 0;
            case kDone: {
                std::vector<std::wstring> said;
                {
                    std::lock_guard lock(m_data->mutex);
                    said.swap(m_data->said);
                }
                for (auto& text : said) {
                    if (!text.empty() && m_asking == Ask::Nothing) {
                        Question(text, L"", T(L"OK"), [] { return std::wstring(); });
                    }
                }
                Load();
                m_late = m_down >= 0 || m_menu.IsOpen();
                if (!m_late) {
                    Build();
                }
                return 0;
            }
            case WM_XBUTTONUP:
                Back(GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? -1 : 1);
                return TRUE;
            case WM_DISPLAYCHANGE:
            case WM_DEVICECHANGE:
                Load();
                return 0;
        }
        return AppWindow::Other(message, wParam, lParam);
    }
    // What can change by itself while one looks at it.
    void Live() {
        if (IsIconic(m_window) || m_down >= 0 || m_menu.IsOpen()) {
            return;
        }
        if (std::exchange(m_late, false)) {
            Build();  // The answer came while the mouse was down or a menu was open.
        }
        const ControlsState now = m_controls.Get();
        const bool changed = now.wifi != m_seen.wifi || now.bluetooth != m_seen.bluetooth || (now.brightness < 0) != (m_seen.brightness < 0);
        m_seen = now;
        m_ticks++;
        if (m_page == kSound) {
            ReadVolumes();
            if (const auto apps = m_mixer.Get(); apps.size() != m_mixed.size() && m_down < 0) {
                Build();
            }
            Invalidate();
        } else if (m_page == kTime) {
            Build();
        } else if ((m_page == kNetwork || m_page == kWifi || m_page == kBluetooth || m_page == kDisplays) && changed) {
            Build();
        } else if (m_page == kDisplays) {
            Invalidate();
        }
        if (m_page == kBluetooth && now.bluetooth == 1 && !std::exchange(m_looked, true)) {
            LookNearby();
            Build();
        }
        if ((m_page == kWifi || m_page == kBluetooth || m_page == kVpn || m_page == kHotspot) && m_ticks % 5 == 0 && !m_data->running) {
            Load();
        }
    }

    struct Entry {
        D2D_RECT_F r;
        int page;
        std::wstring name, under;
        bool user = false;
    };

    Page m_page = kLook;
    std::vector<Row> m_rows;
    std::vector<Entry> m_entries;
    struct Been {
        Page page;
        std::wstring what;
        float scroll = 0;
    };
    std::vector<Been> m_history;
    std::wstring m_what;  // What a page is about, like an app.
    sys::Touchpad m_pad{};
    bool m_hasPad = false;
    Mixer m_mixer;
    std::vector<MixerApp> m_mixed;
    int m_at = -1;
    std::shared_ptr<Data> m_data = std::make_shared<Data>();
    sys::About m_about;
    Controls m_controls;
    ControlsState m_seen;
    Thumbs m_thumbs;
    std::vector<Drawn> m_draws;
    std::wstring m_wallpaper;
    float m_volume[3] = {0, 0, 0};
    bool m_muted = false, m_scanned = false, m_looked = false, m_late = false;
    unsigned m_ticks = 0;

    GlassIcons m_art;
    D2D_RECT_F m_sideRect{}, m_navRect{}, m_backRect{}, m_forwardRect{}, m_searchRect{};
    float m_sideScroll = 0, m_sideMax = 0, m_scrollTo = 0, m_full = 0;
    Spring m_scroll;
    TextField m_search, m_password;
    std::set<std::wstring> m_tried;  // Networks that were asked to connect and haven't yet.
    bool m_searching = false, m_blink = true, m_showFocus = false, m_sliding = false, m_failed = false, m_reveal = false;
    int m_focus = -1, m_down = -1, m_hotRow = -1, m_hotEntry = -1, m_hotNav = -1;

    Ask m_asking = Ask::Nothing;
    sys::Network m_joining;
    sys::Mode m_before;
    std::wstring m_beforeOn;
    int m_turned = -1;  // How it was turned before, if that's what has changed.
    int m_seconds = 0;
};

#include "settings_pages.h"
