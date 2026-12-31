// The panels that open from the control center and the menu bar, like those of the Mac:
// the networks around, which screens show what, do not disturb, and the night light.
#pragma once
#include "../apps/system_backend.h"
#include "../core/displays.h"
#include "../core/focus.h"
#include "../core/night_light.h"
#include "controls.h"
#include "panel.h"
#include "windows.h"

namespace quick {

enum Page { kWifi, kScreens, kFocus, kNight, kPages };

// What takes a while to find out, on a thread that only runs while the panel is open.
struct Seen {
    std::vector<sys::Network> networks;
    bool hasWifi = false, denied = false, wired = false;
    displays::State screens;
    bool ready = false;
};
class Watcher {
   public:
    void Start(Page page) {
        Stop();
        m_state = std::make_shared<State>();
        std::thread([state = m_state, page] { Run(*state, page); }).detach();
    }
    void Stop() {
        if (m_state) {
            std::lock_guard lock(m_state->mutex);
            m_state->stop = true;
            m_state->wake.notify_all();
        }
        m_state = nullptr;
    }
    // On that thread, one after another.
    void Do(std::function<void()> what) {
        if (m_state) {
            std::lock_guard lock(m_state->mutex);
            m_state->wishes.push_back(std::move(what));
            m_state->wake.notify_all();
        }
    }
    // Returns whether there's something new.
    bool Take(Seen& seen) {
        if (!m_state) {
            return false;
        }
        std::lock_guard lock(m_state->mutex);
        if (!std::exchange(m_state->fresh, false)) {
            return false;
        }
        seen = m_state->seen;
        return true;
    }

   private:
    struct State {
        std::mutex mutex;
        std::condition_variable wake;
        std::vector<std::function<void()>> wishes;
        Seen seen;
        bool stop = false, fresh = false;
    };
    static void Run(State& state, Page page) {
        std::unique_ptr<sys::Wlan> wlan;
        double scanAt = 0;
        std::unique_lock lock(state.mutex);
        while (!state.stop) {
            const auto wishes = std::exchange(state.wishes, {});
            lock.unlock();
            for (const auto& wish : wishes) {
                wish();
            }
            Seen seen;
            if (page == kWifi) {
                if (!wlan) {
                    wlan = std::make_unique<sys::Wlan>();
                }
                seen.hasWifi = wlan->there;
                if (wlan->there) {
                    if (Seconds() >= scanAt) {
                        scanAt = Seconds() + 10;
                        wlan->Scan();
                    }
                    seen.denied = wlan->List(seen.networks) == ERROR_ACCESS_DENIED;
                }
                for (const sys::Adapter& adapter : sys::Adapters()) {
                    seen.wired |= !adapter.wifi;
                }
            } else if (page == kScreens) {
                seen.screens = displays::Get();
            }
            seen.ready = true;
            lock.lock();
            state.seen = std::move(seen);
            state.fresh = true;
            if (state.wishes.empty() && !state.stop) {
                state.wake.wait_for(lock, std::chrono::milliseconds(1500));
            }
        }
    }
    std::shared_ptr<State> m_state;
};

inline std::wstring ClockText(int minutes) {
    SYSTEMTIME t{};
    t.wYear = 2026, t.wMonth = t.wDay = 1, t.wHour = (WORD)(minutes / 60 % 24), t.wMinute = (WORD)(minutes % 60);
    WCHAR text[32] = L"";
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &t, nullptr, text, ARRAYSIZE(text));
    return text;
}
inline std::wstring ClockText(time_t at) {
    const tm t = *localtime(&at);
    return ClockText(t.tm_hour * 60 + t.tm_min);
}

}  // namespace quick

class QuickPanel : public Panel {
   public:
    // Its right edge is at `x`. The same page again closes it.
    void Open(quick::Page page, float x, float y, const RECT& screen, float scale, HMONITOR monitor, HWND back) {
        if (IsOpen()) {
            Close();
            if (page == m_page) {
                return;
            }
        }
        m_page = page;
        m_seen = {};
        m_joining = {};
        m_problem.clear();
        m_wanted.clear();
        m_password.Set(L"");
        m_all = m_showPassword = false;
        m_scroll = 0;
        m_hot = m_down = -1;
        m_screenMode = displays::kUnknown;
        m_nightAt = 0;
        if (g_testDraw || g_film) {
            Pretend();
        } else {
            m_watcher.Start(page);
            if (page == quick::kWifi) {
                m_controls.Start(monitor);
            }
        }
        LookAtNight();
        m_scale = scale;
        Build();
        const float width = kWidth * scale, right = std::min(x, screen.right - 12 * scale);
        m_most = std::min(620 * scale, screen.bottom - y - 12 * scale);
        Show(std::max(right - width, screen.left + 12 * scale), y, width, Height(), m_most, scale, back);
    }
    quick::Page Page() const { return m_page; }

