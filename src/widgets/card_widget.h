// The small widgets on the desktop: which there are, where, and what they show.
#pragma once
#include "../shell/layer.h"
#include "../shell/popup.h"
#include "cards.h"
#include "widget.h"

class CardFace {
   public:
    static constexpr float kMargin = 22;

    SIZE Size() const { return {(LONG)std::ceil(m_width + 2 * m_margin), (LONG)std::ceil(m_height + 2 * m_margin)}; }
    D2D_RECT_F Content() const { return {m_margin, m_margin, m_margin + m_width, m_margin + m_height}; }
    bool Moves() const { return false; }
    bool OnCorner(float, float) const { return false; }  // Its sizes are in its menu.
    void Lost() {
        m_ink.Reset();
        m_paint = true;
    }

    // Returns 0 if nothing changed, 1 for another picture, 2 for another size.
    int Set(int kind, int size, int theme, const cards::Data& data, const cards::Own& own, bool editing, float scale, int hot, int down) {
        const double now = Seconds();
        const bool dark = theme == cards::kAuto ? IsDark() : theme == cards::kDark, sized = size != m_size || scale != m_scale;
        int change = sized ? 2 : 0;
        m_data = &data, m_own = &own;
        if (sized || dark != m_dark || theme != m_theme || editing != m_editing || hot != m_hot || down != m_down || g_settings.language != m_language || g_accent != m_accent || kind != m_kind) {
            m_kind = kind, m_size = size, m_scale = scale, m_dark = dark, m_theme = theme, m_editing = editing, m_hot = hot, m_down = down, m_language = g_settings.language, m_accent = g_accent;
            const D2D1_SIZE_F full = cards::SizeOf(size);
            m_width = std::round(full.width * scale), m_height = std::round(full.height * scale), m_margin = std::ceil(kMargin * scale);
            m_paint = true;
            change = std::max(change, 1);
        }
        if (now >= m_lookAt || m_paint) {
            m_lookAt = now + 0.2;
            std::wstring stamp = cards::Stamp(kind, size, data, own);
            if (stamp != m_stamp) {
                m_stamp = std::move(stamp);
                m_paint = true;
                change = std::max(change, 1);
            }
        }
        return change;
    }
    int PartAt(float x, float y) const {
        const float s = m_scale;
        if (!m_data) {
            return cards::kNothing;
        }
        x = (x - m_margin) / s, y = (y - m_margin) / s;
        if (m_editing) {
            return std::hypot(x - 6, y - 6) < 15 ? (int)cards::kRemove : (int)cards::kNothing;
        }
        return cards::PartAt(m_kind, m_size, *m_data, x, y);
    }

    void Draw(GlassPainter& painter, ID3D11Device* device, ID3D11DeviceContext* context, ID3D11RenderTargetView* target, const RECT& area, const Backdrops& back, float, float opacity) {
        const float w = (float)Size().cx, h = (float)Size().cy, s = m_scale;
        if (m_paint || !m_ink.view) {
            m_paint = false;
            m_ink.Paint(device, w, h, [&](Pen& pen) {
                D2D1_MATRIX_3X2_F at{};
                at._11 = m_width / cards::SizeOf(m_size).width, at._22 = m_height / cards::SizeOf(m_size).height;
                at._31 = at._32 = m_margin;
                pen.t->SetTransform(&at);
                cards::Painter(pen, m_dark, *m_data, *m_own, m_editing ? -1 : m_hot, m_editing ? -1 : m_down).Paint(m_kind, m_size);
                if (m_editing) {
                    pen.Dot(6, 6, 12, m_hot == cards::kRemove ? Color{0.98f, 0.30f, 0.26f} : Color{0.93f, 0.93f, 0.95f});
                    pen.Line(0.8f, 6, 11.2f, 6, m_hot == cards::kRemove ? Color{1, 1, 1} : Color{0.12f, 0.12f, 0.15f}, 2.2f);
                }
            });
        }
        GlassStyle style = Popup::FrostedGlass(s, m_dark);
        style.radius = 25 * s, style.bevel = 13 * s, style.depth = 20 * s * g_settings.refraction / 100, style.blur = 7 * s, style.shadow = 0.34f, style.highlight = 0.9f;
        if (m_theme != cards::kAuto) {
            // One that's always light or dark is less clear, so that it's really that.
            const float tint[2][4] = {{0.97f, 0.975f, 0.985f, 0.84f}, {0.09f, 0.095f, 0.12f, 0.80f}};
            std::copy(tint[m_dark], tint[m_dark] + 4, style.tint);
        }
        painter.Begin(context, target, area, m_dark);
        painter.Glass(Content(), style, back.sharp, m_margin * 0.9f, opacity);
        painter.Picture({0, 0, w, h}, m_ink.view.Get(), opacity);
        painter.End();
    }

