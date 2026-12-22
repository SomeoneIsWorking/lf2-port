# lf2-port

<a href="https://recomplauncher.com/game/lf2-port"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

A native Linux, macOS, and Android port of **Little Fighter 2 v2.0a**. The
target product keeps the port's native host systems and selected native game
behavior while `shared/x86port` dynamically translates every remaining x86-32
guest instruction from the player's original executable.

It is playable on Linux: VS, Stage, Battle, both Championship modes and Demo run
through the translator with sound. The
[latest release](https://github.com/SomeoneIsWorking/lf2-port/releases/latest)
has packages for Linux, macOS and Android. Play online by code, sprite filters,
lighting and the controls are in the port menu (Escape, Start, or the pause
button on a touch screen).

Still open: Stage Mode has been shown only through Stage 1-5, nothing has been
compared with the original game running on Windows, the Android package has had
little use on real devices, and the macOS renderer has not been confirmed on a
Mac. [Project state](docs/project-state.md) has the detail for each part.

## Intended product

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
graphics rewrite. See the [codemap](docs/codemap.md) for ownership.

## Feature state

The comparison baseline is the unmodified Windows LF2 v2.0a release. These are
the intended differences and their current state; IDs link the summary to the
canonical inventory.

| State item | Capability | State |
| --- | --- | --- |
| S001 | Boot, menus, VS Mode, and Stage Mode with audio | partial — every mode runs through the JIT; Stage Mode shown through 1-5 |
| S005 | Native overrides plus on-demand `x86port` JIT execution | partial — runs every mode and matches x86port's reference interpreter on x86-64; other hosts not compared |
| S006 | Widescreen/ultrawide adds world coverage without stretching | verified |
| S002, S007 | High-resolution pixel-art rendering, lighting, and cast shadows | verified |
| S003 | Persistent remappable keyboard/controller actions | partial — physical-hardware gate pending |
| S008, S009 | Two-controller local play and controller hot-plug | partial — physical-hardware gate pending |
| S010 | Borderless, windowed, fullscreen, and Alt+Enter modes | verified |
| S011 | Modern anti-aliased host text | verified |
| S004 | Linux AppImage first-run file selection | partial — clean-machine release gate pending |
| S012 | macOS native release | partial — Metal acceptance and JIT host gate pending |
| S013 | Android ARM64 release with touch and private setup | partial — ARM64 JIT and hardware gate pending |
| S014, S022, S023 | Play online by code and on a local network, with rollback | partial |
| S024 | Port menu in LF2's own look, for keyboard, controller, mouse and touch | partial — not yet used by hand on a phone |

The full inventory also tracks JIT-default execution policy, repository
hygiene, representative gameplay conformance, and host JIT coverage in
[`docs/project-state.md`](docs/project-state.md).

## Screenshots

![Android Stage Mode with on-screen touch controls](docs/screenshots/android-stage-mode-touch.png)

*Stage Mode with the authored Android touch layer.*

![Native ultrawide Stage Mode PvE](docs/screenshots/stage-mode-pve-ultrawide.png)

*Stage Mode at 3440×1440: the viewport exposes more stage area while preserving
the original pixel geometry.*

![Native widescreen demo match](docs/screenshots/demo-match-widescreen.png)

*A 16:9 world view rather than a stretched 4:3 frame.*

| Port menu | Lighting | Controls |
| --- | --- | --- |
| ![The port menu's first page](docs/screenshots/port-menu-overview.png) | ![The Lighting settings page](docs/screenshots/port-menu-lighting.png) | ![The Controls settings page](docs/screenshots/port-menu-controls.png) |

## Game files are not distributed

This repository and its releases must not contain `lf2.exe`, the original
installer, sprites, audio, data, or a reconstructable instruction-byte corpus.
Little Fighter 2 is freeware by **Marti Wong and Starsky Wong** and remains
their copyright. This is an unofficial project with no affiliation with or
endorsement by the authors.

The finished launcher accepts the player's LF2 v2.0a installer, a complete
extracted tree, or one bounded nested ZIP; validates exact executable and data
identity; and persists the accepted location in OS user data. The gameplay
runtime consumes the authenticated executable directly.

Raw instruction-byte exports remain local because they can reconstruct game
code. Address/name metadata is retained only when a runtime, RE, or
native-override owner consumes it.

## Building and running

There is temporarily no supported gameplay run from this checkout. The `lf2`
target builds on x86-64 with the product runtime and aborts with the exact
unsupported guest instruction once JIT coverage ends. Do not use `./run.sh` or old
end-to-end routes as gameplay evidence until state item S005 reaches the game
frontier. The eventual zero-argument
`./run.sh` remains the shipping interface: a slim `uv run --frozen` shim that
provisions player-owned assets, builds the native/JIT target, and launches it.
It will not run tests or expose an engine selector.

Documentation-only validation available during this planning milestone is
listed in [`docs/running.md`](docs/running.md). The first executable milestone
and the gate that restores product runs are specified in
[`docs/migration.md`](docs/migration.md).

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

## Licence

[MIT](LICENSE) covers this repository's original code and documentation only.
It grants no rights to Little Fighter 2 or its assets.

Built with AI assistance (Claude and other LLMs).
