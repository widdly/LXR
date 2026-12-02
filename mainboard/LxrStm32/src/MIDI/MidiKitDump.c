/*
 * MidiKitDump.c
 *
 * SYSEX KIT DUMP  (Session 043); format and contract in MidiKitDump.h.
 */
#include "MidiKitDump.h"
#include "Preset/ParameterArray.h"   /* END_OF_KIT_PARAMETERS */
#include "Preset/KitState.h"         /* preset_getCurrentImageKitState() */
#include "uARTFrontSYX/Uart.h"       /* uart_midiTxFree(), uart_sendMidiByte() */
#include "usb_manager.h"             /* usb_midiTxFree(), usb_sendByte() */

#define KITDUMP_CMD_REQUEST   0x01
#define KITDUMP_CMD_REPLY     0x02
#define KITDUMP_VERSION       0x01
#define KITDUMP_HEADER_LEN    5      /* F0 7D 4C 58 52 */
/* header + cmd + ver + count(2) + values(2 each) + checksum + F7 */
#define KITDUMP_REPLY_LEN     (KITDUMP_HEADER_LEN + 1 + 1 + 2 + 2 * END_OF_KIT_PARAMETERS + 1 + 1)

/* Bytes kept free on each port while streaming, so realtime (clock) bytes
   still fit between SysEx bytes. */
#define KITDUMP_DIN_RESERVE   3
#define KITDUMP_USB_RESERVE   4

static const uint8_t kitDump_header[KITDUMP_HEADER_LEN] = { 0xF0, 0x7D, 0x4C, 0x58, 0x52 };

/* Request matcher, one per source: position in the message (0 = idle). */
static uint8_t kitDump_rxPos[2];
static uint8_t kitDump_rxCmd[2];

/* Reply snapshot and stream state. */
static uint8_t  kitDump_reply[KITDUMP_REPLY_LEN];
static uint16_t kitDump_txPos;
static uint8_t  kitDump_txActive;
static uint8_t  kitDump_txSource;

/* Snapshot the current kit into the reply buffer and start streaming. */
static void kitDump_start(uint8_t source)
{
   const PresetKitState *kit = preset_getCurrentImageKitState();
   uint16_t n = 0;
   uint8_t checksum = 0;
   uint16_t i;

   if(kitDump_txActive)
      return;   /* one reply at a time; the editor retries */

   for(i = 0; i < KITDUMP_HEADER_LEN; i++)
      kitDump_reply[n++] = kitDump_header[i];
   kitDump_reply[n++] = KITDUMP_CMD_REPLY;

   kitDump_reply[n++] = KITDUMP_VERSION;
   kitDump_reply[n++] = (uint8_t)(END_OF_KIT_PARAMETERS >> 7);
   kitDump_reply[n++] = (uint8_t)(END_OF_KIT_PARAMETERS & 0x7F);
   for(i = 0; i < END_OF_KIT_PARAMETERS; i++)
   {
      const uint8_t v = kit->kitEndpointParams[i];
      kitDump_reply[n++] = (uint8_t)(v >> 7);
      kitDump_reply[n++] = (uint8_t)(v & 0x7F);
   }
   for(i = KITDUMP_HEADER_LEN + 1; i < n; i++)
      checksum = (uint8_t)(checksum + kitDump_reply[i]);
   kitDump_reply[n++] = (uint8_t)(checksum & 0x7F);
   kitDump_reply[n++] = 0xF7;

   kitDump_txPos = 0;
   kitDump_txSource = source;
   kitDump_txActive = 1;
}

