// What's behind the keys of the calculator.
#pragma once
#include <optional>

#include "../core/base.h"

namespace calc {

inline bool g_degrees = true;

// "2(3+4)π + 200 + 10%": numbers with + − × ÷ ^ ! % ( ), functions, and without
// a sign between what's multiplied.
class Parser {
   public:
    static std::optional<double> Solve(const std::wstring& text) {
        Parser p;
        p.m_text = text;
        std::erase(p.m_text, L' ');
        if (p.m_text.empty()) {
            return std::nullopt;
        }
        const double value = p.Sum(0);
        if (!p.m_ok || p.m_at != p.m_text.size() || !std::isfinite(value)) {
            return std::nullopt;
        }
        return std::fabs(value) < 1e-14 ? 0 : value;
    }

   private:
    bool Next(wchar_t c) {
        if (m_at < m_text.size() && m_text[m_at] == c) {
            m_at++;
            return true;
        }
        return false;
    }
    bool Next(PCWSTR word) {
        const size_t n = wcslen(word);
        if (m_text.compare(m_at, n, word) == 0) {
            m_at += n;
            return true;
        }
        return false;
    }
    double Sum(int depth) {
        double value = Product(depth);
        while (m_ok) {
            const bool plus = Next(L'+'), minus = !plus && Next(L'−');
            if (!plus && !minus) {
                break;
            }
            m_percent = false;
            double right = Product(depth);
            if (m_percent) {
                right *= value;  // 200 + 10% is 220.
            }
            value += plus ? right : -right;
            m_percent = false;
        }
        return value;
    }
    double Product(int depth) {
        double value = Power(depth);
        while (m_ok) {
            if (Next(L'×')) {
                value *= Power(depth), m_percent = false;
            } else if (Next(L'÷')) {
                value /= Power(depth), m_percent = false;
            } else if (m_at < m_text.size() && (m_text[m_at] == L'(' || m_text[m_at] == L'π' || m_text[m_at] == L'√' || iswalpha(m_text[m_at]))) {
                value *= Power(depth), m_percent = false;
            } else {
                break;
            }
        }
        return value;
    }
    double Power(int depth) {
        if (depth > 80) {
            m_ok = false;
            return 0;
        }
        if (Next(L'−')) {
            return -Power(depth + 1);
        }
        double value = Atom(depth);
        while (m_ok) {
            if (Next(L'!')) {
                m_ok &= value >= 0 && value <= 170 && value == std::floor(value);
                value = std::round(std::tgamma(value + 1));
            } else if (Next(L'%')) {
                value /= 100;
                m_percent = true;
            } else {
                break;
            }
        }
        if (m_ok && Next(L'^')) {
            value = std::pow(value, Power(depth + 1));
            m_percent = false;
        }
        return value;
    }
    double Atom(int depth) {
        if (Next(L'(')) {
            const double value = Sum(depth + 1);
            m_ok &= Next(L')') || m_at == m_text.size();  // The last ones may be left out.
            m_percent = false;
            return value;
        }
        if (Next(L'π')) {
            return 3.14159265358979323846;
        }
        const double turn = g_degrees ? 3.14159265358979323846 / 180 : 1;
        for (int i = 0; i < 9; i++) {
            static constexpr PCWSTR names[] = {L"asin", L"acos", L"atan", L"sin", L"cos", L"tan", L"ln", L"log", L"√"};
            if (Next(names[i])) {
                const double x = Power(depth + 1);
                m_percent = false;
                switch (i) {
                    case 0: return std::asin(x) / turn;
                    case 1: return std::acos(x) / turn;
                    case 2: return std::atan(x) / turn;
                    case 3: return Tidy(std::sin(x * turn));
                    case 4: return Tidy(std::cos(x * turn));
                    case 5: return std::fabs(std::cos(x * turn)) < 1e-15 ? NAN : Tidy(std::tan(x * turn));
                    case 6: return std::log(x);
                    case 7: return std::log10(x);
                    default: return std::sqrt(x);
                }
            }
        }
        if (Next(L'e')) {
            return 2.71828182845904523536;
        }
        const size_t from = m_at;
        std::wstring number;
        int points = 0;
        while (m_at < m_text.size() && (iswdigit(m_text[m_at]) || m_text[m_at] == L',' || m_text[m_at] == L'.')) {
            const bool point = !iswdigit(m_text[m_at]);
            points += point;
            number += point ? L'.' : m_text[m_at];
            m_at++;
        }
        // "1E+21" from a result.
        if (m_at > from && m_at < m_text.size() && m_text[m_at] == L'E') {
            size_t at = m_at + 1;
            std::wstring power;
            if (at < m_text.size() && (m_text[at] == L'+' || m_text[at] == L'−')) {
                power = m_text[at++] == L'+' ? L"+" : L"-";
            }
            const size_t digits = at;
            while (at < m_text.size() && iswdigit(m_text[at])) {
                power += m_text[at++];
            }
            if (at > digits) {
                number += L"e" + power;
                m_at = at;
            }
        }
        if (m_at == from || points > 1 || number == L".") {
            m_ok = false;
            return 0;
        }
        return wcstod(number.c_str(), nullptr);
    }
    static double Tidy(double v) { return std::fabs(v) < 1e-15 ? 0 : v; }

