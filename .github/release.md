**Furtheris is still in beta**, so expect some bugs. [Reports](https://github.com/janu832/furtheris/issues) help a lot.

Open `Furtheris.exe`. It asks about every change, and all of them can be undone. Over an older version, it only updates.

**Fixed**
- With windows on the side, a window that was put there before Furtheris had made room for them came back in another place than its picture, which was seen as a short flicker
- The cover over a window that comes back no longer goes away too early
- A window that comes back from the side is exactly where it was, also when it was snapped to an edge
- Its last picture stays until the app has drawn itself again, so that it isn't seen waking up
- With windows on the side, choosing or saving a file no longer sends away the app that asked for it. If that app is minimized meanwhile, the choice waits and comes back with it
- The search (Alt+Space) no longer stutters while results come in
- A game that fills the screen gets Alt+Space itself. Over a film in a browser it still opens the search
- The gallery of widgets, some widgets and a chart were still blue
- With widgets on the desktop, Furtheris kept its memory on the graphics card during games. Now games get it back
- World clocks have an edge where their face has the color of the card

**Lighter**
- While the screen is off or the computer is locked, Furtheris does nearly nothing. Alarms still ring
- While a film plays and nobody moves anything, the glass looks at the whole screen five times less often
- A clock with seconds or a preview on the side no longer makes the glass look at the whole screen again and again
- Everything written and every icon now shares one drawer on the graphics card, which takes less memory, and icons aren't sent to the card again for each drawing
- Windows of our apps give back most of their memory on the graphics card while they're minimized or wait on the side
- Apps that keep telling about their icon next to the clock don't make the menu bar draw itself again

For Windows 11 (22H2 or newer, 64-bit). The file isn't signed, so Windows may show a warning.
