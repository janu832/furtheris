// All windows next to each other, to choose from.
#pragma once
#include "glass_icons.h"
#include "layer.h"
#include "popup.h"
#include "pulls.h"

class Overview {
   public:
    struct One {
        HWND window = nullptr;
        std::wstring title;
        std::shared_ptr<IconImage> icon;
        RECT place{};
    };
    std::function<void(HWND)> choose;  // Null for the desktop.
    std::function<void()> onClosed;

    HWND Window() const { return m_host.Window(); }
    HWND Front() const { return m_front.Window(); }
    bool IsOpen() const { return m_open; }
    bool IsVisible() const { return m_visible; }
    RECT Area() const { return m_label; }

    void Destroy() {
        Drop();
        m_front.Destroy();
        m_host.Destroy();
    }

    // `free` is what the menu bar and the dock leave. The first window is the top one.
    bool Open(std::vector<One> all, const RECT& screen, const RECT& free, float scale, HWND back) {
        if (m_visible || !m_host.Create(true) || !m_front.Create(L"FurtherisOverview")) {
            return false;
        }
        m_host.onMessage = [this](HWND window, UINT message, WPARAM wParam, LPARAM lParam) { return OnMessage(window, message, wParam, lParam); };
        m_screen = screen, m_free = free, m_scale = scale, m_back = back;
        m_all.clear();
        if (HWND desktop = film::Desktop()) {
            m_desktop = m_host.Add(desktop);
            if (m_desktop) {
                PictureHost::Put(m_desktop, {0, 0, screen.right - screen.left, screen.bottom - screen.top});
            }
        }
        // What's added last is on top.
        for (auto one = all.rbegin(); one != all.rend(); ++one) {
            Tile tile;
            static_cast<One&>(tile) = std::move(*one);
            tile.picture = m_host.Add(tile.window, &tile.size);
            if (!tile.picture && !g_testDraw) {
                continue;
            }
            if (RECT& r = tile.place; r.bottom - r.top < 80 && tile.size.cx > 0 && tile.size.cy > 0) {
                // One that has never been shown yet doesn't know its size.
                const LONG x = (screen.left + screen.right - tile.size.cx) / 2, y = (screen.top + screen.bottom - tile.size.cy) / 2;
                r = {x, y, x + tile.size.cx, y + tile.size.cy};
            }
            tile.left.x = (float)(tile.place.left - screen.left), tile.top.x = (float)(tile.place.top - screen.top);
            tile.right.x = (float)(tile.place.right - screen.left), tile.bottom.x = (float)(tile.place.bottom - screen.top);
            m_all.push_back(std::move(tile));
        }
        m_open = m_visible = m_dirty = m_paint = true;
        m_hot = -1;
        m_byKeys = false;
        m_shown = {};
        m_openedAt = Seconds();
        Arrange();
        Put();
        m_host.Show(screen);
        m_had = false;
        m_claims = 0;
        m_claimAt = 0;
        Claim();
        m_front.Show(screen);
        return true;
    }

    void Close(HWND chosen = nullptr, bool giveBack = true) {
        if (!m_open) {
            return;
        }
        m_open = false;
        m_chosen = chosen;
        for (Tile& tile : m_all) {
            const RECT& r = tile.place;
            tile.goal = {(float)(r.left - m_screen.left), (float)(r.top - m_screen.top), (float)(r.right - m_screen.left), (float)(r.bottom - m_screen.top)};
        }
        // It comes to the front behind the pictures, and its picture too.
        for (size_t i = 0; chosen && i + 1 < m_all.size(); i++) {
            if (m_all[i].window == chosen) {
                std::rotate(m_all.begin() + i, m_all.begin() + i + 1, m_all.end());
                Tile& top = m_all.back();
                if (top.picture) {
                    LivePictures::Drop(top.picture);
                    top.picture = m_host.Add(top.window, &top.size);
                }
                break;
            }
        }
        m_hot = -1;
        if (chosen && choose) {
            choose(chosen);
        } else if (giveBack && m_back && IsWindow(m_back)) {
            SetForegroundWindow(m_back);
        }
        m_dirty = m_paint = true;
    }

