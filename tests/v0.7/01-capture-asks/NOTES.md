# 0.7 step 1: Screen capture asks which screen or window every time

- **Result:** ✅ **The desktop's dialog opens on every capture**, even after an earlier session remembered a choice.
  - **Old saved choice:** deleted the first time the new version captures.
  - **No new one:** `SelectSources` no longer sends `persist_mode` or `restore_token`.
  - **Changing what is captured:** works during a capture as well. **W** or the **Change...** button in the live control bar opens the dialog again.
  - **Leaving the dialog open:** if Nitid quits or the user switches away while the dialog is open, Nitid withdraws the request (`Request.Close`) and closes the session.
- **Date:** 2026-11-29
- **Versions:** KDE Plasma portal, driver 620.73.04
- **How to run:** `tests/v0.7/01-capture-asks/run.sh`. It opens the dialog twice for 3 s. A person may pick something or ignore it.
  The output holds numbers and D-Bus method names only: nothing captured is saved.
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## What changed

- **Before (0.4–0.6):**
  - `ScreenCaptureOptions::remember` was on by default.
  - The desktop's restore token was kept in `$XDG_STATE_HOME/nitid/screencast-token`, and with it the dialog never opened again.
  - So a user who had once picked a screen could not pick another one.
- **Now:**
  - `remember` is off by default.
  - `--remember-capture` brings back the old behaviour. The 0.4 screen-capture test uses it to run without a person.

## Results

| Run | Old token left | Status | Picked | persist_mode / restore_token sent | Portal calls |
|---|---|---|---|---|---|
| 1 | no | choose a screen or window in the desktop's dialog | no (withdrawn at quit) | 0 | CreateSession SelectSources Start Close Close Close |
| 2 | no | choose a screen or window in the desktop's dialog | no (withdrawn at quit) | 0 | CreateSession SelectSources Start Close Close Close |

- **The three Close calls:** the withdrawn request, the session, and the portal's own close.
- **Manual run with a choice:** in a manual run just before, a person picked a screen 2.6 s after the dialog opened. Capture started, and quitting closed the session.
