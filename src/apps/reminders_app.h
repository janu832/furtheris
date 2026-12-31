// Things to do, in lists. The shell rings when one is due.
#pragma once
#include "../core/schedule.h"
#include "ui_app.h"

class RemindersApp : public UiApp {
   public:
    bool Start(const std::wstring&) {
        if (!Create(L"FurtherisReminders", T(L"Przypomnienia"), 820, 580, L"Furtheris.Reminders")) {
            return false;
        }
        Begin();
        Reload();
        m_new.placeholder = T(L"Nowe, np. „jutro 15:00 zadzwonić do mamy”");
        Tick(250);
        return true;
    }
    void Again(const std::wstring&) { ToFront(); }

   private:
    enum Smart { kToday = -1, kPlanned = -2, kAll = -3, kFlagged = -4, kFinished = -5 };
    enum Id { kAdd = 1, kAddList, kShowDone, kNewField, kNameField, kNoteField, kSmart = 10, kLists = 40, kChecks = 1000, kRows = 101000, kDates = 201000, kFlags = 301000 };
    static constexpr float kSideWidth = 236;
    static constexpr Color kColors[] = {{0.20f, 0.52f, 0.98f}, {0.98f, 0.58f, 0.15f}, {0.96f, 0.30f, 0.30f}, {0.22f, 0.76f, 0.42f}, {0.62f, 0.40f, 0.95f}, {0.98f, 0.78f, 0.18f}, {0.95f, 0.38f, 0.62f}, {0.20f, 0.70f, 0.80f}};

    float Side() const override { return kSideWidth; }
    V2 LeastSize() const override { return {620, 400}; }

    void Reload() {
        m_changedAt = schedule::ChangedAt(schedule::Reminders::Path());
        m_data.Load();
        if (m_chosen > 0 && std::none_of(m_data.lists.begin(), m_data.lists.end(), [&](auto& list) { return list.id == m_chosen; })) {
            m_chosen = kAll;
        }
        if (m_editing && !m_data.Find(m_editing)) {
            m_editing = 0;
            Focus(nullptr);
        }
        Invalidate();
    }
    void Save() {
        m_data.Save();
        m_changedAt = schedule::ChangedAt(schedule::Reminders::Path());
        Invalidate();
    }
    void Ticked() override {
        if (schedule::ChangedAt(schedule::Reminders::Path()) != m_changedAt) {
            Reload();  // Also while one is edited, or it would ring again once something is saved.
        }
        const long long minute = schedule::WallNow() / 60;
        if (minute != m_minute) {
            m_minute = minute;  // Something may be late now.
            Invalidate();
        }
    }

    // ---- What's in a list ----

    bool Belongs(const schedule::Reminder& r, int list) const {
        const long long tomorrow = schedule::Midnight(schedule::WallNow()) + schedule::kDay;
        switch (list) {
            case kToday: return !r.done && r.due && r.due < tomorrow;
            case kPlanned: return !r.done && r.due;
            case kAll: return !r.done;
            case kFlagged: return !r.done && r.flag;
            case kFinished: return r.done;
            default: return r.list == list && (!r.done || m_showDone || m_leaving.contains(r.id));
        }
    }
    int Count(int list) const {
        return (int)std::count_if(m_data.all.begin(), m_data.all.end(), [&](auto& r) { return Belongs(r, list) && (list <= 0 || !r.done); });
    }
    std::wstring NameOf(int list) const {
        switch (list) {
            case kToday: return T(L"Dziś");
            case kPlanned: return T(L"Zaplanowane");
            case kAll: return T(L"Wszystkie");
            case kFlagged: return T(L"Z flagą");
            case kFinished: return T(L"Ukończone");
        }
        for (auto& one : m_data.lists) {
            if (one.id == list) {
                return one.name;
            }
        }
        return L"";
    }
    Color ColorOf(int list) const {
        switch (list) {
            case kToday: return kColors[0];
            case kPlanned: return kColors[2];
            case kAll: return {0.45f, 0.48f, 0.55f};
            case kFlagged: return kColors[1];
            case kFinished: return kColors[3];
        }
        for (auto& one : m_data.lists) {
            if (one.id == list) {
                return kColors[std::clamp(one.color, 0, 7)];
            }
        }
        return kColors[0];
    }