   private:
    const cards::Data* m_data = nullptr;
    const cards::Own* m_own = nullptr;
    std::wstring m_stamp;
    double m_lookAt = 0;
    int m_kind = -1, m_size = -1, m_theme = -1, m_hot = -1, m_down = -1, m_language = -1, m_accent = -1;
    bool m_dark = false, m_editing = false, m_paint = true;
    float m_scale = 0, m_width = 1, m_height = 1, m_margin = 0;
    Canvas m_ink;
};

class CardWidget : public DesktopWidget<CardFace> {
   public:
    int id = 0, kind = 0, size = 0, theme = 0;
    float x = 50, y = 50;
    bool on = true;
    cards::Own own;
    std::shared_ptr<cards::Picture> loading;  // Written by a thread.
    long long changed = -1;                   // When its file was written.
    std::wstring shown;                       // The photo that's loaded.
    double lookAt = 0;
    const cards::Data* data = nullptr;
    const bool* editing = nullptr;
    std::function<void(CardWidget&, int part)> onPart;  // Or -1 for the rest of it.

    CardWidget() : DesktopWidget({L"FurtherisCard", &on, &x, &y, &m_noSize, 1, 1}) {}
    bool IsGone() const { return !on && !IsShown(); }

   protected:
    int Update(float scale, int hot, int down) override {
        const int change = m_face.Set(kind, size, theme, *data, own, *editing, scale, hot, down);
        return change == 2 ? kResized : change == 1 ? kRepaint : kSame;
    }
    int PartAt(float px, float py) const override { return m_face.PartAt(px, py); }
    void Click(int part, float, float) override { onPart(*this, part); }
    void Tap() override {
        if (!*editing) {
            onPart(*this, -1);
        }
    }

   private:
    float m_noSize = 1;
};

// A photo as small as it's needed. Runs on a thread.
inline std::shared_ptr<cards::Picture> LoadCardPhoto(const std::wstring& path, UINT least) {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapSource> source;
    ComPtr<IWICMetadataQueryReader> about;
    auto picture = std::make_shared<cards::Picture>();
    UINT w = 0, h = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
        FAILED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) || FAILED(decoder->GetFrame(0, &frame)) ||
        FAILED(frame->GetSize(&w, &h)) || !w || !h) {
        return picture;
    }
    source = frame;
    // Photos from phones say how they were held.
    WICBitmapTransformOptions turn = WICBitmapTransformRotate0;
    if (SUCCEEDED(frame->GetMetadataQueryReader(&about))) {
        PROPVARIANT value;
        PropVariantInit(&value);
        if (SUCCEEDED(about->GetMetadataByName(L"System.Photo.Orientation", &value)) && value.vt == VT_UI2) {
            turn = value.uiVal == 3 ? WICBitmapTransformRotate180 : value.uiVal == 6 ? WICBitmapTransformRotate90 : value.uiVal == 8 ? WICBitmapTransformRotate270 : turn;
        }
        PropVariantClear(&value);
    }
    const float k = std::min(1.0f, least / (float)std::min(w, h));
    const UINT sw = std::max(1u, (UINT)std::lround(w * k)), sh = std::max(1u, (UINT)std::lround(h * k));
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> converter;
    ComPtr<IWICBitmap> kept;
    ComPtr<IWICBitmapFlipRotator> turned;
    if (FAILED(wic->CreateBitmapScaler(&scaler)) || FAILED(scaler->Initialize(source.Get(), sw, sh, WICBitmapInterpolationModeFant)) || FAILED(wic->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) ||
        FAILED(wic->CreateBitmapFromSource(converter.Get(), WICBitmapCacheOnLoad, &kept)) || FAILED(wic->CreateBitmapFlipRotator(&turned)) || FAILED(turned->Initialize(kept.Get(), turn)) ||
        FAILED(turned->GetSize(&w, &h)) || (unsigned long long)w * h > 40000000) {
        return picture;
    }
    picture->pixels.resize((size_t)w * h);
    if (SUCCEEDED(turned->CopyPixels(nullptr, w * 4, w * h * 4, (BYTE*)picture->pixels.data()))) {
        picture->width = w, picture->height = h;
    }
    return picture;
}

