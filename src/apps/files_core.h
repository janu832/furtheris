// What the file manager does: folders, choosing, commands. How it looks and
// reacts to the mouse is in files.h.
#pragma once
#include <dbt.h>

#include <deque>

#include "../airdrop/open.h"
#include "../shell/own_apps.h"
#include "archives.h"
#include "../core/lang.h"
#include "../shell/taskbar.h"
#include "app_window.h"
#include "encoding.h"
#include "file_glyphs.h"
#include "../shell/dock_folders.h"
#include "../shell/glass_icons.h"
#include "hand_back.h"
#include "system_dialog.h"
#include "thumbs.h"

inline constexpr WCHAR kFilesClass[] = L"FurtherisFiles", kSelect[] = L"/select ", kPickMark[] = L"FurtherisPick", kAirDropPlace[] = L"furtheris:airdrop";

inline void OpenFilesWindow(const std::wstring& path);

class FileBrowser : public AppWindow {
   protected:
    // With "/select ", the folder that `path` is in gets shown.
    bool Start(std::wstring path) {
        const bool select = path.starts_with(kSelect);
        path = select ? path.substr(wcslen(kSelect)) : path;
        if (!Create(kFilesClass, T(L"Pliki"), m_pick ? 860 : 1040, m_pick ? 580 : 680, L"Furtheris.Files")) {
            return false;
        }
        if (m_pick) {
            SetPropW(m_window, kPickMark, (HANDLE)1);
        }
        LoadOptions();
        m_thumbs.Start(m_window, kThumbs);
        LoadPlaces();
        m_search.placeholder = T(L"Szukaj");
        std::wstring at = path.empty() ? m_last : path, chosen;
        if (files::IsReal(at)) {
            const DWORD attributes = GetFileAttributesW(at.c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES) {
                at = m_places.empty() ? files::kHome : m_places[0].path;
            } else if (select || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
                chosen = at;
                at = files::ParentOf(at);
            }
        }
        Go(at, true, chosen);
        BuildMenu();
        SetTimer(m_window, kBlink, 530, nullptr);
        return true;
    }

    static constexpr UINT_PTR kBlink = 1, kSearchSoon = 2, kReloadSoon = 3, kSpring = 4, kPicking = 5;
    static constexpr UINT kThumbs = WM_APP + 1, kLoaded = WM_APP + 2, kFound = WM_APP + 3, kJobDone = WM_APP + 4, kChanged = WM_APP + 5;
    enum View { kIcons, kList, kColumns };

    struct Loading {
        std::mutex mutex;
        std::vector<FileEntry> list;
        DWORD error = 0;
        bool done = false;
        HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        ~Loading() { CloseHandle(ready); }
    };
    struct Pane {
        std::wstring path;
        std::vector<FileEntry> items;
        std::vector<files::Group> groups;  // Empty if it isn't grouped by date.
        std::vector<char> chosen;
        int focus = -1, anchor = -1;
        Spring scroll;
        float scrollTo = 0;
        DWORD error = 0;
        std::shared_ptr<Loading> loading;
        ULONG watch = 0;
    };
    struct PlaceItem {
        std::wstring path, name;
        glyphs::Place icon;
        bool own = false;  // Added by the user.
        float used = -1;
    };
    struct Spot {
        D2D_RECT_F r;
        int kind, index;
    };
    enum SpotKind { sBack = 1, sForward, sView, sMore, sSearch, sClear, sPlace, sCrumb, sHeader, sSide, sOk, sCancel, sChoice, sName, sNew };

    // ---- Folders ----

    Pane& Active() { return *m_panes[m_active]; }
    const Pane& Active() const { return *m_panes[m_active]; }
    const std::wstring& Folder() const { return m_panes.back()->path; }
    int ShownView() const { return m_searching && m_view == kColumns ? kList : m_view; }

    void Go(const std::wstring& path, bool remember = true, const std::wstring& choose = L"") {
        StopSearch();
        CloseEdit(false);
        m_preview.open = false;
        if (!choose.empty()) {
            m_chooseNext = {choose};
        }
        std::vector<std::wstring> trail{path};
        if (m_view == kColumns) {
            std::wstring base = path;
            if (!m_panes.empty() && files::IsReal(m_panes[0]->path) && files::IsReal(path) && ops::IsInside(path, m_panes[0]->path)) {
                base = m_panes[0]->path;
            } else {
                for (auto& place : m_places) {
                    if (files::IsReal(path) && files::IsReal(place.path) && ops::IsInside(path, place.path) &&
                        (base == path || place.path.size() > base.size())) {
                        base = place.path;
                    }
                }
            }
            for (std::wstring at = path; !ops::SamePath(at, base) && files::IsReal(at) && trail.size() < 40;) {
                at = files::ParentOf(at);
                trail.insert(trail.begin(), at);
            }
        }
        for (size_t i = 0; i < trail.size(); i++) {
            if (i < m_panes.size() && ops::SamePath(m_panes[i]->path, trail[i])) {
                continue;
            }
            CutPanes(i);
            AddPane(trail[i]);
        }
        CutPanes(trail.size());
        for (size_t i = 0; i + 1 < trail.size(); i++) {
            Choose(*m_panes[i], trail[i + 1]);
        }
        m_active = (int)m_panes.size() - 1;
        if (remember) {
            Remember();
        }
        if (!m_chooseNext.empty()) {
            ChooseNext(Active());
        }
        m_revealPane = true;
        TitleChanged();
        Invalidate();
    }

    void Remember() {
        if (m_at >= 0 && ops::SamePath(m_history[m_at], Folder())) {
            return;
        }
        m_history.resize(m_at + 1);
        m_history.push_back(Folder());
        if (m_history.size() > 100) {
            m_history.erase(m_history.begin());
        }
        m_at = (int)m_history.size() - 1;
    }
    void Back(int step) {
        if (m_at + step >= 0 && m_at + step < (int)m_history.size()) {
            const std::wstring from = Folder();
            m_at += step;
            const std::wstring to = m_history[m_at];
            Go(to, false, ops::SamePath(files::ParentOf(from), to) ? from : L"");
        }
    }
    void Up() {
        if (m_searching) {
            StopSearch();
            return;
        }
        const std::wstring from = Folder(), up = files::ParentOf(from);
        if (!up.empty()) {
            Go(up, true, from);
        }
    }

    void AddPane(const std::wstring& path) {
        auto pane = std::make_unique<Pane>();
        pane->path = path;
        Watch(*pane);
        m_panes.push_back(std::move(pane));
        Load(*m_panes.back());
    }
    void CutPanes(size_t count) {
        while (m_panes.size() > count) {
            Unwatch(*m_panes.back());
            m_panes.pop_back();
        }
        m_active = std::clamp(m_active, 0, std::max(0, (int)m_panes.size() - 1));
    }

