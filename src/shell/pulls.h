// Live pictures of windows that aren't shown: small ones in the dock, and those
// that are pulled into it or out of it. Windows draws all of them by itself, so
// they cost no memory here.
#pragma once
#include <map>

#include "../core/settings.h"
#include "still.h"
#include "live_pictures.h"
#include "window_shapes.h"
#include "windows.h"

#ifndef DWMWA_TRANSITIONS_FORCEDISABLED
#define DWMWA_TRANSITIONS_FORCEDISABLED 3
#endif

// A window that only holds such pictures.
class PictureHost {
   public:
    HWND Window() const { return m_window; }
    bool Create(bool clicks = false) {
        if (m_window) {
            return true;
        }
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"FurtherisPictures";
        RegisterClassExW(&wc);
        const DWORD through = clicks ? 0 : WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
        m_window = CreateWindowExW(through | (g_testDraw ? 0 : WS_EX_NOREDIRECTIONBITMAP) | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, wc.lpszClassName, L"Furtheris", WS_POPUP, 0, 0, 1, 1, nullptr,
                                   nullptr, wc.hInstance, this);
        if (m_window && !clicks) {
            SetLayeredWindowAttributes(m_window, 0, g_testDraw ? 0 : 255, LWA_ALPHA);
        }
        if (m_window) {
            SetPropW(m_window, L"NonRudeHWND", (HANDLE)TRUE);
        }
        return m_window != nullptr;
    }
    void Destroy() {
        if (m_window) {
            SetWindowLongPtrW(m_window, GWLP_USERDATA, 0);
            DestroyWindow(m_window);
            m_window = nullptr;
        }
    }
    void Show(const RECT& r) {
        SetWindowPos(m_window, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    void Hide() {
        if (m_window && IsWindowVisible(m_window)) {
            ShowWindow(m_window, SW_HIDE);
        }
    }
    std::function<LRESULT(HWND, UINT, WPARAM, LPARAM)> onMessage;

    HTHUMBNAIL Add(HWND source, SIZE* size = nullptr) {
        HTHUMBNAIL picture = nullptr;
        if (g_testDraw || FAILED(DwmRegisterThumbnail(m_window, source, &picture))) {
            return nullptr;
        }
        if (size) {
            DwmQueryThumbnailSourceSize(picture, size);
        }
        return picture;
    }
    // `part` is what's shown of it.
    static void Put(HTHUMBNAIL picture, const RECT& to, BYTE opacity = 255, const RECT* part = nullptr, bool now = false) {
        DWM_THUMBNAIL_PROPERTIES p{};
        p.dwFlags = DWM_TNP_VISIBLE | DWM_TNP_OPACITY | DWM_TNP_RECTDESTINATION | (part ? DWM_TNP_RECTSOURCE : 0);
        p.fVisible = to.right > to.left && to.bottom > to.top && opacity > 0;
        p.opacity = opacity;
        p.rcDestination = to;
        if (part) {
            p.rcSource = *part;
        }
        if (now) {
            DwmUpdateThumbnailProperties(picture, &p);
        } else {
            LivePictures::Put(picture, p);
        }
    }

   private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
        }
        auto* self = (PictureHost*)GetWindowLongPtrW(window, GWLP_USERDATA);
        if (message == WM_CLOSE && self) {
            return 0;  // Alt+F4 would end the window for good.
        }
        return self && self->onMessage ? self->onMessage(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }
    HWND m_window = nullptr;
};

class Pulls {
   public:
    enum Effect { kNone, kPull, kShrink };
    // Where a window goes on the screen: its small picture in the dock.
    std::function<bool(HWND, Box&)> goalOf;
    // Whether it goes to somewhere else, and is only made smaller on its way.
    std::function<bool(HWND)> elsewhere;
    std::function<std::vector<HWND>()> past;  // What isn't to be on a still picture of a window.
    DockSide side = DockSide::kBottom;

    void Destroy() {
        for (auto& [window, was] : m_tamed) {
            Tame(window, false);
        }
        Finish();
        for (auto& [window, mini] : m_minis) {
            LivePictures::Drop(mini.picture);
        }
        m_minis.clear();
        m_all.Destroy();
        m_dock.Destroy();
    }
    HWND Moving() const { return m_all.Window(); }
    HWND Minis() const { return m_dock.Window(); }
    bool Ours(HWND window) const { return window && (window == m_all.Window() || window == m_dock.Window()); }

