#!/usr/bin/env python3
"""Makes the pixel-fitted copies of the interface fonts in native/assets/fonts/.

At the small sizes of a dense interface, letters look sharp only when their tops and bars fall on whole
pixels. JUCE draws outlines as they come, without fitting them, so this script does it once, ahead of time:
for each size in use it loads every letter through FreeType's light auto-hinter (which moves points up and
down only, never sideways) and saves the fitted outlines as a small font of its own. Theme.hpp picks the copy
made for the size it needs and falls back to the original font at any other size.

The stems also get a touch wider in the copies meant for light letters on a dark ground and a touch thinner in
the "Ink" copies, for dark letters on a light ground. That evens out how the two look on a screen, where light
blurs the edges of what is lit.

    pip install fonttools freetype-py
    python3 native/tools/fit_fonts.py

The copies are modified versions of Open Sans, Share, Roboto Condensed and Barlow, under the same SIL Open Font License;
their names do not use the reserved name "Share".
"""
import ctypes
import io
import pathlib
from array import array

import freetype
from freetype import raw
from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.ttLib.tables import ttProgram
from fontTools.ttLib.tables._g_l_y_f import Glyph, GlyphCoordinates

FOLDER = pathlib.Path(__file__).resolve().parent.parent / "assets" / "fonts"

LIGHT, PLAIN, DARK, FULL = 8, 0, -6, 24  # how much wider the stems get, in 1/64 of a pixel

# original file, name of the copies, stems and sizes in pixels
FACES = [
    ("OpenSans-Regular", "ZestSans", LIGHT, [9.8, 10, 11, 11.2, 12, 12.6, 13, 14, 15.4, 18.2]),
    ("OpenSans-Regular", "ZestSansInk", DARK, [9.8, 11.2]),
    ("OpenSans-Bold", "ZestSansBold", LIGHT, [10, 11, 12, 13]),
    ("OpenSans-Bold", "ZestSansBoldInk", DARK, [11.2]),
    ("OpenSans-Medium", "ZestSansMedium", LIGHT, [8.4, 11.2, 12.6]),
    ("OpenSansCondensed-Regular", "ZestSansNarrow", LIGHT, [9.8, 10.5, 12, 12.6, 14, 15.4, 16.5, 16.8, 18.2, 23.8]),
    ("OpenSansCondensed-SemiBold", "ZestSansNarrowBold", LIGHT, [9.8, 11.2, 12.6]),
    ("OpenSansCondensed-Light", "ZestSansThin", LIGHT, [14, 15.4, 16.8, 18.2, 22.4, 23.8, 35]),
    ("OpenSansCondensed-Light", "ZestSansDigits", FULL, [14, 18.2]),
    ("OpenSansCondensed-Light", "ZestSansThinInk", DARK, [12.6, 18.2]),
    ("Share-Regular", "ZestTech", LIGHT, [11.2, 14, 15.4]),
    ("Share-Bold", "ZestTechBold", LIGHT, [14]),
    ("RobotoCondensed-Regular", "ZestLabel", PLAIN, [8.4, 9.8, 11.2, 16.8]),
    ("Barlow-Medium", "ZestTab", LIGHT, [11.2]),
]
# Latin with its accents, Greek, Cyrillic, punctuation, arrows and signs; the system draws any other letter
LETTERS = [*range(0x20, 0x7F), *range(0xA0, 0x180), 0x192, *range(0x218, 0x21C), *range(0x2C6, 0x2DE), *range(0x370, 0x460), 0x490, 0x491,
           *range(0x1EA0, 0x1EFA), *range(0x2010, 0x2045), 0x20AC, 0x2116, 0x2122, *range(0x2190, 0x219A), *range(0x2202, 0x2266),
           *range(0x25A0, 0x2670)]
ONLY = {"ZestSansDigits": range(0x20, 0x3B)}  # copies that never show more than numbers
WIDER_SPACE = {"ZestSansMedium": 0.034}  # in em: titles and names keep their words a little more apart


def small(source, letters=LETTERS):
    """The original with only these letters and without instructions."""
    font = TTFont(FOLDER / f"{source}.ttf")
    options = subset.Options(hinting=False, notdef_outline=True, layout_features=["kern", "mark", "mkmk", "ccmp"], name_IDs=["*"], drop_tables=["DSIG", "GDEF", "STAT", "MVAR", "meta"])
    cut = subset.Subsetter(options)
    cut.populate(unicodes=letters)
    cut.subset(font)
    for tag in ("gasp", "hdmx", "VDMX", "LTSH", "cvt ", "fpgm", "prep"):
        if tag in font:
            del font[tag]
    loosen_dots(font)
    return font