   private:
    static constexpr float kWidth = 306;
    enum Kind { kTitle, kLabel, kItem, kSlider, kTimes, kPasswordRow, kNote, kLink, kLine };
    enum Icon { kNoIcon, kIconWifi, kIconWired, kIconMoon, kIconHour, kIconEvening, kIconOnly, kIconDuplicate, kIconExtend, kIconSecond };
    struct Row {
        Kind kind = kItem;
        std::wstring text, more;
        Icon icon = kNoIcon;
        int on = -1;          // Of a title: its switch. Of an item: lit, or with a mark if it has no icon.
        int signal = -1;
        bool lock = false, off = false, folded = false, folds = false;
        std::function<void()> click;
        float top = 0, high = 0;
    };

    // ---- What's in it ----

    void Add(Row row) {
        const float s = m_scale;
        row.high = s * (row.kind == kTitle ? 42 : row.kind == kLabel ? 26 : row.kind == kItem ? (row.more.empty() ? 36 : 44) : row.kind == kSlider ? 54 : row.kind == kTimes ? 40 : row.kind == kPasswordRow ? 82 : row.kind == kLink ? 32 : row.kind == kLine ? 11 : 0);
        if (row.kind == kNote) {
            ComPtr<IDWriteTextLayout> layout;
            DWRITE_TEXT_METRICS metrics{};
            IDWriteTextFormat* font = Ui::Font(12 * s, false, Ui::Left, true);
            row.high = 40 * s;
            if (font && SUCCEEDED(Ui::DWrite()->CreateTextLayout(row.text.c_str(), (UINT32)row.text.size(), font, (kWidth - 32) * s, 1000, &layout)) && SUCCEEDED(layout->GetMetrics(&metrics))) {
                row.high = std::ceil(metrics.height) + 12 * s;
            }
        }
        row.top = m_rows.empty() ? 6 * s : m_rows.back().top + m_rows.back().high;
        m_rows.push_back(std::move(row));
    }
    float Full() const { return m_rows.empty() ? 0 : m_rows.back().top + m_rows.back().high + 8 * m_scale; }
    float Height() const { return std::min(Full(), m_most); }
    void Rebuild() {
        Build();
        m_scroll = std::clamp(m_scroll, 0.0f, std::max(0.0f, Full() - m_most));
        m_hot = m_hot < (int)m_rows.size() ? m_hot : -1;
        Grow(Height());
        Repaint();
    }
    void Build() {
        m_rows.clear();
        switch (m_page) {
            case quick::kWifi: BuildWifi(); break;
            case quick::kScreens: BuildScreens(); break;
            case quick::kFocus: BuildFocus(); break;
            default: BuildNight(); break;
        }
    }
    void Link(PCWSTR text, PCWSTR target) {
        Add({.kind = kLine});
        Add({.kind = kLink, .text = text, .click = [this, target] {
                 Close();
                 windows::Open(target);
             }});
    }

    void BuildWifi() {
        const int radio = m_controls.Get().wifi;
        const bool wifi = m_seen.hasWifi || radio >= 0, on = radio != 0;
        if (wifi) {
            Add({.kind = kTitle, .text = L"Wi-Fi", .on = on, .click = [this] {
                     m_controls.Do(Controls::kWifi);
                     m_joining = {};
                     m_problem.clear();
                     Rebuild();
                 }});
        } else {
            Add({.kind = kTitle, .text = T(L"Sieć")});
        }
        if (m_seen.wired) {
            Add({.text = L"Ethernet", .more = T(L"Połączono"), .icon = kIconWired, .on = 1, .click = [this] { Close(), windows::Open(L"ms-settings:network-ethernet"); }});
        } else if (!wifi) {
            Add({.kind = kNote, .text = m_seen.ready ? T(L"Ten komputer nie jest połączony z siecią.") : T(L"Szukanie...")});
        }
        if (wifi && on) {
            if (m_seen.denied) {
                Add({.kind = kNote, .text = T(L"Windows pokazuje sieci dopiero wtedy, gdy lokalizacja jest włączona.")});
                Add({.kind = kLink, .text = T(L"Włącz lokalizację..."), .click = [this] { Close(), windows::Open(L"ms-settings:privacy-location"); }});
            } else if (m_seen.networks.empty()) {
                Add({.kind = kNote, .text = T(L"Szukanie sieci...")});
            }
            int known = 0, others = 0;
            for (const sys::Network& n : m_seen.networks) {
                (n.known || n.connected ? known : others)++;
            }
            for (int part = 0; part < 2; part++) {
                if (!(part ? others : known)) {
                    continue;
                }
                const bool open = !part || !known || m_all;
                Add({.kind = kLabel, .text = part ? T(L"Inne sieci") : T(L"Znane sieci"), .folded = !open, .folds = part && known});
                if (part && known) {
                    m_rows.back().click = [this] { m_all = !m_all, Rebuild(); };
                }
                for (const sys::Network& n : m_seen.networks) {
                    if ((n.known || n.connected) == !part && open) {
                        AddNetwork(n);
                    }
                }
            }
        }
        Link(wifi ? T(L"Ustawienia Wi-Fi...") : T(L"Ustawienia sieci..."), wifi ? L"ms-settings:network-wifi" : L"ms-settings:network");
    }
    void AddNetwork(const sys::Network& n) {
        const bool coming = !n.connected && n.name == m_wanted;
        Add({.text = n.name, .more = coming ? T(L"Łączenie...") : L"", .icon = kIconWifi, .on = n.connected, .signal = n.signal, .lock = n.secure, .click = [this, n] { Join(n); }});
        if (m_joining.name == n.name && !n.name.empty()) {
            Add({.kind = kPasswordRow, .text = n.name});
        }
        if (m_problemAt == n.name && !m_problem.empty()) {
            Add({.kind = kNote, .text = m_problem});
        }
    }
    void Join(const sys::Network& n) {
        m_problem.clear();
        if (n.connected) {
            Close();
            windows::Open(L"ms-settings:network-wifi");
            return;
        }
        if (m_joining.name == n.name) {
            m_joining = {};
        } else if (n.known || !n.secure) {
            m_joining = {};
            Connect(n, L"");
        } else if (!n.phrase) {
            m_problemAt = n.name;
            m_problem = T(L"Ta sieć wymaga konta, na przykład firmowego. Połącz się z nią w ustawieniach Windows.");
        } else {
            AskFor(n);
        }
        Rebuild();
    }
    void AskFor(const sys::Network& n) {
        m_joining = n;
        m_joining.known = false;  // A new password takes the place of the one that's kept.
        m_password.Set(L"");
        m_password.placeholder = T(L"Hasło");
        m_showPassword = false;
    }
    void Connect(const sys::Network& n, const std::wstring& password) {
        m_wanted = n.name, m_wantedNetwork = n;
        m_wantedUntil = Seconds() + 15;
        m_failed = std::make_shared<std::atomic<bool>>(false);
        m_watcher.Do([n, password, failed = m_failed] {
            sys::Wlan wlan;
            if (!wlan.Connect(n, password)) {
                *failed = true;
            }
        });
    }
    void SendPassword() {
        if (m_password.text.size() < 8) {
            m_problemAt = m_joining.name;
            m_problem = T(L"Hasło ma co najmniej 8 znaków.");
        } else {
            m_problem.clear();
            const sys::Network n = std::exchange(m_joining, {});
            Connect(n, m_password.text);
            m_password.Set(L"");
        }
        Rebuild();
    }