    // ---- What it looks like ----

    static void Sign(Pen& pen, int list, float x, float y, float s, Color ink) {
        switch (list) {
            case kToday:
            case kPlanned:
                pen.Stroke({x - 6 * s, y - 5 * s, x + 6 * s, y + 6 * s}, 2 * s, ink, 1.4f * s);
                pen.Line(x - 5.6f * s, y - 1.8f * s, x + 5.6f * s, y - 1.8f * s, ink, 1.4f * s);
                pen.Line(x - 3 * s, y - 7 * s, x - 3 * s, y - 4 * s, ink, 1.4f * s);
                pen.Line(x + 3 * s, y - 7 * s, x + 3 * s, y - 4 * s, ink, 1.4f * s);
                if (list == kToday) {
                    pen.Dot(x, y + 2 * s, 1.7f * s, ink);
                }
                break;
            case kFlagged:
                pen.Path({{x - 4 * s, y + 7 * s}, {x - 4 * s, y - 6 * s}, {x + 5.6f * s, y - 3 * s}, {x - 4 * s, y + 0.6f * s}}, false, ink, 1.6f * s);
                break;
            case kFinished:
                glyphs::Check(pen, x, y, 13 * s, ink);
                break;
            case kAll:
                pen.Path({{x - 6.5f * s, y + 1 * s}, {x - 4 * s, y - 5.5f * s}, {x + 4 * s, y - 5.5f * s}, {x + 6.5f * s, y + 1 * s}, {x + 6.5f * s, y + 5.5f * s}, {x - 6.5f * s, y + 5.5f * s}}, true, ink, 1.4f * s);
                pen.Path({{x - 6.5f * s, y + 1 * s}, {x - 2.5f * s, y + 1 * s}, {x, y + 3 * s}, {x + 2.5f * s, y + 1 * s}, {x + 6.5f * s, y + 1 * s}}, false, ink, 1.4f * s);
                break;
            default:
                for (int i = -1; i <= 1; i++) {
                    pen.Dot(x - 4.6f * s, y + i * 4 * s, 1.1f * s, ink);
                    pen.Line(x - 1.6f * s, y + i * 4 * s, x + 5.4f * s, y + i * 4 * s, ink, 1.4f * s);
                }
        }
    }