class Cards {
   public:
    cards::Data data;
    bool editing = false;
    std::function<void(CardWidget&, int part)> onPart;
    std::function<void(CardWidget&, POINT)> openMenu;
    std::function<std::vector<D2D_RECT_F>()> others;  // Other widgets.

    const std::vector<std::unique_ptr<CardWidget>>& All() const { return m_all; }
    bool Has(int kind) const {
        return std::any_of(m_all.begin(), m_all.end(), [&](auto& c) { return c->kind == kind && c->on; });
    }
    bool Ours(HWND window) const {
        return std::any_of(m_all.begin(), m_all.end(), [&](auto& c) { return c->Window() == window; }) || (window && (window == m_guides[0].Window() || window == m_guides[1].Window()));
    }

    static std::wstring Path() { return DataFolder() + L"\\widgets.txt"; }
    static std::string Write(const std::vector<std::unique_ptr<CardWidget>>& all) {
        std::wstring text;
        for (auto& c : all) {
            if (c->on) {
                text += Format(L"%s\t%d\t%d\t%d\t%d\t", cards::kKeys[c->kind], c->size, c->theme, (int)std::lround(c->x * 1000), (int)std::lround(c->y * 1000)) + schedule::Clean(c->own.config) + L"\n";
            }
        }
        return Utf8(text);
    }
    void Load() {
        for (auto& row : schedule::Rows(ReadFileText(Path()))) {
            for (int kind = 0; kind < cards::kKinds; kind++) {
                if (row[0] == cards::kKeys[kind]) {
                    CardWidget& card = New(kind, std::clamp((int)schedule::Number(row, 1), 0, 2), std::clamp((int)schedule::Number(row, 2), 0, 2), schedule::Word(row, 5));
                    card.x = std::clamp(schedule::Number(row, 3) / 1000.0f, 0.0f, 100.0f), card.y = std::clamp(schedule::Number(row, 4) / 1000.0f, 0.0f, 100.0f);
                }
            }
        }
    }
    void Save() const { schedule::SaveSafely(Path(), Write(m_all)); }

    void Destroy() {
        for (auto& c : m_all) {
            c->Destroy();
        }
        m_all.clear();
        m_guides[0].Destroy(), m_guides[1].Destroy();
    }
    void Place(const RECT& screen, const RECT& free, float scale) {
        m_screen = screen, m_free = free, m_scale = scale;
        for (auto& c : m_all) {
            c->Place(screen, scale);
        }
    }
    void Lost() {
        for (auto& c : m_all) {
            c->Lost();
        }
        m_guides[0].Lost(), m_guides[1].Lost();
    }
    void Invalidate() {
        for (auto& c : m_all) {
            c->Invalidate();
        }
    }
    void KeepOnDesktop(double now) {
        for (auto& c : m_all) {
            c->KeepOnDesktop(now);
        }
    }

