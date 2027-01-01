// Furtheris's desktop: the dock, the menu bar, and what opens from them. All of it
// runs on one thread, in step with the screen.
#pragma once
#include "../cursor/host.h"
#include "../frames/frames.h"
#include "dock_scene.h"
#include "menu_bar.h"
#include "previews.h"
#include "../inside/host.h"
#include "../widgets/card_widget.h"
#include "../widgets/clock.h"
#include "../widgets/music_widget.h"
#include "control_center.h"
#include "guards.h"
#include "island.h"
#include "island_notes.h"
#include "calls.h"
#include "../core/focus.h"
#include "keys.h"
#include "launchpad.h"
#include "notification_center.h"
#include "search_panel.h"
#include "../setup/install.h"
#include "banner.h"
#include "bluetooth_panel.h"
#include "airdrop.h"
#include "clips.h"
#include "hot_corners.h"
#include "side_strip.h"
#include "overview.h"
#include "pulls.h"
#include "settings_window.h"
#include "dock_folders.h"
#include "prompt.h"
#include "messages.h"
#include "tray_panel.h"
#include "location.h"
#include "../core/smooth.h"
#include "../core/fullscreen.h"
#include "../core/updates.h"
#include "switcher.h"
#include "widget_gallery.h"
#include "taskbar.h"

class Shell {
   public:
    Shell(bool canHideTaskbar, bool keepTaskbar) : m_canHideTaskbar(canHideTaskbar), m_keepTaskbar(keepTaskbar) {}

    bool Run() {
        if (!Init()) {
            return false;
        }
        DrawsWhatMoves();
        Eye::s_gentle = true;
        while (!m_quit) {
            m_smooth.Mark(Evenness::kWait);
            m_smooth.Done(m_moving, [] { return Eye::Told(); });
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    m_quit = true;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            m_smooth.Mark(Evenness::kMessages);
            Tick();
            m_smooth.Mark(Evenness::kRest);
            WaitForNextFrame();
        }
        m_apps.Stop();
        m_frames.Stop();
        m_status.Stop();
        m_bluetooth.Stop();
        m_topSpace.Remove();
        m_bottomSpace.Remove();
        m_sideSpace.Remove();
        if (m_spaceTaken) {
            // As it was, with room for the taskbar.
            RECT all = m_screenRect, bar{};
            if (const HWND real = taskbar::Main(); real && GetWindowRect(real, &bar) && bar.top > (all.top + all.bottom) / 2 && bar.top < all.bottom) {
                all.bottom = bar.top;
            }
            SystemParametersInfoW(SPI_SETWORKAREA, 0, &all, SPIF_SENDCHANGE);
        }
        m_previews.Destroy();
        m_popup.Destroy();
        m_search.Destroy();
        m_center.Destroy();
        m_calls.Stop();
        toast_window::Hide(false);
        m_island.Destroy();
        m_launchpad.Destroy();
        m_notes.Stop();
        m_notes.Destroy();
        m_clock.Destroy();
        m_music.Destroy();
        m_cards.Destroy();
        m_gallery.Destroy();
        m_folder.Destroy();
        m_message.Destroy();
        m_tray.Destroy();
        m_prompt.Destroy();
        m_quick.Destroy();
        m_music.Stop();
        m_message.Stop();
        m_guards.Stop();
        m_trayHost.Stop();
        m_weather.Stop();
        m_keys.Set({});
        BringAll();
        m_side.Destroy();
        m_pulls.Destroy();
        m_overview.Destroy();
        m_switcher.Destroy();
        m_banner.Destroy();
        m_podsCard.Destroy();
        m_bluetoothPanel.Destroy();
        m_airdrop.Stop();
        m_airdrop.Destroy();
        m_badges.Destroy();
        m_clips.Stop();
        m_bar.Destroy();
        m_dockSurface = nullptr;
        m_scene = nullptr;
        m_glass = nullptr;
        for (int id = 1; id <= kLastHotKey; id++) {
            UnregisterHotKey(m_input, id);
        }
        WTSUnRegisterSessionNotification(m_input);
        if (m_displayNews) {
            UnregisterPowerSettingNotification(m_displayNews);
        }
        SetWindowLongPtrW(m_input, GWLP_USERDATA, 0);
        SetWindowLongPtrW(m_window, GWLP_USERDATA, 0);
        DestroyWindow(m_input);
        DestroyWindow(m_window);
        return true;
    }

