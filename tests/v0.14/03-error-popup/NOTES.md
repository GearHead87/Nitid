# 0.14 step 3 (0.14.1): a message box when a player can't go on

- **Result:** ✅ **Both players show a message box with the reason and the fix when they can't start and no
  terminal is there to read it; from a terminal nothing changes; a normal start and a missing file show none.**
- **Date:** 2026-12-15 (RTX 5080, KDE Plasma Wayland), the developer build of 0.14.1.
- **How to run:** `tests/v0.14/03-error-popup/run.sh [bin dir]`. Needs zenity (SDL's message box on Wayland). No
  password is asked; sound goes to a private null sink.
- **Full output:** [output-2026-12-15.md](output-2026-12-15.md)

## Why

Started from the app menu, a player that couldn't start (the NVIDIA driver not loaded, or updated without a restart)
closed without a word: the reason went only to the terminal, so the user had to start it from one to find out.

## What changed (small)

- `apps/core/src/fatal_error.*`: `report_fatal()` prints the reason as before and, when neither stdin nor stderr is a
  terminal (the app menu, a file manager), shows it in SDL's message box, in lines of about 70 characters.
- Both players' `main()` catch every error (before: only Nitid's own) and call it. nitid's SDL failures and
  nitid-qt's Qt Vulkan failures now throw instead of printing and returning.
- nitid-qt: an error from the engine on a render thread (the GPU failing while playing) used to end the program
  with no message; it is now kept, the player quits, and `main()` reports it like nitid does.
- Plainer driver messages: no Vulkan driver, no NVIDIA GPU and CUDA not starting now say what Nitid needs and
  "If you just updated the driver, restart the PC."
- A file that doesn't exist (an old "Open with" path) no longer stops the command line: the window opens and says it
  can't open the file, like any other file that can't be played.
- Nothing else pops up: a file that can't be played, a missing runtime, subtitle, recording or camera problems are
  still shown inside the window, and a wrong command-line option is still only printed.

## What it does

| # | Case | Expected | Result |
|---|---|---|---|
| A | No Vulkan driver (`VK_ICD_FILENAMES` pointing nowhere), and no CUDA device (`CUDA_VISIBLE_DEVICES=-1`), started without a terminal, on a private virtual KWin (`kwin_wayland --virtual`, X11 off) so nothing shows on the desktop | A message box with the reason and the fix, short lines; closed, the player exits with 1; the same text in its output | ✅ both players, both failures; longest line 73–84 characters |
| B | No Vulkan driver, from a terminal (`script` gives a pseudo-terminal) | No message box; the text in the terminal; exit 1 | ✅ both players |
| C | Started like the app menu (`systemd-run --user`): a normal start, and a file that doesn't exist | No message box; exit 0; the missing file reported ("Can't open ...: No such file or directory") | ✅ both players |

The message box is checked through zenity's command line (no screenshots). The test closes it by ending zenity:
SDL takes that for a failed zenity and starts it again, so the test repeats until the player has gone. On the
desktop, OK closes it at once: during the first, unfinished version of this test some boxes appeared on the desktop,
the user closed them, and the players exited with 1 straight away (journal).

## Also run (could be affected)

- tests/v0.14/02-minimized (nitid-qt's render threads): all pass.
- tests/v0.13/03-playlist (files on the command line): all pass.
- A wrong option (`--upscale nope`) still exits with 105 and no message box; `--help` 0; unit tests pass.

## Not tested

- **The GPU failing while playing** (device lost): it can't be caused on purpose without a test hook. The code path
  is the same catch and report as at start-up.
- **The message box's look** on the desktop (no desktop screenshots): its text and line lengths are checked.
