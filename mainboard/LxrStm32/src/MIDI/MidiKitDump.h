/*
 * MidiKitDump.h
 *
 * SYSEX KIT DUMP  (Session 043)
 * WHAT: answers a SysEx request with the current kit's raw parameter values,
 *       the same bytes a .SND kit file holds after its 8-byte name.
 *         request: F0 7D 4C 58 52 01 F7
 *         reply:   F0 7D 4C 58 52 02 <ver> <count hi> <count lo>
 *                  <count x (value hi, value lo)> <checksum> F7
 *       7D = non-commercial manufacturer id, 4C 58 52 = "LXR".
 *       ver = 1. count = END_OF_KIT_PARAMETERS (229). Each 8-bit value and
 *       the count are split as hi = v >> 7, lo = v & 0x7F. checksum = sum of
 *       every byte from ver up to the last value byte, & 0x7F.
 *       Values come from preset_getCurrentImageKitState()->kitEndpointParams[]
 *       in raw parameter order (index = parameter number, as in .SND).
 *       The reply goes to the port the request came from (DIN or USB).
 * WHY:  lets an editor read every sound parameter, including those with no
 *       CC/NRPN address, in one message, in the hardware's own file format.
 * THREADING: all functions run in the main loop. USB SysEx packets reach
 *       midiParser_parseMidiMessage() through usb_getMidi(), not the ISR.
 * ACCESSORS: midiParser_parseMidiMessage() (kitDump_rx*), main loop
 *       (kitDump_service), uart_sendMidi()/usb_sendMidi()/
 *       outputControl_serviceMenuTx() (kitDump_blocks*).
 */
#ifndef MIDIKITDUMP_H_
#define MIDIKITDUMP_H_

#include "stm32f4xx.h"
#include "MidiMessages.h"

/* Feed one received message. Returns 1 if it was SysEx and is consumed. */
uint8_t kitDump_rxMessage(MidiMsg msg);

/* Stream the pending reply; call once per main-loop pass. */
void kitDump_service(void);

/* 1 while a reply is streaming on that port: other non-realtime output to
   the port must wait or be dropped, so it cannot split the SysEx. */
uint8_t kitDump_blocksDin(void);
uint8_t kitDump_blocksUsb(void);

#endif /* MIDIKITDUMP_H_ */
