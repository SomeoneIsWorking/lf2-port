# Running the port

## Current execution state

The x86-64 `lf2` target links `x86port_runtime`. Its bounded silent ten-frame
run completed native startup and data/art/music initialization, reached the
mode menu, then exited normally. Recursive HLE/guest calls restore the enclosing
interception context; issue #128 records the production-adapter regression and
startup observation. Representative gameplay remains unverified. The direct
engine does not yet provide bounded fallback; ARM64 requires title-specific
qualification independently of the shared backend's availability.

The next differential target is defined in `docs/migration.md`. It executes
guest `0x004031b0` from the authenticated image through `shared/x86port` and
compares complete state and writes with the separately built test oracle.

## Focused boundary validation

`ctest` is the gate. From a configured build directory it runs the product unit
tests plus the source-policy, structure, clang-format and clang-tidy checks (clang-tidy reads only the sources changed since `origin/main`; hosted CI reads all);
`uv run --frozen python tools/build/check_source_policy.py` and
`uv run --frozen python tools/build/check_structure.py` run the two repository
checks on their own. None of them runs the game.

## Shipping launcher contract

`tools/build/source_dependencies.py` owns the immutable x86port and jit-common
revisions. It validates an explicitly
configured or shared checkout as clean and exact, or provisions both under
`build/deps`. CMake consumes only the resolved paths.

After S005 restores the supported product path, zero-argument `./run.sh` must:

1. enter the repository root and delegate to the locked Python bootstrap;
2. resolve redistributable dependencies without Ghidra, Wine, or a prefilled
   JIT cache;
3. resolve player-owned LF2 input by explicit argument, environment/`.env`, then
   documented drop-in location;
4. validate exact LF2 v2.0a identity and the complete data tree;
5. build the native/JIT gameplay target when required; and
6. launch with JIT as the default and no explicit interpreter selector.

`run.sh` is the sole shell script and remains a slim shim. Provisioning,
validation, build policy, cleanup, platform branching, and actionable errors
belong in modular Python. The launcher never runs tests.

Build output belongs under `build/`. Runtime logs, captures, and RE output use
one stable activity directory under ignored `scratch/`, never `/tmp`.

## Player-owned game input

No executable, installer, extracted LF2 data, or reconstructable instruction
bytes may be committed or packaged. Source launch supports a validated explicit
path, environment/`.env` path, and repository drop-in. Packaged first run uses
the platform-native picker and persists the validated selection in OS user
data.

Packaged setup may accept the exact executable or one bounded nested ZIP and may
decode the original installer where supported. It validates exactly one title
match and the complete install before committing a selection. Unsafe paths,
duplicate matches, corrupt archives, and entry/size-budget violations preserve
the previous valid selection.

## Verification layers

### Product-seam suite

`ctest` exercises production modules directly and includes formatting,
Clang-Tidy, structure limits, and portable configuration. Touched C/C++ uses the
tracked clang-format and clang-tidy policy. Maintainer evidence uses Clang
without rejecting GCC or AppleClang for users.

`check_cpp_quality.py` covers every tracked source under `runtime/`, `tests/` and `src/`. A source
left out needs its reason in that script, and a check left out needs one in `.clang-tidy`, which the
pre-release check reads too, so the two agree.

### Separately built oracle target

Diagnostic-only explicit interpreter execution belongs in a separate target.
It initializes independent JIT and oracle state from the same authenticated
image, compares complete architectural state and writes, and stops at the first
divergence.

### Serialized gameplay scenarios

Runtime scenarios launch one product instance at a time and remain
observational. State-anchored inputs report every requested action and reached
screen. A timeout or missing producer is a failure. Physical controllers are
isolated explicitly; automation does not seize focus or play audible output.

The representative restoration scenario is the bounded Stage Mode fight in
`docs/migration.md`. Fallback entries are reported but do not prove gameplay or
performance for the affected region.

## Diagnostics and configuration

- Lucent is the one process logger. `runtime/log/` accepts explicit complete LF2
  records; it does not own timestamps, channels, sinks, or serialization.
