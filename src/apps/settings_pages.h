// The parts of our settings of Windows that were only in the settings of Windows
// before. The rest of them, and how they look, is in system.h.
#pragma once
#include "system.h"

// ---- What all of them use ----

// Does something slow on another thread. What it returns is shown if it isn't empty.
inline void System::Later(std::function<std::wstring()> work) {
    m_data->working++;
    std::thread([data = m_data, window = m_window, work = std::move(work)] {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        std::wstring said = work();
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
        {
            std::lock_guard lock(data->mutex);
            data->said.push_back(std::move(said));
        }
        data->working--;
        PostMessageW(window, kDone, 0, 0);
    }).detach();
}
// For the whole computer. Windows asks first, and a no there isn't a mistake.
inline void System::ForAll(const std::wstring& what, const std::wstring& value, const std::wstring& more) {
    Later([window = m_window, what, value, more] {
        admin::Ask(window, what, value, more);
        return std::wstring();
    });
}

inline std::wstring System::Title() const {
    if (m_page == kNotifier || m_page == kAccess) {
        const std::wstring name = m_page == kNotifier ? sys::NameOfApp(m_what) : AccessName(m_what);
        return name.empty() ? NameOf(m_page) : name;
    }
    return NameOf(m_page);
}

inline float System::NoteHeight(const std::wstring& text, float width) const {
    return std::ceil(Ui::Width(text, 12 * m_scale) / std::max(1.0f, width - 12 * m_scale) * 1.05f) * 17 * m_scale + 4 * m_scale;
}
inline D2D_RECT_F System::Dot(int i, const Row& row, float right) const {
    const float s = m_scale, x = right - (22 + (theme::kLookCount - 1 - i) * 31) * s, y = (row.top + row.bottom) / 2;
    return {x - 14 * s, y - 14 * s, x + 14 * s, y + 14 * s};
}
// Everything has one color, like on a Mac: ours and that of Windows.
inline void System::ChooseAccent(int i) {
    Own([i](Settings& s) { s.accent = i; });
    g_accent = i;
    const Color c = theme::kLooks[i].accent;
    auto part = [](float v) { return (BYTE)std::lround(std::clamp(v, 0.0f, 1.0f) * 255); };
    sys::SetAccent(RGB(part(c.r), part(c.g), part(c.b)));
    Invalidate();
}

inline void System::PaintForm(Pen& pen, const Palette& c) {
    const float s = m_scale;
    const D2D_RECT_F r = SheetRect();
    const std::wstring& note = m_form.error.empty() ? m_form.note : m_form.error;
    const float notes = (m_form.note.size() > 110 ? 54.0f : 38.0f) * s;
    pen.Text(m_form.title, {r.left + 20 * s, r.top + 14 * s, r.right - 20 * s, r.top + 42 * s}, 15 * s, c.Ink(0.95f), true);
    pen.Text(note, {r.left + 20 * s, r.top + 44 * s, r.right - 20 * s, r.top + 44 * s + notes}, 12.5f * s, m_form.error.empty() ? c.Ink(0.65f) : Color{0.93f, 0.36f, 0.36f}, false, Ui::Left, true);
    for (size_t i = 0; i < m_form.fields.size(); i++) {
        Form::Field& f = m_form.fields[i];
        const D2D_RECT_F at = FieldRect(i);
        const bool here = m_form.at == (int)i;
        pen.Text(f.name, {r.left + 20 * s, at.top, at.left - 8 * s, at.bottom}, 13 * s, c.Ink(0.85f));
        pen.Fill(at, 8 * s, c.dark ? Color{0, 0, 0, 0.3f} : Color{1, 1, 1, 0.8f});
        pen.Stroke(at, 8 * s, here ? c.accent : c.Ink(0.15f), (here ? 1.6f : 1.0f) * s);
        const D2D_RECT_F inside{at.left + 10 * s, at.top, at.right - 8 * s, at.bottom};
        if (f.secret) {
            // Dots, but the caret stays where it is in the text.
            const std::wstring text = std::exchange(f.text.text, std::wstring(f.text.text.size(), L'•'));
            f.text.Paint(pen, inside, 14 * s, c, here && m_active, m_blink);
            f.text.text = text;
        } else {
            f.text.Paint(pen, inside, 14 * s, c, here && m_active, m_blink);
        }
    }
    for (int i = OnlyYes(); i < 2; i++) {
        const D2D_RECT_F b = SheetButton(i);
        pen.Fill(b, 10 * s, i ? c.accent : c.Ink(0.12f));
        pen.Text(i ? m_form.yes : std::wstring(T(L"Anuluj")), b, 13 * s, i ? Color{1, 1, 1} : c.Ink(0.9f), i == 1, Ui::Center);
    }
}

