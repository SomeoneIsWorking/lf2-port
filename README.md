# Little Fighter 2

<a href="https://recomplauncher.com/game/lf2-port"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

A port of **Little Fighter 2 v2.0a**, the 1999 freeware beat 'em up by Marti Wong and Starsky Wong, that
runs natively on **Windows, Linux, macOS and Android**. It is the original game with a wider view, controllers,
touch controls and online play added. You bring the original game files; the port contains none.

**[Download the latest release](https://github.com/SomeoneIsWorking/lf2-port/releases/latest)**

## Showcase

[![Watch the trailer](docs/screenshots/trailer.webp)](https://youtu.be/GzG7w5CDh-o)

*[Watch the trailer](https://youtu.be/GzG7w5CDh-o) (35 seconds), or its [upright version](https://youtube.com/shorts/MEjlt2UlrIg) for phones.*

![A match on an ultrawide screen](docs/screenshots/ultrawide.webp)

*A match on an ultrawide screen: more of the stage is visible, and nothing is stretched.*

![Both screens of an online match](docs/screenshots/online.webp)

*Both screens of one online match.*

| | |
| --- | --- |
| ![Lighting off and on](docs/screenshots/lighting.webp) *The same moment without lighting and with it* | ![Touch controls](docs/screenshots/touch.webp) *Touch controls* |
| ![Four sprite looks side by side](docs/screenshots/sprite-looks.webp) *Four of the seven sprite looks* | ![The Controls settings page](docs/screenshots/port-menu-controls.png) *Every key and button can be changed* |
| ![The port menu's first page](docs/screenshots/port-menu-overview.png) *The port's menu* | ![The Lighting settings page](docs/screenshots/port-menu-lighting.png) *Lighting settings* |

## What the port adds

- **Widescreen and ultrawide.** The view shows more of the stage instead of stretching the picture.
- **Controllers.** Plug one in at any time; a second controller joins as a second player.
- **Touch controls** on a phone or tablet.
- **Play online.** Send a friend a code, or list your game for anyone to join. No account needed.
- **Lighting.** Fighters are shaded and cast shadows; angle, height and strength can be changed.
- **Sprite looks.** Seven presets, from the original pixels to smooth or outlined, with a preview.
- **A menu in the game's own look** (Escape, or Start on a controller) for display, lighting,
  sprites, controls, cheats and online play. Every key and button can be changed there.
- **Updates itself.** The menu says when a new version is out, and installs it when you choose to.
- **Sharp text, full screen and borderless windows.** Alt+Enter switches full screen.

## Start playing

1. **Get the original game.** The port needs Little Fighter 2 **v2.0a**: the installer
   `LF2_v2.0a.exe`, free from [lf2.net](https://www.lf2.net), a .zip of the game, or the folder it
   was installed to. Other versions do not work.

   | Accepted file | Size | CRC32 |
   | --- | --- | --- |
   | `LF2_v2.0a.exe`, the installer | 29,586,263 bytes | `49034b12` |
   | `lf2.exe`, the game itself (in its folder or in a .zip) | 3,424,256 bytes | `937da83c` |

2. **Download the port** for your system from the
   [latest release](https://github.com/SomeoneIsWorking/lf2-port/releases/latest), or let
   [RecompLauncher](https://recomplauncher.com/game/lf2-port) install it.
3. **Start it** and choose the game file or folder when it asks. It asks once.

| System | Needs | File |
| --- | --- | --- |
| Windows | 64-bit Windows 10 version 1903 or later; a graphics driver with Vulkan for lighting and sprite looks | the Windows .zip: unzip it and start `LF2-Port.exe` |
| Linux | x86-64, glibc 2.35 or newer (Ubuntu 22.04 and later) | the AppImage; mark it executable |
| macOS | Apple silicon, macOS 13.3 or newer | the app in the macOS .zip |
| Android | a 64-bit ARM device, Android 7 or newer | the .apk |

The Windows build has been tested with Wine only, not yet on a real Windows PC. It is not signed, so Windows may warn
you the first time: choose More info, then Run anyway.

macOS stops the app the first time, as it is not signed by an Apple developer: allow it under System
Settings > Privacy & Security, then open it again.

To play online, both players need the same version. Windows and Linux players can play together; a Mac plays only with
another Mac, and Android cannot play online. They connect to each other directly,
so each can see the other's internet address. Update before you play:
versions before 0.4.1 have a security problem in online play.

## Known problems

- **HK Coliseum** is drawn one 4:3 screen wide, so a wide view shows nothing beside the arena. The CUHK campus has
  a black strip at its right edge on an ultrawide screen.
- **Stage Mode** has been played through stage 1-5 only; later stages are untested.
- **macOS:** an automated VS match runs correctly at full speed on an M2 Mac; sound, controllers and the other
  modes have not been tried there.
- **Android:** the port has had little use on real devices.
- **Online play** has been tested between two copies on one computer, not between two homes. Two players
  whose routers are both of the strictest kind cannot connect; a phone hotspot for one of them helps.

[Report a problem](https://github.com/SomeoneIsWorking/lf2-port/issues) with your system, the version
and what you were doing.

## For developers

`./run.sh` sets up, builds and starts the port from a checkout. How it works is in
[docs/architecture.md](docs/architecture.md), what is finished in
[docs/project-state.md](docs/project-state.md), and running and testing in
[docs/running.md](docs/running.md).

## Licence and credits

[MIT](LICENSE) covers this repository's own code and documentation. Little Fighter 2, its art, sound
and data belong to Marti Wong and Starsky Wong; none of it is in this repository or its releases.
This is an unofficial project, not connected with or endorsed by them.

Built with AI assistance (Claude and other LLMs).