- `runtime/app/config.*` owns persisted player settings;
  `runtime/app/environment.*` is the only product environment reader;
  `runtime/app/user_paths.*` owns the LF2 user-data location.
- `lf2 --game <path>` starts with an installer, a ZIP, a game folder or `lf2.exe`, and unpacks an
  archive once. RecompLauncher starts the port this way (`runtime/app/launcher.*`, plan 0143).
- `LF2_*` environment variables are maintainer/diagnostic overrides only and never
  select a CPU engine.
- `LF2_WINDOW=hidden` is the tool mode: an unmapped window on the user's
  session. Combine it with `LF2_UNPACED` and `LF2_QUIT_AFTER=<frames>`.
- `LF2_STATE_HASH=<n>` logs one `frame-state` line every n logic frames with the logic
  and media digests (`runtime/netplay/frame_state.h`); two runs with the same
  inputs must log identical lines. 1 logs every frame and is slow in a large fight.
- `LF2_VIRTUAL_PAD` entries may end in `/p` (`south@match+50/60`): press again every p frames.
- `tools/routes/oracle_test.py --build-dir <dir> [state ...]` compares the JIT with x86port's
  reference interpreter. Build it first with `cmake --build <dir> --target lf2_oracle`
  (`docs/isa-scope.md`, Reference comparison).
- The port menu's Play online page hosts a game, copies its code and pastes a friend's; Open games under it lists games to join
  (`runtime/ui/online_ui.cpp`). Both games go back to the state they loaded with, and both then play through
  the rollback engine, each logging a final state hash every 60 frames. Config `lobby_server <url>`
  adds a self-hosted lobby server, `nostr_lobbies off` uses no Nostr relay (a friend behind a router then
  passes a reply code back by hand), `nostr_relays <ws(s) URLs, comma-separated>` uses other relays, and
  `online_listed on` lists a hosted game.
- `LF2_ROLLBACK_CHECK` runs every frame unshown, loads it back from its snapshot
  and runs it again shown, logging any frame whose two runs end differently
  (`runtime/netplay/rollback_check.h`); `tools/routes/rollback_test.py` compares
  it with a plain run.
- `LF2_WALL_EPOCH=<unix seconds>` fixes the guest calendar's epoch so two runs
  see the same dates (`runtime/win32/guest_clock.h`).

## Release qualification

A package is not release-qualified until it contains only redistributable
native/JIT code and resources, passes no-terminal first-run selection, defaults
to the JIT without an explicit interpreter mode, reports bounded fallback
coverage, and passes the representative gameplay gate on the released host.

Desktop results do not qualify Android. Android additionally requires signed
physical-device evidence for touch/controller switching, orientation,
audio/lifecycle correctness, loading, memory, sustained frame-time percentiles,
and thermal behavior.

Before making a `v*` tag, whose push starts publishing, run the full static check on a current build
tree and tag only when it exits 0:

```sh
tidy_cache.py release . -p build/agent
```

It runs clang-tidy, with the slow analyzer checks that everyday runs leave out, over the sources
changed since the last tag. `release.yml` runs no clang-tidy of its own.

Then make the release, with its notes for players in a file:

```sh
LF2_ANDROID_VERSION_NAME=MAJOR.MINOR.PATCH uv run --frozen python tools/build/android.py --release
uv run --frozen python tools/release.py apk MAJOR.MINOR.PATCH --signing FOLDER
uv run --frozen python tools/release.py cut MAJOR.MINOR.PATCH --notes-file NOTES.md
uv run --frozen python tools/release.py check MAJOR.MINOR.PATCH
```

The Android package is built and signed here, never on GitHub, from the clean commit the tag will name. `apk` signs
it with the key in FOLDER (`release.keystore`, `alias`, `store-password`, `key-password`) and refuses a package without
the published versions' certificate.

