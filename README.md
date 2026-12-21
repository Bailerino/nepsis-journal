# Nepsis

![Nepsis daily journal](docs/screenshot-dark.png)

**Nepsis** (*watchfulness / spiritual sobriety*) is a native Linux daily journaling app for Omarchy rooted in Eastern Orthodox spirituality, real historical Orthodox iconography, and the sayings of the Church Fathers.

## What it does

- **Daily Iconography & Patristic Sayings**: Pairs 36 curated sayings from the Desert Fathers, Philokalia, St. John Chrysostom, St. Basil the Great, St. Isaac the Syrian, St. John Climacus, St. Seraphim of Sarov, St. Silouan, St. Paisios, and more with 8 authentic public-domain historical Orthodox icons. Press `Ctrl+I` (or click the icon) for a quiet full-view contemplation lightbox.
- **Morning & Evening Check-ins**:
  - **Morning**: Inner-state check-in (*Peaceful, Grateful, Watchful, Hopeful, Distracted, Restless, Heavy*) plus guided reflections on *Gratitude*, *Watchfulness (Nepsis)*, and *Service & Intention*.
  - **Evening**: Evening inner-state check-in plus *Thanksgiving*, *Examination of Conscience*, and *Entrusting to God*.
  - **Reflection**: Rotating Patristic reflection prompt and open writing space.
- **Plain Markdown Storage**: Entries are saved atomically (`QSaveFile`) to `~/.local/share/nepsis/entries/YYYY-MM-DD.md` (override with `NEPSIS_DATA_DIR`), keeping your journal portable, human-readable, and easy to back up.
- **Native Omarchy Integration**: Follows your desktop theme (dark/light colors, accent, Hyprland corner rounding) and language live, with full right-to-left mirroring support.

## Keyboard Shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+1` / `Ctrl+2` / `Ctrl+3` | Switch between Morning, Evening, and Reflection |
| `Alt+Left` / `Alt+Right` | Previous or next day |
| `Ctrl+T` | Return to today |
| `Ctrl+I` | Contemplate the daily icon |
| `Ctrl+R` | Show another Patristic saying |
| `Ctrl+B` | Toggle the history sidebar |
| `Ctrl+F` | Search past reflections |
| `Ctrl+S` | Save immediately |
| `F1` or `Ctrl+?` | Show or hide shortcuts |
| `Ctrl+Q` | Save and quit |

## Building & Testing

```bash
./bin/build
./bin/test -V
cmake --install build --prefix ~/.local
```

## Historical Iconography Sources

All icons bundled in Nepsis are authentic public-domain photographs/scans of historical Orthodox icons and Byzantine mosaics from Wikimedia Commons:

- *Christ Pantocrator* — 6th c. encaustic icon, St. Catherine's Monastery, Mount Sinai
- *The Holy Trinity* — St. Andrei Rublev, c. 1410, Tretyakov Gallery
- *Theotokos of Vladimir* — 12th c. Byzantine icon, Constantinople
- *The Ladder of Divine Ascent* — 12th c. icon, St. Catherine's Monastery, Mount Sinai
- *St. John Chrysostom* — 9th–10th c. Byzantine mosaic, Hagia Sophia, Constantinople
- *St. Basil the Great* — 11th c. Byzantine mosaic, Saint Sophia Cathedral, Kyiv
- *St. John Climacus* — 13th c. Novgorod icon, State Russian Museum
- *St. Gregory Palamas* — Traditional Byzantine icon
