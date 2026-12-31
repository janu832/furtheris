// The windows of the island, and when it shows what.
#pragma once
#include "../core/smooth.h"
#include "../glass/compositor.h"
#include "island_face.h"

// Tells how loud it is. Not in all versions of the headers.
struct AudioMeter : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetPeakValue(float* peak) = 0;
};
inline constexpr GUID kAudioMeter{0xC02216F6, 0x8C67, 0x4B5B, {0x9D, 0x00, 0xD0, 0x08, 0xE7, 0x3E, 0x00, 0x64}};

class Island {
   public:
    StatusWatcher* status = nullptr;
    std::function<void()> onPress;     // Closes what's open.
    std::function<bool()> busy;        // Something else shows the volume already.
    const schedule::Clocks* clocks = nullptr;
    std::function<void(int id, bool stop)> onTimer;  // Paused, goes on, or is over.
    std::function<std::shared_ptr<IconImage>(const MixerApp&)> iconOf;
    std::function<void()> onClock;  // Shows all timers.

    HWND Window() const { return m_window; }
    HWND Touch() const { return m_touch; }
    RECT Area() const { return m_area; }

    bool Create() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"FurtherisIsland";
        RegisterClassExW(&wc);
        const DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        m_window = CreateWindowExW(ex | WS_EX_TRANSPARENT | (g_testDraw ? 0 : WS_EX_NOREDIRECTIONBITMAP), wc.lpszClassName, L"Furtheris", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, this);
        m_touch = CreateWindowExW(ex, wc.lpszClassName, L"Furtheris", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, this);
        if (!m_window || !m_touch) {
            return false;
        }
        if (!g_testDraw) {
            SetLayeredWindowAttributes(m_window, 0, 255, LWA_ALPHA);
        }
        // Not quite invisible, or clicks would go through it.
        SetLayeredWindowAttributes(m_touch, 0, 1, LWA_ALPHA);
        return true;
    }
    void Destroy() {
        m_music.Stop();
        m_surface = nullptr;
        for (HWND* window : {&m_window, &m_touch}) {
            if (*window) {
                SetWindowLongPtrW(*window, GWLP_USERDATA, 0);
                DestroyWindow(*window);
                *window = nullptr;
            }
        }
    }

    void Place(const RECT& screen, float scale) {
        m_scale = scale;
        m_size = {(LONG)std::ceil(IslandFace::kWidth * scale), (LONG)std::ceil(IslandFace::kHeight * scale)};
        m_middle = (screen.left + screen.right) / 2;
        m_origin = {m_middle - m_size.cx / 2, screen.top};
        SetWindowPos(m_window, HWND_TOPMOST, m_origin.x, m_origin.y, m_size.cx, m_size.cy, SWP_NOACTIVATE);
        SetWindowPos(m_touch, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
        m_face.pill = g_settings.islandShape == 1;
        m_face.bar = m_face.pill ? 25 : std::round(30 * scale) / scale;
        m_face.Jump(IslandFace::kIdle);
        m_area = {};
        m_dirty = true;
    }
    void Lost() {
        m_surface = nullptr;
        m_canvas.Reset();
        m_face.Lost();
        m_dirty = true;
    }
    void Invalidate() { m_dirty = true; }

    // What other parts want to show, see island_cards.h. Only from the thread of the shell.
    void SetCard(IslandCard card) {
        if (card.noDevice > 0) {
            m_noDeviceUntil = Seconds() + card.noDevice;
            m_movedAt = Seconds();  // The volume of the new one is no news either.
            if (m_notice == IslandFace::kDevice) {
                m_noticeUntil = 0;
            }
        }
        m_deck.Set(std::move(card));
        m_dirty = true;
    }
    void RemoveCard(const std::wstring& id) { m_dirty |= m_deck.Remove(id); }
    bool HasCard(const std::wstring& id) const { return m_deck.Has(id); }
    bool IsShown() const { return m_shown; }
    const IslandFace& Face() const { return m_face; }  // For the test.

    void Show(bool on) {
        if (on == m_shown) {
            return;
        }
        m_shown = on;
        if (on) {
            g_testDraw || g_film ? m_music.Pretend(nullptr) : m_music.Start();
        } else {
            m_music.Stop();
            m_meter = nullptr;
            m_meterOf.clear();
            m_known = false;
        }
        for (HWND window : {m_window, m_touch}) {
            ShowWindow(window, on ? SW_SHOWNOACTIVATE : SW_HIDE);
        }
        m_dirty = true;
    }
    void Raise() {
        for (HWND window : {m_window, m_touch}) {
            SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING);
        }
    }
    // Moves by itself, so every frame counts.
    bool IsBusy() const { return m_shown && m_moves; }

    bool Step(float dt) {
        if (!m_shown) {
            return false;
        }
        const double now = Seconds();
        LookAtStatus(now);
        LookAtMusic(now);

        POINT cursor{};
        GetCursorPos(&cursor);
        const bool touched = m_pressed || (PtInRect(&m_area, cursor) && m_under.Is(cursor, m_touch));
        const float x = (cursor.x - m_middle) / m_scale, y = (cursor.y - m_origin.y) / m_scale;
        LookAtTimers();
        // The bubble next to it opens on its own.
        const int at = m_face.PartAt(x, y);
        const D2D_RECT_F bubble = m_face.Bubble();
        const bool onCard = touched && !m_pressed && at == IslandFace::kCardBubble;
        const bool onBubble = touched && !m_pressed && !onCard && bubble.right > 0 && x > bubble.left - 4, over = touched && !onBubble && at != IslandFace::kNone;
        m_face.bubbleHovered = onBubble || (m_pressed && m_face.bubbleHovered);
        if (over != m_face.hovered) {
            m_face.hovered = over;
            m_overAt = now;
            m_dirty = true;
        }
        // It opens when the cursor rests on it, and closes a moment after it left.
        LookAtCards(now, over);
        if (m_showsCard) {
            m_open = false;  // It's open already, and nothing opens under the cursor when it's gone.
            m_stay = over;
            ShowMixer(false);
        } else if (over && !m_open && !m_stay && now - m_overAt > kRest) {
            m_open = true;
            m_opensCard = onCard || m_face.Now() == IslandFace::kSmallCard;
        } else if (!over) {
            m_stay = false;
            if (m_open && now - m_overAt > kLeave) {
                m_open = false;
                ShowMixer(false);
            }
        }
        if (onCard != m_face.cardHovered) {
            m_face.cardHovered = onCard;
            m_dirty = true;
        }
        const int hot = (over && (m_open || m_showsCard)) || onBubble ? at : (int)IslandFace::kNone;
        if (hot != m_face.hot) {
            m_face.hot = hot;
            m_dirty = true;
        }
        if (m_pressed && m_face.down >= IslandFace::kRowTrack && m_face.down < IslandFace::kCardButton) {
            SetRow(m_face.down - IslandFace::kRowTrack, IslandFace::VolumeAt(x));
        }
        if (m_mixing) {
            LookAtMixer();
        }
        if (m_pressed && m_face.down == IslandFace::kTrack) {
            m_face.dragged = m_face.TimeAt(x);
            m_dirty = true;
        }

        const bool song = m_face.song.there && (m_face.song.playing || now - m_playedAt < kAfterPause);
        const bool timer = m_face.timer.id != 0;
        const auto* small = m_deck.Small();
        m_opensCard &= m_open && small;
        m_face.cardBubble = small && !m_opensCard && (song || m_open || now < m_noticeUntil);
        m_face.Go(m_showsCard || m_opensCard ? IslandFace::kCard
                  : m_open ? (m_mixing ? IslandFace::kOpenMixer : m_face.song.there ? IslandFace::kOpenSong : timer ? IslandFace::kOpenTimer : IslandFace::kOpenDay)
                  : now < m_noticeUntil ? m_notice : song || !small ? song ? IslandFace::kSong : timer ? IslandFace::kTimer : IslandFace::kIdle : IslandFace::kSmallCard);
        m_moves = m_face.Step(dt);
        m_dirty |= m_moves;

        // The bars move with the music, and an open one shows the time.
        const bool art = m_face.Now() == IslandFace::kSong || m_face.Now() == IslandFace::kOpenSong;
        const bool clock = m_face.Card().since != 0 && (m_face.Now() == IslandFace::kCard || m_face.Now() == IslandFace::kSmallCard);
        const double every = m_face.Now() == IslandFace::kCard && m_face.Card().moves ? 0.016 : clock || (m_face.Now() == IslandFace::kCard && m_face.Card().paint) ? 0.25 : art && m_face.song.playing ? (status->Get().onBattery ? 0.06 : 0.028) : m_face.Now() == IslandFace::kDevice ? 0.028 : timer && m_face.timer.Running() ? 0.25 : m_face.Now() == IslandFace::kOpenDay ? 1.0 : 1e9;
        if (now - m_paintedAt > every) {
            if (art) {
                Listen(now);
            }
            m_dirty = true;
        }
        Follow();
        return m_dirty;
    }

    HRESULT Draw(Compositor& c) {
        m_dirty = false;
        m_paintedAt = Seconds();
        if (!m_surface || m_surface->size.cx != m_size.cx || m_surface->size.cy != m_size.cy) {
            const HRESULT hr = c.Attach(m_window, m_size, m_surface);
            if (FAILED(hr)) {
                return hr;
            }
        }
        m_canvas.Paint(c.Device(), (float)m_size.cx, (float)m_size.cy, [&](Pen& pen) { m_face.Paint(pen, m_scale, m_paintedAt); });
        // It's mostly small, in a window with room for when it's open.
        const LONG more = (LONG)std::ceil(48 * m_scale);
        const RECT now{m_area.left - m_origin.x - more, 0, m_area.right - m_origin.x + more, m_area.bottom - m_origin.y + more};
        RECT part;
        UnionRect(&part, &now, &m_drawnAt);
        m_drawnAt = now;
        return c.Draw(*m_surface, m_origin, [&](ID3D11RenderTargetView* target, const RECT& area, const Backdrops&) {
            c.painter.Begin(c.Context(), target, area, true);
            if (m_canvas.view) {
                c.painter.Picture({0, 0, (float)m_size.cx, (float)m_size.cy}, m_canvas.view.Get(), 1);
            }
            c.painter.End();
        }, true, &part);
    }

   private:
    static constexpr double kRest = 0.22, kLeave = 0.28, kAfterPause = 6, kNotice = 1.7;

    void Notice(IslandFace::Mode mode, double until) {
        m_notice = mode;
        m_noticeUntil = until;
        m_dirty = true;
    }

    // Which card is seen, and how long still.
    void LookAtCards(double now, bool over) {
        m_deck.Pass(std::clamp(now - m_cardsAt, 0.0, 0.5), m_showsCard && (over || m_pressed));
        m_cardsAt = now;
        const auto* open = m_deck.Open();
        const auto* seen = open ? open : m_deck.Small();
        m_showsCard = open != nullptr;
        if (seen && seen->version != m_cardVersion) {
            m_cardVersion = seen->version;
            m_face.SetCard(seen->card);
            m_dirty = true;
        }
    }
    void PressCard(int part) {
        const IslandCard card = m_face.Card();  // It may be replaced by what's called.
        if (!m_deck.Has(card.id)) {
            return;
        }
        if (part == IslandFace::kCardClose) {
            m_deck.Remove(card.id);
            m_dirty = true;
            if (card.onClose) card.onClose();
        } else if (part >= IslandFace::kCardButton) {
            if (card.onButton) card.onButton(part - IslandFace::kCardButton);
        } else if (card.onClick) {
            card.onClick();
        } else if (m_opensCard) {
            m_open = false, m_stay = true;
        }
    }

    void LookAtTimers() {
        const schedule::Timer* first = nullptr;
        const long long now = schedule::Now();
        for (auto& t : clocks ? clocks->timers : m_noTimers) {
            if (!first || std::pair(!t.Running(), t.Left(now)) < std::pair(!first->Running(), first->Left(now))) {
                first = &t;
            }
        }
        const schedule::Timer next = first && g_settings.islandTimers ? *first : schedule::Timer{};
        if (next.id != m_face.timer.id || next.endsAt != m_face.timer.endsAt || next.left != m_face.timer.left) {
            m_face.timer = next;
            m_dirty = true;
        }
        m_face.timers = clocks ? (int)clocks->timers.size() : 0;
    }

    void ShowMixer(bool on) {
        if (on == m_mixing) {
            return;
        }
        m_mixing = on;
        m_mixerSerial = ~0u;
        if (g_testDraw || g_film) {
            m_mixer.Pretend();
        } else {
            on ? m_mixer.Start() : m_mixer.Stop();
        }
        if (on) {
            LookAtMixer();
        }
        m_dirty = true;
    }
    void LookAtMixer() {
        const Status is = status->Get();
        MixerApp all;
        all.key = L"*", all.name = T(L"Głośność"), all.volume = std::max(0.0f, is.volume), all.muted = is.muted;
        const unsigned serial = m_mixer.Serial();
        if (serial != m_mixerSerial || m_face.apps.empty() || !(m_face.apps[0] == all)) {
            m_mixerSerial = serial;
            const int row = m_pressed && m_face.down >= IslandFace::kRowTrack ? m_face.down - IslandFace::kRowTrack : -1;
            const std::wstring pulled = row >= 0 && row < (int)m_face.apps.size() ? m_face.apps[row].key : L"";
            m_face.apps = m_mixer.Get();
            m_face.apps.insert(m_face.apps.begin(), all);
            m_face.icons.clear();
            for (size_t i = 0; i < m_face.apps.size(); i++) {
                m_face.icons.push_back(i && iconOf ? iconOf(m_face.apps[i]) : nullptr);
                if (row >= 0 && m_face.apps[i].key == pulled) {
                    m_face.down = IslandFace::kRowTrack + (int)i;
                }
            }
            m_dirty = true;
        }
        // Some come a bit later.
        if (const double now = Seconds(); iconOf && now > m_iconsAt) {
            m_iconsAt = now + 0.2;
            for (size_t i = 1; i < m_face.icons.size() && i < m_face.apps.size(); i++) {
                if (!m_face.icons[i] && (m_face.icons[i] = iconOf(m_face.apps[i]))) {
                    m_dirty = true;
                }
            }
        }
    }
    void SetRow(int row, float volume, bool mute = false) {
        if (row < 0 || row >= (int)m_face.apps.size()) {
            return;
        }
        const MixerApp app = m_face.apps[row];
        if (row == 0) {
            mute ? status->ToggleMute() : status->SetVolume(volume);
        } else if (mute || std::fabs(app.volume - volume) > 0.004f || app.muted) {
            mute ? m_mixer.Set(app.key, app.volume, !app.muted) : m_mixer.Set(app.key, volume, false);
        }
    }

    void LookAtStatus(double now) {
        const Status is = status->Get();
        const Status was = std::exchange(m_was, is);
        if (is == was && m_known) {
            return;
        }
        if (!m_known) {
            // The first ones are no news.
            m_known = is.volume >= 0 || is.battery >= 0 || !is.speakers.empty();
            m_dirty |= !(m_face.status == is);
            m_face.status = is;
            return;
        }
        m_face.status = is;
        m_dirty = true;
        const bool moved = is.speakers != was.speakers;
        if (moved && now < m_noDeviceUntil) {
            m_movedAt = now;  // A card says it.
        } else if (moved && !is.speakers.empty() && !was.speakers.empty()) {
            m_face.device = is.speakers;
            m_face.deviceSince = now;
            m_movedAt = now;
            Notice(IslandFace::kDevice, now + 2.6);
        } else if (is.focus >= 0 && was.focus >= 0 && is.focus != was.focus) {
            m_face.focusOn = is.focus;
            Notice(IslandFace::kFocus, now + 2.2);
        } else if (is.charging && !was.charging && was.battery >= 0 && is.battery >= 0) {
            m_face.lowPower = false;
            Notice(IslandFace::kPower, now + 2.6);
        } else if (is.onBattery && is.battery >= 0 && ((is.battery <= 20 && was.battery > 20) || (is.battery <= 10 && was.battery > 10))) {
            m_face.lowPower = true;
            Notice(IslandFace::kPower, now + 3.2);
        } else if (is.volume >= 0 && was.volume >= 0 && (std::fabs(is.volume - was.volume) > 0.002f || is.muted != was.muted) && now - m_movedAt > 3 && !(busy && busy())) {
            // Another device has a volume of its own, which nobody changed.
            if (!m_mixing) Notice(IslandFace::kVolume, now + kNotice);
        }
    }

    void LookAtMusic(double now) {
        if (m_face.song.there && m_face.song.playing) {
            m_playedAt = now;
        }
        if (const unsigned serial = m_music.Serial(); serial != m_serial) {
            m_serial = serial;
            MusicState song = m_music.Get();
            // There's nothing for a moment between two songs.
            if (!song.there && m_face.song.there) {
                if (!m_goneAt) {
                    m_goneAt = now;
                }
            } else {
                m_goneAt = 0;
                m_face.song = std::move(song);
                m_dirty = true;
            }
        }
        if (m_goneAt && now - m_goneAt > 1.5) {
            m_goneAt = 0;
            m_face.song = m_music.Get();
            m_dirty = true;
        }
    }

    // How loud it is right now, so that the bars follow what's heard.
    void Listen(double now) {
        if (m_meterOf != m_was.speakers || (!m_meter && now - m_askedAt > 5)) {
            m_askedAt = now;
            m_meterOf = m_was.speakers;
            m_meter = nullptr;
            ComPtr<IMMDeviceEnumerator> devices;
            ComPtr<IMMDevice> device;
            if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) &&
                SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, &device))) {
                device->Activate(kAudioMeter, CLSCTX_ALL, nullptr, (void**)m_meter.GetAddressOf());
            }
        }
        float peak = 0, loud = 0.85f;
        if (m_meter && SUCCEEDED(m_meter->GetPeakValue(&peak))) {
            m_loudest = std::max({peak, m_loudest * 0.997f, 0.02f});
            loud = 0.12f + 0.88f * peak / m_loudest;
        }
        // Up at once, and down more slowly.
        m_face.loud = loud > m_face.loud ? m_face.loud + (loud - m_face.loud) * 0.7f : m_face.loud + (loud - m_face.loud) * 0.22f;
    }

    // Clicks are only taken where it can be seen.
    void Follow() {
        const float w = m_face.Width() * m_scale, h = (m_face.Height() + m_face.Lift()) * m_scale;
        const float right = std::max(m_face.Bubble().right, m_face.CardBubble().right);
        const RECT r{m_middle - (LONG)std::lround(w / 2), m_origin.y, m_middle + (LONG)std::lround(std::max(w / 2, right * m_scale)), m_origin.y + (LONG)std::lround(h)};
        if (!EqualRect(&r, &m_area)) {
            m_area = r;
            SetWindowPos(m_touch, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOREDRAW);
        }
    }

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
        }
        auto* self = (Island*)GetWindowLongPtrW(window, GWLP_USERDATA);
        if (message == WM_CLOSE && self) {
            return 0;  // Alt+F4 would end the window for good.
        }
        return self ? self->OnMessage(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }
    LRESULT OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        switch (message) {
            case WM_MOUSEACTIVATE:
                return MA_NOACTIVATE;
            case WM_LBUTTONDOWN:
                if (onPress) {
                    onPress();
                }
                ClientToScreen(window, &p);
                m_face.down = m_open || m_showsCard || m_face.bubbleHovered ? m_face.PartAt((p.x - m_middle) / m_scale, (p.y - m_origin.y) / m_scale) : (int)IslandFace::kNone;
                m_pressed = true;
                m_dirty = true;
                SetCapture(window);
                return 0;
            case WM_LBUTTONUP: {
                const int down = m_face.down;
                const double to = m_face.dragged;
                const bool pressed = m_pressed;
                ClientToScreen(window, &p);
                const int up = m_face.PartAt((p.x - m_middle) / m_scale, (p.y - m_origin.y) / m_scale);
                ReleaseCapture();
                if (!pressed) {
                    return 0;
                }
                if (m_face.Now() == IslandFace::kCard) {
                    if (up == down && down != IslandFace::kNone && down != IslandFace::kBubble) {
                        PressCard(down);
                    } else if (down == IslandFace::kBubble && onClock) {
                        onClock();
                    }
                } else if ((down == IslandFace::kPause || down == IslandFace::kStop) && up == down) {
                    if (onTimer) {
                        onTimer(m_face.timer.id, down == IslandFace::kStop);
                    }
                } else if (down == IslandFace::kBubble) {
                    if (onClock) onClock();
                } else if (!m_open) {
                    m_open = true;
                    m_opensCard = up == IslandFace::kCardBubble || m_face.Now() == IslandFace::kSmallCard;
                } else if (down == IslandFace::kCardBubble && up == down) {
                    m_opensCard = true;
                } else if (down == IslandFace::kMixer && up == down) {
                    ShowMixer(true);
                } else if (down >= IslandFace::kRowTrack) {
                    // Was set while it was pulled.
                } else if (down >= IslandFace::kRowMute && up == down) {
                    SetRow(down - IslandFace::kRowMute, 0, true);
                } else if (down == IslandFace::kBody && up == down && m_face.Now() == IslandFace::kOpenTimer) {
                    if (onClock) onClock();
                } else if (down == IslandFace::kBody && up == down && m_mixing) {
                    ShowMixer(false);
                } else if (down == IslandFace::kTrack && to >= 0) {
                    m_music.Seek(to);
                } else if (down >= 0 && down <= IslandFace::kNext && up == down) {
                    m_music.Do((Music::Command)down);
                } else if (down == IslandFace::kBody && up == down) {
                    m_open = false;
                    m_stay = true;  // Closed until the cursor comes again.
                }
                return 0;
            }
            case WM_CAPTURECHANGED:
                m_pressed = false;
                m_face.down = IslandFace::kNone;
                m_face.dragged = -1;
                m_dirty = true;
                return 0;
            case WM_MOUSEWHEEL:
                if (const int row = m_mixing && m_face.hot >= IslandFace::kRowMute ? m_face.hot % 100 : 0; row > 0 && row < (int)m_face.apps.size()) {
                    SetRow(row, std::clamp(m_face.apps[row].volume + GET_WHEEL_DELTA_WPARAM(wParam) / 120.0f * 0.04f, 0.0f, 1.0f));
                } else if (const Status is = status->Get(); is.volume >= 0) {
                    status->SetVolume(is.volume + GET_WHEEL_DELTA_WPARAM(wParam) / 120.0f * 0.04f);
                }
                return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    HWND m_window = nullptr, m_touch = nullptr;
    std::unique_ptr<Surface> m_surface;
    Canvas m_canvas;
    IslandFace m_face;
    island_cards::Deck m_deck;
    unsigned m_cardVersion = 0;
    double m_cardsAt = 0, m_noDeviceUntil = 0;
    bool m_showsCard = false;  // One that's open by itself.
    bool m_opensCard = false;  // What's open is the small one.
    Music m_music;
    Mixer m_mixer;
    const std::vector<schedule::Timer> m_noTimers;
    unsigned m_mixerSerial = 0;
    bool m_mixing = false;
    double m_iconsAt = 0;
    Status m_was;
    ComPtr<AudioMeter> m_meter;
    std::wstring m_meterOf;
    IslandFace::Mode m_notice = IslandFace::kVolume;
    unsigned m_serial = 0;
    float m_scale = 1, m_loudest = 0.05f;
    LONG m_middle = 0;
    SIZE m_size{1, 1};
    POINT m_origin{};
    RECT m_area{};
    Under m_under;
    RECT m_drawnAt{};
    double m_noticeUntil = 0, m_movedAt = -10, m_overAt = 0, m_playedAt = -10, m_goneAt = 0, m_paintedAt = 0, m_askedAt = -10;
    bool m_shown = false, m_known = false, m_open = false, m_stay = false, m_pressed = false, m_moves = false, m_dirty = true;
};