    void Pull(CardWidget& card) {
        card.SetScreen(m_screen, m_scale);
        card.Grab();
    }
    // A new one, where there's room.
    CardWidget& Add(int kind, int size, int theme, std::wstring config = {}) {
        CardWidget& card = New(kind, size, theme, std::move(config));
        const D2D1_SIZE_F full = cards::SizeOf(size);
        const float w = full.width * m_scale, h = full.height * m_scale, step = (cards::kSide + cards::kGap) * m_scale, edge = 22 * m_scale;
        std::vector<D2D_RECT_F> taken = others ? others() : std::vector<D2D_RECT_F>{};
        for (auto& c : m_all) {
            if (c.get() != &card && c->on) {
                taken.push_back(c->Where());
            }
        }
        // From the right, as the icons are on the left. In columns first, and then anywhere.
        for (const float by : {step, step / 6}) {
            for (float left = m_free.right - edge - w; left >= m_free.left; left -= by) {
                for (float top = m_free.top + edge; top + h <= m_free.bottom - edge / 2; top += by) {
                    const D2D_RECT_F r{left, top, left + w, top + h};
                    if (std::none_of(taken.begin(), taken.end(), [&](auto& t) { return t.left < r.right + edge / 3 && t.right > r.left - edge / 3 && t.top < r.bottom + edge / 3 && t.bottom > r.top - edge / 3; })) {
                        card.x = ((r.left + r.right) / 2 - m_screen.left) * 100 / (m_screen.right - m_screen.left);
                        card.y = ((r.top + r.bottom) / 2 - m_screen.top) * 100 / (m_screen.bottom - m_screen.top);
                        Save();
                        return card;
                    }
                }
            }
        }
        Save();
        return card;
    }
    void Remove(CardWidget& card) {
        card.on = false;
        Save();
    }
    void Resize(CardWidget& card, int size) {
        // Its corner stays, and not its middle.
        const D2D_RECT_F was = card.Where();
        card.size = size;
        const D2D1_SIZE_F full = cards::SizeOf(size);
        card.x = (was.left + full.width * m_scale / 2 - m_screen.left) * 100 / (m_screen.right - m_screen.left);
        card.y = (was.top + full.height * m_scale / 2 - m_screen.top) * 100 / (m_screen.bottom - m_screen.top);
        card.shown.clear();
        card.lookAt = 0;  // A photo for this size, and not only in a while.
        Save();
    }

    // For every frame. Returns whether one has to be drawn.
    bool Step(float dt, const schedule::Ringer& ringer, const Status& status) {
        const double now = Seconds();
        if (std::erase_if(m_all, [](auto& c) {
                if (c->IsGone()) {
                    c->Destroy();
                    return true;
                }
                return false;
            })) {
            m_draw.clear();
        }
        GetLocalTime(&data.now);  // Also for the gallery, when there are none yet.
        data.clocks = &ringer.clocks, data.reminders = &ringer.reminders, data.status = status;
        if (m_all.empty()) {
            return Guides();
        }
        TakePhotos();
        Measure(now);
        m_draw.clear();
        for (auto& c : m_all) {
            LookAtFiles(*c, now);
            if (c->Step(dt)) {
                m_draw.push_back(c.get());
            }
        }
        KeepQuotes(now);
        KeepDisks(now);
        const bool guides = Guides();
        return guides || !m_draw.empty();
    }
    bool IsBusy() const {
        return std::any_of(m_all.begin(), m_all.end(), [](auto& c) { return c->IsBusy(); });
    }
    HRESULT Draw(Compositor& c) {
        HRESULT hr = S_OK;
        for (CardWidget* card : m_draw) {
            if (SUCCEEDED(hr)) {
                hr = card->Draw(c);
            }
        }
        m_draw.clear();
        for (int i = 0; i < 2 && SUCCEEDED(hr); i++) {
            if (m_guides[i].IsShown() && m_paintGuide[i]) {
                m_paintGuide[i] = false;
                const RECT r = m_guideAt[i];
                Color c1 = theme::Accent();
                hr = m_guides[i].Draw(c, [&](GlassPainter& p, const Backdrops&) { p.Solid({0, 0, (float)(r.right - r.left), (float)(r.bottom - r.top)}, 1, c1.r, c1.g, c1.b, 0.95f); });
            }
        }
        return hr;
    }

