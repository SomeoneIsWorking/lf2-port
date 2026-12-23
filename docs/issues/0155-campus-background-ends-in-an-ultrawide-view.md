---
id: 155
title: The CUHK campus background ends before the right edge of an ultrawide view
status: open
symptom: On a view wider than 16:9, the CUHK arena's sky, hill and fence stop short of the right side, which is black above the floor.
state_items: S006
tags: rendering,widescreen,background
created: 2026-12-23
updated: 2026-12-23
---

Found while filming the trailer with the published `v0.6.1` at 1920x810 (plan 0156): a black block about a
tenth of the view wide at the right edge, for as long as the view stays that wide. 1920x1080 is filled. The
arena is 1600 wide and its back layers (967, 1170 and 1200 wide, with a second piece from 797 or 800) were
drawn to cover a 794-wide view. Lion Forest, Tai Hom Village and Forbidden Tower fill the same view. Related:
issue 0139, HK Coliseum.
