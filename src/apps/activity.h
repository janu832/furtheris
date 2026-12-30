// Everything that runs, with what it takes, and a way to end it.
#pragma once
#include "../core/processes.h"
#include "../shell/search_model.h"
#include "thumbs.h"
#include "ui_app.h"

class ActivityApp : public UiApp {
   public:
    enum Tab { kCpu, kMemory, kDisk };

    bool Start(const std::wstring&) {
        if (!Create(L"FurtherisActivity", T(L"Monitor aktywności"), 820, 600, L"Furtheris.Activity")) {
            return false;
        }
        Begin();
        m_search.placeholder = T(L"Szukaj");
        m_thumbs.Start(m_window, kPictures);
        m_watch.Look();
        Tick(1000);
        Sort();
        return true;
    }
    void Again(const std::wstring&) { ToFront(); }

   private:
    static constexpr UINT kPictures = WM_APP + 1;
    enum Id { kTabs = 1, kEnd = 10, kSearchField, kColumns = 20, kRow = 1000 };
    static constexpr float kHead = 30, kLine = 28, kFoot = 118;

    V2 LeastSize() const override { return {620, 420}; }

    void Ticked() override {
        if (IsIconic(m_window)) {
            return;
        }
        m_watch.Look();
        auto keep = [](std::vector<float>& list, float value) {
            list.push_back(value);
            if (list.size() > 60) {
                list.erase(list.begin());
            }
        };
        keep(m_cpu, m_watch.load.cpu), keep(m_memory, m_watch.load.memory);
        float disk = 0;
        for (auto& one : m_watch.all) {
            disk += one.disk;
        }
        keep(m_disk, disk);
        Sort();
        Invalidate();
    }

    static std::wstring Size(double bytes) {
        std::wstring s = bytes >= 1e9 * 1.0737 ? Format(L"%.2f GB", bytes / 1073741824) : bytes >= 1048576 * 100.0 ? Format(L"%.0f MB", bytes / 1048576) : bytes >= 1048576 ? Format(L"%.1f MB", bytes / 1048576) : Format(L"%.0f KB", bytes / 1024);
        if (IsPolish()) {
            if (IsPolish()) {
                std::replace(s.begin(), s.end(), L'.', L',');
            }
        }
        return s;
    }
    static std::wstring Percent(float value) {
        std::wstring s = Format(L"%.1f", value);
        if (IsPolish()) {
            if (IsPolish()) {
                std::replace(s.begin(), s.end(), L'.', L',');
            }
        }
        return s;
    }
    static std::wstring Time(long long ticks) {
        const long long s = ticks / 10000000;
        return s >= 3600 ? Format(L"%lld:%02lld:%02lld", s / 3600, s / 60 % 60, s % 60) : Format(L"%lld:%02lld", s / 60, s % 60);
    }

    struct Column {
        PCWSTR name;
        float width;
        int by;
    };
    std::vector<Column> Columns() const {
        if (m_tab == kMemory) {
            return {{T(L"Pamięć"), 104, 2}, {T(L"Wątki"), 76, 4}, {L"PID", 70, 5}};
        }
        if (m_tab == kDisk) {
            return {{T(L"Teraz"), 100, 3}, {T(L"Zapisano"), 100, 6}, {T(L"Odczytano"), 100, 7}, {L"PID", 70, 5}};
        }
        return {{L"% CPU", 80, 1}, {T(L"Czas CPU"), 100, 8}, {T(L"Wątki"), 76, 4}, {L"PID", 70, 5}};
    }