// The icons of Windows, from the font that it has for them. Where it isn't there, or for
// what it has no sign that fits, they're drawn.
inline void System::PaintSign(Pen& pen, int page, float x, float y, float s, Color c) {
    static const bool there = [] {
        ComPtr<IDWriteFontCollection> fonts;
        UINT32 index = 0;
        BOOL found = FALSE;
        return Ui::DWrite() && SUCCEEDED(Ui::DWrite()->GetSystemFontCollection(&fonts, FALSE)) && SUCCEEDED(fonts->FindFamilyName(L"Segoe Fluent Icons", &index, &found)) && found;
    }();
    wchar_t sign = 0;
    switch (page) {
        case kWifi: sign = 0xE701; break;
        case kBluetooth: sign = 0xE702; break;
        case kNetwork: sign = 0xE774; break;
        case kVpn: sign = 0xE705; break;
        case kHotspot: sign = 0xE704; break;
        case kGeneral: sign = 0xE713; break;
        case kEase: sign = 0xE776; break;
        case kLook: sign = 0xE771; break;
        case kDisplays: sign = 0xE7F4; break;
        case kWallpaper: sign = 0xE8B9; break;
        case kSound: sign = 0xE767; break;
        case kFocus: sign = 0xE708; break;
        case kLock: sign = 0xE72E; break;
        case kAccount: sign = 0xE77B; break;
        case kUsers: sign = 0xE716; break;
        case kKeyboard: sign = 0xE765; break;
        case kMouse: sign = 0xE962; break;
        case kPrinters: sign = 0xE749; break;
        case kApps: sign = 0xE71D; break;
        case kStart: sign = 0xE7E8; break;
        case kUpdate: sign = 0xE895; break;
        case kGames: sign = 0xE7FC; break;
        case kCaptions: sign = 0xE7F0; break;
        case kSignPin: sign = 0xE707; break;
        case kSignCamera: sign = 0xE722; break;
        case kSignMicrophone: sign = 0xE720; break;
        case kSignCalendar: sign = 0xE787; break;
        case kSignContacts: sign = 0xE779; break;
        case kSignFiles: sign = 0xE8B7; break;
        default: break;
    }
    if (sign && there) {
        const float size = s * 0.94f;
        if (IDWriteTextFormat* font = Ui::Font(size, false, Ui::Center, false, L"Segoe Fluent Icons")) {
            const D2D_RECT_F r{x - s, y - s, x + s, y + s};
            pen.t->DrawText(&sign, 1, font, &r, pen.Ink(c), D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
            return;
        }
    }
    const float u = s / 16, w = 1.4f * u;
    auto line = [&](float a, float b, float d, float e) { pen.Line(x + a * u, y + b * u, x + d * u, y + e * u, c, w); };
    auto box = [&](float a, float b, float d, float e, float r) { pen.Stroke({x + a * u, y + b * u, x + d * u, y + e * u}, r * u, c, w); };
    auto person = [&](float at, float k) {
        pen.Dot(x + at * u, y - 2.6f * u * k, 2.8f * u * k, c);
        pen.Arc(x + at * u, y + 6.4f * u * k, 5 * u * k, -glyphs::kPi + 0.25f, -0.25f, c, 2.6f * u * k);
    };
    switch (page) {
        case kGeneral: glyphs::Gear(pen, x, y, s, c); break;
        case kFocus: glyphs::Moon(pen, x, y, s, c); break;
        case kNight: glyphs::NightLight(pen, x, y, s, c); break;
        case kLock: case kVpn: glyphs::Lock(pen, x, y - 0.6f * u, s * 0.92f, c); break;
        case kUsers: person(-3.2f, 0.8f), person(3.6f, 0.8f); break;
        case kTouchpad: box(-6.4f, -5.2f, 6.4f, 5.2f, 1.8f), line(-6.4f, 2.2f, 6.4f, 2.2f), line(0, 2.2f, 0, 5.2f); break;
        case kPrinters: box(-6.2f, -2.4f, 6.2f, 3.4f, 1.4f), box(-3.6f, -6, 3.6f, -2.4f, 0.4f), box(-3.6f, 1, 3.6f, 6, 0.4f); break;
        case kHotspot:
            pen.Dot(x, y, 1.5f * u, c);
            for (float r : {3.4f, 6.2f}) {
                pen.Arc(x, y, r * u, -0.8f, 0.8f, c, w), pen.Arc(x, y, r * u, glyphs::kPi - 0.8f, glyphs::kPi + 0.8f, c, w);
            }
            break;
        case kProxy: glyphs::Globe(pen, x, y, s, c); break;
        case kGames: box(-6.6f, -3.8f, 6.6f, 4, 3.6f), line(-4, 0, -1.6f, 0), line(-2.8f, -1.2f, -2.8f, 1.2f), pen.Dot(x + 3.4f * u, y, 1.1f * u, c); break;
        case kCaptions: box(-6.6f, -4.8f, 6.6f, 4.8f, 1.8f), line(-4, 0.4f, -0.6f, 0.4f), line(1.4f, 0.4f, 4, 0.4f), line(-4, 2.6f, 2, 2.6f); break;
        case kSignPin:
            pen.Path({{x + 6 * u, y - 6 * u}, {x - 6 * u, y - 0.8f * u}, {x - 0.4f * u, y + 0.4f * u}, {x + 0.8f * u, y + 6 * u}}, true, c, 0);
            break;
        case kSignCamera: box(-6.6f, -3.8f, 2.4f, 3.8f, 1.6f), pen.Path({{x + 3.4f * u, y - 0.8f * u}, {x + 6.4f * u, y - 3 * u}, {x + 6.4f * u, y + 3 * u}, {x + 3.4f * u, y + 0.8f * u}}, true, c, w); break;
        case kSignMicrophone: glyphs::Microphone(pen, x, y, s, c); break;
        case kSignScreen: box(-6.4f, -5, 6.4f, 5, 1.8f), pen.Dot(x, y, 2 * u, c); break;
        case kSignFiles: pen.Path({{x - 6 * u, y - 4.4f * u}, {x - 1.6f * u, y - 4.4f * u}, {x - 0.2f * u, y - 2.8f * u}, {x + 6 * u, y - 2.8f * u}, {x + 6 * u, y + 4.8f * u}, {x - 6 * u, y + 4.8f * u}}, true, c, w); break;
        case kSignContacts: box(-5, -6.2f, 5, 6.2f, 1.6f), person(0, 0.6f); break;
        case kSignCalendar: box(-5.6f, -5, 5.6f, 5.6f, 1.6f), line(-5.6f, -1.8f, 5.6f, -1.8f), line(-2.8f, -6.4f, -2.8f, -4), line(2.8f, -6.4f, 2.8f, -4); break;
        case kSignShield:
            pen.Path({{x, y - 6.4f * u}, {x + 5.2f * u, y - 4.4f * u}, {x + 4.8f * u, y + 1.6f * u}, {x, y + 6.2f * u}, {x - 4.8f * u, y + 1.6f * u}, {x - 5.2f * u, y - 4.4f * u}}, true, c, w);
            break;
        default: PaintGlyph(pen, page, x, y, s, c);
    }
}

// ---- Asked on another thread ----

inline bool System::LoadMore(Data& data, int page, const std::wstring& what) {
    auto put = [&](auto Data::*where, auto&& found) {
        std::lock_guard lock(data.mutex);
        data.*where = std::move(found);
    };
    switch (page) {
        case kNotifications: put(&Data::notifiers, sys::Notifiers()); return true;
        case kAccess: put(&Data::allowed, sys::AllowedApps(what)); return true;
        case kPrivacy: put(&Data::safety, sys::SafetyNow()); return true;
        case kVpn: put(&Data::vpns, sys::Vpns()); return true;
        case kHotspot: put(&Data::hotspot, sys::HotspotNow()); return true;
        case kFonts: put(&Data::fonts, sys::FontFamilies()); return true;
        case kStart: put(&Data::storeStarters, sys::StoreStarters()); return true;
        case kLayouts: put(&Data::layouts, sys::AllLayouts()); return true;
        case kTime: put(&Data::zones, sys::Zones()); return true;
        case kLanguage: put(&Data::regions, sys::Regions()); return true;
        case kPrinters: put(&Data::printers, sys::Printers()); return true;
        case kUsers: put(&Data::people, sys::People()); return true;
        case kHistory: {
            auto done = sys::UpdatesDone();
            std::lock_guard lock(data.mutex);
            data.updates.done = std::move(done);
            return true;
        }
        default: return false;
    }
}

inline void System::BuildMore() {
    switch (m_page) {
        case kGeneral: BuildGeneral(); break;
        case kNotifications: BuildNotifications(); break;
        case kNotifier: BuildNotifier(); break;
        case kFocus: BuildFocus(); break;
        case kLock: BuildLock(); break;
        case kUsers: BuildUsers(); break;
        case kAccount: BuildAccount(); break;
        case kTouchpad: BuildTouchpad(); break;
        case kPrinters: BuildPrinters(); break;
        case kLanguage: BuildLanguage(); break;
        case kPrivacy: BuildPrivacy(); break;
        case kAccess: BuildAccess(); break;
        case kVpn: BuildVpn(); break;
        case kProxy: BuildProxy(); break;
        case kHotspot: BuildHotspot(); break;
        case kFonts: BuildFonts(); break;
        case kStartMenu: BuildStartMenu(); break;
        case kDefaults: BuildDefaults(); break;
        case kLayouts: BuildLayouts(); break;
        case kTyping: BuildTyping(); break;
        case kCaptions: BuildCaptions(); break;
        case kUpdate: BuildUpdate(); break;
        case kHistory: BuildHistory(); break;
        case kNight: BuildNight(); break;
        case kWindows: BuildWindows(); break;
        case kGames: BuildGames(); break;
        default: break;
    }
}

// ---- General ----

inline void System::BuildGeneral() {
    auto leads = [this](Page page, bool newCard = false) { Leads(NameOf(page), page, L"", newCard).sign = page; };
    leads(kAbout);
    leads(kUpdate);
    leads(kDisk);
    leads(kApps, true);
    leads(kStart);
    leads(kLanguage, true);
    leads(kTime);
    Windows(T(L"Kopia zapasowa"), L"ms-settings:backup", true);
    Windows(T(L"Odzyskiwanie i przywracanie"), L"ms-settings:recovery");
}

inline void System::BuildAboutMore() {
    Push(T(L"Nazwa komputera"), T(L"Zmień..."), [this] {
        Fill(T(L"Nazwa komputera"), T(L"Do 15 liter, cyfr i kresek. Nowa nazwa działa po ponownym uruchomieniu."), T(L"Zmień"), {{T(L"Nazwa"), m_about.computer, false}}, [this] {
            const std::wstring name = Written(0);
            if (!admin::IsComputerName(name)) {
                return std::wstring(T(L"Nazwa może mieć do 15 liter od a do z, cyfr i kresek, i nie może być samą liczbą."));
            }
            Later([window = m_window, name] {
                return std::wstring(admin::Ask(window, L"name", name) ? T(L"Nowa nazwa będzie działać po ponownym uruchomieniu komputera.") : L"");
            });
            return std::wstring();
        });
    }, true);
}

inline void System::BuildUpdate() {
    sys::Updates found;
    {
        std::lock_guard lock(m_data->mutex);
        found = m_data->updates;
    }
    const bool looking = m_data->looking;
    Info(m_about.windows, T(L"Kompilacja") + (L" " + m_about.build));
    std::wstring state = looking ? T(L"Sprawdzam. To może potrwać kilka minut.")
                         : !found.checked ? L""
                         : found.failed ? T(L"Nie udało się sprawdzić. Zobacz, czy jest internet.")
                         : found.waiting.empty() ? T(L"Wszystko jest aktualne.")
                                                 : files::Count(found.waiting.size(), T(L"nowe uaktualnienie"), T(L"nowe uaktualnienia"), T(L"nowych uaktualnień"));
    if (looking) {
        Info(state, L"");
    } else {
        Push(state.empty() ? T(L"Nowe uaktualnienia") : state, T(L"Sprawdź"), [this] {
            if (m_data->looking.exchange(true)) {
                return;
            }
            Later([data = m_data] {
                sys::Updates now = sys::LookForUpdates();
                std::lock_guard lock(data->mutex);
                now.done = std::move(data->updates.done);
                data->updates = std::move(now);
                data->looking = false;
                return std::wstring();
            });
            Build();
        });
    }
    if (!found.waiting.empty()) {
        Heading(T(L"Czekają na instalację"));
        for (auto& one : found.waiting) {
            Info(one.name, L"");
        }
        Windows(T(L"Zainstaluj w Windows Update"), L"ms-settings:windowsupdate-action");
    }
    const std::wstring until = sys::Text(HKEY_LOCAL_MACHINE, admin::kUpdates, L"PauseUpdatesExpiryTime");
    int y = 0, mo = 0, d = 0;
    SYSTEMTIME now{};
    GetSystemTime(&now);
    const bool paused = swscanf(until.c_str(), L"%d-%d-%d", &y, &mo, &d) == 3 && y * 10000 + mo * 100 + d >= now.wYear * 10000 + now.wMonth * 100 + now.wDay;
    std::vector<std::wstring> how{T(L"Nie wstrzymuj"), T(L"Na tydzień"), T(L"Na 2 tygodnie"), T(L"Na 5 tygodni")};
    if (paused) {
        how.push_back(Format(L"%02d.%02d.%04d", d, mo, y));
    }
    Menu(paused ? T(L"Wstrzymane do") : T(L"Wstrzymaj uaktualnienia"), how, paused ? 4 : 0, [this](int i) {
        static const int days[] = {0, 7, 14, 35};
        if (i < 4) {
            ForAll(L"pause", Format(L"%d", days[i]));
        }
    }, true);
    std::vector<std::wstring> hours;
    for (int i = 0; i < 24; i++) {
        hours.push_back(Format(L"%d:00", i));
    }
    const int from = std::clamp((int)sys::Number(HKEY_LOCAL_MACHINE, admin::kUpdates, L"ActiveHoursStart", 8), 0, 23), to = std::clamp((int)sys::Number(HKEY_LOCAL_MACHINE, admin::kUpdates, L"ActiveHoursEnd", 17), 0, 23);
    auto fits = [this](int a, int b) {
        const int long_ = (b - a + 24) % 24;
        if (!long_ || long_ > 18) {
            Question(T(L"Najwyżej 18 godzin"), T(L"Windows musi mieć czas na ponowne uruchomienie."), T(L"OK"), [] { return std::wstring(); });
        } else {
            ForAll(L"hours", Format(L"%d", a), Format(L"%d", b));
        }
    };
    Menu(T(L"Nie uruchamiaj ponownie od"), hours, from, [fits, to](int i) { fits(i, to); }, true);
    Menu(T(L"Nie uruchamiaj ponownie do"), hours, to, [fits, from](int i) { fits(from, i); });
    Leads(T(L"Historia uaktualnień"), kHistory, L"", true);
}
inline void System::BuildHistory() {
    std::vector<sys::Update> done;
    {
        std::lock_guard lock(m_data->mutex);
        done = m_data->updates.done;
    }
    for (auto& one : done) {
        Info(one.name, one.good ? one.when : one.when + L"  ·  " + T(L"nieudane"));
    }
    if (done.empty()) {
        Info(m_data->loaded ? T(L"Nic tu jeszcze nie ma") : T(L"Wczytuję..."), L"");
    }
    Windows(T(L"Odinstaluj uaktualnienie"), L"ms-settings:windowsupdate-history", true);
}

// ---- Notifications and focus ----

inline void System::BuildNotifications() {
    constexpr PCWSTR all = L"Software\\Microsoft\\Windows\\CurrentVersion\\PushNotifications";
    Flag(T(L"Zezwalaj na powiadomienia"), all, L"ToastEnabled");
    Flag(T(L"Odtwarzaj dźwięki"), sys::kNotes, L"NOC_GLOBAL_SETTING_ALLOW_NOTIFICATION_SOUND");
    Flag(T(L"Pokazuj, gdy ekran jest zablokowany"), sys::kNotes, L"NOC_GLOBAL_SETTING_ALLOW_TOASTS_ABOVE_LOCK");
    Leads(T(L"Skupienie"), kFocus, L"", true);
    std::vector<sys::Notifier> apps;
    {
        std::lock_guard lock(m_data->mutex);
        apps = m_data->notifiers;
    }
    if (!apps.empty()) {
        Heading(T(L"Powiadomienia aplikacji"));
    }
    for (auto& app : apps) {
        const bool on = sys::IsNoteOn(app.id, L"Enabled");
        const bool banner = sys::IsNoteOn(app.id, L"ShowBanner"), sound = sys::HasNoteSound(app.id);
        Row& row = Leads(app.name, kNotifier, app.id);
        row.picture = sys::kAppsFolder + app.id;
        row.hint = !on ? T(L"Wyłączone") : banner && sound ? T(L"Banery, dźwięki") : banner ? T(L"Banery") : sound ? T(L"Dźwięki") : T(L"Tylko na liście");
    }
}
inline void System::BuildNotifier() {
    const std::wstring id = m_what;
    auto toggle = [&](PCWSTR name, PCWSTR value, bool newCard = false) {
        return &Toggle(name, [id, value] { return sys::IsNoteOn(id, value); }, [this, id, value](bool on) {
            sys::SetNote(id, value, on);
            Build();
        }, newCard);
    };
    Row* first = toggle(T(L"Zezwalaj na powiadomienia"), L"Enabled");
    first->picture = sys::kAppsFolder + id;
    if (sys::IsNoteOn(id, L"Enabled")) {
        toggle(T(L"Pokazuj banery"), L"ShowBanner", true);
        toggle(T(L"Pokazuj w centrum powiadomień"), L"ShowInActionCenter");
        Toggle(T(L"Odtwarzaj dźwięk"), [id] { return sys::HasNoteSound(id); }, [id](bool on) { sys::SetNoteSound(id, on); });
    }
}

inline void System::BuildFocus() {
    if (focus::Now() < 0) {
        Info(T(L"Ten Windows nie ma skupienia"), L"");
    } else {
        Toggle(T(L"Nie przeszkadzać"), [] { return focus::Now() == 1; }, [this](bool on) {
            focus::Set(on);
            Build();
        }).hint = T(L"Powiadomienia trafiają od razu na listę, bez banerów i dźwięku.");
        const time_t now = time(nullptr), until = focus::Now() == 1 ? focus::Until() : 0;
        bool evening = false;
        const time_t later = focus::Later(now, evening);
        std::vector<std::wstring> how{T(L"Do wyłączenia"), T(L"Przez godzinę"), evening ? T(L"Do wieczora") : T(L"Do rana")};
        int chosen = 0;
        if (until > now) {
            tm t{};
            localtime_s(&t, &until);
            how.push_back(Format(T(L"Do %d:%02d"), t.tm_hour, t.tm_min));
            chosen = 3;
        }
        Menu(T(L"Włącz na"), how, chosen, [this, later](int i) {
            if (i < 3) {
                focus::Set(true, i == 0 ? 0 : i == 1 ? focus::InAnHour(time(nullptr)) : later);
                Build();
            }
        });
    }
    Leads(T(L"Powiadomienia"), kNotifications, L"", true);
    Windows(T(L"Włączaj samo, w grach i o porze"), L"ms-settings:quiethours", true);
}

// ---- The lock screen, people and the password ----

inline void System::BuildLock() {
    static const int minutes[] = {0, 1, 2, 3, 5, 10, 15, 20, 30, 60};
    const std::wstring saver = sys::Text(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"SCRNSAVE.EXE");
    std::vector<std::wstring> items;
    BOOL active = FALSE;
    int now = 0, chosen = 0;
    SystemParametersInfoW(SPI_GETSCREENSAVEACTIVE, 0, &active, 0);
    SystemParametersInfoW(SPI_GETSCREENSAVETIMEOUT, 0, &now, 0);
    for (int i = 0; i < (int)std::size(minutes); i++) {
        items.push_back(!minutes[i] ? T(L"Nigdy") : minutes[i] == 60 ? Format(T(L"%d godz."), 1) : Format(T(L"%d min"), minutes[i]));
        if (active && !saver.empty() && now >= minutes[i] * 60) {
            chosen = i;
        }
    }
    // The one that is black, if there's none yet: only then Windows locks by itself.
    Menu(T(L"Włącz wygaszacz po"), items, chosen, [this, saver](int i) {
        if (i && saver.empty()) {
            sys::SetText(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"SCRNSAVE.EXE", sys::SystemFile(L"scrnsave.scr"));
        }
        if (i) {
            sys::Keep(SPI_SETSCREENSAVETIMEOUT, (UINT)minutes[i] * 60, nullptr);
        }
        sys::Keep(SPI_SETSCREENSAVEACTIVE, i != 0, nullptr);
        Build();
    });
    if (chosen) {
        const struct {
            PCWSTR file, name;
        } savers[] = {{L"scrnsave.scr", T(L"Czarny ekran")}, {L"PhotoScreensaver.scr", T(L"Zdjęcia")}, {L"Bubbles.scr", T(L"Bańki")}, {L"Mystify.scr", T(L"Linie")}, {L"Ribbons.scr", T(L"Wstążki")}};
        std::vector<std::wstring> names, paths;
        int which = 0;
        for (auto& one : savers) {
            const std::wstring path = sys::SystemFile(one.file);
            if (StrStrIW(saver.c_str(), one.file)) {
                which = (int)names.size();
            }
            names.push_back(one.name), paths.push_back(path);
        }
        Menu(T(L"Wygaszacz"), names, which, [this, paths](int i) {
            sys::SetText(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"SCRNSAVE.EXE", paths[i]);
            Build();
        });
    }
    SYSTEM_POWER_STATUS power{};
    if (GetSystemPowerStatus(&power) && !(power.BatteryFlag & 128) && power.BatteryLifePercent <= 100) {
        PowerMenu(T(L"Na baterii wyłącz ekran po"), sys::kVideo, sys::kVideoOff, true);
        PowerMenu(T(L"Pod prądem wyłącz ekran po"), sys::kVideo, sys::kVideoOff, false);
    } else {
        PowerMenu(T(L"Wyłącz ekran po"), sys::kVideo, sys::kVideoOff, false);
    }
    Toggle(T(L"Wymagaj hasła po wygaszaczu"), [] { return sys::Parameter<BOOL>(SPI_GETSCREENSAVESECURE, FALSE) != FALSE; }, [](bool on) { sys::Keep(SPI_SETSCREENSAVESECURE, on, nullptr); }, true);
    Push(T(L"Zdjęcie na ekranie blokady"), T(L"Wybierz..."), [this] { PickLockPicture(); }, true);
    Push(T(L"Zablokuj teraz"), T(L"Zablokuj"), [] { LockWorkStation(); });
}
inline void System::PickLockPicture() {
    ComPtr<IFileOpenDialog> dialog;
    ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    const COMDLG_FILTERSPEC types[] = {{T(L"Obrazy"), L"*.jpg;*.jpeg;*.png;*.bmp"}};
    const DuringDialog alive;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) && SUCCEEDED(dialog->SetFileTypes(1, types)) &&
        SUCCEEDED(dialog->Show(m_window)) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        Later([picture = std::wstring(path)] { return std::wstring(sys::LockPicture(picture) ? L"" : T(L"Windows nie przyjął tego zdjęcia.")); });
    }
    CoTaskMemFree(path);
}

