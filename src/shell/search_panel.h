// The search in the middle of the screen: apps, files, settings, what was
// copied, sums and measures.
#pragma once
#include "../apps/files.h"
#include "../apps/notes.h"
#include "app_list.h"
#include "clips.h"
#include "glass_icons.h"
#include "panel.h"
#include "search_model.h"
#include "units.h"

class SearchPanel : public Panel {
   public:
    enum Filter { kAll, kApps, kFiles, kSettings, kClips, kFilters };

    std::function<void()> openSettings, paste;
    const Clips* clips = nullptr;
    std::function<std::shared_ptr<IconImage>(const std::wstring&)> iconOf;  // Of an app, if it's there already.

    ~SearchPanel() override { StopFiles(); }

    void Open(const RECT& screen, float scale, HWND back, Filter filter = kAll) {
        if (IsOpen()) {
            if (filter != kAll && m_filter != filter) {
                Choose(filter);
            } else {
                Close();
            }
            return;
        }
        m_filter = filter;
        if (!m_started) {
            m_started = true;
            m_thumbs.Start(m_window, kPictures);
            LoadUsed();
        }
        if (!m_apps || GetTickCount64() - m_appsAt > 5 * 60 * 1000) {
            LoadApps();
        }
        m_field.Set(L"");
        m_field.placeholder = Placeholder();
        m_found.clear();
        m_first = m_hot = 0;
        m_blinkAt = Seconds();
        const float high = (float)(screen.bottom - screen.top), s = scale * Fitting((kTop + kRows * kRow + 14) * scale, high * 0.82f - 8 * scale), width = std::min(640 * s, screen.right - screen.left - 40 * s);
        m_hovered = -1;
        Show((screen.left + screen.right - width) / 2, screen.top + high * 0.18f, width, kTop * s, (kTop + kRows * kRow + 14) * s, s, back);
        if (m_filter != kAll) {
            Search();
        }
    }
    void ClipsChanged() {
        if (IsOpen() && m_filter == kClips) {
            Collect();
        }
    }

   private:
    static constexpr UINT kPictures = WM_APP + 1, kAppsCame = WM_APP + 2, kFilesCame = WM_APP + 3;
    static constexpr float kField = 58, kChips = 42, kTop = kField + kChips, kRow = 48;
    static constexpr int kRows = 8;

    struct Found {
        enum Kind { App, File, Folder, Setting, Sum, Clip, Web, Action } kind;
        std::wstring title, detail, target;
        int score = 0;
    };
    struct App {
        std::wstring name, plain, id;
        bool settings = false, replaced = false, extra = false;

        // Asked once for each app, as comparing all these names takes long.
        void Know() {
            settings = settings_links::PageOf(id) == settings_links::kAny;
            replaced = own::InsteadOf(id) != nullptr;
            extra = app_list::IsExtra(plain, id) || app_list::IsTool(id);
        }
    };
    struct Files {
        std::mutex mutex;
        std::vector<Found> found;
        std::atomic<bool> stop = false, fresh = false;  // `fresh` if some aren't in the list yet.
    };

    // ---- Where it looks ----

