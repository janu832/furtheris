// The card that comes when the case of AirPods is opened next to the computer: them and
// the case, how full they are, and a button to connect. And what's on the island once
// they're connected.
#pragma once
#include <deque>

#include "../core/bluetooth.h"
#include "airpods_art.h"
#include "icon_set.h"
#include "island_cards.h"
#include "panel.h"
#include "windows.h"

// Pictures from airpods_art.h, made on a thread of their own, as each takes a moment.
class PodsArt {
   public:
    using Picture = std::shared_ptr<const airpods_art::Image>;
    // Null until it's there. `size` is in pixels.
    static Picture Get(airpods::Shape shape, airpods_art::What what, int size) {
        size = std::clamp(size, 16, 512);
        Shared& all = Mine();
        std::lock_guard lock(all.mutex);
        const auto [at, fresh] = all.made.try_emplace({(int)shape, (int)what, size});
        if (fresh) {
            all.wanted.push_back({shape, what, size});
            if (!all.runs) {
                all.runs = true;
                std::thread(Run).detach();
            }
        }
        return at->second;
    }
    static unsigned Serial() { return Mine().serial; }
    // The large ones are only needed while the card is there.
    static void Clear(int from) {
        Shared& all = Mine();
        std::lock_guard lock(all.mutex);
        std::erase_if(all.made, [&](auto& one) { return std::get<2>(one.first) >= from && one.second; });
    }
    static bool Paint(Pen& pen, const Picture& picture, const D2D_RECT_F& to, float alpha = 1) {
        ComPtr<ID2D1Bitmap> bitmap;
        const D2D1_BITMAP_PROPERTIES props{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
        if (!picture || FAILED(pen.t->CreateBitmap({(UINT)picture->width, (UINT)picture->height}, picture->pixels.data(), picture->width * 4, &props, &bitmap))) {
            return false;
        }
        pen.t->DrawBitmap(bitmap.Get(), &to, alpha, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
        return true;
    }

   private:
    struct Wanted {
        airpods::Shape shape;
        airpods_art::What what;
        int size;
    };
    struct Shared {
        std::mutex mutex;
        std::map<std::tuple<int, int, int>, Picture> made;
        std::deque<Wanted> wanted;
        std::atomic<unsigned> serial = 0;
        bool runs = false;
    };
    static Shared& Mine() {
        static Shared* const shared = new Shared;  // The thread may outlive everything else.
        return *shared;
    }
    // AirPods Pro and Max have pictures in the .exe, unless it was built without them.
    static airpods_art::Image Make(const Wanted& one) {
        if (const bool max = one.shape == airpods::Shape::kMax; max || one.shape == airpods::Shape::kPro) {
            const int inner = (int)std::lround(one.size * (max ? 0.92f : 0.82f)), off = (one.size - inner) / 2;
            const std::vector<uint32_t> found = icon_set::Read(max ? 402 : one.what == airpods_art::What::kCase ? 400 : 401, inner);
            if (!found.empty()) {
                airpods_art::Image image{one.size, one.size, std::vector<uint32_t>((size_t)one.size * one.size)};
                for (int y = 0; y < inner; y++) {
                    for (int x = 0; x < inner; x++) {
                        const uint32_t c = found[(size_t)y * inner + x], a = c >> 24;
                        auto part = [&](int shift) { return ((c >> shift & 255) * a + 127) / 255 << shift; };
                        image.pixels[(size_t)(y + off) * one.size + x + off] = a << 24 | part(16) | part(8) | part(0);
                    }
                }
                return image;
            }
        }
        return airpods_art::Draw(one.shape, one.what, one.size);
    }
    static void Run() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        Shared& all = Mine();
        std::unique_lock lock(all.mutex);
        while (!all.wanted.empty()) {
            const Wanted one = all.wanted.front();
            all.wanted.pop_front();
            lock.unlock();
            auto image = std::make_shared<const airpods_art::Image>(Make(one));
            lock.lock();
            all.made[{(int)one.shape, (int)one.what, one.size}] = std::move(image);
            all.serial++;
        }
        all.runs = false;
        lock.unlock();
        CoUninitialize();
    }
};

namespace airpods {

inline constexpr Color kGreen{0.20f, 0.84f, 0.35f}, kLow{1.0f, 0.27f, 0.23f};

inline bool HasCase(Shape shape) { return shape != Shape::kMax && shape != Shape::kOther; }

// On the island: "AirPods Pro, connected", with the ring of the emptier one.
inline IslandCard ConnectedCard(const std::wstring& name, Shape shape, int percent, float scale) {
    IslandCard card;
    card.id = L"airpods";
    card.title = name;
    card.text = T(L"Połączono");
    card.ring = percent;
    card.rank = IslandCard::kDevice;
    card.seconds = card.noDevice = 4;
    const bool box = HasCase(shape);
    const int size = (int)std::lround(46 * scale * 1.5f);
    PodsArt::Get(shape, airpods_art::What::kPods, size);
    if (box) {
        PodsArt::Get(shape, airpods_art::What::kCase, size);
    }
    card.artWidth = box ? 104.0f : 46.0f;
    card.art = [shape, box, size](Pen& pen, const D2D_RECT_F& r, float a) {
        const float high = r.bottom - r.top;
        PodsArt::Paint(pen, PodsArt::Get(shape, airpods_art::What::kPods, size), {r.left, r.top + (box ? 4 : 0), r.left + high, r.bottom + (box ? 4 : 0)}, a);
        if (box) {
            PodsArt::Paint(pen, PodsArt::Get(shape, airpods_art::What::kCase, size), {r.right - high, r.top, r.right, r.bottom}, a);
        }
    };
    return card;
}

}  // namespace airpods

class AirPodsCard : public Panel {
   public:
    bluetooth::Watcher* bluetooth = nullptr;