    // Holds `r` a little where it's in line with others, `gap` away from them, or in
    // the middle of the screen. `x` and `y` are where the lines go, or -1.
    static void Snap(D2D_RECT_F& r, const std::vector<D2D_RECT_F>& all, const RECT& screen, const RECT& free, float scale, float& x, float& y) {
        const float reach = 8 * scale, gap = cards::kGap * scale, w = r.right - r.left, h = r.bottom - r.top;
        struct Best {
            float by, line;
        } bx{reach, -1}, bybest{reach, -1};
        auto tryX = [&](float to, float from, float line) {
            if (std::fabs(to - from) < std::fabs(bx.by)) {
                bx = {to - from, line};
            }
        };
        auto tryY = [&](float to, float from, float line) {
            if (std::fabs(to - from) < std::fabs(bybest.by)) {
                bybest = {to - from, line};
            }
        };
        tryX((screen.left + screen.right) / 2.0f, r.left + w / 2, (screen.left + screen.right) / 2.0f);
        tryY((screen.top + screen.bottom) / 2.0f, r.top + h / 2, (screen.top + screen.bottom) / 2.0f);
        const float edge = 22 * scale;
        tryX(free.left + edge, r.left, -1), tryX(free.right - edge, r.right, -1), tryY(free.top + edge, r.top, -1), tryY(free.bottom - edge, r.bottom, -1);
        for (auto& o : all) {
            const bool near1 = r.top < o.bottom + 6 * gap && r.bottom > o.top - 6 * gap, near2 = r.left < o.right + 6 * gap && r.right > o.left - 6 * gap;
            tryX(o.left, r.left, o.left), tryX(o.right, r.right, o.right), tryX((o.left + o.right) / 2, r.left + w / 2, (o.left + o.right) / 2);
            tryY(o.top, r.top, o.top), tryY(o.bottom, r.bottom, o.bottom), tryY((o.top + o.bottom) / 2, r.top + h / 2, (o.top + o.bottom) / 2);
            if (near1) {
                tryX(o.right + gap, r.left, o.right + gap / 2), tryX(o.left - gap, r.right, o.left - gap / 2);
            }
            if (near2) {
                tryY(o.bottom + gap, r.top, o.bottom + gap / 2), tryY(o.top - gap, r.bottom, o.top - gap / 2);
            }
        }
        x = y = -1;
        if (std::fabs(bx.by) < reach) {
            r.left += bx.by, r.right += bx.by, x = bx.line;
        }
        if (std::fabs(bybest.by) < reach) {
            r.top += bybest.by, r.bottom += bybest.by, y = bybest.line;
        }
    }
    // For any widget that's pulled. `own` is where it is now, so that it isn't in line with itself.
    void SnapTo(D2D_RECT_F& r, const void* who, std::vector<D2D_RECT_F> rest) {
        for (auto& c : m_all) {
            if (c.get() != who && c->on) {
                rest.push_back(c->Where());
            }
        }
        Snap(r, rest, m_screen, m_free, m_scale, m_line[0], m_line[1]);
        m_guiding = true;
    }
    void Dropped() { m_guiding = false; }