    void Top(Pen& pen, const Palette& c, float w) override {
        const float s = m_scale, y = m_barHeight / 2;
        const float left = kSideWidth * s;
        // The side: big tiles, and own lists.
        static constexpr int smart[] = {kToday, kPlanned, kAll, kFlagged};
        const float pad = 12 * s, gap = 8 * s, tw = (left - 2 * pad - gap) / 2, th = 62 * s;
        float top = m_barHeight + 2 * s;
        for (int i = 0; i < 4; i++) {
            const float x = pad + i % 2 * (tw + gap), ty = top + i / 2 * (th + gap);
            const D2D_RECT_F r{x, ty, x + tw, ty + th};
            const bool on = m_chosen == smart[i];
            const Color color = ColorOf(smart[i]);
            pen.Fill(r, 13 * s, on ? color : c.Ink(c.dark ? (IsHot(kSmart + i) ? 0.13f : 0.09f) : IsHot(kSmart + i) ? 0.10f : 0.07f));
            pen.Dot(x + 22 * s, ty + 21 * s, 13 * s, on ? Color{1, 1, 1} : color);
            Sign(pen, smart[i], x + 22 * s, ty + 21 * s, s, on ? color : Color{1, 1, 1});
            pen.Text(Format(L"%d", Count(smart[i])), {x, ty + 5 * s, x + tw - 12 * s, ty + 37 * s}, 21 * s, on ? Color{1, 1, 1} : c.Ink(0.95f), true, Ui::Right);
            pen.Text(NameOf(smart[i]), {x + 10 * s, ty + 36 * s, x + tw - 6 * s, ty + 58 * s}, 12.5f * s, on ? Color{1, 1, 1} : c.Ink(0.62f), true);
            Area(r, kSmart + i, [this, i] { Go(smart[i]); });
        }
        top += 2 * (th + gap) + 8 * s;
        pen.Text(T(L"Moje listy"), {pad + 6 * s, top, left, top + 24 * s}, 11.5f * s, c.Ink(0.50f), true);
        RoundButton(pen, c, left - 24 * s, top + 12 * s, 24 * s, kAddList, [&](float x, float y0, Color ink) { Plus(pen, x, y0, 5 * s, ink, 1.6f * s); }, [this] { AddList(); });
        top += 28 * s;
        auto row = [&](int list, int id) {
            const D2D_RECT_F r{pad - 2 * s, top, left - pad + 2 * s, top + 34 * s};
            const bool on = m_chosen == list;
            if (on || IsHot(id)) {
                pen.Fill(r, 8 * s, c.Ink(on ? (c.dark ? 0.17f : 0.11f) : 0.05f));
            }
            pen.Dot(r.left + 19 * s, top + 17 * s, 11 * s, ColorOf(list));
            Sign(pen, list, r.left + 19 * s, top + 17 * s, 0.82f * s, {1, 1, 1});
            if (list > 0 && m_naming == list) {
                PaintField(pen, c, m_name, {r.left + 38 * s, top + 4 * s, r.right - 8 * s, top + 30 * s}, 14 * s, kNameField);
            } else {
                pen.Text(NameOf(list), {r.left + 38 * s, top, r.right - 34 * s, top + 34 * s}, 14 * s, c.Ink(0.93f));
                pen.Text(Format(L"%d", Count(list)), {r.left, top, r.right - 10 * s, top + 34 * s}, 12.5f * s, c.Ink(0.48f), false, Ui::Right);
                Area(r, id, [this, list] { Go(list); }, list > 0 ? std::function<void()>([this, list] { ListMenu(list); }) : nullptr);
            }
            top += 36 * s;
        };
        for (int i = 0; i < (int)m_data.lists.size(); i++) {
            row(m_data.lists[i].id, kLists + i);
        }
        top += 10 * s;
        row(kFinished, kSmart + 5);

        // The bar.
        const Color color = ColorOf(m_chosen);
        if (m_scroll.x > 30 * s) {
            pen.Text(NameOf(m_chosen), {left + 24 * s, 0, w - 90 * s, m_barHeight}, 15 * s, {color.r, color.g, color.b, std::min(1.0f, (m_scroll.x - 30 * s) / (20 * s))}, true);
        }
        if (m_chosen > 0) {
            RoundButton(pen, c, w - 60 * s, y, 32 * s, kShowDone, [&](float x, float y0, Color ink) {
                pen.Arc(x, y0, 7 * s, 0, 2 * glyphs::kPi, ink, 1.4f * s);
                glyphs::Check(pen, x, y0, 9 * s, ink);
            }, [this] { m_showDone = !m_showDone, Invalidate(); }, m_showDone);
        }
        if (m_chosen != kFinished) {
            RoundButton(pen, c, w - 24 * s, y, 32 * s, kAdd, [&](float x, float y0, Color ink) { Plus(pen, x, y0, 6.5f * s, ink, 1.7f * s); }, [this] { m_scrollTo = 0, StopEditing(), Focus(&m_new); });
        }
    }

    // "Dziś, 15:00".
    static std::wstring DueText(const schedule::Reminder& r) {
        const long long today = schedule::Midnight(schedule::WallNow()), days = (schedule::Midnight(r.due) - today) / schedule::kDay;
        const SYSTEMTIME t = schedule::FromWall(r.due);
        std::wstring text;
        if (days == 0 || days == 1 || days == -1) {
            text = days == 0 ? T(L"Dziś") : days == 1 ? T(L"Jutro") : T(L"Wczoraj");
        } else {
            WCHAR date[64] = L"";
            GetDateFormatEx(IsPolish() ? L"pl-PL" : L"en-US", 0, &t, days > 0 && days < 7 ? L"dddd" : L"d MMM", date, ARRAYSIZE(date), nullptr);
            text = date;
            if (!text.empty()) {
                text[0] = (wchar_t)(ULONG_PTR)CharUpperW((PWSTR)(ULONG_PTR)text[0]);
            }
        }
        return r.timed ? text + Format(L", %d:%02d", t.wHour, t.wMinute) : text;
    }

