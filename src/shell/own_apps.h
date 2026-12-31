// Our own apps in the dock: their names, and icons that are drawn here.
#pragma once
#include <wincodec.h>

#include <shlwapi.h>

#include "../core/lang.h"
#include "../glass/canvas.h"

namespace own {

inline constexpr PCWSTR kNotes = L"furtheris:notes", kFiles = L"furtheris:files", kShell = L"furtheris:shell", kSystem = L"furtheris:system", kAll = L"furtheris:apps",
                        kViewer = L"furtheris:viewer", kCalculator = L"furtheris:calculator", kClock = L"furtheris:clock", kActivity = L"furtheris:activity",
                        kReminders = L"furtheris:reminders", kWeather = L"furtheris:weather", kCalendar = L"furtheris:calendar", kAirDrop = L"furtheris:airdrop";

struct App {
    PCWSTR key, windowClass, name;
    PCWSTR command;    // How it's started. Empty for what the shell shows by itself.
    PCWSTR instead;    // Parts of what apps of Windows that it replaces are called, with | between.
    PCWSTR icon;       // In the set of icons.
    PCWSTR words;      // What it's found by.
};
inline const std::vector<App>& All() {
    static const std::vector<App> all{
        {kFiles, L"FurtherisFiles", L"Pliki", L"--files", L"", L"Finder", L"files pliki explorer eksplorator foldery"},
        {kNotes, L"FurtherisNotes", L"Notatnik", L"--notes", L"Microsoft.WindowsNotepad_|\\notepad.exe", L"Notes", L"notepad notatnik notes notatki"},
        {kViewer, L"FurtherisViewer", L"Podgląd", L"--view", L"Microsoft.Windows.Photos_", L"Preview", L"preview podglad zdjecia photos pdf obrazy images"},
        {kCalendar, L"FurtherisCalendar", L"Kalendarz", L"--calendar", L"microsoft.windowscommunicationsapps_", L"Calendar", L"calendar kalendarz wydarzenia events spotkania"},
        {kWeather, L"FurtherisWeather", L"Pogoda", L"--weather", L"Microsoft.BingWeather_", L"Weather", L"weather pogoda prognoza forecast temperatura"},
        {kReminders, L"FurtherisReminders", L"Przypomnienia", L"--reminders", L"", L"Reminders", L"reminders przypomnienia zadania todo lista tasks"},
        {kClock, L"FurtherisClock", L"Zegar", L"--clock", L"Microsoft.WindowsAlarms_", L"Clock", L"clock zegar budzik alarm minutnik timer stoper stopwatch"},
        {kCalculator, L"FurtherisCalculator", L"Kalkulator", L"--calculator", L"Microsoft.WindowsCalculator_|\\calc.exe", L"Calculator", L"calculator kalkulator liczenie"},
        {kActivity, L"FurtherisActivity", L"Monitor aktywności", L"--activity", L"\\Taskmgr.exe", L"Activity Monitor", L"activity monitor task manager menedzer zadan procesy ram cpu"},
        {kSystem, L"FurtherisSystem", L"Ustawienia", L"--system", L"windows.immersivecontrolpanel_", L"Settings", L"settings ustawienia preferences preferencje system"},
        {kAirDrop, L"FurtherisAirDrop", L"AirDrop", L"--airdrop", L"", L"AirDrop", L"airdrop telefon phone iphone android qr wyslij pliki send files share"},
        {kShell, L"FurtherisSettings", L"Furtheris", L"", L"", L"Furtheris", L"ustawienia furtheris settings"},
        {kAll, L"", L"Aplikacje", L"", L"", L"Apps", L""},
    };
    return all;
}
inline const App* Find(const std::wstring& key) {
    for (const App& app : All()) {
        if (key == app.key) {
            return &app;
        }
    }
    return nullptr;
}

// Which of our apps a window is from, by its class. Empty for other apps.
inline std::wstring KeyOf(HWND window) {
    WCHAR name[64] = L"";
    GetClassNameW(window, name, ARRAYSIZE(name));
    if (wcscmp(name, L"FurtherisTestWindow") == 0) {
        return kShell;
    }
    for (const App& app : All()) {
        if (name[0] && wcscmp(name, app.windowClass) == 0) {
            return app.key;
        }
    }
    return L"";
}

inline std::wstring NameOf(const std::wstring& key) {
    const App* app = Find(key);
    return !app || key == kShell ? L"Furtheris" : T(app->name);
}

// Ours that does what an app of Windows does, by what the folder of apps calls it.
inline PCWSTR InsteadOf(const std::wstring& id) {
    if (_wcsicmp(id.c_str(), L"Microsoft.Windows.Explorer") == 0) {
        return kFiles;
    }
    for (const App& app : All()) {
        const std::wstring all = app.instead;
        for (size_t at = 0; at < all.size();) {
            const size_t end = std::min(all.find(L'|', at), all.size());
            if (StrStrIW(id.c_str(), all.substr(at, end - at).c_str())) {
                return app.key;
            }
            at = end + 1;
        }
    }
    return nullptr;
}

inline std::wstring Command(const std::wstring& key) {
    const App* app = Find(key);
    return app ? app->command : L"";
}

inline void Background(Pen& pen, Color top, Color bottom) {
    ComPtr<ID2D1GradientStopCollection> stops;
    ComPtr<ID2D1LinearGradientBrush> brush;
    D2D1_GRADIENT_STOP list[] = {{0, {top.r, top.g, top.b, 1}}, {1, {bottom.r, bottom.g, bottom.b, 1}}};
    pen.t->CreateGradientStopCollection(list, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &stops);
    D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES line{{0, 0}, {40, 256}};
    if (stops && SUCCEEDED(pen.t->CreateLinearGradientBrush(&line, nullptr, stops.Get(), &brush))) {
        D2D_RECT_F all{0, 0, 256, 256};
        pen.t->FillRectangle(&all, brush.Get());
    }
}

inline void PaintIcon(Pen& pen, const std::wstring& key) {
    const Color white{1, 1, 1};
    if (key == kNotes) {
        Background(pen, {1.0f, 0.80f, 0.42f}, {0.96f, 0.52f, 0.30f});
        // A soft sheet with lines of text.
        pen.Fill({54, 42, 202, 214}, 46, white);
        const Color ink{0.80f, 0.42f, 0.26f};
        pen.Line(90, 92, 166, 92, ink, 13);
        pen.Line(90, 128, 166, 128, {ink.r, ink.g, ink.b, 0.6f}, 13);
        pen.Line(90, 164, 130, 164, {ink.r, ink.g, ink.b, 0.6f}, 13);
    } else if (key == kFiles) {
        Background(pen, {0.36f, 0.78f, 0.98f}, {0.16f, 0.42f, 0.90f});
        // Two panes of glass, one behind the other.
        pen.Fill({52, 66, 176, 168}, 22, {1, 1, 1, 0.45f});
        pen.Fill({52, 52, 118, 92}, 16, {1, 1, 1, 0.45f});
        pen.Fill({80, 94, 208, 204}, 22, {1, 1, 1, 0.96f});
        pen.Fill({98, 114, 134, 150}, 9, {0.20f, 0.52f, 0.94f});
        pen.Line(150, 124, 188, 124, {0.20f, 0.52f, 0.94f, 0.55f}, 9);
        pen.Line(150, 142, 176, 142, {0.20f, 0.52f, 0.94f, 0.35f}, 9);
        pen.Line(102, 176, 186, 176, {0.20f, 0.52f, 0.94f, 0.35f}, 9);
    } else if (key == kAll) {
        Background(pen, {0.93f, 0.95f, 0.98f}, {0.72f, 0.77f, 0.86f});
        // All kinds of apps.
        static const Color colors[] = {{0.20f, 0.52f, 0.96f}, {0.98f, 0.56f, 0.22f}, {0.26f, 0.72f, 0.48f}, {0.93f, 0.36f, 0.42f}, {0.52f, 0.40f, 0.95f},
                                       {0.16f, 0.66f, 0.72f}, {0.97f, 0.76f, 0.24f}, {0.30f, 0.34f, 0.42f}, {0.92f, 0.36f, 0.58f}};
        for (int i = 0; i < 9; i++) {
            const float x = 72 + i % 3 * 56.0f, y = 72 + i / 3 * 56.0f;
            pen.Fill({x - 20, y - 20, x + 20, y + 20}, 13, colors[i]);
        }
    } else if (key == kSystem) {
        Background(pen, {0.62f, 0.66f, 0.74f}, {0.36f, 0.40f, 0.48f});
        // A wheel with eight round teeth, and a blue middle.
        for (int i = 0; i < 8; i++) {
            const float a = i * 0.7854f, x = std::sin(a), y = -std::cos(a);
            pen.Line(128 + x * 50, 128 + y * 50, 128 + x * 70, 128 + y * 70, white, 32);
            pen.Dot(128 + x * 70, 128 + y * 70, 16, white);
        }
        pen.Dot(128, 128, 66, white);
        pen.Dot(128, 128, 39, {0.46f, 0.50f, 0.58f});
        pen.Dot(128, 128, 21, {0.24f, 0.56f, 0.99f});
    } else if (key == kViewer) {
        Background(pen, {0.42f, 0.86f, 0.80f}, {0.12f, 0.52f, 0.74f});
        // A picture with a hill and the sun.
        pen.Fill({42, 50, 214, 206}, 50, white);
        const Color hill{0.14f, 0.58f, 0.66f};
        pen.Path({{80, 172}, {110, 126}, {136, 156}, {156, 138}, {178, 172}}, true, hill, 0);
        pen.Path({{80, 172}, {110, 126}, {136, 156}, {156, 138}, {178, 172}}, true, hill, 22);
        pen.Dot(164, 96, 16, {0.99f, 0.74f, 0.28f});
    } else if (key == kReminders) {
        Background(pen, {0.99f, 0.99f, 1.0f}, {0.84f, 0.86f, 0.91f});
        // Things to do, and one that's done.
        static const Color colors[] = {{0.20f, 0.52f, 0.96f}, {0.93f, 0.36f, 0.42f}, {0.98f, 0.62f, 0.22f}};
        for (int i = 0; i < 3; i++) {
            const float y = 78 + i * 50.0f;
            pen.Arc(72, y, 15, 0, 6.2832f, colors[i], 6);
            if (i == 0) {
                pen.Dot(72, y, 8, colors[i]);
            }
            pen.Line(108, y, i == 1 ? 176.0f : 200.0f, y, {0.62f, 0.65f, 0.72f}, 10);
        }
    } else if (key == kClock) {
        Background(pen, {0.24f, 0.26f, 0.32f}, {0.08f, 0.09f, 0.12f});
        pen.Dot(128, 128, 80, white);
        for (int i = 0; i < 12; i++) {
            const float a = i * 0.5236f, x = std::sin(a), y = -std::cos(a);
            pen.Line(128 + x * 62, 128 + y * 62, 128 + x * 70, 128 + y * 70, {0.25f, 0.27f, 0.33f}, i % 3 ? 4.0f : 7.0f);
        }
        pen.Line(128, 128, 98, 108, {0.12f, 0.13f, 0.17f}, 10);
        pen.Line(128, 128, 166, 96, {0.12f, 0.13f, 0.17f}, 8);
        pen.Line(128, 128, 122, 186, {0.98f, 0.55f, 0.16f}, 4);
        pen.Dot(128, 128, 8, {0.98f, 0.55f, 0.16f});
    } else if (key == kCalculator) {
        Background(pen, {0.34f, 0.36f, 0.42f}, {0.14f, 0.15f, 0.19f});
        pen.Fill({58, 48, 198, 92}, 22, {1, 1, 1, 0.92f});
        for (int i = 0; i < 12; i++) {
            const float x = 76 + i % 4 * 34.7f, y = 122 + i / 4 * 36.0f;
            pen.Dot(x, y, 14.5f, i % 4 == 3 ? Color{0.99f, 0.62f, 0.20f} : Color{1, 1, 1, 0.55f});
        }
    } else if (key == kWeather) {
        Background(pen, {0.24f, 0.56f, 0.94f}, {0.46f, 0.78f, 0.98f});
        pen.Dot(158, 98, 40, {1.0f, 0.82f, 0.24f});
        for (auto [x, y, r] : {std::tuple{88.0f, 150.0f, 32.0f}, {128.0f, 128.0f, 44.0f}, {176.0f, 152.0f, 32.0f}}) {
            pen.Dot(x, y, r, white);
        }
        pen.Fill({86, 142, 178, 183}, 6, white);
    } else if (key == kCalendar) {
        Background(pen, {1, 1, 1}, {0.90f, 0.91f, 0.94f});
        pen.Fill({0, 0, 256, 78}, 0, {0.96f, 0.30f, 0.27f});
        SYSTEMTIME t;
        GetLocalTime(&t);
        pen.Text(Format(L"%d", t.wDay), {0, 76, 256, 244}, 122, {0.14f, 0.15f, 0.18f}, false, Ui::Center);
    } else if (key == kAirDrop) {
        Background(pen, {0.36f, 0.76f, 1.0f}, {0.10f, 0.44f, 0.96f});
        // Waves that go out from a point, with something that goes up through them.
        for (int i = 0; i < 3; i++) {
            pen.Arc(128, 140, 34 + i * 28.0f, 2.42f, 7.0f, {1, 1, 1, 1 - i * 0.22f}, 13);
        }
        pen.Path({{128, 142}, {92, 206}, {164, 206}}, true, white, 0);
        pen.Path({{128, 142}, {92, 206}, {164, 206}}, true, white, 14);
    } else if (key == kActivity) {
        Background(pen, {0.20f, 0.24f, 0.28f}, {0.06f, 0.08f, 0.10f});
        pen.Fill({44, 62, 212, 194}, 22, {1, 1, 1, 0.10f});
        pen.Path({{58, 134}, {92, 134}, {108, 92}, {132, 172}, {152, 112}, {164, 134}, {198, 134}}, false, {0.30f, 0.92f, 0.55f}, 11);
    }
}

// The logo, which is also the icon of the file.
inline std::vector<uint32_t> LoadLogo() {
    std::vector<uint32_t> pixels;
    auto icon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, 256, 256, 0);
    ICONINFO parts{};
    if (icon && GetIconInfo(icon, &parts)) {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), 256, -256, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        pixels.resize(256 * 256);
        HDC dc = GetDC(nullptr);
        if (GetDIBits(dc, parts.hbmColor, 0, 256, pixels.data(), &info, DIB_RGB_COLORS) != 256) {
            pixels.clear();
        }
        ReleaseDC(nullptr, dc);
        DeleteObject(parts.hbmColor);
        DeleteObject(parts.hbmMask);
        for (uint32_t& p : pixels) {
            const uint32_t a = p >> 24;
            p = a << 24 | ((p >> 16 & 255) * a / 255) << 16 | ((p >> 8 & 255) * a / 255) << 8 | (p & 255) * a / 255;
        }
    }
    if (icon) {
        DestroyIcon(icon);
    }
    return pixels;
}

