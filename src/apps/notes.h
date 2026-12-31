// Furtheris's notepad: tabs, any text file, and nothing gets lost.
#pragma once
#include <commdlg.h>
#include <shobjidl.h>

#include "../shell/apps.h"
#include "app_window.h"
#include "encoding.h"
#include "hit_test.h"
#include "text_doc.h"

inline constexpr WCHAR kNotesClass[] = L"FurtherisNotes";

class Notes : public AppWindow {
   public:
    bool Start(const std::vector<std::wstring>& files) {
        if (!Create(kNotesClass, T(L"Notatnik"), 900, 640, L"Furtheris.Notes")) {
            return false;
        }
        LoadOptions();
        RestoreSession();
        for (auto& file : files) {
            OpenFile(file);
        }
        if (m_tabs.empty()) {
            NewTab();
        }
        BuildMenu();
        Resized();
        SetTimer(m_window, kBlink, 530, nullptr);
        SetTimer(m_window, kKeep, 4000, nullptr);
        return true;
    }

    // Started once more, while there's a window already.
    void Again(const std::vector<std::wstring>& files) {
        for (auto& file : files) {
            OpenFile(file);
        }
        if (files.empty()) {
            NewTab();
        }
        if (IsIconic(m_window)) {
            ShowWindow(m_window, SW_RESTORE);
        }
        SetForegroundWindow(m_window);
    }

   private:
    static constexpr UINT_PTR kBlink = 1, kKeep = 2, kScrollDrag = 3;
    enum Edit { kOther, kTyping, kDeleting };

    struct LineView {
        ComPtr<IDWriteTextLayout> layout;
        float height = 0;  // 0 = not known yet.
    };
    struct Tab {
        TextDoc doc;
        TextFormat format;
        std::wstring path, name;
        long long saved = 0;      // State of the text in the file.
        bool recovered = false;   // Has text that was never in a file.
        FILETIME time{};
        TextPos caret, anchor;
        float wantedX = -1;       // Where up and down try to stay.
        Spring scroll;
        float scrollTo = 0, sideways = 0;
        std::vector<LineView> views;
        bool Dirty() const { return recovered || doc.State() != saved; }
    };

    Tab& Now() { return *m_tabs[m_current]; }
    const Tab& Now() const { return *m_tabs[m_current]; }

    // ---- Files ----

    void NewTab() {
        auto tab = std::make_unique<Tab>();
        int number = 1;
        while (std::any_of(m_tabs.begin(), m_tabs.end(), [&](auto& t) { return t->path.empty() && t->name == Untitled(number); })) {
            number++;
        }
        tab->name = Untitled(number);
        tab->saved = tab->doc.State();
        tab->views.resize(1);
        m_tabs.push_back(std::move(tab));
        Select((int)m_tabs.size() - 1);
    }
    static std::wstring Untitled(int number) { return number == 1 ? T(L"Bez tytułu") : Format(T(L"Bez tytułu %d"), number); }