    void Page(Pen& pen, const Palette& c, float w, float h) override {
        const float s = m_scale, left = kSideWidth * s + 24 * s, right = w - 24 * s;
        const Color color = ColorOf(m_chosen);
        float y = m_barHeight - 4 * s - m_scroll.x;
        pen.Text(NameOf(m_chosen), {left, y, right - 60 * s, y + 44 * s}, 28 * s, color, true);
        pen.Text(Format(L"%d", Count(m_chosen)), {left, y, right, y + 44 * s}, 28 * s, color, false, Ui::Right);
        y += 54 * s;
        if (m_chosen != kFinished) {
            const D2D_RECT_F r{left, y, right, y + 40 * s};
            pen.Fill(r, 12 * s, c.Ink(c.dark ? 0.07f : 0.045f));
            pen.Arc(left + 20 * s, y + 20 * s, 9 * s, 0, 2 * glyphs::kPi, c.Ink(0.28f), 1.5f * s);
            PaintField(pen, c, m_new, {left + 40 * s, y, right - 12 * s, y + 40 * s}, 14.5f * s, kNewField, false);
            y += 52 * s;
        }
        // The soonest first, those without a date after them, and what's done last.
        std::vector<schedule::Reminder*> all;
        for (auto& r : m_data.all) {
            if (Belongs(r, m_chosen) || m_leaving.contains(r.id)) {
                all.push_back(&r);
            }
        }
        std::stable_sort(all.begin(), all.end(), [&](auto* a, auto* b) {
            const bool da = a->done && !m_leaving.contains(a->id), db = b->done && !m_leaving.contains(b->id);
            if (da != db) {
                return db;
            }
            if (da) {
                return a->doneAt > b->doneAt;
            }
            return (a->due ? a->due : LLONG_MAX) < (b->due ? b->due : LLONG_MAX);
        });
        const long long now = schedule::WallNow();
        for (auto* r : all) {
            const int id = r->id;
            const bool editing = m_editing == id, late = !r->done && r->due && (r->timed ? r->due < now : r->due + schedule::kDay <= now);
            const bool second = editing || r->due || !r->note.empty() || (m_chosen < 0 && m_data.lists.size() > 1);
            const float height = (editing ? 104 : second ? 56 : 42) * s;
            const D2D_RECT_F row{left, y, right, y + height};
            if (y > h || y + height < 0) {
                y += height + 1;
                continue;
            }
            const Color own = ColorOf(r->list);
            if (editing) {
                pen.Fill({left - 8 * s, y, right + 8 * s, y + height}, 12 * s, c.Ink(c.dark ? 0.07f : 0.045f));
            }
            // The circle.
            const float cx = left + 20 * s, cy = y + 21 * s;
            pen.Arc(cx, cy, 9 * s, 0, 2 * glyphs::kPi, r->done ? own : c.Ink(IsHot(kChecks + id) ? 0.6f : 0.35f), 1.5f * s);
            if (r->done) {
                pen.Dot(cx, cy, 6 * s, own);
            }
            Area({cx - 15 * s, cy - 15 * s, cx + 15 * s, cy + 15 * s}, kChecks + id, [this, id] { Finish(id); });
            const float tx = left + 40 * s;
            if (editing) {
                PaintField(pen, c, m_text, {tx, y + 6 * s, right - 34 * s, y + 36 * s}, 14.5f * s, kNameField, false);
                PaintField(pen, c, m_note, {tx, y + 34 * s, right - 34 * s, y + 60 * s}, 12.5f * s, kNoteField, false);
                float x = tx;
                x += PillButton(pen, c, r->due ? DueText(*r) : T(L"Data i godzina"), x, y + 80 * s, kDates + id, [this, id, x, y, s] { DateMenu(id, x, y + 98 * s); }) + 8 * s;
                PillButton(pen, c, r->flag ? T(L"Zdejmij flagę") : T(L"Flaga"), x, y + 80 * s, kFlags + id, [this, id] {
                    if (auto* one = m_data.Find(id)) {
                        one->flag = !one->flag, Save();
                    }
                });
            } else {
                pen.Text(r->text, {tx, y, right - 30 * s, y + 42 * s}, 14.5f * s, c.Ink(r->done ? 0.42f : 0.95f));
                if (r->flag) {
                    Sign(pen, kFlagged, right - 14 * s, cy, 0.9f * s, kColors[1]);
                }
                if (second) {
                    std::wstring under = r->due ? DueText(*r) : L"";
                    if (m_chosen < 0 && m_data.lists.size() > 1) {
                        under += (under.empty() ? L"" : L"  ·  ") + NameOf(r->list);
                    }
                    const float dw = Ui::Width(under, 12 * s);
                    pen.Text(under, {tx, y + 30 * s, right, y + 50 * s}, 12 * s, late ? kColors[2] : c.Ink(0.52f));
                    if (!r->note.empty()) {
                        pen.Text((under.empty() ? L"" : L"  ·  ") + r->note, {tx + dw, y + 30 * s, right, y + 50 * s}, 12 * s, c.Ink(0.45f));
                    }
                }
                Area(row, kRows + id, [this, id] { Edit(id); }, [this, id] { RowMenu(id); });
                // The circle is above the row.
                Area({cx - 15 * s, cy - 15 * s, cx + 15 * s, cy + 15 * s}, kChecks + id, [this, id] { Finish(id); });
                pen.Fill({tx, y + height, right, y + height + 1}, 0, c.Ink(0.09f));
            }
            y += height + 1;
        }
        if (all.empty()) {
            pen.Text(m_chosen == kFinished ? T(L"Nic tu jeszcze nie ma") : T(L"Wszystko zrobione"), {left, y + 40 * s, right, y + 74 * s}, 15 * s, c.Ink(0.42f), false, Ui::Center);
        }
        m_full = y + m_scroll.x + 24 * s;
    }

