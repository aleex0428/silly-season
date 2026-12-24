#!/usr/bin/env python3
"""1.3.0: the bundled Sofia Sans files with the Russian letter shapes as the default ones.

Sofia Sans draws Cyrillic in the Bulgarian shapes unless the text says it is Russian (the font's "locl" feature). The
overlay takes each letter straight from the font's character map, so the Russian texts came out in the Bulgarian shapes.
This points the character map at the Russian ones; the drawings themselves don't change. Sofia Sans is under the SIL Open
Font License (data/fonts/OFL-SofiaSans.txt), which allows it. Running it again changes nothing.

    python make_look_fonts.py            needs fonttools
"""
import os

from fontTools.ttLib import TTFont

FONTS = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "data", "fonts")


def russian(font):
    """The glyphs the font swaps for Russian: {default: Russian}."""
    gsub = font["GSUB"].table
    lookups = set()
    for record in gsub.ScriptList.ScriptRecord:
        for lang in record.Script.LangSysRecord:
            if record.ScriptTag == "cyrl" and lang.LangSysTag == "RUS ":
                for i in lang.LangSys.FeatureIndex:
                    feature = gsub.FeatureList.FeatureRecord[i]
                    if feature.FeatureTag == "locl":
                        lookups.update(feature.Feature.LookupListIndex)
    swaps = {}
    for i in sorted(lookups):
        for table in gsub.LookupList.Lookup[i].SubTable:
            swaps.update(getattr(getattr(table, "ExtSubTable", table), "mapping", {}))
    return swaps


for name in sorted(os.listdir(FONTS)):
    if not name.startswith("SofiaSans") or name.endswith("-Big.ttf"):
        continue
    path = os.path.join(FONTS, name)
    font = TTFont(path, recalcTimestamp=False)
    swaps, changed = russian(font), set()
    for table in font["cmap"].tables:
        for code, glyph in list(getattr(table, "cmap", {}).items()):
            if 0x400 <= code <= 0x52F and glyph in swaps:
                table.cmap[code] = swaps[glyph]
                changed.add(chr(code))
    if changed:
        font.save(path)
    print("%s: %d letters changed %s" % (name, len(changed), "".join(sorted(changed)).encode("unicode_escape").decode()))

# (no g, p or y in it: the overlay centres its capitals alone, look::kBigDrop.)
# The front pages' letters are drawn at 560 px and the overlay keeps a font's letters at 64 px per em, which bent their
# corners. The same capitals with an em a quarter as long are kept at 256 px per em: the text asks for a quarter of the size.
BIG = "SofiaSansExtraCondensed-Big.ttf"
if __name__ == "__main__":
    from fontTools import subset

    options = subset.Options(layout_features=["kern"], notdef_outline=True, glyph_names=False, hinting=False)
    font = subset.load_font(os.path.join(FONTS, "SofiaSansExtraCondensed-Black.ttf"), options)
    cut = subset.Subsetter(options)
    cut.populate(unicodes=[c for c in list(range(0x20, 0x5B)) + list(range(0xC0, 0xDF)) + list(range(0x100, 0x17F, 1)) + list(range(0x401, 0x430))
                           + [0x2013, 0x2026] if not chr(c).islower()])
    cut.subset(font)
    font["head"].unitsPerEm //= 4
    font.save(os.path.join(FONTS, BIG), reorderTables=True)
    print("%s: %d letters, %d units an em" % (BIG, len(font.getBestCmap()), font["head"].unitsPerEm))
