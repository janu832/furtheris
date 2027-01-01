# Furtheris

**[Website](https://janu832.github.io/furtheris/)** · **[Download (right away, one file)](https://github.com/janu832/furtheris/releases/latest/download/Furtheris.exe)** · [All versions](https://github.com/janu832/furtheris/releases) · [Report a bug](https://github.com/janu832/furtheris/issues) · [Donate](https://ko-fi.com/janu832)

After the download, open `Furtheris.exe`. If Windows shows a warning, click "More info" and "Run anyway".

> [!IMPORTANT]
> **Furtheris is still in beta.** It has mostly run on one PC so far, so expect some bugs. Every change to
> Windows can be undone. If something goes wrong, see [what to do](#if-something-goes-wrong) or
> [report it](https://github.com/janu832/furtheris/issues).

Made by one person and AI. The file isn't signed, so Windows may show a warning when it's opened.

![Windows with Furtheris](site/og.jpg)

A glass shell for Windows 11 (22H2 or newer, x64), in one file. Started for the
first time, it asks about every change to Windows, or takes a yes to all of them. It
installs for one user, without administrator rights. The Windows taskbar is only
hidden: it comes back when Furtheris quits, also after a crash. The wallpaper stays the
user's, unless ours is turned on in settings.

- **Dock**: pinned and open apps, magnification, window previews, icons that
  can be moved, folders, hiding by itself, at the bottom or at a side. Windows are
  pulled into it when they're minimized, and stay there as small pictures. Every icon is on a piece of glass: in color, dark,
  clear or tinted (`src/shell/icon_styles.h` takes any icon apart). Colored ones get
  dark in the dark theme.
- **All windows** at once (Win+Tab), switching with Alt+Tab, and corners of the screen
  that can do something.
- **Island** at the top of the screen: the music with its cover and bars that move with
  the sound, the volume, timers, charging, where the sound goes, notifications, and the voice
  channel in Discord. Pointing at it opens a
  player with the volume of every app, or the time with a calendar (`src/shell/island.h`).
- **Menu bar**: the menus of the app in front, the weather, sound, network, battery, clock,
  and the icons that apps have in the corner of the taskbar (`src/shell/tray.h`). Right
  on the wallpaper, with a sign when an app uses the microphone.
- **All apps** on the whole screen under the Windows key, with search and pages.
- **Notifications** of all apps and a calendar, under the clock or Win+N. They are read
  from where Windows keeps them, without changing anything there.
- **Search** (Alt+Space): apps, files, settings, sums, units, what was copied. The clipboard
  history (Win+V) is only kept in memory.
- **Control center**: Wi-Fi, Bluetooth, screens, Do Not Disturb, the night light, dark mode,
  brightness, sound, music, pictures and films of the screen, each on a piece of glass of its own.
- **AirPods**: a card with the batteries when the case is opened nearby, and the AirPods turning on it (`src/core/airpods.h`).
- **AirDrop** with a phone: it scans a code and uses its browser, on the same
  network (`src/airdrop`). Sending to the phone is newer and less tested than the other way. It's not the one from Apple.
- **Screenshots and recordings** with a bar of our own (`src/shots`).
- **Glass cursor** with motion blur, on by default. It runs in a process of its
  own, and the cursor of Windows comes back when that ends for any reason.
- **Widgets** (Win+W): calendar, weather, stocks, reminders, notes, battery, the load of
  the PC, a timer, a countdown, a picture, the time elsewhere, disks, the moon and the progress of the year, each in three sizes. And a big clock. Glass digits, stacked digits, a dial
  or a card, in eight colors. And what plays now in any app: cover, title, a line
  to jump along, buttons, in glass or in the colors of the cover. Pull them to move them, and a corner to make them bigger.
- **Window frames** for apps with a standard title bar, each can be left out.
- **Windows Notepad** gets our look from inside, through the diagnostics
  interface of its framework (`src/inside`). No file is changed, it can be
  switched off, and it switches itself off if Notepad crashes.
- **Apps of our own**: Notepad with tabs, Preview for pictures and PDFs, Calendar, Weather,
  Clock with alarms and timers, Reminders, Calculator and Activity Monitor. What Windows
  has instead isn't shown next to them, but stays installed.
- **Files** instead of File Explorer: icons, list and columns, new files on top,
  thumbnails, search, a quick look with Space, the bin. Windows itself copies, moves
  and deletes, and everything can be undone. A window of File Explorer that opens
  is replaced from outside (`src/shell/guards.h`); what only Windows can show, like
  the Control Panel, stays with it.
- **Save and open windows** of other apps look like Files too. The dialog of Windows
  stays under ours and gets the answer; if it has controls that ours doesn't know,
  it is shown as it is.
- **System settings** (Win+I) arranged by topic, which change Windows itself. For
  what Windows lets nobody else change there's a link to its own page.

- **Messages** of other apps on glass, if they're plain ones.
- **While a game has the screen**, nothing is drawn, and the memory is given back.

## What goes to the internet

The weather comes from [Open-Meteo](https://open-meteo.com) (CC BY 4.0), which gets the place
rounded to about a kilometer, and the names of cities that are searched for. The stocks widget asks Yahoo for prices, and only if it's on the
desktop. Once a day, GitHub is asked for a newer version (can be switched off). There's nothing else. Files for a phone stay in the local network, encrypted, and nothing
listens there unless AirDrop is open or set to always receive.

Polish and English. The settings are in the menu at the top left.

## If something goes wrong

- Ctrl+Alt+Shift+Q quits Furtheris at once.
- `Furtheris.exe --restore` brings the taskbar and hidden dialogs back.
- The log is in `%LOCALAPPDATA%\Furtheris\log.txt`.

## Pictures of it

`Furtheris.exe --studio` draws everything over the wallpaper, with pretend music.
`--film-dock` and `--film-cursor` save frames. The logo is drawn by `art/logo.py`.

## Building

`./build.sh` makes `build/Furtheris.exe` on Linux or Windows with
`pip install ziglang`. `./test.sh wine` runs the tests on Linux.

Our apps have the icons of the Windows apps they stand in for. They're loaded from the
Windows that Furtheris runs on, so none of them is in this repository or in the `.exe`.
Where there's none, it draws its own (`src/shell/apps.h`, `src/shell/own_apps.h`).

Pictures for the settings and for folders can be put into `res/icons` (the names are in
`src/shell/icon_set.h`). They aren't part of this repository either. Without them, or with
`OWN_ICONS=1`, those are drawn too.

| Folder | What's in it |
| --- | --- |
| `src/setup` | The installer, and how it's undone |
| `src/glass` | Screen capture, the glass shader, drawing |
| `src/shell` | Dock, menu bar, search, control center, settings |
| `src/cursor` | The glass cursor |
| `src/widgets` | The clock, the music and the other widgets |
| `src/frames` | Title bars on other apps' windows |
| `src/apps` | Our own apps, pickers and system settings |
| `src/inside` | What goes into other apps, and what brings it there |
| `src/core` | Settings, languages, small helpers |
| `site` | The website. A new version on `main` puts itself there and into the releases (`.github/workflows/build.yml`) |

More ways to start it: `--run` (without installing), `--setup`, `--uninstall`, `--files [folder]`, `--notes [files]`,
`--view [file]`, `--calendar`, `--weather`, `--clock`, `--reminders`, `--calculator`, `--activity`, `--system [page]`, `--pick 1` to `3` (a picker without a dialog), `--keep-taskbar`, `--test-draw` (for Wine), and
`--render-test`, `--render-cursor`, `--render-clock` and `--render-music`, which draw over a picture
(see `src/shell/render_test.h`).

The screen capture and the glass cursor come from Refractive Glass Cursor by
janu832. Its motion blur is based on Pointer Afterimage Motion Blur by
sidlikesgrapess (Unlicense).

## License

[GPL-3.0](LICENSE), copyright (c) 2026 Janusz (janu832). You can use, change and share it, as long as
what you share is under the same license, with its code. The name Furtheris and its logo
aren't part of that: a changed version needs its own.