    bool Step(float dt) {
        if (!m_visible) {
            return false;
        }
        KeepKeyboard();
        if (std::erase_if(m_all, [](Tile& tile) {
                const bool gone = !IsWindow(tile.window) || (!g_testDraw && !IsWindowVisible(tile.window));
                if (gone && tile.picture) {
                    LivePictures::Drop(tile.picture);
                }
                return gone;
            })) {
            m_hot = -1;
            if (m_open) {
                Arrange();  // Those on their way back go on.
            }
            m_paint = m_dirty = true;
        }
        bool moving = false;
        for (Tile& tile : m_all) {
            for (auto [side, goal] : {std::pair{&tile.left, tile.goal.left}, {&tile.top, tile.goal.top}, {&tile.right, tile.goal.right}, {&tile.bottom, tile.goal.bottom}}) {
                if (side->IsAt(goal, 0.3f)) {
                    *side = {goal, 0};
                } else {
                    side->Step(goal, 230, 29, dt);
                    moving = true;
                }
            }
        }
        const float target = m_open ? 1.0f : 0.0f;
        if (!m_shown.IsAt(target, 0.004f)) {
            m_shown.Step(target, m_open ? 160 : 700, m_open ? 26 : 52, dt);
            m_dirty = true;
        } else {
            m_shown = {target, 0};
        }
        if (moving) {
            Put();
            m_dirty = m_paint = true;
        }
        m_moving = moving;
        if (!m_open && !moving) {
            m_visible = false;
            m_front.Hide();
            m_host.Hide();
            m_canvas.Reset();
            m_icons.Clear();
            Drop();
            if (onClosed) {
                onClosed();
            }
            return false;
        }
        return m_dirty;
    }
    bool IsBusy() const { return m_visible && (m_moving || m_dirty); }
    void Invalidate() { m_dirty = true; }
    void Lost() {
        m_front.Lost();
        m_canvas.Reset();
        m_icons.Lost();
        m_paint = m_dirty = true;
    }

    HRESULT Draw(Compositor& c) {
        m_dirty = false;
        if (m_paint || !m_canvas.view) {
            m_paint = false;
            m_canvas.Paint(c.Device(), (float)(m_screen.right - m_screen.left), (float)(m_screen.bottom - m_screen.top), [&](Pen& pen) { Paint(pen); });
        }
        return m_front.Draw(c, [&](GlassPainter& painter, const Backdrops& back) {
            const float shown = std::clamp(m_shown.x, 0.0f, 1.0f);
            for (const D2D_RECT_F& r : m_glasses) {
                GlassStyle glass = Popup::FrostedGlass(m_scale, IsDark());
                glass.radius = (r.bottom - r.top) / 2;
                glass.bevel = 8 * m_scale;
                painter.Glass(r, glass, back.soft, 14 * m_scale, shown);
            }
            if (m_canvas.view) {
                painter.Picture({0, 0, m_canvas.width, m_canvas.height}, m_canvas.view.Get(), shown);
            }
        });
    }

    // What to do when it doesn't have the keyboard: `had` it before, `since` it opened, and
    // `unseen` is the window that has it now.
    enum Loss { kWait, kTakeBack, kLeave };
    static Loss WhenLost(bool had, double since, bool unseen, int claims) {
        // Right after it opens, others still get it: the app that was used before the control
        // center, a window from the side that has just arrived, or one that only watches. That
        // isn't someone who has chosen something else.
        if (since < 1.2 || unseen) {
            return claims < 12 ? kTakeBack : kWait;
        }
        return had ? kLeave : kWait;  // Without the keyboard it still works with the mouse.
    }

   private:
    void Claim() {
        SetForegroundWindow(m_host.Window());
        if (GetForegroundWindow() != m_host.Window()) {
            windows::MayComeToFront();
            SetForegroundWindow(m_host.Window());
        }
        SetFocus(m_host.Window());
    }
    void KeepKeyboard() {
        if (!m_open) {
            return;
        }
        HWND front = GetForegroundWindow();
        if (front == m_host.Window()) {
            m_had = true;
            return;
        }
        const double now = Seconds();
        // While they change places there's none for a moment.
        const Loss loss = WhenLost(m_had, now - m_openedAt, !front || windows::IsUnseen(front), m_claims);
        if (loss == kLeave) {
            Close(nullptr, false);
        } else if (loss == kTakeBack && now >= m_claimAt) {
            m_claimAt = now + 0.1;
            if (!m_claims++) {
                Log(Format(L"All windows: the keyboard went to \"%s\", %.2f s after opening", front ? windows::ClassOf(front).c_str() : L"", now - m_openedAt));
            }
            Claim();
        }
    }
    struct Tile : One {
        HTHUMBNAIL picture = nullptr;
        SIZE size{};
        Spring left, top, right, bottom;
        Box goal;
        Box Now() const { return {left.x, top.x, right.x, bottom.x}; }
    };

    void Drop() {
        for (Tile& tile : m_all) {
            if (tile.picture) {
                LivePictures::Drop(tile.picture);
            }
        }
        m_all.clear();
        if (m_desktop) {
            LivePictures::Drop(m_desktop);
            m_desktop = nullptr;
        }
    }

