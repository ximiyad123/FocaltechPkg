// SPDX-License-Identifier: GPL-2.0-only
// Log straight to the display through GOP Blt, so no console or shell is needed.
#include <Uefi.h>
#include <Protocol/GraphicsOutput.h>
#include <Library/UefiBootServicesTableLib.h>
#include "Screen.h"

// 3x5 glyphs, one octal digit per row, top row first
STATIC CONST UINT16  mDigit[10] = {
  075557, 026227, 071747, 071317, 055711, 074717, 074757, 071111, 075757, 075717
};
STATIC CONST UINT16  mAlpha[26] = {
  025755, 065656, 034443, 065556, 074647, 074644, 034553, 055755, 072227,
  011152, 055655, 044447, 057755, 065555, 025552, 065644, 025573, 065655,
  034216, 072222, 055557, 055552, 055775, 055255, 055222, 071247
};

STATIC
UINT16
Glyph (CHAR8 c)
{
  if (c >= '0' && c <= '9') { return mDigit[c - '0']; }
  if (c >= 'a' && c <= 'z') { return mAlpha[c - 'a']; }
  if (c >= 'A' && c <= 'Z') { return mAlpha[c - 'A']; }
  switch (c) {
    case ':': return 002020;
    case '.': return 000002;
    case '-': return 000700;
    case '(': return 012221;
    case ')': return 042224;
    case '/': return 011244;
    default:  return 0;
  }
}

VOID
ScreenPrint (CONST CHAR8 *Line)
{
  STATIC UINTN                   mRow;
  EFI_GRAPHICS_OUTPUT_PROTOCOL   *Gop;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL  White = { 255, 255, 255, 0 };
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL  Black = { 0, 0, 0, 0 };
  UINTN                          W, H, S, Col, Row, i, x, y;
  UINT16                         G;

  if (EFI_ERROR (gBS->LocateProtocol (&gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&Gop))) {
    return;
  }
  W = Gop->Mode->Info->HorizontalResolution;
  H = Gop->Mode->Info->VerticalResolution;
  S = (W / 160 < 2) ? 2 : W / 160;
  Col = 0;
  Row = mRow;
  for (i = 0; Line[i] != 0; i++) {
    if (Line[i] == '\r' || Line[i] == '\n') {
      continue;
    }
    if ((Col + 1) * 4 * S > W) {             // wrap
      Col = 0;
      Row++;
    }
    y = H / 4 + Row * 7 * S;
    if (y + 7 * S > H) {
      break;
    }
    x = Col * 4 * S;
    Gop->Blt (Gop, &Black, EfiBltVideoFill, 0, 0, x, y, 4 * S, 7 * S, 0);
    G = Glyph (Line[i]);
    for (UINTN p = 0; p < 15; p++) {
      if (G & (1u << (14 - p))) {
        Gop->Blt (Gop, &White, EfiBltVideoFill, 0, 0, x + (p % 3) * S, y + (p / 3) * S, S, S, 0);
      }
    }
    Col++;
  }
  mRow = Row + 1;
}