inline void System::BuildAccount() {
    Info(T(L"Zalogowano jako"), m_about.user);
    Info(T(L"Rodzaj konta"), sys::MayChangeAll() ? T(L"Administrator") : T(L"Zwykłe"));
    Leads(T(L"Ekran blokady"), kLock, L"", true);
    Leads(T(L"Użytkownicy"), kUsers);
    // Windows lets nobody else near these.
    Windows(T(L"Hasło, PIN i odcisk palca"), L"ms-settings:signinoptions", true);
    Windows(T(L"Konto Microsoft"), L"ms-settings:yourinfo");
    Windows(T(L"Poczta i konta"), L"ms-settings:emailandaccounts");
}
inline void System::BuildUsers() {
    std::vector<sys::Person> people;
    {
        std::lock_guard lock(m_data->mutex);
        people = m_data->people;
    }
    for (auto& one : people) {
        Row& row = Info(one.name, one.me ? T(L"To Ty") : L"");
        row.sign = kAccount;
        row.hint = one.name == one.login ? L"" : one.login;
    }
    Windows(T(L"Dodaj osobę lub zmień jej konto"), L"ms-settings:otherusers", true);
}

// ---- Privacy ----

inline std::wstring System::AccessName(const std::wstring& what) {
    for (auto& one : Accesses()) {
        if (what == one.what) {
            return one.name;
        }
    }
    return L"";
}
inline std::vector<System::Access> System::Accesses() {
    return {{L"location", T(L"Usługi lokalizacji"), kSignPin}, {L"appointments", T(L"Kalendarze"), kSignCalendar}, {L"contacts", T(L"Kontakty"), kSignContacts},
            {L"picturesLibrary", T(L"Zdjęcia"), kWallpaper}, {L"webcam", T(L"Kamera"), kSignCamera}, {L"microphone", T(L"Mikrofon"), kSignMicrophone},
            {L"graphicsCaptureProgrammatic", T(L"Nagrywanie ekranu"), kSignScreen}, {L"userNotificationListener", T(L"Czytanie powiadomień"), kNotifications},
            {L"documentsLibrary", T(L"Dokumenty"), kSignFiles}, {L"broadFileSystemAccess", T(L"Pełny dostęp do dysku"), kDisk}};
}
inline void System::BuildPrivacy() {
    for (auto& one : Accesses()) {
        Row& row = Leads(one.name, kAccess, one.what);
        row.sign = one.sign;
        row.value = !sys::AllowedForAll(one.what) || !sys::IsAllowed(one.what) ? T(L"Wyłączone") : L"";
    }
    sys::Safety safety;
    {
        std::lock_guard lock(m_data->mutex);
        safety = m_data->safety;
    }
    Heading(T(L"Ochrona"));
    if (safety.firewall >= 0) {
        Toggle(T(L"Zapora"), [this] {
            std::lock_guard lock(m_data->mutex);
            return m_data->safety.firewall == 1;
        }, [this](bool on) { ForAll(L"firewall", on ? L"1" : L"0"); }).sign = kSignShield;
    }
    auto state = [](int s) { return s < 0 ? T(L"Nie wiadomo") : s ? T(L"Włączone") : T(L"Wyłączone"); };
    if (m_data->loaded) {
        Info(T(L"Ochrona przed wirusami"), state(safety.antivirus));
        Info(T(L"Szyfrowanie dysku"), state(safety.encryption));
    }
    Windows(T(L"Zabezpieczenia Windows"), L"windowsdefender:");
    Windows(T(L"Zmień szyfrowanie dysku"), L"ms-settings:deviceencryption");
    Windows(T(L"Inne uprawnienia"), L"ms-settings:privacy", true);
}
inline void System::BuildAccess() {
    const std::wstring what = m_what;
    auto again = [this] {
        Load();
        Build();
    };
    if (!sys::AllowedForAll(what)) {
        Info(T(L"Wyłączone dla całego komputera"), L"");
        Windows(T(L"Włącz w Windows"), (std::wstring(L"ms-settings:privacy-") + what).starts_with(L"ms-settings:privacy-location") ? L"ms-settings:privacy-location"
                : what == L"webcam" ? L"ms-settings:privacy-webcam" : what == L"microphone" ? L"ms-settings:privacy-microphone" : L"ms-settings:privacy");
        return;
    }
    Toggle(AccessName(what), [what] { return sys::IsAllowed(what); }, [what, again](bool on) {
        sys::Allow(what, on);
        again();
    });
    if (!sys::IsAllowed(what)) {
        Say(T(L"Żadna aplikacja nie ma teraz dostępu."));
        return;
    }
    std::vector<sys::Allowed> apps;
    {
        std::lock_guard lock(m_data->mutex);
        apps = m_data->allowed;
    }
    bool heading = false, desktop = false;
    for (auto& app : apps) {
        if (!app.key.empty()) {
            if (!std::exchange(heading, true)) {
                Heading(T(L"Aplikacje ze Sklepu"));
            }
            Row& row = Toggle(app.name, [key = app.key] { return sys::IsAllowed(key); }, [key = app.key](bool on) { sys::Allow(key, on); });
            row.picture = app.picture;
            row.hint = app.now ? T(L"Używa teraz") : L"";
        }
    }
    for (auto& app : apps) {
        if (app.key.empty()) {
            if (!std::exchange(desktop, true)) {
                Heading(T(L"Zwykłe programy"));
                const std::wstring all = what + L"\\NonPackaged";
                Toggle(T(L"Zezwalaj zwykłym programom"), [all] { return sys::IsAllowed(all); }, [all](bool on) { sys::Allow(all, on); });
            }
            Row& row = Info(app.name, app.now ? T(L"Używa teraz") : L"");
            row.picture = app.picture;
        }
    }
    if (desktop) {
        Say(T(L"Windows ma dla zwykłych programów jeden wspólny przełącznik. Na liście są te, które już z tego korzystały."));
    }
}

// ---- Appearance and the desktop ----

