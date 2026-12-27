// SPDX-License-Identifier: GPL-2.0-only
// Vote PM6150L LDO9 (touch AVDD) on through RPMh. Register layout from Linux
// rpmh-rsc.c and cmd-db.c. Addresses are SM7435; no DTB is read.
#include "Hw.h"
#include <Library/IoLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiBootServicesTableLib.h>

#define CMD_DB     0x80860000u
#define CMD_DB_SZ  0x20000u
#define RSC_DRV2   0x17A20000u                  // apps RSC, DRV used by the OS
#define TCS_BASE   (RSC_DRV2 + 0xD00)
#define ACTIVE_TCS 3                            // TCS 0..2

STATIC
UINT32
FindResource (CONST CHAR8 *Name)
{
  UINT32  Slot, Hdr, Cnt, i, Ent, IdLo, IdHi, WantLo = 0, WantHi = 0;

  for (i = 0; i < 8 && Name[i] != 0; i++) {
    if (i < 4) {
      WantLo |= (UINT32)(UINT8)Name[i] << (8 * i);
    } else {
      WantHi |= (UINT32)(UINT8)Name[i] << (8 * (i - 4));
    }
  }
  if (MmioRead32 (CMD_DB + 4) != 0x0C0330DB) {  // magic db 30 03 0c
    return 0;
  }
  for (Slot = 0; Slot < 8; Slot++) {
    Hdr = CMD_DB + 8 + 16 * Slot;
    if (MmioRead16 (Hdr) == 0) {
      break;
    }
    Ent = 144 + MmioRead16 (Hdr + 2);           // 144 = size of the DB header
    Cnt = MmioRead16 (Hdr + 6);
    for (i = 0; i < Cnt && Ent + 24 <= CMD_DB_SZ; i++, Ent += 24) {
      IdLo = MmioRead32 (CMD_DB + Ent);
      IdHi = MmioRead32 (CMD_DB + Ent + 4);
      if (IdLo == WantLo && IdHi == WantHi) {
        return MmioRead32 (CMD_DB + Ent + 16);
      }
    }
  }
  return 0;
}

STATIC
BOOLEAN
WaitBits (UINTN Reg, UINT32 Mask, UINT32 Want)
{
  UINTN  t;

  for (t = 0; t < 10000; t++) {
    if ((MmioRead32 (Reg) & Mask) == Want) {
      return TRUE;
    }
    MicroSecondDelay (1);
  }
  return FALSE;
}

// One active-only write with completion, on an idle TCS
STATIC
EFI_STATUS
RpmhWrite (UINT32 Addr, UINT32 Data)
{
  UINT32      Ver, Id;
  UINTN       Tcs, Base, Stride, Ctl;
  BOOLEAN     New, Done;
  EFI_TPL     Tpl;
  EFI_STATUS  Status = EFI_NOT_READY;

  Ver    = (MmioRead32 (RSC_DRV2) >> 16) & 0xFF;
  New    = Ver >= 3;
  Stride = 672;
  Tpl    = gBS->RaiseTPL (TPL_HIGH_LEVEL);      // keep firmware IRQ handlers out
  for (Id = 0; Id < ACTIVE_TCS; Id++) {
    Tcs  = Id;
    Base = TCS_BASE + Stride * Tcs;
    Ctl  = Base + (New ? 0x24 : 0x14);
    // controller idle and nothing programmed
    if (MmioRead32 (Base + (New ? 0x28 : 0x18)) == 0 ||
        MmioRead32 (Base + (New ? 0x2C : 0x1C)) != 0) {
      continue;
    }
    MmioWrite32 (Base + (New ? 0x34 : 0x30), 8 | (1u << 8) | (1u << 16));  // msgid
    MmioWrite32 (Base + (New ? 0x38 : 0x34), Addr);
    MmioWrite32 (Base + (New ? 0x3C : 0x38), Data);
    MmioWrite32 (Base + (New ? 0x2C : 0x1C), 1);                           // enable cmd 0

    MmioWrite32 (Ctl, 0);
    WaitBits (Ctl, MAX_UINT32, 0);
    MmioWrite32 (Ctl, 1u << 16);                                           // AMC mode
    WaitBits (Ctl, 1u << 16, 1u << 16);
    MmioWrite32 (Ctl, (1u << 16) | (1u << 24));                            // trigger

    Done = WaitBits (Base + (New ? 0x40 : 0x3C), 1u << 16, 1u << 16);
    if (Done) {
      MmioWrite32 (Ctl, 1u << 16);
      MmioWrite32 (Ctl, 0);
      MmioWrite32 (Base + (New ? 0x2C : 0x1C), 0);
      MmioWrite32 (TCS_BASE + 0x08, 1u << Tcs);                            // IRQ clear
    }
    Status = Done ? EFI_SUCCESS : EFI_TIMEOUT;
    break;
  }
  gBS->RestoreTPL (Tpl);
  return Status;
}

EFI_STATUS
HwEnableAvdd (VOID)
{
  UINT32      Addr;
  EFI_STATUS  Status;

  Addr = FindResource ("ldoe9");
  if (Addr == 0) {
    return EFI_NOT_FOUND;
  }
  Status = RpmhWrite (Addr, 3224);              // millivolts
  if (!EFI_ERROR (Status)) {
    Status = RpmhWrite (Addr + 8, 7);           // high power mode
  }
  if (!EFI_ERROR (Status)) {
    Status = RpmhWrite (Addr + 4, 1);           // enable
  }
  return Status;
}
