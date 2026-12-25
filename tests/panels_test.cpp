// Parts of panels that can be checked without a window: how the tiles of the control
// center are packed, what apps send for the tray, and the dock at a side.
#include "../src/core/base.h"
#include "../src/core/lang.h"
#include <shlwapi.h>

#include "../src/core/settings.h"
#include "../src/shell/control_center.h"
#include "../src/shell/dock_scene.h"
#include "../src/shell/messages.h"
#include "../src/shell/tray.h"

#define CHECK(x) if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); return 1; }

int wmain() {
    // Tiles go to the first place where they fit, and small ones fill the gaps.
    int rows = 0;
    auto at = ControlCenter::Pack({{2, 1}, {2, 2}, {2, 1}, {1, 1}, {1, 1}, {1, 1}, {1, 1}, {4, 1}}, rows);
    CHECK(rows == 4 && at[0].x == 0 && at[0].y == 0 && at[1].x == 2 && at[1].y == 0 && at[2].x == 0 && at[2].y == 1 && at[6].x == 3 && at[6].y == 2 && at[7].y == 3);
    at = ControlCenter::Pack({{1, 1}, {4, 3}, {2, 1}, {1, 1}}, rows);
    CHECK(rows == 4 && at[1].y == 1 && at[2].x == 1 && at[2].y == 0 && at[3].x == 3 && at[3].y == 0);
    const auto usual = ControlCenter::DefaultOrder();
    CHECK(ControlCenter::ReadOrder("") == usual && ControlCenter::ReadOrder("999 -4 x 0") == usual);
    auto other = usual;
    std::reverse(other.begin(), other.end());
    std::string text;
    for (int i : other) text += std::to_string(i) + " ";
    CHECK(ControlCenter::ReadOrder(text) == other && ControlCenter::ReadOrder(text + text) == other && ControlCenter::ReadOrder(std::to_string(usual[3])).size() == usual.size());

    // At a side everything is turned, but icons stay squares.
    DockFrame f;
    f.width = 1080, f.height = 520;
    f.side = DockSide::kRight;
    Box b = f.Real(Box{100, 440, 160, 500});
    CHECK(b.left == 440 && b.top == 100 && b.right == 500 && b.bottom == 160 && f.Window().cx == 520 && f.Window().cy == 1080);
    CHECK(f.Virtual({470, 130}).x == 130 && f.Virtual({470, 130}).y == 470);
    f.side = DockSide::kLeft;
    b = f.Real(Box{100, 440, 160, 500});
    CHECK(b.left == 20 && b.top == 100 && b.right == 80 && b.bottom == 160 && f.Virtual({50, 130}).x == 130 && f.Virtual({50, 130}).y == 470);

    CHECK(messages::Plain(L"&Nie zapisuj") == L"Nie zapisuj" && messages::Plain(L"Tom && Jerry") == L"Tom & Jerry");
    wchar_t key = 0;
    messages::Plain(L"Za&pisz", &key);
    CHECK(key == L'P');

    // Icons are kept, changed and taken away like apps say it.
    tray::Host host;
    HWND window = CreateWindowExW(0, L"Static", L"", 0, 0, 0, 10, 10, HWND_MESSAGE, nullptr, nullptr, nullptr);
    tray::Packed p{};
    CHECK(sizeof(p) == 8 + 956);
    p.signature = 0x34753423, p.message = NIM_ADD, p.window = (DWORD)(ULONG_PTR)window, p.id = 7, p.flags = NIF_ICON | NIF_TIP | NIF_MESSAGE, p.callback = WM_APP + 5;
    p.icon = (DWORD)(ULONG_PTR)LoadIconW(nullptr, IDI_WARNING);
    wcscpy(p.tip, L"Czat\n2 nowe");
    host.Take(p, sizeof(p));
    auto all = host.Get();
    CHECK(all.size() == 1 && all[0].tip == L"Czat\n2 nowe" && all[0].message == WM_APP + 5 && all[0].picture && all[0].picture->width >= 16);
    host.Take(p, sizeof(p));
    p.message = NIM_SETVERSION, p.version = 4;
    host.Take(p, sizeof(p));
    CHECK(host.Get().size() == 1 && host.Get()[0].version == 4);
    p.message = NIM_MODIFY, p.flags = NIF_STATE, p.state = p.stateMask = NIS_HIDDEN;
    host.Take(p, sizeof(p));
    CHECK(host.Get().empty());
    p.state = 0;
    host.Take(p, sizeof(p));
    CHECK(host.Get().size() == 1);
    host.Take(p, 20);  // Too short to be one.
    p.signature = 1, p.message = NIM_DELETE;
    host.Take(p, sizeof(p));
    CHECK(host.Get().size() == 1);
    p.signature = 0x34753423;
    host.Take(p, sizeof(p));
    CHECK(host.Get().empty());
    p.message = NIM_ADD, p.flags = NIF_ICON | NIF_TIP;
    host.Take(p, sizeof(p));
    DestroyWindow(window);
    CHECK(host.Get().empty());  // An app that ended without saying anything.
    printf("panels: ok\n");
}