inline void System::BuildFonts() {
    std::vector<sys::FontFamily> fonts;
    {
        std::lock_guard lock(m_data->mutex);
        fonts = m_data->fonts;
    }
    Push(T(L"Nowa czcionka"), T(L"Dodaj..."), [this] { PickFont(); });
    if (!fonts.empty()) {
        Heading(files::Count(fonts.size(), T(L"czcionka"), T(L"czcionki"), T(L"czcionek")));
    }
    for (auto& font : fonts) {
        Info(font.name, files::Count(font.styles, T(L"styl"), T(L"style"), T(L"stylów")));
    }
}
inline void System::PickFont() {
    ComPtr<IFileOpenDialog> dialog;
    ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    const COMDLG_FILTERSPEC types[] = {{T(L"Czcionki"), L"*.ttf;*.otf;*.ttc"}};
    const DuringDialog alive;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) && SUCCEEDED(dialog->SetFileTypes(1, types)) &&
        SUCCEEDED(dialog->Show(m_window)) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        Later([font = std::wstring(path)] { return std::wstring(sys::AddFont(font) ? L"" : T(L"Tej czcionki nie da się dodać albo już tu jest.")); });
    }
    CoTaskMemFree(path);
}
inline void System::BuildStartMenu() {
    constexpr PCWSTR key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
    Flag(T(L"Ostatnio dodane aplikacje"), L"Software\\Microsoft\\Windows\\CurrentVersion\\Start", L"ShowRecentList");
    Flag(T(L"Najczęściej używane aplikacje"), L"Software\\Microsoft\\Windows\\CurrentVersion\\Start", L"ShowFrequentList", false);
    Flag(T(L"Ostatnio otwierane pliki"), key, L"Start_TrackDocs");
    Flag(T(L"Wskazówki i polecane aplikacje"), key, L"Start_IrisRecommendations");
    g_settings.Load();
    if (g_settings.launchpad) {
        Say(T(L"Klawisz Windows otwiera teraz aplikacje Furtheris, a nie Menu Start."));
    }
}
inline void System::BuildWindows() {
    constexpr PCWSTR key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
    Toggle(T(L"Przeciągaj okna do krawędzi, by ułożyć je obok siebie"), [] { return sys::Parameter<BOOL>(SPI_GETWINARRANGING, TRUE) != FALSE; }, [this](bool on) {
        sys::Keep(SPI_SETWINARRANGING, on, nullptr);
        Build();
    });
    if (sys::Parameter<BOOL>(SPI_GETWINARRANGING, TRUE)) {
        Flag(T(L"Proponuj okno na drugą połowę"), key, L"SnapAssist");
        Flag(T(L"Układy nad przyciskiem powiększania"), key, L"EnableSnapAssistFlyout");
        Flag(T(L"Układy po przeciągnięciu okna do góry"), key, L"EnableSnapBar");
    }
    Flag(T(L"Potrząśnij oknem, by zminimalizować inne"), key, L"DisallowShaking", true, true, true);
    Row& corners = Add(Row::Link, T(L"Aktywne rogi i układ okien Furtheris"), true);
    corners.action = [this] { OpenFurtheris(0); };
}
inline void System::BuildGames() {
    Flag(T(L"Tryb gry"), L"Software\\Microsoft\\GameBar", L"AutoGameModeEnabled").hint = T(L"Gra dostaje więcej mocy, a uaktualnienia czekają.");
    Flag(T(L"Nagrywaj w tle, co się działo"), L"Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR", L"HistoricalCaptureEnabled", false, true);
    Flag(T(L"Otwieraj Xbox Game Bar przyciskiem pada"), L"Software\\Microsoft\\GameBar", L"UseNexusForGameBarEnabled");
    Windows(T(L"Karta graficzna dla każdej aplikacji"), L"ms-settings:display-advancedgraphics", true);
}
inline void System::BuildSlides() {
    ComPtr<IDesktopWallpaper> wall = Wall();
    DESKTOP_SLIDESHOW_STATE state = (DESKTOP_SLIDESHOW_STATE)0;
    const bool on = wall && SUCCEEDED(wall->GetStatus(&state)) && (state & DSS_SLIDESHOW);
    Push(T(L"Pokaz zdjęć z folderu"), on ? T(L"Zmień folder...") : T(L"Wybierz folder..."), [this] { PickSlides(); });
    if (on) {
        static const UINT times[] = {1, 10, 30, 60, 360, 1440};
        DESKTOP_SLIDESHOW_OPTIONS options = (DESKTOP_SLIDESHOW_OPTIONS)0;
        UINT tick = 0;
        wall->GetSlideshowOptions(&options, &tick);
        int chosen = 0;
        std::vector<std::wstring> items;
        for (int i = 0; i < (int)std::size(times); i++) {
            items.push_back(times[i] >= 1440 ? std::wstring(T(L"Codziennie")) : times[i] >= 60 ? Format(T(L"%d godz."), times[i] / 60) : Format(T(L"%d min"), times[i]));
            chosen = tick >= times[i] * 60000 ? i : chosen;
        }
        const bool mixed = options & DSO_SHUFFLEIMAGES;
        Menu(T(L"Zmieniaj zdjęcie co"), items, chosen, [this, options](int i) {
            if (ComPtr<IDesktopWallpaper> w = Wall()) {
                w->SetSlideshowOptions(options, times[i] * 60000);
            }
            Build();
        });
        Toggle(T(L"Losowo"), [mixed = std::make_shared<bool>(mixed)] { return *mixed; }, [this, tick](bool now) {
            if (ComPtr<IDesktopWallpaper> w = Wall()) {
                w->SetSlideshowOptions(now ? DSO_SHUFFLEIMAGES : (DESKTOP_SLIDESHOW_OPTIONS)0, tick);
            }
            Build();
        });
    }
}
inline void System::PickSlides() {
    ComPtr<IFileOpenDialog> dialog;
    ComPtr<IShellItem> folder;
    ComPtr<IShellItemArray> all;
    const DuringDialog alive;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) && SUCCEEDED(dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM)) &&
        SUCCEEDED(dialog->Show(m_window)) && SUCCEEDED(dialog->GetResult(&folder)) && SUCCEEDED(SHCreateShellItemArrayFromShellItem(folder.Get(), IID_PPV_ARGS(&all)))) {
        if (ComPtr<IDesktopWallpaper> wall = Wall(); !wall || FAILED(wall->SetSlideshow(all.Get()))) {
            Question(T(L"Nie udało się włączyć pokazu"), T(L"W tym folderze może nie być zdjęć."), T(L"OK"), [] { return std::wstring(); });
        }
        Build();
    }
}

// ---- Screens ----

inline void System::BuildScreen(const sys::Display& d, bool several) {
    const sys::Place place = sys::PlaceOf(d.device);
    Menu(T(L"Obrót"), {T(L"Standardowy"), L"90°", L"180°", L"270°"}, std::clamp(place.turn, 0, 3), [this, d](int i) {
        const int before = sys::PlaceOf(d.device).turn;
        if (i != before && sys::Turn(d.device, i)) {
            // Back by itself if nobody can read it like this.
            m_asking = Ask::Mode;
            m_beforeOn = d.device, m_turned = before;
            m_seconds = 12;
            SetTimer(m_window, kCount, 1000, nullptr);
            Load();
        }
    });
    if (const sys::Hdr hdr = sys::HdrOf(d); hdr.on >= 0) {
        Toggle(L"HDR  ·  " + d.name, [d] { return sys::HdrOf(d).on == 1; }, [hdr](bool on) { sys::SetHdr(hdr, on); }).name = L"HDR";
    }
    if (several && !d.primary) {
        Push(T(L"Główny ekran"), T(L"Ustaw jako główny"), [this, device = d.device] {
            std::vector<sys::Place> places;
            {
                std::lock_guard lock(m_data->mutex);
                for (auto& one : m_data->displays) {
                    places.push_back(sys::PlaceOf(one.device));
                }
            }
            sys::Arrange(places, device);
            Load();
        });
    }
}
inline void System::BuildScreens(const std::vector<sys::Display>& all) {
    if (!all.empty()) {
        // Again only when they have changed, or it would jump while it's dragged.
        m_placing = {};
        for (auto& d : all) {
            m_placing.places.push_back(sys::PlaceOf(d.device));
            m_placing.names.push_back(d.name);
            if (d.primary) {
                m_placing.main = d.device;
            }
        }
    }
    const displays::State screens = displays::Get();
    if (screens.count > 1 && screens.mode != displays::kUnknown) {
        Menu(T(L"Kilka ekranów"), {T(L"Rozszerzaj"), T(L"Powielaj"), T(L"Tylko pierwszy"), T(L"Tylko drugi")},
             screens.mode == displays::kExtend ? 0 : screens.mode == displays::kDuplicate ? 1 : screens.mode == displays::kOnly ? 2 : 3, [this](int i) {
                 static const displays::Mode modes[] = {displays::kExtend, displays::kDuplicate, displays::kOnly, displays::kSecond};
                 Later([mode = modes[i]] { return std::wstring(displays::Set(mode) ? L"" : T(L"Windows nie mógł tak ustawić ekranów.")); });
             }, true);
    }
    Row& night = Leads(T(L"Światło nocne"), kNight, L"", true);
    night.value = night_light::IsThere() && night_light::Get().on ? T(L"Włączone") : L"";
    Push(T(L"Poszukaj ekranów"), T(L"Szukaj"), [this] {
        SetDisplayConfig(0, nullptr, 0, nullptr, SDC_APPLY | SDC_TOPOLOGY_EXTEND | SDC_TOPOLOGY_CLONE | SDC_TOPOLOGY_INTERNAL | SDC_TOPOLOGY_EXTERNAL);  // What was chosen last for those that are there.
        Load();
    });
}
inline void System::BuildNight() {
    if (!night_light::IsThere()) {
        Info(T(L"Windows nie ma tu światła nocnego"), L"");
        Windows(T(L"Światło nocne w Windows"), L"ms-settings:nightlight");
        return;
    }
    const night_light::State now = night_light::Get();
    auto text = [](int minutes) { return Format(L"%d:%02d", minutes / 60 % 24, minutes % 60); };
    const bool sun = now.sunset >= 0 && now.sunrise >= 0;
    std::vector<std::wstring> plans{T(L"Wyłączony"), T(L"Własny")};
    std::vector<night_light::Plan> values{night_light::kNever, night_light::kTimes};
    if (night_light::KnowsSun() || now.plan == night_light::kSun) {
        plans.push_back(T(L"Od zachodu do wschodu słońca")), values.push_back(night_light::kSun);
    }
    const int chosen = (int)(std::find(values.begin(), values.end(), now.plan) - values.begin()) % (int)values.size();
    Menu(T(L"Harmonogram"), plans, chosen, [this, values, now](int i) {
        night_light::SetPlan(values[i], now.from, now.to);
        Build();
    }).hint = now.plan == night_light::kSun && sun ? Format(T(L"Od %ls do %ls"), text(now.sunset).c_str(), text(now.sunrise).c_str()) : L"";
    if (now.plan == night_light::kTimes) {
        auto when = [&](PCWSTR name, int minutes, std::function<void(int)> set) {
            std::vector<std::wstring> items;
            std::vector<int> times;
            int at = 0;
            for (int m = 0; m < 1440; m += 30) {
                if (minutes < m && minutes > m - 30) {
                    at = (int)items.size();
                    items.push_back(text(minutes)), times.push_back(minutes);
                }
                if (m == minutes) {
                    at = (int)items.size();
                }
                items.push_back(text(m)), times.push_back(m);
            }
            if (minutes > 1410) {
                at = (int)items.size();
                items.push_back(text(minutes)), times.push_back(minutes);
            }
            Menu(name, items, at, [this, times, set](int i) {
                set(times[i]);
                Build();
            });
        };
        when(T(L"Od"), now.from, [now](int m) { night_light::SetPlan(night_light::kTimes, m, now.to); });
        when(T(L"Do"), now.to, [now](int m) { night_light::SetPlan(night_light::kTimes, now.from, m); });
    }
    Toggle(T(L"Włącz teraz"), [] { return night_light::Get().on; }, [](bool on) { night_light::Set(on); }, true);
    auto warmth = std::make_shared<float>(now.warmth);
    Row& row = Slider(T(L"Ciepło barw"), [warmth] { return *warmth; }, [warmth](float x) {
        *warmth = x;
        night_light::SetWarmth(x, true);
    });
    row.done = [warmth] { night_light::SetWarmth(*warmth); };
    Say(T(L"Cieplejsze barwy wieczorem mniej męczą oczy i pomagają zasnąć."));
}

