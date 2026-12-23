---
id: 156
title: A trailer of the port's features on the SomeoneIsWorking YouTube channel
status: done
created: 2026-12-23
---

Trailers for the ports were asked for on 2026-12-23, mostly about what each port adds rather than the game itself, and
may be posted without being watched first. 30 to 45 seconds in landscape, and a portrait Short from the same takes.

## Shots, strongest first

| Feature | How it is shown |
| --- | --- |
| Widescreen and ultrawide | The window grows from 4:3 to 16:9 to ultrawide while the fight goes on |
| Play online by code | The Play online page as the code is copied, then both screens of one online match |
| Lighting and shadows | The same moment without and with them, a line drawn across |
| Touch controls | Fingers on the buttons |
| Sprite looks | One moment in four of the seven looks |
| Controllers | The controls page, a button being changed |
| Platforms | The end card, which also names the authors and lf2.net |

Left out: Stage Mode and Cheats, which are the original game's, and full screen, which cannot be seen in a video.

## How it is made

- `tools/trailer.py` films the published AppImage, and `tools/trailer_shots.json` holds the cut. re-harness
  `film_sdl3.py` films and `trailer_cut.py` cuts; both gained what LF2 needed.
- The takes hold sound effects only: the game's copy they play has no music files. The one music track is the game's main
  theme, laid over the cut.
- The arena is picked by the frame Fight! is pressed on. HK Coliseum (issue 0139) and, for ultrawide, the campus
  (issue 0155) are avoided.
- The invite code is made in a network of its own with a made-up address, and is never on screen.
- Every take runs with the same `LF2_WALL_EPOCH`: the fight follows the calendar, so takes shown side by side differ
  without it. With it, original, outlined and chunky sprites give the same logic hashes over all 1,700 game frames compared.
- Uploaded unlisted; public only if YouTube's copyright check is clean.

## Result

Public since 2026-12-23, both 35 seconds; YouTube's check found no copyrighted content in either.

- Landscape: https://youtu.be/GzG7w5CDh-o
- Short: https://youtube.com/shorts/MEjlt2UlrIg

The README opens with the trailer, and its pictures come from the takes; the three menu pictures come from
`tools/capture_readme_gallery.py`.