// 256 x 256 premultiplied pixels. Empty if it couldn't be drawn.
inline std::vector<uint32_t> DrawIcon(const std::wstring& key) {
    if (key == kShell) {
        return LoadLogo();
    }
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<ID2D1RenderTarget> target;
    D2D1_RENDER_TARGET_PROPERTIES props{};
    props.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
    props.dpiX = props.dpiY = 96;
    if (!Ui::D2d() || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
        FAILED(wic->CreateBitmap(256, 256, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap)) ||
        FAILED(Ui::D2d()->CreateWicBitmapRenderTarget(bitmap.Get(), &props, &target))) {
        return {};
    }
    target->BeginDraw();
    {
        Pen pen(target.Get());
        PaintIcon(pen, key);
    }
    std::vector<uint32_t> pixels(256 * 256);
    if (FAILED(target->EndDraw()) || FAILED(bitmap->CopyPixels(nullptr, 256 * 4, 256 * 256 * 4, (BYTE*)pixels.data()))) {
        return {};
    }
    if (key == kCalendar) {
        // A whole page, so it's round by itself.
        for (int i = 0; i < 256 * 256; i++) {
            const float x = std::max(0.0f, std::fabs(i % 256 - 127.5f) - 52), y = std::max(0.0f, std::fabs(i / 256 - 127.5f) - 52);
            const auto a = (uint32_t)(256 * std::clamp(76.5f - std::sqrt(x * x + y * y), 0.0f, 1.0f));
            const uint32_t c = pixels[i];
            pixels[i] = (((c >> 8 & 0xFF00FF) * a) & 0xFF00FF00) | (((c & 0xFF00FF) * a >> 8) & 0xFF00FF);
        }
    }
    return pixels;
}

}  // namespace own