inline void System::PaintScreens(Pen& pen, const Palette& c, float left, float top, float right, float bottom) {
    const float s = m_scale;
    RECT all{};
    for (auto& p : m_placing.places) {
        UnionRect(&all, &all, &p.r);
    }
    if (IsRectEmpty(&all)) {
        return;
    }
    // Room around them, for dragging.
    const float k = std::min((right - left) * 0.62f / (all.right - all.left), (bottom - top) * 0.62f / (all.bottom - all.top));
    m_plan = {k, (left + right) / 2 - (all.left + all.right) / 2.0f * k, (top + bottom) / 2 - (all.top + all.bottom) / 2.0f * k + m_scroll.x};
    for (size_t i = 0; i < m_placing.places.size(); i++) {
        const auto& p = m_placing.places[i];
        const bool held = m_placing.held == (int)i;
        const float dx = held ? m_placing.moved.x : 0, dy = (held ? m_placing.moved.y : 0) - m_scroll.x;
        const D2D_RECT_F r{m_plan.x + p.r.left * k + dx + s, m_plan.y + p.r.top * k + dy + s, m_plan.x + p.r.right * k + dx - s, m_plan.y + p.r.bottom * k + dy - s};
        const bool main = p.device == m_placing.main;
        pen.Fill(r, 5 * s, main ? c.accent : c.dark ? Color{0.36f, 0.38f, 0.42f} : Color{0.56f, 0.59f, 0.64f});
        if (main) {
            // The menu bar, like on a Mac.
            pen.Fill({r.left + 4 * s, r.top + 4 * s, r.right - 4 * s, r.top + 8 * s}, 2 * s, {1, 1, 1, 0.85f});
        }
        pen.Stroke(r, 5 * s, c.Ink(held ? 0.5f : 0.18f), (held ? 1.8f : 1.0f) * s);
        pen.Text(m_placing.names[i], {r.left + 4 * s, r.top, r.right - 4 * s, r.bottom}, 11.5f * s, {1, 1, 1, 0.95f}, false, Ui::Center);
    }
    pen.Text(T(L"Przeciągnij ekrany tak, jak stoją na biurku."), {left, bottom - 26 * s, right, bottom - 6 * s}, 11.5f * s, c.Ink(0.5f), false, Ui::Center);
}
inline void System::HoldScreen(float x, float y) {
    for (size_t i = m_placing.places.size(); i-- > 0 && m_plan.k > 0;) {
        const RECT& r = m_placing.places[i].r;
        const float px = (x - m_plan.x) / m_plan.k, py = (y + m_scroll.x - m_plan.y) / m_plan.k;
        if (px >= r.left && px < r.right && py >= r.top && py < r.bottom) {
            m_placing.held = (int)i, m_placing.from = {x, y}, m_placing.moved = {};
            return;
        }
    }
}
inline void System::DropScreen() {
    const int held = std::exchange(m_placing.held, -1);
    const V2 moved = std::exchange(m_placing.moved, V2{});
    Invalidate();
    if (held < 0 || held >= (int)m_placing.places.size() || m_plan.k <= 0 || std::hypot(moved.x, moved.y) < 4 * m_scale) {
        return;
    }
    RECT& r = m_placing.places[held].r;
    std::vector<RECT> others;
    for (int i = 0; i < (int)m_placing.places.size(); i++) {
        if (i != held) {
            others.push_back(m_placing.places[i].r);
        }
    }
    OffsetRect(&r, (int)std::lround(moved.x / m_plan.k), (int)std::lround(moved.y / m_plan.k));
    sys::Attach(r, others);
    sys::Arrange(m_placing.places, m_placing.main);
    Load();
}

// ---- Sound ----

