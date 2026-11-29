# Nitid 0.7 tests

Tests of 0.7: DLSS 5 with several layers, each with its own controls, and screen capture that asks every time. One folder per test,
each with `run.sh`, `NOTES.md` and the dated output. Helpers: [common.sh](common.sh) (the 0.1 helpers, plus where the
DLSS 5 DLL is). NVIDIA's `nvngx_dlssnr.dll` is needed for the DLSS 5 tests and is never committed.

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | Does screen capture ask which screen or window every time (old saved choice ignored)? | ✅ | 2026-11-29 | [01-capture-asks](01-capture-asks/NOTES.md): dialog every time; old token deleted; no persist_mode / restore_token; W / "Change..." picks another while capturing; dialog withdrawn at quit |
