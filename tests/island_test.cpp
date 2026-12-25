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
