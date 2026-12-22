# How the port works

The port runs the player's own `lf2.exe`: its x86-32 code is translated to the host's while the game
runs, and the Windows services it calls are native.

```text
authenticated lf2.exe
        |
native LF2 entry and bounded initialization
        |
LF2 runtime adapter -> x86port JIT -> translated blocks from live guest bytes
        |                    |
        |                    +-> LF2 native overrides by guest address
        +-> Win32 / CRT / DirectDraw / GDI / DirectSound HLE
                                      |
                        SDL3 host presentation, audio, input, and UI
```

JIT execution is the gameplay default. The shared runtime may use a bounded,
reason-coded interpreter fallback only when translation fails, is unsupported,
or cannot execute safely. Explicit interpreter mode is diagnostic-only, and
fallback coverage cannot prove gameplay or performance.

The CPU migration preserves the current Win32, DirectDraw, HLE, native-entry,
native-override, renderer, audio, input, and UI seams. It does not require a
graphics rewrite. See the [codemap](codemap.md) for ownership.

## Repository layout

| Path | Responsibility |
| --- | --- |
| `runtime/app/` | native entry, lifecycle, game-file selection, configuration, user paths |
| `runtime/cpu/` | LF2 memory/PE ownership and the explicit adapter boundary to `shared/x86port` |
| `runtime/win32/` | Win32, CRT, COM, DirectDraw, GDI, DirectShow, and socket/HLE services |
| `runtime/overrides/` | title-specific native behavior and runtime override registrations |
| `runtime/video/`, `runtime/audio/`, `runtime/input/`, `runtime/ui/` | native host subsystems |
| `platforms/` | package/platform composition |
| `tools/` | Python provisioning, build, packaging, RE, and runtime route tools |
| `docs/` | goals, state, migration, ownership, evidence, and RE notes |
| `game/` | player-owned extracted tree; gitignored |

`shared/x86port` owns x86 decoding, architectural state, the diagnostic oracle,
dynamic translation, bounded fallback, executable memory, and block caching.
LF2 does not carry a second implementation.

No game file, installer, sprite, sound or instruction-byte export that could rebuild the game's code is
committed or packaged. Address and name metadata stays only where a runtime, RE or override owner uses it.
