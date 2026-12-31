// What can be changed by the user, kept in %LOCALAPPDATA%\Furtheris\settings.ini.
#pragma once
#include "lang.h"

inline constexpr UINT kSettingsChanged = WM_APP + 91;  // Our windows get it when the file of settings has changed.

struct Settings {
    float size = 42;        // Of an icon, in pixels at 100% scaling.
    float magnify = 50;     // How much icons grow under the cursor, percent.
    float refraction = 100; // How much the glass bends, percent.
    float clearness = 70;   // How clear it is, percent.
    bool iconDark = true;  // Colored icons are dark ones in the dark theme.
    int iconStyle = 0;      // See icon_styles::Style.
    int iconTint = 0;       // 0 = the color of Windows, or one of clock_face::kTints.
    bool barGlass = false;  // A strip of glass behind the menu bar.
    bool weatherSign = true;  // In the menu bar.
    bool updates = true;    // Looks once a day whether there's a newer version.
    bool bigPlayer = false; // In the control center.
    bool pinInk = true;     // Icons of apps in the bar are in its color.
    bool barVeil = false;   // Without it: what's behind gets softer towards the top.
    bool keySign = true;    // The language of the keyboard, if there's more than one.
    bool followScreen = true;  // The dock goes to another monitor when the mouse is pushed against its edge.
    bool gameMode = true;   // Gives memory and the graphics card back while a game has the screen.
    bool ownApps = true;    // Ours instead of what Windows has, which isn't shown.
    bool launchpad = true;  // The Windows key opens all apps.
    bool notifications = true;  // Our own list of them, behind the clock.
    bool wallpaper = false; // Ours, instead of the user's.
    bool tray = true;       // The icons of apps from the taskbar's corner, in our menu bar.
    bool messages = true;   // Messages of other apps on our glass.
    bool ownBars = false;   // Circles in apps that draw their own title bar.
    int dockSide = 0;       // 0 = at the bottom, 1 = on the left, 2 = on the right.
    bool gallery = true;    // Win+W shows all widgets.
    int islandShape = 0;    // 0 = hangs from the edge, 1 = a pill below it.
    bool islandTimers = true;
    bool islandNotes = true;  // What apps say, instead of the banners of Windows.
    bool islandCalls = true;  // The voice channel in Discord.
    bool island = true;     // The black one at the top, with the music and the volume.
    bool airpods = true;    // A card when the case of AirPods is opened nearby.
    bool micSign = true;    // The menu bar tells which app uses the microphone.
    int theme = 0;          // 0 = like Windows, 1 = light, 2 = dark.
    int accent = 0;         // Of theme::kLooks.
    bool autoHide = false;  // The dock slides away when it's not needed.
    bool menuBar = true;
    bool hideTaskbar = true;
    int inScreenshots = 1;  // Where our windows can be seen: 0 nowhere, 1 in screenshots, 2 in recordings
                            // too. Then the glass only bends the wallpaper.
    int language = 0;       // 0 = like Windows, 1 = Polish, 2 = English.
    bool search = true;     // Alt+Space.
    bool files = true;      // Our file manager is the only one: also for Win+E and for folders that apps open.
    bool dialogs = true;    // Our window for opening and saving files.
    bool system = true;     // Win+I opens our settings of Windows.
    bool explorer = false;  // And inside of the File Explorer. It's also the desktop, so only if it's wanted.
    bool notepad = true;    // Our look inside of the Notepad of Windows.
    float notepadGlass = 55;  // How strong that glass is colored, percent.
    bool cursor = true;     // The glass cursor.
    int cursorStyle = 0;    // Arrow, classic, drop, lens.
    float cursorSize = 56;  // At 100% scaling.
    float cursorBlur = 60;  // Motion blur, percent.
    bool clock = false;     // The big clock on the desktop.
    int clockLook = 0;      // Glass digits, stacked, dial, card.
    int clockTint = 0;      // See clock_face::kTints.
    float clockSize = 150;  // Height of the digits at 100% scaling.
    float clockX = 50, clockY = 32;  // Its middle, percent of the screen.
    bool clockDate = true, clockSeconds = true;
    bool music = false;     // What plays now, on the desktop.
    int musicLook = 0;      // See music_face::Look.
    int musicTint = 0;      // Like the clock's.
    float musicSize = 150;  // Height of the card at 100% scaling.
    float musicX = 50, musicY = 62;
    bool musicHides = false;  // When nothing plays.
    int minimize = 1;         // How windows go into the dock: like in Windows, pulled in, made smaller.
    bool minis = true;        // And stay next to the bin as small pictures.
    bool side = false;        // Only the app that's used is there, the others wait on the side.
    int airdrop = 0;          // From phones: 0 = while its window is open, 1 = always from those that have scanned the code.
    bool overview = true;     // Win+Tab shows all windows.
    int tabs = 1;             // Alt+Tab: 0 = the one of Windows, 1 = apps, 2 = windows.
    bool clips = true;        // Keeps what was copied, for Win+V and the search.
    int corners[4] = {};      // What the corners of the screen do, see hot_corners::Action.
    bool frames = true;    // Title bars of our own on other apps' windows.
    bool shots = true;     // Our screenshots and recordings, with the shortcuts of those of Windows.

    static std::wstring Path() {
        return DataFolder() + L"\\settings.ini";
    }