    void Arrange() {
        std::vector<Box> windows;
        for (const Tile& tile : m_all) {
            const RECT& r = tile.place;
            windows.push_back({(float)(r.left - m_screen.left), (float)(r.top - m_screen.top), (float)std::max(r.right - m_screen.left, r.left - m_screen.left + 1),
                               (float)std::max(r.bottom - m_screen.top, r.top - m_screen.top + 1)});
        }
        const float s = m_scale;
        const Box area{(float)(m_free.left - m_screen.left) + 48 * s, (float)(m_free.top - m_screen.top) + 34 * s, (float)(m_free.right - m_screen.left) - 48 * s,
                       (float)(m_free.bottom - m_screen.top) - 26 * s};
        const auto spread = SpreadWindows(windows, area, 34 * s, 38 * s);
        for (size_t i = 0; i < m_all.size(); i++) {
            m_all[i].goal = spread[i];
        }
    }

    void Put() {
        for (const Tile& tile : m_all) {
            const Box now = tile.Now();
            if (tile.picture) {
                PictureHost::Put(tile.picture, {std::lround(now.left), std::lround(now.top), std::lround(now.right), std::lround(now.bottom)});
            }
        }
    }

    // Names, icons, and what's around the one under the cursor.
    void Paint(Pen& pen) {
        const float s = m_scale;
        const GlassLook look = GlassLook::Now();
        const Color ink = IsDark() ? Color{1, 1, 1, 0.95f} : Color{0.05f, 0.055f, 0.07f, 0.95f};
        m_glasses.clear();
        m_label = {};
        m_icons.Begin();
        auto label = [&](const std::wstring& text, float x, float y, float most) {
            const float w = std::min(most, Ui::Width(text, 13.5f * s) + 30 * s), h = 28 * s;
            const D2D_RECT_F r{std::round(x - w / 2), std::round(y), std::round(x + w / 2), std::round(y + h)};
            m_glasses.push_back(r);
            const RECT area{m_screen.left + (LONG)r.left - 20, m_screen.top + (LONG)r.top - 20, m_screen.left + (LONG)r.right + 20, m_screen.top + (LONG)r.bottom + 20};
            UnionRect(&m_label, &m_label, &area);
            pen.Text(text, {r.left + 14 * s, r.top, r.right - 14 * s, r.bottom}, 13.5f * s, ink, false, Ui::Center);
        };
        if (m_all.empty() && m_open) {
            label(T(L"Brak otwartych okien"), (m_free.left + m_free.right) / 2.0f - m_screen.left, (m_free.top + m_free.bottom) / 2.0f - m_screen.top, 400 * s);
        }
        for (int i = 0; i < (int)m_all.size(); i++) {
            const Tile& tile = m_all[i];
            const Box r = tile.Now();
            if (g_testDraw) {
                pen.Fill({r.left, r.top, r.right, r.bottom}, 8 * s, IsDark() ? Color{0.13f, 0.14f, 0.16f} : Color{0.95f, 0.95f, 0.97f});
                pen.Fill({r.left, r.top, r.right, r.top + 22 * s}, 8 * s, {0.5f, 0.55f, 0.65f, 0.35f});
            }
            if (!m_open) {
                continue;
            }
            const bool hot = i == m_hot;
            if (hot) {
                const float o = 5 * s;
                pen.Stroke({r.left - o, r.top - o, r.right + o, r.bottom + o}, 11 * s, theme::Accent(), 4 * s);
                const V2 x = CloseAt(tile);
                pen.Dot(x.x, x.y, 12 * s, {0.16f, 0.17f, 0.20f, 0.96f});
                pen.Arc(x.x, x.y, 12 * s, 0, 360, {1, 1, 1, 0.35f}, 1 * s);
                const float a = 3.8f * s;
                const Color c = m_onClose ? Color{1, 0.42f, 0.40f} : Color{1, 1, 1, 0.95f};
                pen.Line(x.x - a, x.y - a, x.x + a, x.y + a, c, 1.8f * s);
                pen.Line(x.x - a, x.y + a, x.x + a, x.y - a, c, 1.8f * s);
            }
            if (tile.icon && r.W() > 60 * s) {
                const float size = std::round(std::min(46 * s, r.H() * 0.45f)), x = std::round(r.X() - size / 2), y = std::round(r.bottom - size * 0.62f);
                m_icons.Paint(pen, tile.icon, {x, y, x + size, y + size}, look);
            }
            if (hot) {
                label(tile.title, r.X(), r.bottom + 21 * s, std::max(r.W() + 30 * s, 220 * s));
            }
        }
    }
    V2 CloseAt(const Tile& tile) const {
        const Box r = tile.Now();
        return {r.left + 1 * m_scale, r.top + 1 * m_scale};
    }

