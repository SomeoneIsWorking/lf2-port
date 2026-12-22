---
id: 153
title: On Linux and macOS there is no music unless ffmpeg is installed
status: investigating
symptom: The AppImage and the Mac app play sound effects but no music on a computer without the ffmpeg program
state_items: S004, S012
tags: audio,music,packaging,ffmpeg
created: 2026-12-23
updated: 2026-12-23
---

Found while fixing the Mac app's libraries. `runtime/audio/music_decode_process.c` runs `ffmpeg` from `PATH`, and
neither package holds it. An app started from the Finder does not even see Homebrew's. Windows, Android and the
browser link the decoder in (`music_decode_libav.c`); Linux and macOS are to do the same.
