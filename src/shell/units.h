// "10 km to miles", "72 f", "3 lb w kg": measures, in Polish and English.
#pragma once
#include "search_model.h"

namespace units {

struct Unit {
    int kind;         // Only those of one kind go into each other.
    double factor;    // How much of the first one of its kind it is.
    double shift;     // Added before that, for temperatures.
    PCWSTR sign;      // How it's written after a number.
    PCWSTR names;     // All it can be called, plain, with spaces between.
    int partner;      // Where it goes if nothing else is said: how many further in the list.
};

inline const std::vector<Unit>& All() {
    static const std::vector<Unit> all{
        // Length, in meters.
        {0, 1, 0, L"m", L"m metr metry metrow metra meter meters metre metres", 6},
        {0, 1000, 0, L"km", L"km kilometr kilometry kilometrow kilometer kilometers kilometre kilometres", 7},
        {0, 0.01, 0, L"cm", L"cm centymetr centymetry centymetrow centimeter centimeters", 3},
        {0, 0.001, 0, L"mm", L"mm milimetr milimetry milimetrow millimeter millimeters", 2},
        {0, 1e-6, 0, L"µm", L"um µm mikrometr mikrometry mikrometrow micrometer micrometers micron microns", -1},
        {0, 0.0254, 0, L"in", L"in inch inches cal cale cali \"", -3},
        {0, 0.3048, 0, L"ft", L"ft foot feet stopa stopy stop '", -6},
        {0, 0.9144, 0, L"yd", L"yd yard yards jard jardy jardow", -7},
        {0, 1609.344, 0, L"mi", L"mi mile miles mila mil", -7},
        {0, 1852, 0, L"nmi", L"nmi", -8},
        // Weight, in kilograms.
        {1, 1, 0, L"kg", L"kg kilo kilogram kilogramy kilogramow kilograms", 4},
        {1, 0.001, 0, L"g", L"g gram gramy gramow grams", 4},
        {1, 1e-6, 0, L"mg", L"mg miligram miligramy miligramow milligram milligrams", -1},
        {1, 1000, 0, L"t", L"t tona tony ton tonne tonnes", -3},
        {1, 0.45359237, 0, L"lb", L"lb lbs pound pounds funt funty funtow", -4},
        {1, 0.028349523125, 0, L"oz", L"oz ounce ounces uncja uncje uncji", -4},
        {1, 6.35029318, 0, L"st", L"stone stones", -6},
        // Temperature, in degrees Celsius.
        {2, 1, 0, L"°C", L"c °c celsius celsjusza stopni_c", 1},
        {2, 5.0 / 9, -32, L"°F", L"f °f fahrenheit fahrenheita", -1},
        {2, 1, -273.15, L"K", L"k kelvin kelvina kelviny kelwin kelwinow", -2},
        // Volume, in liters.
        {3, 1, 0, L"l", L"l litr litry litrow litra liter liters litre litres", 3},
        {3, 0.001, 0, L"ml", L"ml mililitr mililitry mililitrow milliliter milliliters", 3},
        {3, 1000, 0, L"m³", L"m3 m³", -2},
        {3, 3.785411784, 0, L"gal", L"gal gallon gallons galon galony galonow", -3},
        {3, 0.0295735295625, 0, L"fl oz", L"floz fl_oz", -3},
        {3, 0.2365882365, 0, L"cup", L"cup cups szklanka szklanki szklanek", -4},
        {3, 0.473176473, 0, L"pt", L"pt pint pints pinta pinty pint", -6},
        {3, 0.0147867648, 0, L"tbsp", L"tbsp tablespoon tablespoons", -6},
        {3, 0.00492892159, 0, L"tsp", L"tsp teaspoon teaspoons", -7},
        // Area, in square meters.
        {4, 1, 0, L"m²", L"m2 m² sqm", 4},
        {4, 1e6, 0, L"km²", L"km2 km²", 5},
        {4, 10000, 0, L"ha", L"ha hektar hektary hektarow hectare hectares", 3},
        {4, 100, 0, L"a", L"ar ary arow", -3},
        {4, 0.09290304, 0, L"ft²", L"ft2 ft² sqft", -4},
        {4, 4046.8564224, 0, L"ac", L"ac acre acres akr akry akrow", -3},
        {4, 2589988.110336, 0, L"mi²", L"mi2 mi² sqmi", -5},
        // Speed, in kilometers per hour.
        {5, 1, 0, L"km/h", L"km/h kmh kph", 1},
        {5, 1.609344, 0, L"mph", L"mph", -1},
        {5, 3.6, 0, L"m/s", L"m/s ms-1", -2},
        {5, 1.852, 0, L"kn", L"kn knot knots wezel wezly wezlow", -3},
        // Data, in bytes.
        {6, 1, 0, L"B", L"b bajt bajty bajtow byte bytes", 1},
        {6, 1024, 0, L"KB", L"kb kilobajt kilobajty kilobajtow kilobyte kilobytes", 1},
        {6, 1048576, 0, L"MB", L"mb megabajt megabajty megabajtow megabyte megabytes", 1},
        {6, 1073741824, 0, L"GB", L"gb gigabajt gigabajty gigabajtow gigabyte gigabytes", -1},
        {6, 1099511627776, 0, L"TB", L"tb terabajt terabajty terabajtow terabyte terabytes", -1},
        // Time, in minutes.
        {7, 1, 0, L"min", L"min minuta minuty minut minute minutes", 1},
        {7, 60, 0, L"h", L"h godz godzina godziny godzin hour hours", -1},
        {7, 1.0 / 60, 0, L"s", L"s sek sekunda sekundy sekund second seconds", -2},
        {7, 1440, 0, L"d", L"d dzien dni doba doby day days", -2},
        {7, 10080, 0, L"tyg", L"tydzien tygodnie tygodni week weeks", -1},
        // Energy, in kilojoules.
        {8, 1, 0, L"kJ", L"kj kilodzul kilodzule kilodzuli kilojoule kilojoules", 1},
        {8, 4.184, 0, L"kcal", L"kcal kalorie kalorii calories", -1},
        {8, 3600, 0, L"kWh", L"kwh", -2},
        // Pressure, in hectopascals.
        {9, 1, 0, L"hPa", L"hpa mbar", 1},
        {9, 1000, 0, L"bar", L"bar bary barow", 1},
        {9, 68.9475729, 0, L"psi", L"psi", -1},
        {9, 1013.25, 0, L"atm", L"atm atmosfera atmosfery atmosfer", -3},
        // Power, in kilowatts.
        {10, 1, 0, L"kW", L"kw kilowat kilowaty kilowatow kilowatt kilowatts", 1},
        {10, 0.73549875, 0, L"KM", L"km_mocy ps", -1},
        {10, 0.745699872, 0, L"hp", L"hp horsepower", -2},
    };
    return all;
}

inline int Find(const std::wstring& word) {
    const auto& all = All();
    for (int i = 0; i < (int)all.size() && !word.empty(); i++) {
        const std::wstring names = std::wstring(L" ") + all[i].names + L" ";
        if (names.find(L" " + word + L" ") != std::wstring::npos) {
            return i;
        }
    }
    return -1;
}

struct Answer {
    std::wstring text;    // "6,214 mi"
    std::wstring asked;   // "10 km"
    double value = 0;
};

inline std::wstring Number(double value) {
    const double size = std::fabs(value);
    std::wstring s = size != 0 && (size >= 1e12 || size < 1e-4) ? Format(L"%.4g", value) : Format(L"%.*f", size >= 1000 ? 1 : size >= 100 ? 2 : size >= 1 ? 3 : 5, value);
    if (s.find(L'.') != std::wstring::npos && s.find(L'e') == std::wstring::npos) {
        s.erase(s.find_last_not_of(L'0') + 1);
        if (s.back() == L'.') {
            s.pop_back();
        }
    }
    if (IsPolish()) {
        std::replace(s.begin(), s.end(), L'.', L',');
    }
    return s == L"-0" ? L"0" : s;
}

inline std::optional<Answer> Convert(const std::wstring& typed) {
    std::wstring t = search::Plain(typed);
    std::vector<std::wstring> words;
    size_t at = 0;
    while (at < t.size() && t[at] == L' ') {
        at++;
    }
    // The number, which can have a unit right behind it.
    const size_t from = at;
    if (at < t.size() && (t[at] == L'-' || t[at] == L'+')) {
        at++;
    }
    bool digit = false;
    while (at < t.size() && ((t[at] >= L'0' && t[at] <= L'9') || t[at] == L'.' || t[at] == L',' || (t[at] == L' ' && at + 1 < t.size() && t[at + 1] >= L'0' && t[at + 1] <= L'9'))) {
        digit |= t[at] >= L'0' && t[at] <= L'9';
        at++;
    }
    if (!digit) {
        return std::nullopt;
    }
    std::wstring number = t.substr(from, at - from);
    std::erase(number, L' ');
    std::replace(number.begin(), number.end(), L',', L'.');
    if (std::count(number.begin(), number.end(), L'.') > 1) {
        return std::nullopt;
    }
    const double value = wcstod(number.c_str(), nullptr);
    for (std::wstring word; at <= t.size(); at++) {
        if (at == t.size() || t[at] == L' ') {
            if (!word.empty() && word != L"stopni" && word != L"stopnie" && word != L"degrees" && word != L"deg") {
                words.push_back(word);
            }
            word.clear();
        } else {
            word += t[at];
        }
    }
    if (words.empty() || words.size() > 3) {
        return std::nullopt;
    }
    if (words.size() > 1) {
        for (PCWSTR one : {L"to", L"na", L"in", L"w", L"=", L"->", L"ile"}) {
            if (words[1] == one && words.size() == 3) {
                words.erase(words.begin() + 1);
                break;
            }
        }
        if (words.size() > 2) {
            return std::nullopt;
        }
    }
    const auto& all = All();
    const int a = Find(words[0]), b = words.size() > 1 ? Find(words[1]) : a >= 0 ? a + all[a].partner : -1;
    if (a < 0 || b < 0 || a == b || all[a].kind != all[b].kind) {
        return std::nullopt;
    }
    const double base = (value + all[a].shift) * all[a].factor, result = base / all[b].factor - all[b].shift;
    return Answer{Number(result) + L" " + all[b].sign, Number(value) + L" " + all[a].sign, result};
}

}  // namespace units