    void BuildScreens() {
        Add({.kind = kTitle, .text = T(L"Klonowanie ekranu")});
        const displays::State& s = m_seen.screens;
        const bool more = s.count > 1;
        const displays::Mode now = m_screenMode != displays::kUnknown ? m_screenMode : more ? s.mode : displays::kOnly;
        const std::tuple<displays::Mode, PCWSTR, Icon> all[] = {{displays::kOnly, T(L"Tylko ten ekran"), kIconOnly}, {displays::kDuplicate, T(L"Powiel ekran"), kIconDuplicate},
                                                                {displays::kExtend, T(L"Rozszerz ekran"), kIconExtend}, {displays::kSecond, T(L"Tylko drugi ekran"), kIconSecond}};
        for (const auto& [mode, name, icon] : all) {
            Add({.text = name, .icon = icon, .on = mode == now, .off = !more && mode != displays::kOnly, .click = [this, mode, now] {
                     if (mode != now) {
                         m_screenMode = mode, m_screenUntil = Seconds() + 4;
                         m_watcher.Do([mode] { displays::Set(mode); });
                         Rebuild();
                     }
                 }});
        }
        if (m_seen.ready && !more) {
            Add({.kind = kNote, .text = T(L"Nie widać drugiego ekranu. Podłącz monitor lub telewizor, a pojawi się tutaj.")});
        } else if (more) {
            std::wstring names;
            for (const std::wstring& name : s.names) {
                names += name.empty() ? L"" : (names.empty() ? L"" : L", ") + name;
            }
            if (!names.empty()) {
                Add({.kind = kNote, .text = names});
            }
        }
        Link(T(L"Ustawienia ekranów..."), L"ms-settings:display");
    }

    void BuildFocus() {
        const bool on = (g_testDraw ? m_pretendFocus : focus::Now()) == 1;
        const time_t now = time(nullptr), until = on && !g_testDraw ? focus::Until() : 0;
        m_wasFocus = on, m_wasUntil = until;
        bool evening = false;
        const time_t later = focus::Later(now, evening);
        Add({.kind = kTitle, .text = T(L"Skupienie")});
        auto set = [this](bool to, time_t end) {
            m_pretendFocus = to;
            if (!g_testDraw && !g_film) {
                focus::Set(to, end);
            }
            Rebuild();
        };
        Add({.text = T(L"Nie przeszkadzać"), .more = !on ? T(L"Wyłączone") : until ? Format(T(L"Do %s"), quick::ClockText(until).c_str()) : T(L"Włączone"), .icon = kIconMoon, .on = on, .click = [set, on] { set(!on, 0); }});
        // Which one was chosen: by the time that's kept.
        const bool isLater = until && std::llabs((long long)(until - later)) < 60;
        Add({.text = T(L"Przez godzinę"), .on = on && until && !isLater, .click = [set] { set(true, focus::InAnHour(time(nullptr))); }});
        Add({.text = evening ? T(L"Do wieczora") : T(L"Do rana"), .on = isLater, .click = [set] {
                 bool ignored;
                 set(true, focus::Later(time(nullptr), ignored));
             }});
        Add({.text = T(L"Do wyłączenia"), .on = on && !until, .click = [set] { set(true, 0); }});
        Link(T(L"Ustawienia skupienia..."), L"ms-settings:focus");
    }

