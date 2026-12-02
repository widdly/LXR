# 043 Session Handoff Log — SysEx Kit Dump, Voice-Relative dst over MIDI

**Date**: 2026-12-02
**Working repository**: repository root, local branch `midi-kit-dump` (on `lxr02-sound-ports`). Not pushed.

**Status at end**:
- STM32 + AVR + aggregate firmware build clean.
  - STM .text 215,200; `LxrStm32.bin` 251,080 bytes, verified byte-identical inside `FIRMWARE.BIN` at offset 57,344.
  - AVR flash 56,416 of 57,344 bytes (text 55,930 + data 486).
- `MidiKitDump.c` host-tested (request matching on DIN and USB framing, 469-byte reply, checksum, USB packet split). The lxr-editor side was tested against a simulated LXR.
- **Not hardware-tested.**

## Findings

- **dst over MIDI didn't fit (Session 042 bug):** LFO dst / velocity dst selectors are `modTargets[]` indices up to 210; a CC/NRPN data byte stops at 127. Snare, Clap/Cym and Hihat targets (107..210) could not be sent or received.
- **STM → AVR echo:** `frontPanelSending_sendParameterEcho()` sent the value byte raw. A value above 127 there is a status byte to the AVR parser.
- **USB SysEx is not handled in the ISR:** `usbd_midi_DataOut()` queues SysEx packets (CIN 4–7) into `usb_MidiMessages[]` like other messages. They reach `midiParser_parseMidiMessage()` from the main loop, first byte in `status`, so no ISR work is needed.
- **NRPN 97 dump replaced:** the user did not want the kit sent as ordinary CC/NRPN (Session 041). Its add and remove commits were squashed out of the branch history (backup: `backup/midi-kit-dump-before-squash`).

## Changes

| Commit | Change |
|---|---|
| `7e4080d` | dst voice-relative over Global MIDI: 0 = off, n = n-th target of the voice's section (LFO: its `voi`; velocity: its own voice). `preset_targetSelectorFromRelative()/ToRelative()` (`ParameterArray.c`, section table mirrors AVR `modTargetVoiceOffsets[]`), `globalMidiParser_rxValue()/txValue()`; RX in `globalMidiParser_applyRawParameter()`, TX in `outputControl_serviceMenuTx()`. Parameter echo above 127: STM sends `SEQ_CC 0x74 1` (`FRONT_SEQ_REPORT_PARAM_MSB`) first and the low 7 bits; AVR ORs bit 7 into the next `PARAM_CC`/`PARAM_CC2` |
| `9277589` | SysEx kit dump, `MIDI/MidiKitDump.c`. Request `F0 7D 4C 58 52 01 F7` on DIN or USB; reply to the same port `F0 7D 4C 58 52 02 <ver 1> <count hi,lo> <229 × value hi,lo> <checksum> F7` from `kitEndpointParams[0..229)` (the `.SND` byte layout). Streamed by `kitDump_service()` in the main loop; meanwhile `uart_sendMidi()`/`usb_sendMidi()` drop non-realtime output on that port and the menu TX queue waits. `MIDI_TABLE.md` updated |
| `2308253` | `FIRMWARE.BIN` |

lxr-editor (separate repo, local, `4176099`): Get all uses the SysEx dump; Load/Save use `.SND`; P000 is the default kit; per-voice Load voice / Save voice; dst sent and received voice-relative.

## Hardware Checklist (pending)

1. Editor **Get all** over USB: the editor shows the kit the LXR has loaded (compare a few values and LFO `dst` on Snare/Clap/Hihat).
2. **Get all** over DIN (USB unplugged, DIN in/out to an interface): same result.
3. **Get all** while the sequencer plays with MIDI clock out: clock keeps running, notes may drop for ~150 ms on DIN only.
4. Set LFO 4 `voi` to 5 and `dst` to a Clap/Cym target in the editor: the LXR menu shows that target and the modulation is audible. Change it on the LXR: the editor follows.
5. Velocity `dst` on Hihat (selectors 176..210) from the editor and from the LXR, both directions.
6. LXR menu shows a dst above 127 correctly after an editor edit (the 0x74 echo).
7. Editor **Save** → copy as `Pnnn.SND` to the card → load on the LXR: same sound. Load a card `.SND` in the editor: same values as **Get all** after loading it on the LXR.

```
DATE: 2026-12-02
SESSION GOAL: replace the NRPN kit dump with SysEx; make dst fit 7-bit MIDI
COMPLETED: SysEx kit dump (DIN/USB), voice-relative dst, 8-bit echo to AVR, editor .SND files
VERIFIED ON HARDWARE: no
```