    void Sort() {
        const std::wstring typed = search::Plain(m_search.text);
        m_list.clear();
        for (auto& one : m_watch.all) {
            if (typed.empty() || search::Plain(one.name).find(typed) != std::wstring::npos) {
                m_list.push_back(one);
            }
        }
        auto value = [&](const processes::One& one) -> double {
            switch (m_by) {
                case 1: return one.percent;
                case 2: return (double)one.memory;
                case 3: return one.disk;
                case 4: return one.threads;
                case 5: return one.pid;
                case 6: return (double)one.written;
                case 7: return (double)one.read;
                case 8: return (double)one.cpu;
            }
            return 0;
        };
        std::stable_sort(m_list.begin(), m_list.end(), [&](auto& a, auto& b) {
            if (m_by == 0) {
                const int order = _wcsicmp(a.name.c_str(), b.name.c_str());
                return m_up ? order > 0 : order < 0;
            }
            return m_up ? value(a) < value(b) : value(a) > value(b);
        });
    }
    // Of a process, for its icon. Found out once.
    const std::wstring& PathOf(const processes::One& one) {
        auto [at, isNew] = m_paths.try_emplace({one.pid, one.created});
        if (isNew) {
            if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, one.pid)) {
                WCHAR path[1024] = L"";
                DWORD size = ARRAYSIZE(path);
                if (QueryFullProcessImageNameW(process, 0, path, &size)) {
                    at->second = path;
                }
                CloseHandle(process);
            }
        }
        return at->second;
    }

    void Page(Pen& pen, const Palette& c, float w, float h) override {
        const float s = m_scale, line = kLine * s, foot = h - kFoot * s, top = m_barHeight + kHead * s;
        const auto columns = Columns();
        m_icons.clear();
        m_thumbs.Begin();
        const D2D_RECT_F clip{0, top, w, foot};
        pen.t->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_ALIASED);
        const int first = std::max(0, (int)(m_scroll.x / line));
        for (int i = first; i < (int)m_list.size(); i++) {
            const processes::One& one = m_list[i];
            const float y = top + i * line - m_scroll.x;
            if (y > foot) {
                break;
            }
            const bool on = one.pid == m_chosen;
            const D2D_RECT_F r{10 * s, y, w - 10 * s, y + line};
            if (on) {
                pen.Fill(r, 6 * s, m_active ? c.accent : c.Ink(0.14f));
            } else if (i % 2) {
                pen.Fill(r, 6 * s, c.Ink(0.035f));
            }
            const Color ink = on && m_active ? Color{1, 1, 1} : c.Ink(0.92f), soft = on && m_active ? Color{1, 1, 1, 0.85f} : c.Ink(0.62f);
            float right = w - 22 * s;
            for (size_t k = columns.size(); k-- > 0;) {
                std::wstring text;
                switch (columns[k].by) {
                    case 1: text = Percent(one.percent); break;
                    case 2: text = Size((double)one.memory); break;
                    case 3: text = one.disk > 0 ? Size(one.disk) + L"/s" : L"0"; break;
                    case 4: text = Format(L"%u", one.threads); break;
                    case 5: text = Format(L"%u", one.pid); break;
                    case 6: text = Size((double)one.written); break;
                    case 7: text = Size((double)one.read); break;
                    case 8: text = Time(one.cpu); break;
                }
                pen.Text(text, {right - columns[k].width * s, y, right, y + line}, 13 * s, k == 0 ? ink : soft, false, Ui::Right);
                right -= columns[k].width * s;
            }
            // Its icon, or an empty window.
            const float size = std::round(18 * s), ix = std::round(22 * s), iy = std::round(y + (line - size) / 2);
            const std::wstring& path = PathOf(one);
            bool drawn = false;
            if (!path.empty() && m_surface && y >= top - 2 && y + line <= foot + 2) {
                FileEntry file;
                file.path = path, file.name = L"a.exe";
                if (const Thumbs::Picture* picture = m_thumbs.Get(m_surface->Device(), file, (int)size, false); picture && picture->view) {
                    m_icons.push_back({{ix, iy, ix + size, iy + size}, picture->view});
                    drawn = true;
                }
            }
            if (!drawn) {
                pen.Stroke({ix + 1 * s, iy + 2 * s, ix + size - 1 * s, iy + size - 2 * s}, 3 * s, soft, 1.2f * s);
                pen.Line(ix + 1 * s, iy + 6 * s, ix + size - 1 * s, iy + 6 * s, soft, 1.2f * s);
            }
            pen.Text(one.name, {48 * s, y, right, y + line}, 13 * s, ink);
            Area({r.left, std::max(r.top, top), r.right, std::min(r.bottom, foot)}, kRow + (int)one.pid, [this, pid = one.pid] { m_chosen = pid, Focus(nullptr), Invalidate(); }, [this, one] { RowMenu(one); });
        }
        pen.t->PopAxisAlignedClip();
        m_thumbs.End();
        m_full = top + m_list.size() * line + (h - foot) + 6 * s;
        Foot(pen, c, w, foot, h);
    }
    void PaintPictures(GlassPainter& painter) override {
        for (auto& [r, view] : m_icons) {
            painter.Picture(r, view.Get(), 1);
        }
    }

    void Foot(Pen& pen, const Palette& c, float w, float top, float h) {
        const float s = m_scale;
        pen.Fill({0, top, w, h}, 0, c.back);
        pen.Fill({0, top, w, top + 1}, 0, c.Ink(0.12f));
        const auto& load = m_watch.load;
        std::vector<std::pair<std::wstring, std::wstring>> facts;
        DWORD threads = 0;
        double read = 0, written = 0;
        for (auto& one : m_watch.all) {
            threads += one.threads, read += (double)one.read, written += (double)one.written;
        }
        const Color color = m_tab == kCpu ? Color{0.98f, 0.36f, 0.52f} : m_tab == kMemory ? Color{0.24f, 0.78f, 0.46f} : Color{0.98f, 0.60f, 0.20f};
        if (m_tab == kCpu) {
            facts = {{T(L"Zajęty procesor"), Percent(load.cpu * 100) + L" %"}, {T(L"Procesy"), Format(L"%d", (int)m_watch.all.size())}, {T(L"Wątki"), Format(L"%u", threads)}};
        } else if (m_tab == kMemory) {
            facts = {{T(L"Zajęta pamięć"), Size((double)load.used)}, {T(L"Cała pamięć"), Size((double)load.total)}, {T(L"Wolna pamięć"), Size((double)(load.total - load.used))}};
        } else {
            facts = {{T(L"Teraz"), Size(m_disk.empty() ? 0 : m_disk.back()) + L"/s"}, {T(L"Zapisano"), Size(written)}, {T(L"Odczytano"), Size(read)}};
        }
        const float half = std::min(w * 0.5f, 360 * s);
        for (int i = 0; i < 3; i++) {
            const float y = top + 14 * s + i * 30 * s;
            pen.Text(facts[i].first, {22 * s, y, half, y + 28 * s}, 13 * s, c.Ink(0.62f));
            pen.Text(facts[i].second, {22 * s, y, half - 12 * s, y + 28 * s}, 14 * s, c.Ink(0.95f), true, Ui::Right);
        }
        // The last minute.
        const D2D_RECT_F g{half + 14 * s, top + 14 * s, w - 20 * s, h - 14 * s};
        pen.Fill(g, 10 * s, c.Ink(0.05f));
        const std::vector<float>& list = m_tab == kCpu ? m_cpu : m_tab == kMemory ? m_memory : m_disk;
        const float most = m_tab == kDisk ? std::max(1048576.0f, list.empty() ? 1 : *std::max_element(list.begin(), list.end())) : 1;
        if (list.size() > 1) {
            std::vector<D2D1_POINT_2F> line, under;
            for (size_t i = 0; i < list.size(); i++) {
                const float x = g.right - (list.size() - 1 - i) * (g.right - g.left) / 59, y = g.bottom - 4 * s - (g.bottom - g.top - 12 * s) * list[i] / most;
                line.push_back({std::max(x, g.left), y});
            }
            under = line;
            under.push_back({line.back().x, g.bottom}), under.push_back({line.front().x, g.bottom});
            pen.t->PushAxisAlignedClip(&g, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            pen.Path(under, true, {color.r, color.g, color.b, 0.22f}, 0);
            pen.Path(line, false, color, 1.8f * s);
            pen.t->PopAxisAlignedClip();
        }
    }

    void Top(Pen& pen, const Palette& c, float w) override {
        const float s = m_scale, y = m_barHeight / 2;
        RoundButton(pen, c, 112 * s, y, 32 * s, kEnd, [&](float x, float y0, Color ink) { Cross(pen, x, y0, 5 * s, ink, 1.8f * s); }, [this] { End(); }, false, m_chosen != 0);
        Segments(pen, c, {T(L"Procesor"), T(L"Pamięć"), T(L"Dysk")}, m_tab, w / 2, y, kTabs, [this](int i) {
            m_tab = (Tab)i;
            m_by = i == kCpu ? 1 : i == kMemory ? 2 : 3, m_up = false;
            m_scrollTo = 0;
            Sort();
            Invalidate();
        }, 84 * s);
        const D2D_RECT_F field{w - 196 * s, y - 15 * s, w - 16 * s, y + 15 * s};
        PaintSearch(pen, c, field, s);
        glyphs::Loupe(pen, field.left + 16 * s, y, 15 * s, c.Ink(0.55f));
        PaintField(pen, c, m_search, {field.left + 30 * s, field.top, field.right - 12 * s, field.bottom}, 13 * s, kSearchField, false);
        // The names of the columns.
        const float top = m_barHeight, bottom = top + kHead * s;
        pen.Fill({0, top, w, bottom}, 0, c.back);
        pen.Fill({0, bottom - 1, w, bottom}, 0, c.Ink(0.12f));
        float right = w - 22 * s;
        const auto columns = Columns();
        auto head = [&](const std::wstring& name, const D2D_RECT_F& r, int by, Ui::Align align) {
            const bool on = m_by == by;
            pen.Text(name + (on ? (m_up ? L"  ↑" : L"  ↓") : L""), r, 12 * s, c.Ink(on ? 0.92f : 0.55f), on, align);
            Area(r, kColumns + by, [this, by] {
                m_up = m_by == by ? !m_up : false;
                m_by = by;
                Sort();
                Invalidate();
            });
        };
        for (size_t k = columns.size(); k-- > 0;) {
            head(columns[k].name, {right - columns[k].width * s, top, right, bottom}, columns[k].by, Ui::Right);
            right -= columns[k].width * s;
        }
        head(T(L"Nazwa procesu"), {24 * s, top, right, bottom}, 0, Ui::Left);
    }

    void RowMenu(const processes::One& one) {
        m_chosen = one.pid;
        MenuEntries entries;
        MenuEntry e;
        e.text = T(L"Zakończ..."), e.action = [this] { End(); };
        entries.push_back(e);
        const std::wstring path = PathOf(one);
        e.text = T(L"Pokaż plik"), e.enabled = !path.empty();
        e.action = [path] { ShellExecuteW(nullptr, nullptr, L"explorer.exe", (L"/select,\"" + path + L"\"").c_str(), nullptr, SW_SHOWNORMAL); };
        entries.push_back(e);
        OpenMenu(std::move(entries), m_mouse.x, m_mouse.y, Ui::Left);
        Invalidate();
    }
    // First politely, by closing its windows. The question says what it is.
    void End() {
        const auto at = std::find_if(m_watch.all.begin(), m_watch.all.end(), [&](auto& one) { return one.pid == m_chosen; });
        if (at == m_watch.all.end()) {
            return;
        }
        const DWORD pid = at->pid;
        const long long created = at->created;
        MenuEntries entries;
        MenuEntry e;
        e.text = T(L"Zamknij: ") + at->name;
        e.action = [pid] {
            EnumWindows([](HWND window, LPARAM param) {
                DWORD of = 0;
                GetWindowThreadProcessId(window, &of);
                if (of == (DWORD)param && IsWindowVisible(window)) {
                    PostMessageW(window, WM_CLOSE, 0, 0);
                }
                return TRUE;
            }, (LPARAM)pid);
        };
        entries.push_back(e);
        e.text = T(L"Zakończ teraz (niezapisane dane przepadną)");
        e.action = [this, pid, created] {
            bool done = false;
            if (HANDLE process = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
                FILETIME from{}, ignored;
                GetProcessTimes(process, &from, &ignored, &ignored, &ignored);
                // Another one can have that number by now.
                if (((long long)from.dwHighDateTime << 32 | from.dwLowDateTime) == created) {
                    done = TerminateProcess(process, 1);
                }
                CloseHandle(process);
            }
            if (!done) {
                MessageBeep(MB_ICONWARNING);
            }
            m_chosen = 0;
        };
        entries.push_back(e);
        OpenMenu(std::move(entries), 98 * m_scale, m_barHeight - 4 * m_scale, Ui::Left);
    }

    void FieldChanged(TextField&) override {
        m_scrollTo = 0;
        Sort();
    }
    bool FieldKey(TextField& field, WPARAM key) override {
        if (key == VK_ESCAPE) {
            field.Set(L"");
            Focus(nullptr);
            Sort();
            return true;
        }
        return false;
    }
    void PressedKey(WPARAM key) override {
        if (KeyDown(VK_CONTROL) && key == 'F') {
            Focus(&m_search);
        } else if (KeyDown(VK_CONTROL) && key >= '1' && key <= '3') {
            m_tab = (Tab)(key - '1'), m_by = m_tab == kCpu ? 1 : m_tab == kMemory ? 2 : 3, m_up = false;
            Sort();
            Invalidate();
        } else if (key == VK_DELETE && m_chosen) {
            End();
        } else if ((key == VK_UP || key == VK_DOWN) && !m_list.empty()) {
            int at = -1;
            for (int i = 0; i < (int)m_list.size(); i++) {
                at = m_list[i].pid == m_chosen ? i : at;
            }
            at = std::clamp(at + (key == VK_UP ? -1 : 1), 0, (int)m_list.size() - 1);
            m_chosen = m_list[at].pid;
            const float line = kLine * m_scale, room = Height() - m_barHeight - (kHead + kFoot) * m_scale;
            m_scrollTo = std::clamp(m_scrollTo, (at + 1) * line - room, at * line);
            Invalidate();
        }
    }
    LRESULT Other(UINT message, WPARAM wParam, LPARAM lParam) override {
        if (message == kPictures) {
            if (m_thumbs.Arrived()) {
                Invalidate();
            }
            return 0;
        }
        return UiApp::Other(message, wParam, lParam);
    }
    void LostSurface() override {
        m_icons.clear();
        m_thumbs.Clear();
    }
    void Relabel() override {
        SetTitle(T(L"Monitor aktywności"));
        m_search.placeholder = T(L"Szukaj");
    }

    processes::Watch m_watch;
    std::vector<processes::One> m_list;
    std::map<std::pair<DWORD, long long>, std::wstring> m_paths;
    std::vector<float> m_cpu, m_memory, m_disk;
    std::vector<std::pair<D2D_RECT_F, ComPtr<ID3D11ShaderResourceView>>> m_icons;
    Thumbs m_thumbs;
    TextField m_search;
    Tab m_tab = kCpu;
    int m_by = 1;
    bool m_up = false;
    DWORD m_chosen = 0;
};