    static FILETIME TimeOf(const std::wstring& path) {
        WIN32_FILE_ATTRIBUTE_DATA data{};
        GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data);
        return data.ftLastWriteTime;
    }

    bool Load(Tab& tab, const std::wstring& path) {
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) || (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            return false;
        }
        if (data.nFileSizeHigh || data.nFileSizeLow > kBiggest) {
            Say(T(L"Plik jest za duży dla Notatnika.\nNajwiększy, jaki otworzy, ma 128 MB."));
            return false;
        }
        const std::string bytes = ReadFileText(path, kBiggest);
        if (bytes.size() != data.nFileSizeLow) {
            Say(T(L"Nie udało się odczytać pliku:\n") + path);
            return false;
        }
        std::wstring text = DecodeText(bytes, tab.format);
        tab.doc.SetText(text);
        tab.saved = tab.doc.State();
        tab.recovered = false;
        tab.path = path;
        tab.name = path.substr(path.find_last_of(L"\\/") + 1);
        tab.time = data.ftLastWriteTime;
        tab.views.assign(tab.doc.Count(), {});
        tab.caret = tab.doc.Clamp(tab.caret);
        tab.anchor = tab.caret;
        return true;
    }

    void OpenFile(const std::wstring& name) {
        WCHAR full[1024] = L"";
        GetFullPathNameW(name.c_str(), ARRAYSIZE(full), full, nullptr);
        const std::wstring path = full;
        for (int i = 0; i < (int)m_tabs.size(); i++) {
            if (lstrcmpiW(m_tabs[i]->path.c_str(), path.c_str()) == 0) {
                Select(i);
                return;
            }
        }
        auto tab = std::make_unique<Tab>();
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
            Say(T(L"Nie ma takiego pliku:\n") + path);
            return;
        }
        if (!Load(*tab, path)) {
            return;
        }
        // An empty new tab isn't needed anymore.
        if (m_tabs.size() == 1 && m_tabs[0]->path.empty() && !m_tabs[0]->Dirty()) {
            m_tabs.clear();
        }
        m_tabs.push_back(std::move(tab));
        Select((int)m_tabs.size() - 1);
    }

    bool Save(int index, bool as) {
        Tab& tab = *m_tabs[index];
        std::wstring path = tab.path;
        if (path.empty() || as) {
            path = AskWhere(tab);
            if (path.empty()) {
                return false;
            }
        }
        bool lossy = false;
        const std::wstring text = tab.doc.Text(tab.format.EolText());
        std::string bytes = EncodeText(text, tab.format.encoding, lossy);
        if (lossy) {
            if (MessageBoxW(m_window,
                            T(L"Tekst ma znaki, których nie da się zapisać w kodowaniu ANSI.\n\nZapisać plik jako UTF-8?"),
                            T(L"Notatnik"), MB_OKCANCEL | MB_ICONQUESTION) != IDOK) {
                return false;
            }
            tab.format.encoding = TextFormat::Utf8Plain;
            bytes = EncodeText(text, tab.format.encoding, lossy);
        }
        std::wstring error;
        if (!SaveBytes(path, bytes, error)) {
            Say(T(L"Nie udało się zapisać pliku:\n") + path + L"\n\n" + error);
            return false;
        }
        tab.path = path;
        tab.name = path.substr(path.find_last_of(L"\\/") + 1);
        tab.saved = tab.doc.State();
        tab.recovered = false;
        tab.time = TimeOf(path);
        tab.doc.Break();
        SaveSession();
        TitleChanged();
        SHAddToRecentDocs(SHARD_PATHW, path.c_str());
        return true;
    }

    std::wstring AskWhere(const Tab& tab) {
        ComPtr<IFileSaveDialog> dialog;
        if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
            return L"";
        }
        static const COMDLG_FILTERSPEC types[] = {{T(L"Pliki tekstowe"), L"*.txt"}, {T(L"Wszystkie pliki"), L"*.*"}};
        dialog->SetFileTypes(2, types);
        const bool plain = tab.path.empty() || Lower(tab.name).ends_with(L".txt");
        dialog->SetFileTypeIndex(plain ? 1 : 2);
        if (plain) {
            dialog->SetDefaultExtension(L"txt");
        }
        dialog->SetFileName(tab.path.empty() ? (tab.name + L".txt").c_str() : tab.name.c_str());
        return Result(dialog.Get());
    }

    template <class Dialog>
    std::wstring Result(Dialog* dialog) {
        ComPtr<IShellItem> item;
        PWSTR path = nullptr;
        std::wstring result;
        const DuringDialog alive;
        if (SUCCEEDED(dialog->Show(m_window)) && SUCCEEDED(dialog->GetResult(&item)) &&
            SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            result = path;
            CoTaskMemFree(path);
        }
        return result;
    }

    void AskAndOpen() {
        ComPtr<IFileOpenDialog> dialog;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
            return;
        }
        static const COMDLG_FILTERSPEC types[] = {{T(L"Wszystkie pliki"), L"*.*"}, {T(L"Pliki tekstowe"), L"*.txt"}};
        dialog->SetFileTypes(2, types);
        const std::wstring path = Result(dialog.Get());
        if (!path.empty()) {
            OpenFile(path);
        }
    }

    void Say(const std::wstring& text) { MessageBoxW(m_window, text.c_str(), T(L"Notatnik"), MB_ICONWARNING); }

    // False if it should stay open after all.
    bool CloseTab(int index) {
        Tab& tab = *m_tabs[index];
        const bool empty = tab.path.empty() && tab.doc.Count() == 1 && tab.doc.Line(0).empty();
        if (tab.Dirty() && !empty) {
            Select(index);
            Draw_();
            const int answer = MessageBoxW(m_window, (T(L"Zapisać zmiany w „") + tab.name + L"”?").c_str(), T(L"Notatnik"),
                                           MB_YESNOCANCEL | MB_ICONQUESTION);
            if (answer == IDCANCEL || (answer == IDYES && !Save(index, false))) {
                return false;
            }
        }
        m_tabs.erase(m_tabs.begin() + index);
        if (m_tabs.empty()) {
            SaveSession();
            DestroyWindow(m_window);
            return true;
        }
        Select(std::min(m_current > index ? m_current - 1 : m_current, (int)m_tabs.size() - 1));
        SaveSession();
        return true;
    }

    // Changed by another app in the meantime?
    void CheckFiles() {
        for (int i = 0; i < (int)m_tabs.size(); i++) {
            Tab& tab = *m_tabs[i];
            if (tab.path.empty()) {
                continue;
            }
            const FILETIME now = TimeOf(tab.path);
            if (!now.dwHighDateTime || CompareFileTime(&now, &tab.time) == 0) {
                continue;
            }
            tab.time = now;
            if (!tab.Dirty() ||
                MessageBoxW(m_window,
                            (T(L"Plik „") + tab.name + T(L"” został zmieniony przez inny program.\n\n") +
                             T(L"Wczytać go od nowa? Twoje niezapisane zmiany przepadną.")).c_str(),
                            T(L"Notatnik"), MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
                Load(tab, std::wstring(tab.path));
                Invalidate();
            }
        }
    }

    // ---- What's kept for the next time, also after a crash ----

    static std::wstring Folder() {
        const std::wstring folder = DataFolder() + L"\\notes";
        CreateDirectoryW(folder.c_str(), nullptr);
        return folder;
    }

    void SaveSession() {
        m_keep = false;
        std::string list = "current=" + std::to_string(m_current) + "\n";
        for (int i = 0; i < (int)m_tabs.size(); i++) {
            const Tab& tab = *m_tabs[i];
            const bool dirty = tab.Dirty();
            const std::wstring file = Folder() + Format(L"\\tab-%d.txt", i);
            if (dirty) {
                std::wstring error;
                SaveBytes(file, Utf8(tab.doc.Text(L"\n")), error);
            }
            list += Utf8(Format(L"%d\t%d\t%d\t%d\t%d\t", dirty, tab.format.encoding, tab.format.eol, tab.caret.line, tab.caret.col) +
                         tab.path + L"\t" + tab.name + Format(L"\t%llu", (unsigned long long)tab.time.dwHighDateTime << 32 | tab.time.dwLowDateTime)) +
                    "\n";
        }
        std::wstring error;
        SaveBytes(Folder() + L"\\session.txt", list, error);
        for (int i = 0; i < 200; i++) {
            const std::wstring file = Folder() + Format(L"\\tab-%d.txt", i);
            if (i >= (int)m_tabs.size() || !m_tabs[i]->Dirty()) {
                if (!DeleteFileW(file.c_str()) && i > (int)m_tabs.size() + 20) {
                    break;
                }
            }
        }
    }

    void RestoreSession() {
        const std::wstring list = Wide(ReadFileText(Folder() + L"\\session.txt"));
        int current = 0, index = 0, shown = 0;
        for (auto& line : TextDoc::Split(list)) {
            if (line.starts_with(L"current=")) {
                current = _wtoi(line.c_str() + 8);
                continue;
            }
            std::vector<std::wstring> parts(1);
            for (wchar_t c : line) {
                if (c == L'\t') {
                    parts.emplace_back();
                } else {
                    parts.back() += c;
                }
            }
            if (parts.size() < 7) {
                continue;
            }
            auto tab = std::make_unique<Tab>();
            const int number = index++;
            const std::wstring kept = Folder() + Format(L"\\tab-%d.txt", number);
            // Without what was kept it's the file again, and not an empty text that could be saved over it.
            const bool dirty = parts[0] == L"1" && (parts[5].empty() || GetFileAttributesW(kept.c_str()) != INVALID_FILE_ATTRIBUTES);
            if (!dirty) {
                if (parts[5].empty() || GetFileAttributesW(parts[5].c_str()) == INVALID_FILE_ATTRIBUTES || !Load(*tab, parts[5])) {
                    continue;
                }
            } else {
                tab->format.encoding = (TextFormat::Encoding)std::clamp(_wtoi(parts[1].c_str()), 0, 4);
                tab->format.eol = (TextFormat::Eol)std::clamp(_wtoi(parts[2].c_str()), 0, 2);
                tab->doc.SetText(Wide(ReadFileText(kept, kBiggest)));
                tab->saved = tab->doc.State();
                tab->recovered = true;
                tab->path = parts[5];
                tab->name = parts[6];
                // As it was then: if another app has changed the file since, it has to be asked about.
                const unsigned long long time = parts.size() > 7 ? _wcstoui64(parts[7].c_str(), nullptr, 10) : 0;
                tab->time = tab->path.empty() ? FILETIME{} : time ? FILETIME{(DWORD)time, (DWORD)(time >> 32)} : TimeOf(tab->path);
                tab->views.assign(tab->doc.Count(), {});
            }
            tab->caret = tab->anchor = tab->doc.Clamp({_wtoi(parts[3].c_str()), _wtoi(parts[4].c_str())});
            if (number == current) {
                shown = (int)m_tabs.size();  // Files that are gone don't count.
            }
            m_tabs.push_back(std::move(tab));
        }
        if (!m_tabs.empty()) {
            Select(std::clamp(shown, 0, (int)m_tabs.size() - 1));
            m_reveal = true;
        }
    }

    void LoadOptions() {
        const std::wstring file = Settings::Path();
        m_wrap = GetPrivateProfileIntW(L"notes", L"wrap", 1, file.c_str()) != 0;
        m_mono = GetPrivateProfileIntW(L"notes", L"mono", 1, file.c_str()) != 0;
        m_size = std::clamp((int)GetPrivateProfileIntW(L"notes", L"size", 15, file.c_str()), 8, 60);
    }
    void SaveOptions() {
        const std::wstring file = Settings::Path();
        WritePrivateProfileStringW(L"notes", L"wrap", m_wrap ? L"1" : L"0", file.c_str());
        WritePrivateProfileStringW(L"notes", L"mono", m_mono ? L"1" : L"0", file.c_str());
        WritePrivateProfileStringW(L"notes", L"size", Format(L"%d", m_size).c_str(), file.c_str());
    }

    void Select(int index) {
        m_current = index;
        Now().doc.Break();
        TitleChanged();
        m_blink = true;
        Invalidate();
    }

    void TitleChanged() {
        SetTitle((Now().Dirty() ? L"• " : L"") + Now().name + L" - " + T(L"Notatnik"));
        Invalidate(false);
    }

    // ---- Where text is ----

    float TextSize() const { return m_size * m_scale; }
    float LineHeight() const { return std::round(TextSize() * 1.42f); }
    float Top() const { return 68 * m_scale + (m_find ? 48 * m_scale : 0) + (m_find && m_replace ? 40 * m_scale : 0); }
    float Left() const { return 26 * m_scale; }
    float Bottom() const { return Height() - 32 * m_scale; }
    float WrapWidth() const { return std::max(80.0f, Width() - Left() - 30 * m_scale); }

    LineView& View(int i) {
        Tab& tab = Now();
        LineView& view = tab.views[i];
        if (!view.layout) {
            const std::wstring& text = tab.doc.Line(i);
            IDWriteTextFormat* font = Ui::Font(TextSize(), false, Ui::Left, true, m_mono ? L"Consolas" : L"Segoe UI Variable Text");
            if (font && SUCCEEDED(Ui::DWrite()->CreateTextLayout(text.c_str(), (UINT32)text.size(), font, m_wrap ? WrapWidth() : 1e6f,
                                                                1e6f, &view.layout))) {
                view.layout->SetWordWrapping(m_wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
                view.layout->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, LineHeight(), LineHeight() * 0.76f);
                view.layout->SetIncrementalTabStop(TextSize() * 0.55f * 4);
                DWRITE_TEXT_METRICS metrics{};
                view.layout->GetMetrics(&metrics);
                view.height = std::max(1.0f, (float)metrics.lineCount) * LineHeight();
            } else {
                view.height = LineHeight();
            }
            m_layouts++;
        }
        return view;
    }
    float HeightOf(int i) const {
        const float h = Now().views[i].height;
        return h > 0 ? h : LineHeight();
    }
    float OffsetOf(int line) const {
        float y = 0;
        for (int i = 0; i < line; i++) {
            y += HeightOf(i);
        }
        return y;
    }
    float FullHeight() const { return OffsetOf(Now().doc.Count()); }
    float MaxScroll() const { return std::max(0.0f, FullHeight() - (Bottom() - Top()) + LineHeight()); }

    int LineAt(float y, float& top) const {
        top = 0;
        const int n = Now().doc.Count();
        for (int i = 0; i < n; i++) {
            const float h = HeightOf(i);
            if (y < top + h || i == n - 1) {
                return i;
            }
            top += h;
        }
        return n - 1;
    }

    TextPos PosAt(float x, float y) {
        float top;
        Tab& tab = Now();
        const int line = LineAt(y - Top() + tab.scroll.x, top);
        LineView& view = View(line);
        if (!view.layout) {
            return {line, 0};
        }
        return tab.doc.Clamp({line, hit::PositionAt(view.layout.Get(), x - Left() + tab.sideways, y - Top() + tab.scroll.x - top,
                                                    LineHeight())});
    }
    // Relative to the top of its line.
    void CaretPoint(TextPos p, float& x, float& y) {
        LineView& view = View(p.line);
        x = y = 0;
        if (view.layout) {
            hit::PointOf(view.layout.Get(), p.col, false, LineHeight(), x, y);
        }
    }

    // Where some characters of a line are, one box for each row.
    std::vector<D2D_RECT_F> RangeRects(IDWriteTextLayout* layout, int from, int to) const {
        std::vector<D2D_RECT_F> rects;
        UINT32 count = 0;
        layout->GetLineMetrics(nullptr, 0, &count);
        std::vector<DWRITE_LINE_METRICS> rows(count);
        if (!count || FAILED(layout->GetLineMetrics(rows.data(), count, &count))) {
            return rects;
        }
        int start = 0;
        for (UINT32 i = 0; i < count; i++) {
            const int end = start + (int)rows[i].length, a = std::max(from, start), b = std::min(to, end);
            if (a < b) {
                float x0 = 0, x1 = 0, y = 0;
                hit::PointOf(layout, a, false, LineHeight(), x0, y);
                hit::PointOf(layout, b - 1, true, LineHeight(), x1, y);
                rects.push_back({std::min(x0, x1), i * LineHeight(), std::max(x0, x1), (i + 1) * LineHeight()});
            }
            start = end;
        }
        return rects;
    }

    void Forget(Tab& tab) {
        for (auto& view : tab.views) {
            view = {};
        }
    }
    void Apply(const TextDoc::Change& change) {
        auto& views = Now().views;
        views.erase(views.begin() + change.line, views.begin() + change.line + change.removed);
        views.insert(views.begin() + change.line, change.added, LineView{});
    }

    void Resized() override {
        if (m_wrap || m_scale != m_layoutScale) {
            m_layoutScale = m_scale;
            for (auto& tab : m_tabs) {
                Forget(*tab);
            }
            m_reveal = true;
        }
        m_barTop = 10 * m_scale;
        m_barHeight = 40 * m_scale;
    }

    // ---- Editing ----

    void Ordered(TextPos& a, TextPos& b) const {
        a = std::min(Now().caret, Now().anchor);
        b = std::max(Now().caret, Now().anchor);
    }
    bool HasSelection() const { return Now().caret != Now().anchor; }

    void Insert(const std::wstring& text, int kind) {
        TextPos a, b;
        Ordered(a, b);
        ReplaceRange(a, b, text, kind);
    }
    void ReplaceRange(TextPos a, TextPos b, const std::wstring& text, int kind) {
        Tab& tab = Now();
        TextDoc::Change change;
        tab.caret = tab.anchor = tab.doc.Replace(a, b, text, kind, change);
        Apply(change);
        Edited();
    }
    void Edited() {
        Now().wantedX = -1;
        m_keep = m_reveal = m_blink = true;
        SetTimer(m_window, kBlink, 530, nullptr);
        TitleChanged();
        Invalidate();
    }
    void MoveTo(TextPos p, bool extend, bool keepX = false) {
        Tab& tab = Now();
        tab.caret = tab.doc.Clamp(p);
        if (!extend) {
            tab.anchor = tab.caret;
        }
        if (!keepX) {
            tab.wantedX = -1;
        }
        tab.doc.Break();
        m_reveal = m_blink = true;
        SetTimer(m_window, kBlink, 530, nullptr);
        Invalidate();
    }

    void MoveVertically(float by, bool extend) {
        Tab& tab = Now();
        float x, y;
        CaretPoint(tab.caret, x, y);
        if (tab.wantedX < 0) {
            tab.wantedX = x;
        }
        const float wanted = tab.wantedX;
        float target = OffsetOf(tab.caret.line) + y + LineHeight() / 2 + by, top;
        if (target < 0) {
            MoveTo({0, 0}, extend);
            return;
        }
        if (target >= FullHeight()) {
            MoveTo(tab.doc.End(), extend);
            return;
        }
        int line = LineAt(target, top);
        View(line);  // Its height may only be known now.
        const int col = tab.views[line].layout ? hit::PositionAt(tab.views[line].layout.Get(), wanted, target - top, LineHeight()) : 0;
        MoveTo({line, col}, extend, true);
        tab.wantedX = wanted;
    }

    void UndoRedo(bool redo) {
        Tab& tab = Now();
        TextPos caret = tab.caret;
        for (auto& change : redo ? tab.doc.Redo(caret) : tab.doc.Undo(caret)) {
            Apply(change);
        }
        tab.caret = tab.anchor = caret;
        Edited();
    }

    void Copy(bool cut) {
        TextPos a, b;
        Ordered(a, b);
        if (a != b && SetClipboardText(m_window, Now().doc.Text(a, b, L"\n")) && cut) {
            Insert(L"", kOther);
        }
    }

    // ---- Finding ----

    void ShowFind(bool replace) {
        TextPos a, b;
        Ordered(a, b);
        if (a != b && a.line == b.line) {
            m_what.Set(Now().doc.Text(a, b, L"\n"));
        }
        m_find = true;
        m_replace = replace;
        m_field = 1;
        m_what.placeholder = T(L"Znajdź");
        m_with.placeholder = T(L"Zamień na");
        m_what.SelectAll();
        Invalidate();
    }
    void HideFind() {
        m_find = false;
        m_field = 0;
        Invalidate();
    }
    bool FindNext(bool forward, bool fromStart = false) {
        Tab& tab = Now();
        TextPos a, b, from;
        Ordered(a, b);
        from = forward ? (fromStart ? a : b) : a;
        m_notFound = !m_what.text.empty() && !tab.doc.Find(m_what.text, from, forward, m_matchCase, a, b);
        if (!m_notFound && !m_what.text.empty()) {
            tab.anchor = a;
            tab.caret = b;
            m_reveal = true;
        }
        Invalidate();
        return !m_notFound;
    }
    void ReplaceOne() {
        TextPos a, b;
        Ordered(a, b);
        const std::wstring chosen = a.line == b.line ? Now().doc.Text(a, b, L"\n") : L"";
        if (!chosen.empty() && (m_matchCase ? chosen == m_what.text : TextDoc::Fold(chosen) == TextDoc::Fold(m_what.text))) {
            ReplaceRange(a, b, m_with.text, kOther);
        }
        FindNext(true);
    }
    void ReplaceAll() {
        Tab& tab = Now();
        if (m_what.text.empty()) {
            return;
        }
        int count = 0;
        tab.doc.BeginGroup();
        for (int i = 0; i < tab.doc.Count(); i++) {
            const std::vector<int> found = TextDoc::Matches(tab.doc.Line(i), m_what.text, m_matchCase);
            for (auto at = found.rbegin(); at != found.rend(); ++at) {
                TextDoc::Change change;
                tab.doc.Replace({i, *at}, {i, *at + (int)m_what.text.size()}, m_with.text, kOther, change);
                Apply(change);
                count++;
            }
        }
        if (count) {
            tab.doc.EndGroup();
            tab.caret = tab.anchor = tab.doc.Clamp(tab.caret);
            Edited();
        }
        m_note = count ? Format(T(L"Zamieniono: %d"), count) : T(L"Nie znaleziono");
        m_noteUntil = Seconds() + 3;
        Invalidate();
    }

    // ---- Commands ----

    enum Command {
        cNew = 100, cOpen, cSave, cSaveAs, cPrint, cClose, cUndo, cRedo, cCut, cCopy, cPaste, cAll, cFind, cReplace, cNext, cDate,
        cWrap, cMono, cBigger, cSmaller, cNormal, cEncoding = 200, cEol = 210,
    };

    void Do(int command) {
        Tab& tab = Now();
        switch (command) {
            case cNew: NewTab(); break;
            case cOpen: AskAndOpen(); break;
            case cSave: Save(m_current, false); break;
            case cSaveAs: Save(m_current, true); break;
            case cPrint: Print(); break;
            case cClose: CloseTab(m_current); return;
            case cUndo: UndoRedo(false); break;
            case cRedo: UndoRedo(true); break;
            case cCut: Copy(true); break;
            case cCopy: Copy(false); break;
            case cPaste: {
                const std::wstring text = GetClipboardText(m_window);
                if (!text.empty()) {
                    Insert(text, kOther);
                }
                break;
            }
            case cAll:
                tab.anchor = {0, 0};
                tab.caret = tab.doc.End();
                Invalidate();
                break;
            case cFind: ShowFind(false); break;
            case cReplace: ShowFind(true); break;
            case cNext: m_find ? (void)FindNext(true) : ShowFind(false); break;
            case cDate: {
                SYSTEMTIME t;
                WCHAR date[64] = L"", time[32] = L"";
                GetLocalTime(&t);
                GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &t, nullptr, time, ARRAYSIZE(time));
                GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &t, nullptr, date, ARRAYSIZE(date), nullptr);
                Insert(std::wstring(time) + L" " + date, kOther);
                break;
            }
            case cWrap: m_wrap = !m_wrap; tab.sideways = 0; Restyle(); break;
            case cMono: m_mono = !m_mono; Restyle(); break;
            case cBigger: m_size = std::min(60, m_size + 1); Restyle(); break;
            case cSmaller: m_size = std::max(8, m_size - 1); Restyle(); break;
            case cNormal: m_size = 15; Restyle(); break;
            default:
                if (command >= cEncoding && command < cEncoding + 5) {
                    tab.format.encoding = (TextFormat::Encoding)(command - cEncoding);
                    tab.recovered = true;  // The file has to be written again.
                    TitleChanged();
                } else if (command >= cEol && command < cEol + 2) {
                    tab.format.eol = (TextFormat::Eol)(command - cEol);
                    tab.recovered = true;
                    TitleChanged();
                }
        }
    }

    void Restyle() {
        SaveOptions();
        for (auto& tab : m_tabs) {
            Forget(*tab);
        }
        m_reveal = true;
        BuildMenu();
        Invalidate();
    }

    struct Item {
        int id;
        PCWSTR text, hint;
    };
    // For our own menu, and for the menu bar at the top of the screen.
    static std::vector<std::pair<PCWSTR, std::vector<Item>>> Groups() {
        return {
            {T(L"Plik"),
             {{cNew, T(L"Nowa karta"), L"Ctrl+N"}, {cOpen, T(L"Otwórz..."), L"Ctrl+O"}, {0, L"", L""}, {cSave, T(L"Zapisz"), L"Ctrl+S"},
              {cSaveAs, T(L"Zapisz jako..."), L"Ctrl+Shift+S"}, {0, L"", L""}, {cPrint, T(L"Drukuj..."), L"Ctrl+P"},
              {cClose, T(L"Zamknij kartę"), L"Ctrl+W"}}},
            {T(L"Edycja"),
             {{cUndo, T(L"Cofnij"), L"Ctrl+Z"}, {cRedo, T(L"Ponów"), L"Ctrl+Y"}, {0, L"", L""}, {cCut, T(L"Wytnij"), L"Ctrl+X"},
              {cCopy, T(L"Kopiuj"), L"Ctrl+C"}, {cPaste, T(L"Wklej"), L"Ctrl+V"}, {cAll, T(L"Zaznacz wszystko"), L"Ctrl+A"}, {0, L"", L""},
              {cFind, T(L"Znajdź..."), L"Ctrl+F"}, {cReplace, T(L"Zamień..."), L"Ctrl+H"}, {0, L"", L""}, {cDate, T(L"Data i godzina"), L"F5"}}},
            {T(L"Widok"),
             {{cWrap, T(L"Zawijaj wiersze"), L"Alt+Z"}, {cMono, T(L"Stała szerokość liter"), L""}, {0, L"", L""},
              {cBigger, T(L"Większy tekst"), L"Ctrl++"}, {cSmaller, T(L"Mniejszy tekst"), L"Ctrl+-"}, {cNormal, T(L"Zwykły rozmiar"), L"Ctrl+0"}}},
        };
    }
    bool Checked(int id) const { return (id == cWrap && m_wrap) || (id == cMono && m_mono); }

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

    MenuEntries EntriesOf(const std::vector<Item>& items) {
        MenuEntries entries;
        for (auto& item : items) {
            if (!item.id) {
                entries.push_back(MenuEntry::Line());
                continue;
            }
            MenuEntry e;
            e.text = item.text;
            e.hint = item.hint;
            e.checked = Checked(item.id);
            const int id = item.id;
            e.enabled = id == cUndo ? Now().doc.CanUndo() : id == cRedo ? Now().doc.CanRedo() : id == cCut || id == cCopy ? HasSelection() : true;
            e.action = [this, id] { Do(id); };
            entries.push_back(e);
        }
        return entries;
    }
    MenuEntries MainMenu() {
        MenuEntries entries;
        for (auto& [title, items] : Groups()) {
            MenuEntry e;
            e.text = title;
            auto list = items;
            e.children = [this, list] { return EntriesOf(list); };
            entries.push_back(e);
        }
        entries.push_back(MenuEntry::Line());
        MenuEntry standard;
        standard.text = T(L"Otwieraj pliki .txt w Furtheris...");
        standard.action = [this] { OfferAsDefault(); };
        entries.push_back(standard);
        return entries;
    }

    // Adds us to the apps that Windows offers. It only lets the user choose.
    void OfferAsDefault() {
        WCHAR path[MAX_PATH];
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        auto set = [](const std::wstring& key, PCWSTR name, const std::wstring& value) {
            RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_SZ, value.c_str(), (DWORD)(value.size() + 1) * sizeof(WCHAR));
        };
        set(L"Software\\Classes\\Furtheris.Text", nullptr, T(L"Dokument tekstowy"));
        set(L"Software\\Classes\\Furtheris.Text\\shell\\open\\command", nullptr, L"\"" + std::wstring(path) + L"\" --notes \"%1\"");
        set(L"Software\\Furtheris\\Capabilities", L"ApplicationName", L"Furtheris");
        set(L"Software\\Furtheris\\Capabilities", L"ApplicationDescription", T(L"Notatnik Furtheris"));
        for (PCWSTR type : {L".txt", L".log", L".md", L".ini"}) {
            set(L"Software\\Furtheris\\Capabilities\\FileAssociations", type, L"Furtheris.Text");
        }
        set(L"Software\\RegisteredApplications", L"Furtheris", L"Software\\Furtheris\\Capabilities");
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
        ShellExecuteW(m_window, nullptr, L"ms-settings:defaultapps?registeredAppUser=Furtheris", nullptr, nullptr, SW_SHOWNORMAL);
    }

    void Print() {
        PRINTDLGEXW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = m_window;
        dialog.Flags = PD_RETURNDC | PD_NOPAGENUMS | PD_NOSELECTION | PD_NOCURRENTPAGE | PD_USEDEVMODECOPIESANDCOLLATE;
        dialog.nStartPage = START_PAGE_GENERAL;
        if (PrintDlgExW(&dialog) != S_OK || dialog.dwResultAction != PD_RESULT_PRINT || !dialog.hDC) {
            return;
        }
        HDC dc = dialog.hDC;
        const int dx = GetDeviceCaps(dc, LOGPIXELSX), dy = GetDeviceCaps(dc, LOGPIXELSY);
        const int left = dx * 3 / 4 - GetDeviceCaps(dc, PHYSICALOFFSETX), top = dy * 3 / 4 - GetDeviceCaps(dc, PHYSICALOFFSETY);
        const int right = GetDeviceCaps(dc, PHYSICALWIDTH) - dx * 3 / 4 - GetDeviceCaps(dc, PHYSICALOFFSETX);
        const int bottom = GetDeviceCaps(dc, PHYSICALHEIGHT) - dy * 3 / 4 - GetDeviceCaps(dc, PHYSICALOFFSETY);
        HFONT font = CreateFontW(-MulDiv(11, dy, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0,
                                 m_mono ? L"Consolas" : L"Segoe UI");
        HGDIOBJ old = SelectObject(dc, font);
        DOCINFOW info{};
        info.cbSize = sizeof(info);
        info.lpszDocName = Now().name.c_str();
        if (StartDocW(dc, &info) > 0) {
            StartPage(dc);
            int y = top;
            for (auto& line : Now().doc.Lines()) {
                const std::wstring text = line.empty() ? L" " : line;
                RECT r{left, 0, right, 0};
                const UINT flags = DT_WORDBREAK | DT_NOPREFIX | DT_EXPANDTABS;
                const int height = DrawTextW(dc, text.c_str(), (int)text.size(), &r, flags | DT_CALCRECT);
                if (y + height > bottom && y > top) {
                    EndPage(dc);
                    StartPage(dc);
                    SelectObject(dc, font);
                    y = top;
                }
                RECT at{left, y, right, y + height};
                DrawTextW(dc, text.c_str(), (int)text.size(), &at, flags);
                y += height;
            }
            EndPage(dc);
            EndDoc(dc);
        }
        SelectObject(dc, old);
        DeleteObject(font);
        DeleteDC(dc);
        if (dialog.hDevMode) GlobalFree(dialog.hDevMode);
        if (dialog.hDevNames) GlobalFree(dialog.hDevNames);
    }

    // ---- Drawing ----

    void PaintContent(Pen& pen, const Palette& c, float w, float h) override {
        Tab& tab = Now();
        const float top = Top();
        float y = top - tab.scroll.x;
        TextPos a, b;
        Ordered(a, b);
        const bool finding = m_find && !m_what.text.empty();
        const int n = tab.doc.Count();
        // Lines above the window are only skipped, never laid out.
        int i = 0;
        for (; i < n && y + HeightOf(i) < 0; i++) {
            y += HeightOf(i);
        }
        const float x = Left() - tab.sideways;
        for (; i < n && y < h; i++) {
            LineView& view = View(i);
            if (view.layout) {
                auto mark = [&](int from, int to, Color color, bool end) {
                    for (auto& r : RangeRects(view.layout.Get(), from, to)) {
                        pen.Fill({x + r.left, y + r.top, x + r.right, y + r.bottom}, 3 * m_scale, color);
                    }
                    if (end) {  // The end of the line is chosen too.
                        float ex, ey;
                        hit::PointOf(view.layout.Get(), to, false, LineHeight(), ex, ey);
                        pen.Fill({x + ex, y + ey, x + ex + TextSize() * 0.4f, y + ey + LineHeight()}, 3 * m_scale, color);
                    }
                };
                if (finding) {
                    for (int at : TextDoc::Matches(tab.doc.Line(i), m_what.text, m_matchCase)) {
                        mark(at, at + (int)m_what.text.size(), {0.98f, 0.78f, 0.22f, c.dark ? 0.32f : 0.45f}, false);
                    }
                }
                if (a != b && i >= a.line && i <= b.line) {
                    mark(i == a.line ? a.col : 0, i == b.line ? b.col : (int)tab.doc.Line(i).size(),
                         {c.accent.r, c.accent.g, c.accent.b, m_active ? 0.36f : 0.20f}, i < b.line);
                }
                pen.t->DrawTextLayout({x, y}, view.layout.Get(), pen.Ink(c.ink), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
                if (i == tab.caret.line && m_blink && m_active && m_field == 0) {
                    float cx, cy;
                    CaretPoint(tab.caret, cx, cy);
                    cx = std::round(x + cx);
                    pen.Fill({cx - 0.5f * m_scale, y + cy + LineHeight() * 0.08f, cx + 1.5f * m_scale, y + cy + LineHeight() * 0.94f},
                             m_scale, c.accent);
                }
            }
            y += HeightOf(i);
        }

        const float room = Bottom() - top, full = FullHeight() + LineHeight();
        if (full > room + LineHeight()) {
            const D2D_RECT_F bar = ScrollBar();
            pen.Fill(bar, 3 * m_scale, c.Ink(m_scrolling ? 0.45f : m_overBar ? 0.34f : 0.20f));
        }
        (void)w;
    }

    D2D_RECT_F ScrollBar() const {
        const float top = Top(), room = Bottom() - top, full = FullHeight() + LineHeight();
        const float size = std::max(30 * m_scale, room * room / std::max(full, room));
        const float at = MaxScroll() > 0 ? Now().scroll.x / MaxScroll() * (room - size) : 0;
        const float right = Width() - 6 * m_scale, wide = (m_overBar || m_scrolling ? 8 : 5) * m_scale;
        return {right - wide, top + at, right, top + at + size};
    }

    std::vector<GlassPanel> Panels(float w, float h) override {
        const float s = m_scale;
        std::vector<GlassPanel> panels;
        panels.push_back(GlassPanel::Flat(GlassPanel::Bar, {0, 0, w, 58 * s}));
        panels.push_back(GlassPanel::Flat(GlassPanel::Bar, {0, h - 30 * s, w, h}));
        if (m_find) {
            panels.push_back({FindPanel(), 20 * s, 1.35f});
        }
        return panels;
    }

    D2D_RECT_F FindPanel() const {
        const float s = m_scale, right = Width() - 14 * s, top = 66 * s;
        return {std::max(14 * s, right - 460 * s), top, right, top + (m_replace ? 82 : 42) * s};
    }
    std::wstring StatusText() const {
        const Tab& tab = Now();
        if (Seconds() < m_noteUntil) {
            return m_note;
        }
        std::wstring text = Format(T(L"Wiersz %d, kolumna %d"), tab.caret.line + 1, tab.caret.col + 1);
        if (HasSelection()) {
            TextPos a, b;
            Ordered(a, b);
            size_t count = a.line == b.line ? b.col - a.col : tab.doc.Line(a.line).size() - a.col + 1 + b.col;
            for (int i = a.line + 1; i < b.line; i++) {
                count += tab.doc.Line(i).size() + 1;
            }
            text += Format(T(L"   ·   zaznaczono %zu"), count);
        }
        return text + L"   ·   " + TextFormat::Name(tab.format.encoding) + L"   ·   " + tab.format.EolName();
    }
    D2D_RECT_F StatusPanel(float w, float h) const {
        const float s = m_scale, width = Ui::Width(StatusText(), 12 * s) + 26 * s;
        return {w - 6 * s - width, h - 29 * s, w - 6 * s, h - 1 * s};
    }

    void ArrangeTabs(float w) {
        const float s = m_scale;
        float x = 18 * s + kButtonsWidth * s;
        const float right = w - 8 * s - 78 * s;
        const float each = std::clamp((right - x) / std::max<size_t>(1, m_tabs.size()), 46 * s, 190 * s);
        m_tabRects.clear();
        for (size_t i = 0; i < m_tabs.size(); i++) {
            m_tabRects.push_back({x, m_barTop + 5 * s, std::min(x + each - 4 * s, right), m_barTop + m_barHeight - 5 * s});
            x += each;
            if (x > right) {
                x = right;
            }
        }
        const float y = m_barTop;
        m_plus = {std::min(x, right) + 2 * s, y + 5 * s, std::min(x, right) + 34 * s, y + m_barHeight - 5 * s};
        m_more = {w - 8 * s - 40 * s, y + 5 * s, w - 8 * s - 8 * s, y + m_barHeight - 5 * s};
    }

    void PaintChrome(Pen& pen, const Palette& c, float w, float h) override {
        const float s = m_scale;
        ArrangeTabs(w);
        const float hair = std::max(1.0f, std::floor(s));
        pen.Fill({0, 58 * s - hair, w, 58 * s}, 0, c.Ink(0.09f));
        pen.Fill({0, h - 30 * s, w, h - 30 * s + hair}, 0, c.Ink(0.09f));
        for (int i = 0; i < (int)m_tabs.size(); i++) {
            const Tab& tab = *m_tabs[i];
            const D2D_RECT_F r = m_tabRects[i];
            if (r.right - r.left < 12 * s) {
                continue;
            }
            const bool now = i == m_current, hot = i == m_hotTab;
            if (now || hot) {
                pen.Fill(r, (r.bottom - r.top) / 2, now ? c.pill : c.Ink(0.05f));
            }
            const float y = (r.top + r.bottom) / 2, cross = r.right - 14 * s;
            const bool room = r.right - r.left > 70 * s;
            pen.Text(tab.name, {r.left + 14 * s, r.top, r.right - (room ? 26 : 6) * s, r.bottom}, 13 * s, c.Ink(now ? 0.95f : 0.62f), now);
            if (room && (hot || !tab.Dirty())) {
                if (hot || now) {
                    if (hot && m_hotCross) {
                        pen.Fill({cross - 8 * s, y - 8 * s, cross + 8 * s, y + 8 * s}, 8 * s, c.Ink(0.14f));
                    }
                    const float a = 3.3f * s;
                    pen.Line(cross - a, y - a, cross + a, y + a, c.Ink(0.6f), 1.3f * s);
                    pen.Line(cross - a, y + a, cross + a, y - a, c.Ink(0.6f), 1.3f * s);
                }
            } else if (room) {
                pen.Dot(cross, y, 3.4f * s, c.accent);
            }
        }
        auto button = [&](const D2D_RECT_F& r, bool hot) {
            if (hot) {
                pen.Fill(r, (r.bottom - r.top) / 2, c.Ink(0.08f));
            }
        };
        const float y = m_barTop + m_barHeight / 2;
        button(m_plus, m_hotPart == 1);
        float x = (m_plus.left + m_plus.right) / 2;
        pen.Line(x - 5 * s, y, x + 5 * s, y, c.Ink(0.75f), 1.5f * s);
        pen.Line(x, y - 5 * s, x, y + 5 * s, c.Ink(0.75f), 1.5f * s);
        button(m_more, m_hotPart == 2);
        x = (m_more.left + m_more.right) / 2;
        for (float d : {-5.5f, 0.0f, 5.5f}) {
            pen.Dot(x + d * s, y, 1.7f * s, c.Ink(0.75f));
        }

        const D2D_RECT_F status = StatusPanel(w, h);
        pen.Text(StatusText(), status, 12 * s, c.Ink(0.72f), false, Ui::Center);
        if (m_find) {
            PaintFind(pen, c);
        }
    }

    // The parts of the find panel, from the left.
    void ArrangeFind() {
        const float s = m_scale;
        const D2D_RECT_F p = FindPanel();
        float x = p.right - 8 * s;
        const float y = p.top + 6 * s, h = 30 * s;
        auto put = [&](float width) {
            D2D_RECT_F r{x - width * s, y, x, y + h};
            x -= (width + 3) * s;
            return r;
        };
        m_findRects[3] = put(30);  // Close.
        m_findRects[2] = put(30);  // Next.
        m_findRects[1] = put(30);  // Previous.
        m_findRects[0] = put(34);  // Match case.
        m_findField = {p.left + 8 * s, y, x, y + h};
        const float y2 = y + 40 * s;
        m_findRects[5] = {p.right - 8 * s - 86 * s, y2, p.right - 8 * s, y2 + h};
        m_findRects[4] = {p.right - 8 * s - 86 * s - 67 * s, y2, p.right - 8 * s - 89 * s, y2 + h};
        m_withField = {p.left + 8 * s, y2, m_findRects[4].left - 5 * s, y2 + h};
    }

    void PaintFind(Pen& pen, const Palette& c) {
        const float s = m_scale;
        ArrangeFind();
        pen.Fill(m_findField, 15 * s, m_notFound ? Color{0.93f, 0.30f, 0.32f, 0.20f} : c.Ink(0.08f));
        m_what.Paint(pen, {m_findField.left + 10 * s, m_findField.top, m_findField.right - 8 * s, m_findField.bottom}, 13.5f * s, c,
                     m_field == 1 && m_active, m_blink);
        auto part = [&](int i, bool on) {
            if (on || m_hotFind == i) {
                pen.Fill(m_findRects[i], 15 * s, on ? Color{c.accent.r, c.accent.g, c.accent.b, 0.85f} : c.Ink(0.09f));
            }
        };
        part(0, m_matchCase);
        pen.Text(L"Aa", m_findRects[0], 13 * s, m_matchCase ? Color{1, 1, 1} : c.Ink(0.75f), true, Ui::Center);
        for (int i : {1, 2}) {
            part(i, false);
            const float x = (m_findRects[i].left + m_findRects[i].right) / 2, y = (m_findRects[i].top + m_findRects[i].bottom) / 2;
            const float d = i == 1 ? 1.0f : -1.0f;
            pen.Path({{x - 4 * s, y + 2 * d * s}, {x, y - 2 * d * s}, {x + 4 * s, y + 2 * d * s}}, false, c.Ink(0.75f), 1.6f * s);
        }
        part(3, false);
        const float x = (m_findRects[3].left + m_findRects[3].right) / 2, y = (m_findRects[3].top + m_findRects[3].bottom) / 2, a = 3.6f * s;
        pen.Line(x - a, y - a, x + a, y + a, c.Ink(0.75f), 1.5f * s);
        pen.Line(x - a, y + a, x + a, y - a, c.Ink(0.75f), 1.5f * s);
        if (m_replace) {
            pen.Fill(m_withField, 15 * s, c.Ink(0.08f));
            m_with.Paint(pen, {m_withField.left + 10 * s, m_withField.top, m_withField.right - 8 * s, m_withField.bottom}, 13.5f * s, c,
                         m_field == 2 && m_active, m_blink);
            for (int i : {4, 5}) {
                pen.Fill(m_findRects[i], 15 * s, c.Ink(m_hotFind == i ? 0.15f : 0.09f));
                pen.Text(i == 4 ? T(L"Zamień") : T(L"Wszystkie"), m_findRects[i], 13 * s, c.Ink(0.85f), false, Ui::Center);
            }
        }
    }

    bool Animate(float dt) override {
        Tab& tab = Now();
        if (m_reveal) {
            m_reveal = false;
            float x, y;
            CaretPoint(tab.caret, x, y);
            const float at = OffsetOf(tab.caret.line) + y, room = Bottom() - Top();
            if (at < tab.scrollTo) {
                tab.scrollTo = at;
            } else if (at + LineHeight() > tab.scrollTo + room) {
                tab.scrollTo = at + LineHeight() - room;
            }
            if (!m_wrap) {
                const float wide = Width() - Left() - 40 * m_scale;
                tab.sideways = std::clamp(tab.sideways, std::max(0.0f, x - wide), std::max(0.0f, x - 20 * m_scale));
            }
            PlaceIme(Left() + x - tab.sideways, Top() + at - tab.scrollTo);
        }
        tab.scrollTo = std::clamp(tab.scrollTo, 0.0f, MaxScroll());
        if (tab.scroll.IsAt(tab.scrollTo, 0.3f)) {
            if (tab.scroll.x != tab.scrollTo) {
                tab.scroll = {tab.scrollTo, 0};
                Invalidate();
            }
            return false;
        }
        tab.scroll.Step(tab.scrollTo, 520, 46, dt);
        return true;
    }

    // ---- Mouse and keyboard ----

    static bool In(const D2D_RECT_F& r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

    bool IsCaption(float x, float y) override {
        if (y >= m_barTop + m_barHeight || In(m_plus, x, y) || In(m_more, x, y)) {
            return false;
        }
        return std::none_of(m_tabRects.begin(), m_tabRects.end(), [&](auto& r) { return In(r, x, y); });
    }
    bool OnGlass(float x, float y) const {
        return y < m_barTop + m_barHeight || (m_find && In(FindPanel(), x, y)) || In(StatusPanel(Width(), Height()), x, y);
    }
    HCURSOR Cursor(float x, float y) override {
        const bool field = m_find && (In(m_findField, x, y) || (m_replace && In(m_withField, x, y)));
        const bool text = field || (!OnGlass(x, y) && x < Width() - 18 * m_scale);
        return LoadCursorW(nullptr, text ? IDC_IBEAM : IDC_ARROW);
    }

    void MouseDown(float x, float y, int clicks) override {
        m_selecting = false;
        for (int i = 0; i < (int)m_tabRects.size(); i++) {
            if (In(m_tabRects[i], x, y)) {
                const D2D_RECT_F& r = m_tabRects[i];
                if (r.right - r.left > 70 * m_scale && x > r.right - 24 * m_scale) {
                    m_closing = i;
                } else {
                    Select(i);
                }
                return;
            }
        }
        if (In(m_plus, x, y)) {
            NewTab();
            return;
        }
        if (In(m_more, x, y)) {
            OpenMenu(MainMenu(), m_more.right, m_barTop + m_barHeight + 6 * m_scale, Ui::Right);
            return;
        }
        if (m_find && In(FindPanel(), x, y)) {
            if (In(m_findField, x, y) || (m_replace && In(m_withField, x, y))) {
                m_field = In(m_findField, x, y) ? 1 : 2;
                TextField& field = m_field == 1 ? m_what : m_with;
                clicks > 1 ? field.SelectAll() : field.Press(x, KeyDown(VK_SHIFT));
                m_fieldDrag = clicks == 1;
            }
            for (int i = 0; i < (m_replace ? 6 : 4); i++) {
                if (In(m_findRects[i], x, y)) {
                    switch (i) {
                        case 0: m_matchCase = !m_matchCase; break;
                        case 1: FindNext(false); break;
                        case 2: FindNext(true); break;
                        case 3: HideFind(); break;
                        case 4: ReplaceOne(); break;
                        case 5: ReplaceAll(); break;
                    }
                    break;
                }
            }
            Invalidate();
            return;
        }
        if (In(StatusPanel(Width(), Height()), x, y)) {
            FormatMenu(x);
            return;
        }
        if (MaxScroll() > 0 && x > Width() - 18 * m_scale && y > Top() && y < Bottom()) {
            const D2D_RECT_F bar = ScrollBar();
            m_scrolling = true;
            m_scrollGrip = y >= bar.top && y < bar.bottom ? y - bar.top : (bar.bottom - bar.top) / 2;
            ScrollTo(y);
            return;
        }
        m_field = 0;
        m_selecting = true;
        Tab& tab = Now();
        const TextPos p = PosAt(x, y);
        m_unit = std::min(clicks, 3);
        if (m_unit == 1) {
            MoveTo(p, KeyDown(VK_SHIFT));
            m_unitA = m_unitB = tab.anchor;
        } else {
            Unit(p, m_unitA, m_unitB);
            tab.anchor = m_unitA;
            MoveTo(m_unitB, true);
        }
    }

    // The word or line at `p`.
    void Unit(TextPos p, TextPos& a, TextPos& b) const {
        const TextDoc& doc = Now().doc;
        if (m_unit == 2) {
            doc.WordAt(p, a, b);
        } else {
            a = {p.line, 0};
            b = p.line + 1 < doc.Count() ? TextPos{p.line + 1, 0} : doc.End();
        }
    }

    void FormatMenu(float x) {
        MenuEntries entries;
        for (int i = 0; i < 5; i++) {
            MenuEntry e;
            e.text = TextFormat::Name((TextFormat::Encoding)i);
            e.checked = Now().format.encoding == i;
            e.action = [this, i] { Do(cEncoding + i); };
            entries.push_back(e);
        }
        entries.push_back(MenuEntry::Line());
        for (int i = 0; i < 2; i++) {
            MenuEntry e;
            e.text = i == 0 ? T(L"Końce wierszy Windows (CRLF)") : T(L"Końce wierszy Unix (LF)");
            e.checked = Now().format.eol == i;
            e.action = [this, i] { Do(cEol + i); };
            entries.push_back(e);
        }
        OpenMenu(std::move(entries), x, Height() - 48 * m_scale, Ui::Right);
    }

    void ScrollTo(float y) {
        Tab& tab = Now();
        const D2D_RECT_F bar = ScrollBar();
        const float room = Bottom() - Top() - (bar.bottom - bar.top);
        tab.scrollTo = std::clamp((y - m_scrollGrip - Top()) / std::max(1.0f, room), 0.0f, 1.0f) * MaxScroll();
        tab.scroll = {tab.scrollTo, 0};
        Invalidate();
    }

    void MouseMove(float x, float y, bool pressed) override {
        if (pressed && m_fieldDrag) {
            (m_field == 1 ? m_what : m_with).DragTo(x);
            Invalidate(false);
            return;
        }
        if (pressed && m_scrolling) {
            ScrollTo(y);
            return;
        }
        if (pressed && m_selecting) {
            m_dragX = x, m_dragY = y;
            DragSelection();
            // Keeps scrolling while the mouse is above or below the text.
            if (y < Top() || y > Bottom()) {
                SetTimer(m_window, kScrollDrag, 30, nullptr);
            }
            return;
        }
        int tab = -1, part = In(m_plus, x, y) ? 1 : In(m_more, x, y) ? 2 : 0, find = -1;
        bool cross = false;
        for (int i = 0; i < (int)m_tabRects.size(); i++) {
            if (In(m_tabRects[i], x, y)) {
                tab = i;
                cross = x > m_tabRects[i].right - 24 * m_scale;
            }
        }
        for (int i = 0; m_find && i < (m_replace ? 6 : 4); i++) {
            find = In(m_findRects[i], x, y) ? i : find;
        }
        const bool bar = x > Width() - 18 * m_scale && y > Top() && y < Bottom();
        if (tab != m_hotTab || part != m_hotPart || cross != m_hotCross || find != m_hotFind || bar != m_overBar) {
            const bool content = bar != m_overBar;
            m_hotTab = tab, m_hotPart = part, m_hotCross = cross, m_hotFind = find, m_overBar = bar;
            Invalidate(content);
        }
    }

    void DragSelection() {
        Tab& tab = Now();
        const TextPos p = PosAt(m_dragX, std::clamp(m_dragY, Top() - 1, Bottom()));
        if (m_unit == 1) {
            tab.caret = p;
        } else {
            TextPos a, b;
            Unit(p, a, b);
            // The word or line it began with stays chosen.
            if (p < m_unitA) {
                tab.anchor = m_unitB;
                tab.caret = a;
            } else {
                tab.anchor = m_unitA;
                tab.caret = std::max(b, m_unitB);
            }
        }
        tab.wantedX = -1;
        m_blink = true;
        Invalidate();
    }

    void MouseUp(float x, float y) override {
        const int closing = m_closing;
        m_closing = -1;
        m_selecting = m_scrolling = m_fieldDrag = false;
        KillTimer(m_window, kScrollDrag);
        Invalidate();
        if (closing >= 0 && closing < (int)m_tabRects.size() && In(m_tabRects[closing], x, y)) {
            CloseTab(closing);
        }
    }

    void RightClick(float x, float y) override {
        if (OnGlass(x, y)) {
            return;
        }
        TextPos a, b;
        Ordered(a, b);
        const TextPos p = PosAt(x, y);
        if (p < a || p > b) {
            MoveTo(p, false);
        }
        OpenMenu(EntriesOf({{cCut, T(L"Wytnij"), L"Ctrl+X"}, {cCopy, T(L"Kopiuj"), L"Ctrl+C"}, {cPaste, T(L"Wklej"), L"Ctrl+V"}, {0, L"", L""},
                            {cAll, T(L"Zaznacz wszystko"), L"Ctrl+A"}}),
                 x, y, Ui::Left);
    }

    void Wheel(float steps, bool sideways) override {
        Tab& tab = Now();
        if (KeyDown(VK_CONTROL) && !sideways) {
            Do(steps > 0 ? cBigger : cSmaller);
            return;
        }
        if (sideways || KeyDown(VK_SHIFT)) {
            if (!m_wrap) {
                tab.sideways = std::max(0.0f, tab.sideways + (sideways ? steps : -steps) * 80 * m_scale);
                Invalidate();
            }
            return;
        }
        UINT lines = 3;
        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
        const float by = lines == WHEEL_PAGESCROLL ? Bottom() - Top() : lines * LineHeight();
        tab.scrollTo = std::clamp(tab.scrollTo - steps * by, 0.0f, MaxScroll());
        Invalidate();
    }

    void Key(WPARAM key) override {
        const bool ctrl = KeyDown(VK_CONTROL), shift = KeyDown(VK_SHIFT), alt = KeyDown(VK_MENU);
        Tab& tab = Now();
        if (ctrl && !alt) {
            switch (key) {
                case 'N': case 'T': Do(cNew); return;
                case 'O': Do(cOpen); return;
                case 'S': Do(shift ? cSaveAs : cSave); return;
                case 'P': Do(cPrint); return;
                case 'W': case VK_F4: Do(cClose); return;
                case 'F': Do(cFind); return;
                case 'H': Do(cReplace); return;
                case VK_OEM_PLUS: case VK_ADD: Do(cBigger); return;
                case VK_OEM_MINUS: case VK_SUBTRACT: Do(cSmaller); return;
                case '0': case VK_NUMPAD0: Do(cNormal); return;
                case VK_TAB:
                    Select((m_current + (shift ? (int)m_tabs.size() - 1 : 1)) % (int)m_tabs.size());
                    return;
            }
        }
        // Not with Ctrl: that's AltGr+Z, which types a letter.
        if (alt && !ctrl && key == 'Z') {
            Do(cWrap);
            return;
        }
        if (key == VK_F3) {
            m_find ? (void)FindNext(!shift) : ShowFind(false);
            return;
        }
        if (key == VK_F5) {
            Do(cDate);
            return;
        }
        if (m_find && m_field > 0) {
            TextField& field = m_field == 1 ? m_what : m_with;
            if (key == VK_ESCAPE) {
                HideFind();
            } else if (key == VK_TAB && m_replace) {
                m_field = 3 - m_field;
                (m_field == 1 ? m_what : m_with).SelectAll();
            } else if (key == VK_RETURN) {
                m_field == 1 ? (void)FindNext(!shift) : ReplaceOne();
            } else {
                const std::wstring before = field.text;
                if (field.Key(m_window, key) && m_field == 1 && field.text != before) {
                    FindNext(true, true);
                }
            }
            m_blink = true;
            Invalidate();
            return;
        }
        if (ctrl && !alt) {
            switch (key) {
                case 'Z': Do(shift ? cRedo : cUndo); return;
                case 'Y': Do(cRedo); return;
                case 'X': Do(cCut); return;
                case 'C': case VK_INSERT: Do(cCopy); return;
                case 'V': Do(cPaste); return;
                case 'A': Do(cAll); return;
            }
        }
        switch (key) {
            case VK_ESCAPE:
                if (m_find) {
                    HideFind();
                }
                break;
            case VK_LEFT:
                if (HasSelection() && !shift && !ctrl) {
                    MoveTo(std::min(tab.caret, tab.anchor), false);
                } else {
                    MoveTo(ctrl ? tab.doc.WordLeft(tab.caret) : tab.doc.Left(tab.caret), shift);
                }
                break;
            case VK_RIGHT:
                if (HasSelection() && !shift && !ctrl) {
                    MoveTo(std::max(tab.caret, tab.anchor), false);
                } else {
                    MoveTo(ctrl ? tab.doc.WordRight(tab.caret) : tab.doc.Right(tab.caret), shift);
                }
                break;
            case VK_UP:
            case VK_DOWN:
                MoveVertically(key == VK_UP ? -LineHeight() : LineHeight(), shift);
                break;
            case VK_PRIOR:
            case VK_NEXT: {
                const float page = Bottom() - Top() - LineHeight();
                tab.scrollTo = std::clamp(tab.scrollTo + (key == VK_PRIOR ? -page : page), 0.0f, MaxScroll());
                MoveVertically(key == VK_PRIOR ? -page : page, shift);
                break;
            }
            case VK_HOME:
                MoveTo(ctrl ? TextPos{0, 0} : RowEdge(false), shift);
                break;
            case VK_END:
                MoveTo(ctrl ? tab.doc.End() : RowEdge(true), shift);
                break;
            case VK_BACK:
            case VK_DELETE:
                if (HasSelection()) {
                    Insert(L"", kOther);
                } else {
                    const bool back = key == VK_BACK;
                    const TextPos to = back ? (ctrl ? tab.doc.WordLeft(tab.caret) : tab.doc.Left(tab.caret))
                                            : (ctrl ? tab.doc.WordRight(tab.caret) : tab.doc.Right(tab.caret));
                    if (to != tab.caret) {
                        ReplaceRange(std::min(to, tab.caret), std::max(to, tab.caret), L"", kDeleting);
                    }
                }
                break;
            case VK_INSERT:
                if (shift) {
                    Do(cPaste);
                }
                break;
        }
    }

    // The start or the end of what's in one row on the screen.
    TextPos RowEdge(bool end) {
        Tab& tab = Now();
        float x, y;
        CaretPoint(tab.caret, x, y);
        LineView& view = View(tab.caret.line);
        if (!view.layout) {
            return {tab.caret.line, 0};
        }
        bool after = false;
        int col = hit::PositionAt(view.layout.Get(), end ? 1e6f : -10.0f, y + LineHeight() / 2, LineHeight(), &after);
        // At the very end of a wrapped row, it would show up in the next one.
        if (end && after && col > 0 && col < (int)tab.doc.Line(tab.caret.line).size()) {
            col--;
        }
        return {tab.caret.line, col};
    }

    void Char(wchar_t c) override {
        if (KeyDown(VK_CONTROL) && !KeyDown(VK_MENU)) {
            return;  // A shortcut.
        }
        if (m_find && m_field > 0) {
            if ((m_field == 1 ? m_what : m_with).Char(c)) {
                m_blink = true;
                m_field == 1 ? (void)FindNext(true, true) : Invalidate();
            }
            return;
        }
        if (c == L'\r') {
            Insert(L"\n", kTyping);
        } else if (c == L'\t' || (c >= 32 && c != 127)) {
            Insert(std::wstring(1, c), kTyping);
        }
    }

    void Dropped(const std::vector<std::wstring>& files) override {
        for (auto& file : files) {
            OpenFile(file);
        }
    }

    // Closing doesn't ask: everything is there again the next time.
    bool Closing() override {
        SaveSession();
        return true;
    }

    void Activated(bool active) override {
        m_blink = active;
        if (active && !m_tabs.empty() && !m_checking) {
            m_checking = true;
            CheckFiles();
            m_checking = false;
        }
    }

    void Relabel() override { BuildMenu(); }

    void Draw_() { UpdateWindow(m_window); }

    LRESULT Other(UINT message, WPARAM wParam, LPARAM lParam) override {
        switch (message) {
            case WM_TIMER:
                if (wParam == kBlink) {
                    if (m_active) {
                        m_blink = g_film || !m_blink;
                        Invalidate(m_field == 0);
                    }
                    if (m_noteUntil && Seconds() > m_noteUntil) {
                        m_noteUntil = 0;
                        Invalidate(false);
                    }
                } else if (wParam == kKeep) {
                    if (m_keep) {
                        SaveSession();
                    }
                } else if (wParam == kScrollDrag && m_selecting) {
                    const float over = m_dragY < Top() ? m_dragY - Top() : m_dragY > Bottom() ? m_dragY - Bottom() : 0;
                    if (over == 0) {
                        KillTimer(m_window, kScrollDrag);
                        return 0;
                    }
                    Tab& tab = Now();
                    tab.scrollTo = std::clamp(tab.scrollTo + over * 0.5f, 0.0f, MaxScroll());
                    DragSelection();
                }
                return 0;
            case WM_COMMAND:
                // From the menu bar at the top of the screen.
                Do(LOWORD(wParam));
                return 0;
        }
        return AppWindow::Other(message, wParam, lParam);
    }

    static constexpr DWORD kBiggest = 128u << 20;

    std::vector<std::unique_ptr<Tab>> m_tabs;
    int m_current = 0;
    bool m_wrap = true, m_mono = true;
    int m_size = 15;
    float m_layoutScale = 0;
    int m_layouts = 0;
    bool m_blink = true, m_reveal = false, m_keep = false, m_checking = false;

    std::vector<D2D_RECT_F> m_tabRects;
    D2D_RECT_F m_plus{}, m_more{};
    int m_hotTab = -1, m_hotPart = 0, m_closing = -1;
    bool m_hotCross = false, m_overBar = false;

    bool m_find = false, m_replace = false, m_matchCase = false, m_notFound = false, m_fieldDrag = false;
    int m_field = 0, m_hotFind = -1;  // The field that's typed into: 1 = what to find, 2 = what to put there.
    TextField m_what, m_with;
    D2D_RECT_F m_findField{}, m_withField{}, m_findRects[6]{};
    std::wstring m_note;
    double m_noteUntil = 0;

    bool m_selecting = false, m_scrolling = false;
    int m_unit = 1;
    TextPos m_unitA, m_unitB;
    float m_scrollGrip = 0, m_dragX = 0, m_dragY = 0;
    HMENU m_menuHandle = nullptr;
};
