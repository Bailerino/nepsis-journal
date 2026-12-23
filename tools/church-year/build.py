"""Makes src/data/church-year.txt: every day's fast and appointed readings, 2000 to 2099.

They come from orthocal (https://github.com/brianglass/orthocal-python, MIT licence, (c) 2022 Brian
Glass). Its rules for the Church's year run to thousands of lines, so they run once, here, and the app
carries only the answers. Its Greek tradition follows the Greek Orthodox Archdiocese of America, and
its repository holds what that archdiocese published, which stands as it is for the days it covers.

To make the table again, put orthocal in a new folder of its own and run this:

    mkdir /tmp/orthocal
    curl -L https://codeload.github.com/brianglass/orthocal-python/tar.gz/312e9277494533ef8f41059e79fbf8e1e41eb4cf \\
        | tar xz -C /tmp/orthocal --strip-components 1
    uv run --no-project --with django==6.1.2 --with jdcal==1.4.1 --with python-dateutil \\
        python -I tools/church-year/build.py /tmp/orthocal

It also writes tests/data/published-fasts.txt, which the tests hold the app to. With --check at the end
it writes nothing, and prints how often its own answers agree with the published ones.
"""

import collections
import concurrent.futures
import datetime
import glob
import json
import os
import re
import sys

PINNED = '312e9277494533ef8f41059e79fbf8e1e41eb4cf'
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
YEARS = range(2000, 2100)
PUBLISHED_YEARS = range(2018, 2028)
DAY = datetime.timedelta(1)

# A day of one calendar: its date in the Church's calendar, the days since Pascha, the letter of its
# fast, and every reading orthocal finds for it, before one Epistle and one Gospel are picked.
Day = collections.namedtuple('Day', 'month day weekday pascha fast found')
# E, G or O (Old Testament); whether it belongs to the 'daily' cycle, to a feast that moves with a
# Sunday ('moving') or to a 'saint'; orthocal's number for it; its verses; and whether it takes the
# Sunday's place.
Found = collections.namedtuple('Found', 'kind origin number verses instead')


# --- Citations -------------------------------------------------------------------------------------

# Each book's short name in the table, the names it is published under, and its code in the Bible files.
BOOKS = {names.split(',')[0]: names.split(',')[1:] for names in '''
Gen,Genesis,GEN|Exod,Exodus,Ex,EXO|Lev,Leviticus,LEV|Num,Numbers,NUM|Deut,Deuteronomy,DEU|Josh,Joshua,JOS|Judg,Judges,JDG
1Sam,1 Samuel,1 Kingdoms,1SA|2Sam,2 Samuel,2 Kingdoms,2SA|1Kgs,1 Kings,3 Kings,3 Kingdoms,1KI|2Kgs,2 Kings,4 Kings,2KI
Job,JOB|Prov,Proverbs,PRO|Wis,Wisdom,Wisdom of Solomon,WIS|Sir,Sirach,SIR|Isa,Isaiah,ISA|Jer,Jeremiah,JER|Bar,Baruch,BAR
Ezek,Ezekiel,EZK|Dan,Daniel,DAN|Hos,Hosea,HOS|Joel,JOL|Amos,AMO|Jonah,Jon,JON|Mic,Micah,MIC|Zeph,Zephaniah,ZEP
Zech,Zechariah,ZEC|Mal,Malachi,MAL|Matt,Matthew,MAT|Mark,MRK|Luke,LUK|John,JHN|Acts,Acts of the Apostles,ACT|Rom,Romans,ROM
1Cor,1 Corinthians,1CO|2Cor,2 Corinthians,2CO|Gal,Galatians,GAL|Eph,Ephesians,EPH|Phil,Philippians,PHP|Col,Colossians,COL
1Thess,1 Thessalonians,1TH|2Thess,2 Thessalonians,2TH|1Tim,1 Timothy,1TI|2Tim,2 Timothy,2TI|Titus,TIT|Phlm,Philemon,PHM
Heb,Hebrews,HEB|Jas,James,JAS|1Pet,1 Peter,1PE|2Pet,2 Peter,2PE|1John,1 John,1JN|2John,2 John,2JN|3John,3 John,3JN|Jude,JUD
'''.strip().replace('\n', '|').split('|')}
SHORT = {re.sub(r'\W', '', name).lower(): short for short, names in BOOKS.items() for name in [short, *names]}
ORDER = {short: place for place, short in enumerate(BOOKS)}
ONE_CHAPTER = {'Phlm', '2John', '3John', 'Jude'}


