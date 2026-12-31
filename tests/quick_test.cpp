// What the panels of the control center change in Windows, without changing it.
#include "../src/core/base.h"
#include "../src/core/displays.h"
#include "../src/core/focus.h"
#include "../src/core/night_light.h"

#define CHECK(x) if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); return 1; }

int wmain() {
    using namespace night_light;
    // Values like Windows writes them.
    const Bytes off{0x43, 0x42, 0x01, 0x00, 0x0a, 0x02, 0x01, 0x00, 0x2a, 0x06, 0xae, 0x81, 0xd2, 0xa9, 0x06, 0x2a, 0x2b, 0x0e, 0x10, 0x43, 0x42, 0x01, 0x00, 0xc6, 0x14, 0xe6, 0xfd, 0x92, 0xd6, 0xa9, 0x91, 0x81, 0xed, 0x01, 0x00, 0x00, 0x00, 0x00};
    const Bytes on{0x43, 0x42, 0x01, 0x00, 0x0a, 0x02, 0x01, 0x00, 0x2a, 0x06, 0xae, 0x81, 0xd2, 0xa9, 0x06, 0x2a, 0x2b, 0x0e, 0x15, 0x43, 0x42, 0x01, 0x00, 0x10, 0x00, 0xd0, 0x0a, 0x02, 0xc6, 0x14, 0xe6, 0xfd, 0x92, 0xd6, 0xa9, 0x91, 0x81, 0xed, 0x01, 0x00, 0x00, 0x00, 0x00};
    const Bytes little{0x43, 0x42, 0x01, 0x00, 0x0a, 0x02, 0x01, 0x00, 0x2a, 0x06, 0xfe, 0xcf, 0xee, 0xa9, 0x06, 0x2a, 0x2b, 0x0e, 0x11, 0x43, 0x42, 0x01, 0x00, 0xca, 0x14, 0x00, 0xca, 0x1e, 0x00, 0xca, 0x32, 0x00, 0xca, 0x3c, 0x00, 0x00, 0x00, 0x00, 0x00};
    const Bytes much{0x43, 0x42, 0x01, 0x00, 0x0a, 0x02, 0x01, 0x00, 0x2a, 0x06, 0xfe, 0xcf, 0xee, 0xa9, 0x06, 0x2a, 0x2b, 0x0e, 0x2d, 0x43, 0x42, 0x01, 0x00, 0x02, 0x01, 0xc2, 0x0a, 0x00, 0xca, 0x14, 0x0e, 0x08, 0x2e, 0x0f, 0x00, 0xca, 0x1e, 0x0e, 0x0e, 0x2e, 0x1e, 0x00, 0xcf, 0x28, 0xf8, 0x29, 0xca, 0x32, 0x0e, 0x15, 0x2e, 0x03, 0x00, 0xca, 0x3c, 0x0e, 0x06, 0x2e, 0x14, 0x00, 0xc2, 0x46, 0x01, 0x00, 0x00, 0x00, 0x00};
    for (const Bytes& one : {off, on, little, much}) {
        Record r;
        CHECK(r.Read(one));
        r.time -= 2;
        CHECK(r.Write(0) == one);  // The same comes out, only later.
        for (size_t n = 0; n < one.size(); n++) {  // Half of it, or damaged, is never followed.
            Record bad;
            bad.Read(Bytes(one.begin(), one.begin() + n));
            Bytes other = one;
            other[n] ^= 0xFF;
            bad.Read(other);
        }
    }
    Record state, settings;
    CHECK(state.Read(on) && settings.Read(much));
    State s = Understand(state, settings);
    CHECK(s.on && s.plan == kTimes && s.from == 8 * 60 + 15 && s.to == 14 * 60 + 30 && s.sunset == 21 * 60 + 3 && s.sunrise == 6 * 60 + 20);
    CHECK(std::abs(KelvinOf(s.warmth) - 2684) <= 1);
    CHECK(state.Read(off) && settings.Read(little));
    s = Understand(state, settings);
    CHECK(!s.on && s.plan == kNever && s.sunset == -1 && s.from == 21 * 60);

    // The registry, but not where Windows looks at it when it's a real one.
    HKEY root;
    CHECK(RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\FurtherisTest", 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &root, nullptr) == ERROR_SUCCESS);
    RegOverridePredefKey(HKEY_CURRENT_USER, root);
    CHECK(IsThere() && !Get().on);
    CHECK(Set(true) && Get().on && Set(false) && !Get().on);
    CHECK(SetWarmth(0.8f, true) && std::fabs(Get().warmth - 0.8f) < 0.001f);
    CHECK(Load(kSettingsKey, settings) == 1 && settings.Find(kPreview) && SetWarmth(0.3f) && Load(kSettingsKey, settings) == 1 && !settings.Find(kPreview));
    CHECK(SetPlan(kTimes, 22 * 60 + 30, 6 * 60) && Get().plan == kTimes && Get().from == 22 * 60 + 30 && Get().to == 6 * 60 && std::fabs(Get().warmth - 0.3f) < 0.001f);
    CHECK(SetPlan(kSun, 22 * 60, 0) && Get().plan == kSun && Get().to == 0);
    CHECK(SetPlan(kNever, 22 * 60, 0) && Get().plan == kNever);
    const BYTE strange[] = {1, 2, 3};
    RegSetKeyValueW(HKEY_CURRENT_USER, kStateKey, L"Data", REG_BINARY, strange, 3);
    CHECK(!IsThere() && !Set(true));  // What we don't understand stays.
    RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
    RegDeleteTreeW(root, nullptr);
    RegCloseKey(root);
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\FurtherisTest");

    // How long it's quiet.
    tm t{};
    t.tm_year = 126, t.tm_mon = 11, t.tm_mday = 31, t.tm_hour = 14, t.tm_min = 20, t.tm_isdst = -1;
    bool evening = false;
    const time_t noon = mktime(&t);
    time_t at = focus::Later(noon, evening);
    CHECK(evening && localtime(&at)->tm_hour == 19 && localtime(&at)->tm_mday == 31);
    at = focus::Later(noon + 7 * 3600, evening);
    CHECK(!evening && localtime(&at)->tm_hour == 7 && localtime(&at)->tm_mday == 1);
    at = focus::Later(noon + 12 * 3600, evening);
    CHECK(!evening && localtime(&at)->tm_hour == 7 && localtime(&at)->tm_mday == 1);
    displays::Get();
    printf("quick: ok\n");
}
