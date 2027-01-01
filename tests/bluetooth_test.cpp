// What AirPods say, whose they are, and what Windows writes about devices.
#include "../src/core/base.h"
#include "../src/core/lang.h"
#include "../src/core/bluetooth.h"

#define CHECK(x) if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); return 1; }

using namespace airpods;

static std::vector<uint8_t> Say(uint16_t model, uint8_t status, uint8_t pods, uint8_t more, uint8_t lid) {
    std::vector<uint8_t> all{0x07, 0x19, 0x01, (uint8_t)model, (uint8_t)(model >> 8), status, pods, more, lid, 0x00, 0x05};
    all.resize(27);
    return all;
}
static Packet Of(uint16_t model, uint8_t status, uint8_t pods, uint8_t more, uint8_t lid) {
    Packet p;
    const auto all = Say(model, status, pods, more, lid);
    Read(all.data(), all.size(), p);
    return p;
}

int wmain(int argc, wchar_t** argv) {
    Packet p;
    // The left one speaks: its own battery is the lower half.
    auto all = Say(0x2014, 0x24, 0x78, 0x15, 0x31);
    CHECK(Read(all.data(), all.size(), p) && p.model == 0x2014 && p.fromLeft && p.left.percent == 80 && p.right.percent == 70 && p.box.percent == 50);
    CHECK(p.left.charging && !p.right.charging && !p.box.charging && p.inCase && p.open && p.count == 1);
    // The right one: the other way around.
    p = Of(0x2014, 0x04, 0x78, 0x65, 0x39);
    CHECK(!p.fromLeft && p.right.percent == 80 && p.left.percent == 70 && p.left.charging && !p.right.charging && p.box.charging && !p.open && p.inCase);
    // Worn, without a word about the case.
    p = Of(0x200E, 0x2B, 0xA9, 0x0F, 0x01);
    CHECK(p.left.percent == 90 && p.right.percent == 100 && p.box.percent == -1 && p.leftInEar && p.rightInEar && !p.inCase && !p.open);
    p = Of(0x200E, 0x22, 0xFF, 0x0F, 0x00);
    CHECK(p.left.percent == -1 && p.right.percent == -1 && p.leftInEar && !p.rightInEar);
    // Others, and pieces.
    all = Say(0x2014, 0x24, 0x78, 0x15, 0x31);
    for (size_t n = 0; n < 11; n++) CHECK(!Read(all.data(), n, p));
    all[0] = 0x10; CHECK(!Read(all.data(), all.size(), p));
    all[0] = 0x07, all[4] = 0x55; CHECK(!Read(all.data(), all.size(), p));
    all[4] = 0x20, all[2] = 0; CHECK(!Read(all.data(), all.size(), p));
    CHECK(airpods::Of(0x2024).shape == Shape::kPro && airpods::Of(0x20EE).name == std::wstring(L"AirPods") && ShapeOf(0x20EE, L"Ania's AirPods Pro") == Shape::kPro);

    {
        Tracker t;
        const Packet open = Of(0x2014, 0x24, 0x88, 0x05, 0x31), shut = Of(0x2014, 0x24, 0x88, 0x05, 0x39), next = Of(0x2014, 0x24, 0x88, 0x05, 0x32);
        // Someone else's across the room, and then on the desk.
        CHECK(t.Take(open, -75, 1) == Tracker::kFar);
        CHECK(!t.Now().model && !t.TakeOpened());
        t.Take(open, -45, 2);
        CHECK(t.Now().model == 0x2014 && !t.Now().mine && t.Now().open && t.TakeOpened() && !t.TakeOpened());
        t.Take(open, -45, 2.2);
        CHECK(!t.TakeOpened());
        // Closed and opened again.
        t.Take(shut, -45, 3);
        CHECK(!t.Now().open);
        t.Take(next, -45, 6);
        CHECK(t.TakeOpened());
        // Closed so fast that nobody heard it.
        t.Take(open, -45, 9);
        CHECK(t.TakeOpened());
        // The right one counts on its own.
        t.Take(Of(0x2014, 0x04, 0x88, 0x05, 0x33), -45, 9.5);
        CHECK(!t.TakeOpened() && t.Now().open);
        // Nothing is heard any more.
        t.Look(18);
        CHECK(!t.Now().open && t.Now().model);
        t.Look(45);
        CHECK(!t.Now().model);
    }
    {
        // As it was heard on a real computer: a case is opened next to others that are worn all the time.
        const uint8_t worn[] = {0x07, 0x19, 0x01, 0x0A, 0x20, 0x02, 0x03, 0x80, 0x05, 0x0F, 0x44}, opened[] = {0x07, 0x19, 0x01, 0x0E, 0x20, 0x75, 0xAA, 0xB3, 0x31, 0x00, 0x04};
        Packet max, pro;
        CHECK(Read(worn, 11, max) && Read(opened, 11, pro) && !max.open && pro.open);
        Tracker t;
        for (double at = 1; at < 6; at += 0.3) t.Take(max, -46, at);
        CHECK(t.Now().model == 0x200A && t.Now().OneBattery() && t.Now().Lowest() == 30 && !t.TakeOpened());
        t.Take(pro, -36, 6);
        CHECK(t.Now().model == 0x200E && t.TakeOpened());
        t.Take(max, -46, 6.3);
        CHECK(t.Now().model == 0x200E && t.Now().open && !t.TakeOpened());
        CHECK(t.Now().left == (Battery{100, true}) && t.Now().right == (Battery{100, true}) && t.Now().box == (Battery{30, false}));
    }
    {
        Tracker t;
        t.paired = {0x2014};
        const Packet mine = Of(0x2014, 0x24, 0x88, 0x05, 0x31), other = Of(0x200F, 0x24, 0x22, 0x01, 0x31);
        t.Take(other, -40, 1);
        CHECK(t.TakeOpened());
        t.Take(mine, -70, 2);  // Mine take over, though they're further away.
        CHECK(t.Now().model == 0x2014 && t.Now().mine && t.TakeOpened());
        t.Take(other, -40, 3);
        CHECK(t.Now().model == 0x2014 && !t.TakeOpened());
        // Another pair of the same kind behind the wall doesn't change the numbers.
        for (double at = 3; at < 5; at += 0.2) t.Take(mine, -45, at);
        t.Take(Of(0x2014, 0x24, 0x11, 0x01, 0x31), -77, 5);
        CHECK(t.Now().left.percent == 80 && t.Now().Lowest() == 80);
        // Out of the case the level of it is remembered.
        t.Take(Of(0x2014, 0x2B, 0x87, 0x0F, 0x01), -45, 6);
        CHECK(t.Now().box.percent == 50 && t.Now().left.percent == 70 && t.Now().right.percent == 80 && t.Now().leftInEar && t.Now().Lowest() == 70);
    }

    {
        // Headphones of this computer are worn, and a case that isn't is opened.
        Tracker t;
        t.paired = {0x200A};
        const Packet max = Of(0x200A, 0x02, 0x03, 0x80, 0x05), pro = Of(0x200E, 0x75, 0xAA, 0xB3, 0x31), shut = Of(0x200E, 0x75, 0xAA, 0xB3, 0x39);
        t.Take(max, -46, 1);
        CHECK(t.Now().mine && t.Take(shut, -40, 2) == Tracker::kNotNow);
        CHECK(t.Take(pro, -40, 3) == Tracker::kUsed && t.Now().model == 0x200E && t.TakeOpened());
    }

    using namespace bluetooth;
    CHECK(AddressIn(L"BTHENUM\\DEV_A1B2C3D4E5F6\\7&2C4E&0&BLUETOOTHDEVICE_A1B2C3D4E5F6") == 0xA1B2C3D4E5F6);
    CHECK(AddressIn(L"BTHENUM\\{0000110B-0000-1000-8000-00805F9B34FB}_VID&0001004C_PID&200E\\7&2C4E&0&0C1D2E3F4A5B_C00000000") == 0x0C1D2E3F4A5B);
    CHECK(AddressIn(L"{2}.\\\\?\\bthenum#{0000110b-0000-1000-8000-00805f9b34fb}_vid&0001004c_pid&200e#7&2c4e&0&0c1d2e3f4a5b_c00000000#{6994ad04-93ef-11d0-a3cc-00a0c9223196}\\sidebands") == 0x0C1D2E3F4A5B);
    CHECK(AddressIn(L"{2}.\\\\?\\bthhfenum#bthhfpaudio#8&1c2d&0&97#{6994ad04-93ef-11d0-a3cc-00a0c9223196}") == 0 && AddressIn(L"") == 0 && AddressIn(L"USB\\VID_046D&PID_C52B\\5&1") == 0);
    uint16_t vendor = 0, product = 0;
    CHECK(NumbersIn(L"BTHENUM\\{0000110B-0000-1000-8000-00805F9B34FB}_VID&0001004C_PID&200E\\7", vendor, product) && vendor == 0x4C && product == 0x200E);
    CHECK(!NumbersIn(L"BTHENUM\\{0000110B-0000-1000-8000-00805F9B34FB}_LOCALMFG&004C\\7", vendor, product));
    CHECK(KindOf(0x240418, L"") == Kind::kHeadphones && KindOf(0x240414, L"") == Kind::kSpeaker && KindOf(0x7A020C, L"") == Kind::kPhone && KindOf(0x002540, L"") == Kind::kKeyboard);
    CHECK(KindOf(0x002580, L"") == Kind::kMouse && KindOf(0x002508, L"") == Kind::kGamepad && KindOf(0, L"MX Master 3S") == Kind::kMouse && KindOf(0, L"?") == Kind::kOther);

    State s = Watcher::Example();
    CHECK(s.Pods() && s.Pods()->address == 1);
    s.pods.model = 0x200F;
    CHECK(!s.Pods());
    s.devices[1].vendor = s.devices[1].product = 0, s.pods.model = 0x2024;
    CHECK(s.Pods() && s.Pods()->address == 1);  // By its name.

    // Without a radio nothing hangs, and it ends at once.
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    CHECK(Paired().empty() || argc > 1);
    {
        Watcher w;
        w.Start();
        Sleep(500);
        w.Changed();
        w.Toggle();
        w.Connect(5, true);
        w.Join();
        w.Leave();
        Sleep(300);
        const double from = Seconds();
        w.Stop();
        CHECK(Seconds() - from < 1.6 && w.Get().joining == State::kNothing);
    }
    (void)argv;
    printf("bluetooth: ok\n");
    return 0;
}
