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

- Cross-built on Linux with llvm-mingw (Clang, UCRT, static), through `shared/target-platform`,
  as X-Men Legends II is. x86port already emits code for the Windows calling convention.
- Guest memory: the 4 GiB range is reserved with `VirtualAlloc` and each mapped span is committed,
  because Windows does not overcommit.
- Rollback journal: page protection through `VirtualProtect` and a vectored exception handler.
- Music: the in-process FFmpeg decoder that Android uses, so nothing has to be installed.
- Host differences (paths, directory listing, process checks) stay with their present owners.
- Ships as a portable ZIP with `recomplauncher.json` beside the program; no installer.

## Phases

1. The product and its tests build.
2. Tests, the mode menu and a match pass under Wine; the JIT gives the same guest state as on Linux.
3. Online play and rollback.
4. Package, import audit, release and the RecompLauncher entry.

A run on real Windows is needed before the state can be `verified`; Wine alone is not that proof.
