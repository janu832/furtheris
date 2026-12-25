// Prices of stocks, currencies and coins, from the pages of Yahoo Finance. There's
// no contract for that, so it may stop working one day; then the last ones stay.
#pragma once
#include "json.h"
#include "net.h"
#include "schedule.h"

namespace stocks {

struct Quote {
    std::wstring symbol, name, currency;
    double price = 0, before = 0;  // Now, and at the end of the day before.
    std::vector<float> line;       // Of today.
    double Change() const { return before ? (price / before - 1) * 100 : 0; }
};

inline std::wstring File() { return DataFolder() + L"\\stocks.txt"; }
inline std::vector<std::wstring> Usual() { return g_film ? std::vector<std::wstring>{L"^GSPC", L"^IXIC", L"BTC-USD", L"EURUSD=X"} : std::vector<std::wstring> {L"^GSPC", L"^IXIC", L"AAPL", L"EURUSD=X", L"BTC-USD"}; }
// Only what can be in a symbol.
inline std::wstring Clean(std::wstring text) {
    std::erase_if(text, [](wchar_t c) { return !(iswalnum(c) && c < 128) && !wcschr(L"^=.-", c); });
    CharUpperBuffW(text.data(), (DWORD)text.size());
    return text.substr(0, 16);
}
inline std::vector<std::wstring> Split(const std::wstring& config) {
    std::vector<std::wstring> all;
    for (size_t at = 0; at < config.size();) {
        const size_t end = std::min(config.find(L' ', at), config.size());
        if (std::wstring one = Clean(config.substr(at, end - at)); !one.empty() && all.size() < 12 && std::find(all.begin(), all.end(), one) == all.end()) {
            all.push_back(std::move(one));
        }
        at = end + 1;
    }
    return all.empty() ? Usual() : all;
}

inline Quote Read(const std::string& text) {
    const Json json = Json::Read(text);
    const Json &result = json["chart"]["result"][0], &meta = result["meta"], &closes = result["indicators"]["quote"][0]["close"];
    Quote q;
    if (!meta["regularMarketPrice"]) {
        return q;
    }
    q.symbol = meta["symbol"].Text(), q.currency = meta["currency"].Text();
    q.name = meta["shortName"].Text();
    if (q.name.empty()) {
        q.name = meta["longName"].Text();
    }
    q.price = meta["regularMarketPrice"].Number();
    q.before = meta["chartPreviousClose"].Number(meta["previousClose"].Number());
    for (size_t i = 0; i < closes.Size(); i++) {
        if (closes[i].kind == Json::kNumber) {
            q.line.push_back((float)closes[i].number);
        }
    }
    return q;
}
inline Quote Fetch(const std::wstring& symbol) {
    const net::Answer answer = net::Get(L"https://query1.finance.yahoo.com/v8/finance/chart/" + net::Escape(symbol) + L"?range=1d&interval=15m", 1 << 20);
    return answer.Ok() ? Read(answer.body) : Quote{};
}
inline std::wstring Price(double value) {
    WCHAR text[64] = L"", plain[64];
    swprintf(plain, ARRAYSIZE(plain), value >= 1000 ? L"%.0f" : value >= 10 ? L"%.2f" : L"%.4f", value);
    NUMBERFMTW how{};
    WCHAR decimal[8] = L".", group[8] = L" ";
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SDECIMAL, decimal, ARRAYSIZE(decimal));
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_STHOUSAND, group, ARRAYSIZE(group));
    how.NumDigits = value >= 1000 ? 0 : value >= 10 ? 2 : 4;
    how.LeadingZero = 1, how.Grouping = 3, how.lpDecimalSep = decimal, how.lpThousandSep = group, how.NegativeOrder = 1;
    return GetNumberFormatEx(LOCALE_NAME_USER_DEFAULT, 0, plain, &how, text, ARRAYSIZE(text)) ? text : plain;
}

}  // namespace stocks
