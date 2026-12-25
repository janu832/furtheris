// The text of a document, with undo.
#pragma once
#ifdef _WIN32
#include <windows.h>
#endif
#include <algorithm>
#include <cwctype>
#include <string>
#include <vector>

struct TextPos {
    int line = 0, col = 0;

    auto operator<=>(const TextPos&) const = default;
};

class TextDoc {
   public:
    // What has to be laid out again: `removed` lines from `line` on became
    // `added` ones.
    struct Change {
        int line = 0, removed = 0, added = 0;
    };

    TextDoc() : m_lines(1) {}

    const std::vector<std::wstring>& Lines() const { return m_lines; }
    int Count() const { return (int)m_lines.size(); }
    const std::wstring& Line(int i) const { return m_lines[i]; }
    TextPos End() const { return {Count() - 1, (int)m_lines.back().size()}; }
    bool CanUndo() const { return !m_undo.empty(); }
    bool CanRedo() const { return !m_redo.empty(); }
    // Changes with every edit, and comes back with undo.
    long long State() const { return m_undo.empty() ? m_base : m_undo.back().id; }

    void SetText(const std::wstring& text) {
        m_lines = Split(text);
        m_undo.clear();
        m_redo.clear();
        m_base = ++m_ids;
        m_open = false;
    }

    std::wstring Text(const wchar_t* eol) const { return Text({0, 0}, End(), eol); }

    std::wstring Text(TextPos a, TextPos b, const wchar_t* eol) const {
        if (a.line == b.line) {
            return m_lines[a.line].substr(a.col, b.col - a.col);
        }
        std::wstring out = m_lines[a.line].substr(a.col);
        for (int i = a.line + 1; i < b.line; i++) {
            out += eol;
            out += m_lines[i];
        }
        out += eol;
        out += m_lines[b.line].substr(0, b.col);
        return out;
    }

    TextPos Clamp(TextPos p) const {
        p.line = std::clamp(p.line, 0, Count() - 1);
        p.col = std::clamp(p.col, 0, (int)m_lines[p.line].size());
        return p;
    }

    // Replaces what's between `a` and `b`, and returns the end of the new text.
    // Edits with the same `kind` that follow each other are undone together,
    // unless it's 0.
    TextPos Replace(TextPos a, TextPos b, const std::wstring& text, int kind, Change& change) {
        Edit e;
        e.at = a;
        e.removed = Text(a, b, L"\n");
        e.added = text;
        const TextPos end = Apply(a, b, text, change);
        e.end = end;
        e.id = ++m_ids;
        e.group = m_open && kind != 0 && kind == m_kind && !m_undo.empty() && Follows(m_undo.back(), e, b)
                      ? m_undo.back().group
                      : m_ids;
        m_undo.push_back(std::move(e));
        m_redo.clear();
        m_kind = kind;
        m_open = true;
        return end;
    }

    // The next edit starts a new step of undo.
    void Break() { m_open = false; }

    // Everything until EndGroup() is one step.
    void BeginGroup() { m_groupFrom = m_undo.size(); }
    void EndGroup() {
        for (size_t i = m_groupFrom; i < m_undo.size(); i++) {
            m_undo[i].group = m_undo[m_groupFrom].group;
        }
        m_open = false;
    }

    // `caret` gets where the cursor should be after it.
    std::vector<Change> Undo(TextPos& caret) {
        std::vector<Change> changes;
        if (m_undo.empty()) {
            return changes;
        }
        const long long group = m_undo.back().group;
        while (!m_undo.empty() && m_undo.back().group == group) {
            Edit e = std::move(m_undo.back());
            m_undo.pop_back();
            Change change;
            caret = Apply(e.at, e.end, e.removed, change);
            changes.push_back(change);
            m_redo.push_back(std::move(e));
        }
        m_open = false;
        return changes;
    }
    std::vector<Change> Redo(TextPos& caret) {
        std::vector<Change> changes;
        if (m_redo.empty()) {
            return changes;
        }
        const long long group = m_redo.back().group;
        while (!m_redo.empty() && m_redo.back().group == group) {
            Edit e = std::move(m_redo.back());
            m_redo.pop_back();
            Change change;
            caret = Apply(e.at, Advance(e.at, e.removed), e.added, change);
            changes.push_back(change);
            m_undo.push_back(std::move(e));
        }
        m_open = false;
        return changes;
    }

    // Finds `what`, from `from` on and then from the start. What can span lines
    // is not looked for.
    bool Find(const std::wstring& what, TextPos from, bool forward, bool matchCase, TextPos& a, TextPos& b) const {
        if (what.empty()) {
            return false;
        }
        const std::wstring needle = matchCase ? what : Fold(what);
        const int n = Count();
        for (int k = 0; k <= n; k++) {
            const int i = forward ? (from.line + k) % n : ((from.line - k) % n + n) % n;
            const std::wstring line = matchCase ? m_lines[i] : Fold(m_lines[i]);
            size_t found;
            if (forward) {
                found = line.find(needle, k == 0 ? from.col : 0);
            } else if (k == 0) {
                // It has to end before `from`.
                found = from.col < (int)needle.size() ? std::wstring::npos : line.rfind(needle, from.col - needle.size());
            } else {
                found = line.rfind(needle);
            }
            if (found != std::wstring::npos) {
                a = {i, (int)found};
                b = {i, (int)(found + needle.size())};
                return true;
            }
        }
        return false;
    }

    // All matches of a line, for highlighting them.
    static std::vector<int> Matches(const std::wstring& line, const std::wstring& what, bool matchCase) {
        std::vector<int> list;
        if (what.empty()) {
            return list;
        }
        const std::wstring in = matchCase ? line : Fold(line), needle = matchCase ? what : Fold(what);
        for (size_t at = in.find(needle); at != std::wstring::npos; at = in.find(needle, at + needle.size())) {
            list.push_back((int)at);
        }
        return list;
    }

