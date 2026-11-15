#!/usr/bin/env python3
"""Adds an empty space glyph (U+0020) to the Kenney Input Prompts fonts, in place.

The Kenney fonts only map U+E000 and up. Slate asks every run's font for a space (whitespace and advance measurement),
so without one it logs "Could not find Glyph Index 0 with codepoint U+20, getting last resort font data" over and over.
After running this, reimport the font faces (kenney_input_*) in the editor.

    pip install fonttools
    python3 add_space_glyph.py [fonts...]   # default: every kenney_input_*.ttf next to this script
"""
import glob, os, sys

from fontTools.ttLib import TTFont
from fontTools.pens.ttGlyphPen import TTGlyphPen


def add_space(path):
    font = TTFont(path)
    cmap = font.getBestCmap()
    if 0x20 in cmap:
        print("%s: already has a space" % os.path.basename(path))
        return
    upem = font["head"].unitsPerEm
    advance = upem // 4
    order = font.getGlyphOrder()
    name = "space" if "space" not in order else "uni0020"
    font.setGlyphOrder(order + [name])
    font["glyf"][name] = TTGlyphPen(None).glyph()  # no contours
    font["hmtx"][name] = (advance, 0)
    if "maxp" in font:
        font["maxp"].numGlyphs = len(font.getGlyphOrder())
    for table in font["cmap"].tables:
        if table.isUnicode():
            table.cmap[0x20] = name
    font.save(path)
    print("%s: added %s (advance %d / %d em)" % (os.path.basename(path), name, advance, upem))


if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    for path in sys.argv[1:] or sorted(glob.glob(os.path.join(here, "kenney_input_*.ttf"))):
        add_space(path)
