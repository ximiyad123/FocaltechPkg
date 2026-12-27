# Ft3683gDxe: FocalTech FT3683G touch for UEFI (Xiaomi garnet, SM7435)

**Status: compiles and the frame parser passes a host test. NOT tested on a phone.**

Provides EFI_ABSOLUTE_POINTER_PROTOCOL (single finger, 1220x2712).
Protocol and wiring come from garnet-linux/linux (focaltech_ft3683g.c and the garnet DTS).

## How it works
- SPI is bit-banged on GPIO10-13 (the hardware engine has FIFO mode fused off).
- Reset GPIO96, interrupt GPIO98 (polled every 15 ms).
- VDDIO: PM6150L GPIO3, enabled through the SPMI arbiter (v5 or v7).
- AVDD: PM6150L LDO9 (3.224 V), voted on through RPMh (address looked up in cmd-db).
  L9 also feeds the SD slot, so this sets the application processor's vote to 3.224 V.
- No DTB is read. All SM7435/garnet addresses are compiled in.
- Starts by itself when included in the firmware volume.

## Requirements
- TLMM (0x0F000000), SPMI (0x0C400000), apps RSC (0x17A20000) and cmd-db (0x80860000) mapped as device memory in your
  platform memory map. An unmapped region will crash the firmware.
- A garnet panel with the FocalTech controller. Other garnet units use a Goodix GT9916S.
- Secure firmware must allow the application processor to use these GPIOs.

## Build
    cp -r FocalTechPkg $WORKSPACE/
    build -a AARCH64 -t GCC5 -b RELEASE -p FocalTechPkg/FocalTechPkg.dsc
Built here with edk2-stable202411 and GCC 13.3.

## Integrate
DSC [Components]:    FocalTechPkg/Ft3683gDxe/Ft3683gDxe.inf
FDF [FV.FvMain]:     INF FocalTechPkg/Ft3683gDxe/Ft3683gDxe.inf
Prebuilt binary in the FDF instead:

    FILE DRIVER = 8E4C2B71-6A0D-4F35-B9C8-3683F75672D1 {
      SECTION DXE_DEPEX = FocalTechPkg/Prebuilt/RELEASE/Ft3683gDxe.depex
      SECTION PE32      = FocalTechPkg/Prebuilt/RELEASE/Ft3683gDxe.efi
      SECTION UI        = "Ft3683gDxe"
    }

Or from a UEFI shell: `load Ft3683gDxe.efi` .

## Logs
The DEBUG build draws its log on the display and pauses 8 s after probing.
No console, shell or variables needed. If building inside your platform DSC, add
`-DFT_SCREEN_LOG` to the CC flags. The depex waits for Graphics Output.

## Limits
- Menus that only read keys or EFI_SIMPLE_POINTER_PROTOCOL will ignore touch.
- No suspend, gestures, firmware update or multitouch.

License: GPL-2.0-only (derived from the Linux driver). Check this before shipping it
in a firmware image with incompatibly licensed components.
