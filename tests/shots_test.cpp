#include "../src/shots/shots.h"
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
using namespace shots;
static bool Same(const RECT& a, const RECT& b) { return EqualRect(&a, &b); }
int wmain() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    CHECK(KindOf(kRecordWindow) == kWindow && KindOf(kPart) == kPart && IsRecording(kRecordScreen) && !IsRecording(kPart));
    // A part that was kept is on the screen, also when that's a smaller one now.
    const SIZE screen{1920, 1080};
    CHECK(Same(Fitted({100, 100, 300, 200}, screen, 8), {100, 100, 300, 200}) && Same(Fitted({300, 200, 100, 100}, screen, 8), {100, 100, 300, 200}));
    CHECK(Same(Fitted({2000, 1000, 2600, 1300}, screen, 8), {1320, 780, 1920, 1080}) && Same(Fitted({0, 0, 3840, 2160}, screen, 8), {0, 0, 1920, 1080}));
    CHECK(Same(Fitted({50, 50, 50, 50}, screen, 8), {50, 50, 58, 58}));
    // The handles, the lines and the inside.
    const RECT part{100, 100, 500, 300};
    CHECK(Grip(part, {101, 99}, 11) == 0 && Grip(part, {300, 100}, 11) == 1 && Grip(part, {498, 101}, 11) == 2 && Grip(part, {100, 200}, 11) == 3);
    CHECK(Grip(part, {502, 200}, 11) == 4 && Grip(part, {97, 303}, 11) == 5 && Grip(part, {300, 300}, 11) == 6 && Grip(part, {500, 300}, 11) == 7);
    CHECK(Grip(part, {200, 102}, 11) == 1 && Grip(part, {250, 180}, 11) == 8 && Grip(part, {50, 180}, 11) == -1 && Grip(part, {300, 330}, 11) == -1);
    CHECK(Same(Dragged(part, 7, {20, 30}, screen), {100, 100, 520, 330}) && Same(Dragged(part, 1, {20, 30}, screen), {100, 130, 500, 300}));
    CHECK(Same(Dragged(part, 3, {500, 0}, screen), {500, 100, 600, 300}) && Same(Dragged(part, 8, {-500, 5000}, screen), {0, 880, 400, 1080}));
    // Names, and files that are there already.
    CHECK(NameAt({2026, 12, 4, 31, 0, 5, 3, 0}, false, true) == L"Zrzut ekranu 2026-12-31 o 00.05.03");
    CHECK(NameAt({2026, 12, 4, 31, 0, 5, 3, 0}, true, false) == L"Screen Recording 2026-12-31 at 12.05.03 AM" && NameAt({2026, 1, 4, 1, 13, 5, 3, 0}, false, false) == L"Screenshot 2026-01-01 at 1.05.03 PM");
    WCHAR temp[MAX_PATH]; GetTempPathW(MAX_PATH, temp);
    const std::wstring root = temp + Format(L"furtheris żółć %u", GetTickCount());
    CreateDirectoryW(root.c_str(), nullptr);
    const std::wstring first = NewFile(root, L"Zrzut", L".png");
    CHECK(first == root + L"\\Zrzut.png");
    // A picture comes back from the file as it was, with what can be seen through.
    Image image{40, 24, std::vector<uint32_t>(40 * 24, 0xFF336699)};
    Round(image, 10);
    CHECK(image.pixels[0] == 0 && image.pixels[12 * 40 + 20] == 0xFF336699 && image.pixels[39] == 0 && image.pixels[23 * 40] == 0);
    CHECK(SavePng(image, first) && NewFile(root, L"Zrzut", L".png") == root + L"\\Zrzut (2).png");
    ComPtr<IWICImagingFactory> wic; ComPtr<IWICBitmapDecoder> decoder; ComPtr<IWICBitmapFrameDecode> frame; ComPtr<IWICFormatConverter> read;
    CHECK(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))));
    CHECK(SUCCEEDED(wic->CreateDecoderFromFilename(first.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder)) && SUCCEEDED(decoder->GetFrame(0, &frame)));
    CHECK(SUCCEEDED(wic->CreateFormatConverter(&read)) && SUCCEEDED(read->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)));
    UINT w = 0, h = 0; read->GetSize(&w, &h);
    std::vector<uint32_t> back(40 * 24);
    CHECK(w == 40 && h == 24 && SUCCEEDED(read->CopyPixels(nullptr, 160, 40 * 24 * 4, (BYTE*)back.data())) && back[0] == 0 && back[12 * 40 + 20] == 0xFF336699);
    CHECK(!SavePng(image, root + L"\\nie ma\\a.png"));
    // The shadow is around it, more below than above.
    const Image shadow = WithShadow(image, 1);
    CHECK(shadow.width > 40 && shadow.height > 24 && shadow.pixels[0] >> 24 < 8);
    CHECK(std::count(shadow.pixels.begin(), shadow.pixels.end(), 0xFF336699) == std::count(image.pixels.begin(), image.pixels.end(), 0xFF336699));
    HWND owner = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    CHECK(Copy(image, owner, first) && IsClipboardFormatAvailable(CF_DIB) && IsClipboardFormatAvailable(CF_BITMAP) && IsClipboardFormatAvailable(RegisterClipboardFormatW(L"PNG")));
    DestroyWindow(owner);
    DeleteFileW(first.c_str()); RemoveDirectoryW(root.c_str());
    // Colors of a video: white, black and red, by the standard.
    auto video = [](uint32_t color) { const std::vector<uint32_t> from(8, color); std::vector<BYTE> to(12); ToNv12(from.data(), 4, 2, to.data(), 4); return std::array{(int)to[0], (int)to[7], (int)to[8], (int)to[9], (int)to[11]}; };
    CHECK((video(0xFFFFFF) == std::array{235, 235, 128, 128, 128}) && (video(0) == std::array{16, 16, 128, 128, 128}) && (video(0xFF0000) == std::array{63, 63, 102, 240, 240}));
    const SIZE odd = VideoSize({1367, 769}), large = VideoSize({7680, 4320});
    CHECK(odd.cx == 1366 && odd.cy == 768 && large.cx == 4096 && large.cy == 2304 && VideoSize({1, 1}).cx == 2);
    CHECK(BitRate({1920, 1080}, 60) > 10000000 && BitRate({100, 100}, 30) == 2500000);
    // Two sounds at once don't turn over, a gap is silent, and what's late is left out.
    Mix mix;
    const short loud[] = {30000, -30000, 30000, -30000}, quiet[] = {100, 200};
    mix.Add(0, loud, 2); mix.Add(1, loud, 2); mix.Add(4, quiet, 1);
    CHECK((mix.Take(6) == std::vector<short>{30000, -30000, 32767, -32768, 30000, -30000, 0, 0, 100, 200, 0, 0}) && mix.From() == 6);
    mix.Add(5, loud, 2); mix.Add(7, nullptr, 1);
    CHECK((mix.Take(8) == std::vector<short>{30000, -30000, 0, 0}) && mix.Take(8).empty());
    Follower follow;
    CHECK(follow.Next(1000, 480) == 1000 && follow.Next(1490, 480) == 1480 && follow.Next(1950, 480) == 1960 && follow.Next(50000, 480) == 50000);
    // The corner picture is never too big, nor too thin to hit.
    CHECK(Thumb::Fit(1920, 1080, 1).cx == 208 && Thumb::Fit(1080, 1920, 1).cy == 132 && Thumb::Fit(3000, 10, 1).cy == 30 && Thumb::Fit(100, 80, 1).cx == 100);
    CHECK(Shutter().size() > 44);
    std::printf("ok\n");
    return 0;
}