   private:
    CardWidget& New(int kind, int size, int theme, std::wstring config) {
        auto card = std::make_unique<CardWidget>();
        card->id = ++m_ids, card->kind = kind, card->size = size, card->theme = theme, card->own.config = std::move(config);
        card->data = &data, card->editing = &editing;
        CardWidget* c = card.get();
        card->onPart = [this](CardWidget& who, int part) { part == cards::kRemove ? Remove(who) : onPart(who, part); };
        card->openMenu = [this, c](POINT at) { openMenu(*c, at); };
        card->onChange = [this] { Save(); };
        card->onSnap = [this, c](D2D_RECT_F& r) { SnapTo(r, c, others ? others() : std::vector<D2D_RECT_F>{}); };
        card->onDropped = [this] { Dropped(); };
        card->Create();
        card->Place(m_screen, m_scale);
        m_all.push_back(std::move(card));
        return *m_all.back();
    }

    bool Guides() {
        bool draw = false;
        const LONG thick = std::max(1L, (LONG)std::lround(1.5f * m_scale));
        for (int i = 0; i < 2; i++) {
            if (!m_guiding || m_line[i] < 0) {
                m_guides[i].Hide();
                continue;
            }
            const LONG at = (LONG)std::lround(m_line[i]);
            const RECT r = i ? RECT{m_screen.left, at, m_screen.right, at + thick} : RECT{at, m_screen.top, at + thick, m_screen.bottom};
            if (!m_guides[i].IsShown() || !EqualRect(&r, &m_guideAt[i])) {
                m_guides[i].Create(i ? L"FurtherisGuideY" : L"FurtherisGuideX");
                m_guideAt[i] = r;
                m_guides[i].Show(r);
                m_paintGuide[i] = true;
                draw = true;
            }
        }
        return draw;
    }

    // Prices, every five minutes.
    void KeepQuotes(double now) {
        {
            std::lock_guard lock(m_mutex);
            if (!m_quotes.empty()) {
                for (auto& [symbol, quote] : m_quotes) {
                    data.quotes[symbol] = quote;
                }
                m_quotes.clear();
                data.quoteLooks++;
            }
            if (std::exchange(m_again, false)) {
                m_quotesAt = std::min(m_quotesAt, now + 40);  // Like when Windows starts before the network does.
            }
        }
        std::vector<std::wstring> wanted;
        std::wstring all;
        for (auto& c : m_all) {
            if (c->kind == cards::kStocks && c->on) {
                for (const std::wstring& symbol : stocks::Split(c->own.config)) {
                    if (std::find(wanted.begin(), wanted.end(), symbol) == wanted.end()) {
                        wanted.push_back(symbol);
                        all += symbol + L" ";
                    }
                }
            }
        }
        if (g_testDraw && !wanted.empty() && data.quotes.empty()) {
            data.quotes = cards::ExampleData(data, cards::kStocks).quotes;
            data.quoteLooks++;
        }
        if (wanted.empty() || g_testDraw || (now < m_quotesAt && all == m_quotesFor)) {
            return;
        }
        m_quotesAt = now + 300, m_quotesFor = all;
        std::thread([this, wanted, alive = m_alive] {
            std::map<std::wstring, stocks::Quote> found;
            for (const std::wstring& symbol : wanted) {
                if (stocks::Quote quote = stocks::Fetch(symbol); quote.price) {
                    found[symbol] = std::move(quote);
                }
            }
            std::lock_guard living(alive->mutex);
            if (alive->there) {
                std::lock_guard lock(m_mutex);
                m_again |= found.empty();
                m_quotes = std::move(found);
            }
        }).detach();
    }

