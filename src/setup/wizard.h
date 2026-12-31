// The installer: one question on each page, and a button that says yes to all.
#pragma once
#include "../core/window_buttons.h"
#include "../shell/apps.h"
#include "../shell/glass_icons.h"
#include "../shell/glyphs.h"
#include "../shell/own_apps.h"
#include "../widgets/cover_art.h"
#include "install.h"

namespace setup {

class Wizard {
   public:
    enum Mode { kInstall, kUpdate, kRemove };

    // Closes whatever version runs, and gives back Windows its taskbar.
    std::function<void()> stopRunning;

    int Run(Mode mode) {
        m_mode = mode;
        m_choices = Now();
        if (!Create()) {
            return 1;
        }
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (m_work.joinable()) {
            m_work.join();
        }
        return m_state == kFailed ? 1 : 0;
    }

   private:
    static constexpr float kWidth = 720, kHeight = 560, kArt = 300;
    static constexpr UINT kDone = WM_APP + 1;
    enum State { kAsking, kWorking, kReady, kFailed };
    enum Part { kNothing, kYes, kNo, kAll, kBack, kClose, kMinimize, kLanguage };

    struct Step {
        PCWSTR title, text, yes, no;
        bool Choices::*choice;
    };
    static const std::vector<Step>& Steps() {
        static const std::vector<Step> all{
            {L"Dok i pasek menu", L"Dok na dole i pasek menu u góry zamiast paska zadań Windows. Pasek wraca, gdy zamkniesz Furtheris.", L"Włącz", L"Zostaw pasek zadań", &Choices::dock},
            {L"Aplikacje pod klawiszem Win", L"Klawisz Windows otwiera wszystkie programy na całym ekranie zamiast menu Start. W grach działa po staremu.", L"Włącz", L"Zostaw menu Start", &Choices::apps},
            {L"Własne programy", L"Pliki, Notatnik, Pogoda i inne, od Furtheris. Programy Windows, które robią to samo, znikają z widoku, ale nic nie jest usuwane.", L"Włącz", L"Zostaw programy Windows", &Choices::own},
            {L"Powiadomienia i kalendarz", L"Kliknięcie zegara pokazuje kalendarz i powiadomienia ze wszystkich programów. Są czytane tylko na tym komputerze.", L"Włącz", L"Nie teraz", &Choices::notes},
            {L"Szklany kursor", L"Kursor ze szkła, które załamuje to, co jest pod nim, i rozmywa się w ruchu.", L"Włącz", L"Zostaw zwykły", &Choices::cursor},
            {L"Widżety na pulpicie", L"Duży szklany zegar i to, co teraz gra. Można je przesuwać i powiększać.", L"Włącz", L"Nie teraz", &Choices::widgets},
            {L"Start razem z Windowsem", L"Furtheris włączy się sam po zalogowaniu.", L"Włącz", L"Będę uruchamiać sam", &Choices::start},
        };
        return all;
    }

    // ---- The window ----

