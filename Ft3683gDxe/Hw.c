// SPDX-License-Identifier: GPL-2.0-only
// TLMM GPIO, bit-banged SPI mode 0, and the PMIC GPIO that switches touch VDDIO.
#include "Hw.h"
#include <Library/IoLib.h>
#include <Library/TimerLib.h>
#include <Library/DebugLib.h>

#define GPIO_CFG(n)  (TLMM_BASE + 0x100000 + 0x1000 * (n))
#define GPIO_IO(n)   (GPIO_CFG (n) + 4)
// func = gpio(0) | pull[1:0] | drive[8:6] | output enable[9]
#define CFG_OUT      ((3u << 6) | (1u << 9))
#define CFG_IN       (3u << 6)
#define CFG_IN_PU    (CFG_IN | 3u)

STATIC CONST UINT8  mPins[] = { PIN_MISO, PIN_MOSI, PIN_CLK, PIN_CS, PIN_RESET, PIN_INT };
STATIC UINT32       mSaved[sizeof (mPins)];

STATIC VOID
Set (UINTN Pin, BOOLEAN High)
{
  MmioWrite32 (GPIO_IO (Pin), High ? 2 : 0);
}

VOID
HwInitPins (VOID)
{
  UINTN  i;

  for (i = 0; i < sizeof (mPins); i++) {
    mSaved[i] = MmioRead32 (GPIO_CFG (mPins[i]));
  }
  // Set levels before enabling outputs to avoid glitches
  Set (PIN_CS, TRUE);
  Set (PIN_CLK, FALSE);
  Set (PIN_MOSI, FALSE);
  Set (PIN_RESET, FALSE);
  MmioWrite32 (GPIO_CFG (PIN_CS), CFG_OUT);
  MmioWrite32 (GPIO_CFG (PIN_CLK), CFG_OUT);
  MmioWrite32 (GPIO_CFG (PIN_MOSI), CFG_OUT);
  MmioWrite32 (GPIO_CFG (PIN_RESET), CFG_OUT);
  MmioWrite32 (GPIO_CFG (PIN_MISO), CFG_IN);
  MmioWrite32 (GPIO_CFG (PIN_INT), CFG_IN_PU);
}

VOID
HwRestorePins (VOID)
{
  UINTN  i;

  for (i = 0; i < sizeof (mPins); i++) {
    MmioWrite32 (GPIO_CFG (mPins[i]), mSaved[i]);
  }
}

VOID
HwReset (BOOLEAN Assert)
{
  Set (PIN_RESET, !Assert);
}

BOOLEAN
HwIrqActive (VOID)
{
  return (MmioRead32 (GPIO_IO (PIN_INT)) & 1) == 0;
}

VOID
HwSpiTransfer (CONST UINT8 *Tx, UINT8 *Rx, UINTN Len)
{
  UINTN  i;
  INTN   Bit;
  UINT8  In;

  Set (PIN_CS, FALSE);
  MicroSecondDelay (2);
  for (i = 0; i < Len; i++) {
    In = 0;
    for (Bit = 7; Bit >= 0; Bit--) {
      Set (PIN_MOSI, (Tx[i] >> Bit) & 1);
      MicroSecondDelay (1);
      Set (PIN_CLK, TRUE);
      MicroSecondDelay (1);
      In = (UINT8)((In << 1) | (MmioRead32 (GPIO_IO (PIN_MISO)) & 1));
      Set (PIN_CLK, FALSE);
    }
    Rx[i] = In;
  }
  MicroSecondDelay (2);
  Set (PIN_CS, TRUE);
}

// ---- SPMI PMIC arbiter v5 and v7, execution environment 0 ----
STATIC BOOLEAN  mV7;
STATIC
EFI_STATUS
ArbWait (UINTN Chan)
{
  UINTN   t;
  UINT32  S;

  for (t = 0; t < 1000; t++) {
    S = MmioRead32 (Chan + 0x08);
    if (S & 1) {
      return (S & 0x0E) ? EFI_DEVICE_ERROR : EFI_SUCCESS;
    }
    MicroSecondDelay (1);
  }
  return EFI_TIMEOUT;
}

STATIC
EFI_STATUS
FindApid (UINT16 Ppid, UINT32 *Apid)
{
  UINT32  i, Count, Map;

  Count = MmioRead32 (SPMI_CORE + 4) & 0x7FF;
  for (i = 0; i < Count && i < (mV7 ? 1024u : 512u); i++) {
    Map = MmioRead32 (SPMI_CORE + (mV7 ? 0x2000 : 0x900) + 4 * i);
    if (Map != 0 && ((Map >> 8) & 0xFFF) == Ppid &&
        (MmioRead32 (SPMI_CNFG + (mV7 ? 0 : 0x700) + 4 * i) & 7) == 0) {
      *Apid = i;
      return EFI_SUCCESS;
    }
  }
  return EFI_NOT_FOUND;
}

STATIC
EFI_STATUS
PmicAccess (UINT32 Apid, UINT8 Reg, BOOLEAN Write, UINT8 *Val)
{
  UINTN       Chan;
  EFI_STATUS  Status;

  Chan = Write ? SPMI_CHNLS + (mV7 ? 0x1000 : 0x10000) * Apid
               : SPMI_OBSRVR + (mV7 ? 0x20 : 0x80) * Apid;
  if (Write) {
    MmioWrite32 (Chan + 0x10, *Val);
  }
  // opcode 0 = extended write long, 1 = extended read long; byte count - 1 = 0
  MmioWrite32 (Chan, ((Write ? 0u : 1u) << 27) | ((UINT32)Reg << 4));
  Status = ArbWait (Chan);
  if (!EFI_ERROR (Status) && !Write) {
    *Val = (UINT8)MmioRead32 (Chan + 0x18);
  }
  return Status;
}

EFI_STATUS
HwEnableVddio (VOID)
{
  // DIG_VIN=1.8V, output, CMOS low strength, drive high, enable
  STATIC CONST UINT8  Seq[][2] = {
    { 0x41, 0x00 }, { 0x40, 0x01 }, { 0x45, 0x01 }, { 0x44, 0x80 }, { 0x46, 0x80 }
  };
  UINT32      Ver, Apid;
  UINT8       Val;
  UINTN       i;
  EFI_STATUS  Status;

  Ver = MmioRead32 (SPMI_CORE);
  if (Ver < 0x50000000 || Ver >= 0x80000000) {
    DEBUG ((DEBUG_ERROR, "Ft3683g: unsupported PMIC arbiter 0x%x\n", Ver));
    return EFI_UNSUPPORTED;
  }
  mV7    = Ver >= 0x70000000;
  Status = FindApid ((VDDIO_SID << 8) | (VDDIO_GPIO_BASE >> 8), &Apid);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = PmicAccess (Apid, 0x04, FALSE, &Val);
  if (EFI_ERROR (Status) || Val != 0x10) {      // peripheral type must be GPIO
    return EFI_DEVICE_ERROR;
  }
  for (i = 0; i < ARRAY_SIZE (Seq); i++) {
    Val    = Seq[i][1];
    Status = PmicAccess (Apid, Seq[i][0], TRUE, &Val);
    if (EFI_ERROR (Status)) {
      return Status;
    }
  }
  return EFI_SUCCESS;
}
