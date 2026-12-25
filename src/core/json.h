// Reads JSON, as far as answers from the internet need it. What's broken gives an
// empty value, and what isn't there can still be asked for.
#pragma once
#include "base.h"

struct Json {
    enum Kind { kNone, kNumber, kText, kList, kFields, kTrue, kFalse } kind = kNone;
    double number = 0;
    std::string text;
    std::vector<Json> items;
    std::vector<std::string> names;  // For fields: one for each of `items`.

    const Json& operator[](const char* name) const {
        for (size_t i = 0; i < names.size(); i++) {
            if (names[i] == name) {
                return items[i];
            }
        }
        return Nothing();
    }
    template <class I>
        requires std::is_integral_v<I>
    const Json& operator[](I i) const { return kind == kList && (size_t)i < items.size() ? items[(size_t)i] : Nothing(); }
    size_t Size() const { return kind == kList ? items.size() : 0; }
    explicit operator bool() const { return kind != kNone; }
    double Number(double otherwise = 0) const { return kind == kNumber ? number : otherwise; }
    int Whole() const { return (int)std::clamp(Number(), -1e9, 1e9); }
    std::wstring Text() const { return kind == kText ? Wide(text) : L""; }
    bool Is() const { return kind == kTrue || (kind == kNumber && number != 0); }

    static Json Read(const std::string& all) {
        Json json;
        size_t at = 0;
        if (!json.Take(all, at, 0)) {
            return {};
        }
        Skip(all, at);
        return at == all.size() ? json : Json{};
    }

   private:
    static const Json& Nothing() {
        static const Json nothing;
        return nothing;
    }
    static void Skip(const std::string& s, size_t& at) {
        while (at < s.size() && (s[at] == ' ' || s[at] == '\n' || s[at] == '\r' || s[at] == '\t')) {
            at++;
        }
    }
    static bool TakeText(const std::string& s, size_t& at, std::string& out) {
        if (at >= s.size() || s[at] != '"') {
            return false;
        }
        for (at++; at < s.size(); at++) {
            const char c = s[at];
            if (c == '"') {
                at++;
                return true;
            }
            if (c != '\\') {
                out += c;
                continue;
            }
            if (++at >= s.size()) {
                return false;
            }
            switch (s[at]) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    auto four = [&](size_t from, unsigned& code) {
                        if (from + 4 > s.size()) {
                            return false;
                        }
                        char* end = nullptr;
                        const std::string hex = s.substr(from, 4);
                        code = strtoul(hex.c_str(), &end, 16);
                        return *end == 0;
                    };
                    unsigned a = 0, b = 0;
                    if (!four(at + 1, a)) {
                        return false;
                    }
                    at += 4;
                    std::wstring wide(1, (wchar_t)a);
                    if (a >= 0xD800 && a < 0xDC00 && at + 2 < s.size() && s[at + 1] == '\\' && s[at + 2] == 'u' && four(at + 3, b)) {
                        wide += (wchar_t)b;
                        at += 6;
                    }
                    out += Utf8(wide);
                    break;
                }
                default: out += s[at];
            }
        }
        return false;
    }
    bool Take(const std::string& s, size_t& at, int deep) {
        Skip(s, at);
        if (at >= s.size() || deep > 60) {
            return false;
        }
        const char c = s[at];
        if (c == '"') {
            kind = kText;
            return TakeText(s, at, text);
        }
        if (c == '{' || c == '[') {
            const char end = c == '{' ? '}' : ']';
            kind = c == '{' ? kFields : kList;
            at++;
            Skip(s, at);
            if (at < s.size() && s[at] == end) {
                at++;
                return true;
            }
            for (;;) {
                if (kind == kFields) {
                    Skip(s, at);
                    std::string name;
                    if (!TakeText(s, at, name)) {
                        return false;
                    }
                    Skip(s, at);
                    if (at >= s.size() || s[at++] != ':') {
                        return false;
                    }
                    names.push_back(std::move(name));
                }
                items.emplace_back();
                if (!items.back().Take(s, at, deep + 1)) {
                    return false;
                }
                Skip(s, at);
                if (at >= s.size()) {
                    return false;
                }
                if (s[at] == end) {
                    at++;
                    return true;
                }
                if (s[at++] != ',') {
                    return false;
                }
            }
        }
        for (auto [word, what] : {std::pair{"true", kTrue}, {"false", kFalse}, {"null", kNone}}) {
            if (s.compare(at, strlen(word), word) == 0) {
                kind = what;
                at += strlen(word);
                return true;
            }
        }
        const char* from = s.c_str() + at;
        char* end = nullptr;
        number = std::clamp(strtod(from, &end), -1e15, 1e15);
        if (end == from || (c != '-' && (c < '0' || c > '9'))) {
            return false;
        }
        kind = kNumber;
        at += end - from;
        return true;
    }
};
