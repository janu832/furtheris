// The same part inside of a File Explorer: only its upper part changes, and
// another build can take over while the app goes on running.
#include "inside_mock.h"

int wmain() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    g_ui = GetCurrentThreadId();
    WCHAR log[MAX_PATH]; GetTempPathW(MAX_PATH, log); wcscat(log, L"furtheris-inside.txt"); DeleteFileW(log);
    g_nodes = {{1, {0, L"Microsoft.UI.Xaml.Controls.TabView", L"TabView", {}}}, {2, {1, L"Microsoft.UI.Xaml.Controls.Grid", L"TabContainerGrid", {}}},
               {3, {2, L"Microsoft.UI.Xaml.Shapes.Path", L"SelectedBackgroundPath", {}}}, {6, {0, L"FileExplorerExtensions.CommandBarControl_Wave1", L"", {}}}, {4, {6, L"Microsoft.UI.Xaml.Controls.Grid", L"", {}}},
               {5, {0, L"Microsoft.UI.Xaml.Controls.Grid", L"RootContainer", {}}}};
    WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.lpszClassName = L"CabinetWClass"; RegisterClassW(&wc);
    g_window = CreateWindowW(L"CabinetWClass", L"", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 20, 20, 600, 400, nullptr, nullptr, nullptr, nullptr);
    WNDCLASSW ic{}; ic.lpfnWndProc = DefWindowProcW; ic.lpszClassName = L"Microsoft.UI.Content.DesktopChildSiteBridge"; RegisterClassW(&ic);
    // One window has the tabs, the address and the commands. Another marks the free part of the row.
    CreateWindowW(ic.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 0, 2, 590, 134, g_window, nullptr, nullptr, nullptr);
    WNDCLASSW fc{}; fc.lpfnWndProc = DefWindowProcW; fc.lpszClassName = L"TITLE_BAR_SCAFFOLDING_WINDOW_CLASS"; RegisterClassW(&fc);
    CreateWindowW(fc.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 361, 0, 229, 35, g_window, nullptr, nullptr, nullptr);
    // As Furtheris keeps it, in a folder of its own.
    WCHAR local[MAX_PATH]; GetTempPathW(MAX_PATH, local); std::wstring root = std::wstring(local) + L"furtheris-over";
    CreateDirectoryW(root.c_str(), nullptr); SetEnvironmentVariableW(L"LOCALAPPDATA", root.c_str());
    const std::wstring data = root + L"\\Furtheris", folder = data + L"\\inside", ini = data + L"\\settings.ini";
    CreateDirectoryW(data.c_str(), nullptr); CreateDirectoryW(folder.c_str(), nullptr); DeleteFileW(ini.c_str());
    CHECK(CopyFileW(L"build\\FurtherisInside.dll", (folder + L"\\one.dll").c_str(), FALSE) && CopyFileW(L"build\\FurtherisInside.dll", (folder + L"\\two.dll").c_str(), FALSE));
    HMODULE part = LoadLibraryW((folder + L"\\one.dll").c_str()); CHECK(part);
    auto get = (HRESULT(STDAPICALLTYPE*)(REFCLSID, REFIID, void**))(void*)GetProcAddress(part, "DllGetClassObject");
    IClassFactory* factory = nullptr; IObjectWithSite* tap = nullptr;
    CHECK(SUCCEEDED(get(inside::kTap, IID_IClassFactory, (void**)&factory)) && SUCCEEDED(factory->CreateInstance(nullptr, IID_IObjectWithSite, (void**)&tap)));
    CHECK(SUCCEEDED(tap->SetSite(static_cast<IVisualTreeService3*>(&g_site))));
    Wait(900);
    auto dressed = [] { return Value(2, 11) == L"74,0,0,0" && Value(4, 9) == L"#00FFFFFF" && Value(5, 9) == L"-" && FindWindowExW(g_window, nullptr, L"FurtherisLights", nullptr); };
    if (!dressed()) {  // Says what is missing.
        std::printf("tabs %ls, commands %ls, root %ls, lights %d\n", Value(2, 11).c_str(), Value(4, 9).c_str(), Value(5, 9).c_str(), FindWindowExW(g_window, nullptr, L"FurtherisLights", nullptr) != nullptr);
    }
    CHECK(dressed());
    // Nothing of ours is over the tabs, and our buttons are in their middle.
    RECT at; HWND lights = FindWindowExW(g_window, nullptr, L"FurtherisLights", nullptr), strip = FindWindowExW(g_window, nullptr, L"FurtherisStrip", nullptr);
    GetWindowRect(lights, &at); MapWindowPoints(nullptr, g_window, (POINT*)&at, 2); CHECK((at.top + at.bottom) / 2 == 24);
    GetWindowRect(strip, &at); MapWindowPoints(nullptr, g_window, (POINT*)&at, 2); CHECK(at.left == 361 && at.top == 0 && at.bottom == 35);
    const DWORD pid = GetCurrentProcessId();
    auto event = [](const std::wstring& name) { return OpenEventW(EVENT_ALL_ACCESS, FALSE, name.c_str()); };
    CHECK(event(inside::BuildName(pid, L"one.dll")) && !event(inside::BuildName(pid, L"two.dll")));
    HANDLE stop = event(inside::StopName(pid)); SetEvent(stop); CloseHandle(stop); Wait(300);
    CHECK(!dressed() && Value(2, 11) == L"-" && Value(4, 9) == L"-");
    // Furtheris was updated. The window keeps running, and gets the new build.
    WritePrivateProfileStringW(L"inside", L"part", L"two.dll", ini.c_str());
    HANDLE go = event(inside::GoName(pid)); SetEvent(go); CloseHandle(go); Wait(1200);
    CHECK(GetModuleHandleW(L"two.dll") && dressed() && event(inside::BuildName(pid, L"two.dll")));
    stop = event(inside::StopName(pid)); CHECK(stop); SetEvent(stop); CloseHandle(stop); Wait(300);
    CHECK(!dressed() && !FindWindowExW(g_window, nullptr, L"FurtherisLights", nullptr));
    go = event(inside::GoName(pid)); CHECK(go); SetEvent(go); CloseHandle(go); Wait(900); CHECK(dressed());
    // The window closes, and its parts are forgotten.
    DestroyWindow(g_window); Wait(100);
    std::puts("explorer: ok");
}
