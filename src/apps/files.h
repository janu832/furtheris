// Furtheris's file manager: icons, a list or columns, with glass around them.
#pragma once
#include "files_core.h"

class Files : public FileBrowser, private IDropTarget {
   public:
    bool Start(const std::wstring& path) {
        m_barTop = 10 * m_scale;
        if (!FileBrowser::Start(path)) {
            return false;
        }
        RegisterDragDrop(m_window, this);
        return true;
    }

    // Instead of the dialog of an app. 0 makes one up, for tests.
    bool StartPicking(HWND dialog, int pretend = 0) {
        using dialogs::SystemDialog;
        m_pick = std::make_unique<Picking>();
        SystemDialog& d = m_pick->dialog;
        if (pretend) {
            m_pick->pretend = true;
            d.mode = (SystemDialog::Mode)pretend;
            d.title = pretend == SystemDialog::Save ? T(L"Zapisywanie jako") : pretend == SystemDialog::Open ? T(L"Otwórz") : T(L"Wybierz folder");
            d.button = pretend == SystemDialog::Save ? T(L"Zapisz") : pretend == SystemDialog::Open ? T(L"Otwórz") : T(L"Wybierz folder");
            d.name = L"wakacje.jpg";
            if (pretend != SystemDialog::Folder) {
                d.choices = {{nullptr, {L"JPEG (*.jpg;*.jpeg)", L"*.*"}, 0}, {nullptr, {L"UTF-8", L"ANSI"}, 0}};
            }
        } else if (!d.Read(dialog)) {
            return false;
        }
        m_pick->TypeChanged();
        const std::wstring folder = d.FolderPath();
        if (!Start(folder.empty() ? m_downloads : folder)) {
            return false;
        }
        m_name.Set(d.mode == SystemDialog::Save ? d.name : L"");
        const size_t dot = m_name.text.find_last_of(L'.');
        m_name.Select(0, dot == std::wstring::npos || dot == 0 ? (int)m_name.text.size() : (int)dot);
        m_edit = d.mode == SystemDialog::Save ? eName : eNone;
        if (dialog) {
            SetPropW(m_window, dialogs::kPicker, dialog);
            // In the middle of where the other one is.
            RECT r, own, work;
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            if (GetWindowRect(dialog, &r) && GetWindowRect(m_window, &own)) {
                const LONG w = own.right - own.left, h = own.bottom - own.top;
                const LONG x = std::clamp((r.left + r.right - w) / 2, work.left, std::max(work.left, work.right - w));
                const LONG y = std::clamp((r.top + r.bottom - h) / 2, work.top, std::max(work.top, work.bottom - h));
                SetWindowPos(m_window, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
            SetTimer(m_window, kPicking, 80, nullptr);
        }
        SetTitle(d.title);
        return true;
    }

   private:
    // ---- Where everything is ----

    static bool In(const D2D_RECT_F& r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

    bool SideShown() const { return m_side && Width() >= 640 * m_scale; }
    float Left() const { return (SideShown() ? 220 : 0) * m_scale; }
    float Top() const { return (ShownView() == kList ? 90 : 62) * m_scale; }
    float Bottom() const { return Height() - (m_pick ? 90 : 34) * m_scale; }

    // With groups, each of them has a title above it.
    float RowOf() const { return ShownView() == kIcons ? CellHeight() : RowHeight(); }
    float HeadHeight() const { return (ShownView() == kIcons ? 40 : 34) * m_scale; }
    static int EndOf(const Pane& pane, size_t group) { return group + 1 < pane.groups.size() ? pane.groups[group + 1].from : (int)pane.items.size(); }
    float GroupTop(const Pane& pane, size_t group) const {
        float y = 0;
        const int per = PerRow();
        for (size_t g = 0; g < group; g++) {
            y += HeadHeight() + (EndOf(pane, g) - pane.groups[g].from + per - 1) / per * RowOf();
        }
        return y;
    }
    // Where an item is, from the top of the list.
    float DownTo(const Pane& pane, int i, int& column) const {
        const int per = PerRow();
        if (pane.groups.empty()) {
            column = i % per;
            return i / per * RowOf();
        }
        size_t g = 0;
        while (g + 1 < pane.groups.size() && pane.groups[g + 1].from <= i) {
            g++;
        }
        const int in = i - pane.groups[g].from;
        column = in % per;
        return GroupTop(pane, g) + HeadHeight() + in / per * RowOf();
    }
    float ColumnWidth() const { return 236 * m_scale; }

    float CellWidth() const { return std::max(m_iconSize + 44, 112) * m_scale; }
    float CellHeight() const { return (m_iconSize + 54) * m_scale; }
    float RowHeight() const { return (ShownView() == kColumns ? 27 : 31) * m_scale; }
    int PerRow() const {
        return ShownView() == kIcons ? std::max(1, (int)((Width() - Left() - 14 * m_scale) / CellWidth())) : 1;
    }
    float FullHeight(const Pane& pane) const {
        const int n = (int)pane.items.size(), per = PerRow();
        return pane.groups.empty() ? (n + per - 1) / per * RowOf() : GroupTop(pane, pane.groups.size());
    }
    float MaxScroll(const Pane& pane) const { return std::max(0.0f, FullHeight(pane) - (Bottom() - Top()) + 6 * m_scale); }

    D2D_RECT_F PaneRect(int index) const {
        if (ShownView() != kColumns) {
            return {Left(), Top(), Width(), Bottom()};
        }
        const float x = Left() + index * ColumnWidth() - m_across.x;
        return {x, Top(), x + ColumnWidth(), Bottom()};
    }
    D2D_RECT_F ItemRect(int paneIndex, int i) const {
        const D2D_RECT_F p = PaneRect(paneIndex);
        const float s = m_scale, top = p.top - m_panes[paneIndex]->scroll.x;
        int column;
        const float down = DownTo(*m_panes[paneIndex], i, column);
        if (ShownView() == kIcons) {
            const int per = PerRow();
            const float wide = (p.right - p.left - 14 * s) / per, x = p.left + column * wide + (wide - CellWidth()) / 2;
            const float y = top + down;
            return {x, y, x + CellWidth(), y + CellHeight()};
        }
        const float y = top + down;
        return {p.left + 6 * s, y, p.right - (ShownView() == kList ? 14 : 8) * s, y + RowHeight()};
    }
    // What can be clicked of an item: not the empty corners around an icon.
    D2D_RECT_F TouchRect(int pane, int i) const {
        D2D_RECT_F r = ItemRect(pane, i);
        if (ShownView() == kIcons) {
            const float s = m_scale;
            r = {r.left + 8 * s, r.top + 2 * s, r.right - 8 * s, r.bottom - 6 * s};
        }
        return r;
    }
    int PaneAt(float x) const {
        if (ShownView() != kColumns) {
            return 0;
        }
        const int i = (int)std::floor((x - Left() + m_across.x) / ColumnWidth());
        return i >= 0 && i < (int)m_panes.size() ? i : -1;
    }
    int ItemAt(float x, float y, int& pane) const {
        pane = PaneAt(x);
        if (pane < 0 || y < Top() - 6 * m_scale || y > Height() || x < Left()) {
            return -1;
        }
        const Pane& p = *m_panes[pane];
        if (y > Bottom() + 40 * m_scale && m_pick) {
            return -1;
        }
        int from, to;
        Between(p, y - Top() + p.scroll.x, y - Top() + p.scroll.x + 1, from, to);
        for (int i = from; i < to; i++) {
            if (In(TouchRect(pane, i), x, y)) {
                return i;
            }
        }
        return -1;
    }
    void Visible(int paneIndex, int& from, int& to) const {
        const Pane& pane = *m_panes[paneIndex];
        // Also what's under the glass.
        Between(pane, pane.scroll.x - Top(), pane.scroll.x + Height() - Top(), from, to);
    }
    // Which items are in rows that touch what's between `top` and `bottom`.
    void Between(const Pane& pane, float top, float bottom, int& from, int& to) const {
        const float high = RowOf();
        const int per = PerRow(), n = (int)pane.items.size();
        if (pane.groups.empty()) {
            from = std::clamp((int)std::floor(top / high) * per, 0, n);
            to = std::clamp(((int)std::floor(bottom / high) + 1) * per, 0, n);
            return;
        }
        from = n, to = 0;
        for (size_t g = 0; g < pane.groups.size(); g++) {
            const float y = GroupTop(pane, g) + HeadHeight();
            const int first = pane.groups[g].from, end = EndOf(pane, g);
            const int a = std::clamp(first + (int)std::floor((top - y) / high) * per, first, end);
            const int b = std::clamp(first + ((int)std::floor((bottom - y) / high) + 1) * per, first, end);
            if (b > a) {
                from = std::min(from, a);
                to = std::max(to, b);
            }
        }
        from = std::min(from, to);
    }

    // Everything in the glass, and what can be clicked there.
    void Arrange(float w, float h) {
        const float s = m_scale, y0 = 10 * s, y1 = 50 * s;
        m_barTop = y0, m_barHeight = 40 * s;
        m_spots.clear();
        m_glass.clear();
        const bool side = SideShown();
        float left;
        if (side) {
            m_sideRect = {0, 0, 220 * s, h};
            m_glass.push_back(GlassPanel::Flat(GlassPanel::Side, m_sideRect));
            left = 229 * s;
            ArrangeSide();
        } else {
            m_sideRect = {};
            left = 104 * s;
        }
        const float from = m_sideRect.right;
        m_glass.push_back(GlassPanel::Flat(GlassPanel::Bar, {from, 0, w, (ShownView() == kList ? 86 : 58) * s}));
        m_glass.push_back(GlassPanel::Flat(GlassPanel::Bar, {from, h - (m_pick ? 90 : 34) * s, w, h}));
        float right = w - 10 * s;
        auto take = [&](float width) {
            const D2D_RECT_F r{right - width * s, y0, right, y1};
            right = r.left - 8 * s;
            m_glass.push_back(GlassPanel::Flat(GlassPanel::Pill, r));
            return r;
        };
        const float room = (right - left) / s;
        const bool wide = m_edit == eSearch || m_searching || room > 560;
        m_searchRect = take(wide ? std::clamp(room - 330, 130.0f, 200.0f) : 40);
        m_spots.push_back({m_searchRect, sSearch, 0});
        if (!m_search.text.empty()) {
            m_spots.push_back({{m_searchRect.right - 32 * s, y0, m_searchRect.right, y1}, sClear, 0});
        }
        m_moreRect = take(40);
        m_spots.push_back({m_moreRect, sMore, 0});
        const D2D_RECT_F views = take(108);
        for (int i = 0; i < 3; i++) {
            m_viewRects[i] = {views.left + (6 + i * 32) * s, y0 + 5 * s, views.left + (38 + i * 32) * s, y1 - 5 * s};
            m_spots.push_back({m_viewRects[i], sView, i});
        }
        // Back, forward, and the name of the folder.
        const std::wstring title = Title();
        const float name = Ui::Width(title, 16 * s, true);
        const float space = right - left - 94 * s;
        const float shown = space > 60 * s ? std::min(name + 18 * s, space) : 0;
        m_navRect = {left, y0, left + 80 * s, y1};
        m_glass.push_back(GlassPanel::Flat(GlassPanel::Pill, m_navRect));
        for (int i = 0; i < 2; i++) {
            m_navRects[i] = {left + i * 40 * s, y0, left + (40 + i * 40) * s, y1};
            m_spots.push_back({m_navRects[i], i ? sForward : sBack, 0});
        }
        m_titleRect = {left + 94 * s, y0, left + 94 * s + shown, y1};

        if (ShownView() == kList) {
            const D2D_RECT_F r{Left(), 58 * s, w - 8 * s, 86 * s};
            float cols[4];
            ListColumns(cols);
            const float ends[4] = {cols[1], cols[2], cols[3], r.right};
            for (int i = 0; i < 4; i++) {
                const float from = i ? cols[i] : r.left;
                m_headers[i] = {from, r.top, std::max(from, ends[i]), r.bottom};
                if (ends[i] > from) {
                    m_spots.push_back({m_headers[i], sHeader, i});
                }
            }
        }

        // At the bottom: where this is, and how much there is.
        if (m_statusOld) {
            m_statusOld = false;
            m_status = StatusText();
        }
        const float up = m_pick ? 56 * s : 0, bottom = h - 3 * s - up, top = h - 31 * s - up;
        if (m_pick) {
            ArrangePick(Left() + 4 * s, w - 4 * s, h - 54 * s, h - 4 * s);
        }
        const float statusWidth = std::min(Ui::Width(m_status, 12 * s) + 26 * s, w - left - 20 * s);
        m_statusRect = {w - 8 * s - statusWidth, top, w - 8 * s, bottom};
        ArrangeCrumbs(Left() + 8 * s, m_statusRect.left - 6 * s, top, bottom);
    }

    std::wstring Title() const {
        const std::wstring& at = m_searching ? m_searchRoot : Folder();
        return files::NameOf(at);
    }

    // The name, the type and the buttons of a dialog.
    void ArrangePick(float left, float right, float top, float bottom) {
        const float s = m_scale, y0 = top + 8 * s, y1 = bottom - 8 * s;
        const dialogs::SystemDialog& d = m_pick->dialog;
        float x = right - 8 * s;
        auto take = [&](float width, int kind, int index) {
            const D2D_RECT_F r{x - width, y0, x, y1};
            x = r.left - 8 * s;
            m_spots.push_back({r, kind, index});
            return r;
        };
        m_okRect = take(std::max(88 * s, Ui::Width(d.button, 13 * s, true) + 32 * s), sOk, 0);
        m_cancelRect = take(std::max(80 * s, Ui::Width(T(L"Anuluj"), 13 * s) + 28 * s), sCancel, 0);
        m_newRect = {left + 8 * s, y0, left + 42 * s, y1};
        m_spots.push_back({m_newRect, sNew, 0});
        const float room = x - m_newRect.right - 8 * s;
        m_choiceRects.assign(d.choices.size(), {});
        for (size_t i = d.choices.size(); i-- > 0;) {
            const float width = std::min(Ui::Width(ChoiceText(i), 12.5f * s) + 38 * s, room * (d.mode != dialogs::SystemDialog::Save ? 0.48f : d.choices.size() > 1 ? 0.27f : 0.40f));
            m_choiceRects[i] = take(width, sChoice, (int)i);
        }
        m_nameRect = {m_newRect.right + 8 * s, y0, x, y1};
        if (d.mode == dialogs::SystemDialog::Save) {
            m_spots.push_back({m_nameRect, sName, 0});
        }
    }
    std::wstring ChoiceText(size_t i) const {
        const dialogs::Choice& choice = m_pick->dialog.choices[i];
        std::wstring text = choice.items[std::clamp(choice.chosen, 0, (int)choice.items.size() - 1)];
        // Without the list of all endings, if there's a name too.
        const size_t list = text.find(L" (*.");
        return list != std::wstring::npos && list > 0 ? text.substr(0, list) : text == L"*.*" ? T(L"Wszystkie pliki") : text;
    }
    void PaintPick(Pen& pen, const Palette& c) {
        const float s = m_scale;
        const dialogs::SystemDialog& d = m_pick->dialog;
        const bool can = CanPick(), hotOk = m_hot.kind == sOk, hotCancel = m_hot.kind == sCancel;
        pen.Fill(m_okRect, 11 * s, can ? Color{c.accent.r, c.accent.g, c.accent.b, hotOk ? 1.0f : 0.92f} : c.Ink(0.08f));
        pen.Text(d.button, m_okRect, 13 * s, can ? Color{1, 1, 1} : c.Ink(0.35f), true, Ui::Center);
        pen.Fill(m_cancelRect, 11 * s, c.Ink(hotCancel ? 0.16f : 0.10f));
        pen.Text(T(L"Anuluj"), m_cancelRect, 13 * s, c.Ink(0.9f), false, Ui::Center);
        pen.Fill(m_newRect, 11 * s, c.Ink(m_hot.kind == sNew ? 0.16f : 0.10f));
        const float nx = (m_newRect.left + m_newRect.right) / 2, ny = (m_newRect.top + m_newRect.bottom) / 2;
        glyphs::PlaceIcon(pen, glyphs::Place::Folder, nx, ny, 17 * s, c.Ink(CanWrite() ? 0.85f : 0.3f));
        pen.Line(nx, ny - 0.6f * s, nx, ny + 3.8f * s, c.Ink(CanWrite() ? 0.85f : 0.3f), 1.3f * s);
        pen.Line(nx - 2.2f * s, ny + 1.6f * s, nx + 2.2f * s, ny + 1.6f * s, c.Ink(CanWrite() ? 0.85f : 0.3f), 1.3f * s);
        for (size_t i = 0; i < m_choiceRects.size(); i++) {
            const D2D_RECT_F& r = m_choiceRects[i];
            pen.Fill(r, 11 * s, c.Ink(m_hot.kind == sChoice && m_hot.index == (int)i ? 0.16f : 0.10f));
            pen.Text(ChoiceText(i), {r.left + 12 * s, r.top, r.right - 24 * s, r.bottom}, 12.5f * s, c.Ink(0.88f));
            const float x = r.right - 13 * s, y = (r.top + r.bottom) / 2;
            pen.Path({{x - 3 * s, y - 1.5f * s}, {x, y + 1.5f * s}, {x + 3 * s, y - 1.5f * s}}, false, c.Ink(0.6f), 1.4f * s);
        }
        if (d.mode == dialogs::SystemDialog::Save) {
            pen.Fill(m_nameRect, 11 * s, c.dark ? Color{0, 0, 0, 0.28f} : Color{1, 1, 1, 0.75f});
            if (m_edit == eName) {
                pen.Stroke(m_nameRect, 11 * s, c.accent, 1.6f * s);
            }
            m_name.Paint(pen, {m_nameRect.left + 12 * s, m_nameRect.top, m_nameRect.right - 10 * s, m_nameRect.bottom}, 13.5f * s, c,
                         m_edit == eName && m_awake, m_blink);
        } else {
            const std::vector<FileEntry> chosen = Chosen();
            const std::wstring what = chosen.size() == 1 ? chosen[0].name : d.mode == dialogs::SystemDialog::Folder && chosen.empty() ? files::NameOf(Folder())
                                      : chosen.empty() ? L"" : files::Count(chosen.size(), T(L"zaznaczony"), T(L"zaznaczone"), T(L"zaznaczonych"));
            pen.Text(what, {m_nameRect.left + 8 * s, m_nameRect.top, m_nameRect.right, m_nameRect.bottom}, 13 * s, c.Ink(0.75f));
        }
    }
    void ChooseFrom(size_t which) {
        MenuEntries entries;
        const dialogs::Choice& choice = m_pick->dialog.choices[which];
        for (int i = 0; i < (int)choice.items.size(); i++) {
            MenuEntry e;
            e.text = choice.items[i].size() > 60 ? choice.items[i].substr(0, 59) + L"…" : choice.items[i];
            e.checked = i == choice.chosen;
            e.action = [this, which, i] {
                dialogs::SystemDialog& d = m_pick->dialog;
                const std::wstring before = d.name;
                if (m_pick->pretend) {
                    d.choices[which].chosen = i;
                } else {
                    // The app may want another ending for the name now.
                    dialogs::Ask(d.window, WM_NULL);
                    d.Choose(which, i);
                    const std::wstring now = d.NameNow();
                    const size_t dot = now.find_last_of(L'.'), mine = m_name.text.find_last_of(L'.');
                    if (which == 0 && now != before && dot != std::wstring::npos && !m_name.text.empty()) {
                        m_name.Set(m_name.text.substr(0, mine) + now.substr(dot));
                    }
                    d.name = now;
                }
                if (which == 0) {
                    m_pick->TypeChanged();
                    ReloadAll();
                }
                Invalidate();
            };
            entries.push_back(std::move(e));
        }
        OpenMenu(std::move(entries), m_choiceRects[which].left, m_choiceRects[which].top - (choice.items.size() * 28 + 20) * m_scale, Ui::Left);
    }

    void ArrangeCrumbs(float left, float right, float top, float bottom) {
        const float s = m_scale;
        m_crumbs.clear();
        if (m_edit == eAddress) {
            m_pathRect = {left, top, std::max(left + 60 * s, std::min(right, left + 620 * s)), bottom};
            m_glass.push_back(GlassPanel::Flat(GlassPanel::Pill, m_pathRect));
            return;
        }
        if (right - left < 90 * s) {
            m_pathRect = {};
            return;
        }
        std::vector<std::wstring> trail = files::Trail(m_searching ? m_searchRoot : Folder());
        if (g_film) {
            std::erase_if(trail, [](const std::wstring& path) { return path == film::Root(); });
        }
        float width = 8 * s;
        for (size_t i = trail.size(); i-- > 0;) {
            Crumb crumb{trail[i], files::NameOf(trail[i]), 0};
            crumb.width = std::min(Ui::Width(crumb.name, 12 * s) + 14 * s, 180 * s);
            if (width + crumb.width + 12 * s > right - left && !m_crumbs.empty()) {
                break;
            }
            width += crumb.width + 12 * s;
            m_crumbs.insert(m_crumbs.begin(), crumb);
        }
        m_pathRect = {left, top, std::min(right, left + width - 4 * s), bottom};
        float x = left + 4 * s;
        for (size_t i = 0; i < m_crumbs.size(); i++) {
            m_crumbs[i].r = {x, top + 3 * s, std::min(x + m_crumbs[i].width, m_pathRect.right - 4 * s), bottom - 3 * s};
            m_spots.push_back({m_crumbs[i].r, sCrumb, (int)i});
            x += m_crumbs[i].width + 12 * s;
        }
    }

    void ArrangeSide() {
        const float s = m_scale;
        const D2D_RECT_F& r = m_sideRect;
        m_placeRects.assign(m_places.size(), {});
        const float top = r.top + 58 * s, bottom = r.bottom - 48 * s;
        float y = top + 20 * s;
        for (size_t i = 0; i < m_places.size(); i++) {
            if ((int)i == m_firstDrive) {
                y += 30 * s;
            }
            m_placeRects[i] = {r.left + 10 * s, y, r.right - 10 * s, y + 32 * s};
            y += 33 * s;
        }
        m_sideMax = std::max(0.0f, y - bottom);
        m_sideScroll = std::clamp(m_sideScroll, 0.0f, m_sideMax);
        for (size_t i = 0; i < m_places.size(); i++) {
            m_placeRects[i].top -= m_sideScroll, m_placeRects[i].bottom -= m_sideScroll;
            if (m_placeRects[i].bottom > top && m_placeRects[i].top < bottom) {
                m_spots.push_back({m_placeRects[i], sPlace, (int)i});
            }
        }
        m_binRect = {r.left + 10 * s, r.bottom - 42 * s, r.right - 10 * s, r.bottom - 10 * s};
        if (!m_pick) {
            m_spots.push_back({m_binRect, sSide, 0});
        }
    }

    // Where columns of the list start. Ones without room are left out.
    void ListColumns(float cols[4]) const {
        const float s = m_scale, right = Width() - 22 * s, room = (right - Left()) / s;
        const float size = room > 330 ? 92 : 0, kind = room > 640 ? (m_searching ? 210 : 150) : 0, time = room > 470 ? 172 : 0;
        cols[0] = Left() + 44 * s;
        cols[3] = right - size * s;
        cols[2] = cols[3] - kind * s;
        cols[1] = cols[2] - time * s;
    }

    std::vector<GlassPanel> Panels(float w, float h) override {
        Arrange(w, h);
        return m_glass;
    }

    std::wstring StatusText() {
        if (Seconds() < m_noteUntil) {
            return m_note;
        }
        if (m_jobs > 0) {
            return T(L"Pracuję...");
        }
        const Pane& pane = Active();
        if (m_searching) {
            bool done = true;
            if (m_hunt) {
                std::lock_guard lock(m_hunt->mutex);
                done = m_hunt->done;
            }
            const std::wstring found = files::Count(pane.items.size(), T(L"wynik"), T(L"wyniki"), T(L"wyników"));
            return done ? found : T(L"Szukam...   ") + found;
        }
        size_t n = 0;
        unsigned long long bytes = 0;
        bool folders = false;
        for (size_t i = 0; i < pane.items.size(); i++) {
            if (pane.chosen[i]) {
                n++;
                bytes += pane.items[i].size;
                folders |= pane.items[i].folder;
            }
        }
        if (n) {
            const std::wstring text = files::Count(n, T(L"zaznaczony"), T(L"zaznaczone"), T(L"zaznaczonych"));
            return folders ? text : text + L"   ·   " + files::FormatSize(bytes);
        }
        std::wstring text = files::Count(m_panes.back()->items.size(), T(L"element"), T(L"elementy"), T(L"elementów"));
        ULARGE_INTEGER free{};
        if (files::IsReal(Folder()) && GetDiskFreeSpaceExW(Folder().c_str(), &free, nullptr, nullptr)) {
            text += L"   ·   " + files::FormatSize(free.QuadPart) + T(L" wolne");
        }
        return text;
    }

    // ---- Drawing ----

    static std::wstring Shown(const FileEntry& e) {
        const std::wstring x = e.Extension();
        return x == L"lnk" || x == L"url" ? e.name.substr(0, e.name.size() - 4) : e.name;
    }

    // A name in up to two lines, the second one cut in the middle.
    const std::vector<std::wstring>& Lines(const std::wstring& name, float width, float size) {
        if (m_lines.size() > 4000 || m_linesWidth != width) {
            m_lines.clear();
            m_linesWidth = width;
        }
        auto [at, fresh] = m_lines.try_emplace(name);
        if (fresh) {
            std::vector<std::wstring>& lines = at->second;
            if (Ui::Width(name, size) <= width) {
                lines = {name};
            } else {
                // How many letters fit, by halves: measuring takes the longest here.
                auto most = [](size_t from, size_t to, auto&& fits) {
                    while (from < to) {
                        const size_t middle = (from + to + 1) / 2;
                        fits(middle) ? (void)(from = middle) : (void)(to = middle - 1);
                    }
                    return from;
                };
                const size_t n = most(1, name.size(), [&](size_t i) { return Ui::Width(name.substr(0, i), size) <= width; });
                size_t cut = 0;
                for (size_t i = 2; i <= n; i++) {
                    if (std::wstring(L" -_.,)").find(name[i - 1]) != std::wstring::npos || (i < name.size() && name[i] == L'(')) {
                        cut = i;
                    }
                }
                if (cut < n / 2) {
                    cut = n;
                }
                std::wstring rest = name.substr(cut);
                if (Ui::Width(rest, size) > width) {
                    const std::wstring end = rest.substr(rest.size() - std::min<size_t>(rest.size(), 7));
                    const size_t keep = most(0, rest.size() - end.size(), [&](size_t i) { return Ui::Width(rest.substr(0, i) + L"…" + end, size) <= width; });
                    rest = rest.substr(0, keep) + L"…" + end;
                }
                lines = {name.substr(0, cut), rest};
            }
        }
        return at->second;
    }

    float ItemOpacity(const FileEntry& e) const {
        const bool cut = !m_cut.empty() && m_cut.contains(e.path) && m_cutNumber == GetClipboardSequenceNumber();
        return cut ? 0.45f : e.hidden ? 0.6f : 1.0f;
    }

    void PaintFolder(Pen& pen, const FileEntry& e, const D2D_RECT_F& r, float opacity) {
        // Without what's empty around it, a picture is a bit larger than a drawn one.
        const float in = (r.right - r.left) * 0.04f;
        const D2D_RECT_F at{r.left + in, r.top + in, r.right - in, r.bottom - in};
        if (e.drive ? m_art.PaintPlain(pen, {L"Disk"}, at, opacity) : m_art.PaintPlain(pen, {L"Folder"}, at, opacity)) {
            return;
        }
        e.drive ? glyphs::Drive(pen, r, e.total ? 1 - (float)((double)e.free / e.total) : 0) : glyphs::Folder(pen, r, opacity);
    }

    void PaintIconOf(Pen& pen, const FileEntry& e, const D2D_RECT_F& r, bool thumbnail) {
        if (e.drive || e.folder) {
            PaintFolder(pen, e, r, ItemOpacity(e));
        } else {
            const Thumbs::Picture* picture = m_thumbs.Get(m_surface->Device(), e, (int)(r.right - r.left), thumbnail);
            if (picture && picture->view) {
                m_draws.push_back({Fit(r, *picture), picture->view, ItemOpacity(e)});
            } else {
                glyphs::Document(pen, r, e.Extension(), ItemOpacity(e));
            }
        }
    }

    void PaintContent(Pen& pen, const Palette& c, float w, float h) override {
        const float s = m_scale;
        m_draws.clear();
        m_thumbs.Begin();
        m_art.Begin();
        for (int p = 0; p < (int)m_panes.size(); p++) {
            const D2D_RECT_F r = PaneRect(p);
            if (r.right < 0 || r.left > w) {
                continue;
            }
            if (ShownView() == kColumns) {
                pen.Fill({r.right - 1, 0, r.right, h}, 0, c.Ink(0.10f));
                D2D_RECT_F clip{r.left, 0, r.right, h};
                pen.t->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_ALIASED);
                PaintPane(pen, c, p);
                pen.t->PopAxisAlignedClip();
            } else {
                PaintPane(pen, c, p);
            }
        }
        if (ShownView() == kColumns) {
            PaintDetails(pen, c);
        }
        if (m_banding) {
            const D2D_RECT_F band = Band();
            pen.Fill(band, 5 * s, {c.accent.r, c.accent.g, c.accent.b, 0.16f});
            pen.Stroke(band, 5 * s, {c.accent.r, c.accent.g, c.accent.b, 0.55f}, s);
        }
    }

    void PaintPane(Pen& pen, const Palette& c, int p) {
        const float s = m_scale;
        const Pane& pane = *m_panes[p];
        const D2D_RECT_F area = PaneRect(p);
        if (pane.items.empty()) {
            std::wstring text = pane.loading ? L""
                                : pane.error == ERROR_ACCESS_DENIED ? T(L"Brak dostępu do tego folderu")
                                : pane.error ? T(L"Nie udało się otworzyć folderu")
                                : m_searching ? T(L"Nic nie znaleziono") : T(L"Pusty folder");
            if (m_searching && m_hunt) {
                std::lock_guard lock(m_hunt->mutex);
                text = m_hunt->done ? text : L"";
            }
            pen.Text(text, {area.left, area.top + 30 * s, area.right, area.top + 90 * s}, 14 * s, c.Ink(0.45f), false, Ui::Center);
            return;
        }
        const bool active = p == m_active;
        for (size_t g = 0; g < pane.groups.size(); g++) {
            const float y = area.top - pane.scroll.x + GroupTop(pane, g), high = HeadHeight();
            if (y + high < 0 || y > Height()) {
                continue;
            }
            const float left = area.left + (ShownView() == kColumns ? 14 : 18) * s, base = y + high - 27 * s;
            const std::wstring title = files::AgeName(pane.groups[g].age);
            pen.Text(title, {left, base, area.right - 10 * s, base + 22 * s}, 13.5f * s, c.Ink(0.88f), true);
            const float x = left + Ui::Width(title, 13.5f * s, true) + 12 * s;
            pen.Fill({x, base + 11.5f * s, area.right - 18 * s, base + 12.5f * s}, 0, c.Ink(0.09f));
        }
        int from, to;
        Visible(p, from, to);
        float cols[4];
        ListColumns(cols);
        for (int i = from; i < to; i++) {
            const FileEntry& e = pane.items[i];
            const D2D_RECT_F r = ItemRect(p, i);
            const bool chosen = pane.chosen[i];
            const bool drop = !m_dropPath.empty() && e.folder && m_dropPath == e.path;
            const bool renamed = m_edit == eRename && active && e.path == m_renamed.path;
            const float faint = ItemOpacity(e);
            Color mark = m_awake && active ? c.accent : c.Ink(0.16f);
            const bool white = m_awake && active;
            if (ShownView() == kIcons) {
                const float size = m_iconSize * s, mid = (r.left + r.right) / 2;
                const D2D_RECT_F icon{std::round(mid - size / 2), std::round(r.top + 8 * s), std::round(mid - size / 2) + std::round(size),
                                      std::round(r.top + 8 * s) + std::round(size)};
                if (chosen || drop) {
                    pen.Fill({icon.left - 6 * s, icon.top - 5 * s, icon.right + 6 * s, icon.bottom + 5 * s}, 12 * s,
                             drop ? Color{c.accent.r, c.accent.g, c.accent.b, 0.35f} : c.Ink(0.10f));
                }
                PaintIconOf(pen, e, icon, true);
                const float line = 16 * s, y = icon.bottom + 8 * s, wide = r.right - r.left - 14 * s;
                if (renamed) {
                    m_fieldRect = {r.left - 6 * s, y - 2 * s, r.right + 6 * s, y + 20 * s};
                    PaintRename(pen, c);
                    continue;
                }
                const auto& lines = Lines(Shown(e), wide, 12.5f * s);
                if (chosen) {
                    float widest = 0;
                    for (auto& text : lines) {
                        widest = std::max(widest, Ui::Width(text, 12.5f * s));
                    }
                    pen.Fill({mid - widest / 2 - 6 * s, y - 1 * s, mid + widest / 2 + 6 * s, y + lines.size() * line + 2 * s}, 6 * s, mark);
                }
                for (size_t k = 0; k < lines.size(); k++) {
                    pen.Text(lines[k], {r.left, y + k * line, r.right, y + (k + 1) * line}, 12.5f * s,
                             chosen && white ? Color{1, 1, 1} : c.Ink(0.92f * faint), false, Ui::Center);
                }
                if (e.drive) {
                    pen.Text(FreeText(e), {r.left - 10 * s, y + lines.size() * line, r.right + 10 * s, y + (lines.size() + 1) * line}, 11 * s,
                             c.Ink(0.5f), false, Ui::Center);
                }
                continue;
            }
            const D2D_RECT_F bar{r.left, r.top + 0.5f * s, r.right, r.bottom - 0.5f * s};
            // A folder that the next column shows stays marked there.
            if (chosen || drop) {
                pen.Fill(bar, 8 * s, drop ? Color{c.accent.r, c.accent.g, c.accent.b, 0.35f} : mark);
            } else if (ShownView() == kList && i % 2) {
                pen.Fill(bar, 8 * s, c.Ink(0.028f));
            }
            const Color ink = chosen && white ? Color{1, 1, 1} : c.Ink(0.94f * faint);
            Color soft = ink;
            soft.a *= 0.62f;
            const float size = (ShownView() == kList ? 20 : 18) * s, y = (r.top + r.bottom) / 2, x = r.left + 8 * s;
            const float top = std::round(y - size / 2);
            PaintIconOf(pen, e, {std::round(x), top, std::round(x) + std::round(size), top + std::round(size)}, false);
            const float textLeft = ShownView() == kList ? cols[0] : x + size + 8 * s;
            const float textRight = ShownView() == kList ? cols[1] - 10 * s : r.right - (e.folder ? 22 : 8) * s;
            if (renamed) {
                m_fieldRect = {textLeft - 6 * s, r.top + 2 * s, textRight, r.bottom - 2 * s};
                PaintRename(pen, c);
            } else {
                pen.Text(Shown(e), {textLeft, r.top, textRight, r.bottom}, 13 * s, ink);
            }
            if (ShownView() == kColumns) {
                if (e.folder) {
                    glyphs::Chevron(pen, r.right - 12 * s, y, 11 * s, soft, false);
                }
                continue;
            }
            if (cols[2] > cols[1] && !e.drive) {
                pen.Text(files::FormatTime(e.time), {cols[1], r.top, cols[2] - 8 * s, r.bottom}, 12.5f * s, soft);
            }
            if (cols[3] > cols[2]) {
                pen.Text(m_searching ? files::NameOf(files::ParentOf(e.path)) : KindOf(e), {cols[2], r.top, cols[3] - 8 * s, r.bottom}, 12.5f * s, soft);
            }
            if (r.right - 8 * s > cols[3] + 20 * s && (!e.folder || e.drive)) {
                pen.Text(files::FormatSize(e.drive ? e.total : e.size), {cols[3], r.top, r.right - 10 * s, r.bottom}, 12.5f * s, soft, false,
                         Ui::Right);
            }
        }
        if (const D2D_RECT_F bar = ScrollBar(p); bar.bottom > bar.top) {
            pen.Fill(bar, (bar.right - bar.left) / 2, c.Ink(m_scrollPane == p ? 0.42f : 0.22f));
        }
    }
    static std::wstring FreeText(const FileEntry& e) {
        return e.total ? files::FormatSize(e.free) + T(L" wolne") : L"";
    }

    void PaintRename(Pen& pen, const Palette& c) {
        const float s = m_scale;
        pen.Fill(m_fieldRect, 6 * s, c.back);
        pen.Stroke(m_fieldRect, 6 * s, c.accent, 1.6f * s);
        m_field.Paint(pen, {m_fieldRect.left + 6 * s, m_fieldRect.top, m_fieldRect.right - 5 * s, m_fieldRect.bottom}, 12.5f * s, c,
                      m_awake, m_blink);
    }

    // The last column tells about the chosen file.
    void PaintDetails(Pen& pen, const Palette& c) {
        const std::vector<FileEntry> chosen = Chosen();
        if (chosen.size() != 1 || chosen[0].folder || m_active != (int)m_panes.size() - 1) {
            return;
        }
        const float s = m_scale, x = PaneRect(m_active).right, w = std::max(200 * s, std::min(300 * s, Width() - x));
        const FileEntry& e = chosen[0];
        const float size = 128 * s, mid = x + w / 2, top = Top() + 24 * s;
        const D2D_RECT_F icon{std::round(mid - size / 2), std::round(top), std::round(mid - size / 2) + size, std::round(top) + size};
        PaintIconOf(pen, e, icon, true);
        float y = icon.bottom + 14 * s;
        for (auto& line : Lines(Shown(e), CellWidth() - 14 * s, 12.5f * s)) {
            pen.Text(line, {x + 8 * s, y, x + w - 8 * s, y + 20 * s}, 13.5f * s, c.Ink(0.94f), true, Ui::Center);
            y += 19 * s;
        }
        y += 6 * s;
        for (auto& line : {KindOf(e), files::FormatSize(e.size), files::FormatTime(e.time)}) {
            pen.Text(line, {x + 8 * s, y, x + w - 8 * s, y + 18 * s}, 12.5f * s, c.Ink(0.58f), false, Ui::Center);
            y += 18 * s;
        }
    }

    const std::wstring& KindOf(const FileEntry& e) {
        const std::wstring key = e.drive ? L"\\d" : e.folder ? L"\\f" : e.Extension();
        std::wstring& kind = m_kinds[key];
        if (kind.empty()) {
            SHFILEINFOW info{};
            if (e.drive) {
                kind = T(L"Dysk");
            } else if (e.folder) {
                kind = T(L"Folder");
            } else if (SHGetFileInfoW((L"x." + key).c_str(), FILE_ATTRIBUTE_NORMAL, &info, sizeof(info), SHGFI_USEFILEATTRIBUTES | SHGFI_TYPENAME) &&
                       info.szTypeName[0]) {
                kind = info.szTypeName;
            } else {
                kind = T(L"Plik");
            }
        }
        return kind;
    }

    void PaintPictures(GlassPainter& painter) override {
        for (auto& draw : m_draws) {
            painter.Picture(draw.r, draw.view.Get(), draw.opacity);
        }
        m_draws.clear();
        if (m_preview.open && !m_preview.isText && !m_preview.file.folder) {
            PreviewPicture();
        }
        m_thumbs.End();
    }
    struct Drawn {
        D2D_RECT_F r;
        ComPtr<ID3D11ShaderResourceView> view;
        float opacity;
    };
   public:
    static D2D_RECT_F Fit(const D2D_RECT_F& r, const Thumbs::Picture& picture) {
        const float w = r.right - r.left, h = r.bottom - r.top;
        const float scale = std::min(w / picture.width, h / picture.height);
        const float pw = std::round(picture.width * scale), ph = std::round(picture.height * scale);
        const float x = std::round(r.left + (w - pw) / 2), y = std::round(r.top + (h - ph) / 2);
        return {x, y, x + pw, y + ph};
    }

   private:
    void Lit(Pen& pen, const Palette& c, const D2D_RECT_F& r, int kind, int index, bool on = false) {
        const bool hot = m_hot.kind == kind && m_hot.index == index;
        if (on || hot) {
            const bool place = kind == sPlace || kind == sSide;
            pen.Fill(r, place ? 8 * m_scale : (r.bottom - r.top) / 2, c.Ink(on ? (c.dark ? (place ? 0.185f : 0.15f) : 0.11f) : 0.07f));
        }
    }

    void PaintChrome(Pen& pen, const Palette& c, float, float) override {
        const float s = m_scale, y = 30 * s;
        const float hair = std::max(1.0f, std::floor(s)), from = m_sideRect.right, wide = Width(), under = (ShownView() == kList ? 86 : 58) * s;
        const float above = Height() - (m_pick ? 90 : 34) * s;
        pen.Fill({from, under - hair, wide, under}, 0, c.Ink(0.09f));
        pen.Fill({from, above, wide, above + hair}, 0, c.Ink(0.09f));
        PaintNav(pen, c, m_navRects, {Enabled(cBack), Enabled(cForward)}, m_hot.kind == sBack ? 0 : m_hot.kind == sForward ? 1 : -1, s);
        if (m_titleRect.right > m_titleRect.left) {
            pen.Text(Title(), {m_titleRect.left, m_titleRect.top, m_titleRect.right, m_titleRect.bottom}, 16 * s, c.Ink(0.95f), true);
        }
        for (int i = 0; i < 3; i++) {
            Lit(pen, c, m_viewRects[i], sView, i, i == m_view);
            glyphs::ViewIcon(pen, i, (m_viewRects[i].left + m_viewRects[i].right) / 2, y, 16 * s, c.Ink(i == m_view ? 0.95f : 0.6f));
        }
        Lit(pen, c, {m_moreRect.left + 5 * s, m_moreRect.top + 5 * s, m_moreRect.right - 5 * s, m_moreRect.bottom - 5 * s}, sMore, 0);
        for (float d : {-5.5f, 0.0f, 5.5f}) {
            pen.Dot((m_moreRect.left + m_moreRect.right) / 2 + d * s, y, 1.7f * s, c.Ink(0.75f));
        }
        const D2D_RECT_F& r = m_searchRect;
        glyphs::Loupe(pen, r.left + 20 * s, y, 15 * s, c.Ink(0.7f));
        if (r.right - r.left > 60 * s) {
            const bool cross = !m_search.text.empty();
            m_search.Paint(pen, {r.left + 34 * s, r.top, r.right - (cross ? 32 : 10) * s, r.bottom}, 13.5f * s, c, m_edit == eSearch && m_awake, m_blink);
            if (cross) {
                const float x = r.right - 18 * s, a = 3.4f * s;
                pen.Line(x - a, y - a, x + a, y + a, c.Ink(0.6f), 1.4f * s);
                pen.Line(x - a, y + a, x + a, y - a, c.Ink(0.6f), 1.4f * s);
            }
        }
        if (SideShown()) {
            PaintSide(pen, c);
        }
        if (ShownView() == kList) {
            const PCWSTR names[] = {T(L"Nazwa"), T(L"Zmieniono"), m_searching ? T(L"Folder") : T(L"Rodzaj"), T(L"Rozmiar")};
            float cols[4];
            ListColumns(cols);
            for (int i = 0; i < 4; i++) {
                const D2D_RECT_F h = m_headers[i];
                if (h.right - h.left < 20 * s) {
                    continue;
                }
                const bool on = (int)m_sort == i && Active().groups.empty(), hot = m_hot.kind == sHeader && m_hot.index == i;
                const float left = i ? cols[i] : h.left + 14 * s;
                const Color ink = c.Ink(on ? 0.9f : hot ? 0.8f : 0.58f);
                pen.Text(names[i], {left, h.top, h.right - 4 * s, h.bottom}, 12 * s, ink, on);
                if (on) {
                    const float x = left + Ui::Width(names[i], 12 * s, true) + 10 * s, m = (h.top + h.bottom) / 2, d = m_down ? 1.0f : -1.0f;
                    if (x < h.right) {
                        pen.Path({{x - 3 * s, m - 1.5f * d * s}, {x, m + 1.5f * d * s}, {x + 3 * s, m - 1.5f * d * s}}, false, ink, 1.4f * s);
                    }
                }
            }
        }
        if (m_edit == eAddress) {
            m_field.Paint(pen, {m_pathRect.left + 14 * s, m_pathRect.top, m_pathRect.right - 10 * s, m_pathRect.bottom}, 12.5f * s, c, m_awake, m_blink);
        } else {
            for (size_t i = 0; i < m_crumbs.size(); i++) {
                const Crumb& crumb = m_crumbs[i];
                if (!m_dropPath.empty() && m_dropPath == crumb.path && m_dropSpot) {
                    pen.Fill(crumb.r, 9 * s, {c.accent.r, c.accent.g, c.accent.b, 0.4f});
                }
                const bool hot = m_hot.kind == sCrumb && m_hot.index == (int)i, last = i + 1 == m_crumbs.size();
                if (hot) {
                    pen.Fill(crumb.r, 9 * s, c.Ink(0.08f));
                }
                pen.Text(crumb.name, {crumb.r.left + 7 * s, crumb.r.top, crumb.r.right - 5 * s, crumb.r.bottom}, 12 * s, c.Ink(last ? 0.9f : 0.62f));
                if (!last) {
                    glyphs::Chevron(pen, crumb.r.right + 6 * s, (crumb.r.top + crumb.r.bottom) / 2, 9 * s, c.Ink(0.4f), false);
                }
            }
        }
        pen.Text(m_status, m_statusRect, 12 * s, c.Ink(0.72f), false, Ui::Center);
        if (m_pick) {
            PaintPick(pen, c);
        }
    }

    void PaintSide(Pen& pen, const Palette& c) {
        const float s = m_scale;
        const D2D_RECT_F& r = m_sideRect;
        D2D_RECT_F clip{r.left, r.top + 56 * s, r.right, r.bottom - 46 * s};
        pen.t->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_ALIASED);
        const float left = r.left + 18 * s;
        auto label = [&](PCWSTR text, float y) { pen.Text(text, {left, y - 21 * s, r.right, y - 3 * s}, 11 * s, c.Ink(0.5f), true); };
        if (m_firstDrive > 0) {
            label(T(L"Ulubione"), m_placeRects[0].top);
        }
        label(T(L"Miejsca"), m_placeRects[m_firstDrive].top);
        const std::wstring& at = m_searching ? m_searchRoot : Folder();
        for (size_t i = 0; i < m_places.size(); i++) {
            const D2D_RECT_F& p = m_placeRects[i];
            const PlaceItem& place = m_places[i];
            const bool here = ops::SamePath(place.path, at), drop = m_dropSpot && m_dropPath == place.path;
            if (drop) {
                pen.Fill(p, 10 * s, {c.accent.r, c.accent.g, c.accent.b, 0.4f});
            } else {
                Lit(pen, c, p, sPlace, (int)i, here);
            }
            const float y = (p.top + p.bottom) / 2;
            glyphs::PlaceIcon(pen, place.icon, p.left + 19 * s, y, 16 * s, c.accent);
            pen.Text(place.name, {p.left + 36 * s, p.top, p.right - (place.used >= 0 ? 40 : 8) * s, p.bottom}, 13 * s, c.Ink(here ? 0.96f : 0.84f));
            if (place.used >= 0) {
                const D2D_RECT_F bar{p.right - 36 * s, y - 2 * s, p.right - 8 * s, y + 2 * s};
                pen.Fill(bar, 2 * s, c.Ink(0.14f));
                pen.Fill({bar.left, bar.top, bar.left + std::max(4 * s, (bar.right - bar.left) * place.used), bar.bottom}, 2 * s,
                         place.used > 0.92f ? Color{0.93f, 0.36f, 0.42f} : c.Ink(0.42f));
            }
        }
        pen.t->PopAxisAlignedClip();
        if (m_dropBin) {
            pen.Fill(m_binRect, 10 * s, {c.accent.r, c.accent.g, c.accent.b, 0.4f});
        }
        if (m_pick) {
            return;  // Nothing in the bin can be opened.
        }
        Lit(pen, c, m_binRect, sSide, 0);
        const float y = (m_binRect.top + m_binRect.bottom) / 2;
        glyphs::PlaceIcon(pen, glyphs::Place::Bin, m_binRect.left + 19 * s, y, 16 * s, c.accent);
        pen.Text(T(L"Kosz"), {m_binRect.left + 36 * s, m_binRect.top, m_binRect.right, m_binRect.bottom}, 13 * s, c.Ink(0.84f));
    }

    // ---- The quick look ----

    int PreviewSize() const {
        const D2D_RECT_F r = PreviewBody();
        // In steps, so that it isn't loaded again for every size of the window.
        const int size = (int)std::max(r.right - r.left, r.bottom - r.top);
        return std::clamp((size + 255) / 256 * 256, 256, 1536);
    }
    D2D_RECT_F PreviewRect() const {
        const float s = m_scale, w = Width(), h = Height();
        const float pw = std::min(w - 40 * s, std::max(420 * s, w * 0.74f)), ph = std::min(h - 40 * s, h * 0.84f);
        const float grow = 0.94f + 0.06f * std::clamp(m_preview.shown.x, 0.0f, 1.2f);
        const float cx = w / 2, cy = h / 2;
        return {cx - pw / 2 * grow, cy - ph / 2 * grow, cx + pw / 2 * grow, cy + ph / 2 * grow};
    }
    D2D_RECT_F PreviewBody() const {
        const float s = m_scale;
        const D2D_RECT_F r = PreviewRect();
        return {r.left + 14 * s, r.top + 52 * s, r.right - 14 * s, r.bottom - 42 * s};
    }
    D2D_RECT_F PreviewButton() const {
        const float s = m_scale, width = Ui::Width(T(L"Otwórz"), 13 * s) + 28 * s;
        const D2D_RECT_F r = PreviewRect();
        return {r.right - 12 * s - width, r.top + 11 * s, r.right - 12 * s, r.top + 41 * s};
    }
    std::vector<GlassPanel> SheetPanels(float, float) override {
        if (!m_preview.open && m_preview.shown.x < 0.02f) {
            return {};
        }
        return {{PreviewRect(), 22 * m_scale, 1.9f, std::clamp(m_preview.shown.x, 0.0f, 1.0f)}};
    }
    void PaintSheet(Pen& pen, const Palette& c, float, float) override {
        const float s = m_scale;
        const D2D_RECT_F r = PreviewRect(), body = PreviewBody(), button = PreviewButton();
        const FileEntry& e = m_preview.file;
        pen.Text(Shown(e), {r.left + 20 * s, r.top, button.left - 12 * s, r.top + 52 * s}, 15 * s, c.Ink(0.95f), true);
        pen.Fill(button, 10 * s, m_hotOpen ? c.accent : c.Ink(0.10f));
        pen.Text(T(L"Otwórz"), button, 13 * s, m_hotOpen ? Color{1, 1, 1} : c.Ink(0.9f), false, Ui::Center);
        std::wstring facts = KindOf(e);
        if (e.drive) {
            facts += L"   ·   " + FreeText(e);
        } else if (e.folder) {
            facts += L"   ·   " + files::Count(m_preview.inside, T(L"element"), T(L"elementy"), T(L"elementów"));
        } else {
            facts += L"   ·   " + files::FormatSize(e.size);
        }
        if (!e.drive) {
            facts += L"   ·   " + files::FormatTime(e.time);
        }
        pen.Text(facts, {r.left + 20 * s, r.bottom - 40 * s, r.right - 20 * s, r.bottom - 4 * s}, 12.5f * s, c.Ink(0.62f), false, Ui::Center);
        if (m_preview.isText) {
            pen.Fill(body, 12 * s, {c.back.r, c.back.g, c.back.b, 0.72f});
            D2D_RECT_F text{body.left + 16 * s, body.top + 12 * s, body.right - 16 * s, body.bottom - 8 * s};
            if (IDWriteTextFormat* font = Ui::Font(13 * s, false, Ui::Left, true, L"Consolas")) {
                pen.t->DrawText(m_preview.text.c_str(), (UINT32)std::min<size_t>(m_preview.text.size(), 12000), font, &text, pen.Ink(c.Ink(0.9f)),
                                D2D1_DRAW_TEXT_OPTIONS_CLIP, DWRITE_MEASURING_MODE_NATURAL);
            }
        } else if (e.folder) {
            const float size = std::min({180 * s, body.right - body.left, body.bottom - body.top});
            const float x = (body.left + body.right) / 2, y = (body.top + body.bottom) / 2;
            const D2D_RECT_F icon{x - size / 2, y - size / 2, x + size / 2, y + size / 2};
            m_art.Begin();
            PaintFolder(pen, e, icon, 1);
        } else if (!PreviewPicture()) {
            const float x = (body.left + body.right) / 2, y = (body.top + body.bottom) / 2, size = 64 * s;
            glyphs::Document(pen, {x - size, y - size, x + size, y + size}, e.Extension());
        }
    }
    // The large one, or for the first moment what's in the folder's view.
    const Thumbs::Picture* PreviewPicture() {
        const FileEntry& e = m_preview.file;
        const bool large = Thumbs::HasThumbnail(e.Extension());
        const Thumbs::Picture* picture = m_thumbs.Get(m_surface->Device(), e, large ? PreviewSize() : 256, large);
        return picture && picture->view ? picture : nullptr;
    }
    void PaintSheetPictures(GlassPainter& painter) override {
        const FileEntry& e = m_preview.file;
        if (m_preview.isText || e.folder) {
            return;
        }
        const D2D_RECT_F body = PreviewBody();
        const bool large = Thumbs::HasThumbnail(e.Extension());
        const Thumbs::Picture* picture = PreviewPicture();
        if (picture && picture->view) {
            // Small pictures aren't blown up.
            const float w = std::min(body.right - body.left, (float)picture->width * (large ? 1.0f : 2.0f));
            const float h = std::min(body.bottom - body.top, (float)picture->height * (large ? 1.0f : 2.0f));
            const float x = (body.left + body.right) / 2, y = (body.top + body.bottom) / 2;
            painter.Picture(Fit({x - w / 2, y - h / 2, x + w / 2, y + h / 2}, *picture), picture->view.Get(), std::clamp(m_preview.shown.x, 0.0f, 1.0f));
        }
    }

    // ---- Moving ----

    bool Animate(float dt) override {
        bool moving = false;
        if (m_wantRename) {
            m_wantRename = false;
            Rename();
        }
        if (m_revealFocus) {
            m_revealFocus = false;
            Pane& pane = Active();
            if (pane.focus >= 0) {
                const D2D_RECT_F r = ItemRect(m_active, pane.focus);
                const float top = r.top + pane.scroll.x - Top(), bottom = r.bottom + pane.scroll.x - Top(), room = Bottom() - Top();
                pane.scrollTo = top < pane.scrollTo ? top : bottom > pane.scrollTo + room ? bottom - room : pane.scrollTo;
            }
        }
        if (m_revealPane) {
            m_revealPane = false;
            m_acrossTo = 1e9f;
        }
        const float columns = (m_panes.size() + 1) * ColumnWidth();
        m_acrossTo = ShownView() == kColumns ? std::clamp(m_acrossTo, 0.0f, std::max(0.0f, columns - (Width() - Left()))) : 0;
        auto step = [&](Spring& spring, float to, float near_, float stiff = 520, float damp = 46) {
            if (spring.IsAt(to, near_)) {
                if (spring.x != to) {
                    spring = {to, 0};
                    Invalidate();
                }
                return;
            }
            spring.Step(to, stiff, damp, dt);
            moving = true;
        };
        step(m_across, m_acrossTo, 0.3f);
        for (auto& pane : m_panes) {
            pane->scrollTo = std::clamp(pane->scrollTo, 0.0f, MaxScroll(*pane));
            step(pane->scroll, pane->scrollTo, 0.3f);
        }
        step(m_preview.shown, m_preview.open ? 1.0f : 0.0f, 0.004f, 700, 44);
        return moving;
    }

    D2D_RECT_F ScrollBar(int p) const {
        const Pane& pane = *m_panes[p];
        const float most = MaxScroll(pane);
        if (most < 1) {
            return {};
        }
        const D2D_RECT_F r = PaneRect(p);
        const float room = r.bottom - r.top, size = std::max(30 * m_scale, room * room / (room + most));
        const float at = r.top + pane.scroll.x / most * (room - size), right = r.right - (ShownView() == kColumns ? 3 : 4) * m_scale;
        return {right - 5 * m_scale, at, right, at + size};
    }

    D2D_RECT_F Band() const {
        const Pane& pane = Active();
        const float y0 = m_bandY - pane.scroll.x, x0 = m_bandX;
        return {std::min(x0, m_mouseX), std::min(y0, m_mouseY), std::max(x0, m_mouseX), std::max(y0, m_mouseY)};
    }

    // ---- The mouse ----

    Spot SpotAt(float x, float y) const {
        for (size_t i = m_spots.size(); i-- > 0;) {
            if (In(m_spots[i].r, x, y)) {
                return m_spots[i];
            }
        }
        return {};
    }
    bool OnGlass(float x, float y) const {
        return std::any_of(m_glass.begin(), m_glass.end(), [&](auto& panel) { return In(panel.rect, x, y); });
    }

    bool IsCaption(float x, float y) override {
        // The glass at the top, and what's between it.
        const bool top = y < 58 * m_scale;
        return top && !m_preview.open && !SpotAt(x, y).kind;
    }

    void MouseDown(float x, float y, int clicks) override {
        m_mouseX = x, m_mouseY = y;
        m_pressed = {};
        m_pressItem = -1;
        if (m_preview.open) {
            if (In(PreviewButton(), x, y)) {
                m_preview.open = false;
                Open(m_preview.file);
            } else if (!In(PreviewRect(), x, y)) {
                m_preview.open = false;
            }
            Invalidate();
            return;
        }
        if (m_edit == eRename && In(m_fieldRect, x, y)) {
            clicks > 1 ? m_field.SelectAll() : m_field.Press(x, KeyDown(VK_SHIFT));
            m_fieldDrag = true;
            Invalidate();
            return;
        }
        if (m_edit == eAddress && In(m_pathRect, x, y)) {
            clicks > 1 ? m_field.SelectAll() : m_field.Press(x, KeyDown(VK_SHIFT));
            m_fieldDrag = true;
            Invalidate(false);
            return;
        }
        const Spot spot = SpotAt(x, y);
        if (spot.kind == sName) {
            if (m_edit != eName) {
                CloseEdit(true);
                m_edit = eName;
            }
            clicks > 1 ? m_name.SelectAll() : m_name.Press(x, KeyDown(VK_SHIFT));
            m_fieldDrag = m_blink = true;
            Invalidate(false);
            return;
        }
        if (spot.kind == sSearch) {
            if (m_edit != eSearch) {
                CloseEdit(true);
                m_edit = eSearch;
                m_search.SelectAll();
            } else {
                clicks > 1 ? m_search.SelectAll() : m_search.Press(x, KeyDown(VK_SHIFT));
                m_fieldDrag = true;
            }
            m_blink = true;
            Invalidate();
            return;
        }
        CloseEdit(true);
        if (spot.kind) {
            m_pressed = spot;
            return;
        }
        if (OnGlass(x, y)) {
            if (In(m_pathRect, x, y)) {
                EditAddress();
            }
            return;
        }
        for (int p = 0; p < (int)m_panes.size(); p++) {
            D2D_RECT_F bar = ScrollBar(p);
            if (bar.bottom > bar.top && x >= bar.left - 5 * m_scale && x <= bar.right + 4 * m_scale && y >= Top() && y <= Bottom()) {
                m_scrollPane = p;
                m_scrollGrip = y >= bar.top && y < bar.bottom ? y - bar.top : (bar.bottom - bar.top) / 2;
                DragScroll(y);
                return;
            }
        }
        int pane;
        const int item = ItemAt(x, y, pane);
        const bool ctrl = KeyDown(VK_CONTROL), shift = KeyDown(VK_SHIFT);
        if (pane >= 0 && pane != m_active) {
            m_active = pane;
        }
        if (pane < 0) {
            return;
        }
        Pane& p = Active();
        m_pressX = x, m_pressY = y;
        if (item < 0) {
            if (!ctrl && !shift) {
                std::fill(p.chosen.begin(), p.chosen.end(), (char)0);
                ChoiceChanged();
                m_revealFocus = false;
            }
            m_before = p.chosen;
            m_bandX = x, m_bandY = y + p.scroll.x;
            m_bandReady = true;
            return;
        }
        if (clicks >= 2 && !ctrl && !shift) {
            if (clicks == 2 && !(ShownView() == kColumns && p.items[item].folder)) {
                OpenChosen();
            }
            return;
        }
        m_pressItem = item;
        if (shift && p.anchor >= 0) {
            ChooseRange(item, ctrl);
        } else if (ctrl) {
            p.chosen[item] = !p.chosen[item];
            p.focus = p.anchor = item;
            ChoiceChanged();
        } else if (!p.chosen[item]) {
            ChooseOnly(item);
            m_pressItem = m_active < (int)m_panes.size() ? item : -1;
        } else {
            m_chooseOnUp = true;  // Unless all of it gets dragged away.
        }
    }

    void MouseMove(float x, float y, bool pressed) override {
        m_mouseX = x, m_mouseY = y;
        if (m_preview.open) {
            const bool hot = In(PreviewButton(), x, y);
            if (hot != m_hotOpen) {
                m_hotOpen = hot;
                Invalidate(false);
            }
            return;
        }
        if (pressed && m_fieldDrag) {
            FieldNow().DragTo(x);
            Invalidate(m_edit == eRename);
            return;
        }
        if (pressed && m_scrollPane >= 0) {
            DragScroll(y);
            return;
        }
        if (pressed && (m_bandReady || m_banding)) {
            if (m_banding || std::hypot(x - m_pressX, y - m_pressY) > 5 * m_scale) {
                m_banding = true;
                m_bandReady = false;
                ChooseBand();
            }
            return;
        }
        if (pressed && m_pressItem >= 0 && std::hypot(x - m_pressX, y - m_pressY) > 6 * m_scale) {
            BeginDrag();
            return;
        }
        const Spot hot = pressed ? Spot{} : SpotAt(x, y);
        if (hot.kind != m_hot.kind || hot.index != m_hot.index) {
            m_hot = hot;
            Invalidate(false);
        }
    }

    void MouseUp(float x, float y) override {
        if (m_chooseOnUp && m_pressItem >= 0 && !m_dragging) {
            ChooseOnly(m_pressItem);
        }
        const Spot spot = m_pressed;
        m_pressed = {};
        m_chooseOnUp = m_bandReady = m_fieldDrag = false;
        m_pressItem = -1;
        if (m_banding || m_scrollPane >= 0) {
            m_banding = false;
            m_scrollPane = -1;
            Invalidate();
        }
        if (spot.kind && In(spot.r, x, y)) {
            Click(spot);
        }
    }

    void Click(const Spot& spot) {
        const float s = m_scale;
        // A disk can be gone, or the folder another one, since the button went down.
        if (spot.index >= (int)(spot.kind == sPlace ? m_places.size() : spot.kind == sCrumb ? m_crumbs.size() : 1000)) {
            return;
        }
        switch (spot.kind) {
            case sBack: Back(-1); break;
            case sForward: Back(1); break;
            case sView: SetView(spot.index); break;
            case sMore: OpenMenu(MainMenu(), m_moreRect.right, m_moreRect.bottom + 6 * s, Ui::Right); break;
            case sClear: StopSearch(); break;
            case sPlace:
                if (m_places[spot.index].path == kAirDropPlace) {
                    airdrop::OpenWindow({});
                } else if (KeyDown(VK_CONTROL)) {
                    OpenFilesWindow(m_places[spot.index].path);
                } else if (m_searching || !ops::SamePath(Folder(), m_places[spot.index].path)) {
                    const std::wstring path = m_places[spot.index].path;
                    CutPanes(m_view == kColumns ? 0 : m_panes.size());  // A place starts the columns anew.
                    Go(path);
                }
                break;
            case sSide: Do(cBin); break;
            case sOk: Pick(); break;
            case sCancel: PostMessageW(m_window, WM_CLOSE, 0, 0); break;
            case sChoice: ChooseFrom(spot.index); break;
            case sNew: NewFolder(); break;
            case sCrumb: {
                const std::wstring path = m_crumbs[spot.index].path, from = Folder();
                if (m_searching || !ops::SamePath(path, from)) {
                    Go(path, true, ops::SamePath(files::ParentOf(from), path) ? from : L"");
                }
                break;
            }
            case sHeader: SortBy_(spot.index, true); break;
        }
    }

    void DragScroll(float y) {
        Pane& pane = *m_panes[m_scrollPane];
        const D2D_RECT_F bar = ScrollBar(m_scrollPane);
        const float room = Bottom() - Top() - (bar.bottom - bar.top);
        pane.scrollTo = std::clamp((y - m_scrollGrip - Top()) / std::max(1.0f, room), 0.0f, 1.0f) * MaxScroll(pane);
        pane.scroll = {pane.scrollTo, 0};
        Invalidate();
    }

    void ChooseBand() {
        Pane& pane = Active();
        if (m_mouseY < Top()) {
            pane.scrollTo -= 14 * m_scale;
        } else if (m_mouseY > Bottom()) {
            pane.scrollTo += 14 * m_scale;
        }
        const D2D_RECT_F band = Band();
        for (int i = 0; i < (int)pane.items.size(); i++) {
            const D2D_RECT_F r = TouchRect(m_active, i);
            const bool in = r.left < band.right && r.right > band.left && r.top < band.bottom && r.bottom > band.top;
            const bool was = i < (int)m_before.size() && m_before[i];
            pane.chosen[i] = in ? !(was && KeyDown(VK_CONTROL)) : was;
            if (in) {
                pane.focus = pane.anchor = i;
            }
        }
        m_statusOld = true;
        Invalidate();
    }

    void RightClick(float x, float y) override {
        if (m_preview.open) {
            return;
        }
        CloseEdit(true);
        const Spot spot = SpotAt(x, y);
        if (spot.kind == sPlace) {
            if (spot.index >= (int)m_places.size()) {
                return;  // Its disk was just taken out.
            }
            const PlaceItem place = m_places[spot.index];
            if (place.path == kAirDropPlace) {
                return;
            }
            MenuEntries m;
            MenuEntry window;
            window.text = T(L"Otwórz w nowym oknie");
            window.action = [path = place.path] { OpenFilesWindow(path); };
            m.push_back(window);
            if (place.own) {
                MenuEntry remove;
                remove.text = T(L"Usuń z panelu bocznego");
                remove.action = [this, path = place.path] { Pin(path, false); };
                m.push_back(remove);
            }
            OpenMenu(std::move(m), x, y, Ui::Left);
            return;
        }
        if (spot.kind == sSide) {
            OpenMenu({EntryOf(cBin, T(L"Otwórz")), EntryOf(cEmptyBin, T(L"Opróżnij kosz..."))}, x, y, Ui::Left);
            return;
        }
        if (OnGlass(x, y)) {
            return;
        }
        int pane;
        const int item = ItemAt(x, y, pane);
        if (pane >= 0) {
            m_active = pane;
        }
        if (item < 0) {
            Pane& p = Active();
            std::fill(p.chosen.begin(), p.chosen.end(), (char)0);
            ChoiceChanged();
            m_revealFocus = false;
        } else if (!Active().chosen[item]) {
            ChooseOnly(item);
        }
        OpenMenu(ContextMenu(), x, y, Ui::Left);
    }

    void Wheel(float steps, bool sideways) override {
        if (m_preview.open) {
            return;
        }
        if (KeyDown(VK_CONTROL) && ShownView() == kIcons) {
            SetIconSize(m_iconSize + (steps > 0 ? 16 : -16));
            return;
        }
        POINT p;
        GetCursorPos(&p);
        ScreenToClient(m_window, &p);
        const float x = (float)p.x, y = (float)p.y;
        if (SideShown() && In(m_sideRect, x, y)) {
            m_sideScroll = std::clamp(m_sideScroll - steps * 60 * m_scale, 0.0f, m_sideMax);
            Invalidate(false);
            return;
        }
        if (ShownView() == kColumns && (sideways || KeyDown(VK_SHIFT))) {
            m_acrossTo += (sideways ? 1 : -1) * steps * 120 * m_scale;
        } else if (const int pane = PaneAt(x); pane >= 0) {
            m_panes[pane]->scrollTo -= steps * (ShownView() == kIcons ? CellHeight() * 0.8f : 3 * RowHeight());
        }
        Invalidate();
    }

    HCURSOR Cursor(float x, float y) override {
        const bool text = !m_preview.open && ((m_edit == eRename && In(m_fieldRect, x, y)) || (m_edit == eAddress && In(m_pathRect, x, y)) ||
                                             SpotAt(x, y).kind == sName || (SpotAt(x, y).kind == sSearch && m_searchRect.right - m_searchRect.left > 60 * m_scale));
        return LoadCursorW(nullptr, text ? IDC_IBEAM : IDC_ARROW);
    }

    // ---- The keyboard ----

    void Key(WPARAM key) override {
        const bool ctrl = KeyDown(VK_CONTROL), shift = KeyDown(VK_SHIFT), alt = KeyDown(VK_MENU);
        if (m_edit != eNone) {
            TextField& field = FieldNow();
            m_blink = true;
            if (m_edit == eName && (key == VK_ESCAPE || key == VK_RETURN)) {
                key == VK_RETURN ? Pick() : (void)PostMessageW(m_window, WM_CLOSE, 0, 0);
                return;
            }
            if (key == VK_ESCAPE) {
                m_edit == eSearch ? StopSearch() : CloseEdit(false);
                Invalidate();
                return;
            }
            if (key == VK_RETURN || (m_edit == eSearch && key == VK_DOWN)) {
                const bool search = m_edit == eSearch;
                CloseEdit(true);
                if (search) {
                    if (!m_searching) {
                        StartSearch();
                    }
                    if (!Active().items.empty() && Active().focus < 0) {
                        ChooseOnly(0);
                    }
                }
                return;
            }
            if (key == VK_TAB) {
                CloseEdit(true);
                return;
            }
            const std::wstring before = field.text;
            if (field.Key(m_window, key)) {
                FieldChanged(before != field.text);
            }
            return;
        }
        if (m_preview.open && (key == VK_ESCAPE || key == VK_SPACE)) {
            TogglePreview();
            return;
        }
        if (alt) {
            switch (key) {
                case VK_LEFT: Back(-1); break;
                case VK_RIGHT: Back(1); break;
                case VK_UP: Up(); break;
                case VK_RETURN: Properties(); break;
                case 'D': EditAddress(); break;
            }
            return;
        }
        if (ctrl) {
            switch (key) {
                case 'A': Do(cAll); return;
                case 'C': shift ? CopyPath() : Copy(false); return;
                case 'X': Copy(true); return;
                case 'V': Paste(Folder()); return;
                case 'Z': Undo(); return;
                case 'N': shift ? NewFolder() : Do(cNewWindow); return;
                case 'W': Do(cClose); return;
                case 'F': case 'E': Do(cFind); return;
                case 'L': EditAddress(); return;
                case 'H': Do(cHidden); return;
                case 'B': Do(cSide); return;
                case '1': case '2': case '3': SetView((int)key - '1'); return;
                case '0': case VK_NUMPAD0: SetIconSize(64); return;
                case VK_OEM_PLUS: case VK_ADD: Do(cBigger); return;
                case VK_OEM_MINUS: case VK_SUBTRACT: Do(cSmaller); return;
            }
        }
        switch (key) {
            case VK_RETURN: OpenChosen(); return;
            case VK_F2: Rename(); return;
            case VK_F3: Do(cFind); return;
            case VK_F5: Do(cReload); return;
            case VK_BACK: Up(); return;
            case VK_DELETE: Delete(shift); return;
            case VK_ESCAPE:
                if (m_searching) {
                    StopSearch();
                } else if (m_pick) {
                    PostMessageW(m_window, WM_CLOSE, 0, 0);
                } else {
                    std::fill(Active().chosen.begin(), Active().chosen.end(), (char)0);
                    ChoiceChanged();
                }
                return;
            case VK_SPACE:
                if (Seconds() - m_typedAt > 1) {
                    TogglePreview();
                }
                return;
            case VK_APPS: {
                const Pane& pane = Active();
                D2D_RECT_F r{Left() + 30 * m_scale, Top() + 10 * m_scale, 0, Top() + 20 * m_scale};
                if (pane.focus >= 0 && !Chosen().empty()) {
                    r = ItemRect(m_active, pane.focus);
                }
                OpenMenu(ContextMenu(), r.left + 30 * m_scale, (r.top + r.bottom) / 2, Ui::Left);
                return;
            }
        }
        MoveFocus(key, shift);
    }

    // The item above or below, also in another group.
    int NextRow(const Pane& pane, int from, int step) const {
        const int n = (int)pane.items.size();
        if (from < 0) {
            return 0;
        }
        int column, other, best = from;
        const float y = DownTo(pane, from, column);
        float row = -1;
        for (int i = from + step; i >= 0 && i < n; i += step) {
            const float down = DownTo(pane, i, other);
            if (down == y) {
                continue;
            }
            if (row >= 0 && down != row) {
                break;
            }
            if (row < 0 || std::abs(other - column) < std::abs(m_nextColumn - column)) {
                best = i;
                m_nextColumn = other;
            }
            row = down;
        }
        return best;
    }
    void MoveFocus(WPARAM key, bool shift) {
        Pane& pane = Active();
        const int n = (int)pane.items.size(), per = PerRow();
        const float high = RowOf();
        const int page = std::max(1, (int)((Bottom() - Top()) / high) - 1) * per;
        int to = pane.focus;
        if (ShownView() == kColumns && (key == VK_LEFT || key == VK_RIGHT)) {
            if (key == VK_LEFT && m_active > 0) {
                m_active--;
                ChoiceChanged();
            } else if (key == VK_RIGHT && m_active + 1 < (int)m_panes.size() && !m_panes[m_active + 1]->items.empty()) {
                m_active++;
                ChooseOnly(std::max(0, Active().focus));
            }
            return;
        }
        switch (key) {
            case VK_LEFT: to = ShownView() == kIcons ? to - 1 : to; break;
            case VK_RIGHT: to = ShownView() == kIcons ? to + 1 : to; break;
            case VK_UP: to = pane.groups.empty() ? (to - per >= 0 ? to - per : to) : NextRow(pane, to, -1); break;
            case VK_DOWN: to = !pane.groups.empty() ? NextRow(pane, to, 1) : to < 0 ? 0 : to + per < n ? to + per : (to / per < (n - 1) / per ? n - 1 : to); break;
            case VK_HOME: to = 0; break;
            case VK_END: to = n - 1; break;
            case VK_PRIOR: to = std::max(to - page, 0); break;
            case VK_NEXT: to = std::min(to + page, n - 1); break;
            default: return;
        }
        if (n == 0) {
            return;
        }
        to = std::clamp(to, 0, n - 1);
        shift && pane.anchor >= 0 ? ChooseRange(to, false) : ChooseOnly(to);
    }

    void Char(wchar_t ch) override {
        if ((KeyDown(VK_CONTROL) && !KeyDown(VK_MENU)) || ch < 32) {
            return;
        }
        if (m_edit != eNone) {
            if (FieldNow().Char(ch)) {
                m_blink = true;
                FieldChanged(true);
            }
            return;
        }
        // Typing goes to the file that starts like that.
        const double now = Seconds();
        if (now - m_typedAt > 1) {
            m_typed.clear();
            if (ch == L' ') {
                return;
            }
        }
        m_typedAt = now;
        m_typed += ch;
        const std::wstring typed = files::Fold(m_typed);
        const Pane& pane = Active();
        for (size_t i = 0; i < pane.items.size(); i++) {
            if (files::Fold(pane.items[i].name).starts_with(typed)) {
                ChooseOnly((int)i);
                break;
            }
        }
    }
    TextField& FieldNow() { return m_edit == eSearch ? m_search : m_edit == eName ? m_name : m_field; }
    void FieldChanged(bool text) {
        if (m_edit == eSearch && text) {
            SetTimer(m_window, kSearchSoon, 220, nullptr);
        }
        const TextField& field = FieldNow();
        const D2D_RECT_F& r = m_edit == eSearch ? m_searchRect : m_edit == eName ? m_nameRect : m_edit == eAddress ? m_pathRect : m_fieldRect;
        PlaceIme(field.CaretX(), r.top + 6 * m_scale);
        Invalidate(m_edit == eRename);
    }

    // ---- Dragging files, out of here and into it ----

    void BeginDrag() {
        if (Folder() == files::kBin) {
            return;
        }
        const std::vector<std::wstring> paths = ChosenPaths();
        m_pressItem = -1;
        ComPtr<IDataObject> data = ops::DataOf(paths);
        if (!data) {
            return;
        }
        m_dragging = true;
        DWORD effect = 0;
        SHDoDragDrop(m_window, data.Get(), nullptr, DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK, &effect);
        m_dragging = false;
        m_chooseOnUp = false;
        SetTimer(m_window, kReloadSoon, 300, nullptr);
    }

    // The folder that would get what's dropped there. Empty if there's none.
    std::wstring DropFolder(POINTL at) {
        POINT p{at.x, at.y};
        ScreenToClient(m_window, &p);
        const float x = (float)p.x, y = (float)p.y;
        m_dropSpot = m_dropBin = false;
        const Spot spot = SpotAt(x, y);
        if ((spot.kind == sPlace && spot.index >= (int)m_places.size()) || (spot.kind == sCrumb && spot.index >= (int)m_crumbs.size())) {
            return L"";
        }
        if (spot.kind == sPlace || spot.kind == sCrumb) {
            m_dropSpot = true;
            const std::wstring path = spot.kind == sPlace ? m_places[spot.index].path : m_crumbs[spot.index].path;
            return files::IsReal(path) ? path : L"";
        }
        if (spot.kind == sSide) {
            m_dropBin = true;
            return L"";
        }
        if (OnGlass(x, y)) {
            return L"";
        }
        int pane;
        const int item = ItemAt(x, y, pane);
        if (pane < 0) {
            return CanWrite() ? Folder() : L"";
        }
        const Pane& target = *m_panes[pane];
        if (item >= 0 && target.items[item].folder) {
            const std::wstring& path = target.items[item].path;
            if (std::none_of(m_dropFiles.begin(), m_dropFiles.end(), [&](auto& f) { return ops::SamePath(f, path); })) {
                return path;
            }
        }
        return !files::IsReal(target.path) || m_searching ? L"" : target.path;
    }
    DWORD DropEffect(DWORD keys, POINTL at, DWORD allowed) {
        const std::wstring was = m_dropPath, folder = DropFolder(at);
        DWORD effect = DROPEFFECT_NONE;
        if (m_dropBin) {
            effect = allowed & DROPEFFECT_MOVE && !m_dropFiles.empty() ? DROPEFFECT_MOVE : DROPEFFECT_NONE;
        } else if (!folder.empty()) {
            effect = m_dropFiles.empty() ? (allowed & DROPEFFECT_COPY ? DROPEFFECT_COPY : allowed & DROPEFFECT_MOVE)
                                         : ops::DefaultEffect(m_dropFiles, folder, keys, allowed);
            // Moving something to where it is does nothing.
            if (effect == DROPEFFECT_MOVE && !m_dropFiles.empty() &&
                std::all_of(m_dropFiles.begin(), m_dropFiles.end(), [&](auto& f) { return ops::SamePath(files::ParentOf(f), folder); })) {
                effect = DROPEFFECT_NONE;
            }
            if (std::any_of(m_dropFiles.begin(), m_dropFiles.end(), [&](auto& f) { return ops::IsInside(folder, f); })) {
                effect = DROPEFFECT_NONE;
            }
        }
        m_dropPath = effect ? folder : L"";
        if (m_dropPath != was) {
            m_dropSince = Seconds();
            Invalidate();
        } else if (!m_dropPath.empty() && Seconds() - m_dropSince > 1.1 && !ops::SamePath(m_dropPath, Folder())) {
            // Held over a folder: it opens.
            m_dropSince = Seconds() + 1;
            Go(std::wstring(m_dropPath));
        }
        DrawNow();
        return effect;
    }

    STDMETHODIMP QueryInterface(REFIID id, void** out) override {
        if (id == IID_IUnknown || id == IID_IDropTarget) {
            *out = static_cast<IDropTarget*>(this);
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    // It lives as long as the window.
    STDMETHODIMP_(ULONG) AddRef() override { return 2; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }

    STDMETHODIMP DragEnter(IDataObject* data, DWORD keys, POINTL at, DWORD* effect) override {
        m_dropFiles = ops::PathsIn(data);
        *effect = DropEffect(keys, at, *effect);
        if (!m_dropHelper) {
            CoCreateInstance(CLSID_DragDropHelper, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&m_dropHelper));
        }
        if (m_dropHelper) {
            POINT p{at.x, at.y};
            m_dropHelper->DragEnter(m_window, data, &p, *effect);
        }
        return S_OK;
    }
    STDMETHODIMP DragOver(DWORD keys, POINTL at, DWORD* effect) override {
        *effect = DropEffect(keys, at, *effect);
        if (m_dropHelper) {
            POINT p{at.x, at.y};
            m_dropHelper->DragOver(&p, *effect);
        }
        return S_OK;
    }
    STDMETHODIMP DragLeave() override {
        if (m_dropHelper) {
            m_dropHelper->DragLeave();
        }
        EndDrop();
        return S_OK;
    }
    STDMETHODIMP Drop(IDataObject* data, DWORD keys, POINTL at, DWORD* effect) override {
        const DWORD allowed = *effect;
        *effect = DropEffect(keys, at, allowed);
        if (m_dropHelper) {
            POINT p{at.x, at.y};
            m_dropHelper->Drop(data, &p, *effect);
        }
        const std::wstring folder = m_dropPath;
        const std::vector<std::wstring> paths = m_dropFiles;
        const bool bin = m_dropBin;
        EndDrop();
        if (*effect == DROPEFFECT_NONE) {
            return S_OK;
        }
        if (bin) {
            FileJob job;
            job.kind = FileJob::Recycle;
            for (auto& path : paths) {
                job.items.push_back({path, L"", L"", {}});
            }
            FileBrowser::Start(std::move(job));
        } else {
            Bring(data, paths, folder, *effect, keys);
        }
        // We move the files ourselves, so the other side has nothing to delete.
        if (*effect == DROPEFFECT_MOVE) {
            *effect = DROPEFFECT_NONE;
        }
        return S_OK;
    }
    void EndDrop() {
        m_dropPath.clear();
        m_dropFiles.clear();
        m_dropSpot = m_dropBin = false;
        Invalidate();
    }

    // ---- From Windows ----

    void Activated(bool active) override {
        m_awake = active;
        m_blink = active;
        if (active) {
            m_statusOld = true;
        } else if (m_edit == eRename) {
            CloseEdit(true);
        }
    }

    void Relabel() override {
        m_search.placeholder = T(L"Szukaj");
        m_kinds.clear();
        m_statusOld = true;
        LoadPlaces();
        BuildMenu();
    }
    void LostSurface() override { m_thumbs.Clear(); }

    // Goes away together with the dialog it's there for.
    void FollowDialog() {
        HWND dialog = m_pick->dialog.window;
        const bool there = IsWindow(dialog), away = there && dialogs::IsAway(dialog);
        if (!there || (!away && !IsWindowVisible(dialog))) {
            // While its app gets minimized, it can be hidden a moment before that's told.
            if (!there || ++m_pick->unseen > 3) {
                m_left = true;
                PostMessageW(m_window, WM_CLOSE, 0, 0);
            }
            return;
        }
        m_pick->unseen = 0;
        if (away != m_pick->away) {
            // Goes to the side or into the dock with its app, and comes back with it.
            m_pick->away = away;
            if (away) {
                ShowWindow(m_window, SW_HIDE);
            } else if (!m_pick->acceptedAt) {
                if (IsIconic(m_window)) {
                    ShowWindow(m_window, SW_SHOWNOACTIVATE);
                }
                SetWindowPos(m_window, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            }
        }
        if (away) {
            return;
        }
        if (m_pick->acceptedAt) {
            // It asks something first, or didn't take the name.
            if (IsWindowEnabled(dialog) && GetTickCount64() - m_pick->acceptedAt > 700) {
                m_pick->acceptedAt = 0;
                ShowWindow(m_window, SW_SHOWNORMAL);
                ToFront();
            }
            return;
        }
        // Or the window that can't be used until something is chosen.
        const HWND front = GetForegroundWindow();
        if (front && (front == dialog || (!IsWindowEnabled(front) && dialogs::AskedBy(dialog, [&](HWND w) { return w == front; }) == front))) {
            ToFront();
        }
    }
    void ToFront() {
        // Windows lets the one come to the front that had the last input.
        INPUT nothing{};
        nothing.type = INPUT_MOUSE;
        SendInput(1, &nothing, sizeof(nothing));
        SetForegroundWindow(m_window);
    }

    bool Closing() override {
        CloseEdit(false);
        if (m_jobs > 0) {
            // It has to stay until Windows has copied everything.
            m_closeLater = true;
            ShowWindow(m_window, SW_HIDE);
            return false;
        }
        if (m_hunt) {
            m_hunt->stop = true;
        }
        RevokeDragDrop(m_window);
        if (m_pick && !m_pick->pretend && !m_left && IsWindow(m_pick->dialog.window)) {
            m_pick->dialog.Cancel();
        }
        for (auto& pane : m_panes) {
            Unwatch(*pane);
        }
        return true;
    }

    // Furtheris has ended, so File Explorer goes on from here.
    void HandBack() {
        if (m_handedBack || m_closeLater) {
            return;
        }
        m_handedBack = true;
        if (m_pick) {
            m_left = true;  // The dialog of Windows is there again, and stays.
        } else {
            const std::vector<std::wstring> chosen = ChosenPaths();
            const std::wstring what = files::ForExplorer(Folder(), chosen.size() == 1 ? chosen[0] : L"");
            SHELLEXECUTEINFOW info{sizeof(info)};
            info.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
            info.lpFile = L"explorer.exe", info.lpParameters = what.c_str();
            info.nShow = IsIconic(m_window) ? SW_SHOWMINNOACTIVE : SW_SHOWNORMAL;
            if (!ShellExecuteExW(&info)) {
                Log(Format(L"Couldn't go back to File Explorer: error %u", GetLastError()));
                m_handedBack = false;
                return;  // Ours is better than nothing.
            }
        }
        PostMessageW(m_window, WM_CLOSE, 0, 0);
    }

    LRESULT Other(UINT message, WPARAM wParam, LPARAM lParam) override {
        LRESULT result;
        if (message == handback::Message()) {
            HandBack();
            return 0;
        }
        if (ops::SystemMenu::Message(message, wParam, lParam, result)) {
            return result;
        }
        switch (message) {
            case WM_TIMER:
                if (wParam == kBlink) {
                    if (m_edit != eNone && m_awake) {
                        m_blink = !m_blink;
                        Invalidate(m_edit == eRename);
                    }
                    if (m_noteUntil && Seconds() > m_noteUntil) {
                        m_noteUntil = 0;
                        m_statusOld = true;
                        Invalidate(false);
                    }
                } else if (wParam == kPicking) {
                    FollowDialog();
                } else if (wParam == kSearchSoon) {
                    StartSearch();
                } else if (wParam == kReloadSoon) {
                    KillTimer(m_window, kReloadSoon);
                    m_reloading = false;
                    ReloadAll();
                }
                return 0;
            case WM_COMMAND:
                Do(LOWORD(wParam));
                return 0;
            case WM_XBUTTONUP:
                Back(GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? -1 : 1);
                return TRUE;
            case WM_DEVICECHANGE:
                if (wParam == DBT_DEVICEARRIVAL || wParam == DBT_DEVICEREMOVECOMPLETE || wParam == DBT_DEVNODES_CHANGED) {
                    LoadPlaces();
                    if (Folder() == files::kHome) {
                        ReloadAll();
                    }
                    Invalidate(false);
                }
                return TRUE;
            case kThumbs:
                if (m_thumbs.Arrived()) {
                    Invalidate();
                }
                return 0;
            case kLoaded:
                for (size_t i = 0; i < m_panes.size(); i++) {
                    Take(*m_panes[i]);
                }
                return 0;
            case kFound:
                Found();
                return 0;
            case kJobDone:
                Finished(std::unique_ptr<FileResult>((FileResult*)lParam));
                if (m_closeLater && m_jobs == 0) {
                    PostMessageW(m_window, WM_CLOSE, 0, 0);
                }
                return 0;
            case kChanged: {
                PIDLIST_ABSOLUTE* ids = nullptr;
                LONG event = 0;
                if (HANDLE lock = SHChangeNotification_Lock((HANDLE)wParam, (DWORD)lParam, &ids, &event)) {
                    SHChangeNotification_Unlock(lock);
                }
                if (!m_reloading) {
                    m_reloading = true;
                    SetTimer(m_window, kReloadSoon, 250, nullptr);
                }
                return 0;
            }
        }
        return AppWindow::Other(message, wParam, lParam);
    }

    struct Crumb {
        std::wstring path, name;
        float width;
        D2D_RECT_F r{};
    };

    std::vector<GlassPanel> m_glass;
    GlassIcons m_art;
    std::vector<Spot> m_spots;
    Spot m_hot{}, m_pressed{};
    std::vector<Crumb> m_crumbs;
    std::vector<D2D_RECT_F> m_placeRects;
    D2D_RECT_F m_sideRect{}, m_binRect{}, m_navRect{}, m_titleRect{}, m_searchRect{}, m_moreRect{}, m_pathRect{}, m_statusRect{}, m_fieldRect{};
    D2D_RECT_F m_okRect{}, m_cancelRect{}, m_newRect{}, m_nameRect{};
    std::vector<D2D_RECT_F> m_choiceRects;
    mutable int m_nextColumn = 0;
    D2D_RECT_F m_navRects[2]{}, m_viewRects[3]{}, m_headers[4]{};
    float m_sideScroll = 0, m_sideMax = 0;
    std::wstring m_status;

    std::vector<Drawn> m_draws;
    std::unordered_map<std::wstring, std::vector<std::wstring>> m_lines;
    float m_linesWidth = 0;
    std::map<std::wstring, std::wstring> m_kinds;

    Spring m_across;
    float m_acrossTo = 0;
    bool m_awake = true, m_hotOpen = false, m_closeLater = false, m_handedBack = false, m_reloading = false;

    float m_mouseX = -1, m_mouseY = -1, m_pressX = 0, m_pressY = 0, m_bandX = 0, m_bandY = 0, m_scrollGrip = 0;
    int m_pressItem = -1, m_scrollPane = -1;
    bool m_chooseOnUp = false, m_bandReady = false, m_banding = false, m_fieldDrag = false, m_dragging = false;
    std::vector<char> m_before;
    std::wstring m_typed;
    double m_typedAt = 0;

    ComPtr<IDropTargetHelper> m_dropHelper;
    std::vector<std::wstring> m_dropFiles;
    std::wstring m_dropPath;
    double m_dropSince = 0;
    bool m_dropSpot = false, m_dropBin = false;
};