    // Reads in another thread, as a drive may have to wake up first. Most
    // folders are there at once though, so it waits a moment.
    void Load(Pane& pane) {
        pane.loading = std::make_shared<Loading>();
        std::thread([state = pane.loading, path = pane.path, hidden = m_hidden, window = m_window] {
            std::vector<FileEntry> list;
            const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            const DWORD error = files::Read(path, hidden, list);
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
            {
                std::lock_guard lock(state->mutex);
                state->list = std::move(list);
                state->error = error;
                state->done = true;
            }
            SetEvent(state->ready);
            PostMessageW(window, kLoaded, 0, 0);
        }).detach();
        WaitForSingleObject(pane.loading->ready, 60);
        Take(pane);
    }
    bool Take(Pane& pane) {
        if (!pane.loading) {
            return false;
        }
        {
            std::lock_guard lock(pane.loading->mutex);
            if (!pane.loading->done) {
                return false;
            }
            Fill(pane, std::move(pane.loading->list));
            pane.error = pane.loading->error;
        }
        pane.loading = nullptr;
        if (m_view != kColumns || &pane == m_panes.back().get()) {
            ChooseNext(pane);
        }
        return true;
    }
    // Keeps what's chosen, if it's still there.
    void Fill(Pane& pane, std::vector<FileEntry> list) {
        std::set<std::wstring> chosen;
        for (size_t i = 0; i < pane.items.size(); i++) {
            if (pane.chosen[i]) {
                chosen.insert(pane.items[i].path);
            }
        }
        const std::wstring focus = pane.focus >= 0 && pane.focus < (int)pane.items.size() ? pane.items[pane.focus].path : L"";
        const int before = pane.focus;
        pane.items = std::move(list);
        if (m_pick) {
            // Only what can be chosen, and the folders on the way to it.
            std::erase_if(pane.items, [&](const FileEntry& e) { return !e.folder && !m_pick->Takes(e.name); });
        }
        pane.groups.clear();
        if (!m_searching && pane.path != files::kHome && IsGrouped(pane.path)) {
            FILETIME now;
            GetSystemTimeAsFileTime(&now);
            pane.groups = files::GroupByAge(pane.items, now);
        } else if (pane.path != files::kHome || m_searching) {
            files::Sort(pane.items, m_sort, m_down);
        }
        pane.chosen.assign(pane.items.size(), 0);
        pane.focus = pane.anchor = -1;
        for (size_t i = 0; i < pane.items.size(); i++) {
            pane.chosen[i] = chosen.contains(pane.items[i].path);
            if (pane.items[i].path == focus) {
                pane.focus = pane.anchor = (int)i;
            }
        }
        if (pane.focus < 0 && !focus.empty() && !pane.items.empty()) {
            pane.focus = pane.anchor = std::min(before, (int)pane.items.size() - 1);  // Near what was deleted.
        }
        m_statusOld = true;
        Invalidate();
    }
    void ReloadAll() {
        if (m_edit == eRename) {
            m_reloadLater = true;
            return;
        }
        m_reloadLater = false;
        if (m_searching) {
            StartSearch();  // What the folder has must not come between what was found.
            return;
        }
        for (size_t i = 0; i < m_panes.size(); i++) {
            if (i > 0 && !ops::Exists(m_panes[i]->path)) {
                CutPanes(i);
                break;
            }
            Load(*m_panes[i]);
        }
        if (m_panes.size() == 1 && m_panes[0]->error && files::IsReal(Folder()) && !ops::Exists(Folder())) {
            // The folder is gone.
            std::wstring up = Folder();
            while (files::IsReal(up) && !ops::Exists(up)) {
                up = files::ParentOf(up);
            }
            Go(up);
        }
    }
    void SortAgain() {
        for (auto& pane : m_panes) {
            Fill(*pane, std::vector<FileEntry>(pane->items));
        }
        m_revealFocus = true;
        SaveOptions();
        BuildMenu();
    }

    // Windows tells about changes, also by other programs.
    void Watch(Pane& pane) {
        if (pane.path == files::kHome) {
            return;
        }
        PIDLIST_ABSOLUTE id = nullptr;
        const HRESULT hr = pane.path == files::kBin ? SHGetKnownFolderIDList(FOLDERID_RecycleBinFolder, 0, nullptr, &id)
                                                    : SHParseDisplayName(pane.path.c_str(), nullptr, &id, 0, nullptr);
        if (SUCCEEDED(hr) && id) {
            SHChangeNotifyEntry entry{id, FALSE};
            pane.watch = SHChangeNotifyRegister(m_window, SHCNRF_ShellLevel | SHCNRF_InterruptLevel | SHCNRF_NewDelivery,
                                                SHCNE_DISKEVENTS & ~SHCNE_FREESPACE, kChanged, 1, &entry);
            ILFree(id);
        }
    }
    void Unwatch(Pane& pane) {
        if (pane.watch) {
            SHChangeNotifyDeregister(pane.watch);
            pane.watch = 0;
        }
    }

    void TitleChanged() {
        SetTitle(files::NameOf(Folder()));
        m_last = Folder() == files::kBin ? m_last : Folder();
        m_statusOld = true;
        SaveOptions();
    }

    // ---- Places at the side ----

