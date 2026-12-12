# 0.14 step 1: the desktop's media controls (MPRIS)

- **Result:** ✅ **Both players show up on the session bus as MPRIS players with the right name, icon, title,
  length and file; every request works (Pause, Play, PlayPause, Stop, Seek, SetPosition, Volume, Rate, Next,
  Previous, OpenUri, Quit); the desktop gets PropertiesChanged and Seeked signals; everything works while the window
  is minimized; `--no-mpris` turns it off.** All checks pass.
- **Date:** 2026-12-12 (dev build 0.14.0; RTX 5080, driver 620.85.02, KDE Plasma Wayland, 165 Hz)
- **How to run:** `tests/v0.14/01-mpris/run.sh [bin dir]` (windows open; don't type; uses the real session bus,
  like the desktop does; sound to a null sink; settings and positions in private folders). Needs `busctl`, `gdbus`,
  `qdbus6` (KWin's scripting minimizes only the test's own window).
- **Full output:** [output-2026-12-12.md](output-2026-12-12.md)

## How it works

- `apps/core/src/mpris.*`, used by both players through `Player` (`enable_mpris`). Bus name
  `org.mpris.MediaPlayer2.nitid.instance<pid>`, object `/org/mpris/MediaPlayer2`, the `org.mpris.MediaPlayer2` and
  `.Player` interfaces, Properties and Introspectable. `DesktopEntry` is `nitid` / `nitid-qt` (the icon).
- **Its own thread and D-Bus connection** (libdbus loaded at run time, like libnitid does for the screen-capture
  portal): the desktop always gets an answer at once. The player publishes its state once per frame; requests are
  queued and the player runs them on its own thread before the next frame, through the same code as the keys
  (Pause / Play = the pause key, Next / Previous = F8 / F7, ...). Each one is printed ("Media controls: Pause").
- **Signals:** PropertiesChanged when the status, the file, the volume, the speed or previous / next change; Seeked
  when the position jumps (a seek by any means: keys, the seek bar, chapters, MPRIS).
- **Choices:** Stop pauses and goes back to the start. A rate of 0 pauses (as MPRIS says). `SetPosition` for a file
  that is no longer open is ignored (as MPRIS says). `OpenUri` takes local `file://` URLs only. `CanRaise` is false
  (Wayland doesn't let an app raise its own window without a token).
- No session bus (a container, a plain TTY): one line, "Media controls (MPRIS): unavailable: ...", and the player
  works as before. It never starts a bus.

## Results

| | Check | Result |
|---|---|---|
| A | On the bus, what the desktop shows, both players | ✅ `Nitid` / `nitid`, `Nitid Qt` / `nitid-qt`; title `long`, length 60 s, `file://` URL, Playing, previous no / next yes, position moving |
| B | Every request | ✅ Pause (position stays), Play, Seek +10 s, SetPosition 30 s (and one for another file ignored), Volume 0.5, Rate 1.5 (the player's "Speed 1.5x"), Next / Previous (title, previous / next), PlayPause ×2, Stop (paused at 0), OpenUri with `%20`; an `http://` URL refused with a clear error |
| C | Signals | ✅ PropertiesChanged (Paused; the Metadata of the next file), Seeked |
| D | Window minimized | ✅ playing on (440 Hz heard), Pause answered at once and the sound stops, Play |
| E | Quit; `--no-mpris` | ✅ exits with code 0 and leaves the bus; not on the bus |

Before this step, the protocol was also checked on a private bus with a small test program (all properties, errors
for read-only / unknown properties, the signals).

## Found and fixed while testing

- **nitid-qt stopped while its window was minimized** (also in 0.13.0): Qt stops drawing a window that isn't shown,
  and nitid-qt played frames only when Qt drew one. So requests from the desktop waited until the window came back,
  the picture stopped, and the sound, which went on, fell silent for good once the window came back (236 resyncs).
  nitid-qt now plays on with a thread of its own while Qt doesn't draw: [step 2](../02-minimized/NOTES.md).
- The test's first recordings of the null sink were empty (`parec` buffers ~2 s; it now uses `--latency-msec=50`).

## Not tested

- KDE's media widget and lock screen themselves (no desktop screenshots): they use these same D-Bus calls. Worth a
  look on screen: the widget should show "Nitid" with its icon, the title and the position.
- A keyboard media key pressed while Nitid has the focus: Nitid maps those keys itself too (0.13). KDE normally
  takes media keys as global shortcuts and sends them to the media player through MPRIS, so the window shouldn't see
  them as well (a pause done twice would cancel itself); not checked, because the tests don't press keys on the
  desktop.