    bool Create() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1));
        wc.lpszClassName = L"FurtherisSetup";
        RegisterClassExW(&wc);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        HMONITOR monitor = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
        GetMonitorInfoW(monitor, &mi);
        UINT dpi = 96, ignored;
        GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &ignored);
        m_scale = std::min(dpi / 96.0f, (mi.rcWork.bottom - mi.rcWork.top - 16) / kHeight);
        const int w = (int)(kWidth * m_scale), h = (int)(kHeight * m_scale);
        m_window = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, T(L"Instalator Furtheris"), WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU,
                                   (mi.rcWork.left + mi.rcWork.right - w) / 2, (mi.rcWork.top + mi.rcWork.bottom - h) / 2, w, h, nullptr, nullptr, wc.hInstance, this);
        if (!m_window) {
            return false;
        }
        const int round = 2;  // DWMWCP_ROUND
        DwmSetWindowAttribute(m_window, 33, &round, sizeof(round));
        const MARGINS margins{0, 0, 1, 0};
        DwmExtendFrameIntoClientArea(m_window, &margins);  // For the shadow.
        ShowWindow(m_window, SW_SHOWNORMAL);
        SetForegroundWindow(m_window);
        SetTimer(m_window, 1, 15, nullptr);
        return true;
    }

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
        }
        auto* self = (Wizard*)GetWindowLongPtrW(window, GWLP_USERDATA);
        return self ? self->OnMessage(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }
    LRESULT OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        const float x = GET_X_LPARAM(lParam) / m_scale, y = GET_Y_LPARAM(lParam) / m_scale;
        switch (message) {
            case WM_PAINT: {
                PAINTSTRUCT ps;
                BeginPaint(window, &ps);
                Paint();
                EndPaint(window, &ps);
                return 0;
            }
            case WM_ERASEBKGND:
                return 1;
            case WM_NCHITTEST: {
                POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ScreenToClient(window, &p);
                return p.y / m_scale < kArt && At(p.x / m_scale, p.y / m_scale) == kNothing ? HTCAPTION : HTCLIENT;
            }
            case WM_MOUSEMOVE: {
                const Part hot = At(x, y);
                if (hot != m_hot) {
                    m_hot = hot;
                    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
                    TrackMouseEvent(&track);
                    InvalidateRect(window, nullptr, FALSE);
                }
                return 0;
            }
            case WM_MOUSELEAVE:
                m_hot = kNothing;
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            case WM_LBUTTONDOWN:
                m_down = At(x, y);
                SetCapture(window);
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            case WM_LBUTTONUP: {
                const Part down = std::exchange(m_down, kNothing);
                ReleaseCapture();
                if (down == At(x, y)) {
                    Press(down);
                }
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            }
            case WM_KEYDOWN:
                if (wParam == VK_RETURN) {
                    Press(kYes);
                } else if (wParam == VK_ESCAPE) {
                    Press(kClose);
                } else if (wParam == VK_LEFT || wParam == VK_BACK) {
                    Press(kBack);
                }
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            case WM_TIMER:
                if (!m_slide.IsAt(0, 0.002f)) {
                    m_slide.Step(0, 210, 27, 0.016f);
                    InvalidateRect(window, nullptr, FALSE);
                } else if (m_state == kWorking) {
                    InvalidateRect(window, nullptr, FALSE);
                }
                return 0;
            case kDone:
                if (m_work.joinable()) {
                    m_work.join();
                }
                m_state = wParam ? kReady : kFailed;
                m_slide = {1, 0};
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            case WM_CLOSE:
                Press(kClose);
                return 0;
            case WM_DESTROY:
                m_target = nullptr;
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    // ---- What's done ----

    int Last() const { return m_mode == kInstall ? (int)Steps().size() : 0; }  // Page 0 says hello.

    void Go(int page) {
        m_slide = {page > m_page ? 1.0f : -1.0f, 0};
        m_page = page;
    }
    void Press(Part part) {
        if (part == kClose) {
            if (m_state != kWorking) {
                DestroyWindow(m_window);
            }
            return;
        }
        if (part == kMinimize) {
            ShowWindow(m_window, SW_MINIMIZE);
            return;
        }
        if (part == kLanguage) {
            Settings s;
            s.Load();
            s.language = IsPolish() ? 2 : 1;
            g_language = s.language;
            s.Save();
            SetWindowTextW(m_window, T(L"Instalator Furtheris"));
            return;
        }
        if (m_state == kReady) {
            if (part == kYes) {
                if (m_mode != kRemove) {
                    Start(Program(), L"");
                }
                DestroyWindow(m_window);
            }
            return;
        }
        if (m_state == kFailed) {
            if (part == kYes) {
                m_state = kAsking;
                Work();
            }
            return;
        }
        if (m_state != kAsking) {
            return;
        }
        if (part == kBack && m_page > 0) {
            Go(m_page - 1);
        } else if (part == kAll) {
            if (m_page == 0) {
                // Just a look, without putting it anywhere.
                Start(Self(), L"--run");
                DestroyWindow(m_window);
                return;
            }
            for (int i = m_page - 1; i < (int)Steps().size(); i++) {
                m_choices.*Steps()[i].choice = true;
            }
            Work();
        } else if (part == kYes || part == kNo) {
            if (m_page > 0) {
                m_choices.*Steps()[m_page - 1].choice = part == kYes;
            } else if (part == kNo) {
                return;
            }
            if (m_page < Last()) {
                Go(m_page + 1);
            } else {
                Work();
            }
        }
    }
    static void Start(const std::wstring& program, const std::wstring& arguments) {
        std::wstring line = L"\"" + program + L"\"" + (arguments.empty() ? L"" : L" " + arguments);
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi;
        if (CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            AllowSetForegroundWindow(pi.dwProcessId);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    }
    void Work() {
        m_state = kWorking;
        m_since = Seconds();
        m_slide = {1, 0};
        m_work = std::thread([this, window = m_window, mode = m_mode, choices = m_choices] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            const double from = Seconds();
            stopRunning();
            bool good = true;
            if (mode == kInstall) {
                good = Install(choices);
            } else if (mode == kUpdate) {
                good = Update();
            } else {
                TakeBack();
                // What runs can't delete itself, so a copy in the folder for such things does it.
                WCHAR temp[MAX_PATH] = L"";
                GetTempPathW(MAX_PATH, temp);
                const std::wstring copy = std::wstring(temp) + L"Furtheris-uninstall.exe";
                if (Copy(Self(), copy)) {
                    Start(copy, Format(L"--uninstall-finish %u", GetCurrentProcessId()));
                }
            }
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
            // Long enough to see that something happens.
            Sleep((DWORD)(std::max(0.0, 0.9 - (Seconds() - from)) * 1000));
            PostMessageW(window, kDone, good, 0);
        });
    }

    // ---- Where everything is ----

    static bool In(const D2D_RECT_F& r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
    D2D_RECT_F Rect(Part part) const {
        const bool asks = m_state == kAsking, two = asks && m_page > 0;
        switch (part) {
            case kClose: return {16, 15, 39, 37};
            case kMinimize: return {39, 15, 63, 37};
            case kLanguage: return {kWidth - 62, 13, kWidth - 16, 37};
            case kYes: return m_state == kWorking ? D2D_RECT_F{} : two ? D2D_RECT_F{kWidth / 2 + 6, 438, kWidth / 2 + 236, 478} : D2D_RECT_F{kWidth / 2 - 115, 438, kWidth / 2 + 115, 478};
            case kNo: return two ? D2D_RECT_F{kWidth / 2 - 236, 438, kWidth / 2 - 6, 478} : D2D_RECT_F{};
            case kAll: return asks && m_mode == kInstall ? D2D_RECT_F{kWidth / 2 - 150, 490, kWidth / 2 + 150, 514} : D2D_RECT_F{};
            case kBack: return two ? D2D_RECT_F{20, kHeight - 46, 60, kHeight - 14} : D2D_RECT_F{};
            default: return {};
        }
    }
    Part At(float x, float y) const {
        for (int i = kYes; i <= kLanguage; i++) {
            if (In(Rect((Part)i), x, y)) {
                return (Part)i;
            }
        }
        return kNothing;
    }

    // ---- How it looks ----

    void Paint() {
        RECT client;
        GetClientRect(m_window, &client);
        if (!m_target) {
            D2D1_RENDER_TARGET_PROPERTIES props{};
            props.dpiX = props.dpiY = 96 * m_scale;
            D2D1_HWND_RENDER_TARGET_PROPERTIES hwnd{};
            hwnd.hwnd = m_window;
            hwnd.pixelSize = {(UINT32)client.right, (UINT32)client.bottom};
            m_picture = nullptr;
            if (!client.right || !Ui::D2d() || FAILED(Ui::D2d()->CreateHwndRenderTarget(&props, &hwnd, &m_target))) {
                return;
            }
            const int w = client.right, h = client.bottom;
            const std::vector<uint32_t> pixels = wallpaper_art::Render(w, h, true);
            D2D1_BITMAP_PROPERTIES bitmap{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE}, 96 * m_scale, 96 * m_scale};
            m_target->CreateBitmap({(UINT32)w, (UINT32)h}, pixels.data(), w * 4, &bitmap, &m_picture);
        }
        m_target->BeginDraw();
        {
            Pen pen(m_target.Get());
            const D2D_RECT_F all{0, 0, kWidth, kHeight};
            if (m_picture) {
                m_target->DrawBitmap(m_picture.Get(), &all, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
            }
            pen.Fill({0, kArt, kWidth, kHeight}, 0, {0.098f, 0.055f, 0.070f});
            const float slide = m_slide.x, seen = 1 - std::min(1.0f, std::fabs(slide));
            D2D1_LAYER_PARAMETERS layer{};
            layer.contentBounds = all;
            layer.maskTransform._11 = layer.maskTransform._22 = 1;
            layer.opacity = seen;
            m_target->PushLayer(&layer, nullptr);
            D2D1_MATRIX_3X2_F moved{};
            moved._11 = moved._22 = 1, moved._31 = slide * 90;
            m_target->SetTransform(&moved);
            const float x = kWidth / 2, y = kArt / 2 + 8;
            if (m_state == kAsking && m_page > 0) {
                PaintArt(pen, m_page - 1, x, y);
            } else {
                PaintLogo(pen, x, y, 132);
            }
            PaintText(pen);
            moved._31 = 0;
            m_target->SetTransform(&moved);
            m_target->PopLayer();
            PaintButtons(pen);
        }
        if (m_target->EndDraw() == D2DERR_RECREATE_TARGET) {
            m_target = nullptr;
            InvalidateRect(m_window, nullptr, FALSE);
        }
    }

    void PaintText(Pen& pen) {
        std::wstring title, text;
        if (m_state == kWorking) {
            title = m_mode == kRemove ? T(L"Przywracam Windows...") : T(L"Instaluję...");
        } else if (m_state == kFailed) {
            title = T(L"Nie udało się"), text = T(L"Nie mogę zapisać programu w jego folderze. Czasem blokuje to antywirus. W Windows nic się nie zmieniło.");
        } else if (m_state == kReady) {
            title = m_mode == kRemove ? T(L"Windows jest jak przedtem") : T(L"Gotowe");
            text = m_mode == kRemove ? T(L"Notatki i ustawienia Furtheris zostały na dysku, na wypadek powrotu.") : T(L"Każdą z tych rzeczy zmienisz w ustawieniach. Wszystko naraz cofniesz w ustawieniach Windows, w zainstalowanych aplikacjach.");
        } else if (m_page > 0) {
            title = T(Steps()[m_page - 1].title), text = T(Steps()[m_page - 1].text);
        } else if (m_mode == kRemove) {
            title = T(L"Usunąć Furtheris?"), text = T(L"Wrócą pasek zadań i menu Start. Twoje notatki i ustawienia zostaną na dysku.");
        } else if (m_mode == kUpdate) {
            title = Format(T(L"Furtheris %s"), kVersion), text = T(L"Nowa wersja zastąpi obecną. Wszystkie Twoje ustawienia zostają.");
        } else {
            title = T(L"Windows ze szkła"), text = T(L"Zapytam o każdą zmianę osobno. Nic nie jest usuwane, a wszystko da się cofnąć.");
        }
        pen.Text(title, {40, kArt + 22, kWidth - 40, kArt + 62}, 25, {1, 1, 1, 0.97f}, true, Ui::Center);
        pen.Text(text, {110, kArt + 66, kWidth - 110, kArt + 132}, 14.5f, {1, 1, 1, 0.66f}, false, Ui::Center, true);
        if (m_state == kWorking) {
            const float x = kWidth / 2, y = 440, turn = (float)std::fmod(Seconds() - m_since, 1.1) / 1.1f * 2 * glyphs::kPi;
            pen.Arc(x, y, 13, 0, 2 * glyphs::kPi, {1, 1, 1, 0.14f}, 3);
            pen.Arc(x, y, 13, turn, turn + 1.7f, theme::Soft(), 3);
        }
    }

    void PaintButtons(Pen& pen) {
        const bool over = m_hot == kClose || m_hot == kMinimize;
        for (int i = 0; i < 3; i++) {
            const Part part = i ? kMinimize : kClose;
            buttons::Paint(pen.t, i, 27 + i * buttons::kStep, 26, 1, i < 2, i < 2 && over, i < 2 && m_down == part && m_hot == part, true);
        }
        const D2D_RECT_F language = Rect(kLanguage);
        pen.Fill(language, 12, {1, 1, 1, m_hot == kLanguage ? 0.26f : 0.15f});
        pen.Text(IsPolish() ? L"EN" : L"PL", language, 12, {1, 1, 1, 0.95f}, true, Ui::Center);

        auto button = [&](Part part, const std::wstring& text, bool strong) {
            D2D_RECT_F r = Rect(part);
            if (r.right <= r.left) {
                return;
            }
            const float hot = m_hot == part ? 1.0f : 0.0f, less = m_down == part ? 1.0f : 0.0f;
            r.left += less, r.right -= less, r.top += less, r.bottom -= less;
            pen.Fill(r, 20, strong ? Color{0.835f + 0.06f * hot, 0.225f + 0.05f * hot, 0.360f + 0.05f * hot} : Color{1, 1, 1, 0.10f + 0.06f * hot});
            pen.Text(text, {r.left + 10, r.top, r.right - 10, r.bottom - 1}, 14.5f, {1, 1, 1, 0.97f}, strong, Ui::Center);
        };
        if (m_state == kReady) {
            button(kYes, m_mode == kRemove ? T(L"Zamknij") : T(L"Otwórz Furtheris"), true);
        } else if (m_state == kFailed) {
            button(kYes, T(L"Spróbuj jeszcze raz"), true);
        } else if (m_state == kAsking) {
            if (m_page > 0) {
                button(kYes, T(Steps()[m_page - 1].yes), true);
                button(kNo, T(Steps()[m_page - 1].no), false);
            } else {
                button(kYes, m_mode == kRemove ? T(L"Usuń i przywróć Windows") : m_mode == kUpdate ? T(L"Zaktualizuj") : T(L"Zaczynamy"), true);
            }
            if (const D2D_RECT_F all = Rect(kAll); all.right > all.left) {
                pen.Text(m_page ? T(L"Zgadzam się na wszystko, instaluj") : T(L"Uruchom bez instalacji"), all, 13, theme::With(theme::Soft(), m_hot == kAll ? 1.0f : 0.85f), false, Ui::Center);
            }
            if (m_page > 0) {
                const D2D_RECT_F back = Rect(kBack);
                glyphs::Chevron(pen, (back.left + back.right) / 2, (back.top + back.bottom) / 2, 20, {1, 1, 1, m_hot == kBack ? 1.0f : 0.6f}, true);
                const int count = (int)Steps().size();
                for (int i = 0; i < count; i++) {
                    const float x = kWidth / 2 + (i - (count - 1) / 2.0f) * 16;
                    pen.Dot(x, kHeight - 24, i == m_page - 1 ? 3.8f : 3, {1, 1, 1, i == m_page - 1 ? 0.95f : i < m_page - 1 ? 0.5f : 0.22f});
                }
            }
        }
    }

    void PaintLogo(Pen& pen, float x, float y, float size) {
        if (m_logo.empty()) {
            m_logo = own::LoadLogo();
        }
        ComPtr<ID2D1Bitmap> bitmap;
        D2D1_BITMAP_PROPERTIES props{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
        const float h = size / 2;
        for (int i = 5; i > 0; i--) {
            pen.Fill({x - h - i * 3, y - h - i * 3 + 8, x + h + i * 3, y + h + i * 3 + 8}, 32 + i * 3.0f, {0, 0, 0, 0.07f});
        }
        if (!m_logo.empty() && SUCCEEDED(pen.t->CreateBitmap({256, 256}, m_logo.data(), 1024, &props, &bitmap))) {
            const D2D_RECT_F r{x - h, y - h, x + h, y + h};
            pen.t->DrawBitmap(bitmap.Get(), &r, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
        }
    }

    // A pane of glass, as well as it can be drawn without the real one.
    static void Glass(Pen& pen, const D2D_RECT_F& r, float round, float dark = 0.34f) {
        for (int i = 4; i > 0; i--) {
            pen.Fill({r.left - i * 2, r.top - i * 2 + 4, r.right + i * 2, r.bottom + i * 2 + 4}, round + i * 2, {0, 0, 0, 0.05f});
        }
        pen.Fill(r, round, {0.12f, 0.05f, 0.07f, dark});
        pen.Fill(r, round, {1, 1, 1, 0.07f});
        pen.Stroke({r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f}, round, {1, 1, 1, 0.42f}, 1);
    }
    static Color Hue(int i) {
        static const Color all[] = {{0.20f, 0.55f, 0.97f}, {0.18f, 0.74f, 0.44f}, {0.98f, 0.58f, 0.26f}, {0.93f, 0.32f, 0.48f}, {0.55f, 0.40f, 0.94f}, {0.17f, 0.68f, 0.76f}, {0.97f, 0.76f, 0.28f}, {0.24f, 0.27f, 0.34f}};
        return all[i % 8];
    }
    static void Tile(Pen& pen, float x, float y, float size, int i) {
        const float h = size / 2;
        pen.Fill({x - h, y - h, x + h, y + h}, size * 0.29f, Hue(i));
        pen.Stroke({x - h + 0.5f, y - h + 0.5f, x + h - 0.5f, y + h - 0.5f}, size * 0.29f, {1, 1, 1, 0.22f}, 1);
    }

    void PaintArt(Pen& pen, int step, float x, float y) {
        const Color white{1, 1, 1, 0.95f}, soft{1, 1, 1, 0.55f};
        switch (step) {
            case 0: {
                Glass(pen, {x - 236, y - 84, x + 236, y - 52}, 16);
                glyphs::Logo(pen, x - 214, y - 68, 15, white);
                pen.Line(x - 190, y - 68, x - 152, y - 68, white, 4);
                pen.Line(x - 138, y - 68, x - 112, y - 68, soft, 4);
                glyphs::Loupe(pen, x + 122, y - 68, 15, white);
                glyphs::Controls(pen, x + 148, y - 68, 15, white);
                pen.Line(x + 172, y - 68, x + 216, y - 68, white, 4);
                Glass(pen, {x - 217, y + 14, x + 217, y + 84}, 24);
                for (int i = 0; i < 7; i++) {
                    static const float sizes[] = {46, 55, 66}, away[] = {0, 68, 128, 182};
                    const float size = sizes[std::max(0, 2 - std::abs(i - 3))], at = x + (i < 3 ? -1 : 1) * away[std::abs(i - 3)];
                    Tile(pen, at, y + 72 - size / 2, size, i);
                }
                break;
            }
            case 1:
                for (int i = 0; i < 18; i++) {
                    Tile(pen, x + (i % 6 - 2.5f) * 66, y + (i / 6 - 1) * 66 + 6, 46, i * 5 + i / 6);
                }
                break;
            case 2:
                for (int i = 0; i < 8; i++) {
                    static const PCWSTR keys[] = {own::kFiles, own::kNotes, own::kViewer, own::kCalendar, own::kWeather, own::kClock, own::kCalculator, own::kSystem};
                    const float at = x + (i % 4 - 1.5f) * 112.0f, middle = y - 60 + i / 4 * 104.0f;
                    Icon(pen, i, keys[i], at, middle, 64);
                    pen.Text(own::NameOf(keys[i]), {at - 56, middle + 38, at + 56, middle + 58}, 13, white, true, Ui::Center);
                }
                break;
            case 3:
                for (int i = 0; i < 3; i++) {
                    const float top = y - 92 + i * 62.0f;
                    Glass(pen, {x - 150, top, x + 150, top + 54}, 17);
                    Tile(pen, x - 122, top + 27, 32, i + 1);
                    pen.Line(x - 92, top + 20, x - 10 + i * 18.0f, top + 20, white, 5);
                    pen.Line(x - 92, top + 35, x + 90 - i * 30.0f, top + 35, soft, 4);
                }
                break;
            case 4: {
                auto arrow = [&](float ax, float ay, float s, Color fill, Color edge) {
                    const std::vector<D2D1_POINT_2F> p{{ax, ay}, {ax + 0.92f * s, ay + 0.40f * s}, {ax + 0.46f * s, ay + 0.52f * s}, {ax + 0.30f * s, ay + 0.98f * s}};
                    pen.Path(p, true, fill, 0);
                    if (edge.a > 0) {
                        pen.Path(p, true, edge, 2);
                    }
                };
                for (int i = 6; i > 0; i--) {
                    arrow(x - 50 - i * 17.0f, y - 60 + i * 6.0f, 120, {1.0f, 0.82f, 0.84f, 0.055f}, {0, 0, 0, 0});
                }
                arrow(x - 50, y - 60, 120, {1.0f, 0.88f, 0.89f, 0.42f}, {1, 1, 1, 0.85f});
                break;
            }
            case 5: {
                pen.Text(L"10:09", {x - 260, y - 106, x + 260, y + 8}, 104, {1, 1, 1, 0.30f}, true, Ui::Center);
                pen.Text(L"10:09", {x - 260, y - 108, x + 260, y + 6}, 104, {1, 1, 1, 0.62f}, true, Ui::Center);
                const D2D_RECT_F card{x - 128, y + 16, x + 128, y + 92};
                Glass(pen, card, 18);
                pen.Fill({card.left + 10, card.top + 10, card.left + 66, card.bottom - 10}, 11, Hue(2));
                music::PaintNote(pen, card.left + 37, y + 55, 50, white);
                pen.Line(card.left + 82, y + 34, card.left + 160, y + 34, white, 5);
                pen.Line(card.left + 82, y + 49, card.right - 18, y + 49, {1, 1, 1, 0.28f}, 3);
                pen.Line(card.left + 82, y + 49, card.left + 140, y + 49, white, 3);
                for (int i = -1; i <= 1; i++) {
                    glyphs::Media(pen, i == 0 ? 2 : i, card.left + 160 + i * 34.0f, y + 71, 16, white);
                }
                break;
            }
            default: {
                Glass(pen, {x - 62, y - 62, x + 62, y + 62}, 62);
                pen.Arc(x, y + 3, 28, -0.9f, glyphs::kPi + 0.9f, white, 7);
                pen.Line(x, y - 34, x, y - 4, white, 7);
            }
        }
    }
    void Icon(Pen& pen, int i, PCWSTR key, float x, float y, float size) {
        if (m_icons[i].empty()) {
            m_icons[i] = own::DrawIcon(key);
            if (const auto icon = WindowsIcon(key)) {
                // On a light tile, as most of them have no shape of their own.
                const std::vector<uint32_t> small = GlassIcons::Scale(icon->pixels, icon->size, 168);
                m_icons[i].assign(256 * 256, 0);
                for (int y = 0; y < 256; y++) {
                    const uint32_t light = 250 - y / 9;
                    for (int x = 0; x < 256; x++) {
                        const uint32_t p = x >= 44 && x < 212 && y >= 44 && y < 212 ? small[(size_t)(y - 44) * 168 + (x - 44)] : 0, rest = 255 - (p >> 24);
                        auto part = [&](int at) { return std::min(255u, (p >> at & 255) + light * rest / 255) << at; };
                        m_icons[i][(size_t)y * 256 + x] = 0xFF000000 | part(16) | part(8) | part(0);
                    }
                }
            }
        }
        ComPtr<ID2D1Bitmap> bitmap;
        ComPtr<ID2D1BitmapBrush> brush;
        D2D1_BITMAP_PROPERTIES props{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
        const D2D1_BITMAP_BRUSH_PROPERTIES tiles{D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR};
        const float h = size / 2;
        D2D1_BRUSH_PROPERTIES at{1, {}};
        at.transform._11 = at.transform._22 = size / 256, at.transform._31 = x - h, at.transform._32 = y - h;
        for (int k = 4; k > 0; k--) {
            pen.Fill({x - h - k * 2, y - h - k * 2 + 5, x + h + k * 2, y + h + k * 2 + 5}, size * 0.27f + k * 2, {0, 0, 0, 0.06f});
        }
        if (!m_icons[i].empty() && SUCCEEDED(pen.t->CreateBitmap({256, 256}, m_icons[i].data(), 1024, &props, &bitmap)) &&
            SUCCEEDED(pen.t->CreateBitmapBrush(bitmap.Get(), &tiles, &at, &brush))) {
            const D2D1_ROUNDED_RECT shape{{x - h, y - h, x + h, y + h}, size * 0.27f, size * 0.27f};
            pen.t->FillRoundedRectangle(&shape, brush.Get());
        }
    }

    Mode m_mode = kInstall;
    State m_state = kAsking;
    Choices m_choices;
    HWND m_window = nullptr;
    ComPtr<ID2D1HwndRenderTarget> m_target;
    ComPtr<ID2D1Bitmap> m_picture;
    std::vector<uint32_t> m_logo, m_icons[8];
    std::thread m_work;
    Spring m_slide;
    Part m_hot = kNothing, m_down = kNothing;
    int m_page = 0;
    float m_scale = 1;
    double m_since = 0;
};

}  // namespace setup