    std::wstring m_text;
    size_t m_at = 0;
    bool m_ok = true, m_percent = false;
};

inline std::wstring Text(double value) {
    std::wstring s = Format(L"%.12g", value);
    for (wchar_t& c : s) {
        c = c == L'.' ? L',' : c == L'-' ? L'−' : c == L'e' ? L'E' : c;
    }
    return s == L"−0" ? L"0" : s;
}
// With spaces between thousands.
inline std::wstring Grouped(const std::wstring& text) {
    std::wstring out;
    for (size_t i = 0; i < text.size();) {
        size_t end = i;
        while (end < text.size() && iswdigit(text[end])) {
            end++;
        }
        const bool fraction = i > 0 && (text[i - 1] == L',' || text[i - 1] == L'.' || text[i - 1] == L'E');
        for (size_t k = i; k < end; k++) {
            if (k > i && !fraction && (end - k) % 3 == 0 && end - i > 3) {
                out += L'\u2009';
            }
            out += text[k];
        }
        if (end < text.size()) {
            out += text[end];
        }
        i = end + 1;
    }
    return out;
}

class Model {
   public:
    std::wstring text = L"0", before;  // What's typed, and what led to the result.
    bool result = false, wrong = false;
    std::vector<std::pair<std::wstring, std::wstring>> history;  // The newest one is first.

