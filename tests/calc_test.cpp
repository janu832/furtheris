#include "../src/apps/calc_model.h"
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
using namespace calc;
static std::wstring S(PCWSTR t) { auto v = Parser::Solve(t); return v ? Text(*v) : L"-"; }
static std::wstring K(std::initializer_list<PCWSTR> keys) { Model m; for (PCWSTR k : keys) m.Press(k); return m.text; }
int wmain() {
    CHECK(S(L"2+2×3") == L"8" && S(L"200+10%") == L"220" && S(L"200−10%") == L"180" && S(L"200×10%") == L"20" && S(L"50%") == L"0,5");
    CHECK(S(L"2(3+4)") == L"14" && S(L"2π") == L"6,28318530718" && S(L"sin(30)") == L"0,5" && S(L"cos(90)") == L"0" && S(L"tan(90)") == L"-");
    CHECK(S(L"√(16)+5!") == L"124" && S(L"2^10") == L"1024" && S(L"2^3^2") == L"512" && S(L"−3^2") == L"−9" && S(L"5−−3") == L"8" && S(L"ln(e)") == L"1");
    CHECK(S(L"1÷0") == L"-" && S(L"") == L"-" && S(L"3+") == L"-" && S(L"1,2,3") == L"-" && S(L"(2+3") == L"5" && S(L"0,1+0,2") == L"0,3" && S(L"171!") == L"-" && S(L"√(−1)") == L"-");
    CHECK(S(L"1E+21×2") == L"2E+21" && S((std::wstring(3000, L'(') + L"1").c_str()) == L"-");
    CHECK(K({L"1", L"2", L"+", L"×", L"3", L"="}) == L"36" && K({L"5", L"−", L"3", L"±"}) == L"5−(−3" && K({L"5", L"−", L"3", L"±", L"±"}) == L"5−3" && K({L"7", L"±"}) == L"−7");
    CHECK(K({L"0", L"0", L"5"}) == L"5" && K({L",", L"5", L","}) == L"0,5" && K({L"5", L"+", L"0", L"7"}) == L"5+7" && K({L"2", L"=", L"3"}) == L"3");
    CHECK(K({L"6", L"×", L"7", L"=", L"+", L"8", L"="}) == L"50" && K({L"sin", L"3", L"0", L"="}) == L"0,5" && K({L"4", L"sin", L"back", L"back"}) == L"0" && K({L"9", L"√", L"back"}) == L"9");
    CHECK(K({L"4", L"1/x", L"="}) == L"0,25" && K({L"5", L"x²", L"="}) == L"25" && K({L")", L"%", L"!"}) == L"0%!" && K({L"−", L"5", L"="}) == L"−5" && K({L"8", L"+", L"="}) == L"8");
    Model m; for (PCWSTR k : {L"1", L"÷", L"0", L"="}) m.Press(k); CHECK(m.wrong && m.text == L"1÷0" && m.history.empty());
    m = {}; for (PCWSTR k : {L"2", L"+", L"2"}) m.Press(k); CHECK(m.Preview() == L"4"); m.Press(L"="); CHECK(m.history.size() == 1 && m.before == L"2+2");
    CHECK(Grouped(L"1234567,891") == L"1\u2009234\u2009567,891" && Grouped(L"999+1000") == L"999+1\u2009000");
    std::puts("calc: ok");
}