    // ---- What can be done ----

    void Go(int list) {
        StopEditing();
        m_chosen = list;
        m_scroll = {}, m_scrollTo = 0;
        m_leaving.clear();
        Invalidate();
    }
    void Finish(int id) {
        if (auto* r = m_data.Find(id)) {
            r->done = !r->done;
            r->doneAt = r->done ? schedule::WallNow() : 0;
            // It stays for a moment, so that a mistake can be undone.
            m_leaving[id] = Seconds() + 1.2;
            if (r->done) {
                MessageBeep(MB_OK);
            }
            Save();
        }
    }
    bool Moves(float) override {
        const size_t was = m_leaving.size();
        std::erase_if(m_leaving, [](auto& one) { return Seconds() > one.second; });
        return !m_leaving.empty() || was != m_leaving.size();
    }
    void AddNew() {
        std::wstring text = m_new.text;
        if (text.find_first_not_of(L' ') == std::wstring::npos) {
            return;
        }
        schedule::Reminder r;
        r.id = m_data.NewId();
        r.list = m_chosen > 0 ? m_chosen : m_data.lists[0].id;
        r.flag = m_chosen == kFlagged;
        if (!schedule::TakeDate(text, schedule::WallNow(), r.due, r.timed) && (m_chosen == kToday || m_chosen == kPlanned)) {
            r.due = schedule::Midnight(schedule::WallNow());
        }
        r.text = text;
        m_data.all.push_back(std::move(r));
        m_new.Set(L"");
        Save();
    }
    void Edit(int id) {
        StopEditing();
        if (const auto* r = m_data.Find(id)) {
            m_editing = id;
            m_text.Set(r->text), m_note.Set(r->note);
            m_note.placeholder = T(L"Notatka");
            Focus(&m_text);
            Invalidate();
        }
    }
    void StopEditing() {
        if ((m_editing || m_naming) && schedule::ChangedAt(schedule::Reminders::Path()) != m_changedAt) {
            Reload();  // One has rung meanwhile, and would ring again.
        }
        if (const int id = std::exchange(m_editing, 0)) {
            if (auto* r = m_data.Find(id); r && (r->text != m_text.text || r->note != m_note.text)) {
                if (m_text.text.empty()) {
                    std::erase_if(m_data.all, [&](auto& one) { return one.id == id; });
                } else {
                    r->text = m_text.text, r->note = m_note.text;
                }
                Save();
            }
            Focus(nullptr);
        }
        if (const int list = std::exchange(m_naming, 0)) {
            for (auto& one : m_data.lists) {
                if (one.id == list && !m_name.text.empty() && one.name != m_name.text) {
                    one.name = m_name.text;
                    Save();
                }
            }
            Focus(nullptr);
        }
        Invalidate();
    }
    void Pressed(float, float, int) override { StopEditing(); }

