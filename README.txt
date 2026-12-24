DruidFire 1.2.0 - Amiga 68k Benchmark Suite
===========================================

Run 52 standard benchmarks and eight optional OpenGL tests. Launch
DruidFire from Workbench or DruidFireCLI from AmigaShell. Save a run
in Results before quitting to keep a local copy.

New in 1.2.0
------------
* Run eight optional OpenGL tests through MiniGL in the GUI or AmigaShell.
* Compare the same 1,024-triangle torus in immediate and indexed mode.
* Measure texture uploads, alpha blending and an SDL overlay separately.
* Fly through a canyon with 4,930 textured triangles per frame.
* Read the GL renderer, version and available depth information in Results.
* See why a test failed or was skipped in the Results detail and CSV.
* Use the SDL12-RTG 1.2.15 r12 client built into both programs.

Introduced in 1.1.1
-------------------
* Interactive runs stay in RAM until you quit. Use Save in Results to
  keep a named CSV in the Results drawer. Save before quitting.
* Send publishes a run directly from RAM.
* The Results website link (WWW in small windows) opens the online
  viewer through openurl.library and a configured browser.
* Major interface changes in the Benchmarks and Results tabs.
* SDL12-RTG r3 avoids extra pixel conversions on Picasso96.
* The rotozoomer can draw directly into 8-bit and 16-bit SDL surfaces.
* AVS and MilkDrop keep RGB checksums comparable across screen formats.

Introduced in 1.1.0
-------------------
* Search local and online results by name or hardware and compare two
  sets side by side.
* Minimise DruidFire with the minus button. Double-click its Workbench
  icon to restore the window.

Online results viewer
---------------------
Browse published sets and compare them from any web browser at
https://druidscave.alwaysdata.net/

Requirements and installation
-----------------------------
AmigaOS 3.x, a 68020 or later and a hardware FPU (68881/68882 or
integrated). The GUI uses CyberGraphX-compatible RTG, including Picasso96.
CLI OpenGL tests also need RTG. Audio playback uses AHI.
The supplied programs include SDL. Extract druidfire.lha to a writable
location and open the DruidFire drawer. When upgrading, keep your
results.csv, saved Results drawer and any customised server.txt.
Open Local history to see earlier results.csv measurements. Keep
DruidFire.info beside the executable for its Workbench artwork.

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

Optional OpenGL tests
---------------------
Install a compatible minigl.library (Classic 29.1 or later) with a
working 3D driver. The WinUAE checks used Wazp3D Beta 56 and QuarkTex NG
1.2 beta 2. MiniGL and drivers are separate installations. The name
OpenGL alone does not tell you whether hardware acceleration is active.

Choose OpenGL in Benchmarks or select a single GL test. For a window,
match the Workbench depth (16 or 32 bits). For a private screen choose a
supported 16-bit or 32-bit mode. Press Esc to stop. If a library or mode
is unavailable the test reports SKIPPED and leaves the score blank.

  55  GL depth buffer      Four coloured faces with depth testing.
  56  GL Boing texture     The same geometry with a checker texture.
  57  GL immediate torus   1,024 triangles sent through glBegin/glEnd.
  58  GL indexed torus     The same mesh with 16-bit element indices.
  59  GL texture stream    Test 58 with a 16 KiB upload every frame.
  60  GL alpha layers      Eight translucent rings with depth writes off.
  61  GL SDL overlay       Test 58 plus a 192x32 SDL_OPENGLBLIT panel.
  62  GL canyon flight     A 10-second camera loop over a winding river.

The standard 52 tests keep their IDs. The 42-mode sweep and CLI groups
all and graphics exclude OpenGL. The CLI gl and opengl groups open a
window at the Workbench depth. GL scores include presentation. The
render_ms and present_ms fields separate submission and buffer swapping.
Compare driver names and display modes alongside FPS. Software CLI
graphics render offscreen, so their FPS measures a different workload.

The torus uses CPU lighting from rotated normals. The stream test moves
only the pattern. The canyon sends 4,928 terrain triangles plus two for
the sky. On Wazp3D, tests 57-60 and 62 also send a zero-area triangle to
complete the final textured batch before swapping. This costs time in
the measured frame and brings the canyon total to 4,931 on that driver.

AmigaShell examples
-------------------
  DruidFire --compact
  DruidFire --offline
  DruidFireCLI --list
  DruidFireCLI --test "Dhrystone 2.1" >RAM:my-test.csv
  DruidFireCLI --category 3d --resolution 320x240 >RAM:3d.csv
  DruidFireCLI --category opengl --resolution 320x200 >RAM:gl.csv
  DruidFireCLI --test 62 --resolution 640x480 >RAM:canyon.csv
  DruidFireCLI --send RAM:my-test.csv druidscave.alwaysdata.net 80 /amiga/results.php

Use --help for categories and resolutions. CLI uploads use the host,
port and optional path given on the command line. Run --send only for a
file you intend to publish.

Building on Windows
-------------------
Use Windows PowerShell 5.1, tar.exe and the AmigaDev GCC 16 toolchain
with the Amiga SDK and nix20. Run the following command in the source directory.

  powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -DevRoot C:\Ami\dev

The script builds build/DruidFire and build/DruidFireCLI. The default
target is 68020 + FPU. The first build fetches and verifies SDL12-RTG
1.2.15-r12 and the original Dhrystone and Whetstone inputs. For an
offline build, pass -SdlRoot with the extracted static SDK and set
DRUIDFIRE_BENCHMARK_INPUTS to a folder containing dhry-c and whets.c.
For shared linking, pass -Shared -SdlRoot with the SDK directory from
SDL12-RTG_lib.lha and install its SDL12RTG.library 1.13 in LIBS:.
Copy server.txt next to the executable to enable the online controls.

Development notes
https://druid-of-hacra.github.io/druidfire/
Source for this release
https://github.com/DrUiD-of-HaCra/DruidFire68k/releases/tag/1.2.0
SDL source, SDK and build instructions
https://github.com/DrUiD-of-HaCra/SDL12-RTG/releases/tag/1.2.15-r12

Copyright (C) 2026 Daniel 'DrUiD' Betke. DruidFire is GPL-3.0-or-later.
See LICENSE, Licenses/ and THIRD-PARTY.txt.
