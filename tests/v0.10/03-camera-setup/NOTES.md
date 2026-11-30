# 0.10 step 3: the virtual camera sets up its own device (the desktop's password prompt)

- **Result:** ✅ **F10 in nitid and nitid-qt now loads the camera driver itself, after KDE's own password prompt.**
  - **Driver loaded by OBS, with only its "OBS Virtual Camera":** nitid added a "Nitid Camera" device (`/dev/video1`)
    and sent to it; OBS's device was left alone. FFmpeg read 120 frames in 2 s (1920x1080).
  - **Driver not loaded:** nitid-qt loaded it (`/dev/video0` "Nitid Camera"), same result.
  - **Nitid's device already there:** no prompt, the camera starts at once.
  - **Cancel:** "not set up (the password prompt was cancelled, or the password was wrong)", the driver isn't
    loaded, and the player goes on.
  - **Quitting while the prompt is open:** the player exits at once (exit code 0), the prompt closes, and no pkexec
    is left.
  - **The player keeps playing while the prompt is open:** 165 fps at 165 Hz, 0 missed refreshes (14 s in the
    longest wait).
- **Date:** 2026-11-30
- **How to run:**
  - `tests/v0.10/03-camera-setup/run.sh state`
  - `[QUIT_AFTER=8] tests/v0.10/03-camera-setup/run.sh app <nitid|nitid-qt> [binary] [options]`
  - Someone at the computer answers the prompt. The driver state for each case is set by hand first
    (`sudo modprobe -r v4l2loopback`).
- **Release tarball 0.10.2:** the same (H: nitid added its device after the password; I: nitid-qt, Cancel).
- **Full output:** [output-2026-11-30.md](output-2026-11-30.md)

## How it works

- **Who asks for the password:** the desktop, through polkit, as OBS does. Nitid runs
  `pkexec /usr/bin/modprobe v4l2loopback devices=1 exclusive_caps=1 card_label=Nitid Camera`. KDE's polkit agent
  shows the window and checks the password, and only that one command runs as root. Nitid never sees the password and
  never runs as root.
- **If another program already loaded the driver** (OBS, with its own device), Nitid runs
  `pkexec /usr/bin/v4l2loopback-ctl add -n "Nitid Camera" -x 1` instead. This adds a device without touching OBS's.
  Without v4l2loopback-utils, Nitid uses the first loopback device and says which one.
- **Safety:** the command is started directly (`posix_spawn`, no shell), from fixed paths (no PATH lookup), with
  fixed arguments. stdin is `/dev/null`, so there's never a password question in a terminal.
- **Only when asked:** the prompt comes only from F10, the button, or `--camera` with no device. `--camera DEVICE`
  never prompts. `nitid-cli camera` prints the `modprobe` line instead, so scripts never wait on a prompt.
- **Where the code lives:** the shared app core (`apps/core/src/camera_setup.*`, used by `Player::toggle_camera`).
  The engine library only learned to prefer the device labelled "Nitid Camera" (nitid-cli now uses it before OBS's).
- **Checks before prompting:**
  - Is the driver installed for the running kernel? (`modules.dep`.) If not: "install the v4l2loopback-dkms
    package", with no prompt.
  - Is pkexec there? If not: the `sudo modprobe` line.
- **While waiting:** the button is greyed out, the panel says "Waiting for permission (your desktop's password
  prompt)...", and F10 says it is still waiting. The prompt runs in its own thread. After success, Nitid waits up to
  3 s for udev to give this user access to the new device, then starts the camera.

## Found while testing

- **KDE's Cancel returns pkexec's "not authorized" code (127), not "dismissed" (126).** The first message
  ("wrong password, or no password prompt on this desktop") was wrong for a Cancel. It now reads "not set up (the
  password prompt was cancelled, or the password was wrong)". A desktop with no prompt at all (pkexec: "No
  authentication agent found") still gets the `sudo modprobe` line.
- **Two of the Cancel runs were answered with the password instead** (KDE's log: "Dialog accepted"). They passed as
  "load the driver" runs. The Cancel run is case D.
- **Test script fix:** FFmpeg waited forever on a camera whose sender had quit. It is now bounded with `timeout`.

## Not tested

- **The "not installed" message:** the driver is installed here. The check reads `modules.dep`, which picked
  "load the driver" correctly in C and D.
- **A desktop without a polkit agent:** only KDE was tested.