    TextPos Left(TextPos p) const {
        if (p.col > 0) {
            p.col -= p.col > 1 && IsLow(m_lines[p.line][p.col - 1]) && IsHigh(m_lines[p.line][p.col - 2]) ? 2 : 1;
        } else if (p.line > 0) {
            p.line--;
            p.col = (int)m_lines[p.line].size();
        }
        return p;
    }
    TextPos Right(TextPos p) const {
        const std::wstring& line = m_lines[p.line];
        if (p.col < (int)line.size()) {
            p.col += p.col + 1 < (int)line.size() && IsHigh(line[p.col]) && IsLow(line[p.col + 1]) ? 2 : 1;
        } else if (p.line + 1 < Count()) {
            p = {p.line + 1, 0};
        }
        return p;
    }
    TextPos WordLeft(TextPos p) const {
        if (p.col == 0) {
            return Left(p);
        }
        const std::wstring& line = m_lines[p.line];
        while (p.col > 0 && Class(line[p.col - 1]) == 0) {
            p.col--;
        }
        if (p.col > 0) {
            const int c = Class(line[p.col - 1]);
            while (p.col > 0 && Class(line[p.col - 1]) == c) {
                p.col--;
            }
        }
        return p;
    }
    TextPos WordRight(TextPos p) const {
        const std::wstring& line = m_lines[p.line];
        const int n = (int)line.size();
        if (p.col == n) {
            return Right(p);
        }
        const int c = Class(line[p.col]);
        while (p.col < n && Class(line[p.col]) == c) {
            p.col++;
        }
        while (p.col < n && Class(line[p.col]) == 0) {
            p.col++;
        }
        return p;
    }
    void WordAt(TextPos p, TextPos& a, TextPos& b) const {
        const std::wstring& line = m_lines[p.line];
        const int n = (int)line.size();
        a = b = p;
        if (n == 0) {
            return;
        }
        const int c = Class(line[std::min(p.col, n - 1)]);
        while (a.col > 0 && Class(line[a.col - 1]) == c) {
            a.col--;
        }
        while (b.col < n && Class(line[b.col]) == c) {
            b.col++;
        }
    }

    static std::vector<std::wstring> Split(const std::wstring& text) {
        std::vector<std::wstring> lines(1);
        for (size_t i = 0; i < text.size(); i++) {
            if (text[i] == L'\r') {
                if (i + 1 < text.size() && text[i + 1] == L'\n') {
                    i++;
                }
                lines.emplace_back();
            } else if (text[i] == L'\n') {
                lines.emplace_back();
            } else {
                lines.back() += text[i];
            }
        }
        return lines;
    }

    static std::wstring Fold(std::wstring s) {
#ifdef _WIN32
        // Knows all letters, unlike towlower without a locale.
        CharLowerBuffW(s.data(), (unsigned long)s.size());
        return s;
#endif
        for (wchar_t& c : s) {
            c = (wchar_t)std::towlower(c);
        }
        return s;
    }

   private:
    struct Edit {
        TextPos at, end;
        std::wstring removed, added;
        long long id = 0, group = 0;
    };

    // 0 = space, 1 = word, 2 = anything else.
    static int Class(wchar_t c) {
        return std::iswspace(c) ? 0 : std::iswalnum(c) || c == L'_' || c >= 0x80 ? 1 : 2;
    }
    static bool IsHigh(wchar_t c) { return c >= 0xD800 && c < 0xDC00; }
    static bool IsLow(wchar_t c) { return c >= 0xDC00 && c < 0xE000; }

    // Typing goes on at the end of the last edit, deleting at either side.
    static bool Follows(const Edit& last, const Edit& e, TextPos to) {
        if (!e.added.empty()) {
            return e.removed.empty() && last.removed.empty() && last.end == e.at && e.added != L"\n";
        }
        return last.added.empty() && (to == last.at || e.at == last.at);
    }

    static TextPos Advance(TextPos p, const std::wstring& text) {
        const std::vector<std::wstring> parts = Split(text);
        if (parts.size() == 1) {
            return {p.line, p.col + (int)text.size()};
        }
        return {p.line + (int)parts.size() - 1, (int)parts.back().size()};
    }

    TextPos Apply(TextPos a, TextPos b, const std::wstring& text, Change& change) {
        std::vector<std::wstring> parts = Split(text);
        const std::wstring tail = m_lines[b.line].substr(b.col);
        const TextPos end = parts.size() == 1 ? TextPos{a.line, a.col + (int)parts[0].size()}
                                              : TextPos{a.line + (int)parts.size() - 1, (int)parts.back().size()};
        change = {a.line, b.line - a.line + 1, (int)parts.size()};
        parts.front() = m_lines[a.line].substr(0, a.col) + parts.front();
        parts.back() += tail;
        if (a.line == b.line && parts.size() == 1) {
            m_lines[a.line] = std::move(parts[0]);
        } else {
            m_lines.erase(m_lines.begin() + a.line + 1, m_lines.begin() + b.line + 1);
            m_lines[a.line] = std::move(parts[0]);
            m_lines.insert(m_lines.begin() + a.line + 1, std::make_move_iterator(parts.begin() + 1),
                           std::make_move_iterator(parts.end()));
        }
        return end;
    }

    std::vector<std::wstring> m_lines;
    std::vector<Edit> m_undo, m_redo;
    long long m_ids = 0, m_base = 0;
    size_t m_groupFrom = 0;
    int m_kind = 0;
    bool m_open = false;
};
