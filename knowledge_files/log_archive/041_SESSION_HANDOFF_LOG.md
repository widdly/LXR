# 041 Session Handoff Log — NRPN 97 Kit Dump

**Date**: 2026-12-02
**Working repository**: repository root, local branch `midi-kit-dump` from `lxr02-sound-ports` @ `1270893`. Not pushed.

**Status at end**:
- STM32 + AVR + aggregate firmware build clean.
  - STM `.text` 212,968 (+144 vs `lxr02-sound-ports`).
  - `LxrStm32.bin` 249,248 bytes, verified byte-identical inside `FIRMWARE.BIN` at offset 57,344.
  - AVR untouched (`LxrAvr.bin` 56,362 bytes).
- **Not hardware-tested.** The editor side was tested against a simulated LXR (198 of 198 parameters).

## Goal

Let a MIDI editor (the WebMIDI `lxr-editor`) read the whole kit after a kit load. File loads are not transmitted, so before this an editor only learned values as knobs were turned.

## Design

A Global-channel **NRPN 97** (any data value) requests a dump. The STM marks every sound parameter that has a Global TX address in the Session 039 menu TX queue, with its value from `preset_getCurrentImageKitState()->kitEndpointParams[]`.

`outputControl_serviceMenuTx()` then sends the kit as ordinary CC/NRPN. Reusing the queue gives:
- **Gate:** `txf` C and a Global channel 1–16. The request also needs `rxf` C, which gates all incoming CC/NRPN.
- **Pacing:** one message per main-loop pass, whole-message DIN/USB output, and the CC100/101 = 127 guard.
- **Coalescing:** a pending menu edit and the dump share a slot, and the latest value wins.
- **Addressing:** the 18 target selectors stay excluded (`globalMidiParser_getTxAddress()`).

SysEx was not used. The reply format is the one editors already decode, and no USB SysEx packet code or front-panel flash is needed. Kit names are not included, because they live on the AVR.

## Changes

| File | Change |
|---|---|
| `MIDI/GlobalMidiParser.h` | `GLOBAL_MIDI_NRPN_KIT_DUMP` = 97 |
| `MIDI/GlobalMidiParser.c` | `applySpecialNrpn()` case 97 → `outputControl_queueKitDumpTx()`; include, doc block |
| `MIDI/MidiOutputControl.c/.h` | `outputControl_queueKitDumpTx()` |
| `comms_spec_reference/MIDI_TABLE.md` | NRPN 97 row, valid range, re-transmit exception |

Commits: `ec81490` (code + spec), `3d77d31` (`FIRMWARE.BIN`). Both were squashed out of `midi-kit-dump` in Session 043 (the dump was replaced by SysEx); backup branch `backup/midi-kit-dump-before-squash` still has them.

## Hardware Checklist (pending)

1. Global ch set, `rxf` and `txf` include C. Load a kit, press **Get** in the editor: every voice page fills. The count should be about 198.
2. Repeat during playback and while turning a knob: no stuck notes, no audio glitches, and the knob's latest value wins.
3. With DIN MIDI out connected to another device: the dump also goes there (~0.3 s). Check it doesn't upset that device.
4. With `txf` C off: no reply, and the editor shows its setup hint.

```
DATE: 2026-12-02
SESSION GOAL: let an editor read the current kit over MIDI
COMPLETED: NRPN 97 kit dump via the menu TX queue; editor Get button
VERIFIED ON HARDWARE: no

CHANGES THIS SESSION:
- MIDI/GlobalMidiParser.c/.h, MIDI/MidiOutputControl.c/.h: NRPN 97 dump
- MIDI_TABLE.md: NRPN 97

KNOWN ISSUES INTRODUCED: none known
KNOWN ISSUES RESOLVED: none

NEXT SESSION RECOMMENDED GOAL: hardware checklist above
BLOCKERS: hardware test

CRITICAL REMINDERS FOR NEXT SESSION:
- The dump reply goes to DIN and USB, like menu TX.
- The 18 target selectors are still not exchanged over MIDI.
```