    // Only disks inside of the computer, now and then, and not here: one that sleeps takes a while.
    void KeepDisks(double now) {
        {
            std::lock_guard lock(m_mutex);
            if (m_disksNew) {
                m_disksNew = m_disksAsked = false;
                data.disks = std::move(m_disks);
            }
        }
        if (now < m_disksAt || m_disksAsked || std::none_of(m_all.begin(), m_all.end(), [](auto& c) { return c->kind == cards::kDisks && c->on; })) {
            return;
        }
        m_disksAt = now + 60, m_disksAsked = true;
        std::thread([this, alive = m_alive] {
            std::vector<cards::Disk> found;
            WCHAR system[MAX_PATH] = L"C:";
            GetWindowsDirectoryW(system, ARRAYSIZE(system));
            for (DWORD i = 0, drives = GetLogicalDrives(); i < 26; i++) {
                const std::wstring root{(WCHAR)(L'A' + i), L':'};
                ULARGE_INTEGER free{}, total{};
                WCHAR name[MAX_PATH] = L"";
                if (!(drives >> i & 1) || GetDriveTypeW((root + L"\\").c_str()) != DRIVE_FIXED || !GetDiskFreeSpaceExW((root + L"\\").c_str(), nullptr, &total, &free) || !total.QuadPart) {
                    continue;
                }
                GetVolumeInformationW((root + L"\\").c_str(), name, ARRAYSIZE(name), nullptr, nullptr, nullptr, nullptr, 0);
                // The one with Windows on it comes first.
                found.insert(system[0] == root[0] ? found.begin() : found.end(), cards::Disk{name[0] ? name : T(L"Dysk lokalny"), root, free.QuadPart, total.QuadPart});
            }
            std::lock_guard living(alive->mutex);
            if (alive->there) {
                std::lock_guard lock(m_mutex);
                m_disks = std::move(found);
                m_disksNew = true;
            }
        }).detach();
    }

    // Only while someone shows it.
    void Measure(double now) {
        bool load = false, heavy = false;
        for (auto& c : m_all) {
            load |= c->kind == cards::kLoad, heavy |= c->kind == cards::kLoad && c->size == cards::kLarge;
        }
        if (!load) {
            data.cpu.clear(), data.memory.clear(), data.heavy.clear();
            m_watch = nullptr;
            return;
        }
        if (now < m_measureAt) {
            return;
        }
        m_measureAt = now + 2;
        data.load.Look();
        data.cpu.push_back(data.load.cpu), data.memory.push_back(data.load.memory);
        for (auto* list : {&data.cpu, &data.memory}) {
            if (list->size() > 60) {
                list->erase(list->begin());
            }
        }
        if (!heavy) {
            m_watch = nullptr;
        } else {
            if (!m_watch) {
                m_watch = std::make_unique<processes::Watch>();
            }
            m_watch->Look();
            // All windows of a browser are one program.
            std::map<std::wstring, cards::Heavy> sums;
            for (const processes::One& one : m_watch->all) {
                if (one.pid) {
                    cards::Heavy& sum = sums[one.name];
                    sum.cpu += one.percent, sum.memory += one.memory;
                }
            }
            data.heavy.clear();
            for (auto& [name, sum] : sums) {
                sum.name = name.size() > 4 && Lower(name).ends_with(L".exe") ? name.substr(0, name.size() - 4) : name;
                if (!sum.name.empty()) {
                    sum.name[0] = (wchar_t)towupper(sum.name[0]);
                }
                data.heavy.push_back(sum);
            }
            std::sort(data.heavy.begin(), data.heavy.end(), [](auto& a, auto& b) { return a.cpu != b.cpu ? a.cpu > b.cpu : a.memory > b.memory; });
            data.heavy.resize(std::min<size_t>(data.heavy.size(), 5));
        }
        data.looks++;
    }

