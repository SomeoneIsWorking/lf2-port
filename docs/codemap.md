# LF2 port — codemap

This map owns responsibility and placement only. Capability state belongs in
`docs/project-state.md`, product intent in `docs/project-goals.md`, execution
order and acceptance gates in `docs/migration.md`, and evidence in the issue,
claim, instrument, and RE-frontier registries.

## Architecture

```text
player-owned LF2 image and tree
              |
runtime/app: identity, selection, native entry, lifecycle, configuration
              |
runtime/cpu LF2 adapter ---------> shared/x86port product JIT
      |                                  |
      |                                  +-- live guest blocks/code cache
      |                                  +-- bounded, counted fallback on JIT failure
      +-- title interception policy
            |                 |
            |                 +-- runtime/overrides: native game behavior
            +-- runtime/win32: Win32/CRT/COM/HLE services
                                      |
             video | audio | input | UI | platform/package owners

separately built test target: same state/memory seam + x86port oracle
```

The existing native host is preserved. CPU execution enters the current HLE,
DirectDraw, audio, input, and renderer owners through interception callbacks;
those subsystems are peers, not parts of the JIT. A renderer refactor is not a
CPU-migration prerequisite.

## Ownership table

| Subsystem | Responsibility | Current/target location | Entry point or boundary | Deep doc |
| --- | --- | --- | --- | --- |
| Product composition | Compose game-file resolution, host subsystems, native entry, and the one gameplay executor | `runtime/app/` | `main.c`, `port_entry.c` (startup), `main_loop.{c,h}` (the game's main loop, one logic frame per advance), `guest_calls.{c,h}` (calls into guest code and imports) | `docs/migration.md` |
| Game-file identity and activation | Resolve installer/EXE/tree/ZIP inputs, validate exact LF2 identity and complete data, persist accepted root | `runtime/app/` | `game_identity.h` (the accepted files), `game_data.c`, `game_selection.cpp`, `installer_extract.cpp` | `docs/running.md` |
| Typed configuration | Own defaults, validation, load/save, settings schema, and the only process-environment read boundary | `runtime/app/` | `config.c`, `options.c`, `environment.c`, `environment_keys.inc` | `AGENTS.md` |
| OS user-data placement | Compose LF2-specific filenames below Lucent's portable user-data root | `runtime/app/` and Lucent platform support | `user_paths.cpp` | `AGENTS.md` |
| Native startup | Bypass guest PE entry/WinMain and run verified bounded initialization before normal guest execution | `runtime/app/`, `runtime/overrides/` | `port_entry.c`, `startup_init.c`, `startup_frontend.c`, `startup_world.c`, `boot_guest.c` | `external/lf2-decomp/docs/re-frontier.md` |
| LF2 executor adapter | Bridge the established LF2 memory/PE/service owners to `x86port` CPU state, runtime calls, interception, exits, and invalidation | `runtime/cpu/` | One cohesive executor interface consumed by `port_entry.c` and overrides | `docs/migration.md` |
| x86 CPU and JIT | Decode, architectural state, flags, x87/SSE, exceptions, host emission, executable memory, and translated-block lifetime | Exact checkout resolved by `tools/build/source_dependencies.py` | `x86port` public product API | `docs/migration.md` |
| Bounded product fallback | Preserve architectural progress after failed/unsupported compilation or unsafe translated execution; report reason and coverage | Exact x86port checkout | Internal x86port product contract, never an LF2 engine selector | `docs/migration.md` |
| Test oracle | Independent diagnostic execution over the same CPU/memory contract | Exact x86port checkout plus LF2 test composition | Separately built test target | `docs/migration.md` |
| Guest memory and PE image | Map the authenticated PE and guest arenas; expose checked reads/writes and executable-write notification | `runtime/cpu/` | `guest.c` (PE loading), `guest_memory.{c,h}` (backing and checked native spans), `guest_journal.{c,h}` (page pre-images for rollback), `host_pages.{c,h}` (the host's reservation, protection and write faults), `guest_arena.{c,h}` (bounded allocation), `guest_map.h` (address ownership) | `docs/migration.md` |
| Runtime interception | Classify import/HLE sentinels, native overrides, scoped original calls, return sentinels, and bounded exits | `runtime/cpu/`, `runtime/overrides/`, `runtime/win32/` | LF2 executor dispatch callback | `docs/migration.md` |
| Guest addresses and layouts | Every guest address, structure size and field offset, made during the build from the decomp's maps | `external/lf2-decomp/config/`, `third_party/symbol-constants/` | generated `lf2_symbols.h` (`LF2_<name>`), CMake target `lf2_symbols` | `docs/plans/0135-addresses-from-the-decomp-symbol-map.md` |
| Native override registry | Associate complete runtime guest identity/address with typed native behavior; provide scoped original-call policy | `runtime/overrides/` | `native_override.c`, `native_override.h`, plus the executor adapter | `external/lf2-decomp/docs/re-frontier.md` |
| Native game behavior | Own deliberate LF2 behavior replacements and enhancements by subject | `runtime/overrides/` | `assets.c`, `background.c`, `boot_guest.c`, `cheats.c`, `coop.c`, `hud.c`, `input.c`, `menu.c`, `objects.c`, `screens.c`, `text.c`; `session_inputs.h` (session devices and snapshot sections) | `external/lf2-decomp/docs/re-frontier.md` |
| Win32 and CRT HLE | Window/message, CRT/import, case-insensitive path, GDI, DirectShow, and socket services | `runtime/win32/` | `imports.c`, `crt_random.c` (MSVCR80's generator and its state), `guest_clock.c` (guest time and calendar: frames plus credited waits, never the wall), `win32.c`, `paths.c`, `gdi.c` (handles/painting), `gdi_bitmap.c` (bounded bitmap files/resources), `dshow.c`, `wsock.c`, `recording_stream.c` (the stream a finished recording is saved with) | `external/lf2-decomp/docs/notes/platform-surface.md` |
| Guest allocation policy | Preserve each subsystem's addresses, alignment, bounds and session lifetime | `runtime/win32/`, `runtime/video/`, `runtime/audio/` | `guest_heap.c`, `com.c`, `surface_memory.c`, `dsound.c` consume `guest_arena.h` | `docs/migration.md` |
| DirectDraw COM boundary | Guest-memory COM vtables and DirectDraw calls into the native video owner | `runtime/win32/`, `runtime/video/` | `com.c`, `ddraw.c` | `external/lf2-decomp/docs/notes/platform-surface.md` |
| Video presentation | Completed-frame lifecycle, classic/native renderer, texture ownership, lighting, stage geometry, and diagnostics | `runtime/video/`, `runtime/shaders/`, `stages/` | `host_frame.c`, `render.c`, `engine.c`; `frame_capture.c` owns state-anchored image and guest-memory captures | `docs/stage-geometry.md` |
| Audio | DirectSound guest surface, mixer, and platform music decode | `runtime/audio/` | `dsound.c`, `mixer.c`, `music_decode_libav.c` (FFmpeg, linked in) | `external/lf2-decomp/docs/notes/platform-surface.md` |
| Input | Keyboard, gamepad, touch state, stable action bindings, and device ownership | `runtime/input/` | `bindings.c`, `keyboard.c`, `gamepad.c`, `touch_input.cpp` | `docs/running.md` |
| Custom multiplayer | LF2's side of Lucent's peer-to-peer transport and the shared rollback engine: meeting by code, the session hello and its start (`online_session`), each game going back to the state it loaded with (`start_state`, over `host_state`), the open games and seats asked through Lucent's directories (`lobby_list`), the state hash (`frame_state`), snapshots in ring slots (`rollback_state`) and their per-frame check (`rollback_check`), LF2 as the engine's `Runtime` (`game_runtime`), the session hello wire contract, which build may meet which (`port_identity.h`, written by `tools/build/port_identity.py`); independent of guest Winsock | `runtime/netplay/` | `online_session.h`, `game_runtime.h`, `frame_state.h`, `rollback_state.h`, `packet.h` | `docs/plans/0129-online-multiplayer.md` |
| Host UI | The port menu (pages in the game's own look), RmlUi backends, the first-run setup screen and what it asks for, device art, and touch presentation; edits configuration but does not own it. The setup screen itself is `shared/setup-ui`; `setup_screen.cpp` drives it and `setup_screen_policy.cpp` says what LF2 asks for and how it judges the answer | `runtime/ui/` | `settings_ui.cpp` (the menu's model and lifetime), `menu_document.cpp` (its pages and rows), `menu.rcss` (its look), `menu_navigation.cpp` (page tree and focus), `device_assets.c` (shared control pictures), `sprite_preview.cpp` (the Sprites page's fighter), `game_bitmap.cpp` (pictures from the player's files), `online_ui.cpp` (Play online and Open games), `setup_screen.cpp`, `setup_screen_policy.cpp`, `touch_controls.c` | `AGENTS.md` |
| Game-file picker | Asking the host for the location holding the player's LF2 files: SDL's chooser on desktop, the Activity's SAF hand-off on Android. Decides nothing about what the location contains | `runtime/platform/` | `game_picker.c` | `docs/running.md` |
| Platform integration | Android title JNI/window policy and setup wording; shared/android-port owns Activity lifetime, SAF bounded staging and contained-directory publication. `Lf2StageAssets` owns bundled title stage extraction | `runtime/platform/`, `platforms/android/` | `android_bridge.c`, `window_policy.c`, `Lf2Activity.java` | `docs/running.md` |
| Process logging | Accept explicit typed LF2 records and delegate sink/filter/format policy to Lucent; product modules never write standard streams directly | `runtime/log/`, `third_party/lucent/` | `lf2_log.cpp` | `AGENTS.md` |
| Build and launch | Locked Python provisioning/build policy, immutable shared-runtime pins, and a slim zero-argument shell shim | `bootstrap.py`, `run.sh`, `tools/build/`, `CMakeLists.txt` | `run.sh` -> `bootstrap.py`; `tools/build/source_dependencies.py` | `docs/running.md` |
| Packaging and release publication | AppImage, macOS app, and title Android assembly/signing/updater/content policy; validate a single tag/version and exact package set before GitHub publication. Android profiles consume shared/android-port native dependencies, runtime staging, JDK selection and APK runtime checks | `tools/build/`, `platforms/`, `.github/workflows/release.yml`, `CMakeLists.txt` | `appimage.py`, `appimage_container.py`, `release_dependencies.py`, `macos.py`, `android.py`, `release_context.py`, `release_manifest.py`, `tools/release.py` | `docs/running.md` |
| Browser gesture reachability | Give the game canvas the browser's own scroll, pinch, callout and overscroll gestures, through the shared owner rather than a local declaration | `web/app.mjs`, `web/style.css`, shared `web-port` `platforms/web/canvas.mjs` | `claimCanvasGestures` | `docs/project-state.md` |
| Browser package | Build the asset-free native/JIT WASM product with shared web-port storage and isolation, and upload its CI artifact; sibling `pages` owns public deployment | `tools/build_web.py`, `.github/workflows/browser-package.yml`, `web/`, `src/web/`, shared `web-port` runtime | `build_web.py` | `docs/project-state.md` |
| Runtime route verification | State-anchored interactive scenarios, capture/analyzer helpers, and positive/negative reachability evidence | `tools/e2e.py`, `tools/routes/` | `tools/e2e.py` | `docs/migration.md` |
| Updates | Finding, checking, installing and starting a newer version of the port, and going back when it does not start; what a package says it is and whose updates it takes | `third_party/self-update/`, `runtime/app/update.*`, `runtime/ui/update_ui.*`, `tools/build/product_version.py`, `tools/release.py`, `tools/update_check.py` | `update_startup()` and `update_finish()` in `main.c` | `docs/plans/0157-shared-updater.md` |
| Launcher contract | What RecompLauncher tells the port: updates off, one folder to write in, Big Picture full screen; and the file it reads from each release | `runtime/app/launcher.*`, `recomplauncher.json` | `launcher_active()` | `docs/plans/0143-recomplauncher.md` |
| JIT state scan | Run boot, VS, Stage, both championships, Battle and Demo hidden and unpaced; report each state's JIT stats, first stop and screens reached | `tools/routes/jit_scan.py` | `jit_scan.py [state ...]` | `docs/isa-scope.md` |
| JIT reference comparison | `lf2_oracle`: the product's objects with x86port's interpreter behind the engine API, never built by default or packaged; compares guest-state digests with the JIT's, state by state | `tests/oracle/`, `tools/routes/oracle_test.py` | `oracle_test.py [state ...]` | `docs/isa-scope.md` |
| Offline verification | Unit, format, lint, structure, asset, and package checks | `tests/`, `tools/build/` | CTest and repository Python checks | `AGENTS.md` |
| Windows build and package | Cross-build the program and its tests on Linux with the pinned llvm-mingw, and pack the portable ZIP | `tools/build/windows.py`, `tools/build/windows_package.py`, `platforms/windows/` | `source_dependencies.py` -> `shared/target-platform` | `docs/plans/0144-windows-build.md` |
| Asset-free CI | Build the Linux x86-64 native/JIT product and run focused boundary/quality tests from exact full-history inputs without `lf2.exe` or other game assets | `.github/workflows/ci.yml` | GitHub Actions -> `tools/build/build.py` and focused CTest | `docs/project-state.md` |
| Reverse engineering | The decomp submodule owns the symbol map, RE notes, prior art, the binary-grounding chain and the tools that read the game or a .data dump; the port keeps the diagnostics that read its own logs and Wine traces | `external/lf2-decomp/`, `tools/re/` | `external/lf2-decomp/config/symbols/lf2.txt`; `tools/re/bg_table_check.py`, `check_arity.py`, `diff_trace.py`, `find_path.py`, `stage_gaps.py` | `external/lf2-decomp/AGENTS.md` |

## Where does new work go?

| Change | Owner |
| --- | --- |
| x86 decode, flags, instruction semantics, x87/SSE, emitter, or cache behavior | `shared/x86port` |
| LF2 CPU/memory conversion, interception, bounded runtime call, or executable-write notification | LF2 executor adapter under `runtime/cpu/` |
| A title address, identity check, native override, or scoped original-call registration | `runtime/overrides/` |
| Win32/CRT/GDI/COM behavior visible to any LF2 guest call | `runtime/win32/` or the existing host subsystem it forwards to |
| Drawing, textures, lighting, frame lifetime, or GPU diagnostics | `runtime/video/` |
| Persistent user option, default, or environment override | `runtime/app/config.*`, `runtime/app/options.*`, and typed keys in `runtime/app/environment*` |
| LF2 multiplayer session or input-frame protocol | `runtime/netplay/`; feed the established per-frame input owner only after session synchronization is proven |
| Settings presentation for an existing option | `runtime/ui/` |
| Cross-platform logging behavior | Lucent; LF2-specific explicit record adaptation stays in `runtime/log/` |
| Product launch/build/provisioning policy | Python owner in `bootstrap.py` or `tools/build/`; never `run.sh` |
| Browser package or release handoff | `tools/build_web.py` and `.github/workflows/browser-package.yml`; public hosting belongs to sibling `pages` |
| Shared x86port/jit-common revision, checkout validation, or provisioning | `tools/build/source_dependencies.py` |
| Repeatable gameplay scenario or runtime discriminator | `tools/routes/`, registered once in `tools/e2e.py` |
| Binary-derived fact or native replacement grounding | `external/lf2-decomp/docs/re-frontier.md` for the replacement chain, `docs/isa-scope.md` for instruction coverage, or one open issue |

## Source tree

```text
lf2/
├── runtime/
│   ├── app/         native entry, lifecycle, selection, configuration, user paths
│   ├── cpu/         LF2 PE/memory owner and x86port integration boundary
│   ├── win32/       Win32/CRT/GDI/COM/HLE services
│   ├── overrides/   title-native behavior and runtime override registrations
│   ├── video/       renderer and completed-frame ownership
│   ├── audio/       DirectSound and native mixing/decode
│   ├── input/       keyboard, controllers, touch, action bindings
│   ├── netplay/     custom session and input-frame protocol
│   ├── ui/          RmlUi/setup/touch presentation
│   ├── platform/    platform runtime glue
│   ├── log/         LF2-to-Lucent adapter
│   └── shaders/     authoritative renderer shaders
├── platforms/       package/platform metadata and composition
├── stages/          optional authored native stage geometry
├── tests/           product seams and separately built test target (diagnostics included)
├── tools/           Python build, packaging, RE, and runtime route tooling
└── docs/            intent, state, migration, ownership, and RE facts
```