    int At(float x, float y, bool& onClose) const {
        onClose = false;
        for (int i = (int)m_all.size() - 1; i >= 0; i--) {
            const Box r = m_all[i].Now();
            const V2 c = CloseAt(m_all[i]);
            if (std::hypot(x - c.x, y - c.y) < 13 * m_scale && i == m_hot) {
                onClose = true;
                return i;
            }
            const float o = 14 * m_scale;
            if (x >= r.left - o && x < r.right + o && y >= r.top - o && y < r.bottom + 2 * o) {
                return i;
            }
        }
        return -1;
    }
    void SetHot(int hot, bool onClose) {
        if (hot != m_hot || onClose != m_onClose) {
            m_hot = hot, m_onClose = onClose;
            m_paint = m_dirty = true;
        }
    }
    // The closest one in a direction.
    void Go(int dx, int dy) {
        if (m_all.empty()) {
            return;
        }
        if (m_hot < 0) {
            SetHot((int)m_all.size() - 1, false);
            return;
        }
        const Box from = m_all[m_hot].goal;
        int best = -1;
        float least = 1e9f;
        for (int i = 0; i < (int)m_all.size(); i++) {
            const float x = m_all[i].goal.X() - from.X(), y = m_all[i].goal.Y() - from.Y();
            const float ahead = x * dx + y * dy, aside = std::fabs(dx ? y : x);
            if (i != m_hot && ahead > 4 && ahead + 2.5f * aside < least) {
                least = ahead + 2.5f * aside, best = i;
            }
        }
        if (best >= 0) {
            SetHot(best, false);
        }
    }

    LRESULT OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        const float x = (float)GET_X_LPARAM(lParam), y = (float)GET_Y_LPARAM(lParam);
        bool onClose = false;
        switch (message) {
            case WM_ERASEBKGND:
                return 1;
            case WM_MOUSEMOVE:
                if (m_open && (x != m_x || y != m_y)) {
                    const bool first = m_x < -1e5f;
                    m_x = x, m_y = y;
                    if (!first || Seconds() - m_openedAt > 0.25) {
                        const int at = At(x, y, onClose);
                        SetHot(at, onClose);
                    }
                }
                return 0;
            case WM_LBUTTONUP:
            case WM_MBUTTONUP: {
                if (!m_open) {
                    return 0;
                }
                const int at = At(x, y, onClose);
                if (at >= 0 && (onClose || message == WM_MBUTTONUP)) {
                    windows::Command(m_all[at].window, SC_CLOSE);
                } else {
                    Close(at >= 0 ? m_all[at].window : nullptr);
                }
                return 0;
            }
            case WM_RBUTTONUP:
                Close();
                return 0;
            case WM_KEYDOWN:
                if (!m_open) {
                    return 0;
                }
                switch (wParam) {
                    case VK_ESCAPE:
                        Close();
                        break;
                    case VK_RETURN:
                    case VK_SPACE:
                        Close(m_hot >= 0 ? m_all[m_hot].window : nullptr);
                        break;
                    case VK_LEFT:
                    case VK_RIGHT:
                        Go(wParam == VK_LEFT ? -1 : 1, 0);
                        break;
                    case VK_UP:
                    case VK_DOWN:
                        Go(0, wParam == VK_UP ? -1 : 1);
                        break;
                    case VK_TAB:
                        if (!m_all.empty()) {
                            const int n = (int)m_all.size();
                            SetHot((m_hot + (GetKeyState(VK_SHIFT) < 0 ? 1 : n - 1)) % n, false);
                        }
                        break;
                    case VK_DELETE:
                        if (m_hot >= 0) {
                            windows::Command(m_all[m_hot].window, SC_CLOSE);
                        }
                        break;
                }
                return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    PictureHost m_host;
    Layer m_front;
    HTHUMBNAIL m_desktop = nullptr;
    std::vector<Tile> m_all;  // From the lowest one up.
    std::vector<D2D_RECT_F> m_glasses;
    RECT m_screen{}, m_free{}, m_label{};
    float m_scale = 1, m_x = -1e6f, m_y = -1e6f;
    HWND m_back = nullptr, m_chosen = nullptr;
    bool m_open = false, m_visible = false, m_dirty = false, m_paint = true, m_moving = false, m_onClose = false, m_byKeys = false;
    int m_hot = -1;
    double m_openedAt = 0, m_claimAt = 0;
    bool m_had = false;  // The keyboard.
    int m_claims = 0;
    Spring m_shown;
    Canvas m_canvas;
    GlassIcons m_icons;
};
