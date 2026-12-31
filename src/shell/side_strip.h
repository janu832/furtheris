// The windows that wait on the side: small live pictures with the icons of their apps.
// A click changes them with what's used, and one can be dragged to it.
#pragma once
#include "glass_icons.h"
#include "layer.h"
#include "popup.h"
#include "pulls.h"
#include "side_cards.h"
#include "side_list.h"

class SideStrip {
   public:
    std::function<std::shared_ptr<IconImage>(HWND)> iconOf;
    std::function<RECT(HWND, SIZE)> partOf;  // Of the picture of a window, what can be seen.
    std::function<bool(HWND)> isMoving;      // On its way here or back.
    std::function<bool(HWND)> isLeaving;     // Still there, but will be covered in a moment.
    std::function<void(unsigned)> choose, join;
    std::function<void(unsigned, POINT)> menu;

    static constexpr float kColumn = 176;  // The room that it needs.
    HWND Window() const { return m_host.Window(); }
    HWND Front() const { return m_front.Window(); }
    bool Ours(HWND window) const {
        return window && (window == m_host.Window() || window == m_front.Window() || window == m_cards.Window() || std::any_of(m_frames.begin(), m_frames.end(), [&](auto& frame) { return frame->host.Window() == window; }));
    }
    // The pictures. Each has a window of its own, as Windows rounds the corners of windows.
    std::vector<HWND> Frames() const {
        std::vector<HWND> all;
        for (auto& frame : m_frames) {
            all.push_back(frame->host.Window());
        }
        all.push_back(m_cards.Window());
        return all;
    }
    bool IsShown() const { return m_shown; }

    void Destroy() {
        Hide();
        m_front.Destroy();
        m_host.Destroy();
        for (auto& frame : m_frames) {
            frame->host.Destroy();
        }
        m_frames.clear();
        m_cards.Destroy();
    }
    // `free` is what the menu bar and the dock leave of the screen.
    void Place(const RECT& screen, const RECT& free, float scale, bool right) {
        if (!EqualRect(&screen, &m_screen) || !EqualRect(&free, &m_free) || scale != m_scale || right != m_right) {
            m_screen = screen, m_free = free, m_scale = scale, m_right = right;
            m_placed = false;
            Arrange();
        }
    }
    // What's shown now. Returns whether windows were made for it.
    bool changed = false;  // Set by it when there are others than before.
    bool Sync(const SideList& list) {
        std::vector<Tile> next;
        for (unsigned id : list.Side()) {
            if ((int)next.size() == Most()) {
                break;
            }
            std::vector<HWND> windows = list.Waiting(id);
            if (windows.size() > 3) {
                windows.resize(3);
            }
            const auto at = std::find_if(m_tiles.begin(), m_tiles.end(), [&](const Tile& t) { return t.id == id; });
            if (at != m_tiles.end() && at->windows == windows) {
                next.push_back(std::move(*at));
                m_tiles.erase(at);
                continue;
            }
            Tile tile;
            tile.id = id, tile.windows = windows;
            if (at != m_tiles.end()) {
                tile.y = at->y, tile.hot = at->hot;
            }
            next.push_back(std::move(tile));
        }
        const bool same = m_tiles.empty() && std::all_of(next.begin(), next.end(), [](const Tile& t) { return t.made; });
        for (Tile& tile : m_tiles) {
            Drop(tile);
        }
        m_tiles = std::move(next);
        if (same) {
            return false;
        }
        changed = true;
        bool made = false;
        if (!m_tiles.empty() && !m_host.Window()) {
            if (!m_host.Create(true) || !m_front.Create(L"FurtherisSide")) {
                m_tiles.clear();
                return false;
            }
            SetWindowLongPtrW(m_host.Window(), GWL_EXSTYLE, GetWindowLongPtrW(m_host.Window(), GWL_EXSTYLE) | WS_EX_NOACTIVATE | (g_testDraw ? WS_EX_LAYERED : 0));
            if (g_testDraw) {
                SetLayeredWindowAttributes(m_host.Window(), 0, 1, LWA_ALPHA);
            }
            m_host.onMessage = [this](HWND window, UINT message, WPARAM wParam, LPARAM lParam) { return OnMessage(window, message, wParam, lParam); };
            made = true;
        }
        for (Tile& tile : m_tiles) {
            if (!tile.made) {
                made |= Add(tile);
            }
        }
        std::vector<SideCards::Card*> cards;
        for (Tile& tile : m_tiles) {
            for (size_t i = tile.cards.size(); i-- > 0;) {
                if (tile.cards[i]) {
                    cards.push_back(tile.cards[i].get());
                }
            }
        }
        m_cards.Order(cards);
        m_hot = m_down = -1;
        Arrange();
        m_paint = m_put = true;
        return made;
    }
    void Hide() {
        for (Tile& tile : m_tiles) {
            Drop(tile);
        }
        m_tiles.clear();
        m_cards.Order({});
        m_cards.Commit();
        m_hot = m_down = -1;
        m_dragging = false;
        m_out = {1, 0};
        Vanish();
    }