inline void System::BuildSounds() {
    if (sys::Balance() >= 0) {
        Heading(T(L"Balans"));
        Slider(T(L"Lewo i prawo"), [] { return std::max(0.0f, sys::Balance()); }, [](float x) { sys::SetBalance(x); });
    }
    m_mixer.Start();
    m_mixed = m_mixer.Get();
    if (!m_mixed.empty()) {
        Heading(T(L"Głośność aplikacji"));
    }
    for (auto& app : m_mixed) {
        auto now = [this, key = app.key] {
            for (auto& one : m_mixer.Get()) {
                if (one.key == key) {
                    return one.muted ? 0.0f : one.volume;
                }
            }
            return 0.0f;
        };
        Row& row = Slider(app.name, now, [this, key = app.key](float x) { m_mixer.Set(key, x, false); }, [now] { return Format(L"%d%%", (int)std::lround(now() * 100)); });
        app.key.empty() ? (void)(row.sign = kSound) : (void)(row.picture = app.key);
    }
    Heading(T(L"Efekty dźwiękowe"));
    static const std::vector<std::wstring> sounds = sys::AlertSounds();
    std::vector<std::wstring> names{T(L"Brak")};
    std::wstring current = sys::Text(HKEY_CURRENT_USER, sys::kBeep, nullptr);
    WCHAR full[MAX_PATH] = L"";
    ExpandEnvironmentStringsW(current.c_str(), full, MAX_PATH);
    int chosen = 0;
    for (auto& path : sounds) {
        std::wstring name = path.substr(path.find_last_of(L'\\') + 1);
        name.resize(name.rfind(L'.'));
        if (sys::Same(path, full)) {
            chosen = (int)names.size();
        }
        names.push_back(name);
    }
    Menu(T(L"Dźwięk ostrzeżeń"), names, chosen, [this](int i) {
        const std::wstring path = i ? sounds[i - 1] : L"";
        sys::SetText(HKEY_CURRENT_USER, sys::kBeep, nullptr, path);
        if (i) {
            sys::Play(path);
        }
        Build();
    });
    Toggle(T(L"Dźwięk przy uruchamianiu komputera"), [] {
        return !sys::Number(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Authentication\\LogonUI\\BootAnimation", L"DisableStartupSound", 0);
    }, [this](bool on) { ForAll(L"startsound", on ? L"1" : L"0"); });
}

// ---- Network ----

inline void System::BuildNetworkMore(const sys::NetworkState& net) {
    std::vector<sys::AdapterDns> dns;
    std::vector<sys::Vpn> vpns;
    {
        std::lock_guard lock(m_data->mutex);
        dns = m_data->dns, vpns = m_data->vpns;
    }
    for (auto& a : net.adapters) {
        Heading(a.wifi ? L"Wi-Fi" : L"Ethernet");
        Row& state = a.wifi ? Leads(T(L"Połączono"), kWifi) : Info(T(L"Połączono"), L"");
        state.sign = a.wifi ? kWifi : kNetwork;
        state.hint = a.name;
        Info(T(L"Adres IP"), a.address);
        Info(T(L"Router"), a.router);
        if (!a.dns.empty()) {
            Info(L"DNS", a.dns);
        }
        Info(T(L"Prędkość łącza"), a.speed >= 1000000000 ? Format(L"%.1f Gb/s", a.speed / 1e9) : Format(L"%.0f Mb/s", a.speed / 1e6));
        for (auto& one : dns) {
            if (one.name == a.name) {
                Push(T(L"Serwery DNS"), T(L"Zmień..."), [this, one] {
                    Fill(T(L"Serwery DNS"), T(L"Adresy po przecinku, na przykład 1.1.1.1, 1.0.0.1. Puste pole: te, które podaje router."), T(L"Zapisz"), {{L"DNS", one.servers, false}}, [this, one] {
                        const std::wstring servers = Written(0);
                        if (!admin::AreAddresses(servers)) {
                            return std::wstring(T(L"To nie są adresy. Każdy to cztery liczby z kropkami."));
                        }
                        ForAll(L"dns", one.id, servers);
                        return std::wstring();
                    });
                });
            }
        }
    }
    if (net.adapters.empty() && m_data->loaded) {
        Info(T(L"Brak połączenia z siecią"), L"", true);
    }
    const auto on = std::find_if(vpns.begin(), vpns.end(), [](auto& v) { return v.on; });
    Row& vpn = Leads(L"VPN", kVpn, L"", true);
    vpn.sign = kVpn, vpn.value = on != vpns.end() ? on->name : L"";
    Row& hotspot = Leads(T(L"Hotspot"), kHotspot);
    hotspot.sign = kHotspot;
    Row& proxy = Leads(T(L"Serwer proxy"), kProxy);
    proxy.sign = kNetwork, proxy.value = sys::Number(HKEY_CURRENT_USER, sys::kInternet, L"ProxyEnable", 0) ? T(L"Włączone") : L"";
    Windows(T(L"Resetowanie sieci i karty"), L"ms-settings:network-advancedsettings", true);
}
inline void System::BuildVpn() {
    std::vector<sys::Vpn> vpns;
    {
        std::lock_guard lock(m_data->mutex);
        vpns = m_data->vpns;
    }
    for (auto& vpn : vpns) {
        auto state = std::make_shared<bool>(vpn.on);
        Toggle(vpn.name, [state] { return *state; }, [this, state, name = vpn.name](bool on) {
            *state = on;
            Later([name, on] {
                const DWORD error = sys::ConnectVpn(name, on);
                return error && on ? Format(T(L"VPN się nie połączył (%u). Sprawdź adres, nazwę i hasło."), error) : std::wstring();
            });
        }).sign = kVpn;
    }
    if (vpns.empty()) {
        Info(m_data->loaded ? T(L"Nie ma tu jeszcze żadnego VPN") : T(L"Wczytuję..."), L"");
    }
    Push(T(L"Nowy VPN"), T(L"Dodaj..."), [this] {
        Fill(T(L"Nowy VPN"), T(L"Te dane podaje firma, szkoła lub dostawca VPN."), T(L"Dodaj"),
             {{T(L"Nazwa"), L"", false}, {T(L"Adres serwera"), L"", false}, {T(L"Użytkownik"), L"", false}, {T(L"Hasło"), L"", true}}, [this] {
                 const std::wstring name = Written(0), server = Written(1);
                 if (sys::Quoted(name).size() < 3 || sys::Quoted(server).size() < 3) {
                     return std::wstring(T(L"Wpisz nazwę i adres, bez cudzysłowów."));
                 }
                 Later([name, server, user = Written(2), password = Written(3)] {
                     return std::wstring(sys::AddVpn(name, server, user, password) ? L"" : T(L"Windows nie dodał tego VPN."));
                 });
                 return std::wstring();
             });
    }, true);
    for (auto& vpn : vpns) {
        if (!vpn.on) {
            Push(vpn.name, T(L"Usuń..."), [this, name = vpn.name] {
                Question(Format(T(L"Usunąć VPN „%s”?"), name.c_str()), T(L"Jego adres i hasło też znikną."), T(L"Usuń"), [this, name] {
                    sys::RemoveVpn(name);
                    Load();
                    return std::wstring();
                });
            });
        }
    }
}
inline void System::BuildProxy() {
    const std::wstring server = sys::Text(HKEY_CURRENT_USER, sys::kInternet, L"ProxyServer"), script = sys::Text(HKEY_CURRENT_USER, sys::kInternet, L"AutoConfigURL");
    auto change = [](PCWSTR value, const std::wstring& text) {
        text.empty() ? (void)RegDeleteKeyValueW(HKEY_CURRENT_USER, sys::kInternet, value) : sys::SetText(HKEY_CURRENT_USER, sys::kInternet, value, text);
        sys::InternetChanged();
    };
    Toggle(T(L"Używaj serwera proxy"), [] { return sys::Number(HKEY_CURRENT_USER, sys::kInternet, L"ProxyEnable", 0) != 0; }, [this, server](bool on) {
        if (on && server.empty()) {
            Question(T(L"Najpierw wpisz adres serwera"), L"", T(L"OK"), [] { return std::wstring(); });
            return;
        }
        sys::SetNumber(HKEY_CURRENT_USER, sys::kInternet, L"ProxyEnable", on);
        sys::InternetChanged();
    });
    Row& address = Push(T(L"Adres serwera"), T(L"Zmień..."), [this, server, change] {
        Fill(T(L"Serwer proxy"), T(L"Adres i port, na przykład proxy.firma.pl:8080."), T(L"Zapisz"), {{T(L"Adres"), server, false}}, [this, change] {
            change(L"ProxyServer", Written(0));
            if (Written(0).empty()) {
                sys::SetNumber(HKEY_CURRENT_USER, sys::kInternet, L"ProxyEnable", 0);
            }
            return std::wstring();
        });
    });
    address.hint = server;
    Row& automatic = Push(T(L"Skrypt konfiguracji"), T(L"Zmień..."), [this, script, change] {
        Fill(T(L"Skrypt konfiguracji"), T(L"Adres pliku, który sam wybiera proxy. Puste pole go wyłącza."), T(L"Zapisz"), {{T(L"Adres"), script, false}}, [this, change] {
            change(L"AutoConfigURL", Written(0));
            return std::wstring();
        });
    }, true);
    automatic.hint = script;
}
inline void System::BuildHotspot() {
    sys::Hotspot spot;
    {
        std::lock_guard lock(m_data->mutex);
        spot = m_data->hotspot;
    }
    if (!spot.there) {
        Info(m_data->loaded ? T(L"Ten komputer nie może teraz udostępniać internetu") : T(L"Wczytuję..."), L"");
        Say(T(L"Potrzebne są karta Wi-Fi i połączenie z internetem."));
        return;
    }
    auto state = std::make_shared<bool>(spot.on);
    Toggle(T(L"Udostępniaj internet przez Wi-Fi"), [state] { return *state; }, [this, state](bool on) {
        *state = on;
        Later([on] { return std::wstring(sys::TurnHotspot(on) || !on ? L"" : T(L"Nie udało się włączyć hotspotu.")); });
    });
    if (spot.on) {
        Info(T(L"Połączone urządzenia"), Format(L"%d", spot.guests));
    }
    Info(T(L"Nazwa sieci"), spot.name, true);
    Info(T(L"Hasło"), spot.password);
    Push(T(L"Nazwa i hasło"), T(L"Zmień..."), [this, spot] {
        Fill(T(L"Hotspot"), T(L"Hasło musi mieć co najmniej 8 znaków."), T(L"Zapisz"), {{T(L"Nazwa sieci"), spot.name, false}, {T(L"Hasło"), spot.password, false}}, [this] {
            const std::wstring name = Written(0), password = Written(1);
            if (name.empty() || Utf8(name).size() > 32 || password.size() < 8 || password.size() > 63) {
                return std::wstring(T(L"Nazwa może mieć do 32 znaków, a hasło od 8 do 63."));
            }
            Later([name, password] { return std::wstring(sys::NameHotspot(name, password) ? L"" : T(L"Windows nie zapisał tych zmian.")); });
            return std::wstring();
        });
    });
}

// ---- Bluetooth ----

// New devices that wait to be paired. Once when the page opens and when asked, as the
// sound of headphones can stutter while the radio looks around.
inline void System::LookNearby() {
    if (m_controls.Get().bluetooth != 1 || m_data->searching.exchange(true)) {
        return;
    }
    Later([data = m_data] {
        auto found = bluetooth::Nearby(6);
        {
            std::lock_guard lock(data->mutex);
            data->nearby = std::move(found);
        }
        data->searching = false;
        return std::wstring();
    });
}
inline void System::BuildBluetooth() {
    const int radio = m_controls.Get().bluetooth;
    if (radio >= 0) {
        Row& row = Toggle(L"Bluetooth", [this] { return m_controls.Get().bluetooth == 1; }, [this](bool) { m_controls.Do(Controls::kBluetooth); });
        row.sign = kBluetooth;
    } else if (m_data->loaded) {
        Info(T(L"Ten komputer nie ma Bluetootha"), L"");
    }
    std::vector<bluetooth::Device> devices, nearby;
    {
        std::lock_guard lock(m_data->mutex);
        devices = m_data->devices, nearby = m_data->nearby;
    }
    using bluetooth::Kind;
    auto sign = [](Kind kind) -> int {
        return kind == Kind::kHeadphones || kind == Kind::kSpeaker ? kSound : kind == Kind::kMouse ? kMouse : kind == Kind::kKeyboard ? kKeyboard
             : kind == Kind::kGamepad ? kGames : kind == Kind::kComputer ? kDisplays : kBluetooth;
    };
    if (!devices.empty()) {
        Heading(T(L"Moje urządzenia"));
    }
    for (auto& d : devices) {
        const std::wstring state = d.connected ? T(L"Połączono") : T(L"Niepołączone");
        // Only sound can be asked to connect. The rest does that by itself.
        const bool asks = d.IsAudio() && !d.lowEnergy;
        Row& row = asks ? Push(d.name, d.connected ? T(L"Rozłącz") : T(L"Połącz"), [this, d] {
            Later([d] {
                const bool good = d.connected ? bluetooth::Disconnect(d) : bluetooth::Connect(d);
                return std::wstring(good || d.connected ? L"" : T(L"Nie udało się połączyć. Zobacz, czy urządzenie jest włączone i blisko."));
            });
        }) : Info(d.name, L"");
        row.sign = sign(d.kind);
        row.hint = d.connected && d.battery >= 0 ? state + Format(L"  ·  %d%%", d.battery) : state;
    }
    if (radio == 1) {
        Heading(T(L"Urządzenia w pobliżu"));
        for (auto& d : nearby) {
            Push(d.name, T(L"Połącz"), [this, d] {
                Later([d, data = m_data] {
                    if (!bluetooth::Pair(d.address, d.lowEnergy)) {
                        return std::wstring(T(L"Nie udało się sparować. Włącz w urządzeniu tryb parowania i spróbuj jeszcze raz."));
                    }
                    std::lock_guard lock(data->mutex);
                    std::erase_if(data->nearby, [&](auto& one) { return one.address == d.address; });
                    return std::wstring();
                });
            }).sign = sign(d.kind);
        }
        if (m_data->searching) {
            Info(T(L"Szukam urządzeń..."), L"");
        } else {
            Push(nearby.empty() ? T(L"Włącz w urządzeniu tryb parowania") : T(L"Nie ma tu Twojego urządzenia?"), T(L"Szukaj"), [this] {
                LookNearby();
                Build();
            });
        }
    }
    if (!devices.empty()) {
        std::vector<std::wstring> names{T(L"Wybierz...")};
        for (auto& d : devices) {
            names.push_back(d.name);
        }
        Menu(T(L"Zapomnij urządzenie"), names, 0, [this, devices](int i) {
            if (i > 0) {
                Question(Format(T(L"Zapomnieć „%s”?"), devices[i - 1].name.c_str()), T(L"Żeby znów go używać, trzeba będzie je sparować od nowa."), T(L"Zapomnij"), [this, d = devices[i - 1]] {
                    Later([d] { return std::wstring(bluetooth::Remove(d) ? L"" : T(L"Windows nie usunął tego urządzenia.")); });
                    return std::wstring();
                });
            }
        }, true);
    }
    Windows(T(L"Mysz, klawiatura lub pad, których tu nie widać"), L"ms-settings:bluetooth", true);
}

// ---- Power ----

inline void System::BuildPowerMore(bool battery) {
    if (const int mode = sys::PowerMode(); mode >= 0) {
        Menu(T(L"Tryb zasilania"), {T(L"Mało energii"), T(L"Automatyczny"), T(L"Wysoka wydajność")}, mode, [this](int i) {
            sys::SetPowerMode(i);
            Build();
        }, true);
    }
    auto button = [&](PCWSTR name, const GUID& what, bool onBattery) {
        const int now = sys::PowerSeconds(sys::kButtons, what, onBattery);
        if (now >= 0) {
            Menu(name, {T(L"Nic nie rób"), T(L"Uśpij"), T(L"Hibernuj"), T(L"Wyłącz komputer"), T(L"Wyłącz ekran")}, std::clamp(now, 0, 4), [this, &what, onBattery](int i) {
                sys::SetPowerSeconds(sys::kButtons, what, onBattery, i);
                Build();
            });
        }
    };
    Heading(T(L"Przyciski"));
    button(T(L"Przycisk zasilania"), sys::kPowerButton, false);
    if (battery) {
        button(T(L"Przycisk zasilania, na baterii"), sys::kPowerButton, true);
        button(T(L"Zamknięcie pokrywy"), sys::kLid, false);
        button(T(L"Zamknięcie pokrywy, na baterii"), sys::kLid, true);
        Windows(T(L"Oszczędzanie baterii i jej zużycie"), L"ms-settings:batterysaver", true);
    }
}

// ---- The keyboard, the touchpad and printers ----

inline void System::BuildLayoutsInUse() {
    const auto layouts = sys::LayoutsInUse();
    for (auto& one : layouts) {
        if (layouts.size() > 1) {
            Push(one.name, T(L"Usuń"), [this, one] {
                Question(Format(T(L"Usunąć „%s”?"), one.name.c_str()), T(L"Możesz go potem dodać z powrotem."), T(L"Usuń"), [one] {
                    return std::wstring(sys::InstallLayout(one.id, false) ? L"" : T(L"Windows nie usunął tego układu."));
                });
            });
        } else {
            Info(one.name, L"");
        }
    }
    Leads(T(L"Dodaj układ klawiatury"), kLayouts);
    Leads(T(L"Pisanie"), kTyping, L"", true);
    Leads(T(L"Język i region"), kLanguage);
}
inline void System::BuildLayouts() {
    std::vector<sys::Layout> all;
    {
        std::lock_guard lock(m_data->mutex);
        all = m_data->layouts;
    }
    const auto used = sys::LayoutsInUse();
    if (all.empty()) {
        Info(T(L"Wczytuję..."), L"");
    }
    for (auto& one : all) {
        const bool there = std::any_of(used.begin(), used.end(), [&](auto& u) { return sys::Same(u.id, one.id); });
        if (there) {
            Info(one.name, T(L"Dodany"));
        } else {
            Push(one.name, T(L"Dodaj"), [this, one] {
                if (!sys::InstallLayout(one.id, true)) {
                    Question(T(L"Windows nie dodał tego układu."), L"", T(L"OK"), [] { return std::wstring(); });
                }
                Build();
            });
        }
    }
}
inline void System::BuildTyping() {
    constexpr PCWSTR touch = L"Software\\Microsoft\\TabletTip\\1.7", input = L"Software\\Microsoft\\input\\Settings";
    Flag(T(L"Autokorekta"), touch, L"EnableAutocorrection");
    Flag(T(L"Podkreślaj błędy"), touch, L"EnableSpellchecking");
    Flag(T(L"Podpowiadaj słowa podczas pisania"), input, L"EnableHwkbTextPrediction", false, true);
    Flag(T(L"Podpowiadaj w kilku językach"), input, L"MultilingualEnabled", false);
    Flag(T(L"Historia schowka"), L"Software\\Microsoft\\Clipboard", L"EnableClipboardHistory", false, true).hint = T(L"Win+V pokazuje, co było kopiowane.");
    Toggle(T(L"Podkreślaj litery skrótów w menu"), [] { return sys::Parameter<BOOL>(SPI_GETKEYBOARDCUES, FALSE) != FALSE; }, [](bool on) { sys::Keep(SPI_SETKEYBOARDCUES, 0, (void*)(ULONG_PTR)on); }, true);
}
inline void System::BuildTouchpad() {
    if (!sys::ReadTouchpad(m_pad)) {
        Info(T(L"Ten komputer nie ma gładzika"), L"");
        return;
    }
    auto flag = [this](PCWSTR name, std::function<bool(const sys::Touchpad&)> get, std::function<void(sys::Touchpad&, bool)> set, bool newCard = false) {
        return &Toggle(name, [this, get] { return get(m_pad); }, [this, set](bool on) {
            sys::ChangeTouchpad([&](sys::Touchpad& pad) { set(pad, on); });
            sys::ReadTouchpad(m_pad);
        }, newCard);
    };
    Row& speed = Slider(T(L"Szybkość wskaźnika"), [this] { return std::clamp(m_pad.speed / 20.0f, 0.0f, 1.0f); }, [this](float x) { m_pad.speed = (UINT)std::lround(x * 20); });
    speed.done = [this] {
        sys::ChangeTouchpad([&](sys::Touchpad& pad) { pad.speed = m_pad.speed; });
    };
    Menu(T(L"Czułość"), {T(L"Największa"), T(L"Duża"), T(L"Średnia"), T(L"Mała")}, std::clamp((int)m_pad.sensitivity, 0, 3), [this](int i) {
        sys::ChangeTouchpad([&](sys::Touchpad& pad) { pad.sensitivity = (UINT)i; });
        Build();
    });
    flag(T(L"Stuknij, aby kliknąć"), [](auto& p) { return p.tap != 0; }, [](auto& p, bool on) { p.tap = on; }, true);
    flag(T(L"Stuknij dwoma palcami: prawy przycisk"), [](auto& p) { return p.twoFingerTap != 0; }, [](auto& p, bool on) { p.twoFingerTap = on; });
    flag(T(L"Stuknij dwa razy i przeciągaj"), [](auto& p) { return p.tapDrag != 0; }, [](auto& p, bool on) { p.tapDrag = on; });
    flag(T(L"Prawy dolny róg: prawy przycisk"), [](auto& p) { return p.cornerClick != 0; }, [](auto& p, bool on) { p.cornerClick = on; });
    flag(T(L"Przewijaj dwoma palcami"), [](auto& p) { return p.pan != 0; }, [](auto& p, bool on) { p.pan = on; }, true);
    // What Windows calls reversed is up when the fingers go up, like on a Mac.
    flag(T(L"Naturalne przewijanie"), [](auto& p) { return p.reversed == 0; }, [](auto& p, bool on) { p.reversed = !on; })->hint = T(L"Strona idzie za palcami.");
    flag(T(L"Powiększaj, rozsuwając palce"), [](auto& p) { return p.zoom != 0; }, [](auto& p, bool on) { p.zoom = on; });
    flag(T(L"Działa także przy podłączonej myszy"), [](auto& p) { return p.withMouse != 0; }, [](auto& p, bool on) { p.withMouse = on; }, true);
    Windows(T(L"Gesty trzema i czterema palcami"), L"ms-settings:devices-touchpad", true);
}
inline void System::BuildPrinters() {
    std::vector<sys::Printer> all;
    {
        std::lock_guard lock(m_data->mutex);
        all = m_data->printers;
    }
    for (auto& one : all) {
        Row& row = Push(one.name, T(L"Kolejka..."), [name = one.name] {
            const std::wstring line = L"printui.dll,PrintUIEntry /o /n \"" + name + L"\"";
            ShellExecuteW(nullptr, nullptr, sys::SystemFile(L"rundll32.exe").c_str(), line.c_str(), nullptr, SW_SHOWNORMAL);
        });
        row.sign = kPrinters;
        row.hint = one.main ? T(L"Domyślna") : one.state & PRINTER_STATUS_OFFLINE ? T(L"Niedostępna") : one.jobs ? files::Count(one.jobs, T(L"dokument w kolejce"), T(L"dokumenty w kolejce"), T(L"dokumentów w kolejce")) : L"";
    }
    if (all.empty()) {
        Info(m_data->loaded ? T(L"Nie ma tu jeszcze drukarki") : T(L"Wczytuję..."), L"");
    } else {
        std::vector<std::wstring> names;
        int chosen = 0;
        for (auto& one : all) {
            chosen = one.main ? (int)names.size() : chosen;
            names.push_back(one.name);
        }
        Menu(T(L"Domyślna drukarka"), names, chosen, [this, names](int i) {
            sys::UsePrinter(names[i]);
            Load();
        }, true);
    }
    Windows(T(L"Dodaj drukarkę lub skaner"), L"ms-settings:printers", true);
}

// ---- Time, language and region ----

inline void System::BuildZone(const std::wstring& name) {
    std::vector<sys::Zone> zones;
    {
        std::lock_guard lock(m_data->mutex);
        zones = m_data->zones;
    }
    if (zones.empty()) {
        Info(T(L"Strefa czasowa"), name);
        return;
    }
    const std::wstring now = sys::ZoneNow();
    std::vector<std::wstring> names;
    int chosen = 0;
    for (auto& zone : zones) {
        chosen = now == zone.info.TimeZoneKeyName ? (int)names.size() : chosen;
        names.push_back(zone.name);
    }
    Menu(T(L"Strefa czasowa"), names, chosen, [this, zones](int i) {
        if (!sys::SetZone(zones[i])) {
            Question(T(L"Windows nie zmienił strefy."), L"", T(L"OK"), [] { return std::wstring(); });
        }
        Build();
    });
}
inline void System::BuildTimeMore() {
    auto automatic = [] { return sys::Text(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\W32Time\\Parameters", L"Type") != L"NoSync"; };
    Toggle(T(L"Ustawiaj datę i godzinę automatycznie"), automatic, [this](bool on) { ForAll(L"autotime", on ? L"1" : L"0"); }, true);
    Toggle(T(L"Ustawiaj strefę według położenia"), [] { return sys::Number(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\tzautoupdate", L"Start", 4) == 3; },
           [this](bool on) { ForAll(L"autozone", on ? L"1" : L"0"); });
    if (!automatic()) {
        Push(T(L"Data i godzina"), T(L"Ustaw..."), [this] {
            SYSTEMTIME t;
            GetLocalTime(&t);
            Fill(T(L"Data i godzina"), T(L"Rok, miesiąc i dzień, a potem godzina."), T(L"Ustaw"),
                 {{T(L"Data"), Format(L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay), false}, {T(L"Godzina"), Format(L"%02d:%02d", t.wHour, t.wMinute), false}}, [this] {
                     const std::wstring when = Written(0) + L" " + Written(1);
                     SYSTEMTIME checked;
                     if (!admin::ReadTime(when, checked)) {
                         return std::wstring(T(L"Wpisz datę jak 2027-01-31 i godzinę jak 18:30."));
                     }
                     ForAll(L"time", when);
                     return std::wstring();
                 });
        });
    }
}
inline void System::BuildLanguage() {
    WCHAR name[LOCALE_NAME_MAX_LENGTH] = L"", shown[128] = L"";
    LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), name, ARRAYSIZE(name), 0);
    GetLocaleInfoEx(name, LOCALE_SLOCALIZEDDISPLAYNAME, shown, ARRAYSIZE(shown));
    Info(T(L"Język Windows"), shown);
    Windows(T(L"Dodaj lub zmień język Windows"), L"ms-settings:regionlanguage");
    g_settings.Load();
    Menu(T(L"Język Furtheris"), {T(L"Jak Windows"), L"Polski", L"English"}, g_settings.language, [this](int i) {
        Own([i](Settings& s) { s.language = i; });
        g_language = i;
        Relabel();
    });
    std::vector<sys::Region> regions;
    {
        std::lock_guard lock(m_data->mutex);
        regions = m_data->regions;
    }
    bool newCard = true;
    if (!regions.empty()) {
        const std::wstring now = sys::RegionNow();
        std::vector<std::wstring> names;
        int chosen = 0;
        for (auto& region : regions) {
            chosen = sys::Same(region.code, now) ? (int)names.size() : chosen;
            names.push_back(region.name);
        }
        Menu(T(L"Kraj lub region"), names, chosen, [this, regions](int i) {
            std::wstring code = regions[i].code;
            SetUserGeoName(code.data());
            Build();
        }, std::exchange(newCard, false));
    }
    // One of those that are usual, or one's own.
    auto formats = [&](PCWSTR title, LCTYPE what, std::vector<std::wstring> all, const std::function<std::wstring(const std::wstring&)>& look) {
        const std::wstring now = sys::Locale(what);
        auto at = std::find(all.begin(), all.end(), now);
        if (at == all.end()) {
            at = all.insert(all.begin(), now);
        }
        const int chosen = (int)(at - all.begin());
        std::vector<std::wstring> names;
        for (auto& one : all) {
            names.push_back(look(one));
        }
        Menu(title, names, chosen, [this, what, all](int i) {
            sys::SetLocale(what, all[i]);
            Build();
        }, std::exchange(newCard, false));
    };
    int first = 0;
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IFIRSTDAYOFWEEK | LOCALE_RETURN_NUMBER, (PWSTR)&first, sizeof(first) / sizeof(WCHAR));
    std::vector<std::wstring> days;
    for (int i = 0; i < 7; i++) {
        days.push_back(sys::Locale(LOCALE_SDAYNAME1 + i));
    }
    Menu(T(L"Pierwszy dzień tygodnia"), days, std::clamp(first, 0, 6), [this](int i) {
        sys::SetLocale(LOCALE_IFIRSTDAYOFWEEK, Format(L"%d", i));
        Build();
    }, std::exchange(newCard, false));
    SYSTEMTIME today;
    GetLocalTime(&today);
    formats(T(L"Zapis daty"), LOCALE_SSHORTDATE, {L"dd.MM.yyyy", L"d.MM.yyyy", L"yyyy-MM-dd", L"dd/MM/yyyy", L"M/d/yyyy"}, [&](const std::wstring& f) { return clock_face::DateText(today, f.c_str()); });
    formats(T(L"Zapis liczb"), LOCALE_SDECIMAL, {L",", L"."}, [](const std::wstring& f) { return L"1234" + f + L"56"; });
    Menu(T(L"Miary"), {T(L"Metryczne"), T(L"Amerykańskie")}, sys::Locale(LOCALE_IMEASURE) == L"1", [this](int i) {
        sys::SetLocale(LOCALE_IMEASURE, i ? L"1" : L"0");
        Build();
    });
    Leads(T(L"Data i godzina"), kTime, L"", true);
    Leads(T(L"Klawiatura"), kKeyboard);
}

// ---- Apps ----

inline void System::BuildDefaults() {
    const struct {
        PCWSTR name, kind;
    } files[] = {{T(L"Dokumenty PDF"), L".pdf"}, {T(L"Zdjęcia JPG"), L".jpg"}, {T(L"Zdjęcia PNG"), L".png"}, {T(L"Muzyka MP3"), L".mp3"}, {T(L"Filmy MP4"), L".mp4"}, {T(L"Tekst"), L".txt"}, {T(L"Archiwa ZIP"), L".zip"}};
    auto by = [](PCWSTR kind) {
        std::wstring name = sys::OpenedBy(kind);
        return name.empty() ? std::wstring(T(L"Nic nie wybrano")) : name;
    };
    Windows(T(L"Przeglądarka"), L"ms-settings:defaultapps").value = by(L"http");
    Windows(T(L"Poczta"), L"ms-settings:defaultapps").value = by(L"mailto");
    Heading(T(L"Pliki"));
    for (auto& one : files) {
        Push(one.name, T(L"Zmień..."), [this, kind = one.kind] {
            sys::ChooseWhatOpens(m_window, kind);
            Build();
        }).hint = by(one.kind);
    }
    Say(T(L"Windows nie pozwala programom zmieniać tego za Ciebie, więc ostatni krok jest zawsze w jego okienku."));
}
inline void System::BuildStoreApps() {
    std::vector<sys::StoreApp> store;
    {
        std::lock_guard lock(m_data->mutex);
        store = m_data->store;
    }
    if (!store.empty()) {
        Heading(T(L"Aplikacje ze Sklepu"));
    }
    for (auto& app : store) {
        Row& row = Push(app.name, T(L"Odinstaluj..."), [this, app] {
            Question(Format(T(L"Odinstalować „%s”?"), app.name.c_str()), T(L"Zniknie razem ze swoimi danymi."), T(L"Odinstaluj"), [this, app] {
                Later([app] { return std::wstring(sys::RemoveStoreApp(app) ? L"" : T(L"Windows nie pozwolił usunąć tej aplikacji.")); });
                return std::wstring();
            });
        });
        row.picture = sys::kAppsFolder + app.id;
    }
}
inline void System::BuildSharedStart() {
    std::vector<sys::StoreStarter> store;
    {
        std::lock_guard lock(m_data->mutex);
        store = m_data->storeStarters;
    }
    if (!store.empty()) {
        Heading(T(L"Aplikacje ze Sklepu"));
    }
    for (auto& one : store) {
        auto state = std::make_shared<bool>(one.on);
        Toggle(one.name, [state] { return *state; }, [state, one](bool on) {
            *state = on;
            sys::SetStoreStarter(one, on);
        });
    }
    if (const auto shared = sys::SharedStarters(); !shared.empty()) {
        Heading(T(L"Dla wszystkich użytkowników"));
        for (auto& one : shared) {
            Toggle(one.name, [on = one.on] { return on; }, [this, more = one.more](bool on) { ForAll(L"starter", on ? L"1" : L"0", more); });
        }
    }
}

// ---- The disk ----

inline void System::BuildDiskMore() {
    sys::Space space;
    {
        std::lock_guard lock(m_data->mutex);
        space = m_data->space;
    }
    Add(Row::Space, T(L"Co zajmuje miejsce"), true);
    if (!space.counted && !m_data->counting.exchange(true)) {
        std::thread([data = m_data, window = m_window] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
            sys::Space now;
            sys::CountSpace(now, [&] {
                {
                    std::lock_guard lock(data->mutex);
                    data->space = now;
                }
                PostMessageW(window, kLoaded, kDisk, 0);
                return !data->gone;
            });
            data->counting = false;
            PostMessageW(window, kLoaded, kDisk, 0);
            SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_END);
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
        }).detach();
    }
    const unsigned long long old = space.size[sys::Space::kTemp] - std::min(space.size[sys::Space::kTemp], space.recent);
    Row& temp = Push(T(L"Pliki tymczasowe"), T(L"Wyczyść..."), [this] {
        Question(T(L"Usunąć pliki tymczasowe?"), T(L"Znikną na stałe. Pliki z ostatniej doby i te, których coś używa, zostaną."), T(L"Wyczyść"), [this] {
            Later([data = m_data] {
                const unsigned long long freed = sys::CleanTemp();
                {
                    std::lock_guard lock(data->mutex);
                    data->space.counted = 0;  // It's counted again.
                }
                return Format(T(L"Odzyskano %s."), files::FormatSize(freed).c_str());
            });
            return std::wstring();
        });
    }, true);
    temp.hint = space.counted > sys::Space::kTemp ? files::FormatSize(old) : T(L"Liczę...");
    constexpr PCWSTR sense = L"Software\\Microsoft\\Windows\\CurrentVersion\\StorageSense\\Parameters\\StoragePolicy";
    Flag(T(L"Czyść samo, gdy brakuje miejsca"), sense, L"01", false);
}
inline void System::PaintSpace(Pen& pen, const Palette& c, const Row& row, float left, float top, float right) {
    static const Color colors[] = {{0.93f, 0.36f, 0.42f}, {0.98f, 0.62f, 0.22f}, {0.95f, 0.80f, 0.25f}, {0.36f, 0.76f, 0.46f}, {0.94f, 0.45f, 0.68f}, {0.30f, 0.62f, 0.96f}, {0.55f, 0.45f, 0.92f}, {0.55f, 0.58f, 0.64f}};
    const PCWSTR names[] = {T(L"Aplikacje"), T(L"Dokumenty"), T(L"Pobrane"), T(L"Zdjęcia"), T(L"Muzyka"), T(L"Filmy"), T(L"Tymczasowe"), T(L"System")};
    sys::Space space;
    {
        std::lock_guard lock(m_data->mutex);
        space = m_data->space;
    }
    const float s = m_scale, in = left + 13 * s, end = right - 14 * s;
    pen.Text(row.name, {in, top + 8 * s, end, top + 30 * s}, 14 * s, c.Ink(0.92f));
    pen.Text(m_data->counting ? T(L"Liczę...") : space.total ? files::FormatSize(space.total - std::min(space.free, space.total)) + T(L" zajęte") : L"", {in, top + 8 * s, end, top + 30 * s}, 12.5f * s, c.Ink(0.55f), false, Ui::Right);
    const D2D_RECT_F bar{in, top + 36 * s, end, top + 54 * s};
    pen.Fill(bar, 5 * s, c.Ink(0.10f));
    if (!space.total) {
        return;
    }
    float x = bar.left;
    const float whole = bar.right - bar.left, used = whole * (1 - (float)((double)space.free / space.total));
    for (int i = 0; i < sys::Space::kKinds; i++) {
        const float wide = std::min((float)(whole * ((double)space.size[i] / space.total)), bar.left + used - x);
        if (wide > 1.5f * s) {
            pen.Fill({x, bar.top, x + wide - s, bar.bottom}, 2 * s, colors[i]);
            x += wide;
        }
    }
    if (space.counted == sys::Space::kKinds && bar.left + used - x > 2 * s) {
        pen.Fill({x, bar.top, bar.left + used, bar.bottom}, 2 * s, c.Ink(0.28f));  // All the rest.
    }
    const float each = whole / 4;
    for (int i = 0; i < sys::Space::kKinds; i++) {
        const float at = in + (i % 4) * each, y = top + (71 + i / 4 * 23) * s;
        pen.Dot(at + 4 * s, y, 4 * s, colors[i]);
        pen.Text(std::wstring(names[i]) + (i < space.counted ? L"  " + files::FormatSize(space.size[i]) : L""), {at + 13 * s, y - 10 * s, at + each - 4 * s, y + 10 * s}, 11.5f * s, c.Ink(0.7f));
    }
}