/* Request matcher: F0 7D 4C 58 52 01 F7. */
static void kitDump_rxByte(uint8_t source, uint8_t b)
{
   uint8_t *pos = &kitDump_rxPos[source];

   if(b == 0xF0)
   {
      *pos = 1;
      return;
   }
   if(*pos == 0)
      return;
   if(b == 0xF7)
   {
      if(*pos == KITDUMP_HEADER_LEN + 1 && kitDump_rxCmd[source] == KITDUMP_CMD_REQUEST)
         kitDump_start(source);
      *pos = 0;
      return;
   }
   if(b & 0x80)
   {
      *pos = 0;
      return;
   }
   if(*pos < KITDUMP_HEADER_LEN)
   {
      *pos = (b == kitDump_header[*pos]) ? (uint8_t)(*pos + 1) : 0;
   }
   else if(*pos == KITDUMP_HEADER_LEN)
   {
      kitDump_rxCmd[source] = b;
      *pos = KITDUMP_HEADER_LEN + 1;
   }
   else
   {
      *pos = 0;   /* longer than a request: not ours */
   }
}

uint8_t kitDump_rxMessage(MidiMsg msg)
{
   const uint8_t source = (msg.bits.source == midiSourceUSB) ? 1 : 0;

   if(source == 0)
   {
      /* DIN parser: F0 and F7 arrive as status, payload bytes as sysxbyte. */
      if(msg.bits.sysxbyte || msg.status == 0xF0 || msg.status == 0xF7)
      {
         kitDump_rxByte(0, msg.status);
         return 1;
      }
      return 0;
   }

   /* USB: one packet carries 1-3 SysEx bytes, the first in status. Only a
      SysEx packet starts with F0, F7 or a data byte. */
   if(msg.status == 0xF0 || msg.status == 0xF7 || !(msg.status & 0x80))
   {
      kitDump_rxByte(1, msg.status);
      if(msg.status != 0xF7 && msg.bits.length >= 1)
      {
         kitDump_rxByte(1, msg.data1);
         if(msg.data1 != 0xF7 && msg.bits.length >= 2)
            kitDump_rxByte(1, msg.data2);
      }
      return 1;
   }
   return 0;
}

void kitDump_service(void)
{
   if(!kitDump_txActive)
      return;

   if(kitDump_txSource == 0)
   {
      while(kitDump_txPos < KITDUMP_REPLY_LEN && uart_midiTxFree() > KITDUMP_DIN_RESERVE)
         uart_sendMidiByte(kitDump_reply[kitDump_txPos++]);
   }
   else
   {
      /* USB-MIDI SysEx packets: CIN 4 = 3 bytes, more follow;
         CIN 5/6/7 = last 1/2/3 bytes. Cable 0. */
      while(kitDump_txPos < KITDUMP_REPLY_LEN && usb_midiTxFree() >= 4u + KITDUMP_USB_RESERVE)
      {
         const uint16_t left = (uint16_t)(KITDUMP_REPLY_LEN - kitDump_txPos);
         const uint8_t *p = &kitDump_reply[kitDump_txPos];

         if(left > 3)
         {
            usb_sendByte(0x04); usb_sendByte(p[0]); usb_sendByte(p[1]); usb_sendByte(p[2]);
            kitDump_txPos += 3;
         }
         else if(left == 3)
         {
            usb_sendByte(0x07); usb_sendByte(p[0]); usb_sendByte(p[1]); usb_sendByte(p[2]);
            kitDump_txPos += 3;
         }
         else if(left == 2)
         {
            usb_sendByte(0x06); usb_sendByte(p[0]); usb_sendByte(p[1]); usb_sendByte(0);
            kitDump_txPos += 2;
         }
         else
         {
            usb_sendByte(0x05); usb_sendByte(p[0]); usb_sendByte(0); usb_sendByte(0);
            kitDump_txPos += 1;
         }
      }
   }

   if(kitDump_txPos >= KITDUMP_REPLY_LEN)
      kitDump_txActive = 0;
}

uint8_t kitDump_blocksDin(void)
{
   return (uint8_t)(kitDump_txActive && kitDump_txSource == 0);
}

uint8_t kitDump_blocksUsb(void)
{
   return (uint8_t)(kitDump_txActive && kitDump_txSource == 1);
}