   private:
    bool Init() {
        m_waitForClock = (DWORD(WINAPI*)(UINT, const HANDLE*, DWORD))(void*)GetProcAddress(
            GetModuleHandleW(L"dcomp.dll"), "DCompositionWaitForCompositorClock");
        m_getWindowBand =
            (BOOL(WINAPI*)(HWND, DWORD*))(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetWindowBand");
        m_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
        g_settings.Load();
        m_was = g_settings;

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"FurtherisDock";
        RegisterClassExW(&wc);
        const DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        m_window = CreateWindowExW(ex | WS_EX_TRANSPARENT | (g_testDraw ? 0 : WS_EX_NOREDIRECTIONBITMAP), wc.lpszClassName,
                                   L"Furtheris", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, this);
        m_input = CreateWindowExW(ex, wc.lpszClassName, L"Furtheris", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, this);
        if (!m_window || !m_input || !m_bar.Create() || !m_island.Create() || !m_popup.Create() || !m_previews.Create() ||
            !m_search.Create(L"FurtherisSearch") || !m_center.Create(L"FurtherisControls") || !m_launchpad.Create(L"FurtherisApps") || !m_notes.Create(L"FurtherisNotifications") || !m_clock.Create() ||
            !m_music.Create() || !m_switcher.Create(L"FurtherisSwitcher") || !m_banner.Create(L"FurtherisBanner") || !m_gallery.Create(L"FurtherisWidgets") || !m_folder.Create(L"FurtherisFolder") || !m_message.Create(L"FurtherisMessage") || !m_tray.Create(L"FurtherisTray") || !m_prompt.Create(L"FurtherisPrompt") || !m_quick.Create(L"FurtherisQuick") ||
            !m_podsCard.Create(L"FurtherisAirPods") || !m_bluetoothPanel.Create(L"FurtherisBluetooth") || !m_airdrop.Create()) {
            Log(Format(L"CreateWindowEx: %u", GetLastError()));
            return false;
        }
        if (!g_testDraw) {
            SetLayeredWindowAttributes(m_window, 0, 255, LWA_ALPHA);
        }
        // Not quite invisible, or clicks would go through it.
        SetLayeredWindowAttributes(m_input, 0, 1, LWA_ALPHA);
        for (HWND window : Glass()) {
            SetPropW(window, L"NonRudeHWND", (HANDLE)TRUE);
        }
        if (!RegisterHotKey(m_input, 1, MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, 'Q')) {
            Log(L"The emergency shortcut is taken by another app");
        }
        if (!g_testDraw) {
            WTSRegisterSessionNotification(m_input, NOTIFY_FOR_THIS_SESSION);
            // GUID_CONSOLE_DISPLAY_STATE
            static constexpr GUID kDisplay{0x6FE69556, 0x704A, 0x47A0, {0x8F, 0x24, 0xC2, 0x8D, 0x93, 0x6F, 0xDA, 0x47}};
            m_displayNews = RegisterPowerSettingNotification(m_input, &kDisplay, DEVICE_NOTIFY_WINDOW_HANDLE);
        }

        m_bar.openSearch = [this] { OpenSearch(); };
        m_bar.openControls = [this](POINT at) { OpenControls(at); };
        m_bar.openNetwork = [this](POINT at) { OpenQuick(quick::kWifi, at); };
        m_center.openQuick = [this](quick::Page page) { OpenQuick(page, m_controlsAt); };
        m_bar.openBluetooth = [this](POINT at) { OpenBluetooth(at); };
        m_center.openBluetooth = [this] { OpenBluetooth(m_controlsAt); };
        m_podsCard.bluetooth = m_bluetoothPanel.bluetooth = &m_bluetooth;
        m_bluetoothPanel.openCard = [this] { OpenPodsCard(); };
        m_center.status = m_island.status = &m_status;
        m_island.onPress = [this] { CloseAll(); };
        m_island.clocks = &m_ringer.clocks;
        m_island.onTimer = [this](int id, bool stop) {
            stop ? m_ringer.clocks.Remove(id) : m_ringer.clocks.Toggle(id, schedule::Now());
            m_ringer.clocks.Save();
        };
        m_island.onClock = [] { taskbar::Start(L"--clock 3"); };
        m_island.iconOf = [this](const MixerApp& app) -> std::shared_ptr<IconImage> {
            for (auto& item : m_items) {
                if (item.app.icon && (item.app.key == Lower(app.key) || FileName(item.app.key) == FileName(Lower(app.key)))) {
                    return item.app.icon;
                }
            }
            return IconOfFile(app.key);
        };
        m_island.busy = [this] { return m_center.IsOpen() || m_popup.IsOpen(); };
        m_noteCards.show = [this](IslandCard card) { m_island.SetCard(std::move(card)); };
        m_noteCards.remove = [this](const std::wstring& id) { m_island.RemoveCard(id); };
        m_noteCards.put = [this](long long order) { m_notes.Put(order); };
        m_bar.openNotes = [this] { OpenNotes(); };
        m_launchpad.launch = [this](const std::wstring& id) { LaunchId(id); };
        m_launchpad.openMenu = [this](MenuEntries entries, POINT at) { OpenPopup(std::move(entries), at, Popup::Below, Ui::Left); };
        m_launchpad.menuOpen = [this] { return m_popup.IsOpen(); };
        m_launchpad.pin = [this](const app_list::App& app) { Pin(app); };
        m_search.clips = &m_clips;
        m_search.paste = [this] { m_pasteAt = Seconds() + 0.12; };
        m_center.openOverview = [this] { m_openAt = Seconds() + 0.05; };
        m_pulls.goalOf = [this](HWND window, Box& goal) { return m_side.PlaceOf(window, goal) || PlaceInDock(window, goal); };
        m_pulls.elsewhere = [this](HWND window) { return m_side.Holds(window); };
        m_pulls.past = [this] {
            std::vector<HWND> all = Glass();
            all.push_back(m_cursorWindow);
            std::erase_if(all, [this](HWND window) { return !window || window == m_pulls.Moving(); });
            return all;
        };
        m_side.iconOf = [this](HWND window) {
            const DockItem* item = ItemWith(window);
            return item ? item->app.icon : nullptr;
        };
        m_side.partOf = [this](HWND window, SIZE size) { return m_pulls.PartOf(window, size); };
        m_side.isMoving = [this](HWND window) { return m_pulls.IsMoving(window); };
        m_side.isLeaving = [this](HWND window) { return std::any_of(m_leaving.begin(), m_leaving.end(), [&](auto& one) { return one.first == window; }) || std::find(m_silent.begin(), m_silent.end(), window) != m_silent.end(); };
        m_side.choose = [this](unsigned id) { Rearrange(m_sideList.Choose(id)); };
        m_side.join = [this](unsigned id) { Rearrange(m_sideList.Join(id)); };
        m_side.menu = [this](unsigned id, POINT at) { OpenSideMenu(id, at); };
        m_overview.choose = [this](HWND window) {
            if (m_sideOn) {
                Prepare(window);
            }
            windows::Activate(window);
        };
        m_overview.onClosed = [this] { m_apps.Hurry(); };
        m_switcher.choose = [this](const Switcher::One& one) {
            for (HWND window : one.windows) {
                if (IsWindow(window)) {
                    ComeBack(window);
                    break;
                }
            }
        };
        m_banner.onDone = [this](const schedule::Ring& ring, bool again) { Answered(ring, again); };
        m_airdrop.show = [this](const std::wstring& path) { OpenFile(L"/select " + path, true); };
        m_airdrop.panel.openMenu = [this](MenuEntries entries, POINT at) { OpenPopup(std::move(entries), at, Popup::Below, Ui::Left); };
        m_airdrop.islandShown = [this] { return m_island.IsShown(); };
        m_airdrop.setIsland = [this](IslandCard card) { m_island.SetCard(std::move(card)); };
        m_airdrop.removeIsland = [this](const std::wstring& id) { m_island.RemoveCard(id); };
        m_search.iconOf = [this](const std::wstring& id) { return m_launchpad.IconOf(id); };
        m_center.openSettings = m_search.openSettings = [this] { m_settingsWindow.Show(); };
        SetShortcuts();

        m_settingsWindow.onChange = [this] { SettingsChanged(); };
        m_settingsWindow.openMenu = [this](MenuEntries entries, POINT at) { OpenPopup(std::move(entries), at, Popup::Below, Ui::Right); };
        m_settingsWindow.onCreate = [this] { ApplyAffinity(); };
        m_settingsWindow.onModal = [this](bool on) {
            if (on) {
                SetTimer(m_input, 1, 10, nullptr);
            } else {
                KillTimer(m_input, 1);
            }
        };
        m_settingsWindow.onUpdates = [this] { LookForUpdates(true); };
        m_bar.openWeather = [] { taskbar::Start(L"--weather"); };
        m_cards.data.events = m_notes.events = &m_calendar;
        m_settingsWindow.onFolder = [this] { AddFolder(); };
        m_folder.openFile = [this](const std::wstring& path, bool folder) { OpenFile(path, folder); };
        m_folder.openMenu = [this](MenuEntries entries, POINT at) { OpenPopup(std::move(entries), at, Popup::Below, Ui::Left); };
        m_folder.menuOpen = [this] { return m_popup.IsOpen(); };
        m_folder.drag = [this](const std::wstring& path) { DragFile(path); };
        m_settingsWindow.onGallery = [this] { OpenGallery(); };
        m_gallery.data = &m_cards.data;
        m_gallery.onBig = [this](int which, int look, bool pull) {
            int& now = which ? g_settings.musicLook : g_settings.clockLook;
            const bool same = now == look;
            now = look;
            ShowWidget(which, pull || !same || !WidgetOn(which));
            if (pull) {
                auto grab = [&](auto& widget) { widget.SetScreen(m_screenRect, m_frame.scale), widget.Grab(); };
                which ? grab(m_music) : grab(m_clock);
            }
        };
        m_gallery.onTint = [this] {
            g_settings.Save();
            SettingsChanged();
        };
        m_gallery.onAdd = [this](int kind, int size, int theme) { AddCard(kind, size, theme); };
        m_gallery.onPull = [this](int kind, int size, int theme) { m_cards.Pull(AddCard(kind, size, theme)); };
        m_gallery.onClosed = [this] {
            m_cards.editing = false;
            m_cards.Invalidate();
        };
        m_cards.others = [this] {
            std::vector<D2D_RECT_F> all;
            if (g_settings.clock) all.push_back(m_clock.Where());
            if (g_settings.music) all.push_back(m_music.Where());
            return all;
        };
        m_cards.onPart = [this](CardWidget& card, int part) { UseCard(card, part); };
        m_cards.openMenu = [this](CardWidget& card, POINT at) { OpenPopup(CardMenu(card), at, Popup::Below, Ui::Left); };
        m_clock.onSnap = [this](D2D_RECT_F& r) { m_cards.SnapTo(r, &m_clock, g_settings.music ? std::vector{m_music.Where()} : std::vector<D2D_RECT_F>{}); };
        m_music.onSnap = [this](D2D_RECT_F& r) { m_cards.SnapTo(r, &m_music, g_settings.clock ? std::vector{m_clock.Where()} : std::vector<D2D_RECT_F>{}); };
        m_clock.onDropped = m_music.onDropped = [this] { m_cards.Dropped(); };
        m_clock.onChange = m_music.onChange = [this] {
            g_settings.Save();
            m_was = g_settings;
            m_settingsWindow.Refresh();
        };
        for (int i = 0; i < 2; i++) {
            auto open = [this, i](POINT at) {
                MenuEntries entries = WidgetLooks(i);
                entries.push_back(MenuEntry::Line());
                auto flag = [&](PCWSTR name, bool Settings::*what) {
                    entries.push_back(MenuBar::Entry(name, [this, i, what] {
                        g_settings.*what ^= true;
                        ShowWidget(i, true);
                    }));
                    entries.back().checked = g_settings.*what;
                };
                if (i == 0 || !music_face::IsPainted(g_settings.musicLook)) {
                    MenuEntry colors;
                    colors.text = T(L"Kolor");
                    colors.children = [this, i] {
                        MenuEntries list;
                        int Settings::*tint = i ? &Settings::musicTint : &Settings::clockTint;
                        for (int k = 0; k < clock_face::kTintCount; k++) {
                            list.push_back(MenuBar::Entry(T(look_art::kTints[k]), [this, i, k, tint] {
                                g_settings.*tint = k;
                                ShowWidget(i, true);
                            }));
                            list.back().checked = g_settings.*tint == k;
                        }
                        return list;
                    };
                    entries.push_back(colors);
                }
                if (i) {
                    flag(T(L"Chowaj, gdy nic nie gra"), &Settings::musicHides);
                } else {
                    flag(T(L"Data"), &Settings::clockDate);
                    if (g_settings.clockLook == clock_face::kDial) {
                        flag(T(L"Sekundnik"), &Settings::clockSeconds);
                    }
                }
                entries.push_back(MenuEntry::Line());
                entries.push_back(MenuBar::Entry(T(L"Wszystkie widżety..."), [this, i] { OpenGallery(i); }, g_settings.gallery ? L"Win+W" : L""));
                entries.push_back(MenuBar::Entry(T(L"Usuń widżet"), [this, i] { ShowWidget(i, false); }));
                OpenPopup(std::move(entries), at, Popup::Below, Ui::Left);
            };
            i ? m_music.openMenu = open : m_clock.openMenu = open;
        }
        m_previews.onUsed = [this] {
            m_previewKey.clear();
            m_previewBlockedUntil = Seconds() + 0.8;
            m_apps.Hurry();
        };
        m_bar.status = &m_status;
        m_bar.open = [this](MenuEntries entries, POINT at, Ui::Align align) {
            OpenPopup(std::move(entries), at, Popup::Below, align);
        };
        m_bar.closeMenu = [this] { m_popup.Close(); };
        m_bar.menuOpen = [this] { return m_popup.IsOpen(); };
        m_bar.ownMenu = [this] { return OwnMenu(); };
        m_tray.host = &m_trayHost;
        m_tray.pins = &m_pins;
        m_tray.onPins = [this] { ShowPins(true); };
        m_tray.apps = [this]() -> const app_list::Loader& { return m_launchpad.Apps(); };
        m_tray.identify = [this](tray::Icon& icon) {
            // One that's in the dock is opened like from there.
            for (const AppItem& app : m_lastApps) {
                if (Lower(app.name) == Lower(icon.tip) && !app.trash && !app.launch.empty()) {
                    icon.key = app.key, icon.launch = app.launch;
                    return;
                }
            }
            icon.key = icon.launch.starts_with(L"shell:AppsFolder\\") ? KeyOfApp(icon.launch, icon.launch.substr(16)) : icon.launch;
        };
        m_tray.openApp = [this](const tray::Icon& icon, bool right, POINT at) { OpenPin(icon, right, at); };
        m_bar.openPin = m_tray.openApp;
        m_pins.Load();
        if (g_testDraw) {
            m_trayHost.Pretend();
        }
        m_tray.showTaskbar = [this] { ShowTray(); };
        m_bar.showTray = [this] { OpenTray(); };
        m_bar.nameOf = [this](HWND window) { return NameOfWindow(window); };
        m_bar.newWindow = [this](HWND window) {
            if (DockItem* item = ItemOf(window)) {
                Launch(*item);
            }
        };
        m_bar.extra = [this](HWND window) {
            MenuEntries entries;
            if (g_settings.frames && Frames::IsPossible(window)) {
                const std::wstring path = Frames::PathOf(window);
                const bool excluded = m_frames.IsExcluded(path);
                entries.push_back(MenuBar::Entry(T(L"Ramka Furtheris w tej aplikacji"),
                                                 [this, path, excluded] { m_frames.SetExcluded(path, !excluded); }));
                entries.back().checked = !excluded;
            }
            return entries;
        };
        m_bar.closeAll = [this](HWND window) {
            if (DockItem* item = ItemOf(window)) {
                CloseWindows(*item);
            } else {
                windows::Command(window, SC_CLOSE);
            }
        };

        m_cards.Load();
        ApplyAffinity();
        Place();
        // Only there to keep the room for the windows on the side.
        m_room = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"Static", L"Furtheris", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        edges::Remember(m_bar.Window(), m_input, m_room);
        ShowWindow(m_window, SW_SHOWNOACTIVATE);
        ShowWindow(m_input, SW_SHOWNOACTIVATE);
        ShowWindow(m_bar.Window(), g_settings.menuBar ? SW_SHOWNOACTIVATE : SW_HIDE);
        m_status.Start();
        if (g_testDraw || g_studio) {
            m_bluetooth.Pretend(bluetooth::Watcher::Example());
        } else {
            m_bluetooth.Start();
        }
        if (!g_studio) {
            m_airdrop.Start();
        }
        ShowIsland();
        m_apps.Start();
        m_notes.Start();
        m_frames.everywhere = g_settings.frames;
        m_frames.corners = g_settings.ownBars;
        m_frames.onCreated = [this](HWND window) {
            m_guards.Created(window);
            m_message.Created(window);
            m_early.Created(window);
        };
        m_frames.onShown = [this](HWND window) {
            m_guards.Shown(window);
            m_message.Shown(window);
        };
        m_message.iconOf = [this](HWND window) { return IconOfWindow(window); };
        m_frames.onMinimized = [this](HWND window) { PostMessageW(m_input, kMinimized, (WPARAM)window, 0); };
        if (!g_testDraw) {
            m_guards.Start();
            m_guards.Adopt();
        }
        m_frames.Start();
        m_lastTick = Seconds();
        return true;
    }

    // Windows that show what's behind them.
    std::vector<HWND> Glass() const {
        std::vector<HWND> all{m_window, m_input, m_bar.Window(), m_island.Window(), m_island.Touch(), m_popup.Window(), m_search.Window(), m_center.Window(), m_launchpad.Window(), m_notes.Window(), m_settingsWindow.Window(),
                                              m_switcher.Window(), m_banner.Window(), m_pulls.Moving(), m_pulls.Minis(), m_badges.Window(), m_overview.Front(), m_gallery.Window(), m_folder.Window(), m_message.Window(), m_tray.Window(), m_prompt.Window(), m_quick.Window(), m_side.Window(), m_side.Front(), m_podsCard.Window(), m_bluetoothPanel.Window(), m_airdrop.panel.Window(), m_airdrop.card.Window()};
        const std::vector<HWND> frames = m_side.Frames();
        all.insert(all.end(), frames.begin(), frames.end());
        return all;
    }

    void ShowIsland() {
        const bool on = g_settings.island && !m_fullscreen && !m_appearAt;
        m_bar.KeepFree(g_settings.island ? IslandFace::kSongWidth : 0);
        m_island.Show(on);
        if (on) {
            m_island.Raise();
        }
    }

    void ApplyAffinity() {
        m_canCapture = true;
        const bool seen = SeenByOthers() == 2 || m_posing;
        for (HWND window : Glass()) {
            // Without this, the glass would capture and refract itself. If it
            // can't be done, there's the wallpaper behind the glass.
            // Pictures of windows on their way are like windows, and a still one is taken of them.
            if (window && !SetWindowDisplayAffinity(window, seen || window == m_pulls.Moving() ? WDA_NONE : WDA_EXCLUDEFROMCAPTURE) && !seen) {
                if (m_canCapture) {
                    Log(Format(L"SetWindowDisplayAffinity: %u", GetLastError()));
                }
                m_canCapture = false;
            }
        }
        if (!m_canCapture && m_glass) {
            m_glass->StopCapture();
        }
        LookPast();
        InvalidateAll();
    }

    // If everyone can see our windows, the glass has to look past them, and past its cursor.
    void LookPast() {
        if (!m_glass) {
            return;
        }
        std::vector<HWND> all;
        if (SeenByOthers() == 2) {
            for (HWND window : Glass()) {
                if (window) {
                    all.push_back(window);
                }
            }
            if (m_cursorWindow) {
                all.push_back(m_cursorWindow);
            }
        }
        if (all != m_past) {
            m_past = all;
            m_glass->LookPast(std::move(all));
        }
    }

    // For a screenshot, our windows can be seen for a while. Meanwhile the glass
    // keeps the last picture of what's behind it.
    void Pose() {
        if (SeenByOthers() != 1) {
            return;
        }
        m_poseUntil = Seconds() + 3.5;
        if (!m_posing) {
            m_posing = true;
            m_posedAt = Seconds();
            ApplyAffinity();
            DwmFlush();
        }
    }
    // Our recording of the screen has begun, or it's over (null). Our windows are on it
    // like in a screenshot, but for as long as it takes.
    void SetRecording(HWND recorder) {
        if (recorder == m_recorder) {
            return;
        }
        m_recorder = recorder;
        g_recording = recorder != nullptr;
        m_bar.SetRecording(g_recording);
        if (recorder) {
            IslandCard card;
            card.id = L"recording";
            card.rank = IslandCard::kShot;
            card.title = T(L"Nagrywanie ekranu");
            card.since = Seconds();
            card.seconds = 3;
            card.shrinks = true;
            card.buttons = {{L"", false, IslandCard::kStop, true}};
            card.onButton = [](int) { shots::StopRecording(); };
            m_island.SetCard(card);
        } else {
            m_island.RemoveCard(L"recording");
        }
        if (g_settings.inScreenshots == 1) {
            m_posing = false;
            ApplyAffinity();
            TakeKeys();
            m_glassCursor.SettingsChanged();
        }
    }
    void KeepPose(double now) {
        if (m_recorder && !IsWindow(m_recorder)) {
            SetRecording(nullptr);  // It ended without a word.
        }
        if (now >= m_snippingAt) {
            m_snippingAt = now + 0.3;
            // Its button takes one without any key.
            if (g_settings.inScreenshots == 1 && !m_fullscreen && windows::IsSnipping(GetForegroundWindow()) && windows::ClassOf(GetForegroundWindow()) != shots::kBarClass) {
                Pose();
            }
        }
        if (m_posing && now >= m_poseUntil) {
            m_posing = false;
            m_captureAt = now + 0.12;  // What's on the screen still has them.
            ApplyAffinity();
            if (m_glass) {
                m_glass->CaptureAnew();
            }
        } else if (m_posing && m_glass && m_glass->Capturing() && now - m_posedAt > 8) {
            m_glass->StopCapture();  // That picture is too old by now.
            InvalidateAll();
        }
    }

    // Something is asked for while a film or a game fills the screen: as with the menu
    // of Windows, it's shown over that. When it's closed, the film has the screen again.
    void ComeForward() {
        m_forwardUntil = Seconds() + 1;
        if (!m_fullscreen) {
            return;
        }
        const double from = Seconds();
        SetFullscreen(false);
        if (m_glass || StartGlass(from)) {
            // With what's really behind it from the first moment.
            for (int i = 0; i < 40 && m_canCapture && !m_glass->Capturing(); i++) {
                m_glass->Capture({m_screenRect});
                Sleep(4);
            }
        }
        m_lastTick = Seconds();
        Log(Format(L"Over a full screen, after %.0f ms", (m_lastTick - from) * 1000));
    }
    bool HasSomethingOpen() {
        if (m_popup.IsVisible() || m_overview.IsVisible() || m_switcher.IsActive()) {
            return true;
        }
        for (Panel* panel : Panels()) {
            if (panel->IsVisible()) {
                return true;
            }
        }
        return false;
    }
    void SetFullscreen(bool fullscreen) {
        m_fullscreen = fullscreen;
        m_fullscreenAt = Seconds();
        if (!fullscreen) {
            GameMode(false);
        }
        TakeKeys();
        // After a game everything starts anew, and the first pictures take a while. So they're
        // made before any of it is shown, and nothing is seen to stand still.
        m_appearAt = fullscreen ? 0 : Seconds();
        if (fullscreen) {
            m_side.Away();
            for (HWND window : {m_window, m_input, m_bar.Window()}) {
                ShowWindow(window, SW_HIDE);
            }
            CloseAll();
            ClosePreviews(0);
            m_pulls.Finish();
            m_banner.Later();
            m_podsCard.Close(false);
            m_airdrop.panel.Close(false);
            if (m_glass) {
                m_glass->StopCapture();
            }
        }
        ShowIsland();
        ShowMinis();
        InvalidateAll();
    }
    // Shows what SetFullscreen has hidden, as soon as it's drawn.
    void Appear() {
        const double took = Seconds() - m_appearAt;
        // With what's really behind it, but it isn't waited for that for long.
        if ((!m_canCapture || !m_glass->Capturing()) && took < (m_canCapture ? 0.5 : 0)) {
            return;
        }
        m_appearAt = 0;
        ShowWindow(m_window, SW_SHOWNOACTIVATE);
        ShowWindow(m_input, SW_SHOWNOACTIVATE);
        ShowWindow(m_bar.Window(), g_settings.menuBar ? SW_SHOWNOACTIVATE : SW_HIDE);
        ShowIsland();
        ShowMinis();
        m_lastTick = Seconds();
        m_moving = false;
        Log(Format(L"Back after %.0f ms", took * 1000));
    }

    void OpenSearch() {
        ComeForward();
        CloseAll(&m_search);
        m_search.Open(m_screenRect, m_frame.scale, m_bar.Target());
    }
    void CloseAll(const Panel* but = nullptr) {
        m_popup.Close(false);
        for (Panel* panel : Panels()) {
            if (panel != but) {
                panel->Close(false);
            }
        }
        ClosePreviews(0.5);
    }
    std::vector<Panel*> Panels() { return {&m_search, &m_center, &m_launchpad, &m_notes, &m_switcher, &m_gallery, &m_folder, &m_tray, &m_prompt, &m_quick, &m_bluetoothPanel}; }

    // Win+V: what was copied, in the search.
    void OpenClips() {
        ComeForward();
        CloseAll(&m_search);
        m_search.Open(m_screenRect, m_frame.scale, m_bar.Target(), SearchPanel::kClips);
    }

    // All windows on the main screen, from the top one down.
    std::vector<HWND> AllWindows(bool minimized) const {
        std::vector<HWND> all;
        EnumWindows(
            [](HWND window, LPARAM param) {
                if (IsAppWindow(window)) {
                    ((std::vector<HWND>*)param)->push_back(window);
                }
                return TRUE;
            },
            (LPARAM)&all);
        std::erase_if(all, [&](HWND window) { return IsOurs(window) || (!minimized && IsIconic(window)); });
        return all;
    }
    const DockItem* ItemWith(HWND window) const {
        for (auto& item : m_items) {
            if (std::find(item.app.windows.begin(), item.app.windows.end(), window) != item.app.windows.end()) {
                return &item;
            }
        }
        return nullptr;
    }

    void OpenOverview() {
        if (m_overview.IsVisible()) {
            m_overview.Close();
            return;
        }
        ComeForward();
        CloseAll();
        std::vector<Overview::One> all;
        for (HWND window : AllWindows(true)) {
            Overview::One one;
            one.window = window;
            const bool waits = IsIconic(window);  // From where it would be.
            if (MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) != m_monitor ||
                ((waits ? (one.place = m_pulls.PlaceOf(window), true) : false) && IsRectEmpty(&one.place)) ||
                (!waits && FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &one.place, sizeof(one.place))) && !GetWindowRect(window, &one.place))) {
                continue;
            }
            one.title = windows::Title(window);
            if (const DockItem* item = ItemWith(window)) {
                one.icon = item->app.icon;
            }
            all.push_back(std::move(one));
        }
        RECT free = m_screenRect;
        free.top += g_settings.menuBar ? m_bar.Height() : 0;
        CutDock(free, !g_settings.autoHide);
        if (m_overview.Open(std::move(all), m_screenRect, free, m_frame.scale, m_bar.Target())) {
            ApplyAffinity();
            RaiseShell();
        }
    }
    // The dock and the menu bar are above what covers the screen.
    void RaiseShell() {
        for (HWND window : {m_window, m_input, m_pulls.Minis(), m_badges.IsShown() ? m_badges.Window() : nullptr, g_settings.menuBar ? m_bar.Window() : nullptr}) {
            if (window) {
                SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
            }
        }
        if (g_settings.island) {
            m_island.Raise();
        }
    }

    // What Alt+Tab goes through.
    std::vector<Switcher::One> SwitchList() const {
        std::vector<Switcher::One> all;
        std::map<const DockItem*, size_t> seen;
        for (HWND window : AllWindows(true)) {
            const DockItem* item = ItemWith(window);
            if (g_settings.tabs == 1 && item) {
                if (const auto at = seen.find(item); at != seen.end()) {
                    all[at->second].windows.push_back(window);
                    continue;
                }
                seen[item] = all.size();
            }
            Switcher::One one;
            one.name = g_settings.tabs == 1 && item && !item->app.name.empty() ? item->app.name : windows::Title(window);
            one.icon = item ? item->app.icon : nullptr;
            one.windows = {window};
            all.push_back(std::move(one));
        }
        if (all.size() > 24) {
            all.resize(24);
        }
        return all;
    }
    void Tab(int step) {
        if (!step) {
            m_switcher.Cancel();
            return;
        }
        if (m_switcher.IsActive()) {
            m_switcher.Go(step, {}, m_screenRect, m_frame.scale);
            return;
        }
        if (m_overview.IsOpen()) {
            m_overview.Close();
        }
        ComeForward();
        CloseAll();
        m_switcher.Go(step, SwitchList(), m_screenRect, m_frame.scale);
    }

    // ---- Minimized windows ----

    // Where its picture is in the dock, or the icon of its app.
    bool PlaceInDock(HWND window, Box& goal) const {
        const DockItem* app = nullptr;
        size_t index = 0;
        for (size_t i = 0; i < m_items.size() && i < m_frame.layout.slots.size(); i++) {
            const DockItem& item = m_items[i];
            const bool mini = item.mini == window && !item.leaving;
            if (mini || (!app && std::find(item.app.windows.begin(), item.app.windows.end(), window) != item.app.windows.end())) {
                app = &item, index = i;
                if (mini) {
                    break;
                }
            }
        }
        if (!app) {
            return false;
        }
        const DockSlot& slot = m_frame.layout.slots[index];
        goal = app->mini ? m_frame.MiniBox(*app, slot) : m_frame.Real(Box{slot.left, m_frame.IconBottom() - slot.Width(), slot.right, m_frame.IconBottom()});
        for (float* x : {&goal.left, &goal.right}) {
            *x += m_origin.x;
        }
        for (float* y : {&goal.top, &goal.bottom}) {
            *y += m_origin.y;
        }
        return true;
    }
    void Minimized(HWND window) {
        if (m_fullscreen || !IsIconic(window) || !IsAppWindow(window)) {
            return;
        }
        if (std::erase(m_silent, window) || m_pulls.IsGoing(window)) {
            m_apps.Hurry();
            m_dirty = true;
            return;
        }
        if (!m_lastApps.empty() && !m_dragging) {
            Sync(m_lastApps);
            Animate(Seconds(), 0.0005f, false);  // Its place is needed at once.
        }
        const bool was = m_pulls.Moving() != nullptr;
        m_pulls.Start(window, false, m_screenRect);
        if (!was && m_pulls.Moving()) {
            ApplyAffinity();
        }
        m_apps.Hurry();
        m_dirty = true;
    }
    // Shows a window, also one from the dock.
    void ComeBack(HWND window) {
        if (IsIconic(window)) {
            if (m_sideOn) {
                Prepare(window);
            }
            const bool was = m_pulls.Moving() != nullptr;
            const bool pulled = m_pulls.Start(window, true, m_screenRect, [this, window] {
                windows::Activate(window);
                m_apps.Hurry();
            });
            if (!was && m_pulls.Moving()) {
                ApplyAffinity();
            }
            if (pulled) {
                return;
            }
        }
        windows::Activate(window);
        m_apps.Hurry();
    }

    // ---- Windows on the side ----

    // Looks at what's used now. Not more often than needed, as it goes through all windows.
    void LookAtSide(double now) {
        if (m_overview.IsVisible() || m_switcher.IsActive()) {
            return;
        }
        if (!g_settings.side) {
            if (m_sideOn) {
                BringAll();
                Log(L"The windows on the side are back");
            }
            return;
        }
        HWND front = GetForegroundWindow();
        front = front ? GetAncestor(front, GA_ROOTOWNER) : nullptr;
        if (now < m_sideAt && front == m_sideFront) {
            return;
        }
        if (!std::exchange(m_sideOn, true)) {
            m_spaceAt = now;
            m_spaceTries = 0;
        }
        m_sideAt = now + 0.35;
        m_sideFront = front;
        std::map<HWND, const std::wstring*> apps;
        for (const AppItem& app : m_lastApps) {
            for (HWND window : app.windows) {
                apps[window] = &app.key;
            }
        }
        // Ours for choosing a file belongs to the app that asked, and not to Files.
        if (HWND dialog = front ? (HWND)GetPropW(front, dialogs::kPicker) : nullptr) {
            front = dialogs::AskedBy(dialog, [&](HWND w) { return apps.contains(w); });
        }
        const RECT column = m_side.Column();
        m_sideCovered = false;
        std::vector<SideList::Seen> seen;
        for (HWND window : AllWindows(true)) {
            const auto app = apps.find(window);
            if (app == apps.end() || MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) != m_monitor) {
                continue;
            }
            const bool iconic = IsIconic(window);
            RECT r, both;
            if (!iconic && !m_sideList.IsSent(window) && (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))) || GetWindowRect(window, &r))) {
                if (IntersectRect(&both, &r, &column)) {
                    m_sideCovered |= fullscreen::Covers(window, m_screenRect) || !MoveAside(window, r, now);
                }
            }
            if (GetPropW(window, dialogs::kPicker)) {
                continue;  // It comes and goes with that app.
            }
            seen.push_back({window, *app->second, iconic, !iconic && fullscreen::Covers(window, m_screenRect)});
        }
        Rearrange(m_sideList.Look(seen, front));
    }
    void Rearrange(const SideList::Todo& todo) {
        // Those that come back start from where they are, before others take the place.
        for (HWND window : todo.bring) {
            Prepare(window);  // All of them, as where they'll be is needed below.
        }
        const HWND above = todo.front ? todo.front : todo.bring.empty() ? nullptr : todo.bring.back();
        RECT cover{};
        if (HWND front = above ? above : GetForegroundWindow(); front && !IsOurs(front)) {
            cover = IsIconic(front) || FAILED(DwmGetWindowAttribute(front, DWMWA_EXTENDED_FRAME_BOUNDS, &cover, sizeof(cover))) ? m_pulls.PlaceOf(front) : cover;
        }
        const bool was = m_pulls.Moving() != nullptr;
        for (size_t i = 0; i < todo.bring.size(); i++) {
            const HWND window = todo.bring[i];
            if (!todo.front && i + 1 == todo.bring.size()) {
                windows::MayComeToFront();
                ComeBack(window);
            } else {
                Return(window, todo.front);
            }
        }
        RECT free = m_screenRect;
        free.top += g_settings.menuBar ? m_bar.Height() : 0;
        CutDock(free, !g_settings.autoHide);
        m_side.Place(m_screenRect, free, m_frame.scale, m_frame.side == DockSide::kLeft);
        if (m_side.Sync(m_sideList)) {
            ApplyAffinity();
        }
        for (HWND window : todo.send) {
            RECT r, both;
            const LONG some = (LONG)(16 * m_frame.scale);
            // What will be covered stays until then, so that the desktop doesn't show for a moment.
            if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))) && (InflateRect(&r, -some, -some), IntersectRect(&both, &r, &cover)) && EqualRect(&both, &r)) {
                m_leaving.push_back({window, Seconds() + (todo.bring.empty() ? 0.05 : Pulls::Animated() ? 0.75 : 0.25)});
            } else {
                m_pulls.Before(window, m_screenRect);
                ShowWindowAsync(window, SW_SHOWMINNOACTIVE);
            }
        }
        if (!was && m_pulls.Moving()) {
            ApplyAffinity();
        }
        if (std::exchange(m_side.changed, false) && !m_lastApps.empty() && !m_dragging) {
            Sync(m_lastApps);  // What's there isn't in the dock too.
        }
        if (!todo.send.empty() || !todo.bring.empty()) {
            Log(Format(L"To the side: %d, back: %d, there now: %d", (int)todo.send.size(), (int)todo.bring.size(), (int)m_sideList.Side().size()));
            m_apps.Hurry();
            if (!m_lastApps.empty() && !m_dragging) {
                Sync(m_lastApps);
            }
        }
    }
    // Before one comes back: next to the strip and not under it, as moving it later is seen.
    void Prepare(HWND window) {
        WINDOWPLACEMENT p{};
        p.length = sizeof(p);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (!IsIconic(window) || !GetWindowPlacement(window, &p) || !GetMonitorInfoW(m_monitor, &mi)) {
            return;
        }
        if (p.flags & WPF_RESTORETOMAXIMIZED) {
            m_pulls.SetPlace(window, mi.rcWork);
            return;
        }
        const bool right = m_frame.side == DockSide::kLeft;
        const LONG room = (LONG)std::ceil(SideStrip::kColumn * m_frame.scale), from = m_screenRect.left + (right ? 0 : room), to = m_screenRect.right - (right ? room : 0);
        RECT was = m_pulls.PlaceOf(window);
        LONG by = right ? std::min(0L, to - was.right) : std::max(0L, from - was.left);
        by = was.right - was.left > to - from || m_movedAside.contains(window) ? 0 : by;
        if ((!by && !m_pulls.FromOtherSpace(window)) || IsRectEmpty(&was)) {
            return;
        }
        if (by) {
            m_movedAside[window] = {Seconds(), 1};
        }
        OffsetRect(&was, by, 0);
        if (m_pulls.WasSnapped(window)) {
            m_pulls.SetPlace(window, was);  // It's moved under its picture, and would come back unsnapped otherwise.
            return;
        }
        OffsetRect(&p.rcNormalPosition, by, 0);
        p.showCmd = SW_SHOWMINNOACTIVE;
        p.flags |= WPF_ASYNCWINDOWPLACEMENT;
        if (SetWindowPlacement(window, &p)) {
            m_pulls.SetPlace(window, was);
        }
    }
    void LetGo(double now) {
        for (size_t i = 0; i < m_leaving.size();) {
            const auto [window, at] = m_leaving[i];
            if (now < at) {
                i++;
                continue;
            }
            m_leaving.erase(m_leaving.begin() + i);
            if (IsWindow(window) && !IsIconic(window) && m_sideList.IsSent(window)) {
                m_silent.push_back(window);
                m_pulls.Keep(window);
                ShowWindowAsync(window, SW_SHOWMINNOACTIVE);
            }
        }
    }
    // Without the keyboard, behind another one or above all of them.
    void Return(HWND window, HWND front) {
        auto show = [window, front] {
            ShowWindowAsync(window, SW_SHOWNOACTIVATE);
            SetWindowPos(window, front && !(GetWindowLongW(front, GWL_EXSTYLE) & WS_EX_TOPMOST) ? front : HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
        };
        const bool was = m_pulls.Moving() != nullptr;
        if (!m_pulls.Start(window, true, m_screenRect, show)) {
            show();
        }
        if (!was && m_pulls.Moving()) {
            ApplyAffinity();
        }
    }
    // What's maximized gets smaller by the strip, so that both can be seen.
    int SideRoom() const { return m_sideOn && !g_film ? (int)std::ceil(SideStrip::kColumn * m_frame.scale) : 0; }
    // Returns whether it goes away from the strip. Each is only moved once, as it can be
    // put there on purpose too.
    bool MoveAside(HWND window, const RECT& seen, double now) {
        const bool right = m_frame.side == DockSide::kLeft, zoomed = IsZoomed(window);
        const LONG room = (LONG)std::ceil(SideStrip::kColumn * m_frame.scale), width = seen.right - seen.left;
        const LONG from = m_screenRect.left + (right ? 0 : room), to = m_screenRect.right - (right ? room : 0);
        RECT real;
        std::erase_if(m_movedAside, [](auto& one) { return !IsWindow(one.first); });
        auto [at, first] = m_movedAside.try_emplace(window, std::pair{now, 0});
        if (g_testDraw || GetAsyncKeyState(VK_LBUTTON) < 0 || !GetWindowRect(window, &real) || (!zoomed && at->second.second > 0) || at->second.second > 3) {
            return !first && now - at->second.first < 1;
        }
        if (!first && now - at->second.first < 0.6) {
            return true;
        }
        at->second = {now, at->second.second + 1};
        RECT want = real;
        if (zoomed || (width > to - from && (GetWindowLongW(window, GWL_STYLE) & WS_THICKFRAME))) {
            // Its borders outside of the screen stay there.
            right ? want.right += to - seen.right : want.left += from - seen.left;
            if (!zoomed) {
                right ? want.left += std::max(0L, m_screenRect.left - seen.left) : want.right += std::min(0L, m_screenRect.right - seen.right);
            }
        } else if (width <= to - from) {
            OffsetRect(&want, right ? to - seen.right : from - seen.left, 0);
        } else {
            return false;
        }
        SetWindowPos(window, nullptr, want.left, want.top, want.right - want.left, want.bottom - want.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
        return true;
    }
    void BringAll() {
        if (m_sideOn) {
            m_sideOn = false;
            m_sideSpace.Remove();
            m_spaceLookAt = Seconds() + 2;
            // Windows doesn't give the room back to all that are maximized by itself.
            const LONG room = (LONG)std::ceil(SideStrip::kColumn * m_frame.scale);
            for (auto& [window, moved] : m_movedAside) {
                RECT real, seen;
                if (IsWindow(window) && IsZoomed(window) && !IsIconic(window) && GetWindowRect(window, &real) && SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &seen, sizeof(seen))) &&
                    seen.left <= m_screenRect.left + room + 2 && seen.right >= m_screenRect.right - room - 2) {
                    real.left -= std::max(0L, seen.left - m_screenRect.left), real.right += std::max(0L, m_screenRect.right - seen.right);
                    SetWindowPos(window, nullptr, real.left, real.top, real.right - real.left, real.bottom - real.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
                }
            }
        }
        m_movedAside.clear();
        for (HWND window : m_sideList.Clear()) {
            ShowWindowAsync(window, SW_SHOWNOACTIVATE);
        }
        m_side.Hide();
        m_leaving.clear();
        m_sideOn = m_sideCovered = false;
        m_sideFront = nullptr;
        m_sideAt = 0;
        if (!m_lastApps.empty() && !m_quit) {
            Sync(m_lastApps);
        }
        m_apps.Hurry();
    }
    void OpenSideMenu(unsigned id, POINT at) {
        const std::vector<HWND> windows = m_sideList.Waiting(id);
        if (windows.empty()) {
            return;
        }
        MenuEntries entries;
        for (HWND window : windows) {
            entries.push_back(MenuBar::Entry(windows::Title(window), [this, id, window] {
                Rearrange(m_sideList.Choose(id));
                windows::Activate(window);
            }));
        }
        entries.push_back(MenuEntry::Line());
        if (m_sideList.Center()) {
            entries.push_back(MenuBar::Entry(T(L"Dołącz do okna na środku"), [this, id] { Rearrange(m_sideList.Join(id)); }));
        }
        if (m_sideList.IsMixed(id)) {
            entries.push_back(MenuBar::Entry(T(L"Rozdziel"), [this, id] { Rearrange(m_sideList.Split(id)); }));
        }
        entries.push_back(MenuBar::Entry(windows.size() > 1 ? T(L"Zamknij wszystkie okna") : T(L"Zamknij okno"), [windows] {
            for (HWND window : windows) {
                windows::Command(window, SC_CLOSE);
            }
        }));
        OpenPopup(std::move(entries), at, Popup::Below, m_frame.side == DockSide::kLeft ? Ui::Right : Ui::Left);
    }

    void ShowMinis() {
        std::vector<Pulls::Mini> minis;
        // What fills the screen has nothing on it.
        for (size_t i = 0; !m_fullscreen && !m_appearAt && i < m_items.size() && i < m_frame.layout.slots.size(); i++) {
            const DockItem& item = m_items[i];
            if (item.mini && IsWindow(item.mini)) {
                Box place = m_frame.MiniBox(item, m_frame.layout.slots[i]);
                place = {place.left + m_origin.x, place.top + m_origin.y, place.right + m_origin.x, place.bottom + m_origin.y};
                minis.push_back({item.mini, place, std::clamp(item.presence.x, 0.0f, 1.0f) * (item.pressed ? 0.7f : 1.0f)});
            }
        }
        const SIZE all = m_frame.Window();
        const RECT area{m_origin.x, m_origin.y, m_origin.x + all.cx, m_origin.y + all.cy};
        const bool was = m_pulls.Minis() != nullptr;
        m_pulls.SetMinis(minis, area);
        if (minis.empty() == m_badges.IsShown()) {
            if (minis.empty()) {
                m_badges.Hide();
            } else if (m_badges.Create(L"FurtherisBadges")) {
                m_badges.Show(area);
            }
            m_dirty = true;
            ApplyAffinity();
        } else if (!was && m_pulls.Minis()) {
            ApplyAffinity();
        }
        if (m_badges.IsShown() && !EqualRect(&m_badges.Area(), &area)) {
            m_badges.Show(area);
            m_dirty = true;
        }
    }

    // ---- The calendar, the weather and updates ----

    void LookAtCalendar(std::vector<schedule::Ring>& rings) {
        if (const long long changed = schedule::ChangedAt(events::Calendar::Path()); changed != m_calendarAt) {
            m_calendarAt = changed;
            m_calendar.Load();
        }
        const long long wall = schedule::WallNow();
        // Also what was due while the PC slept, but not for long.
        if (m_calendarWall && wall > m_calendarWall) {
            for (const events::Time& t : m_calendar.Alerts(std::max(m_calendarWall, wall - 900), wall)) {
                const long long minutes = (t.start - wall + 59) / 60;
                const std::wstring when = t.event->allDay ? T(L"Cały dzień") : cards::Hours(schedule::FromWall(t.start)) + (minutes > 0 && minutes < 120 ? L"  ·  " + Format(T(L"za %d min"), (int)minutes) : L"");
                rings.push_back({schedule::Ring::kEvent, t.event->id, t.event->title, when + (t.event->place.empty() ? L"" : L"  ·  " + t.event->place)});
                m_ringDay = t.start;
            }
        }
        m_calendarWall = wall;
    }
    void KeepWeather() {
        const bool wanted = (g_settings.weatherSign && g_settings.menuBar) || m_cards.Has(cards::kWeather);
        if (g_testDraw) {
            // The last one, if there is one, to look at.
            if (static bool once = false; !std::exchange(once, true)) {
                if (const weather::Report kept = weather::Kept()) {
                    m_weather.Pretend(kept);
                }
            }
        } else if (wanted) {
            m_weather.Start();
        } else {
            m_weather.Stop();
        }
        if (m_weather.Serial() != m_weatherSerial) {
            m_weatherSerial = m_weather.Serial();
            m_cards.data.weather = m_weather.Get();
            m_cards.data.weatherLooks++;
            m_bar.SetWeather(m_cards.data.weather);
        }
    }
    // On a thread. Says something when someone asked, or when there is one.
    void LookForUpdates(bool asked) {
        if (g_testDraw || m_updating.exchange(true)) {
            return;
        }
        std::thread([window = m_input, asked, &busy = m_updating] {
            auto* found = new updates::Release(updates::Latest());
            busy = false;
            if (!PostMessageW(window, kUpdate, asked, (LPARAM)found)) {
                delete found;
            }
        }).detach();
    }
    void FoundUpdate(const updates::Release& release, bool asked) {
        if (release && updates::IsNewer(release.version, kVersion)) {
            m_release = release;
            m_banner.Add({{schedule::Ring::kUpdate, 0, T(L"Nowa wersja Furtheris"), Format(T(L"%s zamiast %s"), release.version.c_str(), kVersion)}});
        } else if (asked) {
            m_banner.Add({{schedule::Ring::kNote, 0, T(L"Furtheris jest aktualny"), Format(T(L"Masz wersję %s"), kVersion)}});
        }
    }
    void Install() {
        if (m_updating.exchange(true)) {
            return;
        }
        m_banner.Add({{schedule::Ring::kNote, 0, T(L"Pobieram aktualizację"), T(L"Instalator otworzy się sam")}});
        std::thread([window = m_input, release = m_release, &busy = m_updating] {
            const std::wstring path = updates::Download(release, nullptr);
            busy = false;
            PostMessageW(window, kUpdate, 2, (LPARAM) new updates::Release{path});
        }).detach();
    }

    // Of the app that a window belongs to.
    std::shared_ptr<IconImage> IconOfWindow(HWND window) {
        if (const DockItem* item = ItemWith(window); item && item->app.icon) {
            return item->app.icon;
        }
        const std::wstring path = Frames::PathOf(window);
        for (auto& item : m_items) {
            if (item.app.icon && !path.empty() && item.app.key == path) {
                return item.app.icon;
            }
        }
        ComPtr<IShellItem> item;
        SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item));
        return item ? LoadIconOf(item.Get()) : nullptr;
    }
    // Of an app that isn't in the dock. Loaded on a thread, so there's none at first.
    std::shared_ptr<IconImage> IconOfFile(const std::wstring& path) {
        struct Loaded {
            std::mutex mutex;
            std::map<std::wstring, std::shared_ptr<IconImage>> all;
        };
        static const auto loaded = std::make_shared<Loaded>();
        std::lock_guard lock(loaded->mutex);
        const auto [at, isNew] = loaded->all.try_emplace(path);
        if (isNew && path.find(L'\\') != std::wstring::npos) {
            std::thread([path] {
                const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
                std::shared_ptr<IconImage> icon;
                {
                    ComPtr<IShellItem> item;
                    SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item));
                    icon = item ? LoadIconOf(item.Get()) : nullptr;
                }
                if (SUCCEEDED(com)) {
                    CoUninitialize();
                }
                std::lock_guard lock(loaded->mutex);
                loaded->all[path] = std::move(icon);
            }).detach();
        }
        return at->second;
    }

    // ---- What rings ----

    void Answered(const schedule::Ring& ring, bool again) {
        using Ring = schedule::Ring;
        if (ring.kind == Ring::kUpdate) {
            if (!again) {
                Install();
            }
        } else if (ring.kind == Ring::kEvent && again) {
            taskbar::Start(Format(L"--calendar %lld", m_ringDay));
        } else if (ring.kind == Ring::kTimer && again) {
            taskbar::Start(L"--clock 3");
        } else if (ring.kind == Ring::kAlarm && again) {
            m_ringer.clocks.AddTimer(9 * 60000, ring.title, schedule::Now());
            m_ringer.clocks.Save();
        } else if (ring.kind == Ring::kReminder) {
            if (auto* one = m_ringer.reminders.Find(ring.id)) {
                if (again) {
                    one->due = schedule::WallNow() + 600, one->rung = false;
                } else {
                    one->done = true, one->doneAt = schedule::WallNow();
                }
                m_ringer.reminders.Save();
            }
        }
    }
    // ---- What's on the island: notifications, and the voice channel ----

    void KeepNotes() {
        const bool on = g_settings.island && g_settings.islandNotes && m_island.IsShown() && m_glass && m_notes.CanRead();
        if (on != m_toastsHidden || Seconds() > m_toastsAt) {
            m_toastsAt = Seconds() + 1;  // Windows makes that window when it needs it the first time.
            m_toastsHidden = on;
            if (!g_testDraw && !g_film) {
                toast_window::Hide(on);
            }
        }
        std::vector<notifications::Note> news = m_notes.TakeNew();
        const long long now = notifications::Now();
        std::erase_if(news, [&](auto& note) { return now - note.time > 300000000LL; });  // Half a minute ago: Windows was busy, or asleep.
        // In "do not disturb" Windows says nothing either.
        if (on && !news.empty() && !m_notes.IsOpen() && focus::Now() != 1) {
            m_noteCards.Add(std::move(news));
        }
        m_noteCards.Look();
    }
    void KeepCall() {
        const bool on = g_settings.island && g_settings.islandCalls && !g_testDraw && !g_film;
        if (on != m_callsOn) {
            m_callsOn = on;
            on ? m_calls.Start() : m_calls.Stop();
        }
        ShowCall(m_calls.Get());
    }
    void ShowCall(const calls::Call& call) {
        const std::shared_ptr<IconImage> icon = call.path.empty() ? nullptr : IconOfFile(call.path);
        if (call == m_call && icon == m_callIcon) {
            return;
        }
        const bool ended = m_call.on && !call.on;
        const calls::Call before = std::exchange(m_call, call);
        m_callIcon = icon;
        IslandCard card;
        card.id = L"call", card.rank = IslandCard::kCall;
        card.picture = icon;
        if (call.on) {
            card.title = call.channel.empty() ? T(L"Kanał głosowy") : call.channel;
            card.text = L"Discord", card.since = call.since;
            card.seconds = 5, card.shrinks = true;
            card.buttons.push_back({T(L"Wróć")});
            if (call.muted >= 0) {
                card.buttons.push_back({L"", false, call.muted ? IslandCard::kMicrophoneOff : IslandCard::kMicrophone});
            }
            card.onButton = [this](int button) {
                if (button == 0) {
                    BackToCall(m_call);
                } else {
                    m_calls.ToggleMute();
                    ShowCall(m_calls.Get());
                }
            };
        } else if (ended && !before.channel.empty()) {
            card.title = before.channel, card.text = T(L"Rozmowa zakończona");
            card.seconds = 8;
            card.buttons.push_back({T(L"Dołącz")});
            card.onClose = [] {};
            card.onButton = [this, before](int) {
                m_island.RemoveCard(L"call");
                BackToCall(before);
                m_calls.Join(before);
            };
        } else {
            m_island.RemoveCard(card.id);
            return;
        }
        m_island.SetCard(std::move(card));
    }
    void BackToCall(const calls::Call& call) {
        if (call.window && IsWindowVisible(call.window)) {
            ComeBack(call.window);
        } else if (!call.path.empty()) {
            // It's only an icon in the corner. Started once more, it shows its window.
            AllowSetForegroundWindow(ASFW_ANY);
            away::Do([path = squirrel::Newest(call.path)] { ShellExecuteW(nullptr, nullptr, path.c_str(), nullptr, nullptr, SW_SHOWNORMAL); });
        }
    }

    void Ringing() {
        std::vector<schedule::Ring> rings = m_ringer.Look();
        m_ringer.SaveChanges();
        LookAtCalendar(rings);
        const bool alone = m_fullscreen && fullscreen::IsExclusive();
        if (alone && std::any_of(rings.begin(), rings.end(), [](const schedule::Ring& ring) { return ring.kind < schedule::Ring::kNote; })) {
            chime::Play(chime::kBell);  // Nothing can be on top of such a game, so it's shown afterwards.
        }
        if (!rings.empty()) {
            m_banner.Add(std::move(rings));
        }
        if (!alone) {
            m_banner.Look(m_screenRect, (float)m_screenRect.top + (g_settings.menuBar && !m_fullscreen ? m_bar.Height() : 0) + 9 * m_frame.scale, m_frame.scale, m_fullscreen);
        }
    }

    // ---- Bluetooth and AirPods ----

    void OpenBluetooth(POINT at) {
        if (m_bluetoothPanel.IsOpen()) {
            m_bluetoothPanel.Close();
            return;
        }
        CloseAll();
        m_bluetoothPanel.Open((float)at.x, (float)at.y, m_screenRect, m_frame.scale, m_bar.Target());
    }
    void OpenPodsCard(const bluetooth::Device* device = nullptr) {
        const float top = (float)m_screenRect.top + (g_settings.menuBar ? m_bar.Height() : 0) + (m_banner.IsOpen() ? 111 : 9) * m_frame.scale;  // Below an alarm.
        m_podsCardAt = Seconds();
        device ? m_podsCard.OpenFor(*device, m_screenRect, top, m_frame.scale) : m_podsCard.Open(m_screenRect, top, m_frame.scale);
    }
    void LookAtBluetooth(double now) {
        m_bluetooth.Rest(g_asleep || m_fullscreen);
        const unsigned serial = m_bluetooth.Serial();
        if (serial == m_bluetoothSerial) {
            return;
        }
        m_bluetoothSerial = serial;
        const bluetooth::State state = m_bluetooth.Get();
        m_bar.SetBluetooth(state.radio);
        const bool there = !m_fullscreen && !g_asleep;
        const bool opened = m_bluetooth.TakeOpened(), refused = !state.pods.mine && m_podsCard.refused.count(state.pods.model);
        if (opened) {
            Log(Format(L"AirPods opened: seen %d, wanted %d, there already %d, refused %d", there, g_settings.airpods, m_podsCard.IsOpen(), refused));
        }
        if (opened && there && g_settings.airpods && !m_podsCard.IsOpen() && !refused) {
            OpenPodsCard();
        } else if (m_podsWereOpen && !state.pods.open) {
            m_podsCard.LeaveSoon();
        }
        m_podsWereOpen = state.pods.open;

        // Those that were there from the start are no news.
        const bluetooth::Device* known = state.Pods();
        for (const bluetooth::Device& d : state.devices) {
            if (!d.IsPods()) {
                continue;
            }
            const bool news = d.connected ? m_podsOn.insert(d.address).second : (m_podsOn.erase(d.address), false);
            if (news && m_podsKnown && there) {
                m_podsNew = d.address, m_podsNewAt = now, m_podsRing = -2;
                // Some connect so fast after the case was opened that it's never heard.
                if (g_settings.airpods && airpods::HasCase(airpods::ShapeOf(d.product, d.name)) && !m_podsCard.IsOpen() && !m_bluetoothPanel.IsOpen() && now - m_podsCardAt > 10) {
                    Log(L"AirPods connected: the card");
                    OpenPodsCard(&d);
                }
            }
            // How full they are is sometimes only heard a moment later.
            const int percent = known && known->address == d.address ? state.pods.Lowest() : d.battery;
            if (d.connected && d.address == m_podsNew && now - m_podsNewAt < 3.5 && percent != m_podsRing && there) {
                m_podsRing = percent;
                m_island.SetCard(airpods::ConnectedCard(d.name, airpods::ShapeOf(d.product, d.name), percent, m_frame.scale));
            } else if (!d.connected && d.address == m_podsNew) {
                m_podsNew = 0;
                m_island.RemoveCard(L"airpods");
            }
        }
        m_podsKnown |= state.radio >= 0;
    }

    // ---- A quick look at what's chosen on the desktop ----

    void LookAtDesktop() {
        // Asks the desktop's own window which file is chosen.
        ComPtr<IShellWindows> all;
        ComPtr<IDispatch> found;
        ComPtr<IServiceProvider> services;
        ComPtr<IShellBrowser> browser;
        ComPtr<IShellView> view;
        ComPtr<IFolderView2> folder;
        ComPtr<IShellItemArray> chosen;
        ComPtr<IShellItem> item;
        VARIANT where{}, empty{};
        where.vt = VT_I4, where.lVal = CSIDL_DESKTOP;
        long window = 0;
        DWORD count = 0;
        PWSTR path = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&all))) &&
            all->FindWindowSW(&where, &empty, SWC_DESKTOP, &window, SWFO_NEEDDISPATCH, &found) == S_OK && SUCCEEDED(found.As(&services)) &&
            SUCCEEDED(services->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&browser))) && SUCCEEDED(browser->QueryActiveShellView(&view)) && SUCCEEDED(view.As(&folder)) &&
            SUCCEEDED(folder->GetSelection(FALSE, &chosen)) && chosen && SUCCEEDED(chosen->GetCount(&count)) && count > 0 && SUCCEEDED(chosen->GetItemAt(0, &item)) &&
            SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
            taskbar::Start(L"--look \"" + std::wstring(path) + L"\"");
        }
        CoTaskMemFree(path);
    }

    // ---- Corners of the screen ----

    void Do(int action) {
        if (action != hot_corners::kNothing) {
            windows::MayComeToFront();
        }
        switch (action) {
            case hot_corners::kOverview:
                OpenOverview();
                break;
            case hot_corners::kSide:
                ToggleSide();
                break;
            case hot_corners::kDesktop:
                windows::Keys({VK_LWIN, 'D'});
                break;
            case hot_corners::kApps:
                OpenApps();
                break;
            case hot_corners::kNotes:
                OpenNotes();
                break;
            case hot_corners::kSearch:
                OpenSearch();
                break;
            case hot_corners::kControls:
                OpenControls({m_screenRect.right - (LONG)(12 * m_frame.scale), m_screenRect.top + (g_settings.menuBar ? m_bar.Height() : 0)});
                break;
            case hot_corners::kLock:
                LockWorkStation();
                break;
            case hot_corners::kScreenOff:
                PostMessageW(m_input, WM_SYSCOMMAND, SC_MONITORPOWER, 2);
                break;
        }
    }
    void ToggleSide() {
        g_settings.side = !g_settings.side;
        g_settings.Save();
        m_was.side = g_settings.side;
        m_settingsWindow.Refresh();
    }
    void OpenControls(POINT at) {
        m_controlsAt = at;
        CloseAll(&m_center);
        m_center.Open((float)at.x, (float)at.y, m_screenRect, m_frame.scale, m_monitor, m_bar.Target());
    }

    // Where the control center is, or below the menu bar.
    void OpenQuick(quick::Page page, POINT at) {
        CloseAll(&m_quick);
        m_quick.Open(page, (float)at.x, (float)at.y, m_screenRect, m_frame.scale, m_monitor, m_bar.Target());
    }

    void OpenApps() {
        ComeForward();
        CloseAll(&m_launchpad);
        m_launchpad.Open(m_screenRect, g_settings.autoHide || g_settings.dockSide ? 0 : m_frame.metrics.icon + 2 * m_frame.metrics.pad + 20 * m_frame.scale, m_frame.scale, m_bar.Target());
    }
    void OpenNotes() {
        if (!g_settings.notifications) {
            windows::Keys({VK_LWIN, 'N'});
            return;
        }
        ComeForward();
        CloseAll(&m_notes);
        const float top = (float)m_screenRect.top + (g_settings.menuBar ? m_bar.Height() : 0) + 9 * m_frame.scale;
        m_notes.Open(m_screenRect, top, 14 * m_frame.scale, m_frame.scale, m_bar.Target());
    }
    // What the folder of apps calls it, or one of ours.
    void LaunchId(const std::wstring& id) {
        if (id == own::kShell) {
            m_settingsWindow.Show();
        } else if (id == own::kAll) {
            OpenApps();
        } else if (const std::wstring command = own::Command(id); !command.empty()) {
            taskbar::Start(command);
        } else if (!g_testDraw) {
            windows::Open((L"shell:AppsFolder\\" + id).c_str());
        }
    }
    static std::wstring KeyOfApp(const std::wstring& launch, const std::wstring& id) {
        ComPtr<IShellItem2> shell;
        PWSTR path = nullptr;
        std::wstring key = Lower(id);
        if (SUCCEEDED(SHCreateItemFromParsingName(launch.c_str(), nullptr, IID_PPV_ARGS(&shell))) && SUCCEEDED(shell->GetString(PKEY_Link_TargetParsingPath, &path)) && path && path[0] && path[1] == L':') {
            key = Lower(path);
        }
        CoTaskMemFree(path);
        return key;
    }
    // An app in the menu bar: its window, or a new one.
    void OpenPin(const tray::Icon& icon, bool right, POINT at) {
        DockItem* item = nullptr;
        for (auto& one : m_items) {
            if (!one.mini && !one.separator && !one.leaving && (one.app.key == icon.key || Lower(one.app.name) == Lower(icon.tip))) {
                item = &one;
                break;
            }
        }
        DockItem alone;
        alone.app.key = icon.key, alone.app.launch = icon.launch, alone.app.name = icon.tip;
        if (!right) {
            item ? Click(*item, false) : Launch(alone);
            return;
        }
        MenuEntries entries;
        const std::vector<HWND> windows = item ? item->app.windows : std::vector<HWND>{};
        for (size_t i = 0; i < windows.size() && i < 8; i++) {
            entries.push_back(MenuBar::Entry(windows::Title(windows[i]), [this, window = windows[i]] { ComeBack(window); }));
        }
        if (!windows.empty()) {
            entries.push_back(MenuEntry::Line());
        }
        entries.push_back(MenuBar::Entry(windows.empty() ? T(L"Otwórz") : T(L"Nowe okno"), [this, alone]() mutable { Launch(alone); }));
        entries.push_back(MenuBar::Entry(T(L"Usuń z górnego paska"), [this, icon] {
            m_pins.ToggleApp(icon);
            ShowPins(true);
        }));
        OpenPopup(std::move(entries), at, Popup::Below, Ui::Left);
    }
    void Pin(const app_list::App& app) {
        AppItem item;
        // By its path if it has one, like its windows are recognized.
        item.launch = app.ours ? app.id : L"shell:AppsFolder\\" + app.id;
        item.key = app.ours ? Lower(app.id) : KeyOfApp(item.launch, app.id);
        item.name = app.name, item.icon = app.icon, item.pinned = true;
        std::vector<AppItem> pinned;
        for (auto& one : m_items) {
            if (one.app.key == item.key) {
                SetPinned(item.key, true);
                return;
            }
            if (one.app.pinned && !one.app.trash && !one.separator) {
                pinned.push_back(one.app);
            }
        }
        pinned.push_back(std::move(item));
        m_apps.SetPinned(std::move(pinned));
    }
    // A game gets Alt+Space itself. Over a film it still opens the search.
    bool IsGame(HWND filling) const { return filling && !IsOurs(filling) && (fullscreen::IsExclusive() || !fullscreen::IsBrowser(windows::ClassOf(filling))); }
    void SetSearchKey() {
        UnregisterHotKey(m_input, 2);
        m_settingsWindow.searchTaken = g_settings.search && !m_inGame && !RegisterHotKey(m_input, 2, MOD_ALT | MOD_NOREPEAT, VK_SPACE);
        if (m_settingsWindow.searchTaken) {
            Log(L"Alt+Space is taken by another app");
        }
    }
    void SetShortcuts() {
        SetSearchKey();
        for (auto [id, with, key, on] : {std::tuple{3, MOD_WIN, WinKeys::kStart, g_settings.launchpad}, {4, MOD_WIN, WinKeys::kNotes, g_settings.notifications}, {5, MOD_WIN, WinKeys::kClips, g_settings.clips},
                                         {6, MOD_WIN, WinKeys::kWindows, g_settings.overview}, {7, MOD_ALT, WinKeys::kChosen, g_settings.tabs != 0}, {8, MOD_ALT | MOD_SHIFT, WinKeys::kChosen, g_settings.tabs != 0}, {9, 0, WinKeys::kLook, g_settings.ownApps}, {10, MOD_WIN, WinKeys::kWidgets, g_settings.gallery}}) {
            UnregisterHotKey(m_input, id);
            if (on && !RegisterHotKey(m_input, id, with | MOD_NOREPEAT, key)) {
                Log(Format(L"A shortcut of the Windows key can't be used: %d, error %u", id, GetLastError()));
            }
        }
        TakeKeys();
        if (g_settings.clips != m_clips.IsOn()) {
            g_settings.clips ? m_clips.Start(m_input) : m_clips.Stop();
        }
    }
    void TakeKeys() {
        const Settings& s = g_settings;
        // A game that has the screen for itself gets all but the Windows key as usual.
        const bool desktop = !m_fullscreen, shared = desktop || !m_alone;
        m_keys.Set({.files = s.files, .system = s.system, .start = s.launchpad, .notes = s.notifications && shared, .clips = s.clips && shared, .windows = s.overview && shared,
                    .tabs = s.tabs && shared, .look = s.ownApps && desktop, .widgets = s.gallery && shared, .shots = s.shots && shared, .pose = SeenByOthers() == 1 && desktop && !g_testDraw, .shell = m_input});
    }

    void InvalidateAll() {
        m_dirty = true;
        m_island.Invalidate();
        m_bar.Invalidate();
        m_popup.Invalidate();
        for (Panel* panel : Panels()) {
            panel->Repaint();
        }
        m_settingsWindow.Invalidate();
    }

    void SettingsChanged() {
        const Settings& s = g_settings;
        s.Apply();
        if (s.inScreenshots != m_was.inScreenshots) {
            m_posing = false;
            ApplyAffinity();
            SetShortcuts();
            s.Save();
            m_glassCursor.SettingsChanged();
        }
        if (s.menuBar != m_was.menuBar) {
            ShowWindow(m_bar.Window(), s.menuBar && !m_fullscreen && !m_appearAt ? SW_SHOWNOACTIVATE : SW_HIDE);
            m_bar.Repaint();
        }
        if (s.dockSide != m_was.dockSide) {
            m_placeAgain = true;
        }
        if (s.islandShape != m_was.islandShape) {
            m_island.Place(m_screenRect, m_frame.scale);
        }
        if (s.island != m_was.island) {
            ShowIsland();
        }
        if (s.hideTaskbar != m_was.hideTaskbar) {
            m_watcherTries = 0;
        }
        if (s.hideTaskbar != m_was.hideTaskbar && m_canHideTaskbar) {
            if (s.hideTaskbar) {
                taskbar::Hide(true);
            } else {
                taskbar::Restore();
            }
        }
        if (s.wallpaper != m_was.wallpaper) {
            setup::Wallpaper(s.wallpaper);
        }
        if (s.frames != m_was.frames) {
            m_frames.everywhere = s.frames;
            m_frames.Refresh();
        }
        if (s.ownBars != m_was.ownBars) {
            m_frames.corners = s.ownBars;
            m_frames.Refresh();
        }
        if (s.ownApps != m_was.ownApps || s.clips != m_was.clips || s.overview != m_was.overview || (s.tabs != 0) != (m_was.tabs != 0) || s.launchpad != m_was.launchpad || s.notifications != m_was.notifications || s.search != m_was.search || s.files != m_was.files || s.system != m_was.system || s.shots != m_was.shots) {
            SetShortcuts();
        }
        if (s.cursorStyle != m_was.cursorStyle || s.cursorSize != m_was.cursorSize || s.cursorBlur != m_was.cursorBlur) {
            s.Save();
            m_glassCursor.SettingsChanged();
        }
        if (s.language != m_was.language) {
            m_bar.Relabel();
        }
        if (s.theme != m_was.theme || s.accent != m_was.accent || s.refraction != m_was.refraction || s.language != m_was.language || s.iconStyle != m_was.iconStyle || s.iconDark != m_was.iconDark || s.iconTint != m_was.iconTint) {
            m_frames.Repaint();
            for (const own::App& app : own::All()) {
                for (HWND w = nullptr; app.windowClass[0] && (w = FindWindowExW(nullptr, w, app.windowClass, nullptr));) {
                    s.Save();
                    PostMessageW(w, kSettingsChanged, 0, 0);  // WM_SETTINGCHANGE can only be sent, not posted.
                }
            }
        }
        if (s.minis != m_was.minis && !m_lastApps.empty()) {
            Sync(m_lastApps);
        }
        m_was = s;
        Measure();
        m_bar.Repaint();
        InvalidateAll();
        // Not for every step of a slider, as it moves maximized windows.
        m_spaceAt = Seconds() + 0.5;
    }

    int DockSpace() const {
        const DockMetrics& m = m_frame.metrics;
        return g_settings.autoHide ? 0 : (int)std::ceil(m.icon + 2 * m.pad + 4 * m_frame.Unit() + 14 * m_frame.scale);
    }
    void UpdateSpace() {
        const bool bar = g_settings.menuBar;
        m_topSpace.Set(m_bar.Window(), ABE_TOP, m_screenRect, bar ? m_bar.Height() : 0);
        const int below = bar ? m_screenRect.top + m_bar.Height() : INT_MIN;
        if (below != m_frames.top) {
            m_frames.top = below;
            if (bar && !m_fullscreen) {
                windows::PushBelow(m_screenRect, below);
            }
        }
        m_bottomSpace.Set(m_input, m_frame.side == DockSide::kBottom ? ABE_BOTTOM : m_frame.side == DockSide::kLeft ? ABE_LEFT : ABE_RIGHT, m_screenRect, DockSpace());
        m_sideSpace.Set(m_room, m_frame.side == DockSide::kLeft ? ABE_RIGHT : ABE_LEFT, m_screenRect, SideRoom());
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(m_monitor, &mi)) {
            Log(Format(L"Free area: %d-%d of %d-%d, from %d to %d", mi.rcWork.top, mi.rcWork.bottom, m_screenRect.top, m_screenRect.bottom, mi.rcWork.left, mi.rcWork.right));
        }
        m_spaceLookAt = Seconds() + 2;
    }

    // File Explorer gives the space, and doesn't while it's busy. Without it,
    // maximized windows would go under the menu bar.
    void LookAtSpace() {
        m_spaceLookAt = 0;
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (m_fullscreen || !g_settings.menuBar || !GetMonitorInfoW(m_monitor, &mi)) {
            m_spaceTries = 0;
            return;
        }
        RECT free = m_screenRect;
        const int dock = DockSpace();
        free.top += m_bar.Height();
        m_frame.side == DockSide::kBottom ? free.bottom -= dock : m_frame.side == DockSide::kLeft ? free.left += dock : free.right -= dock;
        (m_frame.side == DockSide::kLeft ? free.right : free.left) += m_frame.side == DockSide::kLeft ? -SideRoom() : SideRoom();
        if (mi.rcWork.top >= free.top && mi.rcWork.bottom <= free.bottom && mi.rcWork.left >= free.left && mi.rcWork.right <= free.right) {
            m_spaceTries = 0;
            if (m_spaceTaken) {
                m_spaceLookAt = Seconds() + 15;  // It may be forgotten again.
            }
            return;
        }
        if (m_spaceTries >= 8 && Seconds() < m_takeAt) {
            return;  // Something else wants it otherwise. It isn't fought over all the time.
        }
        if (m_trayHost.IsOn()) {
            // While there's a second taskbar, Explorer gives no space to anyone.
            m_trayHost.Stop();
            m_trayTryAt = Seconds() + 8;
            m_trayLast = m_trayTryAt + 25;
        }
        if (++m_spaceTries <= 8) {
            const RECT& top = m_topSpace.Where();
            Log(Format(L"No space yet: %d-%d, try %d, asked for %d-%d", mi.rcWork.top, mi.rcWork.bottom, m_spaceTries, top.top, top.bottom));
            m_topSpace.Remove();
            m_bottomSpace.Remove();
            m_sideSpace.Remove();
            UpdateSpace();
        } else {
            m_spaceLookAt = Seconds() + 15;
        }
        // After a restart, Explorer sometimes says yes and does nothing.
        if (m_spaceTries >= 4 && g_settings.hideTaskbar && m_monitor == MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY)) {
            if (SystemParametersInfoW(SPI_SETWORKAREA, 0, &free, SPIF_SENDCHANGE)) {
                m_spaceTaken = true;
                m_takeAt = Seconds() + (5 << std::clamp(m_spaceTries - 6, 0, 7));
                Log(Format(L"Taken without asking: %d-%d", free.top, free.bottom));
            }
        }
    }

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
        }
        auto* self = (Shell*)GetWindowLongPtrW(window, GWLP_USERDATA);
        return self ? self->OnMessage(window, message, wParam, lParam)
                    : DefWindowProcW(window, message, wParam, lParam);
    }

    LRESULT OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == m_taskbarCreated && m_taskbarCreated) {
            if (GetTickCount64() - m_trayHost.asked < 3000) {
                return 0;  // It was us who asked.
            }
            // Explorer was restarted, and doesn't know about us anymore.
            m_slowAt = 0;
            m_topSpace.Forget();
            m_bottomSpace.Forget();
            m_sideSpace.Forget();
            m_spaceAt = Seconds() + 1.5;
            m_trayTryAt = Seconds() + 6;  // After it has given the space.
            return 0;
        }
        if (message == shots::RecordingMessage() && message) {
            if (wParam || (HWND)lParam == m_recorder) {
                SetRecording(wParam ? (HWND)lParam : nullptr);
            }
            return 0;
        }
        switch (message) {
            case WM_DISPLAYCHANGE:
            case WM_DPICHANGED:
                m_placeAgain = true;
                return 0;
            case WM_SETTINGCHANGE:
                if (wParam == SPI_SETDESKWALLPAPER) {
                    m_wallpaperAt = 0;
                }
                g_settings.Apply();
                m_frames.Repaint();
                m_bar.Repaint();
                InvalidateAll();
                return 0;
            case WM_WTSSESSION_CHANGE:
                if (wParam == WTS_SESSION_LOCK || wParam == WTS_CONSOLE_DISCONNECT) {
                    Asleep(m_screenOff, true);
                } else if (wParam == WTS_SESSION_UNLOCK || wParam == WTS_CONSOLE_CONNECT) {
                    Asleep(m_screenOff, false);
                }
                return 0;
            case WM_DEVICECHANGE:
                m_bluetooth.Changed();
                return TRUE;
            case WM_POWERBROADCAST:
                if (const auto* news = (const POWERBROADCAST_SETTING*)lParam; wParam == PBT_POWERSETTINGCHANGE && news && news->DataLength >= sizeof(DWORD)) {
                    DWORD state = 1;  // 0 for off, 2 for dimmed.
                    memcpy(&state, news->Data, sizeof(state));
                    Asleep(state == 0, m_lockedAway);
                }
                return TRUE;
            case WinKeys::kPose:
                Pose();
                return 0;
            case WinKeys::kTab:
                Tab((int)wParam);
                return 0;
            case kMinimized:
                Minimized((HWND)wParam);
                return 0;
            case WM_CLIPBOARDUPDATE:
                m_clips.Look();
                m_search.ClipsChanged();
                return 0;
            case WM_APP + 30:
                m_settingsWindow.Show((int)wParam);
                return 0;
            case WM_COPYDATA:
                if (const auto* data = (const COPYDATASTRUCT*)lParam; data && data->dwData == airdrop::kOpenFiles) {
                    ReplyMessage(TRUE);
                    CloseAll();
                    m_airdrop.Open(airdrop::PathsOf(*data), m_screenRect, m_frame.scale, m_bar.Target());
                    return TRUE;
                }
                break;
            case WM_APP + 32:
                m_weather.Refresh();  // Another place was chosen in our app.
                return 0;
            case WM_APP + 31:
                // Our settings of Windows have changed the file.
                g_settings.Load();
                SettingsChanged();
                m_settingsWindow.Refresh();
                return 0;
            case WM_APP + 20:
                if (wParam == ABN_POSCHANGED) {
                    m_spaceAt = Seconds() + 0.6;
                }
                return 0;
            case WM_MOUSEACTIVATE:
                return MA_NOACTIVATE;
            case WM_HOTKEY:
                if (wParam == 1) {
                    Log(L"Quit with the keys");
                    m_quit = true;
                } else if (wParam == 2) {
                    if (!IsGame(Filling())) {  // One may have just started.
                        OpenSearch();
                    }
                } else if (wParam == 3) {
                    OpenApps();
                } else if (wParam == 4) {
                    OpenNotes();
                } else if (wParam == 5) {
                    OpenClips();
                } else if (wParam == 6) {
                    OpenOverview();
                } else if (wParam == 7 || wParam == 8) {
                    m_switcher.Commit();
                } else if (wParam == 9) {
                    LookAtDesktop();
                } else if (wParam == 10) {
                    m_gallery.IsOpen() ? m_gallery.Close() : OpenGallery();
                }
                return 0;
            case kUpdate: {
                const std::unique_ptr<updates::Release> found((updates::Release*)lParam);
                if (wParam < 2) {
                    FoundUpdate(*found, wParam == 1);
                } else if (found->version.empty()) {
                    m_banner.Add({{schedule::Ring::kNote, 0, T(L"Nie udało się pobrać"), T(L"Spróbuj jeszcze raz później")}});
                } else {
                    // The new program asks, and takes the place of this one.
                    away::Open(found->version);
                }
                return 0;
            }
            case kPicked: {
                // A file that was chosen for a widget.
                const std::unique_ptr<std::wstring> path((std::wstring*)lParam);
                for (auto& card : m_cards.All()) {
                    if (card->id == (int)wParam) {
                        card->own.config = *path;
                        card->shown.clear(), card->changed = -1, card->lookAt = 0;
                        m_cards.Save();
                    }
                }
                return 0;
            }
            case WM_LBUTTONDOWN:
                if (m_overview.IsOpen()) {
                    m_overview.Close();
                }
                m_popup.Close();
                m_appsWereOpen = m_launchpad.IsOpen();
                m_folderWasOpen = m_folder.IsOpen() ? m_folder.Path() : L"";
                for (Panel* panel : Panels()) {
                    panel->Close();
                }
                m_down = m_hovered;
                GetCursorPos(&m_downAt);
                SetCapture(window);
                return 0;
            case WM_LBUTTONUP: {
                // Letting go of the mouse clears these.
                const int pressed = m_down;
                const bool dragged = m_dragging;
                if (dragged) {
                    Drop();
                }
                ReleaseCapture();
                if (!dragged && pressed >= 0 && pressed == m_hovered && pressed < (int)m_items.size()) {
                    Click(m_items[pressed], (wParam & MK_SHIFT) != 0);
                }
                return 0;
            }
            case WM_MBUTTONUP:
                if (m_hovered >= 0 && m_items[m_hovered].mini) {
                    windows::Command(m_items[m_hovered].mini, SC_CLOSE);
                } else if (m_hovered >= 0 && m_items[m_hovered].folder) {
                    OpenFile(m_items[m_hovered].app.launch, true);
                } else if (m_hovered >= 0 && !m_items[m_hovered].app.trash) {
                    Launch(m_items[m_hovered]);
                }
                return 0;
            case WM_CAPTURECHANGED:
                m_down = -1;
                m_dragging = false;
                m_dirty = true;
                return 0;
            case WM_RBUTTONUP:
                OpenDockMenu();
                return 0;
            case WM_MOUSEWHEEL:
                CycleWindows(GET_WHEEL_DELTA_WPARAM(wParam) < 0);
                return 0;
            case WM_TIMER:
                // Windows moves one of our windows, in a loop of its own.
                Tick();
                return 0;
            case WM_SYSCOMMAND:
                if ((wParam & 0xFFF0) == SC_CLOSE) {
                    return 0;  // Alt+F4 isn't meant for the whole desktop.
                }
                break;
            case WM_CLOSE:
            case WM_ENDSESSION:
                if (message == WM_CLOSE || wParam) {
                    Log(message == WM_CLOSE ? L"Quit, as another program asked" : L"Quit, as Windows ends");
                    m_quit = true;
                    if (message == WM_ENDSESSION) {
                        taskbar::RestoreAll();
                    }
                }
                return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    // ---- More than one monitor ----

    // Where the dock and the menu bar are: the main one, until the mouse is pushed
    // against the edge of another one.
    HMONITOR HomeMonitor() {
        const HMONITOR main = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
        if (m_home.empty() || !g_settings.followScreen) {
            m_home.clear();
            return main;
        }
        struct Search {
            const std::wstring& name;
            HMONITOR found;
        } search{m_home, nullptr};
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, RECT*, LPARAM param) {
            auto& search = *(Search*)param;
            MONITORINFOEXW info{};
            info.cbSize = sizeof(info);
            if (GetMonitorInfoW(monitor, &info) && search.name == info.szDevice) {
                search.found = monitor;
            }
            return TRUE;
        }, (LPARAM)&search);
        if (!search.found) {
            m_home.clear();  // It was unplugged.
        }
        return search.found ? search.found : main;
    }
    void LookAtMonitors(POINT cursor, double now) {
        if (!g_settings.followScreen || GetSystemMetrics(SM_CMONITORS) < 2 || PtInRect(&m_screenRect, cursor) || GetAsyncKeyState(VK_LBUTTON) < 0) {
            m_pushedAt = 0;
            return;
        }
        MONITORINFOEXW info{};
        info.cbSize = sizeof(info);
        const HMONITOR there = MonitorFromPoint(cursor, MONITOR_DEFAULTTONULL);
        if (!there || !GetMonitorInfoW(there, &info)) {
            return;
        }
        const RECT& r = info.rcMonitor;
        const bool pushed = g_settings.dockSide == 0 ? cursor.y >= r.bottom - 2 : g_settings.dockSide == 1 ? cursor.x <= r.left + 1 : cursor.x >= r.right - 2;
        if (!pushed) {
            m_pushedAt = 0;
        } else if (!m_pushedAt) {
            m_pushedAt = now;
        } else if (now - m_pushedAt > 0.35) {
            m_pushedAt = 0;
            m_home = info.szDevice;
            CloseAll();
            m_placeAgain = true;
        }
    }

    void Place() {
        m_monitor = m_frames.home = HomeMonitor();
        m_smooth.period = PeriodOf(m_monitor);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(m_monitor, &mi);
        UINT dpi = 96, ignored;
        GetDpiForMonitor(m_monitor, MDT_EFFECTIVE_DPI, &dpi, &ignored);
        m_frame.scale = dpi / 96.0f;
        m_frame.side = m_pulls.side = (DockSide)g_settings.dockSide;
        const bool low = m_frame.side == DockSide::kBottom;
        m_frame.width = (float)(low ? mi.rcMonitor.right - mi.rcMonitor.left : mi.rcMonitor.bottom - mi.rcMonitor.top);
        // Enough for the biggest icons and their labels.
        m_frame.height = std::ceil((low ? 300 : 520) * m_frame.scale);
        const bool other = !IsRectEmpty(&m_screenRect) && !EqualRect(&m_screenRect, &mi.rcMonitor);
        if (other) {
            // Windows doesn't move the space along with the edges.
            m_topSpace.Remove();
            m_bottomSpace.Remove();
            m_sideSpace.Remove();
        }
        m_screenRect = mi.rcMonitor;
        const SIZE all = m_frame.Window();
        m_origin = {m_frame.side == DockSide::kRight ? mi.rcMonitor.right - all.cx : mi.rcMonitor.left, low ? mi.rcMonitor.bottom - all.cy : mi.rcMonitor.top};
        SetWindowPos(m_window, HWND_TOPMOST, m_origin.x, m_origin.y, all.cx, all.cy, SWP_NOACTIVATE);
        m_bar.Place(m_screenRect, m_frame.scale);
        m_island.Place(m_screenRect, m_frame.scale);
        m_clock.Place(m_screenRect, m_frame.scale);
        m_music.Place(m_screenRect, m_frame.scale);
        PlaceCards();
        m_popup.Close();
        for (Panel* panel : Panels()) {
            panel->Close();
        }
        LoseGlass();
        m_inputRect = m_touchRect = {};
        m_placeAgain = false;
        Measure();
        m_spaceAt = Seconds() + (other ? 1.2 : 0.3);
        RaiseShell();  // The small pictures of windows are above the dock, not under it.
    }

    void LoseGlass() {
        const ComPtr<ID3D11Device> card = m_glass ? m_glass->Device() : nullptr;
        m_dockSurface = nullptr;
        m_bar.Lost();
        m_island.Lost();
        m_popup.Lost();
        for (Panel* panel : Panels()) {
            panel->Lost();
        }
        m_message.Lost();
        m_settingsWindow.Lost();
        m_overview.Lost();
        m_side.Lost();
        m_banner.Lost();
        m_podsCard.Lost();
        m_airdrop.Lost();
        m_badges.Lost();
        m_clock.Lost();
        m_music.Lost();
        m_cards.Lost();  // One picture that's left would keep the memory of all of them.
        m_scene = nullptr;
        m_glass = nullptr;
        m_dirty = true;
        if (g_testDraw && card) {
            card->AddRef();
            Log(Format(L"The graphics card is still used by %u", card->Release() - 1));
        }
    }

    // Icons get smaller when there are too many of them.
    void Measure() {
        const float s = m_frame.scale;
        float count = 0;
        for (auto& item : m_items) {
            count += item.separator ? 0.3f : 1.0f;
        }
        DockMetrics& m = m_frame.metrics;
        const float was = m.icon;
        m.magnify = 1 + g_settings.magnify / 100;
        float fit = (m_frame.width - 160 * s) / (std::max(count, 1.0f) * 1.19f + 2.2f);
        m.icon = std::clamp(fit, std::min(20.0f, g_settings.size) * s, g_settings.size * s);
        m.gap = m.icon * 0.18f;
        m.pad = m.icon * 0.17f;
        m.range = m.icon * 3.4f;
        if (std::fabs(was - m.icon) > 0.5f) {
            m_spaceAt = Seconds() + 0.5;
        }
    }

    // Close enough to the edges where the dock, the menu bar and the windows on the side are to
    // be there in a moment. What's on the desktop moves by itself once the mouse is on it.
    bool IsNear(POINT p) const {
        const LONG reach = (LONG)(180 * m_frame.scale), dock = reach + (LONG)(m_frame.metrics.icon * m_frame.metrics.magnify);
        const int side = g_settings.dockSide;
        RECT far_ = m_screenRect;
        far_.top += reach + m_bar.Height();
        (side == 0 ? far_.bottom : side == 1 ? far_.left : far_.right) += side == 1 ? dock : -dock;
        if (g_settings.side) {
            // The strip is across from a dock on the left.
            side == 1 ? far_.right = std::min(far_.right, m_screenRect.right - 2 * reach) : far_.left = std::max(far_.left, m_screenRect.left + 2 * reach);
        }
        return !PtInRect(&far_, p);
    }

    void WaitForNextFrame() {
        if (FilmClock* film = g_film ? FilmClock::Get() : nullptr) {
            if (g_settings.inScreenshots == 1) {
                // Our windows are only gone for the moment in which the glass looks.
                if (film->look) {
                    film->look = 0;
                    m_filmLooks = 3;
                    m_posing = false;
                    ApplyAffinity();
                    m_captureAt = 0;
                    DwmFlush();
                } else if (m_filmLooks > 0) {
                    m_filmLooks--;
                }
                if (m_filmLooks > 0) {
                    DwmFlush();
                    return;
                }
                m_poseUntil = 1e18;
                m_posedAt = Seconds();
                if (!m_posing) {
                    m_posing = true;
                    ApplyAffinity();
                }
            }
            film->turns++;
            Sleep(1);
            return;
        }
        // While nothing moves, it only looks 30 times per second.
        POINT cursor{};
        GetCursorPos(&cursor);
        const double now = Seconds();
        if (g_asleep) {
            if ((cursor.x == m_lastCursor.x && cursor.y == m_lastCursor.y) || !GetForegroundWindow()) {
                MsgWaitForMultipleObjectsEx(0, nullptr, 250, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
                return;
            }
            Asleep(false, false);  // Someone is here, whatever was said.
        }
        if (cursor.x != m_lastCursor.x || cursor.y != m_lastCursor.y || m_down >= 0) {
            m_lastCursor = cursor;
            m_mouseAt = now;
            if (m_down >= 0 || IsNear(cursor) || GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0) {
                m_busyAt = now;
            }
        }
        if (now - m_busyAt > 0.7) {
            // The mouse is somewhere else, and gets here in a few pictures at the earliest.
            const bool moves = now - m_mouseAt < 0.7;
            MsgWaitForMultipleObjectsEx(0, nullptr, moves ? 12 : 33, moves ? QS_ALLINPUT & ~QS_MOUSEMOVE : QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            return;
        }
        if (m_waitForClock && m_waitForClock(0, nullptr, 100) != WAIT_FAILED) {
            return;
        }
        double before = Seconds();
        if (FAILED(DwmFlush()) || Seconds() - before < 0.0005) {
            Sleep(4);
        }
    }

    DWORD WindowBand(HWND window) const {
        DWORD band = 1;  // ZBID_DESKTOP
        if (m_getWindowBand) {
            m_getWindowBand(window, &band);
        }
        return band;
    }

    bool IsOurs(HWND window) const {
        return window && (window == m_input || window == m_window || window == m_bar.Window() || window == m_island.Window() || window == m_island.Touch() || window == m_popup.Window() ||
                          window == m_search.Window() || window == m_center.Window() || window == m_launchpad.Window() || window == m_notes.Window() ||
                          window == m_switcher.Window() || window == m_banner.Window() || window == m_overview.Window() || window == m_overview.Front() || window == m_badges.Window() || m_pulls.Ours(window) || m_side.Ours(window) ||
                          window == m_previews.Window() || window == m_clock.Window() || window == m_music.Window() || window == m_gallery.Window() || window == m_folder.Window() || window == m_message.Window() || window == m_tray.Window() || window == m_prompt.Window() || window == m_quick.Window() || window == m_podsCard.Window() || window == m_bluetoothPanel.Window() || m_cards.Ours(window) || m_airdrop.Ours(window));
    }

    // What cuts out a part of the screen, and others that take over all of it while
    // they're used. Nothing goes above them.
    bool TakesScreen(HWND window, const RECT& r) const {
        if (windows::IsSnipping(window)) {
            return true;
        }
        DWORD its = 0, active = 0;
        GetWindowThreadProcessId(window, &its);
        GetWindowThreadProcessId(GetForegroundWindow(), &active);
        return its == active && r.left <= m_screenRect.left && r.top <= m_screenRect.top && r.right >= m_screenRect.right && r.bottom >= m_screenRect.bottom;
    }

    // Other topmost windows can open above ours. Click-through ones stay there,
    // like a glass cursor. Returns whether it had to go up.
    bool StayOnTop(HWND window, const RECT& area) {
        bool below = false;
        HWND above = window;
        for (int i = 0; i < 200 && (above = GetWindow(above, GW_HWNDPREV)); i++) {
            RECT r, overlap;
            if (!IsOurs(above) && IsWindowVisible(above) && WindowBand(above) <= 1 && !IsCloaked(above) &&
                !(GetWindowLongW(above, GWL_EXSTYLE) & WS_EX_TRANSPARENT) && GetWindowRect(above, &r) &&
                IntersectRect(&overlap, &r, &area)) {
                if (TakesScreen(above, r)) {
                    return false;
                }
                below = true;
            }
        }
        if (below) {
            const UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING;
            SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, flags);
        }
        return below;
    }

    bool Fills(HWND window) const {
        // What gets cut out of the screen should have our windows on it.
        return fullscreen::Covers(window, m_screenRect) && !IsOurs(window) && !windows::IsDesktop(window) && WindowBand(window) <= 1 &&
               windows::ClassOf(window) != L"#32769" && !windows::IsSnipping(window);
    }
    // What fills the screen, or null.
    HWND Filling() const {
        HWND window = GetForegroundWindow();
        if (fullscreen::IsExclusive()) {
            // That's told a moment late, when what's in front may already be ours.
            return window && !IsOurs(window) ? window : m_filling;
        }
        if (Fills(window)) {
            return window;
        }
        // While it's still there, it doesn't matter that nothing is in front for a moment, or
        // a chat's overlay, a question of its own, or something on another screen.
        if (!m_filling || !IsWindow(m_filling) || !Fills(m_filling)) {
            return nullptr;
        }
        const bool other = window && !IsOurs(window) && (windows::IsDesktop(window) || IsAppWindow(window)) && GetAncestor(window, GA_ROOTOWNER) != m_filling &&
                           MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) == m_monitor;
        return other ? nullptr : m_filling;
    }
    void LookAtFullscreen() {
        const bool alone = fullscreen::IsExclusive();
        HWND window = Filling();
        const bool fullscreen = window && Seconds() > m_forwardUntil && !HasSomethingOpen();
        const bool other = std::exchange(m_alone, alone) != alone;
        if (window != m_filling) {
            m_filling = window;
            const std::wstring path = window ? Frames::PathOf(window) : L"";
            if (m_fillLines++ < 200) {
                Log(window ? Format(L"Fills the screen: %s, %s, style %08X %08X%s", path.substr(path.rfind(L'\\') + 1).c_str(), windows::ClassOf(window).c_str(), (UINT)GetWindowLongW(window, GWL_STYLE), (UINT)GetWindowLongW(window, GWL_EXSTYLE), alone ? L", alone" : L"")
                           : L"Nothing fills the screen anymore, in front: " + windows::ClassOf(GetForegroundWindow()));
            }
        }
        if (const bool game = IsGame(window); game != m_inGame) {
            m_inGame = game;
            SetSearchKey();
            Log(game ? L"Alt+Space is left to the game" : L"Alt+Space opens the search again");
        }
        if (fullscreen != m_fullscreen) {
            SetFullscreen(fullscreen);
        } else if (other) {
            TakeKeys();
        }
    }

    // ---- Apps ----

    DockItem* ItemOf(HWND window) {
        for (auto& item : m_items) {
            if (std::find(item.app.windows.begin(), item.app.windows.end(), window) != item.app.windows.end()) {
                return &item;
            }
        }
        return nullptr;
    }

    std::wstring NameOfWindow(HWND window) {
        DockItem* item = ItemOf(window);
        return item && !item->app.name.empty() ? item->app.name : windows::Title(window);
    }

    // Keeps items that stay, with their animations, and lets others leave.
    void Sync(std::vector<AppItem> apps) {
        const bool first = m_items.empty();
        m_lastApps = apps;
        std::vector<DockItem> next, minis;
        for (auto& app : apps) {
            for (HWND window : app.windows) {
                if (g_settings.minis && !m_side.Holds(window) && IsIconic(window) && IsWindow(window)) {
                    DockItem mini;
                    mini.mini = window;
                    mini.app.key = Format(L"*mini %p", window);
                    mini.app.name = windows::Title(window);
                    mini.app.icon = app.icon;
                    const SIZE size = m_pulls.SizeOf(window);
                    mini.shape = std::clamp((float)size.cx / std::max(1L, size.cy), 0.4f, 3.0f);
                    minis.push_back(std::move(mini));
                }
            }
            if (app.trash) {
                DockItem line;
                line.separator = true;
                line.app.key = L"*line";
                next.push_back(line);
                // The oldest ones only stay in the icons of their apps.
                if (minis.size() > kMinis) {
                    minis.resize(kMinis);
                }
                for (const std::wstring& path : m_folders) {
                    DockItem folder;
                    folder.folder = true;
                    folder.app.key = L"*folder " + Lower(path), folder.app.launch = path;
                    folder.app.name = dock_folders::NameOfFolder(path);
                    folder.app.icon = dock_folders::Icon(path);
                    next.push_back(std::move(folder));
                }
                for (DockItem& mini : minis) {
                    next.push_back(std::move(mini));
                }
            }
            DockItem item;
            item.app = std::move(app);
            next.push_back(std::move(item));
        }
        for (auto& item : next) {
            auto old = std::find_if(m_items.begin(), m_items.end(),
                                    [&](const DockItem& other) { return other.app.key == item.app.key; });
            if (old != m_items.end()) {
                item.presence = old->presence;
                item.shift = old->shift;
                item.pressed = old->pressed;
                // Started: no more jumping.
                item.launchedAt = item.app.windows.size() > old->app.windows.size() ? 0 : old->launchedAt;
            } else if (first) {
                item.presence.x = 1;
            }
        }
        for (size_t i = 0; i < m_items.size(); i++) {
            DockItem& old = m_items[i];
            bool stays = std::any_of(next.begin(), next.end(),
                                     [&](const DockItem& item) { return item.app.key == old.app.key; });
            if (!stays && old.presence.x > 0.02f) {
                old.leaving = true;
                old.app.windows.clear();
                next.insert(next.begin() + std::min(i, next.size()), old);
            }
        }
        // What's under the mouse can be somewhere else now. Another window may open right while
        // an icon is clicked.
        for (int* at : {&m_down, &m_hovered}) {
            if (*at >= 0) {
                const auto is = std::find_if(next.begin(), next.end(), [&](const DockItem& item) { return *at < (int)m_items.size() && !item.separator && !item.leaving && item.app.key == m_items[*at].app.key; });
                *at = is != next.end() ? (int)(is - next.begin()) : -1;
            }
        }
        m_dragging &= m_down >= 0;
        m_items = std::move(next);
        Measure();
        m_dirty = true;
    }

    void SavePins() {
        std::vector<AppItem> pinned;
        for (auto& item : m_items) {
            if (item.app.pinned && !item.leaving) {
                pinned.push_back(item.app);
            }
        }
        m_apps.SetPinned(std::move(pinned));
    }

    void SetPinned(const std::wstring& key, bool pinned) {
        for (size_t i = 0; i < m_items.size(); i++) {
            if (m_items[i].app.key == key) {
                m_items[i].app.pinned = pinned;
                break;
            }
        }
        SavePins();
    }

    void Click(DockItem& item, bool another) {
        if (item.mini) {
            ComeBack(item.mini);
            return;
        }
        if (item.folder) {
            if (_wcsicmp(std::exchange(m_folderWasOpen, L"").c_str(), item.app.launch.c_str()) != 0) {
                OpenFolder(item);
            }
            return;
        }
        auto& list = item.app.windows;
        std::erase_if(list, [](HWND window) { return !IsWindow(window); });
        ClosePreviews(0.8);
        if (list.empty() || another) {
            Launch(item);
            return;
        }
        if (m_bar.Target() != list.front() || IsIconic(list.front())) {
            ComeBack(list.front());
        } else if (list.size() > 1) {
            ComeBack(list.back());
        } else {
            ShowWindowAsync(list.front(), SW_MINIMIZE);
        }
        m_apps.Hurry();
    }

    // ---- Games ----

    // While one has the whole screen, nothing of ours is drawn. So the graphics card
    // and most of the memory are given back, and the processor is left to the game.
    void GameMode(bool on) {
        on = on && g_settings.gameMode && !g_testDraw;
        if (on == m_gaming) {
            return;
        }
        m_gaming = on;
        if (on) {
            LoseGlass();
        }
        SetPriorityClass(GetCurrentProcess(), on ? BELOW_NORMAL_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS);
        PROCESS_POWER_THROTTLING_STATE slow{PROCESS_POWER_THROTTLING_CURRENT_VERSION, PROCESS_POWER_THROTTLING_EXECUTION_SPEED, on ? (ULONG)PROCESS_POWER_THROTTLING_EXECUTION_SPEED : 0};
        SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &slow, sizeof(slow));
        if (on) {
            SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
        }
        const std::wstring path = on ? Frames::PathOf(GetForegroundWindow()) : L"";
        Log(on ? L"Game mode on: " + path.substr(path.rfind(L'\\') + 1) : L"Game mode off");
    }

    // ---- Folders in the dock ----

    void OpenFolder(const DockItem& item) {
        for (size_t i = 0; i < m_items.size() && i < m_frame.layout.slots.size(); i++) {
            if (&m_items[i] == &item) {
                const DockSlot& slot = m_frame.layout.slots[i];
                ClosePreviews(0.8);
                m_folder.Open(item.app.launch, AtDock((slot.left + slot.right) / 2, m_frame.IconBottom() - slot.Width() - 14 * m_frame.scale), m_frame.side, m_screenRect, m_frame.scale, m_bar.Target());
                return;
            }
        }
    }
    void OpenFile(const std::wstring& path, bool folder) {
        if (folder && g_settings.files) {
            taskbar::Start(L"--files \"" + path + (path.ends_with(L'\\') ? L"\\\"" : L"\""));
        } else if (path.starts_with(L"/select ")) {
            away::Open(L"explorer.exe", L"/select,\"" + path.substr(8) + L"\"");
        } else {
            windows::Open(path.c_str());
        }
    }
    void DragFile(const std::wstring& path) {
        ComPtr<IShellItem> item;
        ComPtr<IDataObject> data;
        DWORD effect = 0;
        if (SUCCEEDED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item))) && SUCCEEDED(item->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&data)))) {
            // Windows takes the mouse until it's let go of, in a loop of its own.
            SetTimer(m_input, 1, 10, nullptr);
            m_folder.dragging = true;
            SHDoDragDrop(m_folder.Window(), data.Get(), nullptr, DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK, &effect);
            m_folder.dragging = false;
            KillTimer(m_input, 1);
            m_folder.Close(false);
        }
    }
    void LookAtFolders() {
        const long long changed = schedule::ChangedAt(dock_folders::File());
        if (changed != m_foldersAt) {
            m_foldersAt = changed;
            m_folders = dock_folders::Load();
            if (!m_lastApps.empty() && !m_dragging) {
                Sync(m_lastApps);
            }
        }
    }
    void AddFolder() {
        std::thread([] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            {
                ComPtr<IFileOpenDialog> dialog;
                ComPtr<IShellItem> item;
                PWSTR path = nullptr;
                if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) &&
                    SUCCEEDED(dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM)) && SUCCEEDED(dialog->Show(nullptr)) && SUCCEEDED(dialog->GetResult(&item)) &&
                    SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                    dock_folders::Add(path);
                }
                CoTaskMemFree(path);
            }
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
        }).detach();
    }

    void CycleWindows(bool forward) {
        if (m_hovered < 0 || m_items[m_hovered].app.windows.empty() || Seconds() < m_cycleAt) {
            return;
        }
        m_cycleAt = Seconds() + 0.12;
        auto& list = m_items[m_hovered].app.windows;
        ComeBack(forward && list.size() > 1 ? list.back() : list.size() > 1 ? list[1] : list[0]);
    }

    void Launch(DockItem& item) {
        const std::wstring& what = item.app.launch;
        if (what == own::kShell) {
            m_settingsWindow.Show();
            return;
        }
        if (what == own::kAll) {
            if (!std::exchange(m_appsWereOpen, false)) {
                OpenApps();
            }
            return;
        }
        if (const std::wstring command = own::Command(what); !command.empty()) {
            taskbar::Start(command);
        } else if (item.app.trash && g_settings.files) {
            taskbar::Start(L"--files furtheris:bin");
        } else if (squirrel::App app; squirrel::Is(what, app)) {
            windows::Open((app.home + L"Update.exe").c_str(), (L"--processStart \"" + app.name + L"\"").c_str());
        } else {
            windows::Open(what.c_str());
        }
        Log(L"Opened from the dock: " + item.app.key + Format(L", with %d windows", (int)item.app.windows.size()));
        if (!item.app.trash) {
            item.launchedAt = Seconds();
        }
    }

    void CloseWindows(const DockItem& item) {
        for (HWND window : item.app.windows) {
            windows::Command(window, SC_CLOSE);
        }
    }

    // ---- Where the dock is ----

    // A point of the screen: along the edge, and how far down as if it was at the bottom.
    POINT AtDock(float along, float down) const {
        const Box p = m_frame.Real(Box{along, down, along, down});
        return {m_origin.x + (LONG)p.left, m_origin.y + (LONG)p.top};
    }
    Popup::Side DockPopup() const { return m_frame.side == DockSide::kBottom ? Popup::Above : m_frame.side == DockSide::kLeft ? Popup::RightOf : Popup::LeftOf; }
    // Takes the dock out of the part of the screen that's free.
    void CutDock(RECT& free, bool there) const {
        const LONG taken = there ? (LONG)(m_frame.height - m_frame.PanelTop() + m_frame.drop) : 0;
        (m_frame.side == DockSide::kBottom ? free.bottom : m_frame.side == DockSide::kRight ? free.right : free.left) += m_frame.side == DockSide::kLeft ? taken : -taken;
    }

    // ---- Menus ----

    void OpenPopup(MenuEntries entries, POINT at, Popup::Side side, Ui::Align align) {
        ClosePreviews(0.5);
        m_popup.Open(std::move(entries), at, side, align, m_screenRect, m_frame.scale, m_bar.Target());
    }

    void OpenDockMenu() {
        const int index = m_hovered;
        if (index < 0) {
            POINT at;
            GetCursorPos(&at);
            at = AtDock(m_frame.Virtual({(float)(at.x - m_origin.x), (float)(at.y - m_origin.y)}).x, m_frame.PanelTop() - 8 * m_frame.scale);
            OpenPopup(OwnMenu(), at, DockPopup(), Ui::Center);
            return;
        }
        const AppItem& app = m_items[index].app;
        const std::wstring key = app.key;
        if (m_items[index].folder) {
            const std::wstring path = app.launch;
            MenuEntries entries;
            entries.push_back(MenuBar::Entry(T(L"Otwórz w Plikach"), [this, path] { OpenFile(path, true); }));
            entries.push_back(MenuEntry::Line());
            entries.push_back(MenuBar::Entry(T(L"Dodaj folder do doku..."), [this] { AddFolder(); }));
            entries.push_back(MenuBar::Entry(T(L"Usuń z doku"), [path] { dock_folders::Remove(path); }));
            const DockSlot& slot = m_frame.layout.slots[index];
            OpenPopup(std::move(entries), AtDock((slot.left + slot.right) / 2, m_frame.IconBottom() - slot.Width() - 8 * m_frame.scale), DockPopup(), Ui::Center);
            return;
        }
        // Items may have moved by the time something is chosen.
        auto with = [this, key](std::function<void(DockItem&)> action) {
            return [this, key, action] {
                for (auto& item : m_items) {
                    if (item.app.key == key) {
                        action(item);
                        return;
                    }
                }
            };
        };
        MenuEntries entries;
        if (HWND mini = m_items[index].mini) {
            entries.push_back(MenuBar::Entry(T(L"Otwórz"), [this, mini] { ComeBack(mini); }));
            entries.push_back(MenuBar::Entry(T(L"Zamknij okno"), [mini] { windows::Command(mini, SC_CLOSE); }));
        } else if (app.trash) {
            entries.push_back(MenuBar::Entry(T(L"Otwórz Kosz"), with([this](DockItem& item) { Launch(item); })));
            // Windows asks before it deletes anything.
            entries.push_back(MenuBar::Entry(T(L"Opróżnij Kosz..."), [] { away::Do([] { SHEmptyRecycleBinW(nullptr, nullptr, 0); }); }));
        } else {
            for (size_t i = 0; i < app.windows.size() && i < 8; i++) {
                HWND window = app.windows[i];
                std::wstring title = windows::Title(window);
                if (title.size() > 46) {
                    title = title.substr(0, 45) + L"…";
                }
                entries.push_back(MenuBar::Entry(title, [this, window] { ComeBack(window); }));
                entries.back().checked = window == m_bar.Target();
            }
            if (!app.windows.empty()) {
                entries.push_back(MenuEntry::Line());
            }
            entries.push_back(MenuBar::Entry(app.windows.empty() ? T(L"Otwórz") : T(L"Nowe okno"),
                                             with([this](DockItem& item) { Launch(item); })));
            const bool pinned = app.pinned;
            entries.push_back(MenuBar::Entry(pinned ? T(L"Usuń z doku") : T(L"Zostaw w doku"),
                                             [this, key, pinned] { SetPinned(key, !pinned); }));
            if (g_settings.menuBar) {
                const tray::Icon there = tray::FromApp(app.key, app.launch, app.name, nullptr);
                entries.push_back(MenuBar::Entry(m_pins.AppLike(there) ? T(L"Usuń z górnego paska") : T(L"Pokaż w górnym pasku"), with([this](DockItem& item) {
                    m_pins.ToggleApp(tray::FromApp(item.app.key, item.app.launch, item.app.name, item.app.icon));
                    ShowPins(true);
                })));
            }
            if (!app.windows.empty()) {
                entries.push_back(MenuEntry::Line());
                entries.push_back(MenuBar::Entry(app.windows.size() > 1 ? T(L"Zamknij wszystkie okna") : T(L"Zamknij okno"),
                                                 with([this](DockItem& item) { CloseWindows(item); })));
            }
        }
        entries.push_back(MenuEntry::Line());
        entries.push_back(MenuBar::Entry(T(L"Ustawienia Furtheris..."), [this] { m_settingsWindow.Show(); }));
        const DockSlot& slot = m_frame.layout.slots[index];
        const float top = m_frame.IconBottom() - slot.Width() - 8 * m_frame.scale;
        OpenPopup(std::move(entries), AtDock((slot.left + slot.right) / 2, top), DockPopup(), Ui::Center);
    }

    // 0 is the clock, 1 the music.
    static bool& WidgetOn(int which) { return which ? g_settings.music : g_settings.clock; }
    void ShowWidget(int which, bool on) {
        WidgetOn(which) = on;
        g_settings.Save();
        SettingsChanged();
        m_settingsWindow.Refresh();
    }

    // ---- The small widgets ----

    void PlaceCards() {
        RECT free = m_screenRect;
        free.top += g_settings.menuBar ? m_bar.Height() : 0;
        CutDock(free, true);
        m_cards.Place(m_screenRect, free, m_frame.scale);
    }
    void OpenGallery(int row = -1) {
        ComeForward();
        CloseAll();
        if (row >= 0) {
            m_gallery.Choose(row);
        }
        m_cards.editing = true;
        m_cards.Invalidate();
        RECT free = m_screenRect;
        CutDock(free, true);
        m_gallery.Open(m_screenRect, (float)free.bottom - 14 * m_frame.scale, m_frame.scale, m_bar.Target());
    }
    CardWidget& AddCard(int kind, int size, int theme) {
        std::wstring config;
        if (kind == cards::kNote) {
            // A text file of its own, among the documents.
            PWSTR documents = nullptr;
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &documents))) {
                const std::wstring folder = std::wstring(documents) + L"\\" + T(L"Notatki");
                CreateDirectoryW(folder.c_str(), nullptr);
                for (int i = 1; i < 1000 && config.empty(); i++) {
                    const std::wstring path = folder + L"\\" + T(L"Notatka") + Format(L" %d.txt", i);
                    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
                    if (file != INVALID_HANDLE_VALUE) {
                        CloseHandle(file);
                        config = path;
                    } else if (GetLastError() != ERROR_FILE_EXISTS) {
                        break;
                    }
                }
            }
            CoTaskMemFree(documents);
        }
        return m_cards.Add(kind, size, theme, config);
    }
    void UseCard(CardWidget& card, int part) {
        auto& clocks = m_ringer.clocks;
        const long long now = schedule::Now();
        switch (card.kind) {
            case cards::kCalendar:
                taskbar::Start(L"--calendar");
                break;
            case cards::kWeather:
                taskbar::Start(L"--weather");
                break;
            case cards::kDisks:
                taskbar::Start(L"--files");
                break;
            case cards::kMoon:
            case cards::kYear:
                taskbar::Start(L"--calendar");
                break;
            case cards::kStocks:
                away::Open(L"https://finance.yahoo.com/quote/" + net::Escape(stocks::Split(card.own.config)[0]));
                break;
            case cards::kNote:
                if (GetFileAttributesW(card.own.config.c_str()) == INVALID_FILE_ATTRIBUTES) {
                    WriteFileText(card.own.config, "", false);
                }
                taskbar::Start(L"--notes \"" + card.own.config + L"\"");
                break;
            case cards::kReminders: {
                bool today;
                const std::vector<cards::Todo> all = cards::Todos(m_cards.data, today);
                if (part < 0 || part >= (int)all.size()) {
                    taskbar::Start(L"--reminders");
                } else if (auto* one = m_ringer.reminders.Find(all[part].what->id)) {
                    one->done = true, one->doneAt = schedule::WallNow();
                    m_ringer.reminders.Save();
                }
                break;
            }
            case cards::kBattery:
                windows::Open(L"ms-settings:powersleep");
                break;
            case cards::kLoad:
                taskbar::Start(L"--activity");
                break;
            case cards::kTimer: {
                const schedule::Timer* timer = cards::FirstTimer(m_cards.data);
                if (part >= cards::kPreset && part < cards::kPreset + 4) {
                    clocks.AddTimer(cards::kPresets[part - cards::kPreset] * 60000LL, L"", now);
                    clocks.Save();
                } else if (timer && (part == cards::kPause || part == cards::kStop)) {
                    const int id = timer->id;
                    part == cards::kStop ? clocks.Remove(id) : clocks.Toggle(id, now);
                    clocks.Save();
                } else {
                    taskbar::Start(L"--clock 3");
                }
                break;
            }
            case cards::kCountdown: {
                POINT at;
                GetCursorPos(&at);
                OpenPopup(CardMenu(card), at, Popup::Below, Ui::Left);
                break;
            }
            case cards::kPhoto:
                if (card.own.config.empty() || card.shown.empty()) {  // Nothing yet, or it's gone.
                    PickFor(card, false);
                } else {
                    taskbar::Start(L"--view \"" + card.shown.substr(0, card.shown.find(L'|')) + L"\"");
                }
                break;
            case cards::kWorld:
                taskbar::Start(L"--clock 0");
                break;
        }
    }
    // Asks for a file, or a folder, while everything else goes on.
    void PickFor(const CardWidget& card, bool folder) {
        std::thread([window = m_input, id = card.id, kind = card.kind, folder] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            {
                ComPtr<IFileOpenDialog> dialog;
                ComPtr<IShellItem> item;
                PWSTR path = nullptr;
                const COMDLG_FILTERSPEC types[] = {{kind == cards::kNote ? T(L"Tekst") : T(L"Obrazy"), kind == cards::kNote ? L"*.txt;*.md;*.log" : L"*.jpg;*.jpeg;*.png;*.bmp;*.webp;*.heic;*.tif;*.gif"}};
                if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
                    folder ? dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM) : dialog->SetFileTypes(1, types);
                    if (SUCCEEDED(dialog->Show(nullptr)) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                        auto* text = new std::wstring(path);
                        if (!PostMessageW(window, kPicked, (WPARAM)id, (LPARAM)text)) {
                            delete text;
                        }
                    }
                    CoTaskMemFree(path);
                }
            }
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
        }).detach();
    }
    // What's typed for a widget.
    void AskSymbols(CardWidget& card) {
        std::wstring now;
        for (const std::wstring& one : stocks::Split(card.own.config)) {
            now += (now.empty() ? L"" : L" ") + one;
        }
        m_prompt.Ask(T(L"Jakie kursy pokazywać?"), T(L"Symbole z Yahoo Finance, ze spacją między nimi: AAPL, CDR.WA, EURPLN=X, BTC-USD, ^GSPC."), now, m_screenRect, m_frame.scale, [this, id = card.id](const std::wstring& text) {
            Configure(id, [&] {
                std::wstring all;
                for (const std::wstring& one : stocks::Split(text)) {
                    all += (all.empty() ? L"" : L" ") + one;
                }
                return all;
            }());
        });
    }
    void AskGoal(CardWidget& card) {
        m_prompt.Ask(T(L"Do czego odliczać?"), T(L"Napisz dzień i nazwę, na przykład: 1 lipca Wakacje."), L"", m_screenRect, m_frame.scale, [this, id = card.id](const std::wstring& typed) {
            std::wstring text = typed;
            long long due = 0;
            bool timed = false;
            if (schedule::TakeDate(text, schedule::WallNow(), due, timed)) {
                Configure(id, Format(L"%lld|", schedule::Midnight(due)) + text);
            } else {
                m_banner.Add({{schedule::Ring::kNote, 0, T(L"Nie znam tego dnia"), T(L"Na przykład: 1 lipca Wakacje")}});
            }
        });
    }
    void Configure(int id, const std::wstring& config) {
        for (auto& one : m_cards.All()) {
            if (one->id == id) {
                one->own.config = config;
                m_cards.Save();
            }
        }
    }
    MenuEntries CardMenu(const CardWidget& card) {
        MenuEntries entries;
        // It may be gone when something is chosen.
        auto with = [this, id = card.id](std::function<void(CardWidget&)> f) {
            return [this, id, f = std::move(f)] {
                for (auto& one : m_cards.All()) {
                    if (one->id == id) {
                        f(*one);
                        return;
                    }
                }
            };
        };
        const PCWSTR sizes[] = {T(L"Mały"), T(L"Średni"), T(L"Duży")}, themes[] = {T(L"Automatyczny"), T(L"Jasny"), T(L"Ciemny")};
        if (card.kind == cards::kPhoto) {
            entries.push_back(MenuBar::Entry(T(L"Wybierz zdjęcie..."), with([this](CardWidget& c) { PickFor(c, false); })));
            entries.push_back(MenuBar::Entry(T(L"Wybierz folder..."), with([this](CardWidget& c) { PickFor(c, true); })));
            entries.push_back(MenuEntry::Line());
        } else if (card.kind == cards::kNote) {
            entries.push_back(MenuBar::Entry(T(L"Inny plik..."), with([this](CardWidget& c) { PickFor(c, false); })));
            entries.push_back(MenuEntry::Line());
        } else if (card.kind == cards::kCountdown) {
            // To New Year, or to something from the reminders.
            const cards::Goal now = cards::GoalOf(card.own, m_cards.data.now);
            auto goal = [&](const std::wstring& name, long long wall, std::wstring config) {
                entries.push_back(MenuBar::Entry(name, with([this, config](CardWidget& c) {
                                                     c.own.config = config;
                                                     m_cards.Save();
                                                 }),
                                                 cards::Dated(schedule::FromWall(wall), L"d MMM")));
                entries.back().checked = now.name == name && schedule::Midnight(now.wall) == schedule::Midnight(wall);
            };
            goal(T(L"Nowy Rok"), cards::GoalOf({}, m_cards.data.now).wall, L"");
            std::vector<const schedule::Reminder*> dated;
            for (auto& r : m_ringer.reminders.all) {
                if (r.due > schedule::WallNow() && !r.done) {
                    dated.push_back(&r);
                }
            }
            std::sort(dated.begin(), dated.end(), [](auto* a, auto* b) { return a->due < b->due; });
            for (size_t i = 0; i < std::min<size_t>(dated.size(), 10); i++) {
                goal(dated[i]->text, dated[i]->due, Format(L"%lld|", dated[i]->due) + dated[i]->text);
            }
            entries.push_back(MenuBar::Entry(T(L"Inny dzień..."), with([this](CardWidget& c) { AskGoal(c); })));
            entries.push_back(MenuEntry::Line());
        } else if (card.kind == cards::kStocks) {
            entries.push_back(MenuBar::Entry(T(L"Wybierz kursy..."), with([this](CardWidget& c) { AskSymbols(c); })));
            entries.push_back(MenuEntry::Line());
        } else if (card.kind == cards::kWeather) {
            entries.push_back(MenuBar::Entry(T(L"Wybierz miasto..."), [] { taskbar::Start(L"--weather"); }));
            entries.push_back(MenuEntry::Line());
        } else if (card.kind == cards::kWorld) {
            entries.push_back(MenuBar::Entry(T(L"Wybierz miasta..."), [] { taskbar::Start(L"--clock 0"); }));
            entries.push_back(MenuEntry::Line());
        }
        for (int i = 0; i < 3; i++) {
            entries.push_back(MenuBar::Entry(sizes[i], with([this, i](CardWidget& c) { m_cards.Resize(c, i); })));
            entries.back().checked = card.size == i;
        }
        entries.push_back(MenuEntry::Line());
        for (int i = 0; i < 3; i++) {
            entries.push_back(MenuBar::Entry(themes[i], with([this, i](CardWidget& c) {
                                                 c.theme = i;
                                                 m_cards.Save();
                                             })));
            entries.back().checked = card.theme == i;
        }
        entries.push_back(MenuEntry::Line());
        entries.push_back(MenuBar::Entry(T(L"Wszystkie widżety..."), [this] { OpenGallery(); }, g_settings.gallery ? L"Win+W" : L""));
        entries.push_back(MenuBar::Entry(T(L"Usuń widżet"), with([this](CardWidget& c) { m_cards.Remove(c); })));
        return entries;
    }

    // The looks of a widget, to choose from.
    MenuEntries WidgetLooks(int which) {
        MenuEntries entries;
        int Settings::*look = which ? &Settings::musicLook : &Settings::clockLook;
        for (int i = 0; i < (which ? (int)music_face::kLooks : (int)clock_face::kLooks); i++) {
            entries.push_back(MenuBar::Entry(T(which ? look_art::kPlayers[i] : look_art::kClocks[i]), [this, i, which, look] {
                g_settings.*look = i;
                ShowWidget(which, true);
            }));
            entries.back().checked = WidgetOn(which) && g_settings.*look == i;
        }
        return entries;
    }

    MenuEntries OwnMenu() {
        MenuEntries entries;
        entries.push_back(MenuBar::Entry(T(L"Ustawienia Furtheris..."), [this] { m_settingsWindow.Show(); }));
        entries.push_back(MenuBar::Entry(T(L"Aplikacje"), [this] { OpenApps(); }, g_settings.launchpad ? L"Win" : L""));
        entries.push_back(MenuBar::Entry(T(L"Wszystkie okna"), [this] { m_openAt = Seconds() + 0.05; }, g_settings.overview ? L"Win+Tab" : L""));
        entries.push_back(MenuBar::Entry(T(L"Okna z boku"), [this] { ToggleSide(); }));
        entries.back().checked = g_settings.side;
        entries.push_back(MenuBar::Entry(T(L"Szukaj..."), [this] { OpenSearch(); }, g_settings.search ? T(L"Alt+Spacja") : L""));
        entries.push_back(MenuBar::Entry(T(L"Ustawienia Windows"), [] { taskbar::Start(L"--system"); }, L"Win+I"));
        entries.push_back(MenuBar::Entry(T(L"Ikony na pulpicie"), [] { windows::SetDesktopIcons(!windows::DesktopIcons()); }));
        entries.back().checked = windows::DesktopIcons();
        entries.push_back(MenuBar::Entry(T(L"Widżety..."), [this] { OpenGallery(); }, g_settings.gallery ? L"Win+W" : L""));
        entries.push_back(MenuEntry::Line());
        entries.push_back(MenuBar::Entry(T(L"Zablokuj"), [] { LockWorkStation(); }, L"Win+L"));
        // The classic window with all the choices, which asks first.
        entries.push_back(MenuBar::Entry(T(L"Zamknij system..."), [] {
            ComPtr<IShellDispatch> shell;
            if (SUCCEEDED(CoCreateInstance(CLSID_Shell, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&shell)))) {
                shell->ShutdownWindows();
            }
        }));
        entries.push_back(MenuEntry::Line());
        entries.push_back(MenuBar::Entry(T(L"Zakończ Furtheris"), [this] {
            Log(L"Quit from the menu");
            m_quit = true;
        }, L"Ctrl+Alt+Shift+Q"));
        return entries;
    }

    // The taskbar comes back for a moment, with what's hidden in its corner.
    void OpenTray() {
        if (m_tray.IsOpen()) {
            m_tray.Close();
            return;
        }
        CloseAll();
        POINT at;
        GetCursorPos(&at);
        m_tray.Open((float)at.x, (float)m_screenRect.top + m_bar.Height() + 8 * m_frame.scale, m_screenRect, m_frame.scale, m_bar.Target());
    }
    // The icons that stay in the menu bar.
    void ShowPins(bool changed) {
        const unsigned serial = m_trayHost.Serial();
        const bool on = g_settings.tray && (g_testDraw || m_trayHost.IsOn());
        for (const tray::Icon& icon : m_shownPins) {
            changed |= icon.window && !IsWindow(icon.window);
        }
        if (changed || serial != m_pinSerial || on != m_pinsOn) {
            m_pinSerial = serial, m_pinsOn = on;
            m_shownPins = m_pins.Of(on ? m_trayHost.Get() : std::vector<tray::Icon>{});
            m_bar.SetPins(m_shownPins);
        }
    }
    void KeepTray() {
        if (g_testDraw) {
            return;
        }
        if (std::exchange(m_trayWasOn, m_trayHost.IsOn()) && !m_trayHost.IsOn()) {
            m_trayTryAt = Seconds() + 8;  // Explorer has gone, and the next one needs a moment alone.
            m_trayLast = m_trayTryAt + 25;
        }
        // Not in the first moments, when Windows itself may still be starting, and
        // not before the menu bar has its space.
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        const bool space = Seconds() > m_trayLast || (GetMonitorInfoW(m_monitor, &mi) && mi.rcWork.top >= m_screenRect.top + m_bar.Height());
        if (g_settings.tray && g_settings.menuBar && Seconds() > m_startedAt + 3) {
            if (!m_trayHost.IsOn() && Seconds() > m_trayTryAt && space) {
                m_trayTryAt = Seconds() + 10;  // There may be no taskbar yet.
                m_trayHost.Stop();
                m_trayHost.Start();
            }
        } else if (!g_settings.tray || !g_settings.menuBar) {
            m_trayHost.Stop();
        }
    }
    void ShowTray() {
        if (!g_settings.hideTaskbar || !m_canHideTaskbar) {
            windows::Keys({VK_LWIN, 'B'});
            return;
        }
        m_trayUntil = Seconds() + 6;
        taskbar::g_arriving = false;
        taskbar::ForEach([](HWND window) { ShowWindow(window, SW_SHOWNA); });
        windows::Keys({VK_LWIN, 'B'});
    }

    // Nobody sees anything while the screen is off or the computer is locked, so
    // everything is done a few times per second at most. Alarms still ring.
    void Asleep(bool screenOff, bool locked) {
        m_screenOff = screenOff, m_lockedAway = locked;
        const bool was = g_asleep.exchange(screenOff || locked);
        if (was != g_asleep && m_cursorWindow) {
            PostMessageW(m_cursorWindow, WM_APP + 3, g_asleep, 0);  // The glass cursor is a program of its own.
        }
        if (was && !g_asleep) {
            m_busyAt = Seconds();
            m_slowAt = m_targetAt = 0;
            m_apps.Hurry();
        }
    }

    bool TrayShown(double now) {
        if (m_trayUntil == 0) {
            return false;
        }
        // For as long as the cursor is on it.
        POINT cursor;
        GetCursorPos(&cursor);
        if (cursor.y > m_screenRect.bottom - 60 * m_frame.scale) {
            m_trayUntil = std::max(m_trayUntil, now + 1.5);
        }
        if (now > m_trayUntil) {
            m_trayUntil = 0;
        }
        return m_trayUntil != 0;
    }

    // ---- Every frame ----

    void Tick() {
        const double now = Seconds();
        const double interval = now - m_lastTick;
        const float dt = std::clamp((float)EvenStep(interval, m_smooth.period), 0.0005f, 0.05f);
        m_lastTick = now;

        if (m_placeAgain) {
            Place();
        }
        const bool tray = TrayShown(now);
        if (now >= m_insideAt) {
            // Often, so that a new Notepad doesn't show its old look for long.
            m_insideAt = now + 0.016;
            m_insideStep = (m_insideStep + 1) % 3;
            if (m_insideStep == 0) {
                m_early.Clean();
                m_clock.KeepOnDesktop(now);
                m_music.KeepOnDesktop(now);
                m_cards.KeepOnDesktop(now);
            } else if (m_insideStep == 1) {
                m_settingsWindow.notepadCrashed |= m_notepad.Look();
                m_settingsWindow.notepadOlder = m_notepad.older;
            } else {
                m_settingsWindow.explorerCrashed |= m_explorer.Look();
                m_settingsWindow.explorerOlder = m_explorer.older;
            }
        }
        m_message.Look(m_screenRect, m_frame.scale);
        // All of it a few times per second, but less often while something moves.
        if (now >= m_slowAt) {
            m_slowAt = now + (m_moving ? 0.12 : 0.3 / kSlowSteps);
            m_slowStep = (m_slowStep + 1) % kSlowSteps;
            Slow(m_smooth.step = m_slowStep, tray);
        }
        m_smooth.Mark(Evenness::kKeep);
        if (now >= m_targetAt) {
            m_targetAt = now + 0.08;
            LookAtFullscreen();
            HWND window = GetForegroundWindow();
            if (window && !IsOurs(window) && !windows::IsUnseen(window)) {
                m_bar.SetTarget(GetAncestor(window, GA_ROOTOWNER));
            }
            if (POINT cursor; !m_fullscreen && GetCursorPos(&cursor)) {
                LookAtMonitors(cursor, now);
                LookAtSide(now);
                ShowPins(false);
                Do(m_corners.Look(cursor, m_screenRect, GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0, now, g_settings.corners));
            }
        }
        if (m_openAt && now >= m_openAt) {
            m_openAt = 0;
            OpenOverview();
        }
        if (m_pasteAt && now >= m_pasteAt) {
            m_pasteAt = 0;
            windows::Keys({VK_CONTROL, 'V'});
        }
        m_switcher.Look();
        LookAtBluetooth(now);
        if (m_spaceLookAt && now >= m_spaceLookAt) {
            LookAtSpace();
        }
        if (m_spaceAt && now >= m_spaceAt && !m_items.empty() && taskbar::g_answers) {
            m_spaceAt = 0;
            UpdateSpace();
        }
        if (!m_dragging) {
            std::vector<AppItem> apps;
            if (m_apps.Take(apps)) {
                Sync(std::move(apps));
            }
        }
        const bool banner = m_banner.IsVisible();
        m_airdrop.Look(m_screenRect, (float)m_screenRect.top + (g_settings.menuBar && !m_fullscreen ? m_bar.Height() : 0) + (banner ? 111 : 9) * m_frame.scale, m_frame.scale);
        if (m_fullscreen && !banner && !m_airdrop.card.IsVisible()) {
            m_moving = false;
            GameMode(now - m_fullscreenAt > 10);  // Not for something that's only there for a moment.
            Sleep(60);
            m_lastTick = Seconds();
            return;
        }
        if (!m_glass) {
            if (now < m_retryAt || !StartGlass(now)) {
                m_pulls.Finish();
                return;
            }
        }

        if (m_fullscreen) {
            DrawAlone(now, dt);
            return;
        }
        m_smooth.Mark(Evenness::kTarget);
        Animate(now, dt, tray);
        m_smooth.Mark(Evenness::kDock);
        LetGo(now);
        m_pulls.Step();
        ShowMinis();
        m_smooth.Mark(Evenness::kMinis);
        UpdatePreviews(now);
        const bool showBar = g_settings.menuBar;
        bool drawBar = showBar && m_bar.Step();
        bool drawPopup = m_popup.Step(dt), drawSearch = m_search.Step(dt), drawCenter = m_center.Step(dt), drawApps = m_launchpad.Step(dt), drawNotes = m_notes.Step(dt), drawSettings = m_settingsWindow.Step(), drawTabs = m_switcher.Step(dt), drawBanner = m_banner.Step(dt), drawWindows = m_overview.Step(dt), drawGallery = m_gallery.Step(dt), drawFolder = m_folder.Step(dt), drawMessage = m_message.Step(dt), drawTray = m_tray.Step(dt), drawPrompt = m_prompt.Step(dt), drawQuick = m_quick.Step(dt);
        bool drawPods = m_podsCard.Step(dt), drawBluetooth = m_bluetoothPanel.Step(dt), drawAir = m_airdrop.panel.Step(dt), drawTransfer = m_airdrop.card.Step(dt);

        const bool drawSide = m_side.Step(now, dt, m_sideCovered, m_overview.IsVisible() || m_launchpad.IsVisible());
        m_smooth.Mark(Evenness::kStep);
        const bool drawClock = m_clock.Step(dt), drawMusic = m_music.Step(dt), drawIsland = m_island.Step(dt), drawCards = m_cards.Step(dt, m_ringer, m_status.Get());

        m_moving = m_dirty || drawPopup || drawSearch || drawCenter || drawApps || drawNotes || drawTabs || drawBanner || drawWindows || drawGallery || drawFolder || drawMessage || drawTray || drawQuick || drawPods || drawBluetooth || drawAir || drawTransfer;
        m_smooth.Mark(Evenness::kWidgets);
        KeepPose(now);
        LookPast();  // Some windows are only made when they're needed.
        if (m_canCapture && !m_posing && !g_asleep && now >= m_captureAt) {
            // On battery, what moves behind the glass is followed less closely.
            const bool skip = m_status.Get().onBattery && (++m_ticks % 2);
            if (!skip) {
                const float reach = 40 * m_frame.scale;
                const float top = m_labelShown.x > 0.01f
                                      ? m_frame.IconBottom() - m_frame.metrics.icon * m_frame.metrics.magnify
                                      : m_frame.PanelTop();
                const Box around = m_frame.Real(Box{m_frame.layout.left - reach, std::max(0.0f, top - reach), m_frame.layout.right + reach, m_frame.height});
                const RECT dock{m_origin.x + (LONG)around.left, m_origin.y + (LONG)around.top, m_origin.x + (LONG)around.right, m_origin.y + (LONG)around.bottom};
                const bool gone = m_away.x == 1;  // Nothing is seen of it, so what's behind it doesn't matter.
                m_glass->SetCalm(!m_moving && now - m_mouseAt > 0.25);
                const unsigned changed = m_glass->Capture({gone ? RECT{} : dock, m_bar.Area(), m_popup.Area(), m_search.Area(), m_center.Area(), m_launchpad.Area(), m_notes.Area(), m_settingsWindow.Area(), m_switcher.Area(), m_overview.Area(), m_banner.Area(), m_gallery.Area(), m_folder.Area(), m_message.Area(), m_tray.Area(), m_prompt.Area(), m_quick.Area(), m_podsCard.Area(), m_bluetoothPanel.Area(), m_airdrop.panel.Area(), m_airdrop.card.Area()});
                m_dirty |= (changed & 1) != 0;
                drawBar |= showBar && (changed & 2);
                drawPopup |= m_popup.IsVisible() && (changed & 4);
                drawSearch |= m_search.IsVisible() && (changed & 8);
                drawCenter |= m_center.IsVisible() && (changed & 16);
                drawApps |= m_launchpad.IsVisible() && (changed & 32);
                drawNotes |= m_notes.IsVisible() && (changed & 64);
                drawSettings |= m_settingsWindow.IsVisible() && (changed & 128);
                drawTabs |= m_switcher.IsVisible() && (changed & 256);
                drawWindows |= m_overview.IsVisible() && (changed & 512);
                drawBanner |= m_banner.IsVisible() && (changed & 1024);
                drawGallery |= m_gallery.IsVisible() && (changed & 2048);
                drawFolder |= m_folder.IsVisible() && (changed & 4096);
                drawMessage |= m_message.IsVisible() && (changed & 8192);
                drawTray |= m_tray.IsVisible() && (changed & 16384);
                drawPrompt |= m_prompt.IsVisible() && (changed & 32768);
                drawQuick |= m_quick.IsVisible() && (changed & 65536);
                drawPods |= m_podsCard.IsVisible() && (changed & 131072);
                drawBluetooth |= m_bluetoothPanel.IsVisible() && (changed & 262144);
                drawAir |= m_airdrop.panel.IsVisible() && (changed & 524288);
                drawTransfer |= m_airdrop.card.IsVisible() && (changed & 1048576);
            }
        }
        m_smooth.Mark(Evenness::kLook);
        const bool drewShell = m_dirty || drawBar || drawPopup || drawSearch || drawCenter || drawApps || drawNotes || drawSettings || drawTabs || drawWindows || drawBanner || drawGallery || drawFolder || drawMessage || drawTray || drawPrompt || drawQuick || drawPods || drawBluetooth || drawAir || drawTransfer, drew = drewShell || drawClock || drawMusic || drawIsland || drawCards || drawSide;
        // The hand of a clock doesn't need every frame.
        if (drewShell || m_pulls.IsBusy() || m_overview.IsBusy() || m_side.IsBusy() || m_clock.IsBusy() || m_music.IsBusy() || m_cards.IsBusy() || m_island.IsBusy()) {
            m_busyAt = now;
        }
        // For the log: something that keeps it awake for nothing can't be seen from outside.
        if (drew || now - m_busyAt > 0.7 || now - m_mouseAt < 0.7) {
            m_awakeFor = 0;
        } else if (++m_awakeFor == 6000) {
            Log(Format(L"Awake for nothing: %d%d%d%d%d%d%d", m_pulls.IsBusy(), m_overview.IsBusy(), m_side.IsBusy(), m_clock.IsBusy(), m_music.IsBusy(), m_cards.IsBusy(), m_island.IsBusy()));
        }
        HRESULT hr = S_OK;
        PCWSTR what = L"Dock";
        if (m_dirty) {
            hr = DrawDock();
        }
        if (SUCCEEDED(hr) && drawBar) hr = m_bar.Draw(*m_glass), what = L"Bar";
        if (SUCCEEDED(hr) && drawSide) hr = m_side.Draw(*m_glass), what = L"Side";
        if (SUCCEEDED(hr) && drawIsland) hr = m_island.Draw(*m_glass), what = L"Island";
        if (SUCCEEDED(hr) && drawPopup) hr = m_popup.Draw(*m_glass), what = L"Popup";
        if (SUCCEEDED(hr) && drawSearch) hr = m_search.Draw(*m_glass), what = L"Search";
        if (SUCCEEDED(hr) && drawCenter) hr = m_center.Draw(*m_glass), what = L"Center";
        if (SUCCEEDED(hr) && drawApps) hr = m_launchpad.Draw(*m_glass), what = L"Apps";
        if (SUCCEEDED(hr) && drawNotes) hr = m_notes.Draw(*m_glass), what = L"Notes";
        if (SUCCEEDED(hr) && drawSettings) hr = m_settingsWindow.Draw(*m_glass), what = L"Settings";
        if (SUCCEEDED(hr) && drawTabs) hr = m_switcher.Draw(*m_glass), what = L"Tabs";
        if (SUCCEEDED(hr) && drawBanner) hr = m_banner.Draw(*m_glass), what = L"Banner";
        if (SUCCEEDED(hr) && drawWindows) hr = m_overview.Draw(*m_glass), what = L"Windows";
        if (SUCCEEDED(hr) && drawClock) hr = m_clock.Draw(*m_glass), what = L"Clock";
        if (SUCCEEDED(hr) && drawMusic) hr = m_music.Draw(*m_glass), what = L"Music";
        if (SUCCEEDED(hr) && drawCards) hr = m_cards.Draw(*m_glass), what = L"Cards";
        if (SUCCEEDED(hr) && drawGallery) hr = m_gallery.Draw(*m_glass), what = L"Gallery";
        if (SUCCEEDED(hr) && drawFolder) hr = m_folder.Draw(*m_glass), what = L"Folder";
        if (SUCCEEDED(hr) && drawMessage) hr = m_message.Draw(*m_glass), what = L"Message";
        if (SUCCEEDED(hr) && drawTray) hr = m_tray.Draw(*m_glass), what = L"Tray";
        if (SUCCEEDED(hr) && drawPrompt) hr = m_prompt.Draw(*m_glass), what = L"Prompt";
        if (SUCCEEDED(hr) && drawQuick) hr = m_quick.Draw(*m_glass), what = L"Quick";
        if (SUCCEEDED(hr) && drawPods) hr = m_podsCard.Draw(*m_glass), what = L"AirPods";
        if (SUCCEEDED(hr) && drawBluetooth) hr = m_bluetoothPanel.Draw(*m_glass), what = L"Bluetooth";
        if (SUCCEEDED(hr) && drawAir) hr = m_airdrop.panel.Draw(*m_glass), what = L"AirDrop";
        if (SUCCEEDED(hr) && drawTransfer) hr = m_airdrop.card.Draw(*m_glass), what = L"Transfer";
        m_smooth.Mark(Evenness::kDraw);
        if (SUCCEEDED(hr) && drew) hr = m_glass->Commit(), what = L"all";
        m_smooth.Mark(Evenness::kCommit);
        if (FAILED(hr)) {
            // The driver was updated or restarted, for example.
            Log(Format(L"Drawing failed: %s 0x%08X, device 0x%08X", what, hr, m_glass->DeviceState()));
            LoseGlass();
            m_retryAt = now + 0.5;
        } else if (m_appearAt) {
            Appear();
        }
    }

    // An alarm, over what fills the screen.
    void DrawAlone(double now, float dt) {
        GameMode(false);
        bool draw = m_banner.Step(dt);
        draw |= m_airdrop.card.Step(dt);
        if (m_canCapture && now >= m_captureAt) {
            draw |= m_glass->Capture({m_banner.Area(), m_airdrop.card.Area()}) != 0;
        }
        HRESULT hr = draw && m_banner.IsVisible() ? m_banner.Draw(*m_glass) : S_OK;
        if (SUCCEEDED(hr) && draw && m_airdrop.card.IsVisible()) {
            hr = m_airdrop.card.Draw(*m_glass);
        }
        if (SUCCEEDED(hr) && draw) {
            hr = m_glass->Commit();
            m_busyAt = now;
        }
        if (FAILED(hr)) {
            LoseGlass();
            m_retryAt = now + 0.5;
        } else if (!m_banner.IsVisible() && !m_airdrop.card.IsVisible()) {
            m_glass->StopCapture();
            m_fullscreenAt = now;  // The memory is given back in a moment.
        }
    }

    // What doesn't have to be done for every frame.
    // One thing after another, each in a picture of its own.
    static constexpr int kSlowSteps = 7;
    void Slow(int step, bool tray) {
        switch (step) {
            case 0:
                // An antivirus can be busy with a new file, so it's tried for a while.
                if (g_settings.hideTaskbar && !m_canHideTaskbar && !m_keepTaskbar && !g_testDraw && m_watcherTries < 20 && Seconds() >= m_watcherAt) {
                    m_watcherAt = Seconds() + 3;
                    m_watcherTries++;
                    m_canHideTaskbar = taskbar::SpawnWatcher();
                }
                if (g_settings.hideTaskbar && m_canHideTaskbar && !tray) {
                    taskbar::Hide();
                }
                break;
            case 1:
                if (!g_testDraw) {
                    m_pulls.Look(AllWindows(true));
                }
                break;
            case 2: {
                if (!g_testDraw && m_glassCursor.Look(g_settings.cursor)) {
                    g_settings.cursor = m_was.cursor = false;
                    g_settings.Save();
                    m_settingsWindow.cursorCrashed = true;
                }
                m_settingsWindow.cursorOther = m_glassCursor.other;
                // It can't see our windows by itself when they're left out of captures.
                m_cursorWindow = FindWindowW(L"FurtherisCursor", nullptr);  // It may have been started again.
                const bool share = m_canCapture && !m_posing && SeenByOthers() != 2 && m_glassCursor.IsRunning();
                if (share != pictures::g_wanted) {
                    pictures::g_wanted = share;
                    InvalidateAll();
                }
                break;
            }
            case 3:
                Ringing();
                KeepNotes();
                KeepCall();
                focus::Look();
                LookAtFolders();
                break;
            case 4:
                KeepTray();
                break;
            case 5:
                KeepWeather();
                if (g_settings.updates && Seconds() > m_updateAt) {
                    m_updateAt = Seconds() + 24 * 3600;
                    LookForUpdates(false);
                }
                m_bar.SetNews(g_settings.notifications && !m_notes.IsOpen() && m_notes.HasNew());
                if (!m_appsLoaded && g_settings.launchpad && Seconds() > m_startedAt + 6) {
                    m_appsLoaded = true;
                    m_launchpad.Load();
                }
                LookAtWallpaper();
                break;
            case 6:
                if (!m_fullscreen) {
                    KeepOnTop(tray);
                }
                break;
        }
        m_message.off = m_fullscreen || !m_glass;
    }
    void LookAtWallpaper() {
        const double now = Seconds();
        if (now < m_wallpaperAt) {
            return;
        }
        m_wallpaperAt = now + 2;
        if (g_settings.theme == 0 && DarkTheme() != IsDark()) {
            OnMessage(m_window, WM_SETTINGCHANGE, 0, 0);  // Not every program says so.
        }
        std::wstring stamp = WallpaperStamp();
        if (stamp != m_wallpaper && m_glass) {
            m_wallpaper = std::move(stamp);
            m_glass->WallpaperChanged();
            m_clock.Invalidate();
            m_music.Invalidate();
            m_cards.Invalidate();
            InvalidateAll();
        }
    }
    void KeepOnTop(bool tray) {
        if (!tray) {
            const bool up = StayOnTop(m_window, m_inputRect);
            if (StayOnTop(m_input, m_inputRect) || up) {
                // These are above the dock.
                for (HWND window : {m_pulls.Minis(), m_badges.IsShown() ? m_badges.Window() : nullptr}) {
                    if (window) {
                        SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
                    }
                }
            }
        }
        if (m_side.IsShown() && StayOnTop(m_side.Window(), m_side.Column())) {
            m_side.Raise();
        }
        const bool raised = g_settings.menuBar && StayOnTop(m_bar.Window(), m_bar.Area());
        if (g_settings.island && (raised || StayOnTop(m_island.Touch(), m_island.Area()))) {
            m_island.Raise();
        }
    }

    bool StartGlass(double now) {
        auto glass = std::make_unique<Compositor>();
        HRESULT hr = glass->Init(m_monitor);
        if (SUCCEEDED(hr)) hr = glass->Attach(m_window, m_frame.Window(), m_dockSurface);
        if (FAILED(hr)) {
            Log(Format(L"Can't start drawing: 0x%08X", hr));
            m_dockSurface = nullptr;
            m_retryAt = now + 2;
            return false;
        }
        m_glass = std::move(glass);
        m_past.clear();
        LookPast();
        m_scene = std::make_unique<DockScene>(m_glass->Device(), m_glass->painter);
        m_dirty = true;
        m_bar.Lost();
        m_island.Lost();
        m_popup.Lost();
        for (Panel* panel : Panels()) {
            panel->Lost();
        }
        m_message.Lost();
        m_settingsWindow.Lost();
        m_overview.Lost();
        m_side.Lost();
        m_banner.Lost();
        m_podsCard.Lost();
        m_airdrop.Lost();
        m_badges.Lost();
        m_clock.Lost();
        m_music.Lost();
        m_cards.Lost();
        return true;
    }

    HRESULT DrawDock() {
        m_dirty = false;
        if (m_badges.IsShown()) {
            m_scene->PrepareBadges(m_glass->Context(), m_frame, m_items);
            HRESULT hr = m_badges.Draw(*m_glass, [&](GlassPainter&, const Backdrops& back) { m_scene->DrawBadges(m_frame, m_items, back.sharp); });
            if (FAILED(hr)) {
                return hr;
            }
        }
        // Where it was the last time too, as that has to go.
        const RECT now = DockScene::Extent(m_frame, m_items);
        RECT part;
        UnionRect(&part, &now, &m_drawnAt);
        m_drawnAt = now;
        return m_glass->Draw(*m_dockSurface, m_origin, [&](ID3D11RenderTargetView* target, const RECT& area, const Backdrops& back) {
            m_scene->Draw(m_glass->Context(), target, area, m_frame, m_items, back.sharp);
        }, false, &part);
    }

    void Animate(double now, float dt, bool tray) {
        POINT cursor{};
        bool over = false;
        if (GetCursorPos(&cursor)) {
            over = m_down >= 0 || (PtInRect(&m_touchRect, cursor) && IsOurs(m_under.At(cursor)));
        }
        const V2 at = m_frame.Virtual({(float)(cursor.x - m_origin.x), (float)(cursor.y - m_origin.y)});

        // Sliding away, and back when the cursor gets to the edge.
        const bool atEdge = at.y >= m_frame.height - 2 && at.y <= m_frame.height && at.x >= 0 && at.x < m_frame.width;
        if (over || atEdge || m_previews.IsOpen()) {
            m_awakeUntil = now + (over || m_previews.IsOpen() ? 0.35 : 0.7);
        }
        const bool away = tray || (g_settings.autoHide && now > m_awakeUntil && !m_popup.IsOpen() && now > m_startedAt + 2);
        const float gone = away ? 1.0f : 0.0f;
        if (!m_away.IsAt(gone, 0.001f)) {
            m_away.Step(gone, 260, 31, dt);
            m_dirty = true;
        } else {
            m_away = {gone, 0};
        }
        m_frame.drop = m_away.x * (m_frame.metrics.icon + 2 * m_frame.metrics.pad + 44 * m_frame.scale);

        StartDrag(cursor);
        const bool magnify = over && !m_dragging && !away;
        if (magnify && !m_popup.IsOpen()) {
            m_dirty |= at.x != m_cursor;
            m_cursor = at.x;
        }
        const float target = magnify ? 1.0f : 0.0f;
        if (!m_amount.IsAt(target, 0.001f)) {
            m_amount.Step(target, 420, 38, dt);
            m_dirty = true;
        } else {
            m_amount = {target, 0};
        }

        std::vector<float> width, presence;
        for (auto& item : m_items) {
            const float to = item.leaving ? 0.0f : 1.0f;
            if (!item.presence.IsAt(to, 0.002f)) {
                item.presence.Step(to, 260, 30, dt);
                m_dirty = true;
            } else {
                item.presence = {to, 0};
            }
            if (!item.shift.IsAt(0, 0.2f)) {
                item.shift.Step(0, 380, 36, dt);
                m_dirty = true;
            } else {
                item.shift = {};
            }
            m_dirty |= DockScene::Bounce(item, now) > 0;
            width.push_back(item.separator ? 0.14f : 1.0f);
            presence.push_back(std::clamp(item.presence.x, 0.0f, 1.1f));
        }
        if (std::erase_if(m_items, [](const DockItem& item) { return item.leaving && item.presence.x < 0.01f; })) {
            m_down = -1;
            m_dragging = false;
            m_dirty = true;
            Measure();
            return Animate(now, 0.0005f, tray);
        }

        m_frame.layout = LayoutDock(m_frame.metrics, width, presence, (m_frame.width + (m_frame.side == DockSide::kBottom || !g_settings.menuBar ? 0 : m_bar.Height())) / 2, m_cursor, m_amount.x);
        if (m_dragging) {
            Drag(at);
        }
        m_frame.dragged = m_dragging ? m_down : -1;

        int hovered = over && !m_dragging && !m_popup.IsOpen() ? DockHit(m_frame.layout, at.x) : -1;
        if (hovered >= 0 && (m_items[hovered].separator || m_items[hovered].leaving)) {
            hovered = -1;
        }
        m_hovered = hovered;
        for (size_t i = 0; i < m_items.size(); i++) {
            const float pressed = (int)i == m_down && m_down == hovered ? 1.0f : 0.0f;
            m_dirty |= pressed != m_items[i].pressed;
            m_items[i].pressed = pressed;
        }
        if (hovered >= 0) {
            m_dirty |= hovered != m_frame.hovered;
            m_frame.hovered = hovered;
        } else if (m_frame.hovered >= (int)m_items.size()) {
            m_frame.hovered = -1;
        }
        const float label = hovered >= 0 && !m_previews.IsOpen() ? 1.0f : 0.0f;
        if (!m_labelShown.IsAt(label, 0.004f)) {
            m_labelShown.Step(label, 700, 52, dt);
            m_dirty = true;
        } else {
            m_labelShown = {label, 0};
        }
        m_frame.label = std::clamp(m_labelShown.x, 0.0f, 1.0f);
        m_frame.dark = IsDark();
        m_frame.pictures = !g_testDraw;
        m_frame.time = now;
        m_frame.refraction = g_settings.refraction / 100;
        m_frame.clearness = g_settings.clearness / 100;
        m_frame.iconStyle = icon_styles::Current();
        const auto& tint = clock_face::kTints[g_settings.iconTint];
        m_frame.iconTint = g_settings.iconTint ? icon_styles::Rgb{tint.r, tint.g, tint.b} : icon_styles::WindowsColor();

        // Clicks are taken where the glass is, and by magnified icons.
        float top = m_frame.PanelTop();
        if (over && !m_dragging) {
            top = std::min(top, m_frame.IconBottom() - m_frame.metrics.icon * (1 + (m_frame.metrics.magnify - 1) * m_amount.x));
        }
        const Box touch = m_frame.Real(Box{m_frame.layout.left, std::min(top, m_frame.height), m_frame.layout.right, m_frame.height});
        RECT input{m_origin.x + (LONG)std::floor(touch.left), m_origin.y + (LONG)std::floor(touch.top), m_origin.x + (LONG)std::ceil(touch.right), m_origin.y + (LONG)std::ceil(touch.bottom)};
        const bool nothing = input.top >= input.bottom || input.left >= input.right;
        if (nothing) {
            input = {m_screenRect.left, m_screenRect.bottom + 4, m_screenRect.left + 1, m_screenRect.bottom + 5};  // Nothing to click on.
        }
        // Moving a window can take longer than a picture is there. So when the dock starts to
        // grow or to slide, it gets all the room it can need, and that's given back at the end.
        m_touchRect = input;
        const bool still = m_amount.x == 0 && (m_away.x == 0 || m_away.x == 1);
        if (!still && m_away.x < 1) {
            RECT both;
            UnionRect(&both, &input, &m_inputRect);
            if (EqualRect(&both, &m_inputRect) || nothing) {
                input = m_inputRect;
            } else {
                const float drop = std::exchange(m_frame.drop, 0.0f), room = m_frame.metrics.icon * m_frame.metrics.magnify;
                const Box most = m_frame.Real(Box{m_frame.layout.left - room, std::max(0.0f, std::min(m_frame.PanelTop(), m_frame.IconBottom() - room)), m_frame.layout.right + room, m_frame.height});
                m_frame.drop = drop;
                const RECT all{m_origin.x + (LONG)std::floor(most.left), m_origin.y + (LONG)std::floor(most.top), m_origin.x + (LONG)std::ceil(most.right), m_origin.y + (LONG)std::ceil(most.bottom)};
                UnionRect(&input, &m_touchRect, &all);
                IntersectRect(&input, &input, &m_screenRect);
            }
        }
        if (!EqualRect(&input, &m_inputRect)) {
            m_smooth.Mark(Evenness::kDock);
            m_inputRect = input;
            SetWindowPos(m_input, nullptr, input.left, input.top, input.right - input.left, input.bottom - input.top,
                         SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOREDRAW);
            m_smooth.Mark(Evenness::kPlace);
        }
    }

    // ---- Moving icons ----

    void StartDrag(POINT cursor) {
        if (m_dragging || m_down < 0 || m_down >= (int)m_items.size() || m_items[m_down].IsFixed()) {
            return;
        }
        const float dx = (float)(cursor.x - m_downAt.x), dy = (float)(cursor.y - m_downAt.y);
        if (dx * dx + dy * dy > 64 * m_frame.scale * m_frame.scale) {
            m_dragging = true;
            ClosePreviews(1);
            m_dirty = true;
        }
    }

    void Drag(V2 at) {
        m_dirty |= at.x != m_frame.dragAt.x || at.y != m_frame.dragAt.y;
        m_frame.dragAt = at;
        m_frame.dragOut = at.y < m_frame.PanelTop() - 70 * m_frame.scale;
        const int last = (int)std::count_if(m_items.begin(), m_items.end(),
                                            [](const DockItem& item) { return !item.separator && !item.app.trash && !item.mini && !item.folder; }) - 1;
        const int to = m_frame.dragOut ? m_down : std::clamp(DockTarget(m_frame.layout, at.x), 0, std::max(0, last));
        if (to == m_down) {
            return;
        }
        // The others make room, from where they are now.
        std::vector<float> was;
        for (size_t i = 0; i < m_items.size(); i++) {
            was.push_back(m_frame.layout.slots[i].left + m_items[i].shift.x);
        }
        auto move = [&](auto& list) {
            auto from = list.begin() + m_down, target = list.begin() + to;
            if (m_down < to) {
                std::rotate(from, from + 1, target + 1);
            } else {
                std::rotate(target, from, from + 1);
            }
        };
        move(m_items);
        move(was);
        for (size_t i = 0; i < m_items.size(); i++) {
            m_items[i].shift.x = was[i] - m_frame.layout.slots[i].left;
        }
        m_down = to;
        m_dirty = true;
    }

    void Drop() {
        DockItem& item = m_items[m_down];
        item.shift.x = m_frame.dragAt.x - (m_frame.layout.slots[m_down].left + m_frame.layout.slots[m_down].right) / 2;
        if (m_frame.dragOut) {
            item.shift = {};
            if (item.app.pinned) {
                item.app.pinned = false;
                item.leaving = item.app.windows.empty();
            }
        } else {
            // Stays if it's put among those that stay.
            for (size_t i = m_down + 1; i < m_items.size(); i++) {
                item.app.pinned |= m_items[i].app.pinned;
            }
        }
        m_dragging = false;
        SavePins();
    }

    // ---- Previews ----

    void ClosePreviews(double pause) {
        m_previews.Close();
        m_previewKey.clear();
        m_previewBlockedUntil = Seconds() + pause;
    }

    void UpdatePreviews(double now) {
        POINT cursor;
        GetCursorPos(&cursor);
        const bool wanted = m_hovered >= 0 && !m_overview.IsVisible() && !m_items[m_hovered].app.windows.empty() && !m_dragging && m_down < 0 &&
                            !m_popup.IsOpen() && now > m_previewBlockedUntil;
        if (wanted) {
            const DockItem& item = m_items[m_hovered];
            if (item.app.key != m_previewKey) {
                m_previewKey = item.app.key;
                m_previewSince = now;
            }
            m_previewSeen = now;
            // At once if the ones of another app are open.
            if (m_previews.IsOpen() || now - m_previewSince > 0.45) {
                const DockSlot& slot = m_frame.layout.slots[m_hovered];
                const float top = m_frame.IconBottom() - m_frame.metrics.icon * m_frame.metrics.magnify - 10 * m_frame.scale;
                const POINT at = AtDock((slot.left + slot.right) / 2, top);
                m_previews.Open(item.app.windows, at.x, at.y, m_screenRect, m_frame.scale, m_frame.side);
            }
        } else if (m_previews.IsOpen()) {
            if (m_previews.Contains(cursor)) {
                m_previewSeen = now;
            } else if (now - m_previewSeen > 0.3) {
                ClosePreviews(0);
            }
        } else {
            m_previewKey.clear();
        }
    }

    bool m_canHideTaskbar;
    const bool m_keepTaskbar;
    int m_watcherTries = 0;
    double m_watcherAt = 0;
    bool m_quit = false;
    HWND m_window = nullptr, m_input = nullptr;
    HWND m_filling = nullptr;  // The window that fills the screen.
    int m_fillLines = 0;
    double m_appearAt = 0;     // Since when everything is made ready to be shown again, or 0.
    HMONITOR m_monitor = nullptr;
    RECT m_screenRect{}, m_inputRect{};
    RECT m_touchRect{};  // Where the dock really is. The window that takes the clicks can be larger.
    POINT m_origin{};
    std::unique_ptr<Compositor> m_glass;
    std::unique_ptr<Surface> m_dockSurface;
    RECT m_drawnAt{};
    std::vector<HWND> m_past;  // What the glass looks past.
    HWND m_cursorWindow = nullptr;
    std::unique_ptr<DockScene> m_scene;
    const double m_startedAt = Seconds();
    HPOWERNOTIFY m_displayNews = nullptr;
    bool m_screenOff = false, m_lockedAway = false;
    double m_retryAt = 0, m_lastTick = 0, m_slowAt = 0, m_targetAt = 0, m_spaceAt = 0, m_trayUntil = 0, m_awakeUntil = 0;
    double m_cycleAt = 0;
    unsigned m_ticks = 0;
    UINT m_taskbarCreated = 0;
    AppWatcher m_apps;
    StatusWatcher m_status;
    Frames m_frames;
    MenuBar m_bar;
    double m_busyAt = 0;
    int m_awakeFor = 0;  // In turns, without anything to show for it.
    POINT m_lastCursor{};
    Popup m_popup;
    SearchPanel m_search;
    ControlCenter m_center;
    Island m_island;
    NoteCards m_noteCards;
    calls::Watcher m_calls;
    calls::Call m_call;
    std::shared_ptr<IconImage> m_callIcon;
    bool m_callsOn = false, m_toastsHidden = false;
    double m_toastsAt = 0;
    Launchpad m_launchpad;
    NotificationCenter m_notes;
    bool m_appsLoaded = false, m_appsWereOpen = false;
    WinKeys m_keys;
    guards::Guards m_guards;
    inside::Host m_notepad{inside::kTargets[0]}, m_explorer{inside::kTargets[1]};
    inside::Early m_early;
    double m_insideAt = 0, m_wallpaperAt = 0, m_mouseAt = 0, m_forwardUntil = 0;
    int m_insideStep = 0, m_slowStep = kSlowSteps - 1;
    bool m_alone = false;  // A game has the screen for itself.
    bool m_inGame = false;  // Or just fills it.
    Evenness m_smooth{L"Desktop"};
    Under m_under;
    std::wstring m_wallpaper;
    Previews m_previews;
    cursor::Host m_glassCursor;
    ClockWidget m_clock;
    MusicWidget m_music;
    Cards m_cards;
    WidgetGallery m_gallery;
    MessagePanel m_message;
    tray::Host m_trayHost;
    tray::Pins m_pins;
    std::vector<tray::Icon> m_shownPins;
    unsigned m_pinSerial = 0;
    bool m_pinsOn = false;
    WeatherWatcher m_weather;
    unsigned m_weatherSerial = 0;
    events::Calendar m_calendar;
    long long m_calendarAt = -1, m_calendarWall = 0, m_ringDay = 0;
    updates::Release m_release;
    std::atomic<bool> m_updating = false;
    double m_updateAt = Seconds() + 90;  // Not while everything starts.
    std::wstring m_home;       // The name of the monitor, or empty for the main one.
    double m_pushedAt = 0, m_fullscreenAt = 0;
    bool m_gaming = false;
    double m_trayTryAt = 0;
    double m_trayLast = Seconds() + 35;  // It isn't put off any longer than this.
    bool m_trayWasOn = false;
    TrayPanel m_tray;
    PromptPanel m_prompt;
    QuickPanel m_quick;
    POINT m_controlsAt{};
    std::wstring m_folderWasOpen;
    FolderPanel m_folder;
    long long m_foldersAt = -1;
    std::vector<std::wstring> m_folders;
    SettingsWindow m_settingsWindow;
    static constexpr UINT kMinimized = WM_APP + 43, kPicked = WM_APP + 44, kUpdate = WM_APP + 45;
    static constexpr int kLastHotKey = 10;
    static constexpr size_t kMinis = 7;
    Pulls m_pulls;
    Layer m_badges;
    Overview m_overview;
    SideList m_sideList;
    SideStrip m_side;
    HWND m_sideFront = nullptr;
    double m_sideAt = 0;
    bool m_sideOn = false, m_sideCovered = false;
    std::map<HWND, std::pair<double, int>> m_movedAside;
    HWND m_room = nullptr;
    std::vector<std::pair<HWND, double>> m_leaving;  // Those that go once they're covered.
    std::vector<HWND> m_silent;
    Switcher m_switcher;
    Clips m_clips;
    Banner m_banner;
    bluetooth::Watcher m_bluetooth;
    AirPodsCard m_podsCard;
    BluetoothPanel m_bluetoothPanel;
    unsigned m_bluetoothSerial = ~0u;
    std::set<uint64_t> m_podsOn;  // Connected ones.
    uint64_t m_podsNew = 0;
    double m_podsNewAt = 0, m_podsCardAt = -100;
    int m_podsRing = -2;
    bool m_podsKnown = false, m_podsWereOpen = false;
    AirDrop m_airdrop;
    schedule::Ringer m_ringer;
    hot_corners::Corners m_corners;
    std::vector<AppItem> m_lastApps;
    double m_openAt = 0, m_pasteAt = 0;
    Settings m_was;
    edges::Space m_topSpace, m_bottomSpace, m_sideSpace;
    std::vector<DockItem> m_items;
    DockFrame m_frame;
    Spring m_amount, m_labelShown, m_away;
    float m_cursor = 0;
    int m_hovered = -1, m_down = -1;
    POINT m_downAt{};
    bool m_dragging = false, m_canCapture = true, m_posing = false;
    int m_filmLooks = 0;
    int m_spaceTries = 0;
    double m_takeAt = 0;
    bool m_spaceTaken = false;
    HWND m_recorder = nullptr;  // Who records the screen right now.
    double m_spaceLookAt = 0, m_poseUntil = 0, m_posedAt = 0, m_captureAt = 0, m_snippingAt = 0;
    std::wstring m_previewKey;
    double m_previewSince = 0, m_previewSeen = 0, m_previewBlockedUntil = 0;
    bool m_dirty = true, m_moving = false, m_fullscreen = false, m_placeAgain = false;
    BOOL(WINAPI* m_getWindowBand)(HWND, DWORD*) = nullptr;
    DWORD(WINAPI* m_waitForClock)(UINT, const HANDLE*, DWORD) = nullptr;
};