// ---- Accessibility ----

inline void System::BuildEaseMore() {
    Toggle(T(L"Klawisze trwałe"), [] { return sys::HasFlag<STICKYKEYS>(SPI_GETSTICKYKEYS, SKF_STICKYKEYSON); },
           [](bool on) { sys::SetFlag<STICKYKEYS>(SPI_GETSTICKYKEYS, SPI_SETSTICKYKEYS, SKF_STICKYKEYSON, on); }).hint = T(L"Shift, Ctrl i Alt działają po kolei, a nie razem.");
    Toggle(T(L"Klawisze filtru"), [] { return sys::HasFlag<FILTERKEYS>(SPI_GETFILTERKEYS, FKF_FILTERKEYSON); },
           [](bool on) { sys::SetFlag<FILTERKEYS>(SPI_GETFILTERKEYS, SPI_SETFILTERKEYS, FKF_FILTERKEYSON, on); }).hint = T(L"Pomija krótkie i powtórzone naciśnięcia.");
    Toggle(T(L"Mysz z klawiatury numerycznej"), [] { return sys::HasFlag<MOUSEKEYS>(SPI_GETMOUSEKEYS, MKF_MOUSEKEYSON); },
           [](bool on) { sys::SetFlag<MOUSEKEYS>(SPI_GETMOUSEKEYS, SPI_SETMOUSEKEYS, MKF_MOUSEKEYSON, on); });
    Heading(T(L"Wzrok"));
    auto pointer = std::make_shared<float>((sys::PointerSize() - 1) / 14.0f);
    Slider(T(L"Rozmiar wskaźnika"), [pointer] { return *pointer; }, [pointer](float x) { *pointer = std::round(x * 14) / 14; }, [pointer] { return Format(L"%d", 1 + (int)std::lround(*pointer * 14)); }).done = [pointer] {
        sys::SetPointerSize(1 + (int)std::lround(*pointer * 14));
    };
    Menu(T(L"Filtry kolorów"), {T(L"Brak"), T(L"Skala szarości"), T(L"Odwrócone"), T(L"Odwrócone, szare"), T(L"Trudno widzę zielony"), T(L"Trudno widzę czerwony"), T(L"Trudno widzę niebieski")},
         sys::Number(HKEY_CURRENT_USER, sys::kFilters, L"Active", 0) ? 1 + std::clamp((int)sys::Number(HKEY_CURRENT_USER, sys::kFilters, L"FilterType", 0), 0, 5) : 0, [this](int i) {
             static const int kinds[] = {0, 1, 2, 3, 4, 5, 6};
             sys::SetFilter(kinds[i]);
             Build();
         });
    auto magnifier = std::make_shared<bool>(sys::IsRunning(L"Magnify.exe")), narrator = std::make_shared<bool>(sys::IsRunning(L"Narrator.exe"));
    Toggle(T(L"Lupa"), [magnifier] { return *magnifier; }, [magnifier](bool on) {
        *magnifier = on;
        on ? (void)ShellExecuteW(nullptr, nullptr, sys::SystemFile(L"Magnify.exe").c_str(), nullptr, nullptr, SW_SHOWNORMAL) : sys::PressKeys({VK_LWIN, VK_ESCAPE});
    });
    Toggle(T(L"Narrator"), [narrator] { return *narrator; }, [narrator](bool on) {
        *narrator = on;
        on ? (void)ShellExecuteW(nullptr, nullptr, sys::SystemFile(L"Narrator.exe").c_str(), nullptr, nullptr, SW_SHOWNORMAL) : sys::PressKeys({VK_LWIN, VK_CONTROL, VK_RETURN});
    }).hint = T(L"Czyta na głos to, co jest na ekranie.");
    Heading(T(L"Słuch"));
    Toggle(T(L"Dźwięk mono"), [] { return sys::Number(HKEY_CURRENT_USER, L"Software\\Microsoft\\Multimedia\\Audio", L"AccessibilityMonoMixState", 0) != 0; },
           [](bool on) { sys::SetNumber(HKEY_CURRENT_USER, L"Software\\Microsoft\\Multimedia\\Audio", L"AccessibilityMonoMixState", on); }).hint = T(L"Działa po ponownym zalogowaniu.");
    Leads(T(L"Napisy"), kCaptions);
    Windows(T(L"Rozmiar tekstu"), L"ms-settings:easeofaccess-display", true);
    Windows(T(L"Duży kontrast"), L"ms-settings:easeofaccess-highcontrast");
    Windows(T(L"Ustawienia lupy i narratora"), L"ms-settings:easeofaccess-magnifier");
}
inline void System::BuildCaptions() {
    constexpr PCWSTR key = L"Software\\Microsoft\\Windows\\CurrentVersion\\ClosedCaptioning";
    auto choice = [&](PCWSTR name, PCWSTR value, std::vector<std::wstring> items, bool newCard = false) {
        const int now = std::clamp((int)sys::Number(HKEY_CURRENT_USER, key, value, 0), 0, (int)items.size() - 1);
        Menu(name, std::move(items), now, [this, value](int i) {
            sys::SetNumber(HKEY_CURRENT_USER, key, value, (DWORD)i);
            Build();
        }, newCard);
    };
    Push(T(L"Napisy na żywo"), T(L"Otwórz"), [] { ShellExecuteW(nullptr, nullptr, sys::SystemFile(L"LiveCaptions.exe").c_str(), nullptr, nullptr, SW_SHOWNORMAL); }).hint = T(L"Zamieniają na tekst to, co słychać z komputera.");
    const std::vector<std::wstring> colors{T(L"Domyślny"), T(L"Biały"), T(L"Czarny"), T(L"Czerwony"), T(L"Zielony"), T(L"Niebieski"), T(L"Żółty"), T(L"Purpurowy"), T(L"Turkusowy")};
    Heading(T(L"Napisy w filmach"));
    choice(T(L"Kolor tekstu"), L"CaptionColor", colors);
    choice(T(L"Rozmiar tekstu"), L"CaptionSize", {T(L"Domyślny"), L"50%", L"100%", L"150%", L"200%"});
    choice(T(L"Kolor tła"), L"BackgroundColor", colors);
    choice(T(L"Tło"), L"BackgroundOpacity", {T(L"Domyślny"), T(L"Pełne"), T(L"Półprzezroczyste"), T(L"Lekkie"), T(L"Bez tła")});
}