    // At the top right, below the menu bar. Leaves the keyboard where it is.
    void Open(const RECT& screen, float top, float scale) {
        m_scale = scale;
        m_screen = screen, m_top = top;
        m_hot = m_down = kNone;
        m_over = false;
        m_since = Seconds();
        m_leaveAt = 0;
        Take();
        const float w = kWidth * scale;
        Show(screen.right - w - 14 * scale, top, w, High(), kHighest * scale, scale, nullptr, false);
    }
    // The case was closed.
    void LeaveSoon() {
        if (IsOpen() && !m_leaveAt && !Busy()) {
            m_leaveAt = Seconds() + 1.0;
        }
    }
    uint16_t Model() const { return m_state.pods.model; }
    // Someone closed the card of AirPods that aren't theirs.
    std::set<uint16_t> refused;

   private:
    enum Part { kNone = -1, kButton, kCross };
    enum class Phase { kNear, kConnecting, kConnected, kFailed, kLooking, kPairing };
    static constexpr float kWidth = 296, kHighest = 344;

    bool KeepsOpen() const override { return true; }
    float Radius() const override { return 28; }
    bool OnGlass(float, float) const override { return true; }
    void Hidden() override { PodsArt::Clear(100); }

    void Take() {
        m_serial = bluetooth->Serial();
        bluetooth::State now = bluetooth->Get();
        if (!now.pods.model) {
            now.pods = m_state.pods;  // Out of reach, but the card still says whose it was.
        }
        m_state = std::move(now);
        const bluetooth::Device* mine = m_state.Pods();
        using Joining = bluetooth::State::Joining;
        const Phase was = m_phase;
        m_phase = mine && mine->connected ? Phase::kConnected
                  : mine && m_state.busy.count(mine->address) ? Phase::kConnecting
                  : m_state.joining == Joining::kPairing ? Phase::kPairing
                  : m_state.joining == Joining::kLooking ? Phase::kLooking
                  : m_state.joining == Joining::kFailed || (mine && m_state.failed.count(mine->address)) ? Phase::kFailed : Phase::kNear;
        if (m_phase != was) {
            m_changedAt = Seconds();
            m_leaveAt = 0;
        }
        const airpods::Model model = airpods::Of(m_state.pods.model);
        m_name = mine ? mine->name : model.name;
        m_shape = airpods::ShapeOf(m_state.pods.model, m_name);
    }
    bool Busy() const { return m_phase == Phase::kConnecting || m_phase == Phase::kLooking || m_phase == Phase::kPairing; }
    bool HasButton() const { return m_phase != Phase::kConnected; }
    float High() const { return (HasButton() ? kHighest : 292) * m_scale; }

    void Tick() override {
        if (!IsOpen()) {
            return;
        }
        const double now = Seconds();
        if (bluetooth->Serial() != m_serial) {
            Take();
            Grow(High());
            Repaint();
        }
        if (PodsArt::Serial() != m_artSerial) {
            m_artSerial = PodsArt::Serial();
            m_artAt = now;
        }
        if (now - m_artAt < 0.4 || (Busy() && now - m_paintedAt > 0.03)) {
            Repaint();  // They come in softly, and the wheel turns.
        }
        const bool stays = m_over || m_down != kNone || Busy();
        if (stays) {
            m_since = now;
        } else if ((m_leaveAt && now > m_leaveAt) || now - m_since > (m_phase == Phase::kConnected ? 6 : 20)) {
            Close(false);
        }
    }

