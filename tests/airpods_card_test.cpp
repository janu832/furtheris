// The card of AirPods and the panel of Bluetooth: what a click does, and how high they are.
// With a folder as an argument it also draws them there, to look at.
#include "../src/core/base.h"
#include "../src/core/lang.h"
#include <shlwapi.h>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <thread>

#include "../src/core/settings.h"
#include "../src/apps/app_window.h"
#include "../src/glass/compositor.h"
#include "../src/shell/popup.h"
#include "../src/shell/island.h"
#define private public
#define protected public
#include "../src/shell/bluetooth_panel.h"
#undef private
#undef protected

#define CHECK(x) if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); return 1; }

static bool Save(const std::wstring& path, const std::function<void(Pen&)>& draw, int w, int h) {
    ComPtr<IWICImagingFactory> wic; ComPtr<IWICBitmap> bitmap; ComPtr<ID2D1RenderTarget> target;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    if (!wic || FAILED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap))) return false;
    D2D1_RENDER_TARGET_PROPERTIES props{}; props.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}; props.dpiX = props.dpiY = 96;
    if (FAILED(Ui::D2d()->CreateWicBitmapRenderTarget(bitmap.Get(), &props, &target))) return false;
    target->BeginDraw(); D2D1_COLOR_F back{0.36f, 0.55f, 0.75f, 1}; target->Clear(&back);
    { Pen pen(target.Get()); draw(pen); }
    if (FAILED(target->EndDraw())) return false;
    ComPtr<IStream> out; ComPtr<IWICBitmapEncoder> encoder; ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(SHCreateStreamOnFileEx(path.c_str(), STGM_CREATE | STGM_WRITE, 0, TRUE, nullptr, &out)) || FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))) return false;
    encoder->Initialize(out.Get(), WICBitmapEncoderNoCache); encoder->CreateNewFrame(&frame, nullptr); frame->Initialize(nullptr);
    return SUCCEEDED(frame->WriteSource(bitmap.Get(), nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

template <class P>
static void Click(P& panel, const D2D_RECT_F& r) {
    const float x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
    panel.Move(x, y, false), panel.Down(x, y), panel.Up(x, y), panel.Tick();
}

int wmain(int argc, WCHAR** argv) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    using bluetooth::State;
    bluetooth::Watcher watcher;
    AirPodsCard card;
    BluetoothPanel panel;
    card.bluetooth = panel.bluetooth = &watcher;
    const RECT screen{0, 0, 1920, 1080};
    using Phase = AirPodsCard::Phase;
    const State usual = bluetooth::Watcher::Example();

    // Known ones: a click connects, and then there's no button.
    watcher.Pretend(usual);
    card.Open(screen, 40, 1);
    CHECK(card.m_phase == Phase::kNear && card.HasButton() && card.m_name == L"AirPods Pro" && card.High() == 344);
    Click(card, card.Button());
    CHECK(card.m_phase == Phase::kConnecting && watcher.Get().busy.count(1));
    Click(card, card.Button());
    CHECK(card.m_phase == Phase::kConnecting);
    State on = usual;
    on.devices[1].connected = true;
    watcher.Pretend(on);
    card.Tick();
    CHECK(card.m_phase == Phase::kConnected && !card.HasButton() && card.High() < 344 && card.IsOpen());
    card.LeaveSoon();
    CHECK(card.IsOpen() && card.m_leaveAt > 0);
    Click(card, card.Cross());
    CHECK(!card.IsOpen() && card.refused.empty());

    // New ones: how to pair them, and a way back. Closed, they aren't shown again.
    State other = usual;
    other.devices.erase(other.devices.begin() + 1);
    watcher.Pretend(other);
    card.Open(screen, 40, 1);
    CHECK(card.m_phase == Phase::kNear);
    Click(card, card.Button());
    CHECK(card.m_phase == Phase::kLooking && watcher.Get().joining == State::kLooking);
    Click(card, card.Button());
    CHECK(card.m_phase == Phase::kNear && watcher.Get().joining == State::kNothing);
    Click(card, card.Cross());
    CHECK(!card.IsOpen() && card.refused.count(0x2014));

    // Connected before anything was heard of them, with others around that are.
    State fast = on;
    fast.pods = {}, fast.pods.model = 0x200A, fast.pods.right = {30, false};
    watcher.Pretend(fast);
    card.OpenFor(fast.devices[1], screen, 40, 1);
    CHECK(card.m_phase == Phase::kConnected && card.m_shape == airpods::Shape::kPro && card.m_name == L"AirPods Pro" && card.m_state.pods.left.percent == -1);
    watcher.Pretend(on);
    card.Tick();
    CHECK(card.m_state.pods.left.percent == 80);
    card.Close(false);

    // The panel.
    watcher.Pretend(usual);
    int cards = 0;
    panel.openCard = [&] { cards++; };
    panel.Open(1700, 40, screen, 1, nullptr);
    CHECK(panel.Count() == 3 && panel.HasMore(1) && !panel.HasMore(0) && !panel.HasMore(2));
    CHECK(panel.PercentOf(panel.At(1)) == 80 && panel.PercentOf(panel.At(0)) == 85);
    D2D_RECT_F row = panel.Row(0);
    Click(panel, row);
    CHECK(watcher.Get().busy.empty());  // A mouse isn't sent away.
    Click(panel, panel.Row(1));
    CHECK(watcher.Get().busy.size() == 1 && watcher.Get().busy.count(1));
    const float high = panel.High();
    Click(panel, panel.Switch());
    CHECK(watcher.Get().radio == 0 && panel.Count() == 0 && panel.High() < high);
    Click(panel, panel.Switch());
    CHECK(watcher.Get().radio == 1 && panel.High() == high);
    Click(panel, panel.More(1));
    CHECK(cards == 1 && !panel.IsOpen());
    State many = usual;
    for (int i = 10; i < 40; i++) {
        many.devices.push_back(usual.devices[2]);
        many.devices.back().address = i;
    }
    watcher.Pretend(many);
    panel.Open(5000, 40, {0, 0, 1280, 720}, 1, nullptr);
    CHECK(panel.Count() == 10 && panel.Area().right <= 1280 - 10 + 34);
    panel.Wheel(0, 0, -100);
    CHECK(panel.At(9).address == 39);
    panel.Close();

    if (argc > 1) {
        const std::wstring folder = argv[1];
        g_language = 1;
        const float s = 2;
        for (int light = 0; light < 2; light++) {
            const Color ink = light ? Color{0.05f, 0.055f, 0.07f, 0.95f} : Color{1, 1, 1, 0.95f}, back = light ? Color{0.93f, 0.95f, 0.98f, 0.80f} : Color{0.12f, 0.13f, 0.16f, 0.72f};
            std::vector<std::pair<State, std::function<void()>>> all;
            State failed = usual, max = usual, box = on, wait = usual;
            failed.failed[1] = Seconds() + 1000;
            max.pods.model = 0x200A, max.pods.left = {}, max.pods.right = {70, false}, max.pods.box = {}, max.devices.erase(max.devices.begin() + 1);
            box.pods.left = {100, true}, box.pods.right = {10, false}, box.pods.box = {};
            wait.busy[1] = true;
            State looking = other;
            looking.joining = State::kLooking;
            int at = 0;
            const int w = 364 * 2, h = 412 * 2;
            CHECK(Save(folder + (light ? L"\\cards-light.png" : L"\\cards-dark.png"), [&](Pen& pen) {
                for (const State& state : {usual, wait, on, looking, failed, max, box}) {
                    watcher.Pretend(state);
                    card.Close(false);
                    card.Open(screen, 40, s);
                    card.m_over = at == 0;
                    for (int i = 0; i < 100 && (!PodsArt::Get(card.m_shape, airpods_art::What::kPods, (int)(108 * s)) || !PodsArt::Get(card.m_shape, airpods_art::What::kPods, (int)(124 * s)) || !PodsArt::Get(card.m_shape, airpods_art::What::kCase, (int)(104 * s))); i++) Sleep(50);
                    card.m_artAt = card.m_opened = 0;
                    pen.t->SetTransform(D2D1::Matrix3x2F::Translation((float)(at % 4) * (w - 100), (float)(at / 4) * (h - 60)));
                    D2D_RECT_F in = card.Inside(); in.bottom = in.top + card.High();
                    pen.Fill(in, 28 * s, back);
                    card.Paint(pen, ink, !light);
                    at++;
                }
            }, 4 * (w - 100) + 100, 2 * (h - 60) + 60));
            at = 0;
            State off = usual, none = usual, empty = usual;
            off.radio = 0, none.radio = -1, none.devices.clear(), empty.devices.clear();
            State full = failed;
            const std::pair<PCWSTR, bluetooth::Kind> more[] = {{L"Klawiatura K380", bluetooth::Kind::kKeyboard}, {L"Xbox Wireless Controller", bluetooth::Kind::kGamepad}, {L"JBL Flip 6", bluetooth::Kind::kSpeaker}, {L"WH-1000XM5 o naprawdę bardzo długiej nazwie", bluetooth::Kind::kHeadphones}, {L"Laptop", bluetooth::Kind::kComputer}, {L"Galaxy Watch", bluetooth::Kind::kWatch}};
            for (auto& [name, kind] : more) { bluetooth::Device d; d.address = 50 + (int)kind, d.name = name, d.kind = kind, d.paired = true; full.devices.push_back(d); }
            full.busy[full.devices[5].address] = true;
            State there = on;
            CHECK(Save(folder + (light ? L"\\panel-light.png" : L"\\panel-dark.png"), [&](Pen& pen) {
                for (const State& state : {there, full, off, none, empty}) {
                    watcher.Pretend(state);
                    panel.Close(false);
                    panel.Open(1700, 40, screen, s, nullptr);
                    panel.m_hot = at == 0 ? 1 : -1;
                    pen.t->SetTransform(D2D1::Matrix3x2F::Translation((float)std::min(at, 2) * 660, at > 2 ? (at - 2) * 300.0f : 0));
                    D2D_RECT_F in = panel.Inside(); in.bottom = in.top + panel.High();
                    pen.Fill(in, 24 * s, back);
                    panel.Paint(pen, ink, !light);
                    at++;
                }
            }, 2080, 1100));
        }
        IslandFace face;
        const IslandCard island = airpods::ConnectedCard(L"AirPods Pro", airpods::Shape::kPro, 80, 2);
        const auto layout = island_cards::Layout::Of(island);
        Sleep(2500);
        CHECK(Save(folder + L"\\island.png", [&](Pen& pen) {
            pen.t->SetTransform(D2D1::Matrix3x2F::Scale(2, 2) * D2D1::Matrix3x2F::Translation(420, 20));
            pen.Fill({-layout.w / 2, 0, layout.w / 2, layout.h}, 30, {0, 0, 0, 1});
            island.art(pen, layout.picture, 1);
            pen.Text(island.title, layout.title, 15, {1, 1, 1}, true);
            pen.Text(layout.shown, layout.text, 13, {1, 1, 1, 0.6f});
        }, 840, 200));
    }
    printf("airpods card: ok\n");
    return 0;
}