    // Remembers where windows are, as a minimized one can't tell anymore, and
    // turns off what Windows does when they're minimized.
    void Look(const std::vector<HWND>& windows) {
        const bool own = Animated();
        for (HWND window : windows) {
            See(window);
            if (own != m_tamed.contains(window)) {
                Tame(window, own);
                own ? (void)(m_tamed[window] = true) : (void)m_tamed.erase(window);
            }
        }
        std::erase_if(m_places, [](auto& one) { return !IsWindow(one.first); });
        std::erase_if(m_tamed, [](auto& one) { return !IsWindow(one.first); });
    }
    void See(HWND window) {
        Place p;
        if (!IsIconic(window) && SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &p.seen, sizeof(p.seen))) && GetWindowRect(window, &p.real) && !IsIconic(window)) {
            p.work = WorkOf(window);
            p.normal = NormalOf(window), p.zoomed = IsZoomed(window);
            if (const auto known = m_places.find(window); known != m_places.end()) {
                p.exact = known->second.exact && EqualRect(&known->second.real, &p.real);
            }
            m_places[window] = p;
        }
    }
    // Right before we minimize it, so it's sure that it comes back to there.
    void Keep(HWND window) {
        See(window);
        if (const auto known = m_places.find(window); known != m_places.end() && !IsIconic(window)) {
            known->second.exact = !known->second.zoomed;
        }
    }
    // Whether it's still to come back to where it was seen, and not to somewhere that
    // was chosen since then. What's snapped to an edge only tells where it was before.
    bool Remembers(HWND window) const {
        const auto known = m_places.find(window);
        const RECT normal = NormalOf(window);
        return known != m_places.end() && !known->second.zoomed && !IsRectEmpty(&known->second.seen) && EqualRect(&known->second.normal, &normal) && !FromOtherSpace(window);
    }
    // Then its place for Windows is another one, which isn't to be set.
    bool WasSnapped(HWND window) const {
        if (!Remembers(window)) {
            return false;
        }
        const RECT real = m_places.at(window).real;
        RECT normal = NormalOf(window);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (!GetMonitorInfoW(MonitorFromRect(&real, MONITOR_DEFAULTTONEAREST), &mi)) {
            return false;
        }
        if (!(GetWindowLongW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) {
            OffsetRect(&normal, mi.rcWork.left - mi.rcMonitor.left, mi.rcWork.top - mi.rcMonitor.top);
        }
        return !EqualRect(&normal, &real);
    }
    // Returns whether it was somewhere else.
    static bool PutBack(HWND window, const RECT& real) {
        RECT now;
        if (IsRectEmpty(&real) || IsIconic(window) || IsZoomed(window) || !GetWindowRect(window, &now) || EqualRect(&now, &real)) {
            return false;
        }
        const LONG w = real.right - real.left, h = real.bottom - real.top;
        const bool same = w == now.right - now.left && h == now.bottom - now.top;
        return SetWindowPos(window, nullptr, real.left, real.top, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS | (same ? SWP_NOSIZE : 0));
    }
    static bool Animated() {
        BOOL on = TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0);
        return on && g_settings.minimize != kNone && !g_testDraw;
    }
    // Where it was, or will be: what's seen of it, without its invisible borders.
    RECT PlaceOf(HWND window) const {
        const auto known = m_places.find(window);
        if (known != m_places.end() && (known->second.sure || !IsIconic(window))) {
            return known->second.seen;
        }
        WINDOWPLACEMENT placement{};
        placement.length = sizeof(placement);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        RECT r{};
        if (GetWindowPlacement(window, &placement) && GetMonitorInfoW(MonitorFromRect(&placement.rcNormalPosition, MONITOR_DEFAULTTONEAREST), &mi)) {
            if (placement.flags & WPF_RESTORETOMAXIMIZED) {
                return mi.rcWork;
            }
            if (Remembers(window)) {
                return known->second.seen;
            }
            // It's told from the corner of the free area, which may have changed since.
            r = placement.rcNormalPosition;
            if (!(GetWindowLongW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) {
                OffsetRect(&r, mi.rcWork.left - mi.rcMonitor.left, mi.rcWork.top - mi.rcMonitor.top);
            }
            if (known != m_places.end()) {
                const RECT b = known->second.Borders();
                r = {r.left + b.left, r.top + b.top, r.right - b.right, r.bottom - b.bottom};
            }
        }
        return r;
    }

    // Of a picture with this size, without the invisible borders.
    RECT PartOf(HWND window, SIZE size) const {
        if (const auto known = m_places.find(window); known != m_places.end()) {
            const RECT b = known->second.Borders(), place = PlaceOf(window);
            const LONG w = place.right - place.left + b.left + b.right, h = place.bottom - place.top + b.top + b.bottom;
            if (std::abs(w - size.cx) <= 2 && std::abs(h - size.cy) <= 2) {
                return {b.left, b.top, size.cx - b.right, size.cy - b.bottom};
            }
        }
        return {0, 0, size.cx, size.cy};
    }
    // Whether it was minimized when the free area was another one. Windows then moves it by
    // as much when it comes back, which it doesn't tell before.
    bool FromOtherSpace(HWND window) const {
        const auto known = m_places.find(window);
        const RECT now = WorkOf(window);
        return known == m_places.end() || !EqualRect(&known->second.work, &now);
    }
    // Where one will be, when that's known better.
    void SetPlace(HWND window, const RECT& place) {
        Place& p = m_places[window];
        const RECT b = p.Borders();
        p.normal = NormalOf(window);
        p.seen = place, p.real = {place.left - b.left, place.top - b.top, place.right + b.right, place.bottom + b.bottom};
        p.work = WorkOf(window);
        p.sure = true;
    }
    // It's about to be minimized, so its picture is there before it goes.
    bool Before(HWND window, const RECT& screen) {
        Keep(window);
        if (!Start(window, false, screen)) {
            return false;
        }
        m_moves.back()->waits = true;
        return true;
    }

    // A window goes into the dock, or comes back and `done` shows it.
    bool Start(HWND window, bool out, const RECT& screen, std::function<void()> done = nullptr) {
        static std::once_flag ready;
        std::call_once(ready, [] { std::thread([] { Eye::Ready(); }).detach(); });
        const double now = Seconds();
        std::erase_if(m_moves, [&](auto& move) { return move->window == window; });
        // Not all at once, when everything gets minimized.
        if (!Animated() || m_moves.size() > 4 || !m_all.Create()) {
            return false;
        }
        auto move = std::make_unique<Move>();
        move->window = window, move->out = out, move->fixed = out && elsewhere(window), move->done = std::move(done), move->screen = screen, move->startedAt = now;
        const RECT place = PlaceOf(window);
        move->place = {(float)place.left, (float)place.top, (float)place.right, (float)place.bottom};
        if (IsRectEmpty(&place) || (!move->goal.W() && !goalOf(window, move->goal))) {
            return false;
        }
        const float length = side == DockSide::kBottom ? move->place.H() : move->place.W();
        const int count = g_settings.minimize == kPull && !elsewhere(window) ? std::clamp((int)(length / 6), 8, 120) : 1;
        for (int i = 0; i < count; i++) {
            HTHUMBNAIL picture = m_all.Add(window, &move->size);
            if (!picture) {
                return false;
            }
            move->pictures.push_back(picture);
        }
        if (move->size.cx <= 0 || move->size.cy <= 0) {
            return false;
        }
        // Its picture has the invisible borders, and where it goes has not.
        move->part = PartOf(window, move->size);
        if (const auto known = m_places.find(window); known != m_places.end() && out) {
            if (known->second.exact || known->second.sure) {
                move->back = known->second.real;
            }
            known->second.sure = known->second.exact = false;
        }
        Put(*move, out ? 1.0f : 0.0f, true);  // There before the real one goes.
        if (!m_shown) {
            m_shown = true;
            m_all.Show(screen);
        }
        m_moves.push_back(std::move(move));
        return true;
    }
    // What's on its way is there at once: nothing follows it anymore while something fills the
    // screen, and the still picture of a window would stay over that until then.
    void Finish() {
        std::vector<std::unique_ptr<Move>> moves = std::move(m_moves);
        m_moves.clear();
        for (auto& move : moves) {
            if (move->out && !move->shownAt && move->done && IsWindow(move->window)) {
                move->done();
            }
        }
        if (std::exchange(m_shown, false)) {
            m_all.Hide();
        }
    }
    void Stop(HWND window) {
        std::erase_if(m_moves, [&](auto& move) { return move->window == window; });
    }
    bool IsMoving(HWND window) const {
        return std::any_of(m_moves.begin(), m_moves.end(), [&](auto& move) { return move->window == window && !move->landedAt && !move->thereAt; });
    }
    // On its way out of sight.
    bool IsGoing(HWND window) const {
        return std::any_of(m_moves.begin(), m_moves.end(), [&](auto& move) { return move->window == window && !move->out; });
    }
    bool IsBusy() const { return !m_moves.empty(); }

    // For every frame.
    void Step() {
        const double now = Seconds();
        for (size_t i = 0; i < m_moves.size();) {
            Move& move = *m_moves[i];
            if (move.waits) {
                if (!IsIconic(move.window) && now - move.startedAt < 0.5) {
                    i++;
                    continue;
                }
                move.waits = false;
                move.startedAt = now;
            }
            const float t = std::min(1.0f, (float)((now - move.startedAt) / (move.out ? 0.38 : 0.46)));
            bool over = !IsWindow(move.window) || (!move.out && !IsIconic(move.window));
            if (!move.fixed) {
                goalOf(move.window, move.goal);
            }
            if (!move.shownAt) {
                Put(move, move.out ? 1 - t : t);
            }
            if (t >= 1) {
                if (!move.out) {
                    // The picture that stays there needs a moment.
                    move.landedAt = move.landedAt ? move.landedAt : now;
                    over |= now - move.landedAt > 0.06;
                } else if (!move.shownAt) {
                    if (IsCovered(move, now)) {
                        move.shownAt = now;
                        if (move.done) {
                            move.done();
                        }
                    }
                } else {
                    over |= Uncovers(move, now);
                }
            }
            if (over) {
                m_moves.erase(m_moves.begin() + i);
            } else {
                i++;
            }
        }
        if (m_moves.empty() && m_shown) {
            m_shown = false;
            m_all.Hide();
        }
    }

    struct Mini {
        HWND window;
        Box place;        // On the screen.
        float opacity = 1;
    };
    // The pictures that stay in the dock. `area` is the dock's.
    void SetMinis(const std::vector<Mini>& all, const RECT& area) {
        if (all.empty()) {
            if (!m_minis.empty()) {
                for (auto& [window, one] : m_minis) {
                    LivePictures::Drop(one.picture);
                }
                m_minis.clear();
                m_dock.Hide();
            }
            return;
        }
        if (!m_dock.Create()) {
            return;
        }
        if (m_minis.empty() || !EqualRect(&area, &m_area)) {
            m_area = area;
            m_dock.Show(area);
        }
        for (auto at = m_minis.begin(); at != m_minis.end();) {
            if (std::none_of(all.begin(), all.end(), [&](const Mini& mini) { return mini.window == at->first; })) {
                LivePictures::Drop(at->second.picture);
                at = m_minis.erase(at);
            } else {
                ++at;
            }
        }
        for (const Mini& mini : all) {
            auto at = m_minis.find(mini.window);
            if (at == m_minis.end()) {
                Shown shown;
                shown.picture = m_dock.Add(mini.window, &shown.size);
                if (!shown.picture) {
                    continue;
                }
                at = m_minis.emplace(mini.window, shown).first;
            }
            Shown& shown = at->second;
            const RECT r = Rounded(mini.place, area.left, area.top);
            const BYTE opacity = IsMoving(mini.window) ? 0 : (BYTE)(255 * std::clamp(mini.opacity, 0.0f, 1.0f));
            if (!EqualRect(&r, &shown.place) || opacity != shown.opacity) {
                shown.place = r, shown.opacity = opacity;
                PictureHost::Put(shown.picture, r, opacity);
            }
        }
    }
    // How big a window is, for the shape of its picture.
    SIZE SizeOf(HWND window) const {
        if (const auto at = m_minis.find(window); at != m_minis.end() && at->second.size.cx > 0) {
            return at->second.size;
        }
        const RECT r = PlaceOf(window);
        return {std::max(1L, r.right - r.left), std::max(1L, r.bottom - r.top)};
    }

   private:
    struct Move {
        HWND window;
        bool out = false, waits = false, fixed = false, soon = false, judged = false;
        std::function<void()> done;
        RECT screen{};
        Box place, goal;
        SIZE size{};
        RECT part{};  // Of its picture.
        std::vector<HTHUMBNAIL> pictures;
        double startedAt = 0, shownAt = 0, landedAt = 0;
        // Its last look, over it until it has drawn itself again.
        std::unique_ptr<Still::Shot> shot;
        std::unique_ptr<Still> cover;
        double restAt = 0, coveredAt = 0, thereAt = 0;
        RECT there{};
        RECT back{};  // Where it has to be again, if that's sure.
        double putAt = 0, askedAt = 0, goneAt = 0;
        Settled settled;
        ~Move() {
            for (HTHUMBNAIL picture : pictures) {
                LivePictures::Drop(picture);
            }
        }
    };
    struct Shown {
        HTHUMBNAIL picture = nullptr;
        SIZE size{};
        RECT place{};
        int opacity = -1;
    };

    // The picture is where the window will be. Returns whether that may be shown now.
    bool IsCovered(Move& move, double now) {
        if (g_film) {
            return true;
        }
        if (move.coveredAt) {
            if (now - move.coveredAt < 0.012) {
                return false;  // Until it's on the screen.
            }
            for (HTHUMBNAIL picture : move.pictures) {
                PictureHost::Put(picture, {});
            }
            return true;
        }
        if (!move.restAt) {
            move.restAt = now;
        }
        if (!move.shot) {
            const Box& b = move.place;
            RECT r{std::lround(b.left), std::lround(b.top), std::lround(b.right), std::lround(b.bottom)};
            if (!IntersectRect(&r, &r, &move.screen)) {
                return true;
            }
            if (now - move.restAt > 0.014) {
                move.shot = std::make_unique<Still::Shot>(r, move.screen, past ? past() : std::vector<HWND>{});
            }
            return false;
        }
        const double waited = now - move.restAt;
        std::vector<uint32_t> pixels;
        if (move.shot->Take(pixels, waited > 0.06)) {
            auto cover = std::make_unique<Still>();
            if (cover->Show(move.shot->Rect(), pixels, m_all.Window())) {
                move.cover = std::move(cover);
                move.coveredAt = now;
                Log(Format(L"Covered after %.0f ms, %s", waited * 1000, move.shot->how));
                return false;
            }
            return true;
        }
        return waited > 0.12;
    }
    // Returns whether it's over.
    bool Uncovers(Move& move, double now) {
        const bool iconic = IsIconic(move.window);
        if (!move.cover) {
            return now - move.shownAt > (iconic ? 0.6 : 0.09);
        }
        if (iconic) {
            return move.thereAt || now - move.shownAt > 0.8;
        }
        RECT r{};
        DwmGetWindowAttribute(move.window, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r));
        if (!move.thereAt) {
            if (IsRectEmpty(&r) && now - move.shownAt < 0.8) {
                return false;  // Windows doesn't know yet where it is.
            }
            move.thereAt = now;
        } else if (!move.judged && !move.putAt && now - move.thereAt > 0.04 && PutBack(move.window, move.back)) {
            // Not from the first moment, when it may still be on its way there. Nobody sees
            // it under its picture.
            move.putAt = now;
            Log(Format(L"Put back from %ld,%ld,%ld,%ld to %ld,%ld,%ld,%ld (%s)", r.left, r.top, r.right, r.bottom, move.back.left, move.back.top, move.back.right, move.back.bottom, windows::ClassOf(move.window).c_str()));
        } else if (!move.judged && now - std::max(move.thereAt, move.putAt) > (move.putAt && EqualRect(&r, &move.there) ? 0.25 : 0.04)) {
            // One that has just woken up may take a while to go.
            move.judged = true;
            const RECT& still = move.shot->Rect();
            RECT want;
            IntersectRect(&want, &r, &move.screen);
            if (!EqualRect(&want, &still)) {
                RECT real{};
                GetWindowRect(move.window, &real);
                Log(Format(L"It's at %ld,%ld,%ld,%ld and not at %ld,%ld,%ld,%ld (%s, with borders %ld,%ld,%ld,%ld)", want.left, want.top, want.right, want.bottom, still.left, still.top, still.right, still.bottom,
                           windows::ClassOf(move.window).c_str(), real.left, real.top, real.right, real.bottom));
                const LONG apart = std::max({std::abs(want.left - still.left), std::abs(want.top - still.top), std::abs(want.right - still.right), std::abs(want.bottom - still.bottom)});
                // Two different pictures over each other look worse than a short change.
                move.soon = apart > 2;
            }
        } else if (move.judged && now - move.thereAt > 0.08 && !EqualRect(&r, &move.there)) {
            return true;  // It's moved already.
        }
        if (!move.judged && move.putAt) {
            return false;  // `there` is from before.
        }
        move.there = r;
        if (!move.judged) {
            return false;
        }
        if (!move.goneAt) {
            const double since = now - move.thereAt;
            if (!move.soon) {
                // How it looks under its picture. An app that wakes up shows nothing at first.
                if (const float apart = move.shot->Under(); apart >= 0) {
                    move.settled.Add(apart);
                    move.askedAt = 0;
                }
                if (!move.askedAt) {
                    std::vector<HWND> ours = past ? past() : std::vector<HWND>{};
                    ours.push_back(m_all.Window()), ours.push_back(move.cover->Window());
                    move.askedAt = move.shot->LookUnder(std::move(ours)) ? now : 1e18;
                }
            }
            const bool used = (GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0) && since > 0.16;
            if (!used && (move.soon ? since < 0.10 : !move.settled.Over(since, move.askedAt < 1e17))) {
                return false;
            }
            move.goneAt = now;
            Log(Format(L"Uncovered after %.0f ms, %d looks, %.0f%% other", since * 1000, move.settled.looks, std::max(0.0f, move.settled.last) * 100));
        }
        const float gone = (float)((now - move.goneAt) / (move.soon || move.settled.likes ? 0.03 : 0.12));
        move.cover->Fade(1 - gone);
        return gone >= 1;
    }

    // As Windows has it, from the corner of the free area.
    static RECT NormalOf(HWND window) {
        WINDOWPLACEMENT p{};
        p.length = sizeof(p);
        return GetWindowPlacement(window, &p) ? p.rcNormalPosition : RECT{};
    }
    static RECT WorkOf(HWND window) {
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi);
        return mi.rcWork;
    }
    static RECT Rounded(const Box& b, LONG x, LONG y) {
        return {std::lround(b.left) - x, std::lround(b.top) - y, std::lround(b.right) - x, std::lround(b.bottom) - y};
    }
    static void Tame(HWND window, bool on) {
        BOOL off = on;
        DwmSetWindowAttribute(window, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof(off));
    }
    void Put(Move& move, float t, bool now = false) {
        if (move.pictures.size() == 1) {
            const float k = Smooth(t);
            const Box& a = move.place, &b = move.goal;
            const Box here{a.left + (b.left - a.left) * k, a.top + (b.top - a.top) * k, a.right + (b.right - a.right) * k, a.bottom + (b.bottom - a.bottom) * k};
            PictureHost::Put(move.pictures[0], Rounded(here, move.screen.left, move.screen.top), 255, &move.part, now);
            return;
        }
        const auto strips = PullWindow(move.place, move.goal, t, (int)move.pictures.size(), side);
        for (size_t i = 0; i < strips.size(); i++) {
            const Strip& s = strips[i];
            const LONG w = move.part.right - move.part.left, h = move.part.bottom - move.part.top;
            RECT part{0, 0, w, h};
            if (side == DockSide::kBottom) {
                part.top = std::lround(s.from * h), part.bottom = std::lround(s.to * h);
            } else if (side == DockSide::kRight) {
                part.left = std::lround(s.from * w), part.right = std::lround(s.to * w);
            } else {
                part.left = std::lround((1 - s.to) * w), part.right = std::lround((1 - s.from) * w);
            }
            OffsetRect(&part, move.part.left, move.part.top);
            PictureHost::Put(move.pictures[i], Rounded(s.place, move.screen.left, move.screen.top), 255, &part, now);
        }
    }

    PictureHost m_all, m_dock;
    bool m_shown = false;
    RECT m_area{};
    std::vector<std::unique_ptr<Move>> m_moves;
    std::map<HWND, Shown> m_minis;
    struct Place {
        RECT seen{}, real{}, work{};  // The free area is from then.
        RECT normal{};
        bool zoomed = false, exact = false;  // Exact: from right before we minimized it.
        bool sure = false;  // For the next time that it's shown.
        // For who has none, like most windows without a title bar of Windows.
        RECT Borders() const {
            const RECT b{seen.left - real.left, seen.top - real.top, real.right - seen.right, real.bottom - seen.bottom};
            return std::min({b.left, b.top, b.right, b.bottom}) >= 0 && std::max({b.left, b.top, b.right, b.bottom}) <= 40 ? b : RECT{};
        }
    };
    std::map<HWND, Place> m_places;
    std::map<HWND, bool> m_tamed;
};
