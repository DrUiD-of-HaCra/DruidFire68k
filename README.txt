DruidFire 1.0
Amiga 68k Benchmark Suite
=========================

by Daniel 'DrUiD' Betke, 2026
Workbench and CLI build 65 (05d3ea583e6e)

DruidFire displays system information and runs 52 benchmarks covering
CPU, memory, audio, 2D and 3D graphics, demo effects and visualizers.
DruidFire opens a Workbench window. DruidFireCLI runs from AmigaShell.

Requirements
------------
* AmigaOS 3.x and a 68020 or later CPU with a hardware FPU.
  This includes a 68020/030 with a 68881/68882. Selecting the integer
  renderer still requires an FPU to run this build.
* For the Workbench application, use an RTG display with a
  CyberGraphX-compatible driver such as Picasso96.
* AHI is used by the playback test. The mixer tests run on the CPU.
* Memory use depends on the test and resolution. A test that cannot
  allocate its buffers is marked SKIPPED, with a reason in the results.
  For a small Workbench screen, try DruidFire --compact from AmigaShell.

Installation and first run
--------------------------
Extract druidfire.lha to a writable disk. From AmigaShell, for example:

  LhA x druidfire.lha Work:

Open the DruidFire drawer in Workbench and double-click the flaming
chip to start. When copying the drawer from the Shell, also copy the
sibling DruidFire.info file for its drawer icon. Both programs include SDL.

Open Benchmarks, select a test and click Run selected (Run in a small
window). The category buttons run a group of tests. Esc stops a run.
Click the time button to cycle through 1, 3, 5, 10, 15, 30 and 60 seconds
per test. The default is 5 seconds.
Use Edit label (Tag in a small window) to record your machine, clock
speed and emulator/JIT settings before comparing results.

The CPU tab shows the processor model, Exec CPU/FPU flags and cache
state. When UAE exposes its configuration, it also shows the emulator
version, CPU speed mode, JIT cache size, cycle-exact mode and addressing.

AmigaShell
----------
Open a Shell and change to the DruidFire drawer. For example, if you
copied it to Work:, type CD Work:DruidFire. Then try:

  DruidFireCLI --help
  DruidFireCLI --list
  DruidFireCLI --test "Dhrystone 2.1"
  DruidFireCLI --test 1 >RAM:dhrystone.csv
  DruidFireCLI --category cpu >RAM:cpu.csv
  DruidFireCLI --category all >RAM:all.csv
  DruidFireCLI --category 3d --resolution 320x240 >RAM:3d.csv

Categories: cpu, memory, audio, 2d, 3d, demo and visualizers.
Use graphics for all graphics tests or all for the full suite.
The CLI writes a CSV header and results to standard output. Use > to
save them. Files on RAM: are lost at reboot. Ctrl-C interrupts a run.
Return codes are 0 for success, 5 for a skipped or interrupted test
and 20 for an invalid argument, a failed test or a write error.

Reading and comparing results
-----------------------------
The GUI writes results.csv in its current directory. Use the Results
tab to browse the history or save a named set. To compare machines,
copy a result CSV to the Results drawer next to the executable, then
use Load A and Compare B. The included DrUiD Cave set is a sample from
build 61. Select it with Compare B to compare it with your own run.
Filter by test, resolution, bit depth and display mode to compare like
settings. Keep your results.csv and saved sets when upgrading.

Use --resolution WIDTHxHEIGHT with --test or --category to choose the
offscreen graphics buffer. The default is 640x480. Supported sizes are
320x200, 320x240, 320x256, 640x480, 800x600, 1024x768, 1280x800,
1280x960 and 1920x1080. CPU, memory and audio tests are independent
of this setting. The CSV includes the dimensions of each graphics run.
CLI graphics test names end in
"(offscreen)" and present_ms is zero. GUI graphics scores include RTG
presentation. Compare like modes, depths and renderers across machines.

Licenses and credits
--------------------
Copyright (C) 2026 Daniel 'DrUiD' Betke
SPDX-License-Identifier: GPL-3.0-or-later

DruidFire's original code is free software. You can redistribute it and/or
modify it under the terms of the GNU General Public License as published
by the Free Software Foundation, either version 3 of the License, or
(at your option) any later version. DruidFire comes without any warranty.
The full license text is in Licenses/GPL-3.0.txt.

Dhrystone 2.1 comes from the Netlib benchmark archive. Both Whetstone
tests use Roy Longbottom's 1996 C/C++ implementation. See THIRD-PARTY.txt
for the original source links, component credits and license notices.
Licenses/ contains the GNU license texts.

Building on Windows
-------------------
Install Python 3.9 or later and AmigaDev GCC 16 with the Amiga SDK and
nix20 runtime. Set -DevRoot to the directory containing toolchain/bin
and sdk/include. In PowerShell, from the source directory, run:

  .\Build.cmd -DevRoot C:\Ami\dev

The executables are build/DruidFire and build/DruidFireCLI. For the
archived build number, date and revision, add -Reproduce65.
The first build downloads and checks the original benchmark inputs.
For an offline build, point DRUIDFIRE_BENCHMARK_INPUTS at a directory
containing dhry-c and whets.c. See tools/benchmark-inputs.py for their
URLs and SHA-256 digests.

The first build downloads the SDL12-RTG 1.2.14-r1 SDK and checks its
SHA-256 before extracting the headers and libSDL.a. Later builds can
reuse the verified ZIP in build/inputs. For an offline build or a
modified library, pass -SdlRoot with the path to the unpacked SDK
directory containing include/SDL and lib/libSDL.a.
SDK, corresponding SDL source and library build instructions:
https://github.com/DrUiD-of-HaCra/SDL12-RTG/releases/tag/1.2.14-r1
