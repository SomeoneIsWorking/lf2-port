---
id: 135
title: Guest addresses from the decomp's symbol map
status: done
created: 2026-11-17
---

# Guest addresses from the decomp's symbol map

## Request

2026-12-23: the user wants every port's decomp work to go forward, and for LF2 that means this plan
finished: no guest address written by hand, no change in how the game behaves, and a generator the
other ports can use too.

## Goal

The port reads every guest address, structure size and field offset from constants generated
from `external/lf2-decomp/config/`, never a hand copy. A finding is committed to
the decomp first; the port bumps the submodule in the change that uses it.

## Design

- `third_party/symbol-constants` (its own repository, shared by all ports) turns the decomp's
  `config/symbols/lf2.txt` and `config/layouts/lf2.txt` into `lf2_symbols.h` during the build:
  `LF2_<Name>`, `LF2_<Name>_size`, `LF2_<Struct>_<field>`, `LF2_<Struct>_size`.
- A name is used directly. `world.h` and `overrides.h` keep a port name where they explain a word at
  length, and define it from the generated constant.
- `native_override.c` registers each override by its name in the map.
- Not in the maps, because they are not facts about LF2's own program: the image base
  (`GUEST_IMAGE_BASE`), Win32, COM, CRT and PE structure offsets, and stack arguments. Addresses in
  comments stay as prose.
- Two values are not addresses in the game: the native frame parser's return addresses are
  `LF2_Object_ParseFrames` plus 0 to 4, and the gameplay graphics' are the true return addresses plus 5.
  Nothing returns through them; they are kept as they were.

## Result

Done 2026-12-23: 230 more names and 12 structures in the maps, and no hand-written guest address or field offset
left in the code of `runtime/`. The program behaves as before: of the 223 object files on Linux, 219 have the
same code and data as before the change. The other four are two tests whose source changed, the build's identity
stamp, and `rwatch.c`, where a diagnostic now takes the key array's address from the map. Since the game's code is
the same, no state scan was needed. The Linux tests pass, and the Windows tests under Wine.

A new address is named in the symbol map first and used through the generated constant.
