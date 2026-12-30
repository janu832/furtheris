#include "../src/shell/still.h"
#include <cstdio>
#include <cstdlib>
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
static uint32_t At(int x, int y) { HDC dc = GetDC(nullptr); const COLORREF c = GetPixel(dc, x, y); ReleaseDC(nullptr, dc); return c; }
static void Pump(int ms) { for (const double until = Seconds() + ms / 1000.0; Seconds() < until; Sleep(2)) { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m); } }
int wmain() {
    Still::s_eye = false;
    // A window is red. A still picture of it stays when it turns blue, until it's gone.
    WNDCLASSW c{};
    static COLORREF color = RGB(200, 30, 40);
    c.lpfnWndProc = [](HWND w, UINT m, WPARAM a, LPARAM b) -> LRESULT { if (m == WM_PAINT) { PAINTSTRUCT p; HDC dc = BeginPaint(w, &p); HBRUSH brush = CreateSolidBrush(color); FillRect(dc, &p.rcPaint, brush); DeleteObject(brush); EndPaint(w, &p); return 0; } return DefWindowProcW(w, m, a, b); };
    c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"Below";
    RegisterClassW(&c);
    HWND below = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, c.lpszClassName, L"", WS_POPUP | WS_VISIBLE, 100, 100, 300, 200, nullptr, nullptr, c.hInstance, nullptr);
    Pump(400);
    const RECT r{100, 100, 400, 300}, screen{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    Still::Shot shot(r, screen, {});
    std::vector<uint32_t> pixels;
    for (int i = 0; i < 200 && !shot.Take(pixels, i > 40); i++) Pump(10);
    CHECK(pixels.size() == 300 * 200 && (pixels[150 * 300 + 150] & 0xFFFFFF) == 0xC81E28);
    {
        Still still;
        CHECK(still.Show(r, pixels, HWND_TOPMOST));
        color = RGB(20, 40, 220);
        InvalidateRect(below, nullptr, TRUE);
        Pump(300);
        CHECK(At(250, 200) == RGB(200, 30, 40));
        still.Fade(0);
    }
    Pump(300);
    InvalidateRect(below, nullptr, TRUE);
    Pump(200);
    CHECK(At(250, 200) == RGB(20, 40, 220));
    // Its picture goes when the app looks like it again, and later when that takes longer.
    Settled s;
    CHECK(!s.Over(0.1, false) && s.Over(0.17, false) && !s.Over(0.17, true) && s.Over(0.31, true));
    s.Add(0.9f);
    CHECK(!s.Over(0.4, true) && s.Over(0.51, true));
    s.Add(0.01f);
    CHECK(!s.Over(0.2, true));
    s.Add(0);
    CHECK(s.Over(0.2, true) && !s.Over(0.1, true));
    CHECK(Still::Shot::Apart({1, 2, 0xFFFFFF, 4}, {1, 2, 0, 4}) == 0.25f);
    std::puts("still: ok");
    return 0;
}