    void LookAtNight() {
        if (m_page == quick::kNight && !g_testDraw && !g_film) {
            m_nightThere = night_light::IsThere();
            m_night = night_light::Get();
        }
    }
    void BuildNight() {
        if (!m_nightThere) {
            Add({.kind = kTitle, .text = L"Night Shift"});
            Add({.kind = kNote, .text = T(L"Ta wersja Windows zapisuje światło nocne inaczej, więc można je zmienić tylko w jej ustawieniach.")});
            Link(T(L"Ustawienia ekranów..."), L"ms-settings:nightlight");
            return;
        }
        using namespace night_light;
        const bool real = !g_testDraw && !g_film;
        Add({.kind = kTitle, .text = L"Night Shift", .on = m_night.on, .click = [this, real] {
                 m_night.on = !m_night.on;
                 m_nightAt = Seconds() + 1.5;
                 if (real) {
                     night_light::Set(m_night.on);
                 }
                 Rebuild();
             }});
        Add({.kind = kSlider, .text = T(L"Temperatura barwowa")});
        Add({.kind = kLabel, .text = T(L"Harmonogram")});
        auto plan = [this, real](Plan to) {
            m_night.plan = to;
            m_nightAt = Seconds() + 1.5;
            if (real) {
                SetPlan(to, m_night.from, m_night.to);
            }
            Rebuild();
        };
        const bool sun = !real || KnowsSun();
        Add({.text = T(L"Wyłączony"), .on = m_night.plan == kNever, .click = [plan] { plan(kNever); }});
        Add({.text = T(L"Od zachodu do wschodu słońca"), .more = sun ? L"" : T(L"Potrzebuje włączonej lokalizacji"), .on = m_night.plan == kSun, .off = !sun, .click = [plan] { plan(kSun); }});
        Add({.text = T(L"Własny"), .on = m_night.plan == night_light::kTimes, .click = [plan] { plan(night_light::kTimes); }});
        if (m_night.plan == night_light::kTimes) {
            Add({.kind = Kind::kTimes});
        }
        Link(T(L"Ustawienia ekranów..."), L"ms-settings:display");
    }
    void ChangeTime(int which, int by) {
        int& time = which ? m_night.to : m_night.from;
        const int other = which ? m_night.from : m_night.to;
        time = ((time + by) / 15 * 15 + 24 * 60) % (24 * 60);
        if (time == other) {
            time = (time + by + 24 * 60) % (24 * 60);  // The same twice would be no night at all.
        }
        m_nightAt = Seconds() + 1.5;
        m_timesAt = Seconds() + 0.6;  // Not every step on the way.
        Repaint();
    }
    void KeepTimes() {
        if (m_timesAt) {
            m_timesAt = 0;
            if (!g_testDraw && !g_film) {
                night_light::SetPlan(m_night.plan, m_night.from, m_night.to);
            }
        }
    }

    // Something to look at where there's none of it.
    void Pretend() {
        m_controls.Pretend();
        m_seen.ready = m_seen.hasWifi = true;
        m_seen.screens = {2, displays::kExtend, {L"Studio Display", L"LG TV"}};
        auto add = [&](PCWSTR name, int signal, bool secure, bool known, bool connected) {
            sys::Network n;
            n.name = name, n.signal = signal, n.secure = n.phrase = secure, n.known = known, n.connected = connected;
            m_seen.networks.push_back(n);
        };
        add(L"Studio", 92, true, true, true);
        add(L"Studio 5G", 70, true, true, false);
        add(L"Coffee House", 55, false, false, false);
        add(L"Neighbours", 30, true, false, false);
        m_night.on = true, m_nightThere = true;
    }

    // ---- What goes on ----