`cut` makes a draft and pushes the tag. The workflow the tag starts builds the asset-free Linux AppImage, Windows ZIP
and Apple Silicon `.app` ZIP, checks the exact package set, attests that it built them, and adds
them to the draft; it fails when there is no draft. `check` waits for it, adds the Android package, checks the sums, the version and the updater's
keys inside the packages, plays a match with the Linux and the Windows package, signs the list the port's updater asks for (`self-update.json`, with the key in
`~/.config/port-signing`), publishes, and updates the packages of the release before it from the public page, on Linux
and under Wine. The AppImage catalog (appimage.github.io) tests only the latest full release, never a prerelease.

The `.zsync` file and the package names stay as they are: the AppImages up to 0.6.1 and the Android app find a new
version by them.

To try an update before anything is released, build two versions with a test key and let the older one replace itself:

```sh
key=$(python3 third_party/self-update/tools/local_release.py key build/update-keys working)
uv run --frozen python tools/build/appimage_container.py --release --version 1.0.0 --test-key "$key" --output build/release/old/LF2-Port-x86_64.AppImage
uv run --frozen python tools/build/appimage_container.py --release --version 1.1.0 --test-key "$key" --output build/release/new/LF2-Port-x86_64.AppImage
uv run --frozen python tools/update_check.py linux --keys build/update-keys --old 1.0.0=build/release/old/LF2-Port-x86_64.AppImage --new 1.1.0=build/release/new/LF2-Port-x86_64.AppImage
```

`tools/build/windows.py` and `tools/build/windows_package.py` take the same three options, and `update_check.py windows`
runs under Wine. `tools/build/windows.py --test` runs the port's tests there.

The AppImage is built in the shared Ubuntu 22.04 image (submodule `third_party/ubuntu-build-image`)
by `uv run --frozen python tools/build/appimage_container.py`, locally under podman and in
the workflow under docker. Inside it, `tools/build/release_dependencies.py` builds the pinned
SDL stack (the `lf2/release-3.4.14` fork branch, whose X11 `WM_NAME` the catalog's `xdotool`
finds) and a static FreeType, then `build.py` and `appimage.py` run as on the host.
`appimage.py` refuses any bundled ELF that needs a glibc newer than 2.35. To check a package
the way the catalog does, start it with no arguments, a fresh `HOME` and no game files
under Xvfb in Ubuntu 22.04: the setup window must be visible to
`xdotool search --onlyvisible --name .` within 30 seconds. A manual dispatch on `main` is a
package smoke build and uploads nothing. To fill a tag's draft again, dispatch
the workflow **at that same tag ref** with `publish=true`; the workflow rejects
a requested tag that differs from its source ref. Branch smoke packages use
the unpublishable `0.0.0` version. Update LF2's entry in the
sibling `pages` repository from the published release and current feature state.

## Android shared build and runtime owners

`uv run --frozen python tools/build/android.py` assembles the native/JIT APK using
`platforms/android/android-port-profile.json`. The profile owns arm64-v8a, the
existing API 24 floor, and the NDK, which selects the prefix android-port shares between projects; `--work-dir`
relocates title build outputs without creating another dependency prefix. The
Android tool resolves the pinned `android-port` source through the same immutable
dependency resolver as runtime sources. `--native-only` stops after ELF inspection;
`--release` builds the unsigned package that `tools/release.py apk` signs. No game executable
is a build input or APK payload. `--install` names the profile's ADB serial and
uses the shared emulator lock for device commands.

Shared android-port supplies SDL3, SDL3_image, SDL3_ttf, FreeType, bzip2, and
FFmpeg ASF/WMA using its common prefix; LF2 no longer clones or builds these in a
private Android dependency implementation. The title still owns installer identity,
complete-install validation, stage resources, package metadata and updater policy.
`Lf2Activity` hands SAF copying/grants/cancellation to shared android-port's
`AndroidDocumentImport`, then
retains its existing native validation callback before publishing the validated
contained directory through android-port. A selected `lf2.exe` still requests its whole
folder; ZIP and original installer selections still use the native resolver.

The Android Activity saves android-port's pending picker identity and rebinds its result
to the recreated Activity. A shared foreground notification displays live file/byte
counts while copying, then remains through native validation until commit or rejection.
A selected document uses its reported total for determinate progress; a SAF tree stays
indeterminate because its provider may not report a reliable total.