def loosen_dots(font):
    """Menus are full of names that end in dots ("Rename and color..."): there the dots do not move under the last letter."""
    if "GPOS" not in font:
        return
    dot = font.getBestCmap()[ord(".")]
    for lookup in font["GPOS"].table.LookupList.Lookup:
        for pairs in (getattr(part, "ExtSubTable", part) for part in lookup.SubTable):
            if pairs.LookupType != 2:
                continue
            if pairs.Format == 1:
                for start in pairs.PairSet:
                    start.PairValueRecord = [pair for pair in start.PairValueRecord if pair.SecondGlyph != dot]
                    start.PairValueCount = len(start.PairValueRecord)
            elif kind := pairs.ClassDef2.classDefs.get(dot, 0):
                for start in pairs.Class1Record:
                    if start.Class2Record[kind].Value1:
                        start.Class2Record[kind].Value1.XAdvance = 0


def fitted(source, name, stems, size):
    font = small(source, ONLY.get(name, LETTERS))
    plain = io.BytesIO()
    font.save(plain)
    face = freetype.Face(io.BytesIO(plain.getvalue()))
    face.set_char_size(round(size * 64), 0, 72, 72)
    unit = font["head"].unitsPerEm / (size * 64)
    order, glyphs, metrics = font.getGlyphOrder(), font["glyf"], font["hmtx"]
    outlines = {}
    for i, letter in enumerate(order):
        face.load_glyph(i, freetype.FT_LOAD_TARGET_LIGHT | freetype.FT_LOAD_FORCE_AUTOHINT | freetype.FT_LOAD_NO_BITMAP)
        outline = face.glyph.outline
        if outline.points:
            shape = ctypes.byref(outline._FT_Outline)
            raw.FT_Outline_EmboldenXY(shape, stems, 0)
            raw.FT_Outline_Translate(shape, -stems // 2, 0)
        shape = Glyph()
        if not outline.points:
            shape.numberOfContours = 0
        else:
            shape.numberOfContours = len(outline.contours)
            shape.endPtsOfContours = list(outline.contours)
            shape.coordinates = GlyphCoordinates([(round(x * unit), round(y * unit)) for x, y in outline.points])
            shape.flags = array("B", [tag & 1 for tag in outline.tags])
            shape.program = ttProgram.Program()
            shape.program.fromBytecode(b"")
        outlines[letter] = shape
    for letter, shape in outlines.items():
        glyphs[letter] = shape
        if shape.numberOfContours:
            shape.recalcBounds(glyphs)
        metrics[letter] = (metrics[letter][0], getattr(shape, "xMin", 0))
    metrics["space"] = (metrics["space"][0] + round(WIDER_SPACE.get(name, 0) * font["head"].unitsPerEm), 0)
    # the line's top and bottom on whole pixels too
    up, down = (round(round(v * size / font["head"].unitsPerEm) * font["head"].unitsPerEm / size) for v in (font["hhea"].ascent, -font["hhea"].descent))
    font["hhea"].ascent, font["hhea"].descent, font["hhea"].lineGap = up, -down, 0
    font["OS/2"].sTypoAscender, font["OS/2"].sTypoDescender, font["OS/2"].sTypoLineGap = up, -down, 0
    font["OS/2"].usWinAscent, font["OS/2"].usWinDescent = up, down
    title = f"{name} {size:g}"
    for record in font["name"].names:
        if record.nameID in (1, 3, 4, 16):
            record.string = title
        elif record.nameID == 6:
            record.string = title.replace(" ", "-").replace(".", "_")
        elif record.nameID in (2, 17):
            record.string = "Regular"
    font["name"].names = [r for r in font["name"].names if r.nameID not in (25,)]
    copy = FOLDER / f"{name}-{round(size * 10)}.ttf"
    font.recalcTimestamp = False  # a copy that comes out the same keeps its date, so it stays the same file
    if copy.exists():
        font["head"].modified = TTFont(copy)["head"].modified
    font.save(copy)
    return copy.stat().st_size


if __name__ == "__main__":
    total = 0
    for source, name, stems, sizes in FACES:
        for size in sizes:
            bytes_ = fitted(source, name, stems, size)
            total += bytes_
            print(f"{name} {size:g}: {bytes_ / 1024:.0f} KB")
    print(f"total {total / 1024:.0f} KB")
