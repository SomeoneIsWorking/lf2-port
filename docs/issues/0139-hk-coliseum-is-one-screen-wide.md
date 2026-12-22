---
id: 139
title: HK Coliseum's arena covers only the left of a wide view
status: open
symptom: On a view wider than 4:3, HK Coliseum's lights, crowd and ring end at 794 pixels and the right side is black above the floor.
state_items: S006
tags: rendering,widescreen,background
created: 2026-12-22
updated: 2026-12-22
---

Found while fixing issue 138, with `LF2_STAGE_PREVIEW=HK_Coliseum` at 1920x1080. The stage is 794 wide
and never scrolls, so the wide view sits at its left edge. Mirroring the picture as issue 138 does
would draw a second ring beside the first, with its corner posts meeting in the middle. Centring the
arena in the view, or continuing only the crowd and the dark hall, are the options to compare.
