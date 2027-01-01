// The island: its shape, how it moves, what can be clicked, and the calendar on it.
// With a file name as an argument it also draws all of it, to look at.
#include "../src/core/base.h"
#include "../src/core/lang.h"
#include <shlwapi.h>
#include <functional>

#include "../src/shell/island.h"

#define CHECK(x) if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); return 1; }

static bool Save(PCWSTR path, const std::function<void(Pen&)>& draw, int w, int h) {
    ComPtr<IWICImagingFactory> wic; ComPtr<IWICBitmap> bitmap; ComPtr<ID2D1RenderTarget> target;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    if (!wic || FAILED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap))) return false;
    D2D1_RENDER_TARGET_PROPERTIES props{}; props.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}; props.dpiX = props.dpiY = 96;
    if (FAILED(Ui::D2d()->CreateWicBitmapRenderTarget(bitmap.Get(), &props, &target))) return false;
    target->BeginDraw(); D2D1_COLOR_F back{0.36f, 0.55f, 0.75f, 1}; target->Clear(&back);
    { Pen pen(target.Get()); draw(pen); }
    if (FAILED(target->EndDraw())) return false;
    ComPtr<IStream> out; ComPtr<IWICBitmapEncoder> encoder; ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(SHCreateStreamOnFileEx(path, STGM_CREATE | STGM_WRITE, 0, TRUE, nullptr, &out)) || FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))) return false;
    encoder->Initialize(out.Get(), WICBitmapEncoderNoCache); encoder->CreateNewFrame(&frame, nullptr); frame->Initialize(nullptr);
    return SUCCEEDED(frame->WriteSource(bitmap.Get(), nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

int wmain(int argc, WCHAR** argv) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    using F = IslandFace;
    // Even on both sides, from the edge of the screen down, and never wider than asked.
    const auto line = F::Outline(200, 30, 6, 12);
    float low = 0, wide = 0;
    for (size_t i = 0; i < line.size(); i++) {
        CHECK(std::fabs(line[i].x + line[line.size() - 1 - i].x) < 0.001f && std::fabs(line[i].y - line[line.size() - 1 - i].y) < 0.001f);
        low = std::max(low, line[i].y), wide = std::max(wide, line[i].x);
    }
    CHECK(std::fabs(low - 30) < 0.01f && std::fabs(wide - 106) < 0.01f && std::fabs(line[0].y) < 0.001f);

    F face;
    CHECK(face.PartAt(0, 10) == F::kBody && face.PartAt(120, 10) == F::kNone && face.PartAt(0, 60) == F::kNone);
    face.song = {true, true, true, L"Slow Water", L"Nova Harbor", 83, 214, Seconds(), nullptr};
    face.Go(F::kOpenSong);
    float most = 0; int frames = 0;
    for (; frames < 400 && face.Step(1 / 60.0f); frames++) {
        most = std::max(most, face.Height());
        CHECK(face.Height() >= 30 && face.Width() < 450);
    }
    printf("open after %d frames, at most %.1f high\n", frames, most);
    CHECK(frames > 20 && frames < 120 && most > 170.5f && most < 185);  // A bit too far, and back.
    CHECK(face.PartAt(-58, 141) == F::kPrevious && face.PartAt(0, 141) == F::kPlay && face.PartAt(58, 141) == F::kNext);
    CHECK(face.PartAt(-128, 110) == F::kTrack && std::fabs(face.TimeAt(0) - 107) < 0.1 && face.TimeAt(-500) == 0 && face.TimeAt(500) == 214);
    CHECK(face.PartAt(100, 40) == F::kBody);
    face.Go(F::kSong);
    for (frames = 0; frames < 400 && face.Step(1 / 60.0f); frames++) CHECK(face.Height() >= 30);
    CHECK(frames < 120 && std::fabs(face.Width() - F::kSongWidth) < 0.2f);
    for (int i = 0; i < 5; i++) for (double t = 0; t < 20; t += 0.1) CHECK(F::BarHeight(i, t, 1) > 0 && F::BarHeight(i, t, 1) <= 1 && F::BarHeight(i, t, 0) == 0);

    // December 2026 starts on a Tuesday, and February 2027 on a Monday.
    CHECK(F::Month(2026, 12, 0).size() == 32 && F::Month(2026, 12, 0)[1] == 1 && F::Month(2026, 12, 6)[2] == 1);
    CHECK(F::Month(2027, 2, 0).size() == 28 && F::Month(2028, 2, 0).back() == 29 && F::Month(2100, 2, 0).back() == 28);
    CHECK(F::IsHeadphones(L"Słuchawki (WH-1000XM5)") && F::ShortName(L"Słuchawki (WH-1000XM5)") == L"WH-1000XM5" && !F::IsHeadphones(L"Speakers (Realtek)") && F::ShortName(L"Głośniki") == L"Głośniki");

    // A timer has its own bubble next to the song, and all of the island when there's nothing else.
    face.timer = {7, L"Makaron", 300000, schedule::Now() + 200000, 0};
    CHECK(face.Bubble().right == 0);
    for (frames = 0; frames < 400 && face.Step(1 / 60.0f); frames++) {}
    CHECK(frames < 120 && face.Bubble().left > face.Width() / 2 && face.Bubble().right - face.Bubble().left > 50 && face.Bubble().right < F::kWidth / 2);
    const float small = face.Bubble().right;
    CHECK(face.PartAt(face.Bubble().left + 21, 15) == F::kBubble);
    face.bubbleHovered = true;
    for (frames = 0; frames < 400 && face.Step(1 / 60.0f); frames++) {}
    CHECK(face.Bubble().right > small + 80 && face.Bubble().right < F::kWidth / 2);
    CHECK(face.PartAt(face.Bubble().left + 21, 19) == F::kPause && face.PartAt(face.Bubble().left + 51, 19) == F::kStop && face.PartAt(face.Bubble().right - 20, 19) == F::kBubble);
    CHECK(face.PartAt(0, 10) == F::kBody);
    face.Jump(F::kOpenTimer);
    CHECK(face.PartAt(110, 52) == F::kPause && face.PartAt(158, 52) == F::kStop && face.PartAt(-100, 52) == F::kBody);
    // The mixer has a row for each app, and what's below isn't it.
    face.apps = {{L"*", L"Głośność", 0, 0.6f, false, true}, {L"c:\\a\\spotify.exe", L"Spotify", 1, 0.8f, false, true}, {L"", L"Dźwięki systemu", 0, 0.4f, true, false}};
    face.Jump(F::kOpenMixer);
    CHECK(face.PartAt(20, F::RowY(1)) == F::kRowTrack + 1 && face.PartAt(-165, F::RowY(2)) == F::kRowMute + 2 && face.PartAt(-60, F::RowY(0)) == F::kBody && face.PartAt(20, F::RowY(4)) == F::kNone);
    CHECK(F::VolumeAt(F::kRowLeft - 50) == 0 && F::VolumeAt(F::kRowRight + 50) == 1 && std::fabs(F::VolumeAt((F::kRowLeft + F::kRowRight) / 2) - 0.5f) < 0.001f);
    face.Jump(F::kOpenSong);
    CHECK(face.PartAt(F::kMixerX, 141) == F::kMixer);
    // As a pill it's a bit lower.
    face.pill = true;
    CHECK(face.PartAt(0, 2) == F::kNone && face.PartAt(0, 20) == F::kBody && face.PartAt(58, 141 + face.Lift()) == F::kNext);
    face.pill = false;

    // Cards: the buttons are where they're drawn, and all of it is inside.
    auto settle = [&] { for (int i = 0; i < 400 && face.Step(1 / 60.0f); i++) {} };
    auto pixels = std::make_shared<IconImage>(); pixels->size = 256; pixels->pixels.resize(256 * 256); pixels->fullBleed = true;
    for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) pixels->pixels[y * 256 + x] = 0xFF000000 | (90 - y / 5) << 16 | (100 + y / 6) << 8 | 242;
    IslandCard call; call.id = L"call", call.title = L"Kanał głosowy", call.text = L"Discord", call.since = Seconds() - 755, call.picture = pixels, call.buttons = {{L"Wróć"}, {L"", false, IslandCard::kMicrophone}}, call.seconds = 5, call.shrinks = true, call.rank = IslandCard::kCall;
    IslandCard ask; ask.id = L"drop", ask.title = L"Zdjęcie od Emma", ask.text = L"Sunset.jpg, 2,4 MB", ask.picture = pixels, ask.buttons = {{L"Odrzuć"}, {L"Przyjmij", true}}, ask.rank = IslandCard::kQuestion;
    IslandCard sends = ask; sends.title = L"iPhone", sends.text = L"1 zdjęcie · 2,4 MB", sends.progress = 0.46f, sends.note = L"46% · 5 s", sends.buttons = {{L"Anuluj"}};
    IslandCard note; note.id = L"note", note.title = L"Anna", note.text = L"Przyjdziesz dzisiaj? Zaczynamy o ósmej, będzie ciasto i dużo ludzi, których dawno nie widzieliśmy, więc naprawdę warto wpaść choć na chwilę.", note.picture = pixels, note.lines = 2, note.seconds = 5, note.onClose = [] {}, note.rank = IslandCard::kNote;
    IslandCard plain; plain.id = L"plain", plain.title = L"AirPods Pro", plain.text = L"Połączono", plain.ring = 76, plain.artWidth = 96, plain.art = [](Pen& pen, const D2D_RECT_F& r, float a) { pen.Fill(r, 8, {1, 1, 1, 0.3f * a}); };
    IslandCard own; own.id = L"own", own.height = 60, own.paint = [](Pen& pen, float w, float h, float a, double) { pen.Fill({-w / 2 + 10, 10, w / 2 - 10, h - 10}, 8, {0.3f, 0.6f, 1, a}); }, own.hit = [](float x, float) { return x > 0 ? 4 : -1; };
    for (auto& one : {call, ask, sends, note, plain}) {
        face.SetCard(one); face.Jump(F::kCard); face.hovered = false;
        const auto& l = face.CardLayout();
        CHECK(l.h > 70 && l.h < 160 && l.title.right > l.title.left + 60);
        for (size_t i = 0; i < l.buttons.size(); i++) {
            const auto& b = l.buttons[i];
            CHECK(b.left > -l.w / 2 && b.right < l.w / 2 && b.top > 0 && b.bottom < l.h && b.right > b.left);
            CHECK(face.PartAt((b.left + b.right) / 2, (b.top + b.bottom) / 2 + face.Lift()) == F::kCardButton + (int)i);
        }
    }
    CHECK(face.PartAt(0, 30) == F::kBody);
    face.SetCard(note); CHECK(face.CardLayout().wraps && face.CardLayout().shown.size() < note.text.size() && face.PartAt(face.CardLayout().w / 2 - 16, 16) == F::kCardClose);
    face.SetCard(own); face.Jump(F::kCard); CHECK(face.PartAt(20, 30) == F::kCardButton + 4 && face.PartAt(-20, 30) == F::kBody && face.PartAt(20, 70) == F::kNone);
    {
        // The highest one first, and time only goes by for what's seen.
        island_cards::Deck deck;
        CHECK(!deck.Open() && !deck.Small());
        deck.Set(call); deck.Set(note);
        CHECK(deck.Open()->card.id == L"call" && !deck.Small());
        for (int i = 0; i < 60; i++) deck.Pass(0.1, true);
        CHECK(deck.Open()->card.id == L"call");  // The cursor is on it.
        for (int i = 0; i < 52; i++) deck.Pass(0.1, false);
        CHECK(deck.Open()->card.id == L"note" && deck.Small()->card.id == L"call");
        deck.Set(call); CHECK(deck.Small()->card.id == L"call");
        deck.Set(ask); CHECK(deck.Open()->card.id == L"drop");
        for (int i = 0; i < 100; i++) deck.Pass(0.1, false);
        CHECK(deck.Open()->card.id == L"drop" && deck.Remove(L"drop") && !deck.Remove(L"drop") && deck.Open()->card.id == L"note");
        for (int i = 0; i < 52; i++) deck.Pass(0.1, false);
        CHECK(!deck.Open() && !deck.Has(L"note"));
        auto over = call; over.seconds = 9; deck.Set(over); CHECK(deck.Open() && !deck.Small());
    }
    // Next to the song it's a bubble, and the timer comes after it.
    const auto had = face.timer; face.SetCard(call); face.cardBubble = true; face.bubbleHovered = false; face.Go(F::kSong); settle();
    CHECK(face.CardBubble().left > face.Width() / 2 && face.Bubble().left > face.CardBubble().right && face.PartAt((face.CardBubble().left + face.CardBubble().right) / 2, 15) == F::kCardBubble);
    CHECK(face.PartAt((face.Bubble().left + face.Bubble().right) / 2, 15) == F::kBubble);
    face.Go(F::kCard); settle(); CHECK(face.CardBubble().right == 0);
    face.cardBubble = false; face.timer = had;

    {
        // The windows of it, with a cursor that moves and clicks.
        const int middle = GetSystemMetrics(SM_CXSCREEN) / 2, away = GetSystemMetrics(SM_CYSCREEN) - 100;
        g_testDraw = true; g_settings.islandShape = 0;
        StatusWatcher status; Island island; island.status = &status;
        CHECK(island.Create()); island.Place({0, 0, middle * 2, away + 100}, 1); island.Show(true); island.Raise();
        auto pass = [&](double seconds) { for (const double end = Seconds() + seconds; Seconds() < end;) { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m); island.Step(1 / 60.0f); Sleep(10); } };
        auto click = [&](float x, float y) {
            SetCursorPos(middle + (int)x, (int)y); pass(0.05);
            POINT p{middle + (int)x, (int)y}; ScreenToClient(island.Touch(), &p);
            SendMessageW(island.Touch(), WM_LBUTTONDOWN, 0, MAKELPARAM(p.x, p.y)); SendMessageW(island.Touch(), WM_LBUTTONUP, 0, MAKELPARAM(p.x, p.y)); pass(0.05);
        };
        auto button = [&](int i) { const auto& b = island.Face().CardLayout().buttons[i]; click((b.left + b.right) / 2, (b.top + b.bottom) / 2); };
        SetCursorPos(100, away); pass(0.2);
        std::vector<int> pressed; int clicks = 0, closed = 0;
        auto one = call; one.seconds = 0.6; one.onButton = [&](int b) { pressed.push_back(b); };
        island.SetCard(one); pass(0.5);
        CHECK(island.Face().Now() == F::kCard && island.Area().bottom > 60);
        pass(0.6); const auto resting = island.Face().Now();
        if (resting != F::kSong) {  // Only without music.
            CHECK(resting == F::kSmallCard);
        }
        SetCursorPos(middle + (resting == F::kSong ? 150 : 0), 10); pass(0.9);
        CHECK(island.Face().Now() == F::kCard);
        button(1); button(0);
        CHECK(pressed == (std::vector<int>{1, 0}));
        // Something more important comes over it, under the cursor, and is answered.
        auto two = ask; two.onButton = [&](int b) { pressed.push_back(10 + b); island.RemoveCard(L"drop"); };
        island.SetCard(two); pass(0.6); CHECK(island.Face().Card().id == L"drop");
        button(1); CHECK(pressed.back() == 11 && !island.HasCard(L"drop"));
        SetCursorPos(100, away); pass(0.9); CHECK(island.Face().Now() == resting);
        // It waits while the cursor is on it, and the cross puts it away.
        auto three = note; three.seconds = 0.5; three.onClick = [&] { clicks++; }; three.onClose = [&] { closed++; };
        island.SetCard(three); SetCursorPos(middle, 40); pass(1.2);
        CHECK(island.HasCard(L"note") && island.Face().Card().id == L"note");
        click(0, 40); CHECK(clicks == 1);
        click(194 - 16, 16); CHECK(closed == 1 && !island.HasCard(L"note"));
        pass(0.8); CHECK(island.Face().Now() != F::kOpenSong && island.Face().Now() != F::kOpenDay);  // Nothing else opens under it.
        SetCursorPos(100, away); island.RemoveCard(L"call"); pass(0.7); CHECK(island.Face().Now() == F::kIdle || island.Face().Now() == F::kSong);
        island.Destroy();
    }

    if (argc > 2) {
        const float s = 2; const int w = (int)(460 * s), h = (int)(150 * s);
        face.timer = {};
        CHECK(Save(argv[2], [&](Pen& pen) {
            int n = 0;
            auto show = [&](F::Mode mode) {
                D2D1_MATRIX_3X2_F at{}; at._11 = at._22 = 1; at._31 = (n % 3) * w - (F::kWidth - 460) * s / 2; at._32 = (float)(n / 3) * h; n++; pen.t->SetTransform(&at);
                const float x0 = (F::kWidth - 460) * s / 2; const D2D_RECT_F clip{x0, 0, x0 + w, (float)h}; pen.t->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_ALIASED); face.Go(mode); settle(); face.Paint(pen, s, Seconds()); pen.t->PopAxisAlignedClip();
            };
            for (auto& one : {call, ask, sends, note, plain, own}) { face.hovered = &one == &note; face.SetCard(one); face.hovered = one.id == L"note"; face.pill = one.id == L"drop"; show(F::kCard); }
            face.hovered = face.pill = false;
            auto many = note; many.text = L"Dwa przyciski"; many.buttons = {{L"Odpowiedz"}, {L"Oznacz jako przeczytane"}}; many.below = true; face.SetCard(many); show(F::kCard);
            auto quiet = call; quiet.buttons[1].sign = IslandCard::kMicrophoneOff; face.SetCard(quiet); show(F::kCard);
            face.SetCard(call); show(F::kSmallCard); face.SetCard(sends); show(F::kSmallCard);
            face.SetCard(call); face.cardBubble = true; show(F::kSong); face.timer = had; face.pill = true; show(F::kSong); face.timer = {}; face.pill = face.cardBubble = false; settle();
            // The icon like in the dock, and it changes along with it.
            for (int style : {icon_styles::kClear, icon_styles::kTinted, icon_styles::kDark}) { g_settings.iconStyle = style; face.SetCard(call); show(F::kCard); }
            g_settings.iconStyle = icon_styles::kColor;
        }, w * 3, h * 5));
        face.Jump(F::kIdle); face.timer = had;
    }
    if (argc > 1) {
        const float s = 2;
        auto cover = std::make_shared<Cover>(); cover->size = 256; cover->pixels.resize(256 * 256);
        for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) cover->pixels[y * 256 + x] = 0xFF000000 | (200 - y / 3) << 16 | (90 + x / 4) << 8 | (120 + y / 3);
        music::MainColor(*cover); face.song.cover = cover;
        face.status.volume = 0.62f; face.status.battery = 76; face.device = L"Słuchawki (WH-1000XM5)";
        const int w = (int)(F::kWidth * s), h = (int)(F::kHeight * s);
        const bool saved = Save(argv[1], [&](Pen& pen) {
            auto show = [&](int column, int row, F::Mode mode, float after = -1) {
                if (after < 0) { face.Jump(mode); } else { face.Go(mode); for (float t = 0; t < after; t += 1 / 120.0f) face.Step(1 / 120.0f); }
                D2D1_MATRIX_3X2_F at{}; at._11 = at._22 = 1; at._31 = (float)column * w; at._32 = (float)row * h; pen.t->SetTransform(&at);
                const D2D_RECT_F clip{0, 0, (float)w, (float)h}; pen.t->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_ALIASED); face.Paint(pen, s, 12.3); pen.t->PopAxisAlignedClip();
            };
            show(0, 0, F::kIdle); show(1, 0, F::kSong); show(2, 0, F::kVolume);
            show(0, 1, F::kPower); show(1, 1, F::kDevice); face.lowPower = true; face.status.battery = 9; show(2, 1, F::kPower);
            face.hot = F::kPlay; show(0, 2, F::kOpenSong); show(1, 2, F::kOpenDay); face.hot = F::kNone; face.song.playing = false; face.song.cover = nullptr; show(2, 2, F::kOpenSong); face.song.cover = cover; face.song.playing = true;
            face.Jump(F::kSong); show(0, 3, F::kOpenSong, 0.08f); show(1, 3, F::kOpenSong, 0.08f); show(2, 3, F::kOpenSong, 0.10f);
            const auto timer = face.timer; face.focusOn = true; face.status.microphone = L"Discord"; face.status.volume = 0.62f;
            face.bubbleHovered = false; show(0, 4, F::kSong, 2); face.bubbleHovered = true; show(1, 4, F::kSong, 2); face.bubbleHovered = false; show(2, 4, F::kFocus, 2);
            face.timer = {}; face.Jump(F::kSong); for (int i = 0; i < 200; i++) face.Step(0.01f);
            face.timer = timer; face.status.microphone = L""; show(0, 5, F::kTimer, 2); show(1, 5, F::kOpenTimer, 2); face.hot = F::kRowTrack + 1; show(2, 5, F::kOpenMixer, 2); face.hot = F::kNone;
            face.pill = true; face.bar = 25; face.status.camera = L"Zoom"; face.status.microphone = L"Zoom"; show(0, 6, F::kIdle, 2); show(1, 6, F::kSong, 2); show(2, 6, F::kOpenSong, 2);
        }, w * 3, h * 7);
        CHECK(saved);
    }
    printf("ok\n");
}
