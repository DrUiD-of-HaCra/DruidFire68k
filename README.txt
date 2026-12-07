DruidFire for Amiga 68k
=======================

DruidFire runs 52 benchmarks from Workbench or AmigaShell. The default
target is AmigaOS 3.x on a 68020 or later with an FPU. The Workbench
application needs an RTG display with a CyberGraphX-compatible driver.

Building on Windows
-------------------
Use Windows PowerShell 5.1, tar.exe and the AmigaDev GCC 16 cross-toolchain
with the Amiga SDK and nix20 runtime. Set -DevRoot to the directory
containing toolchain/bin and sdk/include. From this directory run:

  powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -DevRoot C:\Ami\dev

The executables are build/DruidFire and build/DruidFireCLI.
Use -Cpu 68030, 68040 or 68060 to target a different processor.

The first build downloads SDL12-RTG 1.2.14-r1 and the original Dhrystone
and Whetstone inputs. build.ps1 verifies their SHA-256 digests and caches
them in build/inputs. For an offline build, pass -SdlRoot pointing to the
SDK containing include/SDL and lib/libSDL.a, and set the environment
variable DRUIDFIRE_BENCHMARK_INPUTS to a folder containing dhry-c and
whets.c. The corresponding SDL source and SDK are at:
https://github.com/DrUiD-of-HaCra/SDL12-RTG/releases/tag/1.2.14-r1

On the Amiga, start DruidFire or run DruidFireCLI --list in AmigaShell.
For ready-to-run binaries and the source of release 1.0, see:
https://github.com/DrUiD-of-HaCra/DruidFire68k/releases/tag/1.0

Copyright (C) 2026 Daniel 'DrUiD' Betke. See LICENSE for DruidFire's
license and THIRD-PARTY.txt and Licenses/ for component notices.
