// A plain window in a process of its own, to try a frame on. What's in it
// always moves, to see how the glass of the dock keeps up.
#pragma once
#include "frames.h"

inline LRESULT CALLBACK TestWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_CREATE:
            SetTimer(window, 1, 10, nullptr);
            return 0;
        case WM_TIMER:
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(window, &ps);
            RECT r;
            GetClientRect(window, &r);
            HDC memory = CreateCompatibleDC(dc);
            HBITMAP bitmap = CreateCompatibleBitmap(dc, r.right, r.bottom);
            HGDIOBJ old = SelectObject(memory, bitmap);
            static const COLORREF colors[] = {RGB(18, 42, 66), RGB(38, 110, 140), RGB(226, 236, 240),
                                              RGB(240, 150, 90), RGB(200, 70, 90)};
            const int wide = 70, shift = (int)std::fmod(Seconds() * 140, wide * 5.0);
            for (int i = -6; i * wide < r.right + r.bottom + wide * 5; i++) {
                int x = i * wide + shift - r.bottom / 2;
                POINT shape[] = {{x, 0}, {x + wide, 0}, {x + wide + r.bottom / 2, r.bottom}, {x + r.bottom / 2, r.bottom}};
                HBRUSH brush = CreateSolidBrush(colors[((i % 5) + 5) % 5]);
                HGDIOBJ oldBrush = SelectObject(memory, brush), oldPen = SelectObject(memory, GetStockObject(NULL_PEN));
                Polygon(memory, shape, 4);
                SelectObject(memory, oldBrush);
                SelectObject(memory, oldPen);
                DeleteObject(brush);
            }
            HFONT font = CreateFontW(-MulDiv(22, GetDpiForWindow(window), 96), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0,
                                     DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            HGDIOBJ oldFont = SelectObject(memory, font);
            SetBkColor(memory, RGB(255, 255, 255));
            RECT text{24, 24, r.right - 24, r.bottom - 24};
            DrawTextW(memory, L" Złap za górny pasek i przeciągaj, także nad dok. ", -1, &text, DT_WORDBREAK);
            SelectObject(memory, oldFont);
            DeleteObject(font);
            BitBlt(dc, 0, 0, r.right, r.bottom, memory, 0, 0, SRCCOPY);
            SelectObject(memory, old);
            DeleteObject(bitmap);
            DeleteDC(memory);
            EndPaint(window, &ps);
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

inline void RunTestWindow() {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = TestWindowProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kTestWindowClass;
    RegisterClassExW(&wc);
    const float s = GetDpiForSystem() / 96.0f;
    HWND window = CreateWindowExW(0, wc.lpszClassName, L"Okno testowe", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                  (int)(820 * s), (int)(500 * s), nullptr, nullptr, wc.hInstance, nullptr);
    ShowWindow(window, SW_SHOWNORMAL);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}