    // Everything that's kept: its name in the file, and between what it can be.
    // Of those with `parts`, that many make a one.
    template <class S, class F>
    static void Each(S& s, F f) {
        f(L"size", s.size, 24, 80);
        f(L"magnify", s.magnify, 0, 100);
        f(L"refraction", s.refraction, 0, 150);
        f(L"clearness", s.clearness, 0, 100);
        f(L"icondark", s.iconDark, 0, 1);
        f(L"iconstyle", s.iconStyle, 0, 3);
        f(L"icontint", s.iconTint, 0, 7);
        f(L"barglass", s.barGlass, 0, 1);
        f(L"pinink", s.pinInk, 0, 1);
        f(L"softbar", s.barVeil, 0, 1);
        f(L"bigplayer", s.bigPlayer, 0, 1);
        f(L"weather", s.weatherSign, 0, 1);
        f(L"updates", s.updates, 0, 1);
        f(L"keysign", s.keySign, 0, 1);
        f(L"followscreen", s.followScreen, 0, 1);
        f(L"gamemode", s.gameMode, 0, 1);
        f(L"insteadapps", s.ownApps, 0, 1);
        f(L"launchpad", s.launchpad, 0, 1);
        f(L"notifications", s.notifications, 0, 1);
        f(L"wallpaper", s.wallpaper, 0, 1);
        f(L"island", s.island, 0, 1);
        f(L"tray", s.tray, 0, 1);
        f(L"messages", s.messages, 0, 1);
        f(L"ownbars", s.ownBars, 0, 1);
        f(L"dockside", s.dockSide, 0, 2);
        f(L"gallery", s.gallery, 0, 1);
        f(L"islandshape", s.islandShape, 0, 1);
        f(L"islandtimers", s.islandTimers, 0, 1);
        f(L"islandnotes", s.islandNotes, 0, 1);
        f(L"islandcalls", s.islandCalls, 0, 1);
        f(L"airpods", s.airpods, 0, 1);
        f(L"micsign", s.micSign, 0, 1);
        f(L"theme", s.theme, 0, 2);
        f(L"accent", s.accent, 0, 6);
        f(L"autohide", s.autoHide, 0, 1);
        f(L"menubar", s.menuBar, 0, 1);
        f(L"hidetaskbar", s.hideTaskbar, 0, 1);
        f(L"inscreenshots", s.inScreenshots, 0, 2);
        f(L"frames", s.frames, 0, 1);
        f(L"shots", s.shots, 0, 1);
        f(L"language", s.language, 0, 2);
        f(L"search", s.search, 0, 1);
        f(L"explorer", s.explorer, 0, 1);
        f(L"notepad", s.notepad, 0, 1);
        f(L"notepadglass", s.notepadGlass, 0, 100);
        f(L"cursor", s.cursor, 0, 1);
        f(L"cursorstyle", s.cursorStyle, 0, 3);
        f(L"cursorsize", s.cursorSize, 24, 160);
        f(L"cursorblur", s.cursorBlur, 0, 100);
        f(L"clock", s.clock, 0, 1);
        f(L"clocklook", s.clockLook, 0, 3);
        f(L"clocktint", s.clockTint, 0, 7);
        f(L"clocksize", s.clockSize, 50, 400);
        f(L"clockx", s.clockX, 0, 10000, 100);
        f(L"clocky", s.clockY, 0, 10000, 100);
        f(L"clockdate", s.clockDate, 0, 1);
        f(L"clockseconds", s.clockSeconds, 0, 1);
        f(L"music", s.music, 0, 1);
        f(L"musiclook", s.musicLook, 0, 6);
        f(L"musictint", s.musicTint, 0, 7);
        f(L"musicsize", s.musicSize, 80, 400);
        f(L"musicx", s.musicX, 0, 10000, 100);
        f(L"musicy", s.musicY, 0, 10000, 100);
        f(L"musichides", s.musicHides, 0, 1);
        f(L"files", s.files, 0, 1);
        f(L"dialogs", s.dialogs, 0, 1);
        f(L"system", s.system, 0, 1);
        f(L"minimize", s.minimize, 0, 2);
        f(L"minis", s.minis, 0, 1);
        f(L"side", s.side, 0, 1);
        f(L"airdrop", s.airdrop, 0, 1);
        f(L"overview", s.overview, 0, 1);
        f(L"tabs", s.tabs, 0, 2);
        f(L"clips", s.clips, 0, 1);
        f(L"corner1", s.corners[0], 0, 9);
        f(L"corner2", s.corners[1], 0, 9);
        f(L"corner3", s.corners[2], 0, 9);
        f(L"corner4", s.corners[3], 0, 9);
    }
    template <class V>
    static int Whole(V value, int parts) {
        if constexpr (std::is_same_v<V, float>) {
            return (int)std::lround(value * parts);
        } else {
            return (int)value;
        }
    }

    void Load() {
        *this = Settings();
        Each(*this, [](PCWSTR name, auto& value, int lo, int hi, int parts = 1) {
            const int now = std::clamp((int)GetPrivateProfileIntW(L"dock", name, Whole(value, parts), Path().c_str()), lo, hi);
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(value)>, float>) {
                value = now / (float)parts;
            } else {
                value = now;
            }
        });
        Apply();
    }

    void Save() const {
        Each(*this, [](PCWSTR name, const auto& value, int, int, int parts = 1) {
            WritePrivateProfileStringW(L"dock", name, Format(L"%d", Whole(value, parts)).c_str(), Path().c_str());
        });
    }

    // Works out whether it's dark, for all threads.
    void Apply() const;
};

inline Settings g_settings;
inline std::atomic<bool> g_dark = false;

inline void Settings::Apply() const {
    g_language = language;
    g_accent = accent;
    g_dark = theme == 2 || (theme == 0 && DarkTheme());
}

// While we record the screen ourselves, what's seen in screenshots is on it too.
inline std::atomic<bool> g_recording = false;
inline int SeenByOthers() {
    return g_settings.inScreenshots == 1 && g_recording ? 2 : g_settings.inScreenshots;
}

inline bool IsDark() {
    return g_dark;
}