    static std::wstring HowTo(airpods::Wake wake) {
        switch (wake) {
            case airpods::Wake::kButton: return T(L"Przytrzymaj przycisk z tyłu etui, aż lampka zacznie migać na biało");
            case airpods::Wake::kTap: return T(L"Dotknij dwa razy przodu otwartego etui, aż lampka zacznie migać na biało");
            case airpods::Wake::kNoise: return T(L"Przytrzymaj przycisk zmiany trybu, aż lampka zacznie migać na biało");
            default: return T(L"Włącz parowanie w słuchawkach, aż lampka zacznie migać");
        }
    }

    D2D_RECT_F Button() const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale;
        return {in.left + 18 * s, in.top + 286 * s, in.right - 18 * s, in.top + 326 * s};
    }
    D2D_RECT_F Cross() const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale;
        return {in.right - 36 * s, in.top + 12 * s, in.right - 12 * s, in.top + 36 * s};
    }

    void Paint(Pen& pen, Color ink, bool dark) override {
        const float s = m_scale;
        const D2D_RECT_F in = Inside();
        const float middle = (in.left + in.right) / 2;
        m_paintedAt = Seconds();
        auto tone = [&](float a) { return Color{ink.r, ink.g, ink.b, ink.a * a}; };

        using airpods_art::What;
        const bool box = airpods::HasCase(m_shape);
        const float shown = (float)std::clamp((m_paintedAt - m_artAt) / 0.35, 0.0, 1.0);
        auto picture = [&](What what, float x, float y, float size) {
            const float half = size / 2 * s;
            const PodsArt::Picture art = PodsArt::Get(m_shape, what, (int)std::lround(size * s));
            // A soft shadow, so that they stand out from bright glass.
            const float under = y + half * (what == What::kPods ? 0.80f : 0.74f);
            for (int i = 0; art && i < 9; i++) {
                const float w = half * (0.92f - 0.055f * i), h = (0.8f + 0.62f * i) * s;
                pen.Fill({x - w, under - h, x + w, under + h}, h, {0, 0, 0, (dark ? 0.045f : 0.020f) * shown});
            }
            const D2D_RECT_F to{std::round(x - half), std::round(y - half), std::round(x - half) + 2 * half, std::round(y - half) + 2 * half};
            PodsArt::Paint(pen, art, to, shown);
        };
        if (box) {
            picture(What::kPods, middle - 62 * s, in.top + 84 * s, 108);
            picture(What::kCase, middle + 62 * s, in.top + 80 * s, 104);
        } else {
            picture(What::kPods, middle, in.top + 82 * s, 124);
        }

        pen.Text(m_name, {in.left + 18 * s, in.top + 146 * s, in.right - 18 * s, in.top + 172 * s}, 17 * s, ink, true, Ui::Center);
        const PCWSTR text = m_phase == Phase::kConnected ? T(L"Połączono") : m_phase == Phase::kConnecting ? T(L"Łączenie...") : m_phase == Phase::kPairing ? T(L"Parowanie...")
                            : m_phase == Phase::kFailed ? T(L"Nie udało się połączyć") : m_phase == Phase::kLooking ? T(L"Szukam słuchawek...") : T(L"W pobliżu");
        pen.Text(text, {in.left + 18 * s, in.top + 170 * s, in.right - 18 * s, in.top + 192 * s}, 13.5f * s, tone(0.60f), false, Ui::Center);

        if (m_phase == Phase::kLooking) {
            pen.Text(HowTo(airpods::Of(m_state.pods.model).wake), {in.left + 26 * s, in.top + 208 * s, in.right - 26 * s, in.top + 276 * s}, 13.5f * s, tone(0.92f), false, Ui::Center, true);
        } else {
            const airpods::Seen& p = m_state.pods;
            if (p.OneBattery()) {
                Ring(pen, middle, p.right.percent >= 0 ? p.right : p.left, T(L"Bateria"), ink);
            } else {
                Ring(pen, middle - 65 * s, p.left, T(L"Lewa"), ink);
                Ring(pen, middle, p.right, T(L"Prawa"), ink);
                Ring(pen, middle + 65 * s, p.box, T(L"Etui"), ink);
            }
        }
        if (HasButton()) {
            const D2D_RECT_F r = Button();
            const bool cancels = m_phase == Phase::kLooking || m_phase == Phase::kPairing, waits = m_phase == Phase::kConnecting;
            const Color fill = cancels ? tone(m_down == kButton ? 0.24f : m_hot == kButton ? 0.19f : 0.15f)
                                       : theme::With(theme::Accent(), waits ? 0.55f : m_down == kButton ? 0.82f : m_hot == kButton ? 1.0f : 0.94f);
            pen.Fill(r, 20 * s, fill);
            if (waits) {
                Spinner(pen, middle, (r.top + r.bottom) / 2, s, {1, 1, 1, 0.95f}, m_paintedAt);
            } else {
                pen.Text(cancels ? T(L"Anuluj") : m_phase == Phase::kFailed ? T(L"Spróbuj jeszcze raz") : T(L"Połącz"), {r.left, r.top, r.right, r.bottom - s}, 15 * s, cancels ? ink : Color{1, 1, 1}, true, Ui::Center);
            }
        }
        if (m_over) {
            const D2D_RECT_F r = Cross();
            const float x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2, d = 3.6f * s;
            pen.Dot(x, y, 11 * s, tone(m_hot == kCross ? 0.22f : 0.12f));
            pen.Line(x - d, y - d, x + d, y + d, tone(0.75f), 1.6f * s);
            pen.Line(x - d, y + d, x + d, y - d, tone(0.75f), 1.6f * s);
        }
    }

    void Ring(Pen& pen, float x, const airpods::Battery& battery, PCWSTR name, Color ink) const {
        const float s = m_scale, y = Inside().top + 218 * s, r = 11.5f * s, turn = 2 * glyphs::kPi;
        auto tone = [&](float a) { return Color{ink.r, ink.g, ink.b, ink.a * a}; };
        pen.Arc(x, y, r, 0, turn, tone(0.16f), 3.2f * s);
        if (battery.percent > 0) {
            const Color c = battery.percent <= 20 && !battery.charging ? airpods::kLow : airpods::kGreen;
            pen.Arc(x, y, r, -turn / 4, -turn / 4 + turn * std::min(battery.percent / 100.0f, 0.9999f), c, 3.2f * s);
        }
        if (battery.charging) {
            const float u = 0.82f * s;
            pen.Path({{x + 1.6f * u, y - 6.4f * u}, {x - 4 * u, y + 1 * u}, {x - 0.4f * u, y + 1 * u}, {x - 1.6f * u, y + 6.4f * u}, {x + 4 * u, y - 1 * u}, {x + 0.4f * u, y - 1 * u}}, true, airpods::kGreen, 0);
        }
        pen.Text(battery.percent < 0 ? std::wstring(L"—") : Format(L"%d%%", battery.percent), {x - 32 * s, y + 15 * s, x + 32 * s, y + 35 * s}, 14 * s, ink, true, Ui::Center);
        pen.Text(name, {x - 32 * s, y + 33 * s, x + 32 * s, y + 51 * s}, 12.5f * s, tone(0.60f), false, Ui::Center);
    }

   public:
    // Turns while something takes a moment.
    static void Spinner(Pen& pen, float x, float y, float s, Color c, double now) {
        for (int i = 0; i < 8; i++) {
            const float turn = i * glyphs::kPi / 4, late = (float)std::fmod(now * 8 - i + 8000, 8.0) / 8;
            pen.Line(x + std::sin(turn) * 3.8f * s, y - std::cos(turn) * 3.8f * s, x + std::sin(turn) * 7.2f * s, y - std::cos(turn) * 7.2f * s, {c.r, c.g, c.b, c.a * (1 - 0.8f * late)}, 1.9f * s);
        }
    }

   private:
    int At(float x, float y) const { return HasButton() && m_phase != Phase::kConnecting && In(Button(), x, y) ? kButton : In(Cross(), x, y) ? kCross : kNone; }
    void Move(float x, float y, bool) override {
        D2D_RECT_F in = Inside();
        in.bottom = in.top + m_height;
        const bool over = In(in, x, y);
        const int hot = over ? At(x, y) : (int)kNone;
        if (over != m_over || hot != m_hot) {
            m_over = over, m_hot = hot;
            Repaint();
        }
    }
    void Down(float x, float y) override {
        m_down = At(x, y);
        Repaint();
    }
    void Up(float x, float y) override {
        const int down = std::exchange(m_down, (int)kNone);
        Repaint();
        if (down == kNone || down != At(x, y)) {
            return;
        }
        const bluetooth::Device* mine = m_state.Pods();
        if (down == kCross) {
            if (!mine) {
                refused.insert(m_state.pods.model);
                bluetooth->Leave();
            }
            Close(false);
        } else if (m_phase == Phase::kLooking || m_phase == Phase::kPairing) {
            bluetooth->Leave();
        } else if (mine) {
            bluetooth->Connect(mine->address, true);
        } else {
            bluetooth->Join();
        }
    }

    bluetooth::State m_state;
    std::wstring m_name;
    airpods::Shape m_shape = airpods::Shape::kPro;
    Phase m_phase = Phase::kNear;
    RECT m_screen{};
    float m_top = 0;
    bool m_over = false;
    int m_hot = kNone, m_down = kNone;
    unsigned m_serial = 0, m_artSerial = ~0u;
    double m_since = 0, m_leaveAt = 0, m_changedAt = 0, m_artAt = 0, m_paintedAt = 0;
};
