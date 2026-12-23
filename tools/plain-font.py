#!/usr/bin/env python3
"""Makes EB Garamond draw every word in its own letters.

The typeface draws signs instead of certain words after an asterisk or a caret:
*second becomes an arrow, and ^2 a small raised 2. In a journal a word has to look
the way it was written. This empties the feature that does it, "rlig", and changes
nothing else but the version the file tells. Run it again after taking newer files
from the typeface's own project:

    tools/plain-font.py src/fonts/EBGaramond.ttf src/fonts/EBGaramond-Italic.ttf

It needs python-fonttools.
"""

import sys

from fontTools.ttLib import TTFont

NOTE = "; without rlig"

for path in sys.argv[1:]:
    font = TTFont(path, recalcBBoxes=False, recalcTimestamp=False)
    emptied = 0
    for record in font["GSUB"].table.FeatureList.FeatureRecord:
        if record.FeatureTag == "rlig" and record.Feature.LookupListIndex:
            record.Feature.LookupListIndex = []
            emptied += 1
    if not emptied:
        print(f"{path}: there is nothing to change")
        continue
    for name in font["name"].names:
        if name.nameID == 5 and not name.toUnicode().endswith(NOTE):
            name.string = name.toUnicode() + NOTE
    font.save(path, reorderTables=None)
    print(f"{path}: emptied")
