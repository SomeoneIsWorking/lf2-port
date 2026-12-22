#!/usr/bin/env python3
# /// script
# requires-python = ">=3.12"
# dependencies = ["fonttools", "pillow"]
# ///
"""Author the port menu's pixel faces: uv run --script tools/build/pixel_font.py

LF2 draws its own menu labels as small unsmoothed Verdana, enlarged with the rest of its art. Each
face here is DejaVu Sans rasterised without smoothing at one of the game's label sizes, with every
lit pixel written as a square, so at that font size one font pixel is one pixel of the game.
The output is committed; run this again after changing SIZES or CHARACTERS.
"""

from pathlib import Path

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from PIL import Image, ImageDraw, ImageFont


FONTS = Path(__file__).resolve().parents[2] / "assets" / "fonts"
SOURCE = FONTS / "DejaVuSans.ttf"
# menu.rcss uses each face only at its own size in dp.
SIZES = {"Label": 13, "Choice": 18, "Title": 25}
CHARACTERS = [chr(c) for c in range(0x20, 0x7F)] + list("°×–—…’")
UNITS_PER_PIXEL = 64


def runs(image: Image.Image) -> list[tuple[int, int, int]]:
    """Each lit horizontal run as (row, first column, end column)."""
    found = []
    for y in range(image.height):
        x = 0
        while x < image.width:
            if not image.getpixel((x, y)):
                x += 1
                continue
            start = x
            while x < image.width and image.getpixel((x, y)):
                x += 1
            found.append((y, start, x))
    return found


def rasterise(font: ImageFont.FreeTypeFont, character: str, size: int) -> tuple[list[tuple[int, int, int]], int]:
    """The character's runs, rows counted up from the baseline, and its advance in pixels."""
    canvas = Image.new("1", (3 * size, 3 * size))
    draw = ImageDraw.Draw(canvas)
    draw.fontmode = "1"
    draw.text((size, 2 * size), character, font=font, fill=1, anchor="ls")
    lit = [(2 * size - 1 - y, a - size, b - size) for y, a, b in runs(canvas)]
    advance = round(font.getlength(character))
    if lit:
        # Unsmoothed neighbours need a clear column between them.
        shift = max(0, -min(a for _, a, _ in lit))
        lit = [(y, a + shift, b + shift) for y, a, b in lit]
        advance = max(advance, max(b for _, _, b in lit) + 1)
    return lit, advance


def build(name: str, size: int) -> Path:
    source = ImageFont.truetype(str(SOURCE), size)
    ascent, descent = source.getmetrics()
    glyphs, metrics, cmap = {}, {}, {}
    pen = TTGlyphPen(None)
    glyphs[".notdef"], metrics[".notdef"] = pen.glyph(), (size // 2 * UNITS_PER_PIXEL, 0)
    for character in CHARACTERS:
        lit, advance = rasterise(source, character, size)
        pen = TTGlyphPen(None)
        for y, a, b in lit:
            corners = [(a, y), (a, y + 1), (b, y + 1), (b, y)]
            pen.moveTo(tuple(v * UNITS_PER_PIXEL for v in corners[0]))
            for corner in corners[1:]:
                pen.lineTo(tuple(v * UNITS_PER_PIXEL for v in corner))
            pen.closePath()
        glyph = f"uni{ord(character):04X}"
        glyphs[glyph] = pen.glyph()
        metrics[glyph] = (advance * UNITS_PER_PIXEL, min((a for _, a, _ in lit), default=0) * UNITS_PER_PIXEL)
        cmap[ord(character)] = glyph

    font = FontBuilder(size * UNITS_PER_PIXEL, isTTF=True)
    font.setupGlyphOrder(list(glyphs))
    font.setupCharacterMap(cmap)
    font.setupGlyf(glyphs)
    font.setupHorizontalMetrics(metrics)
    font.setupHorizontalHeader(ascent=ascent * UNITS_PER_PIXEL, descent=-descent * UNITS_PER_PIXEL)
    font.setupNameTable({
        "familyName": f"LF2 Menu {name}",
        "styleName": "Regular",
        "copyright": "Pixel rendering of DejaVu Sans. Copyright (c) 2003 by Bitstream, Inc.; DejaVu changes are in the "
                     "public domain. See LICENSE-DejaVu.txt.",
    })
    font.setupOS2(sTypoAscender=ascent * UNITS_PER_PIXEL, sTypoDescender=-descent * UNITS_PER_PIXEL,
                  usWinAscent=ascent * UNITS_PER_PIXEL, usWinDescent=descent * UNITS_PER_PIXEL)
    font.setupPost()
    # Fixed dates, so the same input gives the same file.
    font.updateHead(created=0, modified=0)
    font.font.recalcTimestamp = False
    output = FONTS / f"LF2Menu-{name}.ttf"
    font.save(output)
    return output


if __name__ == "__main__":
    for face, pixels in SIZES.items():
        path = build(face, pixels)
        print(f"{path.name}: {pixels} px, {path.stat().st_size} bytes")
