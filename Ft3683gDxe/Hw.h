// SPDX-License-Identifier: GPL-2.0-only
#ifndef FT3683G_HW_H_
#define FT3683G_HW_H_
#include "Ft3683g.h"

VOID       HwInitPins (VOID);
VOID       HwRestorePins (VOID);
VOID       HwReset (BOOLEAN Assert);
BOOLEAN    HwIrqActive (VOID);
VOID       HwSpiTransfer (CONST UINT8 *Tx, UINT8 *Rx, UINTN Len);
EFI_STATUS HwEnableVddio (VOID);
EFI_STATUS HwEnableAvdd (VOID);
#endif