    static bool IsPhoto(const std::wstring& name) {
        const std::wstring ending = Lower(name.substr(std::min(name.rfind(L'.'), name.size())));
        for (PCWSTR one : {L".jpg", L".jpeg", L".png", L".bmp", L".webp", L".heic", L".gif", L".tif", L".tiff", L".jfif", L".avif"}) {
            if (ending == one) {
                return true;
            }
        }
        return false;
    }
    void LookAtFiles(CardWidget& card, double now) {
        {
            std::lock_guard lock(m_mutex);
            if (card.loading) {
                card.own.picture = std::move(card.loading);
                card.loading = nullptr;
            }
        }
        if (now < card.lookAt || (card.kind != cards::kNote && card.kind != cards::kPhoto) || card.own.config.empty()) {
            return;
        }
        card.lookAt = now + 1.5;
        const std::wstring& path = card.own.config;
        if (card.kind == cards::kNote) {
            const long long changed = schedule::ChangedAt(path);
            if (changed != card.changed) {
                card.changed = changed;
                const std::string text = ReadFileText(path, 1 << 14);
                card.own.text = Wide(text.starts_with("\xEF\xBB\xBF") ? text.substr(3) : text);
            }
            return;
        }
        card.lookAt = now + 20;
        std::thread([this, id = card.id, path, was = card.shown, hour = schedule::Now() / 3600000, least = (UINT)std::lround((card.size == cards::kSmall ? cards::kSide : 2 * cards::kSide + cards::kGap) * m_scale), all = m_alive] {
            std::wstring file = path;
            const DWORD kind = GetFileAttributesW(path.c_str());
            if (kind != INVALID_FILE_ATTRIBUTES && (kind & FILE_ATTRIBUTE_DIRECTORY)) {
                std::vector<std::wstring> names;
                WIN32_FIND_DATAW found;
                HANDLE search = FindFirstFileW((path + L"\\*").c_str(), &found);
                for (BOOL more = search != INVALID_HANDLE_VALUE; more && names.size() < 20000; more = FindNextFileW(search, &found)) {
                    if (!(found.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN)) && IsPhoto(found.cFileName)) {
                        names.push_back(found.cFileName);
                    }
                }
                if (search != INVALID_HANDLE_VALUE) {
                    FindClose(search);
                }
                std::sort(names.begin(), names.end());
                // Another one every hour, and not in order.
                file = names.empty() ? L"" : path + L"\\" + names[(size_t)((hour + id * 7) * 2654435761ULL % names.size())];
            }
            const std::wstring now = file + Format(L"|%lld", schedule::ChangedAt(file));
            if (now == was) {
                return;
            }
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            auto picture = LoadCardPhoto(file, least);
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
            std::lock_guard alive(all->mutex);
            if (!all->there) {
                return;
            }
            std::lock_guard lock(m_mutex);
            m_loaded.push_back({id, now, std::move(picture)});
        }).detach();
    }

   public:
    ~Cards() {
        std::lock_guard alive(m_alive->mutex);
        m_alive->there = false;
    }
    // Gives them what the threads have brought.
    void TakePhotos() {
        std::lock_guard lock(m_mutex);
        for (auto& loaded : m_loaded) {
            for (auto& c : m_all) {
                if (c->id == loaded.id) {
                    c->shown = loaded.name;
                    c->loading = loaded.picture;
                }
            }
        }
        m_loaded.clear();
    }

   private:
    struct Alive {
        std::mutex mutex;
        bool there = true;
    };
    struct Loaded {
        int id;
        std::wstring name;
        std::shared_ptr<cards::Picture> picture;
    };
    std::shared_ptr<Alive> m_alive = std::make_shared<Alive>();
    std::vector<std::unique_ptr<CardWidget>> m_all;
    std::vector<CardWidget*> m_draw;
    std::vector<Loaded> m_loaded;
    std::mutex m_mutex;
    std::unique_ptr<processes::Watch> m_watch;
    Layer m_guides[2];
    RECT m_guideAt[2]{}, m_screen{0, 0, 1920, 1080}, m_free{0, 0, 1920, 1080};
    float m_line[2] = {-1, -1}, m_scale = 1;
    bool m_again = false, m_guiding = false, m_paintGuide[2]{};
    double m_measureAt = 0, m_quotesAt = 0, m_disksAt = 0;
    bool m_disksNew = false, m_disksAsked = false;
    std::vector<cards::Disk> m_disks;
    std::wstring m_quotesFor;
    std::map<std::wstring, stocks::Quote> m_quotes;
    int m_ids = 0;
};
