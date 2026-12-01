# 040 Session Handoff Log — LXR-02 Voice Sound Ports

**Date**: 2026-12-02
**Working repository**: repository root, local branch `lxr02-sound-ports` from `master` @ `54f3356`. Not pushed.

**Status at end**:
- STM32 + AVR + aggregate firmware build clean.
  - STM `.text` 212,824 (+352 vs `master`), `.ccmz` 2,872 (+48), `.bss` unchanged.
  - `LxrStm32.bin` 249,104 bytes, verified byte-identical inside `FIRMWARE.BIN` at offset 57,344.
  - AVR untouched: `LxrAvr.bin` 56,362 bytes, the same as `master`.
  - `FIRMWARE.BIN` 306,944 bytes.
- Every switch combination below builds with zero warnings in the touched files.
- **Nothing hardware-tested.**

Plan: root `LXR02_SOUND_PORT_AUDIT.md` (commit `f0f127b`). Its durable content is in this log, so it can be deleted after review.

---

## Session Goal

Port the voice-sound changes of the LXR-02 firmware (`erica-synths/lxr-desktop-app`, STM32F765, GPL-3.0) to Catalyst. Sound engine only. One commit per change.

## Source Comparison Result

Most of the LXR-02 `DSPAudio/` diff is refactoring for the M7: `IN_ITCM_RAM`/`INDTCM`, `fmaf`, header paths, fader ADC. The portable sound changes are the six below.

Not ported, with reasons:
- **`REAL_FS` 44002.76 → 44140 ("improved tuning", LXR-02 1.3).** It matches the LXR-02 I2S clock. On LXR it would be about +5.4 cents sharp.
- **`midiFreq = 70<<8 | 64`, filter drive init 0.315, voice distortion init 0.** Init only. Kit load overwrites them.
- **`SVF_setDrive(float)`.** Hi-res parameter path only. Identical for 7-bit values.
- **PWM waveform.** It needs 6 `PAR_PWM_*` parameters (AVR menu/CC/NRPN/kit/morph). The waveform index collides with imported samples at `OSC_SAMPLE_START` (6). Exceeds the AVR flash budget. Needs its own session.
- **Triggered pan (`USE_TRIGGERED_PAN`).** It would freeze LFO/automation pan for the length of a note.
- **ecc83 master saturation.** Its body is commented out in LXR-02.
- **FX bus, fader volume.** Not voice changes, or LXR-02 hardware only.

## Commits

| Commit | Change | Switch (`config.h`, default 1) |
|---|---|---|
| `f0f127b` | Plan `LXR02_SOUND_PORT_AUDIT.md` | — |
| `0b23a50` | SVF: zero NaN/Inf `s1`/`s2` at the top of each ZDF block (`svf_sanitizeState()`, exponent-bit test because `-ffast-math` folds `x != x`) | none |
| `eb84c76` | SVF: `FILTER_OFF` (type 8, the existing AVR "off" entry) returns before any work. Previously it ran one ZDF sample per block, then hit the switch default. Output is the same | none |
| `031cf22` | Tri/saw/rec trigger start phase `0xff<<20` → `0xff<<22` (1/4 cycle in the `>>22` tables, matching sine) in all four voice files via `OSC_WAVETABLE_START_PHASE` | `LXR02_OSC_START_PHASE` |
| `2c4bd2a` | Drum 1-3 `modOsc` restarts on trigger: sine `0x3ff<<20`, tri/saw/rec `OSC_WAVETABLE_START_PHASE`, sample/noise branch unchanged. Hihat `modOsc`/`modOsc2` phase = 0 after the Session 039 re-arm | `LXR02_MOD_PHASE_RESET` |
| `e4f9d91` | `FILTER_GAIN` 0x70ff → 0x7fff (+1.07 dB, all SVF types incl. LP2) | `LXR02_FILTER_GAIN` |
| `aa85936` | Drum 1-3 per-sample one-pole smoothing (`LXR02_SMOOTH_COEF` 0.01) of `vol` and `distortion.shape`. New `calcDistBlockSmoothed()`. `DrumVoice.volSmooth`/`driveSmooth` | `LXR02_SMOOTH_VOL_DRIVE` |

## Verification

- `make -C mainboard/LxrStm32 stm32` after each commit.
- Switch matrix (`.text`):
  - all off: 212,520. That is `master` + 48 B for the unconditional NaN guard, so the switches restore the prior code size exactly.
  - only start phase: 212,520 (constant change).
  - only mod reset: 212,552.
  - only gain: 212,520.
  - only smoothing: 212,800.
  - all on: 212,824.
- Clean `make clean`, AVR + STM sub-builds, `make firmware`. STM binary embedding confirmed with `cmp`.

## Hardware Checklist (pending)

1. Tri/saw/rec drum with transient offset mode: attack/click, switch 1 vs 0.
2. FM drum 1-3 and FM hihat: identical attack on fast repeats.
3. Drum 1 volume and distortion knob sweep on a long sound: no zipper, no audible lag.
4. Max-resonance, high-drive filter sweeps on every voice: no silent lock-up.
5. Filtered voice level: +1 dB, check hot kits for clipping.
6. CPU headroom: dense pattern, all voices, morph + LFOs. Smoothing adds two `calcOnePole()` calls per sample per drum voice. Estimated under 2%.

## Conflicts Recorded

- `LXR02_MOD_PHASE_RESET` overrides the Session 039 hihat choice ("modulator phase is deliberately NOT reset"). The Session 039 comment block is kept, with a Session 040 note below it.
- Waveform interpolation (Session 032): phase writes happen at trigger, before rendering. Shared-phase behaviour is unchanged.

## Licence Note

The LXR-02 source is GPL-3.0-only. Catalyst carries the Sonic Potions non-commercial licence. Each commit names its LXR-02 source file. A public binary or fork of this branch mixes the two licences.

---

```
DATE: 2026-12-02
SESSION GOAL: port LXR-02 voice sound changes to Catalyst, one commit each
COMPLETED: 6 changes + plan, all build-verified; 4 compile-time switches
VERIFIED ON HARDWARE: no

CHANGES THIS SESSION:
- DSPAudio/ResonantFilter.c/.h: NaN state guard, FILTER_OFF, switchable FILTER_GAIN
- DSPAudio/DrumVoice.c/.h, Snare.c, CymbalVoice.c, HiHat.c: start phase; mod phase reset (drum, hihat)
- DSPAudio/distortion.c/.h, DrumVoice.c/.h: smoothed volume/distortion for drum 1-3
- config.h: LXR02_* switches

KNOWN ISSUES INTRODUCED: none known; CPU cost of smoothing unmeasured
KNOWN ISSUES RESOLVED: SVF NaN latch; tri/saw/rec start phase mismatch

NEXT SESSION RECOMMENDED GOAL: hardware checklist above; then decide PWM (own plan)
BLOCKERS: hardware test

CRITICAL REMINDERS FOR NEXT SESSION:
- Never port LXR-02 REAL_FS; LXR runs at 44002.76 Hz.
- Waveform index 6+ is imported samples; a new waveform needs a kit-format plan.
```
