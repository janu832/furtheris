// How well names fit what was typed, and a small calculator.
#pragma once
#include <optional>

#include "../core/lang.h"

namespace search {

// Lowercase, without marks on letters: "Łódź" is found by "lodz".
inline std::wstring Plain(std::wstring s) {
    CharLowerBuffW(s.data(), (DWORD)s.size());
    static constexpr wchar_t from[] = L"ąćęłńóśźżäöüßàâçéèêëîïôùûáíúñãõåøčďěňřšťůžý", to[] = L"acelnoszzaousaaceeeeiiouuaiunaoaocdenrstuzy";
    static_assert(ARRAYSIZE(from) == ARRAYSIZE(to));
    for (wchar_t& c : s) {
        if (c > 127) {
            if (const wchar_t* at = std::char_traits<wchar_t>::find(from, ARRAYSIZE(from) - 1, c)) {
                c = to[at - from];
            }
        }
    }
    return s;
}

inline bool IsLetter(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c > 127;
}

// 0 if it doesn't fit, up to about 100. Both have to be plain.
inline int Score(const std::wstring& name, const std::wstring& query) {
    if (query.empty() || name.empty()) {
        return 0;
    }
    const int length = std::min<int>(12, (int)name.size() / 4);  // Short names first.
    if (name == query) {
        return 100;
    }
    if (name.starts_with(query)) {
        return 95 - length;
    }
    for (size_t at = name.find(query); at != std::wstring::npos; at = name.find(query, at + 1)) {
        if (!IsLetter(name[at - 1])) {
            return 80 - length;  // The start of a word.
        }
    }
    // The first letters of words: "vsc".
    std::wstring first;
    for (size_t i = 0; i < name.size(); i++) {
        if (IsLetter(name[i]) && (i == 0 || !IsLetter(name[i - 1]))) {
            first += name[i];
        }
    }
    if (query.size() > 1 && first.starts_with(query)) {
        return 70 - length;
    }
    // Several words, in any order, each the start of one.
    if (query.find(L' ') != std::wstring::npos) {
        bool all = true;
        for (size_t at = 0; at < query.size();) {
            const size_t end = std::min(query.find(L' ', at), query.size());
            const std::wstring word = query.substr(at, end - at);
            bool found = word.empty();
            for (size_t i = name.find(word); !found && i != std::wstring::npos; i = name.find(word, i + 1)) {
                found = i == 0 || !IsLetter(name[i - 1]);
            }
            all &= found;
            at = end + 1;
        }
        if (all) {
            return 60 - length;
        }
    }
    if (query.size() > 1 && name.find(query) != std::wstring::npos) {
        return 45 - length;
    }
    return 0;
}

// One of our own apps comes before others that fit as well. But not when only the start of
// one of the words it's also found by fits: "spot" is Spotify, and not the calendar with
// its "spotkania".
inline int OwnScore(int byName, int byWords) {
    return std::max(byName ? byName + 30 : 0, byWords ? byWords + (byWords == 100 ? 30 : -25) : 0);
}

// Numbers with + - * / ^ ( ) and percent. Nothing if it isn't one.
class Calculator {
   public:
    static std::optional<double> Solve(const std::wstring& text) {
        Calculator c;
        for (wchar_t ch : text) {
            if (ch == L' ' || ch == 0xA0) {
                continue;
            }
            c.m_text += ch == L',' ? L'.' : ch == L'×' ? L'*' : ch == L'÷' || ch == L':' ? L'/' : ch;
        }
        if (!c.m_text.empty() && c.m_text.back() == L'=') {
            c.m_text.pop_back();
        }
        const double value = c.Sum(0);
        if (!c.m_ok || c.m_at != c.m_text.size() || !c.m_operators || !std::isfinite(value)) {
            return std::nullopt;
        }
        return value;
    }
    static std::wstring Text(double value) {
        std::wstring s = Format(L"%.10g", value);
        if (IsPolish()) {
            std::replace(s.begin(), s.end(), L'.', L',');
        }
        return s == L"-0" ? L"0" : s;
    }

   private:
    bool Next(wchar_t c) {
        if (m_at < m_text.size() && m_text[m_at] == c) {
            m_at++;
            return true;
        }
        return false;
    }
    double Sum(int depth) {
        double value = Product(depth);
        while (m_ok) {
            if (Next(L'+')) {
                m_operators++;
                value += Product(depth);
            } else if (Next(L'-')) {
                m_operators++;
                value -= Product(depth);
            } else {
                break;
            }
        }
        return value;
    }
    double Product(int depth) {
        double value = Power(depth);
        while (m_ok) {
            if (Next(L'*')) {
                m_operators++;
                value *= Power(depth);
            } else if (Next(L'/')) {
                m_operators++;
                value /= Power(depth);
            } else {
                break;
            }
        }
        return value;
    }
    double Power(int depth) {
        if (depth > 60) {
            m_ok = false;
            return 0;
        }
        if (Next(L'-')) {
            return -Power(depth + 1);
        }
        double value = Atom(depth);
        if (m_ok && Next(L'^')) {
            m_operators++;
            value = std::pow(value, Power(depth + 1));
        }
        return value;
    }
    double Atom(int depth) {
        double value = 0;
        if (Next(L'(')) {
            value = Sum(depth + 1);
            m_ok &= Next(L')');
        } else {
            const size_t from = m_at;
            bool point = false;
            while (m_at < m_text.size() && ((m_text[m_at] >= L'0' && m_text[m_at] <= L'9') || (!point && m_text[m_at] == L'.'))) {
                point |= m_text[m_at++] == L'.';
            }
            if (m_at == from || (point && m_at == from + 1)) {
                m_ok = false;
                return 0;
            }
            value = wcstod(m_text.substr(from, m_at - from).c_str(), nullptr);
        }
        if (Next(L'%')) {
            m_operators++;
            value /= 100;
        }
        return value;
    }

    std::wstring m_text;
    size_t m_at = 0;
    int m_operators = 0;
    bool m_ok = true;
};

}  // namespace search