    static MenuEntry Entry(std::wstring text, std::function<void()> action, bool checked = false) {
        MenuEntry e;
        e.text = std::move(text), e.action = std::move(action), e.checked = checked;
        return e;
    }
    void SetDue(int id, long long due, bool timed) {
        if (auto* r = m_data.Find(id)) {
            r->due = due, r->timed = timed, r->rung = false;
            Save();
        }
    }
    void DateMenu(int id, float x, float y) {
        const auto* r = m_data.Find(id);
        if (!r) {
            return;
        }
        const long long today = schedule::Midnight(schedule::WallNow()), day = r->due ? schedule::Midnight(r->due) : today, time = r->timed ? r->due - day : 0;
        const bool timed = r->timed;
        MenuEntries entries;
        for (int i = 0; i < 8; i++) {
            const long long at = today + i * schedule::kDay;
            schedule::Reminder pretend;
            pretend.due = at;
            entries.push_back(Entry(DueText(pretend), [this, id, at, time, timed] { SetDue(id, at + time, timed); }, r->due && day == at));
        }
        entries.push_back(MenuEntry::Line());
        MenuEntry hours;
        hours.text = T(L"Godzina");
        hours.children = [this, id, day, time, timed] {
            MenuEntries list;
            for (int half = 12; half < 48; half++) {
                list.push_back(Entry(Format(L"%d:%02d", half / 2, half % 2 * 30), [this, id, day, half] { SetDue(id, day + half * 1800, true); }, timed && time == half * 1800));
            }
            return list;
        };
        entries.push_back(std::move(hours));
        if (timed) {
            entries.push_back(Entry(T(L"Bez godziny"), [this, id, day] { SetDue(id, day, false); }));
        }
        if (r->due) {
            entries.push_back(Entry(T(L"Bez daty"), [this, id] { SetDue(id, 0, false); }));
        }
        OpenMenu(std::move(entries), x, y, Ui::Left);
    }
    void RowMenu(int id) {
        const auto* r = m_data.Find(id);
        if (!r) {
            return;
        }
        MenuEntries entries;
        entries.push_back(Entry(r->done ? T(L"Oznacz jako nieukończone") : T(L"Oznacz jako ukończone"), [this, id] { Finish(id); }));
        entries.push_back(Entry(r->flag ? T(L"Zdejmij flagę") : T(L"Dodaj flagę"), [this, id] {
            if (auto* one = m_data.Find(id)) {
                one->flag = !one->flag, Save();
            }
        }));
        const float x = m_mouse.x, y = m_mouse.y;
        entries.push_back(Entry(T(L"Data i godzina..."), [this, id, x, y] { DateMenu(id, x, y); }));
        if (m_data.lists.size() > 1) {
            MenuEntry move;
            move.text = T(L"Przenieś do listy");
            move.children = [this, id] {
                MenuEntries list;
                for (auto& one : m_data.lists) {
                    list.push_back(Entry(one.name, [this, id, to = one.id] {
                        if (auto* item = m_data.Find(id)) {
                            item->list = to, Save();
                        }
                    }, m_data.Find(id) && m_data.Find(id)->list == one.id));
                }
                return list;
            };
            entries.push_back(std::move(move));
        }
        entries.push_back(MenuEntry::Line());
        entries.push_back(Entry(T(L"Usuń"), [this, id] {
            std::erase_if(m_data.all, [&](auto& one) { return one.id == id; });
            Save();
        }));
        OpenMenu(std::move(entries), x, y, Ui::Left);
    }
    void AddList() {
        StopEditing();
        int id = 1;
        for (auto& one : m_data.lists) {
            id = std::max(id, one.id + 1);
        }
        m_data.lists.push_back({id, (int)m_data.lists.size() % 8, T(L"Nowa lista")});
        m_chosen = id;
        Save();
        Rename(id);
    }
    void Rename(int list) {
        m_naming = list;
        m_name.Set(NameOf(list));
        m_name.SelectAll();
        Focus(&m_name);
    }
    void ListMenu(int list) {
        MenuEntries entries;
        entries.push_back(Entry(T(L"Zmień nazwę"), [this, list] { Rename(list); }));
        MenuEntry colors;
        colors.text = T(L"Kolor");
        colors.children = [this, list] {
            const PCWSTR names[] = {T(L"Niebieski"), T(L"Pomarańczowy"), T(L"Czerwony"), T(L"Zielony"), T(L"Fioletowy"), T(L"Żółty"), T(L"Różowy"), T(L"Turkusowy")};
            MenuEntries all;
            for (int i = 0; i < 8; i++) {
                for (auto& one : m_data.lists) {
                    if (one.id == list) {
                        all.push_back(Entry(names[i], [this, list, i] {
                            for (auto& each : m_data.lists) {
                                if (each.id == list) {
                                    each.color = i;
                                }
                            }
                            Save();
                        }, one.color == i));
                    }
                }
            }
            return all;
        };
        entries.push_back(std::move(colors));
        if (m_data.lists.size() > 1) {
            entries.push_back(MenuEntry::Line());
            const int count = (int)std::count_if(m_data.all.begin(), m_data.all.end(), [&](auto& r) { return r.list == list; });
            entries.push_back(Entry(count ? Format(T(L"Usuń listę (%d w środku)"), count) : std::wstring(T(L"Usuń listę")), [this, list] {
                std::erase_if(m_data.all, [&](auto& r) { return r.list == list; });
                std::erase_if(m_data.lists, [&](auto& one) { return one.id == list; });
                m_chosen = kAll;
                Save();
            }));
        }
        OpenMenu(std::move(entries), m_mouse.x, m_mouse.y, Ui::Left);
    }

    bool FieldKey(TextField& field, WPARAM key) override {
        if (key == VK_RETURN) {
            &field == &m_new ? AddNew() : StopEditing();
            return true;
        }
        if (key == VK_ESCAPE) {
            if (&field == &m_new) {
                m_new.Set(L"");
                Focus(nullptr);
            } else {
                StopEditing();
            }
            return true;
        }
        if (key == VK_TAB && m_editing) {
            Focus(&field == &m_text ? &m_note : &m_text);
            return true;
        }
        return false;
    }
    void PressedKey(WPARAM key) override {
        if (KeyDown(VK_CONTROL) && key == 'N') {
            m_scrollTo = 0;
            Focus(&m_new);
        }
    }
    bool Closing() override {
        StopEditing();
        return true;
    }
    void Relabel() override {
        SetTitle(T(L"Przypomnienia"));
        m_new.placeholder = T(L"Nowe, np. „jutro 15:00 zadzwonić do mamy”");
    }

    schedule::Reminders m_data;
    long long m_changedAt = 0, m_minute = 0;
    int m_chosen = kAll, m_editing = 0, m_naming = 0;
    bool m_showDone = false;
    std::map<int, double> m_leaving;
    TextField m_new, m_text, m_note, m_name;
};
