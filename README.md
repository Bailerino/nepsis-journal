# Nepsis

![Nepsis daily journal](docs/screenshot-dark.png)

**Nepsis** (*watchfulness / spiritual sobriety*) is a native Linux daily journaling app for Omarchy rooted in Eastern Orthodox spirituality, real historical Orthodox iconography, and the sayings of the Church Fathers.

## What it does

- **Daily Iconography, Liturgical Rhythm & Patristic Sayings**: Each day opens with an icon and a saying from the Desert Fathers, St. John Chrysostom, St. Basil the Great, St. Isaac the Syrian, St. John of Kronstadt, and others. The 170 sayings are quoted word for word from printed books, with the page beneath each one a click away, and feasts, saints' days, and Great Lent have their own. Includes a 100% offline Orthodox calendar, New or Old, that names each day's feast or season and its fast as the Antiochian or the Greek Archdiocese keeps it. Press `Ctrl+I` (or click the icon) to contemplate it alone, filling the window; `Space` brings the next icon and `Esc` returns to the page.
- **Morning & Evening Check-ins**:
  - **Morning**: Inner-state check-in (*Peaceful, Grateful, Watchful, Hopeful, Distracted, Restless, Heavy*) plus guided reflections on *Gratitude*, *Watchfulness (Nepsis)*, and *Service & Intention*.
  - **Evening**: Evening inner-state check-in plus *Thanksgiving*, *Examination of Conscience*, and *Entrusting to God*.
  - **Reflection**: Rotating Patristic reflection prompt and open writing space (supports Markdown subheadings safely).
- **Intercessions** (`Ctrl+P`): A quiet, persistent prayer list for *The Living*, *Those in Need*, and *The Departed*, stored cleanly as plain Markdown in `~/.local/share/nepsis/intercessions.md`.
- **Confession Preparation** (`Ctrl+K`): Gathers your Evening *Examination of Conscience* entries and recurring *States of the Heart* since your last marked confession, alongside a private scratchpad (`confession-prep.md`) and one-click summary copy—never deleting daily entries. Past examinations stay folded until you choose *Show*.
- **Mini Month Calendar, Filters & "Looking Back" Patterns** (`Ctrl+M`): Collapsible monthly calendar in the sidebar with great feasts in gold, search with *Notes* and *State of the Heart* filters, and a calm reflection view showing state distributions, Morning → Evening settling shifts, and *"On This Day"* memories.
- **Personal Rule & Settings** (`Ctrl+,`): Customize any of the Morning/Evening prompt questions, add personal sayings (`custom-quotes.md`) rotated alongside the Church Fathers, switch calendars, optionally enable gentle Morning/Evening desktop reminders via `systemd --user` timers, and see every book, calendar, and icon the app draws on under *Sources*.
- **Plain Markdown Storage & External Sync**: Entries are saved atomically (`QSaveFile`) to `~/.local/share/nepsis/entries/YYYY-MM-DD.md` (override with `NEPSIS_DATA_DIR`), preserve unknown YAML frontmatter, roll over cleanly at midnight, and watch for external sync edits (Syncthing/Git) without clobbering active typing.
- **Native Omarchy Integration**: Follows your desktop theme (dark/light colors, accent, Hyprland corner rounding) and language live, with full right-to-left mirroring support.

| Contemplating the icon | Intercessions, in a light theme |
| --- | --- |
| ![An icon filling the window](docs/screenshot-icon.png) | ![Intercessions in a light theme](docs/screenshot-light.png) |

## Keyboard Shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+1` / `Ctrl+2` / `Ctrl+3` | Switch between Morning, Evening, and Reflection |
| `Alt+Left` / `Alt+Right` | Previous or next day |
| `Ctrl+T` | Return to today |
| `Ctrl+I` | Contemplate the daily icon |
| `Space` | Next icon, while contemplating |
| `Ctrl+R` | Show another Patristic saying |
| `Ctrl+P` | Intercessions |
| `Ctrl+K` | Confession preparation |
| `Ctrl+M` | Looking Back patterns |
| `Ctrl+,` | Personal rule & settings |
| `Ctrl+B` | Toggle the sidebar (a drawer in narrow windows) |
| `Ctrl+F` | Search past reflections |
| `Ctrl+S` | Save immediately |
| `Esc` | Stop writing, or return to the daily journal from another view |
| `F1` or `Ctrl+?` | Show or hide shortcuts |
| `Ctrl+Q` | Save and quit |

## CLI Options

```bash
nepsis --date 2026-12-20 --mode evening
nepsis --mode intercessions
nepsis --mode settings
nepsis ~/.local/share/nepsis/entries/2026-12-21.md
```

## Building & Testing

```bash
./bin/build
./bin/test -V
cmake --install build --prefix ~/.local
```

## Typeface

Headings and journal text are set in [EB Garamond](https://github.com/octaviopardo/EBGaramond12), bundled under the SIL Open Font License 1.1 (`src/fonts/OFL.txt`).

## The Sayings and Their Books

Every saying in `src/data/sayings.json` names its book in `src/data/books.json`, all of them printed before 1931 and in the public domain, the place it stands, and a link to that page. After changing a saying or adding one, run

```bash
tools/check-texts.py        # every text, or only some: tools/check-texts.py 117 240
```

It opens each cited page at archive.org or ccel.org and compares the text with it word for word. It needs the internet, so it isn't part of `bin/test`, which checks that no reference is incomplete.

## Historical Iconography Sources

The icons are public-domain photographs of historical Orthodox icons, mosaics, and frescoes from Wikimedia Commons:

- [*Christ Pantocrator*](https://commons.wikimedia.org/wiki/File:Spas_vsederzhitel_sinay.jpg) — 6th c. encaustic icon, St. Catherine's Monastery, Mount Sinai
- [*The Holy Trinity*](https://commons.wikimedia.org/wiki/File:Angelsatmamre-trinity-rublev-1410.jpg) — St. Andrei Rublev, early 15th c., Trinity Lavra of St. Sergius, Sergiyev Posad
- [*Theotokos of Vladimir*](https://commons.wikimedia.org/wiki/File:Vladimirskaja_ikona_Bo%C5%BEiej_Materi.jpg) — 12th c. icon from Constantinople, Cathedral of Christ the Saviour, Moscow
- [*The Ladder of Divine Ascent*](https://commons.wikimedia.org/wiki/File:The_Ladder_of_Divine_Ascent-Sinai.jpg) — 12th c. icon, St. Catherine's Monastery, Mount Sinai
- [*St. John Chrysostom*](https://commons.wikimedia.org/wiki/File:Johnchrysostom.jpg) — late 9th c. mosaic, Hagia Sophia, Constantinople
- [*St. Basil the Great*](https://commons.wikimedia.org/wiki/File:Basil_of_Caesarea.jpg) — 11th c. mosaic, Saint Sophia Cathedral, Kyiv
- [*St. John Climacus*](https://commons.wikimedia.org/wiki/File:%C5%9Awi%C4%99ci_Jan_Klimak,_Jerzy_Zwyci%C4%99ski_i_B%C5%82a%C5%BCej._Nowogrodzka_Szko%C5%82a_Malarstwa_Ikonowego,_XIII_wiek.jpg) — 13th c. Novgorod icon, with St. George and St. Blaise, Russian Museum, St. Petersburg
- [*St. Gregory Palamas*](https://commons.wikimedia.org/wiki/File:Grigorij_Palama.JPG) — 14th c. fresco, Chapel of the Holy Anargyroi, Vatopedi Monastery, Mount Athos
