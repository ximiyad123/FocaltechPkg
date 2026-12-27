// SPDX-License-Identifier: GPL-2.0-only
// FocalTech FT3683G: EFI_ABSOLUTE_POINTER_PROTOCOL, polled.
#include "Hw.h"
#include <Protocol/AbsolutePointer.h>
#include <Protocol/DevicePath.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DevicePathLib.h>
#include <Library/PrintLib.h>
#include "Screen.h"
#include <Library/TimerLib.h>
#include <Library/UefiBootServicesTableLib.h>

STATIC EFI_ABSOLUTE_POINTER_MODE  mMode = { 0, 0, 0, FT_WIDTH - 1, FT_HEIGHT - 1, 0, 0 };
STATIC EFI_ABSOLUTE_POINTER_STATE mState;
STATIC BOOLEAN                    mChanged;
STATIC INTN                       mTracked = -1;
STATIC EFI_EVENT                  mTimer, mExit;
STATIC EFI_HANDLE                 mHandle;

STATIC struct {
  VENDOR_DEVICE_PATH        Vendor;
  EFI_DEVICE_PATH_PROTOCOL  End;
} mPath = {
  { { HARDWARE_DEVICE_PATH, HW_VENDOR_DP, { sizeof (VENDOR_DEVICE_PATH), 0 } },
    { 0x5b0f9a2e, 0x3c41, 0x4d7a, { 0x9e, 0x12, 0x36, 0x83, 0x9f, 0x56, 0x72, 0x01 } } },
  { END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE, { sizeof (EFI_DEVICE_PATH_PROTOCOL), 0 } }
};

// DEBUG builds (FT_SCREEN_LOG) draw each line on the display
STATIC
VOID
EFIAPI
Log (CONST CHAR8 *Format, ...)
{
#ifdef FT_SCREEN_LOG
  CHAR8    Line[128];
  VA_LIST  Args;

  VA_START (Args, Format);
  AsciiVSPrint (Line, sizeof (Line), Format, Args);
  VA_END (Args);
  ScreenPrint (Line);
#endif
}

STATIC
EFI_STATUS
FtRead (UINT8 Addr, UINT8 *Data, UINTN Len, UINTN Tries)
{
  UINT8  Tx[FT_XFER_MAX];
  UINT8  Rx[FT_XFER_MAX];
  UINTN  Total = 7 + Len + 2;

  if (Len > FT_DATA_LEN) {
    return EFI_BAD_BUFFER_SIZE;
  }
  ZeroMem (Tx, Total);
  Tx[0] = Addr;
  Tx[1] = 0xA0;
  Tx[2] = (UINT8)(Len >> 8);
  Tx[3] = (UINT8)Len;

  while (Tries-- > 0) {
    HwSpiTransfer (Tx, Rx, Total);
    MicroSecondDelay (150);                 // chip needs CS high between commands
    if ((Rx[3] & 0xA0) == 0 &&
        FtCrc (Rx + 7, Len) == (Rx[7 + Len] | (Rx[8 + Len] << 8))) {
      CopyMem (Data, Rx + 7, Len);
      return EFI_SUCCESS;
    }
  }
  return EFI_DEVICE_ERROR;
}

STATIC
VOID
EFIAPI
Poll (EFI_EVENT Event, VOID *Context)
{
  UINT8     Buf[FT_DATA_LEN];
  FT_TOUCH  T;

  // While a finger is down keep reading even if INT is idle, so lift-off is seen
  if (!HwIrqActive () && mTracked < 0) {
    return;
  }
  if (EFI_ERROR (FtRead (0x01, Buf, sizeof (Buf), 3)) || !FtParse (Buf, mTracked, &T)) {
    return;
  }
  if (T.Down) {
    if (mTracked < 0 || mState.CurrentX != T.X || mState.CurrentY != T.Y) {
      mState.CurrentX      = T.X;
      mState.CurrentY      = T.Y;
      mState.ActiveButtons = EFI_ABSP_TouchActive;
      mChanged             = TRUE;
    }
    mTracked = T.Id;
  } else if (mTracked >= 0) {
    mState.ActiveButtons = 0;               // keep last position on release
    mChanged             = TRUE;
    mTracked             = -1;
  }
}