    // A digit, a sign, or "sin", "x²", "1/x", "±", "C", "back", "=".
    void Press(const std::wstring& key) {
        wrong = false;
        const bool digit = key.size() == 1 && iswdigit(key[0]), point = key == L",";
        const bool sign = key == L"+" || key == L"−" || key == L"×" || key == L"÷" || key == L"^";
        if (key == L"C") {
            text = L"0", before.clear(), result = false;
            return;
        }
        if (key == L"=") {
            Solve();
            return;
        }
        if (key == L"back") {
            if (result) {
                before.clear();
                result = false;
            }
            Shorten();
            return;
        }
        if (result) {
            before = text;
            result = false;
            before.clear();
            if (digit || point || key == L"(" || key == L"π" || key == L"e" || IsFunction(key)) {
                text = L"0";  // Something new.
            }
        }
        if (digit) {
            text == L"0" ? (void)(text = key) : (void)(LastNumber() == L"0" && text.size() > 1 ? (void)(text.back() = key[0]) : (void)(text += key));
        } else if (point) {
            const std::wstring number = LastNumber();
            if (number.empty()) {
                text += L"0,";
            } else if (number.find(L',') == std::wstring::npos) {
                text += L",";
            }
        } else if (sign) {
            // One sign takes the place of another.
            while (text.size() > 1 && IsSign(text.back())) {
                text.pop_back();
            }
            if (text.back() == L',') {
                text.pop_back();
            }
            if (key == L"−" && (text == L"0" || text.back() == L'(')) {
                text = text == L"0" ? L"−" : text + L"−";
            } else if (text.back() != L'(' && text != L"−") {
                text += key;
            }
        } else if (key == L"±") {
            Negate();
        } else if (key == L"%" || key == L"!") {
            if (Ends()) {
                text += key;
            }
        } else if (key == L"x²" || key == L"xʸ") {
            if (Ends()) {
                text += key == L"x²" ? L"^2" : L"^";
            }
        } else if (key == L"1/x") {
            if (Ends()) {
                text = L"1÷(" + text + L")";
            }
        } else if (key == L")") {
            if (Open() > 0 && Ends()) {
                text += key;
            }
        } else if (key == L"(" || key == L"π" || key == L"e") {
            Append(key);
        } else if (IsFunction(key)) {
            Append(key + L"(");
        }
    }
    // What it would be, for below what's typed.
    std::wstring Preview() const {
        if (result || (std::all_of(text.begin(), text.end(), [](wchar_t c) { return iswdigit(c) || c == L',' || c == L'−'; }) && text.find(L'−', 1) == std::wstring::npos)) {
            return L"";
        }
        const auto value = Parser::Solve(text);
        return value ? Text(*value) : L"";
    }

   private:
    static bool IsSign(wchar_t c) { return c == L'+' || c == L'−' || c == L'×' || c == L'÷' || c == L'^'; }
    static bool IsFunction(const std::wstring& key) {
        for (PCWSTR one : {L"sin", L"cos", L"tan", L"asin", L"acos", L"atan", L"ln", L"log", L"√"}) {
            if (key == one) {
                return true;
            }
        }
        return false;
    }
    void Append(const std::wstring& what) { text = text == L"0" ? what : text + what; }
    bool Ends() const {
        const wchar_t c = text.back();
        return iswdigit(c) || c == L')' || c == L'π' || c == L'e' || c == L'%' || c == L'!';
    }
    int Open() const { return (int)std::count(text.begin(), text.end(), L'(') - (int)std::count(text.begin(), text.end(), L')'); }
    std::wstring LastNumber() const {
        size_t at = text.size();
        while (at > 0 && (iswdigit(text[at - 1]) || text[at - 1] == L',')) {
            at--;
        }
        return text.substr(at);
    }
    void Negate() {
        const std::wstring number = LastNumber();
        size_t at = text.size() - number.size();
        if (number.empty()) {
            return;
        }
        // "5−3" becomes "5−(−3", and back.
        if (at >= 2 && text[at - 1] == L'−' && text[at - 2] == L'(') {
            text.erase(at - 2, 2);
        } else if (at == 1 && text[0] == L'−') {
            text.erase(0, 1);
        } else if (at == 0) {
            text = number == L"0" ? text : L"−" + text;
        } else {
            text.insert(at, L"(−");
        }
    }
    void Shorten() {
        for (PCWSTR one : {L"asin(", L"acos(", L"atan(", L"sin(", L"cos(", L"tan(", L"ln(", L"log(", L"√("}) {
            if (text.ends_with(one)) {
                text.resize(text.size() - wcslen(one));
                break;
            }
            if (one[0] == L'√') {
                text.pop_back();
            }
        }
        if (text.empty()) {
            text = L"0";
        }
    }
    void Solve() {
        if (result) {
            return;
        }
        std::wstring asked = text;
        while (asked.size() > 1 && IsSign(asked.back())) {
            asked.pop_back();
        }
        const auto value = Parser::Solve(asked);
        if (!value) {
            wrong = true;
            return;
        }
        before = asked;
        text = Text(*value);
        result = true;
        if (before != text) {
            history.insert(history.begin(), {before, text});
            if (history.size() > 100) {
                history.pop_back();
            }
        }
    }
};

}  // namespace calc
