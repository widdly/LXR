# 042 Session Handoff Log — Modulation Targets over MIDI, Velocity-Dst Guard

**Date**: 2026-12-02
**Working repository**: repository root, local branch `midi-kit-dump` (on `lxr02-sound-ports`). Not pushed.

**Status at end**:
- STM32 + AVR + aggregate firmware build clean.
  - `LxrStm32.bin` 249,608 bytes, verified byte-identical inside `FIRMWARE.BIN` at offset 57,344.
  - AVR untouched.
- **Not hardware-tested.** The lxr-editor side was tested against a simulated LXR.

## Findings

- **Front-panel `dst` edit:** sends `CC_LFO_TARGET` / `CC_VELO_TARGET` with the resolved parameter number (applied live), plus the menu selector index through `menu_sendSoundParameter()`, which is stored.
- **Global MIDI `dst`:** took only the generic path, where `CC2_TARGET_LFO*`, `CC2_VOICE_LFO*` and the velocity `dst` have no apply case. So a target set over MIDI was stored, never routed, and excluded from TX.
- **Lists match:** AVR `modTargets[]` (`Menu/Cc2Text.c`) and STM `preset_modTargetParams[]` are identical (211 entries).
- **Velocity `dst` as a target is broken:** `PAR_VEL_DEST_1..6` are still in `modTargets[]` (selectors 11, 46, 81, 119, 148, 183). An LFO or velocity aimed at them does arithmetic on a raw parameter number (`modNode_updateValue()` `TYPE_UINT8`). Velocity jumps to unrelated parameters and leaves them modulated.

## Changes

| Commit | Change |
|---|---|
| `b62209e` | `modNode_setDestination()`: `PAR_VEL_DEST_1..6` → `PAR_NONE` for every node. `modTargets[]` entries kept so saved selector indices don't shift |
| `555ba38` | `frontParser_applyLfoTarget()` / `frontParser_applyVelocityTarget()` extracted from the front-panel handlers (behaviour unchanged). `globalMidiParser_applyRawParameter()` resolves and applies received `dst` through them. TX exclusion of the 18 selectors removed (menu TX and NRPN 97 dump include them). `MIDI_TABLE.md` "Modulation targets" |
| `e6405f0` | `FIRMWARE.BIN` (built while the NRPN 97 dump existed, so this image still answers NRPN 97) |

## Hardware Checklist (pending)

1. Editor: set LFO 1 `dst` to Drum 1 `coa` with `mod` up → pitch wobbles. Change it in the editor → the LXR menu shows the same target, and the modulation moves.
2. LFO `voi` change in the editor → `dst` follows to the same kind of target on the new voice (or `off`), matching the LXR.
3. Velocity `dst` set in the editor → velocity modulates it.
4. On the LXR, set an LFO `dst` to a velocity `dst` entry → no modulation (the guard), and nothing else changes.
5. **Get** after a kit load includes `voi`/`dst`.
6. Normal/temp pattern switching and kit reload keep the targets.

```
DATE: 2026-12-02
SESSION GOAL: make LFO/velocity destinations editable over MIDI; stop velocity dst being a target
COMPLETED: guard, MIDI apply + TX, editor dst/voi controls
VERIFIED ON HARDWARE: no

KNOWN ISSUES INTRODUCED: none known
KNOWN ISSUES RESOLVED: MIDI-received targets not applied; velocity-dst modulation chaos

NEXT SESSION RECOMMENDED GOAL: hardware checklist above
BLOCKERS: hardware test

CRITICAL REMINDERS FOR NEXT SESSION:
- Never remove or reorder modTargets[] entries: saved kits store selector indices.
- AVR modTargets[] and STM preset_modTargetParams[] must stay identical.
```