    void Tick() override {
        if (!IsOpen()) {
            return;
        }
        const double now = Seconds();
        if (m_timesAt && now >= m_timesAt) {
            KeepTimes();
        }
        bool again = false;
        quick::Seen seen;
        if (m_watcher.Take(seen)) {
            const bool same = seen.ready == m_seen.ready && seen.hasWifi == m_seen.hasWifi && seen.denied == m_seen.denied && seen.wired == m_seen.wired && seen.screens == m_seen.screens && Same(seen.networks, m_seen.networks);
            m_seen = std::move(seen);
            again = !same;
        }
        if (m_page == quick::kWifi) {
            if (const int radio = m_controls.Get().wifi; radio != m_wasRadio) {
                m_wasRadio = radio;
                again = true;
            }
            if (!m_wanted.empty()) {
                const auto at = std::find_if(m_seen.networks.begin(), m_seen.networks.end(), [&](const sys::Network& n) { return n.name == m_wanted; });
                if (at != m_seen.networks.end() && at->connected) {
                    m_wanted.clear();
                    again = true;
                } else if (now > m_wantedUntil || (m_failed && *m_failed)) {
                    m_problemAt = std::exchange(m_wanted, L"");
                    m_problem = m_wantedNetwork.secure ? T(L"Nie udało się połączyć. Sprawdź hasło.") : T(L"Nie udało się połączyć.");
                    if (m_wantedNetwork.phrase) {
                        AskFor(m_wantedNetwork);
                    }
                    again = true;
                }
            }
        } else if (m_page == quick::kScreens && m_screenMode != displays::kUnknown && now > m_screenUntil) {
            m_screenMode = displays::kUnknown;
            again = true;
        } else if (m_page == quick::kFocus && now >= m_lookAt && !g_testDraw) {
            m_lookAt = now + 0.4;
            const bool on = focus::Now() == 1;
            again |= on != m_wasFocus || (on ? focus::Until() : 0) != m_wasUntil;
        } else if (m_page == quick::kNight && now >= m_lookAt && now > m_nightAt && !m_pulling && !g_testDraw) {
            m_lookAt = now + 0.5;
            const night_light::State was = m_night;
            LookAtNight();
            again |= m_night != was;
        }
        if (again) {
            Rebuild();
        }
        if (const bool blink = std::fmod(now - m_openedAt, 1.06) < 0.56; blink != m_blink) {
            m_blink = blink;
            if (!m_joining.name.empty()) {
                Repaint();
            }
        }
    }
    // The strength goes up and down all the time, but only its bars are shown.
    static int Bars(int signal) { return signal > 66 ? 3 : signal > 33 ? 2 : 1; }
    static bool Same(const std::vector<sys::Network>& a, const std::vector<sys::Network>& b) {
        return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const sys::Network& x, const sys::Network& y) {
            return x.name == y.name && x.connected == y.connected && x.known == y.known && x.secure == y.secure && Bars(x.signal) == Bars(y.signal);
        });
    }
    void Closed() override {
        KeepTimes();
        EndPull();
        m_controls.Stop();
        m_watcher.Stop();
        m_password.Set(L"");
    }
    void Hidden() override { m_seen = {}; }
    bool Escape() override {
        if (m_joining.name.empty()) {
            return false;
        }
        m_joining = {};
        m_password.Set(L"");
        Rebuild();
        return true;
    }

    // ---- How it looks ----

    float Radius() const override { return 22; }
    D2D_RECT_F At(const Row& row) const {
        const D2D_RECT_F in = Inside();
        return {in.left, in.top + row.top - m_scroll, in.right, in.top + row.top + row.high - m_scroll};
    }
    D2D_RECT_F SliderAt(const D2D_RECT_F& r) const { return {r.left + 18 * m_scale, r.top + 24 * m_scale, r.right - 18 * m_scale, r.top + 38 * m_scale}; }
    // The two times, and the arrows of each.
    D2D_RECT_F TimeAt(const D2D_RECT_F& r, int i) const {
        const float s = m_scale, half = (r.right - r.left - 32 * s) / 2, x = r.left + 16 * s + i * half;
        return {x + (i ? 4 : 0) * s, r.top + 5 * s, x + half - (i ? 0 : 4) * s, r.bottom - 5 * s};
    }
    D2D_RECT_F FieldAt(const D2D_RECT_F& r) const { return {r.left + 16 * m_scale, r.top + 4 * m_scale, r.right - 16 * m_scale, r.top + 36 * m_scale}; }
    D2D_RECT_F ButtonAt(const D2D_RECT_F& r, int i) const {
        const float s = m_scale, half = (r.right - r.left - 40 * s) / 2, x = r.left + 16 * s + i * (half + 8 * s);
        return {x, r.top + 44 * s, x + half, r.top + 74 * s};
    }
    D2D_RECT_F EyeAt(const D2D_RECT_F& r) const {
        const D2D_RECT_F f = FieldAt(r);
        return {f.right - 32 * m_scale, f.top, f.right, f.bottom};
    }

    void PaintIcon(Pen& pen, const Row& row, float x, float y, Color c) const {
        const float s = m_scale;
        // A screen, filled if it's the one that has the picture.
        auto screen = [&](float cx, float cy, float w, bool full) {
            const float h = w * 0.66f;
            const D2D_RECT_F r{cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2};
            full ? pen.Fill(r, 1.8f * s, c) : pen.Stroke(r, 1.8f * s, {c.r, c.g, c.b, c.a * 0.75f}, 1.2f * s);
        };
        switch (row.icon) {
            case kIconWifi: {
                const float u = 15 * s / 16, base = y + 5 * u;
                pen.Dot(x, base, 1.5f * u, c);
                const float from = -glyphs::kPi * 0.75f, to = -glyphs::kPi * 0.25f;
                for (int i = 0; i < 3; i++) {
                    pen.Arc(x, base, (4.2f + 3.2f * i) * u, from, to, {c.r, c.g, c.b, c.a * (i < Bars(row.signal) ? 1 : 0.35f)}, 1.7f * u);
                }
                break;
            }
            case kIconWired: glyphs::Ethernet(pen, x, y, 15 * s, c); break;
            case kIconMoon: glyphs::Moon(pen, x, y, 14 * s, c); break;
            case kIconOnly: screen(x, y, 15 * s, true); break;
            case kIconDuplicate: screen(x - 2.2f * s, y - 2.2f * s, 12.5f * s, false), screen(x + 2.2f * s, y + 2.2f * s, 12.5f * s, true); break;
            case kIconExtend: screen(x - 4.6f * s, y, 8.4f * s, true), screen(x + 4.6f * s, y, 8.4f * s, true); break;
            case kIconSecond: screen(x - 4.6f * s, y, 8.4f * s, false), screen(x + 4.6f * s, y, 8.4f * s, true); break;
            default: break;
        }
    }
    void Paint(Pen& pen, Color ink, bool dark) override {
        const float s = m_scale;
        auto faint = [&](float a) { return Color{ink.r, ink.g, ink.b, ink.a * a}; };
        const Color lit = m_page == quick::kFocus ? Color{0.37f, 0.36f, 0.90f} : theme::OnWhite();
        for (int i = 0; i < (int)m_rows.size(); i++) {
            const Row& row = m_rows[i];
            const D2D_RECT_F r = At(row);
            const float y = (r.top + r.bottom) / 2, left = r.left + 16 * s, right = r.right - 16 * s;
            if (i == m_hot && !row.off && row.click && (row.kind == kItem || row.kind == kLink)) {
                pen.Fill({r.left + 6 * s, r.top + 1 * s, r.right - 6 * s, r.bottom - 1 * s}, 10 * s, faint(m_down == i ? 0.17f : 0.10f));
            }
            switch (row.kind) {
                case kTitle:
                    pen.Text(row.text, {left, r.top, right - 48 * s, r.bottom}, 14.5f * s, ink, true);
                    if (row.on >= 0) {
                        glyphs::Switch(pen, right, y, (float)row.on, s, faint(0.26f), theme::Accent(), dark);
                    }
                    break;
                case kLabel:
                    pen.Text(row.text, {left, r.top + 3 * s, right, r.bottom}, 12 * s, faint(0.62f), true);
                    if (row.folds) {
                        const float x = right - 6 * s, d = 3.2f * s, cy = y + 2 * s;
                        row.folded ? pen.Path({{x - d / 2, cy - d}, {x + d / 2, cy}, {x - d / 2, cy + d}}, false, faint(0.62f), 1.5f * s) : pen.Path({{x - d, cy - d / 2}, {x, cy + d / 2}, {x + d, cy - d / 2}}, false, faint(0.62f), 1.5f * s);
                    }
                    break;
                case kItem: {
                    const Color c = faint(row.off ? 0.38f : 1);
                    float x = left;
                    if (row.icon) {
                        pen.Dot(x + 13 * s, y, 13 * s, row.on == 1 ? lit : faint(row.off ? 0.08f : 0.15f));
                        PaintIcon(pen, row, x + 13 * s, y, row.on == 1 ? Color{1, 1, 1} : c);
                    } else if (row.on == 1) {
                        glyphs::Check(pen, x + 13 * s, y, 13 * s, ink);
                    }
                    x += 36 * s;
                    const float end = right - (row.lock ? 20 : 0) * s;
                    if (row.more.empty()) {
                        pen.Text(row.text, {x, r.top, end, r.bottom - 1 * s}, 13.5f * s, c);
                    } else {
                        pen.Text(row.text, {x, y - 18 * s, end, y + 2 * s}, 13.5f * s, c);
                        pen.Text(row.more, {x, y + 1 * s, end, y + 17 * s}, 11.5f * s, faint(row.off ? 0.38f : 0.65f));
                    }
                    if (row.lock) {
                        glyphs::Lock(pen, right - 6 * s, y - 0.5f * s, 11 * s, faint(0.62f));
                    }
                    break;
                }
                case kSlider: {
                    pen.Text(row.text, {left, r.top + 2 * s, right, r.top + 20 * s}, 12 * s, faint(0.62f), true);
                    const D2D_RECT_F t = SliderAt(r);
                    const float cy = (t.top + t.bottom) / 2, x = t.left + (t.right - t.left) * m_night.warmth;
                    // From the color of the day to the warmest one.
                    constexpr int kSteps = 40;
                    auto warm = [](float f) { return Color{1.0f, 0.93f - 0.38f * f, 0.86f - 0.72f * f}; };
                    pen.Dot(t.left, cy, 2.5f * s, warm(0));
                    pen.Dot(t.right, cy, 2.5f * s, warm(1));
                    for (int k = 0; k < kSteps; k++) {
                        const float w = (t.right - t.left) / kSteps;
                        pen.Fill({t.left + k * w, cy - 2.5f * s, std::min(t.left + (k + 1) * w + 1, t.right), cy + 2.5f * s}, 0, warm((k + 0.5f) / kSteps));
                    }
                    pen.Dot(x, cy + 0.6f * s, 9 * s, {0, 0, 0, 0.18f});
                    pen.Dot(x, cy, 8 * s, {1, 1, 1});
                    pen.Text(T(L"Mniej ciepłe"), {left, t.bottom, right, t.bottom + 15 * s}, 10.5f * s, faint(0.62f));
                    pen.Text(T(L"Cieplejsze"), {left, t.bottom, right, t.bottom + 15 * s}, 10.5f * s, faint(0.62f), false, Ui::Right);
                    break;
                }
                case kTimes:
                    for (int k = 0; k < 2; k++) {
                        const D2D_RECT_F t = TimeAt(r, k);
                        pen.Fill(t, 9 * s, faint(0.11f));
                        pen.Text(k ? T(L"Do") : T(L"Od"), {t.left + 10 * s, t.top, t.right, t.bottom}, 12 * s, faint(0.62f));
                        pen.Text(quick::ClockText(k ? m_night.to : m_night.from), {t.left + 30 * s, t.top, t.right - 24 * s, t.bottom}, 13.5f * s, ink, false, Ui::Right);
                        const float x = t.right - 12 * s, d = 3.2f * s, cy = (t.top + t.bottom) / 2;
                        pen.Path({{x - d, cy - 3 * s}, {x, cy - 3 * s - d}, {x + d, cy - 3 * s}}, false, faint(0.8f), 1.5f * s);
                        pen.Path({{x - d, cy + 3 * s}, {x, cy + 3 * s + d}, {x + d, cy + 3 * s}}, false, faint(0.8f), 1.5f * s);
                    }
                    break;
                case kPasswordRow: {
                    const D2D_RECT_F f = FieldAt(r), e = EyeAt(r);
                    pen.Fill(f, 9 * s, dark ? Color{0, 0, 0, 0.26f} : Color{1, 1, 1, 0.62f});
                    pen.Stroke(f, 9 * s, theme::With(theme::Ring(), 0.85f), 1.6f * s);
                    Palette c = Palette::Now();
                    c.ink = ink;
                    TextField shown = m_password;
                    if (!m_showPassword) {
                        std::fill(shown.text.begin(), shown.text.end(), L'•');
                    }
                    shown.Paint(pen, {f.left + 10 * s, f.top, e.left, f.bottom}, 13.5f * s, c, true, m_blink);
                    const float x = (e.left + e.right) / 2, cy = (e.top + e.bottom) / 2;
                    D2D1_ELLIPSE eye{{x, cy}, 7 * s, 4.4f * s};
                    pen.t->DrawEllipse(&eye, pen.Ink(faint(0.7f)), 1.3f * s);
                    pen.Dot(x, cy, 2.2f * s, faint(0.7f));
                    if (!m_showPassword) {
                        pen.Line(x - 6 * s, cy + 5 * s, x + 6 * s, cy - 5 * s, faint(0.7f), 1.3f * s);
                    }
                    for (int k = 0; k < 2; k++) {
                        const D2D_RECT_F b = ButtonAt(r, k);
                        pen.Fill(b, 15 * s, k ? theme::OnWhite() : faint(0.15f));
                        pen.Text(k ? T(L"Połącz") : T(L"Anuluj"), {b.left, b.top, b.right, b.bottom - s}, 13 * s, k ? Color{1, 1, 1} : ink, true, Ui::Center);
                    }
                    break;
                }
                case kNote: {
                    ComPtr<IDWriteTextLayout> layout;
                    IDWriteTextFormat* font = Ui::Font(12 * s, false, Ui::Left, true);
                    if (font && SUCCEEDED(Ui::DWrite()->CreateTextLayout(row.text.c_str(), (UINT32)row.text.size(), font, right - left, row.high, &layout))) {
                        layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
                        pen.t->DrawTextLayout({left, r.top + 4 * s}, layout.Get(), pen.Ink(faint(0.66f)), D2D1_DRAW_TEXT_OPTIONS_NONE);
                    }
                    break;
                }
                case kLink:
                    pen.Text(row.text, {left, r.top, right, r.bottom - 1 * s}, 13.5f * s, ink);
                    break;
                case kLine:
                    pen.Fill({left, y - 0.5f * s, right, y + 0.5f * s}, 0, faint(0.16f));
                    break;
            }
        }
    }

    // ---- The mouse and the keyboard ----

    int RowAt(float x, float y) const {
        for (int i = 0; i < (int)m_rows.size(); i++) {
            if (In(At(m_rows[i]), x, y)) {
                return i;
            }
        }
        return -1;
    }
    void Pull(float x, const D2D_RECT_F& r) {
        const D2D_RECT_F t = SliderAt(r);
        m_night.warmth = std::clamp((x - t.left) / (t.right - t.left), 0.0f, 1.0f);
        if (!g_testDraw && !g_film && Seconds() >= m_pullAt) {
            m_pullAt = Seconds() + 0.05;
            night_light::SetWarmth(m_night.warmth, true);
        }
        Repaint();
    }
    void EndPull() {
        if (std::exchange(m_pulling, false) && !g_testDraw && !g_film) {
            night_light::SetWarmth(m_night.warmth);
            m_nightAt = Seconds() + 1.5;
        }
    }
    void Down(float x, float y) override {
        EndPull();  // Without a proper end, when something else took the mouse.
        m_down = RowAt(x, y);
        if (m_down >= 0 && m_rows[m_down].kind == kSlider) {
            m_pulling = true;
            m_pullAt = 0;
            Pull(x, At(m_rows[m_down]));
        }
        Repaint();
    }
    void Move(float x, float y, bool pressed) override {
        if (m_pulling && pressed && m_down >= 0 && m_down < (int)m_rows.size()) {
            Pull(x, At(m_rows[m_down]));
            return;
        }
        if (const int hot = RowAt(x, y); hot != m_hot) {
            m_hot = hot;
            Repaint();
        }
    }
    void Up(float x, float y) override {
        const int down = std::exchange(m_down, -1), at = RowAt(x, y);
        Repaint();
        if (m_pulling) {
            EndPull();
            return;
        }
        if (at < 0 || at != down) {
            return;
        }
        const Row row = m_rows[at];  // What it does can make them anew.
        const D2D_RECT_F r = At(row);
        if (row.kind == kTimes) {
            for (int k = 0; k < 2; k++) {
                if (const D2D_RECT_F t = TimeAt(r, k); In(t, x, y)) {
                    ChangeTime(k, y < (t.top + t.bottom) / 2 ? 15 : -15);
                }
            }
        } else if (row.kind == kPasswordRow) {
            if (In(EyeAt(r), x, y)) {
                m_showPassword = !m_showPassword;
            } else if (In(ButtonAt(r, 1), x, y)) {
                SendPassword();
            } else if (In(ButtonAt(r, 0), x, y)) {
                Escape();
            }
        } else if (row.kind == kTitle ? row.on >= 0 && x > r.right - 64 * m_scale : !row.off) {
            if (row.click) {
                row.click();
            }
        }
    }
    void Wheel(float x, float y, float steps) override {
        const int at = RowAt(x, y);
        if (at >= 0 && m_rows[at].kind == kTimes) {
            ChangeTime(In(TimeAt(At(m_rows[at]), 1), x, y), steps > 0 ? 15 : -15);
            return;
        }
        if (at >= 0 && m_rows[at].kind == kSlider) {
            m_night.warmth = std::clamp(m_night.warmth + steps * 0.04f, 0.0f, 1.0f);
            m_nightAt = Seconds() + 1.5;
            if (!g_testDraw && !g_film) {
                night_light::SetWarmth(m_night.warmth);
            }
            Repaint();
            return;
        }
        m_scroll = std::clamp(m_scroll - steps * 48 * m_scale, 0.0f, std::max(0.0f, Full() - m_most));
        Repaint();
    }
    void Key(WPARAM key) override {
        if (!m_joining.name.empty()) {
            if (key == VK_RETURN) {
                SendPassword();
            } else if (m_password.Key(m_window, key)) {
                Repaint();
            }
            return;
        }
        if (key == VK_DOWN || key == VK_UP || key == VK_TAB) {
            const int n = (int)m_rows.size(), step = key == VK_UP || (key == VK_TAB && KeyDown(VK_SHIFT)) ? n - 1 : 1;
            for (int i = 0, at = m_hot < 0 ? (step == 1 ? n - 1 : 0) : m_hot; i < n; i++) {
                at = (at + step) % n;
                if (m_rows[at].click && !m_rows[at].off) {
                    m_hot = at;
                    const D2D_RECT_F r = At(m_rows[at]), in = Inside();
                    m_scroll += std::min(0.0f, r.top - in.top - 6 * m_scale) + std::max(0.0f, r.bottom - in.top - m_most + 6 * m_scale);
                    m_scroll = std::clamp(m_scroll, 0.0f, std::max(0.0f, Full() - m_most));
                    break;
                }
            }
            Repaint();
        } else if ((key == VK_RETURN || key == VK_SPACE) && m_hot >= 0 && m_hot < (int)m_rows.size() && m_rows[m_hot].click && !m_rows[m_hot].off) {
            const auto click = m_rows[m_hot].click;
            click();
        }
    }
    void Char(wchar_t c) override {
        if (!m_joining.name.empty() && m_password.Char(c)) {
            Repaint();
        }
    }

    quick::Page m_page = quick::kWifi;
    quick::Watcher m_watcher;
    quick::Seen m_seen;
    Controls m_controls;
    std::vector<Row> m_rows;
    float m_scroll = 0, m_most = 1;
    int m_hot = -1, m_down = -1;
    bool m_blink = true;
    double m_lookAt = 0;

    sys::Network m_joining, m_wantedNetwork;  // The one whose password is asked for, and the one on its way.
    std::wstring m_wanted, m_problem, m_problemAt;
    std::shared_ptr<std::atomic<bool>> m_failed;
    double m_wantedUntil = 0;
    TextField m_password;
    int m_wasRadio = -2;
    bool m_all = false, m_showPassword = false;

    displays::Mode m_screenMode = displays::kUnknown;  // Asked for, until Windows has done it.
    double m_screenUntil = 0;

    int m_pretendFocus = 0;
    bool m_wasFocus = false;
    time_t m_wasUntil = 0;

    night_light::State m_night;
    bool m_nightThere = true, m_pulling = false;
    double m_nightAt = 0, m_pullAt = 0, m_timesAt = 0;
};
