// SPDX-License-Identifier: GPL-2.0-only
#include "Ft3683g.h"

UINT16
FtCrc (CONST UINT8 *Data, UINTN Len)
{
  UINT16  Crc = 0xFFFF;
  UINTN   i, b;

  for (i = 0; i < Len; i++) {
    Crc ^= Data[i];
    for (b = 0; b < 8; b++) {
      Crc = (Crc & 1) ? (UINT16)((Crc >> 1) ^ 0x8408) : (UINT16)(Crc >> 1);
    }
  }
  return Crc;
}

BOOLEAN
FtParse (CONST UINT8 *Buf, INTN TrackedId, FT_TOUCH *Touch)
{
  UINTN        i, Count;
  CONST UINT8  *P;
  UINT8        Event, Id;

  Touch->Down = FALSE;
  // All 0xFF: firmware (re)initialising, treat as everything released
  if (Buf[1] == 0xFF && Buf[2] == 0xFF && Buf[3] == 0xFF && Buf[4] == 0xFF) {
    return TRUE;
  }
  Count = Buf[1] & 0x0F;
  if ((Buf[1] >> 4) != 2 || Count == 0 || Count > FT_MAX_POINTS) {
    return FALSE;
  }
  // Single pointer: stick with the tracked finger, else take the first one down
  for (i = 0; i < Count; i++) {
    P     = Buf + 4 + i * 8;
    Event = P[0] >> 6;
    Id    = P[2] >> 4;
    if (Id >= FT_MAX_POINTS || (Event != 0 && Event != 2) ||
        (TrackedId >= 0 && Id != TrackedId)) {
      continue;
    }
    Touch->Down = TRUE;
    Touch->Id   = Id;
    Touch->X    = (UINT16)(((P[0] & 0x0F) << 8) | P[1]);
    Touch->Y    = (UINT16)(((P[2] & 0x0F) << 8) | P[3]);
    if (Touch->X >= FT_WIDTH)  { Touch->X = FT_WIDTH - 1; }
    if (Touch->Y >= FT_HEIGHT) { Touch->Y = FT_HEIGHT - 1; }
    break;
  }
  return TRUE;
}