    void LoadPlaces() {
        m_places.clear();
        auto known = [&](REFKNOWNFOLDERID id, PCWSTR name, glyphs::Place icon) {
            PWSTR path = nullptr;
            if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &path)) && path[0]) {
                m_places.push_back({path, name, icon});
            }
            CoTaskMemFree(path);
        };
        if (!m_pick) {
            m_places.push_back({kAirDropPlace, L"AirDrop", glyphs::Place::AirDrop});  // First, like in the Finder.
        }
        known(FOLDERID_Desktop, T(L"Pulpit"), glyphs::Place::Desktop);
        known(FOLDERID_Downloads, T(L"Pobrane"), glyphs::Place::Downloads);
        known(FOLDERID_Documents, T(L"Dokumenty"), glyphs::Place::Documents);
        known(FOLDERID_Pictures, T(L"Obrazy"), glyphs::Place::Pictures);
        known(FOLDERID_Music, T(L"Muzyka"), glyphs::Place::Music);
        known(FOLDERID_Videos, T(L"Wideo"), glyphs::Place::Videos);
        for (auto& path : m_pinned) {
            m_places.push_back({path, files::NameOf(path), glyphs::Place::Folder, true});
        }
        m_firstDrive = (int)m_places.size();
        m_places.push_back({files::kHome, T(L"Ten komputer"), glyphs::Place::Computer});
        WCHAR cloud[MAX_PATH] = L"";
        if (GetEnvironmentVariableW(L"OneDrive", cloud, MAX_PATH) && ops::Exists(cloud)) {
            m_places.push_back({cloud, L"OneDrive", glyphs::Place::Cloud});
        }
        for (auto& drive : files::Drives()) {
            PlaceItem place{drive.path, drive.name, glyphs::Place::Drive};
            place.used = drive.total ? 1 - (float)((double)drive.free / drive.total) : -1;
            m_places.push_back(place);
        }
    }
    void Pin(const std::wstring& path, bool on) {
        std::erase_if(m_pinned, [&](auto& p) { return ops::SamePath(p, path); });
        if (on) {
            m_pinned.push_back(path);
        }
        LoadPlaces();
        SaveOptions();
        Invalidate(false);
    }
    bool IsPinned(const std::wstring& path) const {
        return std::any_of(m_pinned.begin(), m_pinned.end(), [&](auto& p) { return ops::SamePath(p, path); });
    }

    static std::wstring OptionsFile() { return DataFolder() + L"\\files.ini"; }
    void LoadOptions() {
        PWSTR downloads = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, KF_FLAG_DONT_VERIFY, nullptr, &downloads)) && downloads) {
            m_downloads = downloads;
        }
        CoTaskMemFree(downloads);
        const std::wstring file = OptionsFile();
        auto number = [&](PCWSTR name, int fallback) { return (int)GetPrivateProfileIntW(L"files", name, fallback, file.c_str()); };
        m_view = std::clamp(number(L"view", 0), 0, 2);
        m_iconSize = std::clamp(number(L"icons", 64), 32, 192);
        m_sort = (SortBy)std::clamp(number(L"sort", 0), 0, 3);
        m_down = number(L"down", 0) != 0;
        m_hidden = number(L"hidden", 0) != 0;
        m_side = number(L"side", 1) != 0;
        // A list of its own, as ini files don't take every name.
        const std::string list = ReadFileText(DataFolder() + L"\\files.txt");
        for (size_t at = 0, end; at < list.size(); at = end + 1) {
            end = std::min(list.find('\n', at), list.size());
            const std::wstring line = Wide(list.substr(at, end - at));
            if (line.starts_with(L"last ")) {
                m_last = line.substr(5);
            } else if (line.starts_with(L"pin ")) {
                m_pinned.push_back(line.substr(4));
            } else if (line.starts_with(L"group ") || line.starts_with(L"plain ")) {
                m_grouped.push_back({line.substr(6), line[0] == L'g'});
            }
        }
    }
    void SaveOptions() {
        if (m_pick) {
            return;  // Where a dialog was isn't where one wants to be the next time.
        }
        const std::wstring file = OptionsFile();
        auto number = [&](PCWSTR name, int value) { WritePrivateProfileStringW(L"files", name, Format(L"%d", value).c_str(), file.c_str()); };
        const std::string now = Format2(m_view, m_iconSize, (int)m_sort, m_down, m_hidden, m_side);
        if (now != m_savedOptions) {
            m_savedOptions = now;
            number(L"view", m_view), number(L"icons", m_iconSize), number(L"sort", (int)m_sort), number(L"down", m_down);
            number(L"hidden", m_hidden), number(L"side", m_side);
        }
        std::string list = "last " + Utf8(m_last) + "\n";
        for (auto& path : m_pinned) {
            list += "pin " + Utf8(path) + "\n";
        }
        for (auto& [path, on] : m_grouped) {
            list += (on ? "group " : "plain ") + Utf8(path) + "\n";
        }
        if (list != m_savedList) {
            m_savedList = list;
            WriteFileText(DataFolder() + L"\\files.txt", list, false);
        }
    }
    // By date, like Windows does it with what was downloaded. Kept for each
    // folder, and on from the start for that one and the bin.
    bool IsGrouped(const std::wstring& path) const {
        for (auto& [folder, on] : m_grouped) {
            if (ops::SamePath(folder, path)) {
                return on;
            }
        }
        return path == files::kBin || (!m_downloads.empty() && ops::SamePath(path, m_downloads));
    }
    void SetGrouped(const std::wstring& path, bool on) {
        std::erase_if(m_grouped, [&](auto& one) { return ops::SamePath(one.first, path); });
        m_grouped.push_back({path, on});
        SortAgain();
    }

    static std::string Format2(int a, int b, int c, int d, int e, int f) {
        return Utf8(Format(L"%d %d %d %d %d %d", a, b, c, d, e, f));
    }

    // ---- What's chosen ----

    std::vector<FileEntry> Chosen() const {
        std::vector<FileEntry> list;
        const Pane& pane = Active();
        for (size_t i = 0; i < pane.items.size(); i++) {
            if (pane.chosen[i]) {
                list.push_back(pane.items[i]);
            }
        }
        return list;
    }
    std::vector<std::wstring> ChosenPaths() const {
        std::vector<std::wstring> paths;
        for (auto& e : Chosen()) {
            paths.push_back(e.path);
        }
        return paths;
    }
    void Choose(Pane& pane, const std::wstring& path) {
        for (size_t i = 0; i < pane.items.size(); i++) {
            pane.chosen[i] = ops::SamePath(pane.items[i].path, path);
            if (pane.chosen[i]) {
                pane.focus = pane.anchor = (int)i;
            }
        }
    }
    void ChooseOnly(int index) {
        Pane& pane = Active();
        std::fill(pane.chosen.begin(), pane.chosen.end(), (char)0);
        if (index >= 0 && index < (int)pane.items.size()) {
            pane.chosen[index] = 1;
            pane.focus = pane.anchor = index;
        }
        ChoiceChanged();
    }
    void ChooseRange(int to, bool add) {
        Pane& pane = Active();
        if (!add) {
            std::fill(pane.chosen.begin(), pane.chosen.end(), (char)0);
        }
        const int from = std::max(0, pane.anchor);
        for (int i = std::min(from, to); i <= std::max(from, to); i++) {
            pane.chosen[i] = 1;
        }
        pane.focus = to;
        ChoiceChanged();
    }
    // After something was made or pasted, or the way back up.
    void ChooseNext(Pane& pane) {
        if (m_chooseNext.empty()) {
            return;
        }
        int first = -1;
        std::vector<char> chosen(pane.items.size(), 0);
        for (size_t i = 0; i < pane.items.size(); i++) {
            for (auto& path : m_chooseNext) {
                if (ops::SamePath(path, pane.items[i].path)) {
                    chosen[i] = 1;
                    first = first < 0 ? (int)i : first;
                }
            }
        }
        if (first < 0) {
            return;
        }
        pane.chosen = chosen;
        pane.focus = pane.anchor = first;
        // The keyboard goes where the choice is. Delete would otherwise take
        // the folder in the column before it.
        for (size_t i = 0; i < m_panes.size(); i++) {
            if (m_panes[i].get() == &pane) {
                m_active = (int)i;
            }
        }
        m_chooseNext.clear();
        m_revealFocus = true;
        m_statusOld = true;
        if (m_renameNext) {
            m_renameNext = false;
            m_wantRename = true;
        }
    }

    void ChoiceChanged() {
        if (m_pick && m_pick->dialog.mode == dialogs::SystemDialog::Save) {
            // Saving over a file that's there.
            if (const std::vector<FileEntry> chosen = Chosen(); chosen.size() == 1 && !chosen[0].folder) {
                m_name.Set(chosen[0].name);
            }
        }
        m_statusOld = true;
        m_revealFocus = true;
        if (m_view == kColumns && !m_searching) {
            const std::vector<FileEntry> chosen = Chosen();
            const bool folder = chosen.size() == 1 && chosen[0].folder;
            if (!folder || (int)m_panes.size() <= m_active + 1 || !ops::SamePath(m_panes[m_active + 1]->path, chosen[0].path)) {
                const int active = m_active;
                CutPanes(active + 1);
                if (folder) {
                    AddPane(chosen[0].path);
                    m_active = active;
                    m_revealPane = true;
                    Remember();
                }
                TitleChanged();
            } else {
                CutPanes(m_active + 2);
            }
        }
        if (m_preview.open) {
            LoadPreview();
        }
        Invalidate();
    }

    // ---- Doing things with files ----

    void Open(const FileEntry& e) {
        if (!e.id.empty()) {
            return;  // Not from the bin.
        }
        if (e.folder) {
            Go(e.path);
            return;
        }
        if (e.Extension() == L"lnk") {
            const std::wstring target = LinkTarget(e.path);
            if (!target.empty() && PathIsDirectoryW(target.c_str())) {
                Go(target);
                return;
            }
        }
        if (archives::Is(e.name) && files::IsReal(Folder())) {
            Pack({e.path}, true);
            return;
        }
        if (const PCWSTR ours = g_settings.ownApps ? OpensInOurs(e.Extension()) : nullptr) {
            taskbar::Spawn(own::Command(ours) + L" \"" + e.path + L"\"");
            return;
        }
        const std::wstring folder = files::ParentOf(e.path);
        SHELLEXECUTEINFOW info{};
        info.cbSize = sizeof(info);
        info.fMask = SEE_MASK_INVOKEIDLIST;
        info.hwnd = m_window;
        info.lpFile = e.path.c_str();
        info.lpDirectory = folder.c_str();
        info.nShow = SW_SHOWNORMAL;
        ShellExecuteExW(&info);
    }
    // Then ours is used instead, whatever kind of text it is.
    static PCWSTR OpensInOurs(const std::wstring& extension) {
        const std::wstring type = L"." + extension;
        for (ASSOCSTR what : {ASSOCSTR_APPID, ASSOCSTR_EXECUTABLE}) {
            WCHAR app[1024] = L"";
            DWORD size = ARRAYSIZE(app);
            if (SUCCEEDED(AssocQueryStringW(ASSOCF_INIT_IGNOREUNKNOWN, what, type.c_str(), nullptr, app, &size))) {
                // The browser of Windows only opens these when nothing else was chosen.
                if (extension == L"pdf" && StrStrIW(app, L"msedge")) {
                    return own::kViewer;
                }
                const PCWSTR ours = own::InsteadOf(app);
                return ours && (wcscmp(ours, own::kNotes) == 0 || wcscmp(ours, own::kViewer) == 0) ? ours : nullptr;
            }
        }
        return nullptr;
    }
    static std::wstring LinkTarget(const std::wstring& path) {
        ComPtr<IShellLinkW> link;
        ComPtr<IPersistFile> file;
        WCHAR target[1024] = L"";
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) &&
            SUCCEEDED(link.As(&file)) && SUCCEEDED(file->Load(path.c_str(), STGM_READ))) {
            link->GetPath(target, ARRAYSIZE(target), nullptr, 0);
        }
        return target;
    }
    void OpenChosen() {
        const std::vector<FileEntry> chosen = Chosen();
        if (m_pick && !(chosen.size() == 1 && chosen[0].folder)) {
            Pick();
            return;
        }
        if (chosen.size() == 1) {
            Open(chosen[0]);
            return;
        }
        if (chosen.size() > 12 &&
            MessageBoxW(m_window, Format(T(L"Otworzyć naraz %zu elementów?"), chosen.size()).c_str(), T(L"Pliki"),
                        MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return;
        }
        for (auto& e : chosen) {
            e.folder ? OpenFilesWindow(e.path) : Open(e);
        }
    }

    void Pack(std::vector<std::wstring> paths, bool unpack) {
        m_jobs++;
        Note(unpack ? T(L"Rozpakowywanie...") : T(L"Pakowanie..."));
        archives::Start(std::move(paths), unpack, T(L"Archiwum"), m_window, kJobDone);
    }
    void Start(FileJob job) {
        if (job.items.empty()) {
            return;
        }
        m_jobs++;
        m_statusOld = true;
        Invalidate(false);
        ops::Start(std::move(job), m_window, kJobDone);
    }
    void Finished(std::unique_ptr<FileResult> result) {
        m_jobs--;
        if (!result->undo.items.empty() && !result->job.undoing) {
            m_undo.push_back(std::move(result->undo));
            if (m_undo.size() > 30) {
                m_undo.pop_front();
            }
        }
        // 0x80270000: the user has said no.
        if (FAILED(result->hr) && !result->aborted && result->hr != (HRESULT)0x80270000 && result->hr != HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
            Log(Format(L"File job %d: 0x%08X", result->job.kind, result->hr));
            Note(T(L"Nie udało się tego zrobić"));
        }
        if (!result->created.empty()) {
            m_chooseNext = result->created;
        }
        m_renameNext = result->job.kind == FileJob::NewFolder && !result->created.empty();
        SetFocus(m_window);
        ReloadAll();
        m_statusOld = true;
        Invalidate();
    }
    void Undo() {
        if (m_undo.empty()) {
            Note(T(L"Nie ma czego cofnąć"));
            return;
        }
        FileJob job = std::move(m_undo.back());
        m_undo.pop_back();
        Start(std::move(job));
    }

    bool CanWrite() const { return files::IsReal(Folder()) && !m_searching; }

    void NewFolder() {
        if (CanWrite()) {
            FileJob job;
            job.kind = FileJob::NewFolder;
            job.items.push_back({L"", Folder(), files::FreeName(Folder(), T(L"Nowy folder")), {}});
            m_active = (int)m_panes.size() - 1;
            Start(std::move(job));
        }
    }
    // Back to where they were.
    void PutBack() {
        FileJob job;
        job.kind = FileJob::Restore;
        for (auto& e : Chosen()) {
            if (!e.id.empty() && !e.from.empty()) {
                job.items.push_back({files::Join(e.from, e.name), L"", L"", e.id});
            }
        }
        Start(std::move(job));
    }
    void Delete(bool forGood) {
        if (Folder() == files::kBin) {
            // Windows asks before it does that.
            for (auto& e : Chosen()) {
                ComPtr<IShellItem> what;
                if (SUCCEEDED(SHCreateItemFromIDList((PCIDLIST_ABSOLUTE)e.id.data(), IID_PPV_ARGS(&what)))) {
                    ops::Invoke(what.Get(), "delete", m_window);
                }
            }
            SetTimer(m_window, kReloadSoon, 300, nullptr);
            return;
        }
        FileJob job;
        job.kind = forGood ? FileJob::Erase : FileJob::Recycle;
        for (auto& e : Chosen()) {
            if (e.drive) {
                return;
            }
            job.items.push_back({e.path, L"", L"", {}});
        }
        m_preview.open = false;
        if (m_view == kColumns) {
            CutPanes(m_active + 1);
        }
        Start(std::move(job));
    }
    void Copy(bool cut) {
        const std::vector<std::wstring> paths = ChosenPaths();
        if (!paths.empty() && ops::ToClipboard(paths, cut)) {
            m_cut = cut ? std::set<std::wstring>(paths.begin(), paths.end()) : std::set<std::wstring>();
            m_cutNumber = GetClipboardSequenceNumber();
            Note(files::Count(paths.size(), T(L"element"), T(L"elementy"), T(L"elementów")) + (cut ? T(L" do przeniesienia") : T(L" w schowku")));
        }
    }
    static bool CanPaste() { return IsClipboardFormatAvailable(CF_HDROP) || IsClipboardFormatAvailable(RegisterClipboardFormatW(CFSTR_FILEDESCRIPTORW)); }
    void Paste(const std::wstring& folder) {
        ComPtr<IDataObject> data;
        if (!files::IsReal(folder) || FAILED(OleGetClipboard(&data))) {
            return;
        }
        const DWORD effect = ops::EffectOf(data.Get());
        const bool move = (effect & DROPEFFECT_MOVE) && !(effect & DROPEFFECT_COPY);
        if (Bring(data.Get(), ops::PathsIn(data.Get()), folder, move ? DROPEFFECT_MOVE : DROPEFFECT_COPY, 0) && move) {
            data = nullptr;
            OleSetClipboard(nullptr);
            m_cut.clear();
        }
    }
    // Copies or moves something into a folder.
    bool Bring(IDataObject* data, const std::vector<std::wstring>& paths, const std::wstring& folder, DWORD effect, DWORD keys) {
        if (paths.empty()) {
            return ops::HandOver(data, folder, keys, effect);
        }
        FileJob job;
        job.kind = effect == DROPEFFECT_MOVE ? FileJob::Move : FileJob::Copy;
        for (auto& path : paths) {
            if (ops::IsInside(folder, path)) {
                Note(T(L"Folderu nie da się włożyć do niego samego"));
                return false;
            }
            if (job.kind == FileJob::Move && ops::SamePath(files::ParentOf(path), folder)) {
                continue;  // It's there already.
            }
            job.items.push_back({path, folder, L"", {}});
        }
        Start(std::move(job));
        return true;
    }
    // Asks where to.
    void BringTo(bool move) {
        const std::vector<std::wstring> paths = ChosenPaths();
        ComPtr<IFileOpenDialog> dialog;
        ComPtr<IShellItem> item;
        PWSTR folder = nullptr;
        if (paths.empty() || FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
            return;
        }
        dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        const DuringDialog alive;
        dialog->SetTitle(move ? T(L"Przenieś do") : T(L"Kopiuj do"));
        if (SUCCEEDED(dialog->Show(m_window)) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &folder))) {
            Bring(nullptr, paths, folder, move ? DROPEFFECT_MOVE : DROPEFFECT_COPY, 0);
        }
        CoTaskMemFree(folder);
    }
    void CopyPath() {
        std::wstring text;
        for (auto& path : ChosenPaths()) {
            text += (text.empty() ? L"" : L"\n") + path;
        }
        SetClipboardText(m_window, text.empty() ? Folder() : text);
        Note(T(L"Skopiowano ścieżkę"));
    }
    void Properties() {
        const std::vector<std::wstring> paths = ChosenPaths();
        SHObjectProperties(m_window, SHOP_FILEPATH, (paths.empty() ? Folder() : paths[0]).c_str(), nullptr);
    }
    void MoreMenu() {
        POINT at;
        GetCursorPos(&at);
        ops::SystemMenu menu;
        const std::string verb = menu.Show(m_window, ChosenPaths(), Folder(), at);
        verb == "rename" ? Rename() : verb == "delete" ? Delete(KeyDown(VK_SHIFT)) : verb == "cut" ? Copy(true)
        : verb == "copy" ? Copy(false) : verb == "paste" ? Paste(Folder()) : (void)0;
        if (verb == "done") {
            SetTimer(m_window, kReloadSoon, 300, nullptr);
        }
    }
    void Terminal() {
        const std::wstring folder = !files::IsReal(Folder()) ? L"C:\\" : Folder();
        const std::wstring arguments = L"-d \"" + folder + (folder.ends_with(L'\\') ? L"\\\"" : L"\"");
        if ((INT_PTR)ShellExecuteW(m_window, nullptr, L"wt.exe", arguments.c_str(), folder.c_str(), SW_SHOWNORMAL) <= 32) {
            ShellExecuteW(m_window, nullptr, L"powershell.exe", nullptr, folder.c_str(), SW_SHOWNORMAL);
        }
    }

    // ---- Typing: a new name, the search, an address ----

    enum Edit { eNone, eSearch, eRename, eAddress, eName };

    void Rename() {
        const std::vector<FileEntry> chosen = Chosen();
        if (chosen.size() != 1 || chosen[0].drive) {
            return;
        }
        Pane& pane = Active();
        pane.focus = (int)(std::find(pane.chosen.begin(), pane.chosen.end(), (char)1) - pane.chosen.begin());
        m_field.Set(chosen[0].name);
        const size_t dot = chosen[0].name.find_last_of(L'.');
        m_field.Select(0, chosen[0].folder || dot == std::wstring::npos || dot == 0 ? (int)chosen[0].name.size() : (int)dot);
        m_renamed = chosen[0];
        m_edit = eRename;
        m_blink = true;
        m_revealFocus = true;
        Invalidate();
    }
    void EditAddress() {
        m_field.Set(!files::IsReal(Folder()) ? L"" : Folder());
        m_field.SelectAll();
        m_edit = eAddress;
        m_blink = true;
        Invalidate(false);
    }
    void CloseEdit(bool apply) {
        const int edit = m_edit;
        if (edit == eNone) {
            return;
        }
        if (edit == eSearch || edit == eName) {
            m_edit = eNone;
            Invalidate();
            return;
        }
        std::wstring text = m_field.text;
        m_edit = eNone;
        Invalidate();
        if (edit == eAddress) {
            if (apply && !text.empty()) {
                Visit(text);
            }
            return;
        }
        if (apply && text != m_renamed.name) {
            const std::wstring problem = files::ProblemWith(text);
            FileEntry now = m_renamed;
            now.name = text;
            if (!problem.empty()) {
                MessageBoxW(m_window, T(problem.c_str()), T(L"Pliki"), MB_ICONWARNING);
            } else if (now.Extension() == m_renamed.Extension() ||
                       MessageBoxW(m_window, T(L"Po zmianie rozszerzenia plik może przestać się otwierać.\n\nZmienić je mimo to?"),
                                   T(L"Pliki"), MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
                FileJob job;
                job.kind = FileJob::Rename;
                job.items.push_back({m_renamed.path, files::ParentOf(m_renamed.path), text, {}});
                Start(std::move(job));
            }
        }
        if (m_reloadLater) {
            ReloadAll();
        }
    }
    // An address that was typed in.
    void Visit(std::wstring text) {
        text.erase(0, text.find_first_not_of(L" \""));
        text.erase(text.find_last_not_of(L" \"") + 1);
        WCHAR full[2048] = L"";
        ExpandEnvironmentStringsW(text.c_str(), full, ARRAYSIZE(full));
        text = full;
        if (text.size() == 2 && text[1] == L':') {
            text += L"\\";
        }
        std::replace(text.begin(), text.end(), L'/', L'\\');
        const DWORD attributes = GetFileAttributesW(text.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            std::wstring message = T(L"Nie ma takiego folderu ani pliku:");
            MessageBoxW(m_window, (message + L"\n" + text).c_str(), T(L"Pliki"), MB_ICONWARNING);
        } else if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
            while (text.size() > 3 && text.back() == L'\\') {
                text.pop_back();
            }
            Go(text);
        } else {
            Go(files::ParentOf(text), true, text);
        }
    }

    struct Hunt {
        std::mutex mutex;
        std::vector<FileEntry> found;
        std::atomic<bool> stop = false;
        bool done = false;
    };
    void StartSearch() {
        if (m_hunt) {
            m_hunt->stop = true;
            m_hunt = nullptr;
        }
        KillTimer(m_window, kSearchSoon);
        const std::wstring query = m_search.text;
        if (query.find_first_not_of(L' ') == std::wstring::npos) {
            if (m_searching) {
                m_searching = false;
                CutPanes(1);
                const std::wstring at = m_searchRoot;
                m_panes.clear();
                Go(at, false);
            }
            return;
        }
        if (!m_searching) {
            m_searchRoot = Folder();
            m_searching = true;
            CutPanes(0);
            auto pane = std::make_unique<Pane>();
            pane->path = m_searchRoot;
            m_panes.push_back(std::move(pane));
            m_active = 0;
        }
        Pane& pane = *m_panes[0];
        pane.items.clear(), pane.chosen.clear();
        pane.focus = pane.anchor = -1;
        pane.scrollTo = 0;
        pane.error = 0;
        m_hunt = std::make_shared<Hunt>();
        std::thread([state = m_hunt, root = m_searchRoot, query, hidden = m_hidden, window = m_window] {
            files::Search(root, query, hidden, [&] { return !state->stop; }, [&](std::vector<FileEntry>&& part) {
                std::lock_guard lock(state->mutex);
                std::move(part.begin(), part.end(), std::back_inserter(state->found));
                PostMessageW(window, kFound, 0, 0);
            });
            std::lock_guard lock(state->mutex);
            state->done = true;
            PostMessageW(window, kFound, 0, 0);
        }).detach();
        m_statusOld = true;
        Invalidate();
    }
    void Found() {
        if (!m_hunt || !m_searching) {
            return;
        }
        std::vector<FileEntry> found;
        {
            std::lock_guard lock(m_hunt->mutex);
            found.swap(m_hunt->found);
        }
        if (!found.empty()) {
            Pane& pane = *m_panes[0];
            std::vector<FileEntry> all = pane.items;
            std::move(found.begin(), found.end(), std::back_inserter(all));
            Fill(pane, std::move(all));
        }
        m_statusOld = true;
        Invalidate();
    }
    void StopSearch() {
        if (m_edit == eSearch) {
            m_edit = eNone;
        }
        m_search.Set(L"");
        if (m_searching) {
            StartSearch();
        }
    }

    // ---- A quick look ----

    struct Preview {
        bool open = false;
        FileEntry file;
        std::wstring text;
        bool isText = false;
        size_t inside = 0;
        Spring shown;
    };
    void TogglePreview() {
        if (m_preview.open) {
            m_preview.open = false;
        } else if (Chosen().size() == 1) {
            m_preview.open = true;
            LoadPreview();
        }
        Invalidate();
    }
    void LoadPreview() {
        const std::vector<FileEntry> chosen = Chosen();
        if (chosen.size() != 1) {
            m_preview.open = false;
            return;
        }
        m_preview.file = chosen[0];
        m_preview.text.clear();
        m_preview.isText = false;
        m_preview.inside = 0;
        const FileEntry& file = m_preview.file;
        if (file.folder) {
            files::Each(file.path, [&](const WIN32_FIND_DATAW&) { return ++m_preview.inside < 100000; });
            return;
        }
        const std::wstring e = file.Extension();
        // Reading a file that's only in the cloud would download it.
        const DWORD attributes = GetFileAttributesW(file.path.c_str());
        const DWORD away = FILE_ATTRIBUTE_OFFLINE | 0x00400000 /*RECALL_ON_DATA_ACCESS*/;
        if (Thumbs::HasThumbnail(e) || !file.size || attributes == INVALID_FILE_ATTRIBUTES || (attributes & away)) {
            return;
        }
        const std::string bytes = ReadFileText(file.path, 48 << 10);
        TextFormat format;
        const std::wstring text = DecodeText(bytes, format);
        size_t odd = 0;
        for (wchar_t c : text) {
            odd += c < 32 && c != L'\t' && c != L'\n' && c != L'\r' && c != L'\f';
        }
        if (odd == 0 && !text.empty()) {
            m_preview.isText = true;
            for (wchar_t c : text) {
                if (c != L'\r') {
                    m_preview.text += c;
                }
            }
        }
    }

    // ---- Commands ----

    enum Command {
        cNewWindow = 100, cNewFolder, cOpen, cLook, cRename, cDelete, cProperties, cClose, cUndo, cCut, cCopy, cPaste, cPath, cAll, cFind,
        cIcons = 120, cList, cColumns, cSortName = 130, cSortTime, cSortType, cSortSize, cGroup = 138, cDown, cHidden, cSide, cReload, cBigger, cSmaller,
        cBack = 150, cForward, cUp, cAddress, cTerminal, cPin, cBin, cMore, cEmptyBin, cPutBack, cWindows, cCopyTo, cMoveTo,
    };
    void Do(int command) {
        switch (command) {
            case cNewWindow: OpenFilesWindow(Folder()); break;
            case cNewFolder: NewFolder(); break;
            case cOpen: OpenChosen(); break;
            case cLook: TogglePreview(); break;
            case cRename: Rename(); break;
            case cDelete: Delete(false); break;
            case cProperties: Properties(); break;
            case cClose: PostMessageW(m_window, WM_CLOSE, 0, 0); break;
            case cUndo: Undo(); break;
            case cCut: Copy(true); break;
            case cCopy: Copy(false); break;
            case cPaste: Paste(Folder()); break;
            case cPath: CopyPath(); break;
            case cAll:
                std::fill(Active().chosen.begin(), Active().chosen.end(), (char)1);
                ChoiceChanged();
                break;
            case cFind:
                CloseEdit(true);
                m_edit = eSearch;
                m_search.SelectAll();
                m_blink = true;
                Invalidate();
                break;
            case cIcons: case cList: case cColumns: SetView(command - cIcons); break;
            case cSortName: case cSortTime: case cSortType: case cSortSize: SortBy_(command - cSortName, false); break;
            case cDown: m_down = !m_down; SortAgain(); break;
            case cHidden: m_hidden = !m_hidden; SaveOptions(); BuildMenu(); ReloadAll(); break;
            case cSide: m_side = !m_side; SaveOptions(); BuildMenu(); Invalidate(); break;
            case cReload: LoadPlaces(); ReloadAll(); break;
            case cBigger: SetIconSize(m_iconSize + 16); break;
            case cSmaller: SetIconSize(m_iconSize - 16); break;
            case cBack: Back(-1); break;
            case cForward: Back(1); break;
            case cUp: Up(); break;
            case cAddress: EditAddress(); break;
            case cTerminal: Terminal(); break;
            case cPin: {
                const std::vector<FileEntry> chosen = Chosen();
                const std::wstring path = chosen.size() == 1 && chosen[0].folder ? chosen[0].path : Folder();
                Pin(path, !IsPinned(path));
                break;
            }
            case cBin: Go(files::kBin); break;
            case cGroup: SetGrouped(Folder(), !IsGrouped(Folder())); break;
            case cPutBack: PutBack(); break;
            case cWindows: LeaveToWindows(); break;
            case cCopyTo: case cMoveTo: BringTo(command == cMoveTo); break;
            case cEmptyBin: SHEmptyRecycleBinW(m_window, nullptr, 0); break;
            case cMore: MoreMenu(); break;
        }
    }
    void SetView(int view) {
        if (view == m_view) {
            return;
        }
        const std::vector<std::wstring> chosen = ChosenPaths();
        const std::wstring at = m_searching ? m_searchRoot : Folder();
        m_view = view;
        SaveOptions();
        BuildMenu();
        if (!m_searching) {
            CutPanes(0);
            m_chooseNext = chosen;
            Go(at, false);
            ChoiceChanged();  // A chosen folder gets its column.
        }
        m_revealFocus = true;
        Invalidate();
    }
    void SetIconSize(int size) {
        m_iconSize = std::clamp(size, 32, 192);
        SaveOptions();
        m_revealFocus = true;
        Invalidate();
    }
    void SortBy_(int by, bool flip) {
        if ((int)m_sort == by) {
            m_down = flip ? !m_down : m_down;
        } else {
            m_sort = (SortBy)by;
            m_down = by == 1 || by == 3;  // The newest and the largest first.
        }
        if (IsGrouped(Folder())) {
            SetGrouped(Folder(), false);
            return;
        }
        SortAgain();
    }

    struct Item {
        int id;
        PCWSTR text, hint;
    };
    static std::vector<std::pair<PCWSTR, std::vector<Item>>> Groups() {
        return {
            {T(L"Plik"),
             {{cNewWindow, T(L"Nowe okno"), L"Ctrl+N"}, {cNewFolder, T(L"Nowy folder"), L"Ctrl+Shift+N"}, {0, L"", L""}, {cOpen, T(L"Otwórz"), L"Enter"},
              {cLook, T(L"Szybki podgląd"), T(L"Spacja")}, {cRename, T(L"Zmień nazwę"), L"F2"}, {cDelete, T(L"Przenieś do kosza"), L"Del"},
              {cProperties, T(L"Właściwości"), L"Alt+Enter"}, {0, L"", L""}, {cClose, T(L"Zamknij okno"), L"Ctrl+W"}}},
            {T(L"Edycja"),
             {{cUndo, T(L"Cofnij"), L"Ctrl+Z"}, {0, L"", L""}, {cCut, T(L"Wytnij"), L"Ctrl+X"}, {cCopy, T(L"Kopiuj"), L"Ctrl+C"}, {cPaste, T(L"Wklej"), L"Ctrl+V"},
              {cPath, T(L"Kopiuj ścieżkę"), L"Ctrl+Shift+C"}, {cAll, T(L"Zaznacz wszystko"), L"Ctrl+A"}, {0, L"", L""}, {cFind, T(L"Znajdź..."), L"Ctrl+F"}}},
            {T(L"Widok"),
             {{cIcons, T(L"Ikony"), L"Ctrl+1"}, {cList, T(L"Lista"), L"Ctrl+2"}, {cColumns, T(L"Kolumny"), L"Ctrl+3"}, {0, L"", L""},
              {cGroup, T(L"Ostatnio dodane u góry"), L""}, {cSortName, T(L"Według nazwy"), L""}, {cSortTime, T(L"Według daty"), L""}, {cSortType, T(L"Według rodzaju"), L""},
              {cSortSize, T(L"Według rozmiaru"), L""}, {cDown, T(L"Odwrotnie"), L""}, {0, L"", L""}, {cBigger, T(L"Większe ikony"), L"Ctrl++"},
              {cSmaller, T(L"Mniejsze ikony"), L"Ctrl+-"}, {0, L"", L""}, {cSide, T(L"Panel boczny"), L"Ctrl+B"},
              {cHidden, T(L"Ukryte pliki"), L"Ctrl+H"}, {cReload, T(L"Odśwież"), L"F5"}}},
            {T(L"Idź"),
             {{cBack, T(L"Wstecz"), L"Alt+←"}, {cForward, T(L"Dalej"), L"Alt+→"}, {cUp, T(L"Wyżej"), L"Alt+↑"}, {0, L"", L""},
              {cAddress, T(L"Wpisz adres..."), L"Ctrl+L"}, {cTerminal, T(L"Terminal w tym folderze"), L""}, {cBin, T(L"Kosz"), L""}}},
        };
    }
    bool Checked(int id) const {
        const bool grouped = !m_panes.empty() && IsGrouped(Folder());
        return id == cIcons + m_view || (id == cGroup && grouped) || (id == cSortName + (int)m_sort && !grouped) || (id == cDown && m_down) || (id == cHidden && m_hidden) || (id == cSide && m_side);
    }
    bool Enabled(int id) const {
        const size_t n = (size_t)std::count(Active().chosen.begin(), Active().chosen.end(), (char)1);
        const bool home = !files::IsReal(Folder()), bin = Folder() == files::kBin;
        if (bin && (id == cOpen || id == cCut || id == cCopy || id == cLook || id == cRename)) {
            return false;
        }
        if (bin && id == cDelete) {
            return n > 0;
        }
        switch (id) {
            case cOpen: return n > 0;
            case cCut: case cDelete: return n > 0 && !home;
            case cCopy: return n > 0;
            case cLook: case cRename: return n == 1 && !(home && id == cRename);
            case cPaste: return CanWrite() && CanPaste();
            case cNewFolder: return CanWrite();
            case cUndo: return !m_undo.empty();
            case cBack: return m_at > 0;
            case cForward: return m_at + 1 < (int)m_history.size();
            case cUp: return !home;
        }
        return true;
    }
    void BuildMenu() {
        HMENU menu = CreateMenu();
        for (auto& [title, items] : Groups()) {
            HMENU sub = CreatePopupMenu();
            for (auto& item : items) {
                if (item.id) {
                    const std::wstring text = item.hint[0] ? std::wstring(item.text) + L"\t" + item.hint : item.text;
                    AppendMenuW(sub, MF_STRING | (Checked(item.id) ? MF_CHECKED : 0), item.id, text.c_str());
                } else {
                    AppendMenuW(sub, MF_SEPARATOR, 0, nullptr);
                }
            }
            AppendMenuW(menu, MF_POPUP, (UINT_PTR)sub, title);
        }
        SetPropW(m_window, kMenuProperty, menu);
        if (m_menuHandle) {
            DestroyMenu(m_menuHandle);
        }
        m_menuHandle = menu;
    }
    MenuEntry EntryOf(int id, PCWSTR text, PCWSTR hint = L"") {
        MenuEntry e;
        e.text = text;
        e.hint = hint;
        e.checked = Checked(id);
        e.enabled = Enabled(id);
        e.action = [this, id] { Do(id); };
        return e;
    }
    MenuEntries EntriesOf(const std::vector<Item>& items) {
        MenuEntries entries;
        for (auto& item : items) {
            entries.push_back(item.id ? EntryOf(item.id, item.text, item.hint) : MenuEntry::Line());
        }
        return entries;
    }
    MenuEntries MainMenu() {
        MenuEntries entries;
        if (m_pick) {
            entries.push_back(EntryOf(cWindows, T(L"Pokaż okno Windows")));
            entries.push_back(MenuEntry::Line());
        }
        for (auto& [title, items] : Groups()) {
            MenuEntry e;
            e.text = title;
            auto list = items;
            e.children = [this, list] { return EntriesOf(list); };
            entries.push_back(e);
        }
        return entries;
    }
    MenuEntries ContextMenu() {
        const std::vector<FileEntry> chosen = Chosen();
        MenuEntries m;
        if (Folder() == files::kBin) {
            if (!chosen.empty()) {
                m.push_back(EntryOf(cPutBack, T(L"Przywróć")));
                m.push_back(EntryOf(cDelete, T(L"Usuń na zawsze..."), L"Del"));
                m.push_back(MenuEntry::Line());
            }
            m.push_back(EntryOf(cEmptyBin, T(L"Opróżnij kosz...")));
            return m;
        }
        if (chosen.empty()) {
            m.push_back(EntryOf(cNewFolder, T(L"Nowy folder"), L"Ctrl+Shift+N"));
            m.push_back(EntryOf(cPaste, T(L"Wklej"), L"Ctrl+V"));
            m.push_back(EntryOf(cUndo, T(L"Cofnij"), L"Ctrl+Z"));
            m.push_back(MenuEntry::Line());
            MenuEntry view;
            view.text = T(L"Widok");
            view.children = [this] { return EntriesOf(Groups()[2].second); };
            m.push_back(view);
            m.push_back(EntryOf(cReload, T(L"Odśwież"), L"F5"));
            m.push_back(MenuEntry::Line());
            m.push_back(EntryOf(cTerminal, T(L"Terminal w tym folderze")));
            if (files::IsReal(Folder())) {
                m.push_back(EntryOf(cPin, IsPinned(Folder()) ? T(L"Usuń z panelu bocznego") : T(L"Dodaj do panelu bocznego")));
                m.push_back(EntryOf(cProperties, T(L"Właściwości"), L"Alt+Enter"));
            }
        } else {
            m.push_back(EntryOf(cOpen, T(L"Otwórz"), L"Enter"));
            if (chosen.size() == 1 && chosen[0].folder) {
                MenuEntry window;
                window.text = T(L"Otwórz w nowym oknie");
                window.action = [path = chosen[0].path] { OpenFilesWindow(path); };
                m.push_back(window);
            }
            if (m_searching && chosen.size() == 1) {
                MenuEntry where;
                where.text = T(L"Pokaż w folderze");
                where.action = [this, path = chosen[0].path] { Go(files::ParentOf(path), true, path); };
                m.push_back(where);
            }
            m.push_back(EntryOf(cLook, T(L"Szybki podgląd"), T(L"Spacja")));
            m.push_back(MenuEntry::Line());
            m.push_back(EntryOf(cCut, T(L"Wytnij"), L"Ctrl+X"));
            m.push_back(EntryOf(cCopy, T(L"Kopiuj"), L"Ctrl+C"));
            if (chosen.size() == 1 && chosen[0].folder && CanPaste()) {
                MenuEntry paste;
                paste.text = T(L"Wklej do tego folderu");
                paste.action = [this, path = chosen[0].path] { Paste(path); };
                m.push_back(paste);
            }
            if (!m_pick) {
                m.push_back(EntryOf(cCopyTo, T(L"Kopiuj do...")));
                m.push_back(EntryOf(cMoveTo, T(L"Przenieś do...")));
            }
            m.push_back(EntryOf(cPath, T(L"Kopiuj ścieżkę"), L"Ctrl+Shift+C"));
            if (!m_pick && files::IsReal(chosen[0].path)) {
                std::vector<std::wstring> paths;
                for (auto& e : chosen) {
                    paths.push_back(e.path);
                }
                MenuEntry pack;
                if (std::all_of(chosen.begin(), chosen.end(), [](const FileEntry& e) { return !e.folder && archives::Is(e.name); })) {
                    pack.text = T(L"Rozpakuj");
                    pack.action = [this, paths] { Pack(paths, true); };
                    m.push_back(pack);
                }
                pack.text = T(L"Spakuj do ZIP");
                pack.action = [this, paths] { Pack(paths, false); };
                m.push_back(pack);
                pack.text = L"AirDrop...";
                pack.action = [paths] { airdrop::OpenWindow(paths); };
                m.push_back(pack);
            }
            m.push_back(MenuEntry::Line());
            m.push_back(EntryOf(cRename, T(L"Zmień nazwę"), L"F2"));
            m.push_back(EntryOf(cDelete, T(L"Przenieś do kosza"), L"Del"));
            m.push_back(MenuEntry::Line());
            if (chosen.size() == 1 && chosen[0].folder) {
                m.push_back(EntryOf(cPin, IsPinned(chosen[0].path) ? T(L"Usuń z panelu bocznego") : T(L"Dodaj do panelu bocznego")));
                if (files::IsReal(chosen[0].path) && !m_pick) {
                    const bool there = dock_folders::Has(chosen[0].path);
                    MenuEntry dock;
                    dock.text = there ? T(L"Usuń z doku") : T(L"Dodaj do doku");
                    dock.action = [path = chosen[0].path, there] { there ? dock_folders::Remove(path) : dock_folders::Add(path); };
                    m.push_back(dock);
                }
            }
            m.push_back(EntryOf(cProperties, T(L"Właściwości"), L"Alt+Enter"));
        }
        if (files::IsReal(Folder()) || !chosen.empty()) {
            m.push_back(EntryOf(cMore, T(L"Więcej opcji...")));
        }
        return m;
    }

    // Said for a moment where the number of files is.
    void Note(const std::wstring& text) {
        m_note = text;
        m_noteUntil = Seconds() + 3;
        m_statusOld = true;
        Invalidate(false);
    }

    // ---- As the window in which an app lets one choose ----

    struct Picking {
        dialogs::SystemDialog dialog;
        std::vector<std::wstring> patterns;
        bool pretend = false;  // For tests, without another app.
        ULONGLONG acceptedAt = 0;
        bool away = false;  // With its app, which was minimized.
        int unseen = 0;

        bool Takes(const std::wstring& name) const {
            return dialog.mode != dialogs::SystemDialog::Folder &&
                   (patterns.empty() || std::any_of(patterns.begin(), patterns.end(), [&](auto& p) { return PathMatchSpecW(name.c_str(), p.c_str()); }));
        }
        void TypeChanged() { patterns = dialog.choices.empty() ? std::vector<std::wstring>() : dialogs::PatternsOf(dialog.choices[0].items[std::max(0, dialog.choices[0].chosen)]); }
    };

    bool CanPick() const {
        const std::vector<FileEntry> chosen = Chosen();
        const bool file = std::any_of(chosen.begin(), chosen.end(), [](auto& e) { return !e.folder; });
        switch (m_pick->dialog.mode) {
            case dialogs::SystemDialog::Save: return m_name.text.find_first_not_of(L' ') != std::wstring::npos && files::IsReal(Folder());
            case dialogs::SystemDialog::Folder: return files::IsReal(Folder()) || chosen.size() == 1;
            default: return file;
        }
    }
    void Pick() {
        if (!CanPick() || m_pick->acceptedAt) {
            return;
        }
        std::wstring text;
        const std::vector<FileEntry> chosen = Chosen();
        if (m_pick->dialog.mode == dialogs::SystemDialog::Save) {
            const bool full = m_name.text.size() > 2 && (m_name.text[1] == L':' || m_name.text.starts_with(L"\\\\"));
            text = full ? m_name.text : files::Join(Folder(), m_name.text);
        } else if (m_pick->dialog.mode == dialogs::SystemDialog::Folder) {
            text = chosen.size() == 1 && chosen[0].folder ? chosen[0].path : Folder();
        } else {
            for (auto& e : chosen) {
                if (!e.folder) {
                    text += chosen.size() == 1 ? e.path : (text.empty() ? L"\"" : L" \"") + e.path + L"\"";
                }
            }
        }
        if (m_pick->pretend) {
            Log(L"Picked: " + text);
            DestroyWindow(m_window);
            return;
        }
        m_pick->acceptedAt = GetTickCount64();
        m_pick->dialog.Accept(text);
        ShowWindow(m_window, SW_HIDE);
    }
    // Something ours can't do.
    void LeaveToWindows() {
        SetPropW(m_pick->dialog.window, dialogs::kLeave, (HANDLE)1);
        dialogs::Unhide(m_pick->dialog.window);
        SetForegroundWindow(m_pick->dialog.window);
        m_left = true;
        PostMessageW(m_window, WM_CLOSE, 0, 0);
    }

    std::unique_ptr<Picking> m_pick;
    TextField m_name;
    bool m_left = false;

    std::vector<std::pair<std::wstring, bool>> m_grouped;
    std::wstring m_downloads;

    std::wstring m_note;
    double m_noteUntil = 0;
    // To be done when it's drawn the next time.
    bool m_statusOld = true, m_revealFocus = false, m_revealPane = false;

    std::vector<std::unique_ptr<Pane>> m_panes;
    int m_active = 0;
    int m_view = kIcons, m_iconSize = 64;
    SortBy m_sort = SortBy::Name;
    bool m_down = false, m_hidden = false, m_side = true;
    std::wstring m_last;
    std::vector<std::wstring> m_pinned;
    std::string m_savedOptions, m_savedList;

    std::vector<PlaceItem> m_places;
    int m_firstDrive = 0;
    std::vector<std::wstring> m_history;
    int m_at = -1;

    std::deque<FileJob> m_undo;
    int m_jobs = 0;
    std::vector<std::wstring> m_chooseNext;
    bool m_renameNext = false, m_wantRename = false, m_reloadLater = false;
    std::set<std::wstring> m_cut;
    DWORD m_cutNumber = 0;

    int m_edit = eNone;
    TextField m_field, m_search;
    FileEntry m_renamed;
    bool m_blink = true;
    std::shared_ptr<Hunt> m_hunt;
    bool m_searching = false;
    std::wstring m_searchRoot;

    Preview m_preview;
    Thumbs m_thumbs;
    HMENU m_menuHandle = nullptr;
};