    // Not to be seen until the next step.
    void Away() {
        m_out = {1, 0};
        Vanish();
    }

    // Where the picture of a window is on the screen, for its way here and back.
    bool PlaceOf(HWND window, Box& place) const {
        for (const Tile& tile : m_tiles) {
            for (size_t i = 0; i < tile.windows.size(); i++) {
                if (tile.windows[i] == window) {
                    place = PictureAt(tile, i, 0);
                    if (i < tile.cards.size() && tile.cards[i]) {
                        // As it looks there, turned.
                        const float less = place.W() * (1 - SideCards::kWide), low = place.H() * (1 - SideCards::kFar) / 4;
                        (m_right ? place.left : place.right) += m_right ? less : -less;
                        place.top += low, place.bottom -= low;
                    }
                    return true;
                }
            }
        }
        return false;
    }
    bool Holds(HWND window) const {
        Box place;
        return PlaceOf(window, place);
    }
    // The part of the screen that it takes.
    RECT Column() const {
        const LONG w = (LONG)std::lround(kColumn * m_scale);
        return m_right ? RECT{m_screen.right - w, m_free.top, m_screen.right, m_free.bottom} : RECT{m_screen.left, m_free.top, m_screen.left + w, m_free.bottom};
    }

    // `covered`: a window is where it would be. Then it comes when the cursor is at the edge.
    bool Step(double now, float dt, bool covered, bool never) {
        if (m_tiles.empty()) {
            Vanish();
            return false;
        }
        POINT cursor{};
        GetCursorPos(&cursor);
        const RECT column = Column();
        const bool atEdge = cursor.y >= column.top && cursor.y < column.bottom && (m_right ? cursor.x >= m_screen.right - 1 : cursor.x <= m_screen.left);
        if (!atEdge) {
            m_edgeAt = now;
        }
        if (now - m_edgeAt > 0.12 || (m_out.x < 0.5f && PtInRect(&column, cursor)) || m_dragging) {
            m_wantedUntil = now + 0.35;
        }
        const float out = never || (covered && now > m_wantedUntil) ? 1.0f : 0.0f;
        if (!m_out.IsAt(out, 0.002f)) {
            m_out.Step(out, 260, 31, dt);
            m_put = m_paint = true;
        } else if (m_out.x != out) {
            m_out = {out, 0};
            m_put = m_paint = true;
        }
        if (m_out.x == 1) {
            Vanish();
            return false;
        }
        for (int i = 0; i < (int)m_tiles.size(); i++) {
            Tile& tile = m_tiles[i];
            const float hot = i == m_hot || (m_dragging && i == m_down) ? 1.0f : 0.0f;
            for (auto [what, goal] : {std::pair{&tile.y, tile.goal}, {&tile.hot, hot}}) {
                if (!what->IsAt(goal, 0.004f)) {
                    what->Step(goal, 300, 30, dt);
                    m_put = m_paint = true;
                } else if (what->x != goal) {
                    *what = {goal, 0};
                    m_put = m_paint = true;
                }
            }
            for (size_t k = 0; k < tile.windows.size(); k++) {
                // Until the real one is gone, or while it's on its way, it isn't here too.
                const bool there = g_testDraw || (IsIconic(tile.windows[k]) && !isMoving(tile.windows[k])) || isLeaving(tile.windows[k]);
                if (there != tile.there[k]) {
                    tile.there[k] = there;
                    m_put = m_paint = true;
                }
            }
        }
        if (!m_shown) {
            m_shown = true;
            m_placed = false;
        }
        if (!m_placed) {
            m_placed = true;
            Settle();
            m_put = m_paint = true;
        }
        if (m_put) {
            m_put = false;
            Put();
        }
        m_moving = m_paint;
        return m_paint;
    }
    bool IsBusy() const { return m_shown && m_moving; }
    void Lost() {
        m_front.Lost();
        m_canvas.Reset();
        m_icons.Lost();
        m_paint = true;
    }
    void Raise() {
        if (m_shown) {
            SetWindowPos(m_host.Window(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
            for (auto& frame : m_frames) {
                if (frame->shown) {
                    SetWindowPos(frame->host.Window(), m_host.Window(), 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
                }
            }
            if (m_cards.Window()) {
                m_cards.Under(m_host.Window());
            }
            m_front.Raise();
        }
    }

    HRESULT Draw(Compositor& c) {
        m_paint = false;
        const RECT all = m_front.Area();
        m_canvas.Paint(c.Device(), (float)(all.right - all.left), (float)(all.bottom - all.top), [&](Pen& pen) { Paint(pen); });
        return m_front.Draw(c, [&](GlassPainter& painter, const Backdrops&) {
            if (m_canvas.view) {
                painter.Picture({0, 0, m_canvas.width, m_canvas.height}, m_canvas.view.Get(), 1);
            }
        });
    }

   private:
    static constexpr float kWidth = 138, kHeight = 90, kEdge = 15, kGrown = 1.07f;
    struct Frame {
        PictureHost host;
        HTHUMBNAIL picture = nullptr;
        RECT at{}, to{}, part{};
        bool used = false, shown = false;
    };
    struct Tile {
        unsigned id = 0;
        std::vector<HWND> windows;  // The first one is on top.
        // One for each: turned ones, or flat ones where that doesn't work.
        std::vector<std::unique_ptr<SideCards::Card>> cards;
        std::vector<Frame*> frames;
        bool made = false;
        SIZE size[3]{};
        bool there[3]{};
        Spring y, hot;
        float goal = 0;
    };

    int Most() const { return std::clamp((int)((m_free.bottom - m_free.top) / (100 * m_scale)), 1, 8); }
    float Pitch() const {
        const float n = (float)std::max<size_t>(1, m_tiles.size());
        return std::min(126 * m_scale, (m_free.bottom - m_free.top - 20 * m_scale) / n);
    }
    void Arrange() {
        const float pitch = Pitch(), middle = (m_free.top + m_free.bottom) / 2.0f;
        for (size_t i = 0; i < m_tiles.size(); i++) {
            Tile& tile = m_tiles[i];
            tile.goal = middle + ((float)i - (m_tiles.size() - 1) / 2.0f) * pitch;
            if (tile.y.x == 0) {
                tile.y = {tile.goal, 0};
            }
        }
        m_placed = false;
    }
    // Returns whether a window was made for it.
    bool Add(Tile& tile) {
        bool made = false;
        tile.made = true;
        tile.frames.assign(tile.windows.size(), nullptr);
        tile.cards.clear();
        tile.cards.resize(tile.windows.size());
        const bool had = m_cards.Window() != nullptr;
        for (size_t i = tile.windows.size(); m_cards.Ready() && i-- > 0;) {
            SIZE all{};
            HTHUMBNAIL picture = m_host.Add(tile.windows[i], &all);
            LivePictures::Drop(picture);
            if (all.cx <= 0 || all.cy <= 0) {
                all = {160, 100};
            }
            const RECT part = partOf(tile.windows[i], all);
            tile.size[i] = {part.right - part.left, part.bottom - part.top};
            const Box to = PictureAt(tile, i, 0);
            // A bit bigger than it's shown, so that it's sharp when it grows.
            const SIZE drawn{std::max(16L, std::lround(to.W() * kGrown)), std::max(12L, std::lround(to.H() * kGrown))};
            tile.cards[i] = m_cards.Add(tile.windows[i], part, drawn, 9 * m_scale * kGrown);
            tile.there[i] = false;
        }
        made |= !had && m_cards.Window();
        // What's put there last is on top.
        for (size_t i = tile.windows.size(); i-- > 0;) {
            if (tile.cards[i]) {
                continue;
            }
            auto free = std::find_if(m_frames.begin(), m_frames.end(), [](auto& frame) { return !frame->used; });
            if (free == m_frames.end()) {
                auto frame = std::make_unique<Frame>();
                if (!frame->host.Create(true)) {
                    continue;
                }
                const HWND window = frame->host.Window();
                SetWindowLongPtrW(window, GWL_EXSTYLE, GetWindowLongPtrW(window, GWL_EXSTYLE) | WS_EX_NOACTIVATE);
                const DWORD round = 2 /* DWMWCP_ROUND */, none = 0xFFFFFFFE /* DWMWA_COLOR_NONE */;
                DwmSetWindowAttribute(window, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &round, sizeof(round));
                DwmSetWindowAttribute(window, 34 /* DWMWA_BORDER_COLOR */, &none, sizeof(none));
                m_frames.push_back(std::move(frame));
                free = m_frames.end() - 1;
                made = true;
            }
            Frame& frame = **free;
            frame.used = true;
            frame.at = {};
            frame.picture = frame.host.Add(tile.windows[i], &tile.size[i]);
            if (tile.size[i].cx <= 0 || tile.size[i].cy <= 0) {
                tile.size[i] = {16, 10};
            }
            frame.part = partOf(tile.windows[i], tile.size[i]);
            tile.size[i] = {frame.part.right - frame.part.left, frame.part.bottom - frame.part.top};
            tile.frames[i] = &frame;
            tile.there[i] = false;
        }
        return made;
    }
    static void Hide(Frame& frame) {
        if (std::exchange(frame.shown, false)) {
            frame.host.Hide();
        }
    }
    static void Drop(Tile& tile) {
        for (Frame* frame : tile.frames) {
            if (frame) {
                LivePictures::Drop(std::exchange(frame->picture, nullptr));
                Hide(*frame);
                frame->used = false;
            }
        }
        tile.frames.clear();
        tile.cards.clear();
        tile.made = false;
    }

    // On the screen. Those behind look out a bit.
    Box PictureAt(const Tile& tile, size_t i, float hot) const {
        const float s = m_scale, k = 1 + (kGrown - 1) * hot, w = kWidth * s * k, h = std::min(kHeight * s, Pitch() - 26 * s) * k;
        const float side = m_right ? -1.0f : 1.0f, edge = m_right ? (float)m_screen.right : (float)m_screen.left;
        const float x = edge + side * (kEdge + kWidth / 2) * s - side * m_out.x * kColumn * s;
        Box box = FitInto(Box{x - w / 2, tile.y.x - h / 2, x + w / 2, tile.y.x + h / 2}, (float)tile.size[i].cx, (float)tile.size[i].cy);
        // Next to the edge, however wide it is.
        const float to = (m_right ? x + kWidth * s / 2 - box.right : x - kWidth * s / 2 - box.left) + side * i * 9 * s;
        box.left += to, box.right += to;
        box.top -= i * 7 * s, box.bottom -= i * 7 * s;
        return box;
    }
    V2 Dragged(int i) const { return m_dragging && i == m_down ? V2{m_at.x - m_from.x, m_at.y - m_from.y} : V2{}; }

    void Put() {
        const RECT area = HostArea();
        for (int n = 0; n < (int)m_tiles.size(); n++) {
            const Tile& tile = m_tiles[n];
            const float hot = std::clamp(tile.hot.x, 0.0f, 1.0f);
            const V2 moved = Dragged(n);
            for (size_t i = tile.windows.size(); i-- > 0;) {
                if (i < tile.cards.size() && tile.cards[i]) {
                    Box b = PictureAt(tile, i, hot);
                    b.left += moved.x - area.left, b.right += moved.x - area.left, b.top += moved.y - area.top, b.bottom += moved.y - area.top;
                    SideCards::Place(*tile.cards[i], b, 1 - hot, m_right, tile.there[i]);
                    continue;
                }
                Frame* frame = i < tile.frames.size() ? tile.frames[i] : nullptr;
                if (!frame) {
                    continue;
                }
                if (!tile.there[i]) {
                    Hide(*frame);
                    continue;
                }
                const Box b = PictureAt(tile, i, hot);
                const LONG w = std::max(8L, std::lround(b.W())), h = std::max(6L, std::lround(b.H()));
                const LONG x = std::lround(b.left + moved.x), y = std::lround(b.top + moved.y);
                // What's past the edge isn't on the screen next to it.
                const RECT whole{x, y, x + w, y + h};
                RECT r = whole;
                m_right ? r.right = std::min(r.right, m_screen.right) : r.left = std::max(r.left, m_screen.left);
                if (r.right - r.left < 2) {
                    Hide(*frame);
                    continue;
                }
                const RECT to{whole.left - r.left, 0, whole.left - r.left + w, h};
                if (frame->picture && (!EqualRect(&to, &frame->to) || !frame->shown)) {
                    PictureHost::Put(frame->picture, to, 255, &frame->part, !frame->shown);
                    frame->to = to;
                }
                if (!EqualRect(&r, &frame->at) || !frame->shown) {
                    frame->at = r;
                    // Under the window that takes the clicks, above those behind it.
                    SetWindowPos(frame->host.Window(), m_host.Window(), r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | (frame->shown ? SWP_NOZORDER : SWP_SHOWWINDOW));
                    frame->shown = true;
                }
            }
        }
        m_cards.Commit();
    }

    // While one is dragged, it can go anywhere.
    RECT HostArea() const { return m_dragging ? m_screen : Column(); }
    // Only the pictures take clicks, and what's between them goes to what's behind.
    void Settle() {
        const RECT area = HostArea();
        HRGN region = nullptr;
        if (!m_dragging) {
            region = CreateRectRgn(0, 0, 0, 0);
            const float pitch = Pitch();
            for (const Tile& tile : m_tiles) {
                HRGN one = CreateRectRgn(0, (int)(tile.goal - pitch / 2 - area.top), area.right - area.left, (int)(tile.goal + pitch / 2 - area.top));
                CombineRgn(region, region, one, RGN_OR);
                DeleteObject(one);
            }
        }
        SetWindowRgn(m_host.Window(), region, FALSE);
        if (m_cards.Window()) {
            m_cards.Show(area);
        }
        m_host.Show(area);
        m_front.Show(area);
    }
    void Vanish() {
        if (std::exchange(m_shown, false)) {
            for (auto& frame : m_frames) {
                Hide(*frame);
            }
            m_host.Hide();
            m_cards.Hide();
            m_front.Hide();
            m_canvas.Reset();
            m_icons.Clear();
            m_moving = false;
        }
    }

    // The icons, one for each app.
    void Paint(Pen& pen) {
        const float s = m_scale;
        const RECT area = HostArea();
        const GlassLook look = GlassLook::Now();
        m_icons.Begin();
        for (int n = 0; n < (int)m_tiles.size(); n++) {
            const Tile& tile = m_tiles[n];
            const float hot = std::clamp(tile.hot.x, 0.0f, 1.0f);
            const V2 moved = Dragged(n);
            if (g_testDraw) {
                for (size_t i = tile.windows.size(); i-- > 0;) {
                    const Box b = PictureAt(tile, i, hot);
                    const D2D_RECT_F r{b.left + moved.x - area.left, b.top + moved.y - area.top, b.right + moved.x - area.left, b.bottom + moved.y - area.top};
                    pen.Fill(r, 8 * s, IsDark() ? Color{0.13f, 0.14f, 0.16f} : Color{0.95f, 0.95f, 0.97f});
                    pen.Fill({r.left, r.top, r.right, r.top + 10 * s}, 5 * s, {0.5f, 0.55f, 0.65f, 0.35f});
                }
            }
            std::vector<std::shared_ptr<IconImage>> icons;
            for (HWND window : tile.windows) {
                if (auto icon = iconOf(window); icon && std::find(icons.begin(), icons.end(), icon) == icons.end()) {
                    icons.push_back(std::move(icon));
                }
            }
            const Box b = PictureAt(tile, 0, hot);
            const float size = std::round(30 * s);
            float x = std::round(b.left - 7 * s + moved.x - area.left);
            const float y = std::round(b.bottom - size * 0.72f + moved.y - area.top);
            for (const auto& icon : icons) {
                m_icons.Paint(pen, icon, {x, y, x + size, y + size}, look);
                x += size + 4 * s;
            }
        }
    }

    int At(POINT p) const {
        const float pitch = Pitch();
        const RECT column = Column();
        if (p.x < column.left || p.x >= column.right) {
            return -1;
        }
        for (int i = 0; i < (int)m_tiles.size(); i++) {
            const Box b = PictureAt(m_tiles[i], 0, 0);
            const float o = 12 * m_scale;
            if (std::fabs(p.y - m_tiles[i].goal) < pitch / 2 && p.x >= b.left - o && p.x < b.right + o + 18 * m_scale) {
                return i;
            }
        }
        return -1;
    }
    void SetHot(int hot) {
        if (hot != m_hot) {
            m_hot = hot;
        }
    }
    LRESULT OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        switch (message) {
            case WM_ERASEBKGND:
                return 1;
            case WM_MOUSEACTIVATE:
                return MA_NOACTIVATE;
            case WM_MOUSEMOVE: {
                ClientToScreen(window, &p);
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
                TrackMouseEvent(&track);
                if (m_down >= 0 && (wParam & MK_LBUTTON)) {
                    m_at = {(float)p.x, (float)p.y};
                    if (!m_dragging && std::hypot(m_at.x - m_from.x, m_at.y - m_from.y) > 10 * m_scale) {
                        m_dragging = true;
                        m_placed = false;
                    }
                    m_put = m_paint = true;
                } else {
                    SetHot(At(p));
                }
                return 0;
            }
            case WM_MOUSELEAVE:
                if (m_down < 0) {
                    SetHot(-1);
                }
                return 0;
            case WM_LBUTTONDOWN:
                ClientToScreen(window, &p);
                m_down = At(p);
                m_from = m_at = {(float)p.x, (float)p.y};
                if (m_down >= 0) {
                    SetCapture(window);
                }
                return 0;
            case WM_LBUTTONUP: {
                ClientToScreen(window, &p);
                const int down = std::exchange(m_down, -1);
                const bool dragged = std::exchange(m_dragging, false);
                ReleaseCapture();
                if (dragged) {
                    m_placed = false;
                    m_put = m_paint = true;
                }
                if (down >= 0 && down < (int)m_tiles.size()) {
                    const unsigned id = m_tiles[down].id;
                    const RECT column = Column();
                    if (dragged ? !PtInRect(&column, p) : GetKeyState(VK_SHIFT) < 0) {
                        join(id);
                    } else if (!dragged && At(p) == down) {
                        choose(id);
                    }
                }
                return 0;
            }
            case WM_CAPTURECHANGED:
                if ((HWND)lParam != window) {
                    m_down = -1;
                    if (std::exchange(m_dragging, false)) {
                        m_placed = false;
                        m_put = m_paint = true;
                    }
                }
                return 0;
            case WM_RBUTTONUP:
                ClientToScreen(window, &p);
                if (const int at = At(p); at >= 0) {
                    menu(m_tiles[at].id, p);
                }
                return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    PictureHost m_host;
    Layer m_front;
    SideCards m_cards;
    std::vector<std::unique_ptr<Frame>> m_frames;
    std::vector<Tile> m_tiles;
    RECT m_screen{}, m_free{};
    float m_scale = 1;
    bool m_right = false, m_shown = false, m_placed = false, m_put = false, m_paint = false, m_moving = false, m_dragging = false;
    int m_hot = -1, m_down = -1;
    V2 m_from{}, m_at{};
    Spring m_out{1, 0};
    double m_edgeAt = 0, m_wantedUntil = 0;
    Canvas m_canvas;
    GlassIcons m_icons;
};