STATIC
EFI_STATUS
EFIAPI
Reset (EFI_ABSOLUTE_POINTER_PROTOCOL *This, BOOLEAN Extended)
{
  EFI_TPL  Tpl = gBS->RaiseTPL (TPL_NOTIFY);

  ZeroMem (&mState, sizeof (mState));
  mChanged = FALSE;
  mTracked = -1;
  gBS->RestoreTPL (Tpl);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
GetState (EFI_ABSOLUTE_POINTER_PROTOCOL *This, EFI_ABSOLUTE_POINTER_STATE *State)
{
  EFI_TPL     Tpl;
  EFI_STATUS  Status = EFI_NOT_READY;

  if (State == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  Tpl = gBS->RaiseTPL (TPL_NOTIFY);
  if (mChanged) {
    CopyMem (State, &mState, sizeof (mState));
    mChanged = FALSE;
    Status   = EFI_SUCCESS;
  }
  gBS->RestoreTPL (Tpl);
  return Status;
}

STATIC
VOID
EFIAPI
WaitNotify (EFI_EVENT Event, VOID *Context)
{
  if (mChanged) {
    gBS->SignalEvent (Event);
  }
}

STATIC EFI_ABSOLUTE_POINTER_PROTOCOL  mPointer = { Reset, GetState, NULL, &mMode };

STATIC
VOID
EFIAPI
OnExitBootServices (EFI_EVENT Event, VOID *Context)
{
  gBS->SetTimer (mTimer, TimerCancel, 0);
  HwReset (TRUE);                           // the OS re-initialises the chip
}

STATIC
EFI_STATUS
PowerOnAndIdentify (VOID)
{
  UINT8       IdH = 0, IdL = 0;
  UINTN       i;
  EFI_STATUS  Status;

  HwReset (TRUE);
  MicroSecondDelay (2000);
  Status = HwEnableAvdd ();
  if (EFI_ERROR (Status)) {
    Log ("Ft3683g: AVDD (L9E) enable failed: %r\n", Status);
  }
  Status = HwEnableVddio ();
  if (EFI_ERROR (Status)) {
    // Not fatal: the previous boot stage may have left the rail on
    Log ("Ft3683g: VDDIO enable failed: %r\n", Status);
  }
  Log ("Ft3683g: VDDIO result: %r\n", Status);
  MicroSecondDelay (2000);
  HwReset (FALSE);
  MicroSecondDelay (50000);

  for (i = 0; i < 10; i++) {
    if (!EFI_ERROR (FtRead (0xA3, &IdH, 1, 20)) && !EFI_ERROR (FtRead (0x9F, &IdL, 1, 20)) &&
        IdH == 0x56 && IdL == 0x72) {
      return EFI_SUCCESS;
    }
    MicroSecondDelay (100000);
  }
  Log ("Ft3683g: no chip (id %02x%02x). See VDDIO/AVDD warnings.\n", IdH, IdL);
  return EFI_DEVICE_ERROR;
}

EFI_STATUS
EFIAPI
Ft3683gEntry (EFI_HANDLE Image, EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_STATUS  Status;

  Log ("Ft3683g: start, setting up pins\n");
  HwInitPins ();
  Log ("Ft3683g: powering on\n");
  Status = PowerOnAndIdentify ();
  Log ("Ft3683g: probe result: %r\n", Status);
#ifdef FT_SCREEN_LOG
  gBS->Stall (8000000);                     // time to read or photograph it
#endif
  if (EFI_ERROR (Status)) {
    goto FailPins;
  }
  Status = gBS->CreateEvent (EVT_NOTIFY_WAIT, TPL_NOTIFY, WaitNotify, NULL, &mPointer.WaitForInput);
  if (EFI_ERROR (Status)) {
    goto FailPins;
  }
  Status = gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK, Poll, NULL, &mTimer);
  if (EFI_ERROR (Status)) {
    goto FailWait;
  }
  Status = gBS->CreateEvent (EVT_SIGNAL_EXIT_BOOT_SERVICES, TPL_NOTIFY, OnExitBootServices, NULL, &mExit);
  if (EFI_ERROR (Status)) {
    goto FailTimer;
  }
  Status = gBS->SetTimer (mTimer, TimerPeriodic, 150000);   // 15 ms
  if (EFI_ERROR (Status)) {
    goto FailExit;
  }
  Status = gBS->InstallMultipleProtocolInterfaces (
                  &mHandle,
                  &gEfiDevicePathProtocolGuid, &mPath,
                  &gEfiAbsolutePointerProtocolGuid, &mPointer,
                  NULL
                  );
  if (!EFI_ERROR (Status)) {
    Log ("Ft3683g: ready\n");
    return EFI_SUCCESS;
  }

FailExit:
  gBS->CloseEvent (mExit);
FailTimer:
  gBS->CloseEvent (mTimer);
FailWait:
  gBS->CloseEvent (mPointer.WaitForInput);
FailPins:
  HwReset (TRUE);
  HwRestorePins ();
  return Status;
}
