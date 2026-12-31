#include "../src/shell/search_model.h"
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
using namespace search;
static std::wstring Sum(PCWSTR t) { auto v = Calculator::Solve(t); return v ? Calculator::Text(*v) : L"-"; }
int wmain() {
    g_language = 1;
    CHECK(Plain(L"ŁÓDŹ Zażółć") == L"lodz zazolc");
    const std::wstring code = Plain(L"Visual Studio Code");
    CHECK(Score(code, L"visual") > Score(code, L"studio") && Score(code, L"studio") > Score(code, L"vsc") && Score(code, L"vsc") > Score(code, L"tudio"));
    CHECK(Score(code, L"code visual") > 0 && Score(code, L"code word") == 0 && Score(code, L"x") == 0 && Score(code, L"") == 0);
    CHECK(Score(L"word", L"word") == 100 && Score(L"word", L"wo") > Score(L"wordpad starter edition", L"wo"));
    // An app whose name fits comes before ours that's only found by the start of another word.
    CHECK(Score(L"spotify", L"spot") + 12 > OwnScore(Score(L"calendar", L"spot"), Score(L"spotkania", L"spot")));
    CHECK(OwnScore(Score(L"calendar", L"cal"), 0) > Score(L"calibre", L"cal") + 12 && OwnScore(0, Score(L"spotkania", L"spotkania")) > 100 && OwnScore(0, 0) == 0);
    CHECK(Sum(L"2+2*3") == L"8" && Sum(L"(2+2)*3") == L"12" && Sum(L"10/4") == L"2,5" && Sum(L"0,1+0,2") == L"0,3" && Sum(L"2^10") == L"1024");
    CHECK(Sum(L"200*23%") == L"46" && Sum(L"-5+2") == L"-3" && Sum(L"7 × 8 =") == L"56" && Sum(L"1/3") == L"0,3333333333");
    for (PCWSTR bad : {L"5", L"", L"2+", L"abc", L"1/0", L"2..3+1", L"(1+2", L"10-", L"2024-01-05x", L".+1"}) CHECK(Sum(bad) == L"-");
    CHECK(Sum(std::wstring(5000, L'(').c_str()) == L"-");
    std::puts("search: ok");
}
