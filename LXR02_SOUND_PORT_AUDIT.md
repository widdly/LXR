# LXR02_SOUND_PORT_AUDIT

Session 040 plan. Status: **approved and implemented** (commits `0b23a50`..`aa85936`). Durable record: `knowledge_files/log_archive/040_SESSION_HANDOFF_LOG.md`. This file can be deleted.

## Goal

Port the LXR-02 voice-sound changes to Catalyst (`master` @ `54f3356`). Sound engine only: no sequencer, FX bus, UI, or file-format work.

- Source: `erica-synths/lxr-desktop-app` (LXR-02 firmware, STM32F765), `Core/Src/Soundengine/DSPAudio/`.
- Branch: `lxr02-sound-ports` (local only, never pushed).
- One commit per change. A session log and `MEMORY.md` update come last.

## Method

The LXR-02 `DSPAudio/` was diffed file-by-file against Catalyst. Most of the diff is refactoring for the M7 (`IN_ITCM_RAM`/`INDTCM` placement, `fmaf`, the fader ADC, header paths) and is not a sound change. The remaining real changes are listed below.

## In scope

| # | Change | Files | Audible on existing kits | Switch |
|---|--------|-------|-----------------|--------|
| 1 | Filter state NaN guard: zero `s1`/`s2` before each ZDF block if they hold NaN/Inf | `ResonantFilter.c` | No (stops a stuck/silent filter only) | none |
| 2 | `FILTER_OFF` early return in `SVF_calcBlockZDF()` | `ResonantFilter.c/.h` | No (CPU only) | none |
| 3 | Wavetable start phase `0xff<<20` → `0xff<<22` (tri/saw/rec start at 1/4 cycle, matching sine) | `DrumVoice.c`, `Snare.c`, `CymbalVoice.c`, `HiHat.c` | Yes: attack/click of tri/saw/rec voices, and offset mode | `LXR02_OSC_START_PHASE` |
| 4 | Reset FM modulator phase on trigger: drum 1-3 `modOsc`; hihat `modOsc`/`modOsc2` | `DrumVoice.c`, `HiHat.c` | Yes: every FM hit has the same attack | `LXR02_MOD_PHASE_RESET` |
| 5 | Filter output gain `FILTER_GAIN` `0x70ff` → `0x7fff` (+1.07 dB, all filter types except LP2 path, which uses the same define) | `ResonantFilter.h` | Yes: filtered voices slightly louder, more clipping headroom used | `LXR02_FILTER_GAIN` |
| 6 | Drum 1-3: per-sample one-pole smoothing (coef 0.01, about 2 ms) of channel volume and distortion amount | `DrumVoice.c/.h`, `distortion.c/.h` | Only while changing them: removes zipper noise on knob/automation/morph moves | `LXR02_SMOOTH_VOL_DRIVE` |

Switches go in `mainboard/LxrStm32/src/config.h`, default `1` (LXR-02 behaviour). Setting one to `0` restores the Catalyst sound for that change. They are compile-time only, because AVR flash has 774 bytes left (see Risks).

## Out of scope (with reason)

- **Tuning ("improved tuning", LXR-02 1.3).** The LXR-02 change is `REAL_FS` 44002.76 → 44140 Hz, which matches *its* audio clock. On LXR hardware it would detune everything about 5.4 cents sharp. Not portable.
- **Oscillator `midiFreq = 70<<8 | 64` init, filter drive init 0.5 → 0.315, voice distortion init 2 → 0.** These are init values only. Kit load overwrites them through the parameter path. No audible effect.
- **`SVF_setDrive()` float argument.** It needs the LXR-02 hi-res parameter path. The 7-bit LXR range maps to identical values.
- **PWM waveform.** It needs 6 new `PAR_PWM_*` parameters (AVR menu, CC/NRPN tables, kit format, morph), and a new waveform index. In Catalyst, index 6+ are imported samples, so inserting PWM shifts every saved kit that uses samples. Does not fit in 774 bytes of AVR flash. Needs its own session and plan.
- **Triggered pan (`USE_TRIGGERED_PAN`).** LXR-02 latches pan at trigger. That removes the pan zipper but breaks LFO/automation pan sweeps during a note. Pan smoothing is `#if 0` in LXR-02 itself.
- **Master "ecc83" output saturation.** It is a stub in LXR-02 (body commented out, `UNUSED_PAR_GLO_SAT`).
- **FX bus (reverb, delay, compressor, ringmod, tilt EQ), fader volume.** These are not voice sound changes, or need LXR-02 hardware.

## Conflicts with existing Catalyst decisions

- **#4 vs Session 039 Part 2.5.** The hihat modulator re-arm deliberately does *not* reset modulator phase, "so periodic-waveform hat modulators sound exactly as before". #4 resets it (LXR-02 behaviour). The sample re-arm (`osc_resetSamplePlayback`) stays as it is. Phase reset only applies to periodic waveforms. Hence the separate switch.
- **#3/#4 and waveform interpolation (Session 032).** The phase writes happen at trigger, before rendering. The interpolation double-render shares `osc->phase`, so it is unaffected. The `> REC` sample branch is untouched.
- **Drum 1-3 `modOsc` sample branch.** Catalyst already resets sample modulators. #4 only adds the periodic (`<= REC`) branches and keeps the sample branch exactly as it is.

## Risks

- **CPU (#6).** Per drum voice per sample: 2 one-pole updates (2 mul-add). For 3 voices at 44 kHz that is about 0.3 M FPU ops/s, under 1% of 168 MHz. Distortion is already per-sample. Measurable only on hardware.
- **RAM (#6).** 3 voices × 2 `OnePoleFilter` (8 B) = 48 B in CCM. CCM has about 26 KB free.
- **NaN test (#1).** `-ffast-math` lets GCC fold `x != x` to false, so the LXR-02 version may be a no-op here. Use an exponent-bit test through `memcpy` to `uint32_t` instead.
- **AVR.** Untouched. Size must stay 55,876 + 486 data.
- **Level (#5).** A +1.07 dB louder filtered voice may push already-hot kits into `__SSAT` clipping sooner.
- **Licence.** The LXR-02 source is GPL-3.0-only. Catalyst inherits the Sonic Potions non-commercial licence. The ported fragments are small and derived from shared ancestor code, but a public binary or fork mixes the two licences. Personal use is unaffected. Each commit message names the source file.

## Verification

1. After each commit: `make -C mainboard/LxrStm32 -j8 stm32` builds with no new warnings.
2. At the end: STM `.bss`/`.ccm` sizes vs baseline (`.bss` 76,664, `.ccm` 35,448 + `.ccmz` 2,824). AVR binary unchanged. `make firmware` after sub-builds. `LxrStm32.bin` embedded at offset 57,344.
3. Each switch set to `0` in turn: confirm the build reproduces the baseline STM `.text` for that block, or the closest equivalent.
4. **Hardware (user):**
   - Saw/tri/square kick with offset mode, before and after.
   - FM drum and FM hat retrigger consistency.
   - A volume/distortion knob sweep on Drum 1 while playing: no zipper, no lag.
   - A max-resonance filter sweep: no lock-up.
   - Overall level of filtered voices.

## Decisions needed before implementation

1. Switch defaults: all `1` (LXR-02 sound), or `#3`-`#6` default `0`?
2. Keep #5 (filter +1.07 dB), or drop it?
3. Keep #4 for the hihat despite the Session 039 decision, or apply it to drums 1-3 only?