def last_verses(tree):
    """The last verse of every chapter, so that a passage can run on into the next one."""
    last = {}
    for bible in ('eng-lxx2012_usfx.xml', 'eng-kjv_usfx.xml'):
        book = chapter = None
        with open(f'{tree}/data/{bible}', encoding='utf-8') as file:
            for tag, value in re.findall(r'<(book|c|v) id="(\w+)', file.read()):
                if tag == 'book':
                    # The New Testament and the Greek Old Testament are each numbered in one of the two.
                    book = SHORT.get(value.lower())
                    book = book if bible.startswith('eng-kjv') == (ORDER.get(book, 0) >= ORDER['Matt']) else None
                elif tag == 'c':
                    chapter = int(value)
                elif book:
                    last[book, chapter] = max(last.get((book, chapter), 0), int(re.match(r'\d+', value)[0]))
    return last


LAST = {}


def tidy(verses):
    """Joins what touches, over the end of a chapter too. The order stays, for passages read out of order."""
    out = []
    for book, first, final in verses:
        if ORDER[book] >= ORDER['Matt']:
            # Other translations split a chapter's last verse in two; the King James doesn't.
            final = min(final, final // 1000 * 1000 + LAST[book, final // 1000])
        if out and out[-1][0] == book:
            chapter, verse = divmod(out[-1][2], 1000)
            following = {out[-1][2] + 1} | ({(chapter + 1) * 1000 + 1} if LAST.get((book, chapter)) == verse else set())
            if first in following:
                out[-1] = (book, out[-1][1], final)
                continue
        out.append((book, first, final))
    return tuple(out)


def read(citation):
    """'Hebrews 12:28-29; 13:1-8' -> (('Heb', 12028, 13008),), or None for what can't be read."""
    out, book, chapter = [], None, None
    # The archdiocese's own slip on one day of every year: "Mark 13:31-37: 14:1-2".
    citation = re.sub(r'(\d): (\d+:)', r'\1; \2', citation)
    for part in re.split(r'[;,]', citation):
        found = re.fullmatch(r'\s*((?:[1-4]|I{1,3})?\s*[A-Za-z][A-Za-z ]*?)?\s*(?:(\d+)[:.])?(\d+)(?:-(?:(\d+)[:.])?(\d+))?\s*', part)
        if not found:
            return None
        name, chapter1, verse1, chapter2, verse2 = found.groups()
        if name:
            name = re.sub(r'^(I{1,3})\s', lambda roman: f'{len(roman[1])} ', name.strip())
            book, chapter = SHORT.get(re.sub(r'\W', '', name).lower()), 1
            if book is None or (chapter1 is None and book not in ONE_CHAPTER):
                return None
        if book is None:
            return None
        chapter = int(chapter1 or chapter)
        first = chapter * 1000 + int(verse1)
        chapter = int(chapter2 or chapter)
        out.append((book, first, chapter * 1000 + int(verse2 or verse1)))
    return tidy(out)


def write(verses):
    """(('Heb', 12028, 13008),) -> 'Heb 12:28-13:8'"""
    out, book, chapter = '', None, None
    for name, first, final in verses:
        c1, v1, c2, v2 = *divmod(first, 1000), *divmod(final, 1000)
        if name != book:
            out += f'{"; " if out else ""}{name} {c1}:{v1}'
        else:
            out += f', {v1}' if c1 == chapter else f'; {c1}:{v1}'
        out += '' if final == first else f'-{v2}' if c2 == c1 else f'-{c2}:{v2}'
        book, chapter = name, c2
    return out


def overlap(a, b):
    return any(x[0] == y[0] and x[1] <= y[2] and y[1] <= x[2] for x in a for y in b)


# --- What orthocal says ---------------------------------------------------------------------------

FASTS = {'Strict': 'S', 'WineOnly': 'V', 'WineAndOil': 'W', 'WineOilCaviar': 'W', 'FishWineOil': 'F',
         'MeatFast': 'D', 'FastFree': 'N'}


def load(tree):
    """orthocal's calendar, on a database in memory. Nothing in it is asked to reach the network."""
    import django
    from django.conf import settings
    from django.core.management import call_command
    sys.path.append(tree)  # last, so that nothing in the download stands in for a library
    settings.configure(
        INSTALLED_APPS=['bible', 'calendarium', 'commemorations'],
        DATABASES={'default': {'ENGINE': 'django.db.backends.sqlite3', 'NAME': ':memory:'}},
        MIGRATION_MODULES={'bible': None, 'calendarium': None, 'commemorations': None},
        DEFAULT_AUTO_FIELD='django.db.models.BigAutoField', USE_TZ=True, TIME_ZONE='UTC')
    django.setup()
    call_command('migrate', run_syncdb=True, verbosity=0)
    call_command('loaddata', f'{tree}/fixtures/calendarium.json', f'{tree}/fixtures/commemorations.json', verbosity=0)
    # Hand-kept picks for a few civil dates of the New Calendar. The rule below makes its own.
    from calendarium.models import OrdoReading
    OrdoReading.objects.all().delete()


def look_up(job):
    """One year of one calendar, in a process of its own."""
    tree, calendar, year = job
    if not LAST:
        LAST.update(last_verses(tree))
        load(tree)
    from calendarium import datetools
    from calendarium.liturgics.day import Day as Orthocal
    style = datetools.Calendar.Julian if calendar == 'old' else datetools.Calendar.Gregorian
    out = {}
    date = datetime.date(year, 1, 1)
    while date.year == year:
        day = Orthocal(date.year, date.month, date.day, calendar=style, tradition=datetools.Tradition.Greek)
        fast = 'N'
        if day.fast_level:
            fast = FASTS[datetools.FAST_EXCEPTION_TO_DIETARY_ALLOWANCE[day.fast_exception].name]
        lenten_weekday = -48 <= day.pdist <= -9 and date.weekday() < 5 or day.pdist in (-53, -51)
        found = []
        for reading in day.get_readings():
            # Readings that move with a Sunday are filed under numbers no day after Pascha reaches.
            origin = 'moving' if 1000 <= (reading.pdist or 0) < 2000 else 'saint' if reading.month else 'daily'
            kind = {'Epistle': 'E', 'Gospel': 'G', '6th Hour': 'O', 'Vespers': 'O'}.get(reading.source)
            if kind == 'O' and not (origin == 'daily' and lenten_weekday) or not kind:
                continue
            codes = [code.strip().rsplit('_', 2) for code in reading.pericope.verses.split('|') if code.strip()]
            verses = tidy((SHORT[book.lower()], int(first), int(final)) for book, first, final in codes)
            found.append(Found(kind, origin, reading.pericope.id, verses, bool(reading.displaces_sunday)))
        out[calendar, date] = Day(day.month, day.day, date.weekday(), day.pdist, fast, found)
        date += DAY
    return out


# --- One Epistle and one Gospel -------------------------------------------------------------------

# Days whose own readings are read whatever saint falls on them: Lazarus Saturday to Pascha,
# Ascension, Cheesefare Saturday, and the Saturdays of Souls before Lent and before Pentecost.
OWN = {*range(-8, 1), -57, -50, 39, 48}
# The feasts with a Liturgy of their own on a weekday of Lent, or on Cheesefare Wednesday or Friday: the
# Three Hierarchs, the Meeting, the Forerunner's Head, the Forty Martyrs, the Annunciation, and Mark.
# Their Epistle and Gospel are read then; on every other such day, only the Old Testament.
LITURGY_IN_LENT = {(1, 30), (2, 2), (2, 24), (3, 9), (3, 25), (4, 25)}
# In Bright Week only these take a reading's place: George, Athanasius, Mark, and John the Theologian.
BRIGHT = {('E', 4, 23), ('E', 5, 2), ('G', 4, 25), ('G', 5, 8)}
ANNUNCIATION = [('E', (('Heb', 2011, 2018),)), ('G', (('Luke', 1024, 1038),))]


def season(pascha):
    for name, final in (('triodion', -49), ('lent', -9), ('holy', 0), ('bright', 6), ('pascha', 49)):
        if -70 <= pascha <= final:
            return name
    return 'year'


def around_nativity(day):
    return (day.month, day.day) >= (12, 17) or (day.month, day.day) <= (1, 14)


class Rule:
    """Picks the readings of a day the way the published years pick them.

    A weekday has its own Epistle and Gospel, and so has the saint; which one is read depends on the
    saint and on the season, and no short rule says how. So the choice is learned from ten published
    years, by the date, and falls back on the usual order: a feast that moves with a Sunday, then the
    saint, then the weekday; on Sundays the Sunday's own.
    """

    def __init__(self, days, published):
        self.days = days
        count = lambda: collections.defaultdict(collections.Counter)
        self.own, self.winter, self.choice, self.which, self.limits = count(), count(), count(), count(), count()
        for date, readings in published.items():
            day = days['new', date]
            readings = [reading for reading in readings if reading[0] != 'O']
            if day.pascha in OWN:
                self.own[day.pascha][tuple(readings)] += 1
            for kind, verses in readings:
                found = [reading for reading in day.found if reading.kind == kind]
                match = next((reading for reading in found if reading.verses == verses), None) \
                    or next((reading for reading in found if overlap(reading.verses, verses)), None)
                if match:
                    self.limits[match.number][verses] += 1
                if around_nativity(day):
                    daily = match and match.origin == 'daily'
                    self.winter[day.month, day.day, day.weekday, kind][None if daily else verses] += 1
                if match and len(found) > 1:
                    self.choice[self.case(day, kind, found)][self.name(match)] += 1
                    if match.origin == 'daily' and sum(reading.origin == 'daily' for reading in found) > 1:
                        self.which[day.pascha, kind][match.number] += 1

    @staticmethod
    def case(day, kind, found):
        sort = 'sunday' if day.weekday == 6 else 'moving' if any(reading.origin == 'moving' for reading in found) else 'weekday'
        return day.month, day.day, kind, sort, season(day.pascha)

    @staticmethod
    def name(reading):
        return (reading.origin, reading.number) if reading.origin == 'saint' else reading.origin

    @staticmethod
    def usual(day, found):
        by = {origin: [reading for reading in found if reading.origin == origin] for origin in ('moving', 'saint', 'daily')}
        if day.weekday != 6:
            return (by['moving'] or by['saint'] or by['daily'])[0]
        if day.pascha == 49:
            return (by['daily'] or found)[0]
        instead = [reading for reading in by['saint'] if reading.instead]
        if instead and not (found[0].kind == 'G' and -70 <= day.pascha < 0):
            return instead[0]
        return (by['moving'] or by['daily'] or by['saint'])[0]

    def pick(self, day, kind, found):
        pick, case = self.usual(day, found), self.case(day, kind, found)
        seen = self.choice.get(case)
        if seen:
            name, times = seen.most_common(1)[0]
            settled = times >= 0.6 * sum(seen.values()) and (times >= 2 or case[-1] != 'year')
        else:
            # Not met in this season yet: as in the rest of the year.
            seen = self.choice.get((*case[:-1], 'year')) if pick.origin == 'saint' else None
            name, settled = (seen.most_common(1)[0][0], True) if seen else (None, False)
        if settled:
            pick = next((reading for reading in found if self.name(reading) == name), pick)
        if pick.origin == 'daily' and (day.pascha, kind) in self.which:
            number = self.which[day.pascha, kind].most_common(1)[0][0]
            pick = next((reading for reading in found if reading.number == number), pick)
        return pick

    def readings(self, calendar, date):
        """[('E', verses), ('G', verses)], or Lent's Old Testament readings."""
        day = self.days[calendar, date]
        lent = [(reading.kind, reading.verses) for reading in day.found if reading.kind == 'O']
        if lent and (day.month, day.day) not in LITURGY_IN_LENT:
            return lent
        if day.pascha in self.own:
            own = list(self.own[day.pascha].most_common(1)[0][0])
            # On the Old Calendar the Annunciation can meet Holy Week or Pascha, and both are read.
            both = (day.month, day.day) == (3, 25) and day.pascha <= 0
            return (ANNUNCIATION if both else []) + own
        # The civil year doesn't matter here, only which saints' days Pascha has overtaken.
        pascha = datetime.date(2001, day.month, day.day) - day.pascha * DAY if 1 <= day.pascha <= 6 else None
        out = []
        for kind in 'EG':
            found = [reading for reading in day.found if reading.kind == kind]
            seen = self.winter.get((day.month, day.day, day.weekday, kind))
            if seen:
                verses = seen.most_common(1)[0][0]
                if verses:
                    out.append((kind, verses))
                    continue
                found = [reading for reading in found if reading.origin == 'daily'] or found
            # Saints whose day comes before Bright Week is reached are kept in it.
            if pascha:
                moved = {('E', 1): (pascha >= datetime.date(2001, 4, 23), 'Acts 12:1-11'),       # George
                         ('G', 2): (pascha >= datetime.date(2001, 4, 24), 'Luke 10:16-21'),      # Mark
                         ('E', 3): (pascha == datetime.date(2001, 5, 2), 'Hebrews 13:7-16')}     # Athanasius
                late, citation = moved.get((kind, day.pascha), (False, None))
                if late:
                    out.append((kind, read(citation)))
                    continue
                if (kind, day.month, day.day) not in BRIGHT and (day.month, day.day) != (3, 25):
                    found = [reading for reading in found if reading.origin == 'daily'] or found
            # A saint who falls on the Saturday of Souls is kept the day before.
            if day.pascha == -58:
                tomorrow = self.days.get((calendar, date + DAY))
                found = [reading for reading in (tomorrow.found if tomorrow else [])
                         if reading.kind == kind and reading.origin == 'saint'] or found
            if found:
                pick = self.pick(day, kind, found)
                seen = self.limits.get(pick.number)
                out.append((kind, seen.most_common(1)[0][0] if seen else pick.verses))
        return out


def fast(days, calendar, date):
    """The Greek Archdiocese's fast. Two of its habits are missing from orthocal's table."""
    day = days[calendar, date]
    if day.pascha == -1 and (day.month, day.day) != (3, 25):
        return 'S'  # Holy Saturday, in all ten of its published years
    if day.pascha == -58:
        # The wine and oil of a saint who falls on the Saturday of Souls move to the Friday with him.
        tomorrow = days.get((calendar, date + DAY))
        if tomorrow and (tomorrow.month, tomorrow.day) in ((2, 10), (3, 9)):
            return 'W'
    return day.fast


# --- What was published ---------------------------------------------------------------------------

def greek_readings(tree):
    with open(f'{tree}/data/goarch_readings_2018_2027.json', encoding='utf-8') as file:
        published = json.load(file)
    out = {}
    kinds = {'E': 'E', 'G': 'G', 'OT': 'O'}
    for iso, day in published.items():
        if iso[0] == '_':
            continue  # a note on where they are from
        out[datetime.date.fromisoformat(iso)] = [(kinds[kind], read(citation)) for kind, citation in day[1] if kind in kinds]
    unread = [date for date, readings in out.items() if any(verses is None for _, verses in readings)]
    if unread:
        sys.exit(f'Citations that could not be read: {unread}')
    return out


def greek_fasts(tree):
    with open(f'{tree}/data/goarch_fasting.json', encoding='utf-8') as file:
        months = json.load(file)
    return {datetime.date.fromisoformat(f'{month}-{number + 1:02}'): letter
            for month, letters in months.items() if month[0] != '_' for number, letter in enumerate(letters)}


def antiochian_fasts(tree):
    """From 2023 on. Before that the Nativity Fast followed an older, stricter pattern."""
    letters = {'NO FAST': 'N', 'ABSTAIN FROM MEAT': 'D', 'ABSTAIN FROM MEAT, DAIRY, EGGS': 'F',
               'ABSTAIN FROM MEAT, FISH, DAIRY, EGGS': 'W', 'ABSTAIN FROM MEAT, FISH, DAIRY, EGGS, OLIVE OIL': 'V',
               'ABSTAIN FROM MEAT, FISH, DAIRY, EGGS, WINE, OLIVE OIL': 'S'}
    out = {}
    for path in sorted(glob.glob(f'{tree}/data/antiochian_raw/202[3-9]-*.json')):
        with open(path, encoding='utf-8') as file:
            words = (json.load(file).get('fastDesignation') or '').strip().upper()
        if words:
            out[datetime.date.fromisoformat(os.path.basename(path)[:10])] = letters[words]
    return out


# --- The table ------------------------------------------------------------------------------------

HEADER = f'''# The fast and the appointed readings of every day from 2000 to 2099.
#
# Made by tools/church-year/build.py. Change that and run it again; don't edit this by hand.
# From orthocal, https://github.com/brianglass/orthocal-python, commit {PINNED[:12]},
# MIT licence, (c) 2022 Brian Glass. The licence is in licenses/orthocal.txt.
#
# As the Greek Orthodox Archdiocese of America published them, for the New Calendar: the fasts from
# December 2025 to 2035, and the readings from 2018 to 2027. Every other day is worked out, on the Old
# Calendar with each fixed feast thirteen days later. Worked out the same way, the published years come
# out with the archdiocese's own readings on {{agreement}} days in 100.
#
# First the readings: a number, E for Epistle, G for Gospel or O for Old Testament, and the verses.
# Then a line for each month of each calendar, with a word for each day: its fast and its readings.
#   N no fast   D no meat   F fish, wine and oil allowed   W wine and oil allowed   V wine allowed   S strict
'''


def by_month(cells):
    months = collections.defaultdict(list)
    for (calendar, date), cell in sorted(cells.items()):
        months[calendar, f'{date:%Y-%m}'].append(cell)
    return months


def write_table(days, readings, fasts, agreement):
    place = {'E': 0, 'G': 1, 'O': 2}
    numbers = {reading: number + 1 for number, reading in enumerate(sorted(
        {reading for of_day in readings.values() for reading in of_day},
        key=lambda reading: (place[reading[0]], [(ORDER[book], first, final) for book, first, final in reading[1]])))}
    cells = {key: fasts[key] + ','.join(str(numbers[reading]) for reading in readings[key]) for key in days}
    path = f'{ROOT}/src/data/church-year.txt'
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8') as file:
        file.write(HEADER.format(agreement=agreement))
        for (kind, verses), number in numbers.items():
            file.write(f'{number} {kind} {write(verses)}\n')
        for (calendar, month), words in by_month(cells).items():
            file.write(f'{calendar} {month} {" ".join(words)}\n')
    print(f'{path}: {len(numbers)} readings, {len(cells)} days, {os.path.getsize(path):,} bytes')


def write_published(published):
    path = f'{ROOT}/tests/data/published-fasts.txt'
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8') as file:
        file.write('# The fasts the two archdioceses published, a letter for each day of the month and a dot for a day\n'
                   '# not published, from the copies in orthocal. Made by tools/church-year/build.py.\n')
        for name, fasts in published.items():
            for month in sorted({f'{date:%Y-%m}' for date in fasts}):
                first = date = datetime.date.fromisoformat(f'{month}-01')
                letters = ''
                while date.month == first.month:
                    letters += fasts.get(date, '.')
                    date += DAY
                file.write(f'{name} {month} {letters}\n')
    print(path)


def agreement(days, published):
    """On how many days of a year it hasn't seen the rule gives what was published, no more and no less."""
    right = 0
    for year in PUBLISHED_YEARS:
        rule = Rule(days, {date: readings for date, readings in published.items() if date.year != year})
        for date, readings in published.items():
            if date.year == year:
                ours = rule.readings('new', date)
                right += len(ours) == len(readings) and all(
                    any(theirs[0] == kind and overlap(theirs[1], verses) for theirs in readings) for kind, verses in ours)
    print(f'Readings: the published ones on {right} of {len(published)} days it had not seen')
    return 100 * right // len(published)


def main():
    tree, check = os.path.abspath(sys.argv[1]), '--check' in sys.argv
    LAST.update(last_verses(tree))
    years = [('new', year) for year in (PUBLISHED_YEARS if check else YEARS)] + [('old', year) for year in ([] if check else YEARS)]
    if check:
        years += [('new', year) for year in range(2028, 2036)]
    days = {}
    with concurrent.futures.ProcessPoolExecutor() as pool:
        for year in pool.map(look_up, [(tree, calendar, year) for calendar, year in years]):
            days.update(year)

    published, greek, antiochian = greek_readings(tree), greek_fasts(tree), antiochian_fasts(tree)
    score = agreement(days, published)
    other = [f'{date}: published {letter}, worked out {fast(days, "new", date)}'
             for date, letter in greek.items() if fast(days, 'new', date) != letter]
    print(f'Greek fasts: {len(greek) - len(other)} of {len(greek)}.', *other)
    if check:
        return
    rule = Rule(days, published)
    readings = {key: published[key[1]] if key[0] == 'new' and key[1] in published else rule.readings(*key) for key in days}
    fasts = {key: greek.get(key[1]) if key[0] == 'new' and key[1] in greek else fast(days, *key) for key in days}
    write_table(days, readings, fasts, score)
    write_published({'greek': greek, 'antiochian': antiochian})


if __name__ == '__main__':
    main()
