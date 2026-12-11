# 0.13 step 1: choosing the sound track

- **Result:** ✅ **The sound track can be chosen at start and switched while playing in nitid and nitid-qt; the
  language chosen carries over to the next file; exports and recordings copy the chosen track.** 19 checks pass.
- **Date:** 2026-12-11 (dev build 0.13.0; RTX 5080, KDE Wayland, 165 Hz)
- **How to run:** `tests/v0.13/01-audio-tracks/run.sh [bin dir]`
  - Test media: `tests/v0.13/make-media.sh` (run by the test if missing) makes `results/media/v0.13/tracks.mkv`:
    English 440 Hz AAC stereo (default), Japanese "Commentary" 880 Hz AAC stereo, Spanish 660 Hz AC-3 5.1.
  - Windows open; don't type. The sound goes only to a null sink the script makes with `pactl` (no root), never to
    the speakers, and is recorded from there. `tests/v0.13/tones.py` lists the tones heard, in order.
- **Full output:** [output-2026-12-11.md](output-2026-12-11.md)

## How it works

- **Engine:** `Engine::audio_tracks()` lists the file's sound streams (language, title, codec, channels, default).
  `select_audio_track(id)` starts a new sound player on that stream at the picture's position: volume, mute, delay,
  speed and pause carry over, and the A/V sync lines it up (one resync). `OpenOptions::audio_track` picks one at
  open; recordings and exports copy the chosen stream, with its language and title tags.
- **Players:** **A** cycles the tracks; the **Audio** button (shown when a file has more than one track) lists them.
  `--audio-track N|LANG` picks one at start. A track chosen by hand (or `--audio-track LANG`) sets the language for
  the next files in the playlist.
- **nitid-cli export --audio-track N|LANG** copies that track.

## Results

| | Check | Result |
|---|---|---|
| A | The track list printed at start; `--audio-track 2 / 3 / ja / spa` in both players | ✅ 440 / 880 / 660 Hz as expected (10 runs) |
| B | Key A twice while playing | ✅ 440 → 880 → 660 Hz at the key times; A/V within 6 ms afterwards |
| C | Japanese chosen in a.mkv, then F8 | ✅ b.mkv starts with the Japanese track |
| D | `nitid-cli export --audio-track` (none, 2, es, 3) | ✅ the right codec, channels, language tag and tone |
| E | Player recording after `--audio-track 3` | ✅ AC-3 5.1, Spanish |

## Found and fixed while testing

- Exports and recordings copied the right stream but without its language tag. The recorder now copies the
  `language` and `title` tags too.

## Not tested

- The Audio menu clicked with the mouse (the same `select_audio_track` call as the key; checked in window captures
  for step 2).
