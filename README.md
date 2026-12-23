# Nepsis

![Nepsis daily journal](docs/screenshot-dark.png)

**Nepsis** (Greek for *watchfulness*) is a quiet daily journal for Orthodox Christians on Linux.

- **Write** a few lines each morning and evening, with a question to begin from.
- **See the day** as the Church keeps it: its feast, saints, fast, and readings, on the New or the Old Calendar.
- **Read** a saying of the Fathers beside a historical icon.
- **Remember** the names you pray for, with their name days and memorials.
- **Keep it all yourself**: plain text files on your own computer, with no account and no internet needed.

It is made for [Omarchy](https://omarchy.org), and follows its theme.

## Install

On **Omarchy or Arch Linux**, run this as your normal user to install or update Nepsis.

```bash
curl -fsSL https://raw.githubusercontent.com/Bailerino/nepsis-journal/master/install.sh | bash
```

This runs [the installer](install.sh) from GitHub. Read it first if you prefer.
Only missing system packages need `sudo`. The installer checks the source
commit against the SSH signing key in the script before building, installs to
`~/.local` and removes the temporary build. The initial download relies on
your trust in this repository and GitHub. Restart Nepsis after updating.

### Build manually

Install the build dependencies on Arch Linux.

```bash
sudo pacman -S --needed git base-devel cmake dbus qt6-base qt6-declarative qt6-svg
```

Then fetch, build, and install Nepsis for yourself:

```bash
git clone https://github.com/Bailerino/nepsis-journal.git
cd nepsis-journal
./bin/build
cmake --install build --prefix ~/.local
```

It is now in your launcher, and `~/.local/bin/nepsis` starts it from a terminal. The first time, it says which calendar and fasts it shows, and you keep them or choose others.

For a manual update, run `git pull` in that folder, then the last two commands again. To remove a manual install, disable reminders and remove the files listed in `build/install_manifest.txt`.
For a quick install, disable reminders and remove `~/.local/bin/nepsis`,
`~/.local/libexec/nepsis/private-data.py`, `~/.local/share/applications/nepsis.desktop`,
`~/.local/share/icons/hicolor/scalable/apps/nepsis.svg` and `~/.local/share/licenses/nepsis/`.
Your journal in `~/.local/share/nepsis/` stays.

## Privacy and existing journals

Nepsis saves **unencrypted text** on this computer. The standard data folder is
`~/.local/share/nepsis/` (or `$XDG_DATA_HOME/nepsis/`). Daily Markdown files
live in `entries/`. The folder also holds settings, prayer lists, custom sayings,
`confession-prep.md` and any recovery drafts in `unsaved/`. If you set
`NEPSIS_DATA_DIR`, it points to the days. When that directory is named
`entries`, the other files live one level up. Otherwise they live beside the days.

On Linux filesystems that support Unix permissions, Nepsis creates journal
folders with owner-only access (`700`) and saves private files and exported
PDFs with owner read/write access (`600`). Use a folder you control. Programs
running as you and system administrators can still read your files. Other
editors and sync services may change permissions or keep separate copies.

### After updating

Older files can still be readable by other accounts. Close Nepsis and pause
sync. After installing, check the standard data folder with Python 3.

```bash
python3 ~/.local/libexec/nepsis/private-data.py
```

The check reports counts and changes nothing. To remove extra access, run
`python3 ~/.local/libexec/nepsis/private-data.py --apply` as your normal user, then repeat the
check. This also removes group access you may have granted on purpose.
It keeps read-only files read-only and skips links. Review skipped items,
custom locations and older exported PDFs separately. The app leaves
existing parent folders alone.

### Copies and removal

- Nepsis keeps up to eight weekly copies when data changes, three copies
  from before restores and twenty replaced days in `backups/`. These can
  include examinations, names and settings. The separate confession scratchpad
  stays out of these backups.
- For disk failure, close the app and copy the data folder to encrypted
  storage. A full manual copy **includes** the scratchpad unless you exclude
  it. Keep personal data out of the source repository.
- A PDF includes the selected book contents. Clipboard history may retain a
  copied summary, including any details you choose to add. Links can open a
  browser, and desktop reminders can appear on a locked screen.
- To remove your data, disable reminders, close Nepsis, pause sync and
  verify the folder location before deleting the dedicated journal folder.
  In a shared folder, remove only your journal files. Check the trash, PDFs,
  clipboard history, sync histories and external backups separately.

[Report a security issue privately](SECURITY.md).

## A Look Inside

| The Day | The book, saved as a PDF |
| --- | --- |
| ![The Day, with its saints, its fast, and the Epistle](docs/screenshot-day.png) | ![Two printed pages of a journal kept through the Nativity Fast](docs/screenshot-book.png) |
| **Contemplating the icon** | **Intercessions, in a light theme** |
| ![An icon filling the window](docs/screenshot-icon.png) | ![Intercessions in a light theme](docs/screenshot-light.png) |

## In Detail

- **Daily Iconography, Liturgical Rhythm & Patristic Sayings**: Each day opens with an icon and a saying from the Desert Fathers, St. John Chrysostom, St. Basil the Great, St. Isaac the Syrian, St. John of Kronstadt, and others. The 171 sayings are quoted word for word from printed books, with the page beneath each one a click away, and feasts, saints' days, and Great Lent have their own. Includes a 100% offline Orthodox calendar, New or Old, that names each day's feast or season and its fast as the Antiochian or the Greek Archdiocese keeps it. Press `Ctrl+I` (or click the icon) to contemplate it alone, filling the window; `Space` brings the next icon and `Esc` returns to the page.
- **The Day** (`Ctrl+G`, or click the gold line above the date): One page for the day as the Church keeps it: its feast or Sunday, its saints, the tone, what may be eaten and why, and the Epistle and Gospel in full, or the Old Testament readings of Great Lent. It knows every day from 2000 to 2099, on either calendar, as the Antiochian or the Greek Archdiocese appoints it, and opens a day in the journal with one click.
  - **Through the fasts**: On each day of Great Lent, Holy Week, and the Nativity Fast, one of the Fathers is read after the Scripture, from St. Athanasius on Clean Monday to St. Gregory the Theologian on the eve of the Nativity, with room to write beside his words. What you write is kept in that day's own file, under `## Through the Fast`, and shown on its page in the journal.
  - **On your bar, and in a terminal**: A [widget](#the-day-on-your-bar) for Omarchy's bar sets the day's feast and what may be eaten beside a small cross, and tells the rest when the pointer rests on it. `nepsis today` tells the day in a terminal. Neither ever shows what you wrote, or whom you pray for.
- **Morning & Evening Check-ins**:
  - **Morning**: Inner-state check-in (*Peaceful, Grateful, Watchful, Hopeful, Distracted, Restless, Heavy*) plus guided reflections on *Gratitude*, *Watchfulness (Nepsis)*, and *Service & Intention*.
  - **Evening**: Evening inner-state check-in plus *Thanksgiving*, *Examination of Conscience*, and *Entrusting to God*.
  - **The eight thoughts**: Under *Watchfulness* and *Examination of Conscience*, chips name the thoughts the desert Fathers learned to tell apart, from gluttony to pride. Mark the one to guard against, or the one that came; rest the pointer on one to read what Evagrius of Pontus says of it.
  - **Reflection**: Rotating Patristic reflection prompt and open writing space (supports Markdown subheadings safely).
- **The Book** (`Ctrl+L`): Your journal read like a book: a month, a fast, or a year on one continuous page, from its first day to its last, each day under its date and feast. `Alt+Left` and `Alt+Right` turn to the one before or after, a day's heading opens it in the journal, and the book opens again where you left it. Evening examinations and marked thoughts stay out of it until you choose *Include examinations*. `Ctrl+E` saves the page you are on as a typeset A5 PDF, to print or to keep: exactly what the page shows, and never your confession notes.
- **Search** (`Ctrl+F`): Finds the days that have every word you type, whatever the capitals and accents, and shows the passage with those words marked; `Enter` or a click opens it where it stands. Quotation marks keep a phrase together, and a date, a feast, a *State of the Heart*, or a thought can be searched for too.
- **Intercessions** (`Ctrl+P`): A quiet, persistent prayer list for *The Living*, *Those in Need*, and *The Departed*. Click a name, or go to it with `Tab` and press `Enter`, to correct it, note why you pray for them, move it, or give it its day:
  - **Name days**: Nepsis suggests the usual one for the name, or type a saint, a feast, or a date to find another. The ones that move with Pascha move, so St. George is never kept in Great Lent.
  - **Memorials**: Give the date of repose, and Nepsis knows the third, ninth, and fortieth days, then every year, and the Saturdays of Souls. It says when one falls on a day that has no memorial service.
  - Whoever is remembered today is named on the journal page and on The Day. The list stays plain Markdown in `~/.local/share/nepsis/intercessions.md`, days included: `- Nicholas — my brother [name day: 12-06]`, `- Maria [reposed: 2026-11-14]`.
- **Confession Preparation** (`Ctrl+K`): Gathers your Evening *Examination of Conscience* entries and how often each thought and *State of the Heart* came since your last marked confession, alongside a private scratchpad (`confession-prep.md`) and a summary you can copy. The summary includes the date range and counts by default. Personal notes and daily details are separate choices each time. Clipboard history may retain anything you copy. Marking a confession keeps your notes unless you choose to erase them. Daily entries are always preserved. The page is covered when you open it, when you leave it, and after a minute in another window; `Space` or a click uncovers it. Past examinations stay folded until you choose *Show*, and the list of days in the sidebar never quotes them.
- **Mini Month Calendar, Filters & "Looking Back" Patterns** (`Ctrl+M`): Collapsible monthly calendar in the sidebar with great feasts in gold, *Notes* and *State of the Heart* filters, and a calm reflection view showing state distributions, Morning → Evening settling shifts, when each of the eight thoughts tends to come (told in words once it was marked on three days, and never scored), and *"On This Day"*: this date in every past year, and the same feast or day of Great Lent, so that Pascha brings back Pascha.
- **Personal Rule & Settings** (`Ctrl+,`): Customize any of the Morning/Evening prompt questions, add personal sayings (`custom-quotes.md`) rotated alongside the Church Fathers, switch calendars, optionally enable gentle Morning/Evening desktop reminders via `systemd --user` timers, and see every book, calendar, and icon the app draws on under *Sources*.
- **Plain Markdown Storage & External Sync**: Entries are saved atomically (`QSaveFile`) to `~/.local/share/nepsis/entries/YYYY-MM-DD.md` (override with `NEPSIS_DATA_DIR`), preserve unknown YAML frontmatter, roll over cleanly at midnight, and watch for external sync edits (Syncthing/Git) without clobbering active typing.
- **Nothing Lost**: What you add to a day's file by hand, in sections of your own or above the headings, stays where you put it. When a day changes on disk while you write, you choose which version to keep, and the other goes to `backups/replaced`. Once a week, when something has changed, the journal, the lists, and the settings are copied to `~/.local/share/nepsis/backups/`, and the last eight copies are kept; restore one from the settings page. Confession notes are left out of the copies on purpose. They guard against mistakes, not against a failed disk.
- **Native Omarchy Integration**: Follows your desktop theme (dark/light colors, accent, Hyprland corner rounding) and language live, with full right-to-left mirroring support.

## Keyboard Shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+1` / `Ctrl+2` / `Ctrl+3` | Switch between Morning, Evening, and Reflection |
| `Tab` | Start writing, at the first question on the page |
| `Tab` / `Shift+Tab` | Go on to the next question, link, or row of buttons, or back |
| Arrows, then `Space` or `Enter` | Go along a row of buttons, the month, or the earlier days, and choose one |
| `Alt+Left` / `Alt+Right` | Previous or next day, or page of the book |
| `Ctrl+T` | Return to today |
| `Ctrl+G` | The Day: feast, fast, and readings |
| `Ctrl+L` | The Book: your days on one page |
| `Ctrl+E` | Save the book's page as a PDF |
| `Space` / `Shift+Space`, `Up` / `Down` | Read on or back, on The Day and in the book |
| `Ctrl+I` | Contemplate the daily icon |
| `Space` | Next icon, while contemplating |
| `Space` | Uncover the confession page |
| `Ctrl+R` | Show another Patristic saying |
| `Ctrl+P` | Intercessions |
| `Ctrl+K` | Confession preparation |
| `Ctrl+M` | Looking Back patterns |
| `Ctrl+,` | Personal rule & settings |
| `Ctrl+B` | Toggle the sidebar (a drawer in narrow windows) |
| `Ctrl+F` | Search past reflections; `Up`, `Down`, and `Enter` choose a day |
| `Ctrl+S` | Save immediately |
| `Esc` | Stop writing, or return to the daily journal from another view |
| `F1` or `Ctrl+?` | Show or hide shortcuts |
| `Ctrl+Q` | Save and quit |

## CLI Options

```bash
nepsis --date 2026-12-20 --mode evening
nepsis --mode day --date 2027-05-02
nepsis --mode book
nepsis --mode intercessions
nepsis --mode settings
nepsis ~/.local/share/nepsis/entries/2026-12-21.md
nepsis today                      # the day in the terminal, without a window
nepsis today --date 2027-05-02
nepsis today --json               # for other programs
```

## The Day on Your Bar

`share/omarchy-plugin/` holds a widget for Omarchy's bar. It asks the installed `nepsis` for the day, so [install that](#install) first:

```bash
cp -rT share/omarchy-plugin ~/.config/omarchy/plugins/bailerino.nepsis
omarchy bar put bailerino.nepsis --section right
```

A click opens The Day. The widget turns at midnight, and follows the calendar and archdiocese in Nepsis's settings. `omarchy bar set bailerino.nepsis words false` leaves the cross by itself, with the words on hovering, and `omarchy plugin disable bailerino.nepsis` takes it off the bar.

## Testing

The tests also need `noto-fonts` and `poppler`. They write only to temporary folders, never to your journal.

```bash
./bin/test -V
```

## Typeface

Headings and journal text are set in [EB Garamond](https://github.com/octaviopardo/EBGaramond12), bundled under the SIL Open Font License 1.1 (`src/fonts/OFL.txt`) without the signs it draws instead of certain words (`tools/plain-font.py`).

## The Sayings and Their Books

Every saying in `src/data/sayings.json`, and every reading for the fasts in `src/data/fasts.json`, names its book in `src/data/books.json`, all of them printed before 1931 and in the public domain, the place it stands, and a link to that page. The readings go by the day of the fast, counted from Pascha (`pascha-48` is Clean Monday) or in the Church's calendar (`11-15`). The words on the eight thoughts, in `src/data/thoughts.json`, are from the [*Praktikos* of Evagrius of Pontus](https://www.ldysinger.com/Evagrius/01_Prak/01_Praktikos.htm), which Luke Dysinger, O.S.B., translated and placed in the public domain; his notes in brackets are left out. The two prayers on the page of names, in `src/data/prayers.json`, are from Hapgood's *Service Book*. After changing a text or adding one, run

```bash
tools/check-texts.py        # every text, or only some: tools/check-texts.py 117 anger pascha-48
```

It opens each cited page and compares the text with it word for word. It needs the internet, so it isn't part of `bin/test`, which checks that no reference is incomplete.

## The Church's Year

The app carries the answers, not the rules: tables that these tools make, each of which says at its head where to get what it needs and how to run it. `--check` compares the table with what the tool would write.

| Tool | Makes | From |
| --- | --- | --- |
| `tools/church-year/build.py` | `src/data/church-year.txt`: each day's fast and appointed readings | [orthocal](https://github.com/brianglass/orthocal-python), by Brian Glass (MIT, `licenses/orthocal.txt`) |
| `tools/church-year/scripture.py` | `src/data/scripture.txt`: the verses those readings use | the [King James Version](https://ebible.org/eng-kjv/) for the New Testament; for the Old, [Brenton's Septuagint](https://ccel.org/ccel/brenton/lxx/htm/TOC.htm), corrected from [scans of the printed book](https://archive.org/details/septuagintversio1879bren) |
| `tools/church-year/saints.py` | `src/data/saints.json`: the saints of each day | the [Antiochian Archdiocese's daily pages](https://www.antiochian.org/liturgicday); each name confirmed by the [Orthodox Church in America's](https://www.oca.org/saints/lives), orthocal's, or [Wikipedia's](https://en.wikipedia.org/wiki/Eastern_Orthodox_liturgical_calendar) list |

The name days in `src/data/name-days.txt` were gathered by hand, and `tools/check-name-days.py` checks them: each is the feast of a saint of that name in the app's calendar, or stands in one of two lists of the name days kept in Greece, [Greek-namedays](https://github.com/alexstyl/Greek-namedays) (Unlicense) and [grecal](https://github.com/pasiopou/grecal) (MIT, `licenses/grecal.txt`). The days without memorial services are those of the Antiochian Archdiocese's [Liturgical Instructions](https://antiochianprodsa.blob.core.windows.net/liturgicalinstructions/Liturgical%20Instructions%20Spring%202026.pdf) and the Greek Archdiocese's [guidelines](https://www.goarch.org/-/special-services-and-blessings).

The fasts and readings are checked against what the two archdioceses published. The Greek Archdiocese's agree on every one of its published days. The Antiochian Archdiocese's own calendars differ from year to year, and the app keeps its standing practice. Only what is free to copy is quoted, so the lives of the saints are left out.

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

## License

Nepsis is under the [MIT License](LICENSE). What it takes from others, and on what terms, is in [`licenses/`](licenses/credits.txt).
