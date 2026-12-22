---
id: 144
title: A Windows build of the port
status: in-progress
created: 2026-12-22
---

Decided 2026-12-22: the port also ships for Windows. The original already runs there, so what
players gain is online play, widescreen, controllers, lighting and sprite looks. This replaces the
earlier position that Windows is only the comparison baseline.

## Design

- `tools/build/windows.py` cross-builds on Linux with llvm-mingw (Clang, UCRT, static) through the pinned
  `shared/target-platform`, as X-Men Legends II is. x86port already emits code for the Windows calling
  convention.
- `runtime/cpu/host_pages.{c,h}` owns page-level memory. On Windows the 4 GiB guest range is reserved, each
  mapped span is committed, and a stray access commits its page, so an untouched address reads zero there as it
  does on Linux. The rollback journal's write faults arrive through a vectored handler.
- Drawing is by Vulkan. SDL would take Direct3D 12 first, for which the port has no shaders, so the port tells
  SDL which kinds it has (`create_gpu_renderer`, `runtime/win32/win32.c`). Without Vulkan the game is still
  drawn, through SDL's own renderer, without lighting or sprite looks; Direct3D 12 shaders would lift that.
- Music: the in-process FFmpeg decoder that Android uses, so nothing has to be installed.
- The program is `LF2-Port.exe`, because `lf2.exe` is the game's own. Its manifest makes UTF-8 the code
  page, so a path in any language works (Windows 10 1903 or later).
- Online play compares `lf2_port_identity`, made from the sources and the kind of processor by
  `tools/build/port_identity.py`, in place of the program file's hash. Windows and Linux players can then
  meet; the start-state and per-frame hashes still end a match that differs.
- `tools/build/windows_package.py` packs a portable ZIP with `recomplauncher.json`, the stages and the
  licences, FFmpeg's LGPL notice among them; no installer.

## Phases

1. The product and its tests build.
2. Tests, the mode menu and a match pass under Wine; the JIT gives the same guest state as on Linux.
3. Online play and rollback, Windows with Windows and Windows with Linux.
4. Package, import audit, release and the RecompLauncher entry.

Progress, 2026-12-22: phases 1 to 3 are shown under Wine; what was seen is state S026. The package's imports are checked. Released in v0.6.0 with `recomplauncher.json`
in the ZIP. Left: a run on real Windows.

A run on real Windows is needed before the state can be `verified`; Wine alone is not that proof.
