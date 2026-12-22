---
id: 138
title: Far backdrops end in a black gap on wide views
status: resolved
symptom: On the volcanic stage (Queen's Island) in widescreen the background picture stops partway across and the rest of the band is black.
state_items: S006
tags: reported,rendering,widescreen,background
created: 2026-12-22
updated: 2026-12-22
---

Reported 2026-12-22 (Fedora PC). Reproduce with `LF2_STAGE_PREVIEW=Queen's_Island` at 1920x1080.
A preview of every stage at that size shows the same gap on Tai Hom Village, Forbidden Tower
(through the windows), The Great Wall and HK Coliseum.

## Root cause

The far picture of each stage is a single 797 or 800 pixel sheet that does not loop, while the view
is 978 wide at 16:9. Continuing a layer past its picture is declared per stage in
`runtime/overrides/backdrop_layout.h`, and only Lion Forest was declared.

## Fix

Queen's Island, Tai Hom Village, Forbidden Tower and The Great Wall declare their far sheets there,
and the outer pieces (the island's right rocks, the wall's right hills) continue with them on
ultrawide. Shown at 1920x1080 on all four, and at 3440x1440 on Queen's Island and The Great Wall.
HK Coliseum is different: its whole stage is one 4:3 screen (issue 139).
