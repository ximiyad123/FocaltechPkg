// SPDX-License-Identifier: GPL-2.0-only
// Derived from Linux focaltech_ft3683g.c
// Copyright (c) 2012-2020 FocalTech Systems, Ltd.; Alexander Koskovich
#ifndef FT3683G_H_
#define FT3683G_H_

#include <Uefi.h>

// Board wiring: Xiaomi "garnet" (SM7435). Change these for other boards.
#define TLMM_BASE        0x0F000000u
#define PIN_MISO         10
#define PIN_MOSI         11
#define PIN_CLK          12
#define PIN_CS           13
#define PIN_RESET        96            // active low
#define PIN_INT          98            // active low
#define SPMI_CORE        0x0C400000u
#define SPMI_CHNLS       0x0C500000u
#define SPMI_OBSRVR      0x0C440000u
#define SPMI_CNFG        0x0C42D000u
#define VDDIO_SID        4             // PM6150L
#define VDDIO_GPIO_BASE  0xC200        // PM6150L GPIO3

#define FT_WIDTH         1220
#define FT_HEIGHT        2712
#define FT_MAX_POINTS    10
#define FT_DATA_LEN      (4 + FT_MAX_POINTS * 8)
#define FT_XFER_MAX      (7 + FT_DATA_LEN + 2)

typedef struct {
  BOOLEAN  Down;
  UINT8    Id;
  UINT16   X;
  UINT16   Y;
} FT_TOUCH;

UINT16  FtCrc (CONST UINT8 *Data, UINTN Len);
// Returns FALSE for frames to ignore. Touch->Down = FALSE means released.
BOOLEAN FtParse (CONST UINT8 *Buf, INTN TrackedId, FT_TOUCH *Touch);

#endif
