DruidFire 1.1.1 - Amiga 68k Benchmark Suite
===========================================

DruidFire shows system information and runs 52 CPU, memory, audio, 2D,
3D and demo benchmarks. Start DruidFire from Workbench or DruidFireCLI
from AmigaShell.

New in 1.1.1
------------
* Interactive runs stay in RAM until you quit. In Results, choose Save
  to write a named CSV in the Results drawer, or Send to publish a run
  directly from RAM. Save anything you want to keep before quitting.
  Previous CSV files are available under Local history and saved sets.
* Run all - 42 screen modes repeats graphics tests across seven sizes,
  three colour depths and two display modes. CPU, memory and audio
  tests run once. Hover over the controls for help.
* SDL12-RTG r3 avoids extra pixel conversions on Picasso96. The
  rotozoomer can draw directly into 8-bit and 16-bit SDL surfaces.
  AVS and MilkDrop keep RGB checksums comparable across screen formats.

Introduced in 1.1.0
-------------------
* Browse, search and compare local and online results by name or
  hardware. The original automatic CSV saves are now manual.
* Minimise DruidFire with the minus button. Double-click its Workbench
  icon to restore the window. Keep DruidFire.info beside the executable.

Online results viewer
---------------------
Browse published sets and compare them from any web browser at
https://druidscave.alwaysdata.net/

In Results, click Results website (WWW in small windows) to open the
viewer through openurl.library and a configured browser. You can also
type the address directly into a browser on another computer.

Requirements and installation
-----------------------------
AmigaOS 3.x, a 68020 or later and a hardware FPU (68881/68882 or
integrated). The GUI uses CyberGraphX-compatible RTG, including Picasso96.
CLI graphics benchmarks render in memory. AHI is used for audio playback.
The supplied programs include SDL. Extract druidfire.lha to a writable
location and open the DruidFire drawer. When upgrading, keep your
results.csv, saved Results drawer and any customised server.txt.

Networking is optional. Only online browsing, downloads and uploads
require a running AmiTCP-compatible TCP/IP stack providing
bsdsocket.library V4 or later. System information, all benchmarks,
saving CSVs and comparing local sets work offline. In WinUAE,
bsdsocket.library emulation can provide the network interface.

Run DruidFire --offline to disable Online and Send. For the same
behaviour when launching from the Workbench icon,
rename server.txt and restart DruidFire. Restore the filename to enable
online controls again. The included server.txt points to the public
catalogue at druidscave.alwaysdata.net, port 80, /amiga/results.php.
The client uses HTTP. Sending publishes the set name, measurements and
recorded hardware information. Use Save to keep a local copy.

AmigaShell examples
-------------------
  DruidFire --compact
  DruidFire --offline
  DruidFireCLI --list
  DruidFireCLI --test "Dhrystone 2.1" >RAM:my-test.csv
  DruidFireCLI --category 3d --resolution 320x240 >RAM:3d.csv
  DruidFireCLI --send RAM:my-test.csv druidscave.alwaysdata.net 80 /amiga/results.php

Use --help for categories and resolutions. CLI uploads use the host,
port and optional path given on the command line. Run --send only for a
file you intend to publish.

Building on Windows
-------------------
Use Windows PowerShell 5.1, tar.exe and the AmigaDev GCC 16 toolchain
with the Amiga SDK and nix20. From the source directory run:

  powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -DevRoot C:\Ami\dev

The script builds build/DruidFire and build/DruidFireCLI. The default
target is 68020 + FPU. The first build fetches and verifies SDL12-RTG
1.2.14-r3 and the original Dhrystone and Whetstone inputs. For an
offline build, pass -SdlRoot with the extracted static SDK and set
DRUIDFIRE_BENCHMARK_INPUTS to a folder containing dhry-c and whets.c.
For shared linking, pass -Shared -SdlRoot with the SDK directory from
SDL12-RTG_lib.lha and install its SDL12RTG.library 1.4 in LIBS:.
Copy server.txt next to the executable to enable the online controls.

Development notes:
https://druid-of-hacra.github.io/druidfire/
Source for this release:
https://github.com/DrUiD-of-HaCra/DruidFire68k/releases/tag/1.1.1
SDL source, SDK and build instructions:
https://github.com/DrUiD-of-HaCra/SDL12-RTG/releases/tag/1.2.14-r3

Copyright (C) 2026 Daniel 'DrUiD' Betke. DruidFire is GPL-3.0-or-later.
See LICENSE, Licenses/ and THIRD-PARTY.txt.