    void LoadApps() {
        m_appsAt = GetTickCount64();
        std::thread([window = m_window] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            auto list = std::make_unique<std::vector<App>>();
            {
                ComPtr<IShellItem> folder;
                ComPtr<IEnumShellItems> all;
                if (SUCCEEDED(SHCreateItemFromParsingName(L"shell:AppsFolder", nullptr, IID_PPV_ARGS(&folder))) &&
                    SUCCEEDED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&all)))) {
                    ComPtr<IShellItem> item;
                    while (!g_film && list->size() < 3000 && all->Next(1, item.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
                        PWSTR id = nullptr;
                        if (SUCCEEDED(item->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &id)) && id) {
                            App app{NameOf(item.Get()), L"", id};
                            app.plain = search::Plain(app.name);
                            if (!app.name.empty()) {
                                app.Know();
                                list->push_back(std::move(app));
                            }
                            CoTaskMemFree(id);
                        }
                    }
                }
            }
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
            if (PostMessageW(window, kAppsCame, 0, (LPARAM)list.get())) {
                list.release();
            }
        }).detach();
    }

    struct Setting {
        PCWSTR name, more, target;
    };
    static const std::vector<Setting>& Settings() {
        static const std::vector<Setting> all{
            {L"Ekran", L"monitor rozdzielczosc jasnosc skalowanie display resolution brightness", L"ms-settings:display"},
            {L"Dźwięk", L"glosnosc glosniki mikrofon sound volume speakers", L"ms-settings:sound"},
            {L"Powiadomienia", L"notifications", L"ms-settings:notifications"},
            {L"Skupienie", L"nie przeszkadzac focus do not disturb", L"ms-settings:focus"},
            {L"Światło nocne", L"night light shift cieple kolory", L"ms-settings:nightlight"},
            {L"Zasilanie i bateria", L"uspienie power sleep battery", L"ms-settings:powersleep"},
            {L"Pamięć i dyski", L"miejsce storage disk space", L"ms-settings:storagesense"},
            {L"Wielozadaniowość", L"przyciaganie okien pulpity multitasking snap", L"ms-settings:multitasking"},
            {L"Schowek", L"clipboard historia", L"ms-settings:clipboard"},
            {L"Informacje o komputerze", L"wersja windows about system", L"ms-settings:about"},
            {L"Bluetooth i urządzenia", L"sluchawki myszka parowanie devices", L"ms-settings:bluetooth"},
            {L"Drukarki i skanery", L"printers scanners", L"ms-settings:printers"},
            {L"Mysz", L"kursor mouse", L"ms-settings:mousetouchpad"},
            {L"Touchpad", L"gladzik gesty", L"ms-settings:devices-touchpad"},
            {L"Pisanie na klawiaturze", L"autokorekta typing keyboard", L"ms-settings:typing"},
            {L"Wi-Fi", L"siec wifi network internet", L"ms-settings:network-wifi"},
            {L"Ethernet", L"siec kabel network", L"ms-settings:network-ethernet"},
            {L"VPN", L"siec network", L"ms-settings:network-vpn"},
            {L"Serwer proxy", L"proxy siec network", L"ms-settings:network-proxy"},
            {L"Hotspot", L"udostepnianie internetu mobile", L"ms-settings:network-mobilehotspot"},
            {L"Tło pulpitu", L"tapeta wallpaper background", L"ms-settings:personalization-background"},
            {L"Kolory systemu", L"ciemny motyw dark mode colors", L"ms-settings:personalization-colors"},
            {L"Ekran blokady", L"lock screen", L"ms-settings:lockscreen"},
            {L"Czcionki", L"fonts", L"ms-settings:fonts"},
            {L"Menu Start", L"start", L"ms-settings:personalization-start"},
            {L"Zainstalowane aplikacje", L"odinstaluj programy uninstall apps", L"ms-settings:appsfeatures"},
            {L"Aplikacje domyślne", L"przegladarka default apps", L"ms-settings:defaultapps"},
            {L"Aplikacje przy starcie", L"autostart startup", L"ms-settings:startupapps"},
            {L"Konto i logowanie", L"haslo pin odcisk account sign in", L"ms-settings:signinoptions"},
            {L"Data i godzina", L"strefa czasowa zegar date time", L"ms-settings:dateandtime"},
            {L"Język i region", L"klawiatura language", L"ms-settings:regionlanguage"},
            {L"Tryb gry", L"game mode", L"ms-settings:gaming-gamemode"},
            {L"Ułatwienia dostępu", L"lupa narrator accessibility", L"ms-settings:easeofaccess"},
            {L"Prywatność", L"zabezpieczenia uprawnienia privacy", L"ms-settings:privacy"},
            {L"Mikrofon: dostęp aplikacji", L"microphone privacy", L"ms-settings:privacy-microphone"},
            {L"Kamera: dostęp aplikacji", L"camera privacy", L"ms-settings:privacy-webcam"},
            {L"Windows Update", L"aktualizacje updates", L"ms-settings:windowsupdate"},
            {L"Odzyskiwanie systemu", L"reset recovery przywracanie", L"ms-settings:recovery"},
            {L"Dla deweloperów", L"developer tryb programisty", L"ms-settings:developers"},
            {L"Menedżer zadań", L"procesy task manager", L"taskmgr.exe"},
            {L"Panel sterowania", L"control panel", L"control.exe"},
            {L"Menedżer urządzeń", L"sterowniki device manager drivers", L"devmgmt.msc"},
        };
        return all;
    }

    // Files in the user's own folders, with what's closest first.
    void StopFiles() {
        if (m_files) {
            m_files->stop = true;
            m_files = nullptr;
        }
    }
    void StartFiles(const std::wstring& typed) {
        StopFiles();
        if (typed.size() < 2 || (m_filter != kAll && m_filter != kFiles)) {
            return;
        }
        m_files = std::make_shared<Files>();
        std::thread([state = m_files, typed, window = m_window] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            Sleep(120);  // Until the typing pauses.
            std::vector<std::wstring> level;
            for (auto& id : {FOLDERID_Desktop, FOLDERID_Documents, FOLDERID_Downloads, FOLDERID_Pictures, FOLDERID_Videos, FOLDERID_Music, FOLDERID_Profile}) {
                PWSTR path = nullptr;
                if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &path))) {
                    level.push_back(path);
                }
                CoTaskMemFree(path);
            }
            std::set<std::wstring> seen(level.begin(), level.end());
            const ULONGLONG until = GetTickCount64() + 4000;
            size_t count = 0;
            for (int depth = 0; depth < 9 && !level.empty() && count < 60; depth++) {
                std::vector<std::wstring> next;
                for (auto& folder : level) {
                    if (state->stop || GetTickCount64() > until) {
                        return;
                    }
                    files::Each(folder, [&](const WIN32_FIND_DATAW& data) {
                        if (data.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) {
                            return true;
                        }
                        const std::wstring plain = search::Plain(data.cFileName);
                        const bool isFolder = data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
                        const std::wstring path = files::Join(folder, data.cFileName);
                        if (const int score = search::Score(plain, typed); score > 0 && !seen.contains(path + L"*")) {
                            seen.insert(path + L"*");
                            std::lock_guard lock(state->mutex);
                            state->found.push_back({isFolder ? Found::Folder : Found::File, data.cFileName, g_studio ? L"C:\\Users\\Alex" + folder.substr(std::min(folder.rfind(L'\\'), folder.size())) : folder, path, score - 12 - 3 * depth});
                            count++;
                            if (!state->fresh.exchange(true)) {
                                PostMessageW(window, kFilesCame, 0, 0);  // Only to wake it up.
                            }
                        }
                        if (isFolder && !(data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && plain != L"node_modules" && plain[0] != L'.' &&
                            !seen.contains(path)) {
                            next.push_back(path);
                        }
                        return count < 60;
                    });
                }
                level = std::move(next);
            }
        }).detach();
    }

    void Search() {
        const std::wstring typed = search::Plain(Trimmed());
        if (typed.empty() && (m_filter == kAll || m_filter == kFiles)) {
            StopFiles();
            m_found.clear();
            m_hot = m_first = 0;
            Resize();
            return;
        }
        StartFiles(typed);
        Collect();
        m_hot = m_first = 0;
    }
    std::wstring Trimmed() const {
        const std::wstring& t = m_field.text;
        const size_t a = t.find_first_not_of(L' '), b = t.find_last_not_of(L' ');
        return a == std::wstring::npos ? L"" : t.substr(a, b - a + 1);
    }

    void Collect() {
        const double began = Seconds();
        MakeList();
        const double took = Seconds() - began;
        m_lists++, m_longest = std::max(m_longest, took);
    }
    void MakeList() {
        const std::wstring text = Trimmed(), typed = search::Plain(text);
        std::vector<Found> all;
        // With one kind chosen, all of it is there before anything's typed.
        const bool every = typed.empty() && m_filter != kAll;
        if (typed.empty() && !every) {
            return;
        }
        auto wanted = [&](Filter kind) { return m_filter == kAll || m_filter == kind; };
        auto fits = [&](const std::wstring& name, const std::wstring& words = L"", int less = 0) {
            return every ? 40 : std::max(search::Score(search::Plain(name), typed), WordScore(words, typed) - less);
        };
        if (m_filter == kAll) {
            if (auto value = search::Calculator::Solve(text)) {
                const std::wstring result = search::Calculator::Text(*value);
                all.push_back({Found::Sum, result, text, result, 1000});
            } else if (auto measure = units::Convert(text)) {
                all.push_back({Found::Sum, measure->text, measure->asked, measure->text, 1000});
            }
        }
        if (clips && (m_filter == kClips || (m_filter == kAll && typed.size() > 2))) {
            int i = 0;
            for (const Clips::Clip& clip : clips->All()) {
                const std::wstring line = Clips::Line(clip.text);
                const bool in = typed.empty() || search::Plain(clip.text.substr(0, 20000)).find(typed) != std::wstring::npos;
                if (in && (m_filter == kClips || i < 2)) {
                    all.push_back({Found::Clip, line, Format(L"%02d:%02d  ·  ", clip.when.wHour, clip.when.wMinute) + Format(T(L"%d znaków"), (int)clip.text.size()), clip.text, m_filter == kClips ? 900 - i : 30 - i});
                    i++;
                }
            }
        }
        if (m_apps && wanted(kApps)) {
            for (auto& app : *m_apps) {
                if (g_settings.system && app.settings) {
                    continue;  // Ours come instead.
                }
                if (g_settings.ownApps && app.replaced) {
                    continue;
                }
                if (every && app.extra) {
                    continue;
                }
                if (const int score = every ? 40 : search::Score(app.plain, typed)) {
                    all.push_back({Found::App, app.name, T(L"Aplikacja"), L"shell:AppsFolder\\" + app.id, score + 12 + Used(app.id)});
                }
            }
        }
        for (auto& [name, id, words] : {std::tuple{T(L"Ustawienia Furtheris"), own::kShell, L"ustawienia furtheris settings"}}) {
            const int score = wanted(kSettings) ? fits(name, words) : 0;
            if (score > 0) {
                all.push_back({Found::Action, name, L"Furtheris", id, score + 14});
            }
        }
        for (const own::App& app : own::All()) {
            const bool on = app.command[0] && (g_settings.ownApps || (app.key == own::kSystem && g_settings.system));
            const std::wstring name = own::NameOf(app.key);
            if (const int score = !on || !wanted(kApps) ? 0 : every ? 70 : search::OwnScore(search::Score(search::Plain(name), typed), WordScore(app.words, typed)); score > 0) {
                all.push_back({Found::Action, name, T(L"Aplikacja"), app.key, score});
            }
        }
        for (auto& setting : Settings()) {
            const std::wstring name = T(setting.name);
            const int score = wanted(kSettings) ? fits(name, setting.more, 8) : 0;
            if (score > 0) {
                all.push_back({Found::Setting, name, T(L"Ustawienia Windows"), setting.target, score + Used(setting.target)});
            }
        }
        if (const int score = m_filter == kAll ? fits(T(L"Zablokuj komputer"), L"zablokuj lock") : 0; score > 0) {
            all.push_back({Found::Action, T(L"Zablokuj komputer"), L"Win+L", L"lock", score - 4});
        }
        if (m_files && wanted(kFiles)) {
            m_files->fresh = false;
            std::lock_guard lock(m_files->mutex);
            for (auto& found : m_files->found) {
                all.push_back(found);
                all.back().score += Used(found.target);
            }
        }
        std::stable_sort(all.begin(), all.end(), [&](auto& a, auto& b) {
            if (a.score != b.score || !every || m_filter == kClips) {
                return a.score > b.score;
            }
            return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE, a.title.c_str(), -1, b.title.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN;
        });
        if (const size_t most = every ? 400 : 24; all.size() > most) {
            all.resize(most);
        }
        if (m_filter == kAll) {
            all.push_back({Found::Web, text, T(L"Szukaj w internecie"), text, 0});
        }
        m_found = std::move(all);
        m_hot = std::clamp(m_hot, 0, std::max(0, (int)m_found.size() - 1));
        m_first = std::clamp(m_first, 0, std::max(0, (int)m_found.size() - kRows));
        Resize();
        Repaint();
    }
    // The best of several words that name the same thing.
    static int WordScore(const std::wstring& words, const std::wstring& typed) {
        int best = 0;
        for (size_t at = 0; at < words.size();) {
            const size_t end = std::min(words.find(L' ', at), words.size());
            best = std::max(best, typed.size() > 1 ? search::Score(words.substr(at, end - at), typed) : 0);
            at = end + 1;
        }
        return best;
    }
    void Resize() {
        const int rows = std::min((int)m_found.size(), kRows);
        const bool nothing = !rows && (m_filter != kAll && (m_filter != kFiles || !Trimmed().empty()));
        Grow((kTop + (rows ? rows * kRow + 12 : nothing ? 56 : 0)) * m_scale);
        Repaint();
    }

    // What's opened often comes first.
    static std::wstring UsedFile() { return DataFolder() + L"\\search.txt"; }
    void LoadUsed() {
        const std::string text = ReadFileText(UsedFile());
        for (size_t at = 0, end; at < text.size(); at = end + 1) {
            end = std::min(text.find('\n', at), text.size());
            const std::wstring line = Wide(text.substr(at, end - at));
            if (const size_t space = line.find(L' '); space != std::wstring::npos) {
                m_used[line.substr(space + 1)] = _wtoi(line.c_str());
            }
        }
    }
    int Used(const std::wstring& target) const {
        const auto at = m_used.find(target);
        return at == m_used.end() ? 0 : std::min(18, 5 + 3 * at->second);
    }
    void Count(const std::wstring& target) {
        m_used[target] = std::min(99, m_used[target] + 1);
        std::string text;
        for (auto& [name, count] : m_used) {
            text += std::to_string(count) + " " + Utf8(name) + "\n";
        }
        away::Do([text] { WriteFileText(UsedFile(), text, false); });
    }

    void Choose(Filter filter) {
        m_filter = filter;
        m_field.placeholder = Placeholder();
        m_found.clear();
        Search();
        Changed();
    }
    PCWSTR Placeholder() const {
        const PCWSTR names[] = {T(L"Szukaj aplikacji, plików i ustawień"), T(L"Szukaj aplikacji"), T(L"Szukaj plików i folderów"), T(L"Szukaj ustawień"), T(L"Szukaj w historii schowka")};
        return names[m_filter];
    }

    void Choose(int i, bool where) {
        if (i < 0 || i >= (int)m_found.size()) {
            return;
        }
        const Found found = m_found[i];
        Close(found.kind == Found::Sum || found.kind == Found::Clip);
        switch (found.kind) {
            case Found::App:
                Count(found.target.substr(wcslen(L"shell:AppsFolder\\")));
                windows::Open(found.target.c_str());
                break;
            case Found::Setting:
                Count(found.target);
                windows::Open(found.target.c_str());
                break;
            case Found::File:
            case Found::Folder:
                Count(found.target);
                if (where) {
                    away::Open(L"explorer.exe", L"/select,\"" + found.target + L"\"");
                } else {
                    windows::Open(found.target.c_str());
                }
                break;
            case Found::Sum:
                SetClipboardText(m_window, found.target);
                break;
            case Found::Clip:
                // Goes into the window that was used before.
                if (SetClipboardText(m_window, found.target) && paste && !where) {
                    paste();
                }
                break;
            case Found::Web: {
                std::wstring url = L"https://www.google.com/search?q=";
                for (unsigned char c : Utf8(found.target)) {
                    url += (c < 128 && iswalnum(c)) ? std::wstring(1, c) : Format(L"%%%02X", c);
                }
                windows::Open(url.c_str());
                break;
            }
            case Found::Action:
                if (found.target == L"lock") {
                    LockWorkStation();
                } else if (found.target == own::kShell) {
                    openSettings();
                } else {
                    taskbar::Start(own::Command(found.target));
                }
                break;
        }
    }

    // ---- How it looks ----

    float Radius() const override { return 26; }

    D2D_RECT_F Row(int i) const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale, top = in.top + (kTop + 4) * s + (i - m_first) * kRow * s;
        return {in.left + 8 * s, top, in.right - 8 * s, top + kRow * s};
    }
    D2D_RECT_F FieldRect() const {
        const D2D_RECT_F in = Inside();
        return {in.left + 58 * m_scale, in.top, in.right - 22 * m_scale, in.top + kField * m_scale};
    }

    static PCWSTR FilterName(int i) {
        const PCWSTR names[] = {T(L"Wszystko"), T(L"Aplikacje"), T(L"Pliki"), T(L"Ustawienia"), T(L"Schowek")};
        return names[i];
    }
    D2D_RECT_F Chip(int i) const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale;
        if (m_chipScale != s || m_chipName != FilterName(0)) {
            m_chipScale = s, m_chipName = FilterName(0);
            for (int k = 0; k < kFilters; k++) {
                m_chips[k] = Ui::Width(FilterName(k), 13 * s);
            }
        }
        float x = in.left + 16 * s;
        for (int k = 0; k < i; k++) {
            x += m_chips[k] + 34 * s;
        }
        return {x, in.top + kField * s, x + m_chips[i] + 26 * s, in.top + (kField + 28) * s};
    }
    int ChipAt(float x, float y) const {
        for (int i = 0; i < kFilters; i++) {
            if (In(Chip(i), x, y)) {
                return i;
            }
        }
        return -1;
    }
    // What Enter does.
    static PCWSTR Verb(const Found& found) {
        switch (found.kind) {
            case Found::Sum: return T(L"Kopiuj");
            case Found::Clip: return T(L"Wklej");
            case Found::Web: return T(L"Szukaj");
            default: return found.target == L"lock" ? T(L"Zablokuj") : T(L"Otwórz");
        }
    }

    void Paint(Pen& pen, Color ink, bool dark) override {
        const double began = Seconds();
        PaintAll(pen, ink, dark);
        m_paints++, m_slowest = std::max(m_slowest, Seconds() - began);
    }
    void PaintAll(Pen& pen, Color ink, bool dark) {
        const float s = m_scale;
        const D2D_RECT_F in = Inside();
        auto faint = [&](float a) { return Color{ink.r, ink.g, ink.b, ink.a * a}; };
        glyphs::Loupe(pen, in.left + 32 * s, in.top + kField / 2 * s, 24 * s, faint(0.65f));
        m_field.Paint(pen, FieldRect(), 22 * s, Palette::Now(), true, m_blink);
        m_icons.clear();
        m_glassIcons.Begin(true);
        m_thumbs.Begin();
        for (int i = 0; i < kFilters; i++) {
            const D2D_RECT_F r = Chip(i);
            const bool on = i == m_filter;
            pen.Fill(r, (r.bottom - r.top) / 2, on ? theme::With(theme::Accent(), 0.96f) : faint(i == m_hovered ? 0.16f : dark ? 0.10f : 0.075f));
            pen.Text(FilterName(i), r, 13 * s, on ? Color{1, 1, 1} : faint(0.85f), false, Ui::Center);
        }
        if (m_found.empty() && m_height > (kTop + 20) * s) {
            pen.Text(m_filter == kClips && Trimmed().empty() ? T(L"Tu pojawi się to, co skopiujesz") : T(L"Nic nie znaleziono"), {in.left, in.top + kTop * s, in.right, in.top + (kTop + 44) * s}, 13.5f * s, faint(0.5f), false,
                     Ui::Center);
        }
        for (int i = m_first; i < std::min((int)m_found.size(), m_first + kRows); i++) {
            const Found& found = m_found[i];
            const D2D_RECT_F r = Row(i);
            const bool hot = i == m_hot;
            if (hot) {
                pen.Fill({r.left, r.top + 1 * s, r.right, r.bottom - 1 * s}, 13 * s, theme::With(theme::Accent(), 0.94f));
            }
            const Color text = hot ? Color{1, 1, 1} : ink;
            Color soft = text;
            soft.a *= hot ? 0.8f : 0.55f;
            const float y = (r.top + r.bottom) / 2, size = std::round(30 * s), x = std::round(r.left + 10 * s), top = std::round(y - size / 2);
            PaintIcon(pen, found, {x, top, x + size, top + size});
            const float left = r.left + 52 * s, right = r.right - 14 * s, size2 = (found.kind == Found::Sum ? 17.0f : 14.5f) * s;
            const std::wstring verb = hot ? std::wstring(L"  —  ") + Verb(found) : L"";
            const float room = verb.empty() ? 0 : Ui::Width(verb, 13 * s) + 4 * s;
            pen.Text(found.title, {left, y - 20 * s, right - room, y + 2 * s}, size2, text, found.kind == Found::Sum);
            pen.Text(found.detail, {left, y + 1 * s, right, y + 19 * s}, 11.5f * s, soft);
            if (hot) {
                const float at = std::min(left + Ui::Width(found.title, size2, found.kind == Found::Sum), right - room);
                pen.Text(verb, {at, y - 20 * s, at + room + 10 * s, y + 2 * s}, 13 * s, soft);
            }
        }
        m_thumbs.End();
    }

    void PaintIcon(Pen& pen, const Found& found, const D2D_RECT_F& r) {
        const float s = m_scale, x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
        const GlassLook look = GlassLook::Now();
        auto tile = [&](Color color) {
            glass_tile::Back(pen, r, look, &color);
            glass_tile::Shine(pen, r, look);
        };
        const Color white = look.Ink();
        switch (found.kind) {
            case Found::App:
            case Found::File: {
                FileEntry file;
                file.name = found.kind == Found::App ? L"app.exe" : found.title;
                file.path = found.target;
                if (found.kind == Found::App && iconOf && m_glassIcons.Paint(pen, iconOf(found.target.substr(std::min(found.target.size(), wcslen(L"shell:AppsFolder\\")))), r, look)) {
                    break;
                }
                const Thumbs::Picture* picture = m_device ? m_thumbs.Get(m_device, file, (int)(r.right - r.left), found.kind == Found::File) : nullptr;
                if (picture && picture->view) {
                    m_icons.push_back({::Files::Fit(r, *picture), picture->view});
                } else if (found.kind == Found::App) {
                    tile({0.5f, 0.55f, 0.65f, 0.35f});
                } else {
                    glyphs::Document(pen, r, file.Extension());
                }
                break;
            }
            case Found::Folder:
                glyphs::Folder(pen, r);
                break;
            case Found::Setting:
                if (const PCWSTR name = settings_links::IconOf(found.target); (name && m_glassIcons.Paint(pen, {name}, r, look)) || (iconOf && m_glassIcons.Paint(pen, iconOf(own::kSystem), r, look))) {
                    break;
                }
                tile({0.45f, 0.49f, 0.57f});
                glyphs::Gear(pen, x, y, 18 * s, white);
                break;
            case Found::Sum:
                tile({0.96f, 0.58f, 0.25f});
                pen.Line(x - 6 * s, y - 3 * s, x + 6 * s, y - 3 * s, white, 2.2f * s);
                pen.Line(x - 6 * s, y + 3 * s, x + 6 * s, y + 3 * s, white, 2.2f * s);
                break;
            case Found::Clip:
                tile({0.36f, 0.62f, 0.62f});
                pen.Stroke({x - 6 * s, y - 6.5f * s, x + 6 * s, y + 8 * s}, 2.4f * s, white, 1.6f * s);
                pen.Fill({x - 3 * s, y - 9 * s, x + 3 * s, y - 4.6f * s}, 1.6f * s, white);
                pen.Line(x - 3 * s, y - 0.4f * s, x + 3 * s, y - 0.4f * s, white, 1.4f * s);
                pen.Line(x - 3 * s, y + 3.4f * s, x + 1.4f * s, y + 3.4f * s, white, 1.4f * s);
                break;
            case Found::Web:
                tile(theme::Accent());
                glyphs::Globe(pen, x, y, 18 * s, white);
                break;
            case Found::Action:
                if (const own::App* app = own::Find(found.target); app && iconOf && m_glassIcons.Paint(pen, iconOf(found.target), r, look)) {
                    break;
                }
                tile({0.24f, 0.26f, 0.32f});
                found.target == L"lock" ? glyphs::Lock(pen, x, y, 17 * s, white) : glyphs::Logo(pen, x, y, 17 * s, white);
                break;
        }
    }
    void Pictures(GlassPainter& painter, float slide, float opacity) override {
        for (auto& icon : m_icons) {
            // Not below the glass, which takes a moment to get bigger.
            const float there = std::clamp((Bottom() - icon.r.top) / (icon.r.bottom - icon.r.top) - 0.6f, 0.0f, 1.0f);
            if (there > 0) {
                painter.Picture({icon.r.left, icon.r.top + slide, icon.r.right, icon.r.bottom + slide}, icon.view.Get(), opacity * there);
            }
        }
    }
    void PicturesLost() override {
        m_icons.clear();
        m_glassIcons.Lost();
        m_thumbs.Clear();
        m_device = nullptr;
    }
    void Hidden() override {
        m_glassIcons.Rest();
        m_icons.clear();
        if (m_started) {
            m_thumbs.Clear();
        }
        m_found.clear();
    }
    void Closed() override {
        StopFiles();
        if (m_lists) {
            Log(Format(L"Search: %d lists, at most %.1f ms, %d pictures, at most %.1f ms", m_lists, m_longest * 1000, m_paints, m_slowest * 1000));
        }
        m_lists = m_paints = 0, m_longest = m_slowest = 0;
    }

    void Tick() override {
        const bool blink = std::fmod(Seconds() - m_blinkAt, 1.06) < 0.53;
        if (blink != m_blink) {
            m_blink = blink;
            Repaint();
        }
        // Many files are often found at once. The list is only made again a few times per
        // second then, and not for each of them.
        if (IsOpen() && m_files && m_files->fresh && Seconds() > m_filesAt) {
            Collect();
            m_filesAt = Seconds() + 0.08;
        }
        if (m_glassIcons.Arrived()) {
            Repaint();
        }
    }

    // ---- Typing and clicking ----

    void Changed() {
        m_blinkAt = Seconds();
        Repaint();
    }
    void Key(WPARAM key) override {
        const int n = (int)m_found.size();
        if (KeyDown(VK_CONTROL) && !KeyDown(VK_MENU) && ((key >= '1' && key < '1' + kFilters) || key == VK_TAB)) {
            Choose(key == VK_TAB ? (Filter)((m_filter + (KeyDown(VK_SHIFT) ? kFilters - 1 : 1)) % kFilters) : (Filter)(key - '1'));
            return;
        }
        if (key == VK_BACK && m_field.text.empty() && m_filter != kAll) {
            Choose(kAll);
            return;
        }
        if (key == VK_DOWN || key == VK_UP || key == VK_TAB || key == VK_NEXT || key == VK_PRIOR) {
            const int step = key == VK_NEXT ? kRows : key == VK_PRIOR ? -kRows : key == VK_UP || (key == VK_TAB && KeyDown(VK_SHIFT)) ? -1 : 1;
            if (n) {
                m_hot = std::abs(step) == 1 ? (m_hot + step + n) % n : std::clamp(m_hot + step, 0, n - 1);
                m_first = std::clamp(m_first, m_hot - kRows + 1, m_hot);
                Repaint();
            }
            return;
        }
        if (key == VK_RETURN) {
            Choose(m_hot, KeyDown(VK_CONTROL));
            return;
        }
        const std::wstring before = m_field.text;
        if (m_field.Key(m_window, key)) {
            if (m_field.text != before) {
                Search();
            }
            Changed();
        }
    }
    void Char(wchar_t c) override {
        if (!(KeyDown(VK_CONTROL) && !KeyDown(VK_MENU)) && m_field.Char(c)) {
            Search();
            Changed();
        }
    }
    int At(float x, float y) const {
        for (int i = m_first; i < std::min((int)m_found.size(), m_first + kRows); i++) {
            if (In(Row(i), x, y)) {
                return i;
            }
        }
        return -1;
    }
    void Down(float x, float y) override {
        if (In(FieldRect(), x, y)) {
            m_field.Press(x, KeyDown(VK_SHIFT));
            m_selecting = true;
            Changed();
        }
    }
    void Move(float x, float y, bool pressed) override {
        if (pressed && m_selecting) {
            m_field.DragTo(x);
            Changed();
            return;
        }
        // Only when the mouse really moves, not when rows appear under it.
        const bool moved = x != m_x || y != m_y;
        m_x = x, m_y = y;
        const int at = At(x, y);
        if (const int chip = ChipAt(x, y); chip != m_hovered) {
            m_hovered = chip;
            Repaint();
        }
        if (moved && at >= 0 && at != m_hot && Seconds() - m_openedAt > 0.4) {
            m_hot = at;
            Repaint();
        }
    }
    void Up(float x, float y) override {
        if (const int chip = ChipAt(x, y); !m_selecting && chip >= 0) {
            Choose((Filter)chip);
        } else if (!m_selecting) {
            Choose(At(x, y), KeyDown(VK_CONTROL));
        }
        m_selecting = false;
    }
    void Wheel(float, float, float steps) override {
        m_first = std::clamp(m_first - (int)std::lround(steps * 2), 0, std::max(0, (int)m_found.size() - kRows));
        m_hot = std::clamp(m_hot, m_first, std::max(m_first, m_first + kRows - 1));
        Repaint();
    }

    LRESULT Other(HWND window, UINT message, WPARAM wParam, LPARAM lParam) override {
        switch (message) {
            case kPictures:
                if (m_thumbs.Arrived()) {
                    Repaint();
                }
                return 0;
            case kAppsCame:
                m_apps.reset((std::vector<App>*)lParam);
                if (IsOpen()) {
                    Collect();
                }
                return 0;
            case kFilesCame:
                return 0;  // See Tick.
        }
        return Panel::Other(window, message, wParam, lParam);
    }

    struct Icon {
        D2D_RECT_F r;
        ComPtr<ID3D11ShaderResourceView> view;
    };

    bool m_started = false;
    std::unique_ptr<std::vector<App>> m_apps;
    ULONGLONG m_appsAt = 0;
    std::shared_ptr<Files> m_files;
    double m_filesAt = 0, m_longest = 0, m_slowest = 0;
    int m_lists = 0, m_paints = 0;  // Since it was opened, for the log.
    mutable float m_chips[kFilters]{}, m_chipScale = 0;
    mutable PCWSTR m_chipName = nullptr;
    std::map<std::wstring, int> m_used;
    std::vector<Found> m_found;
    std::vector<Icon> m_icons;
    GlassIcons m_glassIcons;
    Thumbs m_thumbs;
    TextField m_field;
    int m_hot = 0, m_first = 0, m_hovered = -1;
    Filter m_filter = kAll;
    bool m_blink = true, m_selecting = false;
    double m_blinkAt = 0;
    float m_x = -1, m_y = -1;
};
