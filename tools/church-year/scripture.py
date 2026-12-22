"""Makes src/data/scripture.txt: the verses that the appointed readings use, and no others.

The New Testament is the King James Version, from eBible.org's file, which comes with orthocal. The Old
Testament is Sir Lancelot Brenton's translation of the Septuagint, which is the Church's Old Testament.
Both are in the public domain.

The Christian Classics Ethereal Library has Brenton typed out twice, by different hands, and each has its
slips. So the two are compared, down to the commas, and wherever they differ the printed book decides: the
edition with the Greek beside the English, which three scans at archive.org have, as a machine read them.
What the machine couldn't read is settled below, from the photograph of the page. Where the two copies agree
they can still both be wrong, so every word was also looked for in the scans, and those that none of them
has were looked up in the photographs too.

With orthocal in a folder of its own, as tools/church-year/build.py explains, and another new folder for the
pages, which are fetched once, one every ten seconds, as CCEL's robots.txt asks:

    python3 -I tools/church-year/scripture.py /tmp/orthocal /tmp/brenton

With --check at the end it writes nothing, and says whether the file is what it would write.
"""

import collections
import difflib
import html
import os
import re
import sys
import time
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CCEL = 'https://ccel.org'

NEW = dict(zip('Matt Mark Luke John Acts Rom 1Cor 2Cor Gal Eph Phil Col 1Thess 2Thess 1Tim 2Tim Titus Phlm Heb Jas 1Pet 2Pet 1John 2John 3John Jude'.split(),
               'MAT MRK LUK JHN ACT ROM 1CO 2CO GAL EPH PHP COL 1TH 2TH 1TI 2TI TIT PHM HEB JAS 1PE 2PE 1JN 2JN 3JN JUD'.split()))
OLD = {'Gen': 'Genesis', 'Prov': 'Proverbs', 'Isa': 'Isaiah', 'Joel': 'Joel', 'Zech': 'Zechariah'}

# Three scans of the printed book at archive.org: the printings of 1879 and 1900, and a reprint of 1971.
SCANS = ('septuagintversio1879bren', 'septuagintversio1900bren', 'septuagintversi00brengoog')

# Brenton numbers these chapters in his own way, or the Vaticanus manuscript's. The readings are cited by
# the numbers other Bibles use, so the verses go by those: {(book, his chapter, his verse): the usual one}.
RENUMBERED = {
    ('Gen', 3, 1): (2, 25), **{('Gen', 3, verse): (3, verse - 1) for verse in range(2, 26)},
    ('Gen', 6, 1): (5, 32), **{('Gen', 6, verse): (6, verse - 1) for verse in range(2, 24)},
}

# Verses whose numbers both copies have lost or confused, and the words they begin with in the book.
BEGINS = {
    ('Gen', 22, 16): 'saying, I have sworn by myself',
    ('Prov', 31, 26): 'But she opens her mouth wisely',
}

# Cited, but not in the Septuagint as Brenton has it.
ABSENT = {('Prov', 16, 9)}

# Where the copies differ and the scans don't say which is right, what the photograph of the page shows:
# (book, chapter, verse, words of the first copy, words of the second): the words of the book.
SETTLED = {
    ('Gen', 1, 30, '', 'And God saw all the things that he had made, and, behold, they were very good. And there was evening and there was morning, the sixth day.'):
        'And God saw all the things that he had made, and, behold, they were very good. And there was evening and there was morning, the sixth day.',
    ('Gen', 2, 7, 'Cor.:', ''): '',
    ('Gen', 3, 3, 'Of', 'of'): 'of',
    ('Gen', 3, 15, ';', ''): ',',
    ('Gen', 4, 14, 'shall', 'will'): 'will',
    ('Gen', 4, 22, ';', ':'): ';',
    ('Gen', 4, 23, '', ','): ',',
    ('Gen', 6, 6, 'contintually', 'continuallv'): 'continually',
    ('Gen', 6, 21, 'pairs of all shall', ''): 'pairs of all shall',
    ('Gen', 7, 16, ',', ''): ',',
    ('Gen', 18, 30, 'shall', ''): 'shall',
    ('Gen', 43, 26, 'βGr. one. γ q. d. I am satisfied with the money you have given me, both as to quality and quantity', ''): '',
    ('Prov', 21, 15, 'judgement', 'judgment'): 'judgment',
    # The first copy has this verse where its number would put it. In the book it comes after verse 27.
    ('Prov', 31, 26, 'But she opens her mouth wisely, and according to law.', ''): '',
    ('Prov', 31, 28, 'And', 'But she opens her mouth wisely, and according to law Aud'):
        'But she opens her mouth wisely, and according to law. And',
    ('Isa', 4, 6, 'hiding place', 'hiding-place'): 'hiding-place',
}

# Slips that both copies share, or that the one makes where the other is missing (from the middle of Isaiah
# 5:7 on), and what the photographs show in their place.
CORRECTED = [
    ('Gen', 1, 28, 'multiply and fill', 'multiply, and fill'),
    ('Gen', 2, 7, 'the earth and breathed', 'the earth, and breathed'),
    ('Gen', 3, 7, 'together and made', 'together, and made'),
    ('Gen', 3, 22, 'evil and now', 'evil, and now'),
    ('Gen', 45, 9, 'Joseph; God', 'Joseph: God'),
    ('Isa', 5, 7, 'judgement', 'judgment'),
    ('Isa', 5, 8, 'neighbor’s', 'neighbour’s'),
    ('Isa', 5, 11, 'till evening', 'till the evening'),
    ('Isa', 5, 16, 'judgement', 'judgment'),
    ('Isa', 5, 25, 'carcasses', 'carcases'),
    ('Isa', 6, 11, 'Until cities', 'Until the cities'),
    ('Isa', 7, 1, 'Rasim', 'Rasin'),
    ('Isa', 9, 7, 'judgement', 'judgment'),
    ('Isa', 9, 7, 'forever', 'for ever'),
    ('Isa', 9, 7, 'The seal of', 'The zeal of'),
    ('Isa', 10, 2, 'judgement', 'judgment'),
    ('Isa', 14, 29, 'the young asps', 'the young of asps'),
    ('Isa', 14, 29, 'flying serpents,', 'flying serpents.'),
    ('Isa', 25, 8, 'the mouth off the Lord', 'the mouth of the Lord'),
    ('Isa', 28, 17, 'judgement', 'judgment'),
    ('Isa', 29, 17, 'the mountains of Chermel', 'the mountain of Chermel'),
    ('Isa', 29, 23, 'they sanctify', 'they shall sanctify'),
    ('Isa', 40, 27, 'judgement', 'judgment'),
    ('Isa', 41, 6, 'neighbor', 'neighbour'),
    ('Isa', 42, 6, 'the Gentiles:', 'the Gentiles;'),
    ('Isa', 42, 14, 'forbear: I', 'forbear? I'),
    ('Isa', 49, 4, 'judgement', 'judgment'),
    ('Isa', 49, 8, 'succored', 'succoured'),
    ('Isa', 65, 13, 'behold my servants', 'behold, my servants'),
    ('Isa', 65, 16, 'affliction, it', 'affliction, and it'),
    ('Isa', 66, 24, 'carcasses', 'carcases'),
]

# A verse begins a paragraph if either copy has it so, as the book does, but for these. The lines of the
# printed page tell: the first one of a paragraph is set in.
PARAGRAPHS = {
    ('Gen', 2, 25): False, ('Gen', 5, 32): False, ('Gen', 6, 1): True,
    ('Isa', 11, 10): False, ('Isa', 25, 6): False, ('Isa', 25, 9): False,
    ('Isa', 29, 17): False, ('Isa', 41, 10): False, ('Isa', 58, 3): False,
}


# What Antioch reads in place of a passage in the table, where src/churchyear.cpp says so.
ANTIOCH = ['Acts 11:19-30', '1Tim 4:4-8, 16']


def readings():
    """Every citation there is, as (book, first chapter, first verse, last chapter, last verse)."""
    with open(f'{ROOT}/src/data/church-year.txt', encoding='utf-8') as file:
        cited = re.findall(r'^\d+ [EGO] (.+)$', file.read(), re.MULTILINE)
    for citation in cited + ANTIOCH:
        book = chapter = None
        for part in re.split(r'[;,] ?', citation):
            name, first, last = re.match(r'(?:(\d?[A-Z][a-z]+) )?([\d:]+)(?:-([\d:]+))?$', part).groups()
            book = name or book
            chapter, verse = map(int, first.split(':')) if ':' in first else (chapter, int(first))
            end, final = map(int, last.split(':')) if ':' in (last or '') else (chapter, int(last or verse))
            yield book, chapter, verse, end, final
            chapter = end


def clean(raw):
    """The words of a piece of a page, without its notes, page numbers and markup."""
    raw = re.sub(r'<table class=marg.*?</table>', ' ', raw, flags=re.S)
    raw = re.sub(r'<a class="Note".*?</a>|<a\s+href="#\w+"\s*>.*?</a>', ' ', raw, flags=re.S)
    raw = re.sub(r'([A-Z])\s*<small>(.*?)</small>', lambda first: first[1] + first[2].lower(), raw, flags=re.S | re.I)
    text = re.sub(r'\s+', ' ', html.unescape(re.sub(r'<[^>]+>', '', raw)))
    # One typist of Brenton writes a nought for an O, and both leave a few words split as the book's lines did.
    text = re.sub(r'\b0(?= |f\b)', 'O', re.sub(r'(?<=[a-z])- (?=[a-z])', '', text.replace(' - ', '—').replace('--', '—')))
    return re.sub(r' ([,.;:?!)])', r'\1', text).strip()


def king_james(tree):
    """{(book, chapter, verse): (starts a paragraph, text)}"""
    verses = {}
    with open(f'{tree}/data/eng-kjv_usfx.xml', encoding='utf-8') as file:
        text = file.read()
    for short, code in NEW.items():
        chapter = None
        starts = False
        body = re.search(f'<book id="{code}">(.*?)</book>', text, flags=re.S)[1]
        for number, paragraph, verse, raw in re.findall(r'<c id="(\d+)"/>|(<p\b[^>]*>)|<v id="(\d+)"[^>]*/>(.*?)<ve/>', body, flags=re.S):
            if number:
                chapter, starts = int(number), True
            elif paragraph:
                starts = True
            else:
                verses[short, chapter, int(verse)] = (starts or '¶' in raw, clean(raw.replace('¶', ' ')))
                starts = False
    return verses


def page(folder, name, address):
    """A page, from the folder if it is there."""
    kept = f'{folder}/{name}'
    if not os.path.exists(kept):
        time.sleep(10)
        request = urllib.request.Request(address, headers={'User-Agent': 'text-check/1.0'})
        with urllib.request.urlopen(request, timeout=60) as answer:
            data = answer.read()
        with open(kept, 'wb') as file:
            file.write(data)
    with open(kept, 'rb') as file:
        data = file.read()
    try:
        return data.decode('utf-8')
    except UnicodeDecodeError:
        return data.decode('cp1252', errors='replace')


# --- One copy's chapter: [(verse, starts a paragraph, text)] ---------------------------------------

def numbered(text, chapter):
    """From the copy that has the printed verse numbers."""
    heading = (re.search(rf'<h[12][^>]*>\s*(?:Chapter )?{chapter}(?: Concluded)?\s*</h[12]>', text)
               or re.search(rf'<h1[^>]*>GENESIS\.</h1>|<div  type="Chapter" n="{chapter}"[^>]*>', text))
    body = re.split(r'<h[12]\b|<div class="Note" id|<p class="Center"><a href', text[heading.end():])[0]
    pieces = re.split(r'<sup>\s*(\d+)\s*</sup>', body)
    out, starts = [], True
    for verse, raw in [(1, pieces[0]), *((int(number), raw) for number, raw in zip(pieces[1::2], pieces[2::2]))]:
        words = clean(raw)
        if re.search(r'\w', words):
            out.append((verse, starts, words))
        starts = starts and not words or bool(re.search(r'<p\b[^>]*>\s*(?:<(?!p\b)[^>]*>\s*)*$', raw))
    return out


def listed(text):
    """From the copy that has a list, whose items are the verses, or in some chapters the paragraphs."""
    body = re.split(r'</ol>', text[re.search(r'<ol[^>]*>', text, flags=re.I).end():], flags=re.I)[0]
    pieces = re.split(r'(<li\b[^>]*>)', body, flags=re.I)
    out, verse, starts = [], 0, True
    for item, raw in zip(pieces[1::2], pieces[2::2]):
        value = re.search(r'value="?(\d+)', item)
        verse = int(value[1]) if value else verse + 1
        # The numbers inside a paragraph, and the ones of the Hebrew: "24 (45:25) saying, Righteousness".
        parts = re.split(r'(?:^|(?<=\s))(\d{1,2})(?=\s)', re.sub(r'\(\d+:\d+\)', ' ', clean(raw)))
        for number, words in [(verse, parts[0]), *zip(map(int, parts[1::2]), parts[2::2])]:
            verse = number
            if words.strip():
                out.append((verse, starts, words.strip()))
                starts = False
        starts = bool(re.search(r'<p\b[^>]*>\s*$', raw, flags=re.I))
    return out


# --- Comparing them --------------------------------------------------------------------------------

# A word, with the mark of a plural possessive ("his sons' wives"), or a stop.
TOKEN = re.compile(r"[^\W\d_]+(?:['’-][^\W\d_]+)*(?:(?<=s)['’](?!\w))?|[—,.;:?!()\[\]]")
WORD = re.compile(r'\w')


def key(token):
    return token.replace('’', "'").replace('æ', 'ae').replace('œ', 'oe').replace('ë', 'e')


def tokens(text):
    return TOKEN.findall(text)


def written(run):
    """The words and stops of a verse as a sentence again."""
    return re.sub(r' ([,.;:?!)\]])|([(\[]) | ?(—) ?', r'\1\2\3', ' '.join(run)).replace("'", '’')


def pairs(one, other):
    """{place in the one: place in the other}, for what they have in common."""
    return {i + step: j + step
            for i, j, size in difflib.SequenceMatcher(None, one, other, autojunk=False).get_matching_blocks()
            for step in range(size)}


class Print:
    """One scan of the printed book, as a machine read it."""

    def __init__(self, text):
        # Beside the English stands the Greek. The lines are short, so many words are split over two of them.
        text = re.sub(r'[\u0370-\u03ff\u1f00-\u1fff]+[^\sA-Za-z]*', ' ', text)
        self.run = tokens(re.sub(r'(?<=[a-z])[-¬] *\n\s*(?=[a-z])', '', text))
        self.words = [place for place, token in enumerate(self.run) if WORD.match(token)]
        self.found = collections.defaultdict(list)
        for i in range(len(self.words) - 2):
            self.found[self.three(self.run, self.words, i)].append(self.words[i])

    @staticmethod
    def three(run, words, i):
        return tuple(key(run[place]).lower() for place in words[i:i + 3])

    def near(self, run):
        """The part of the book where a chapter stands: the place that most of its words, three by three, point to."""
        words = [place for place, token in enumerate(run) if WORD.match(token)]
        votes = collections.Counter((there - words[i]) // 500 for i in range(len(words) - 2)
                                    for there in self.found.get(self.three(run, words, i), ())[:5])
        start = max(0, votes.most_common(1)[0][0] * 500 - 1000)
        return self.run[start:start + len(run) * 5 // 4 + 3000]


USED = set()

# A word or stop of the chapter, the verse it begins in either copy, whether a paragraph begins with it,
# and whether both copies have it.
Mark = collections.namedtuple('Mark', 'token first second paragraph shared')
NOTHING = Mark('', None, None, False, False)


def marked(verses, copy):
    """A copy's chapter word by word."""
    out = []
    for verse, starts, text in verses:
        for place, token in enumerate(tokens(text)):
            begins = verse if place == 0 else None
            out.append(Mark(token, begins if copy == 0 else None, begins if copy == 1 else None, starts and place == 0, False))
    return out


def merged(where, first, second, scans, doubts):
    """The chapter's words and stops as the printed book has them, from the two copies: [Mark]."""
    one, other = marked(first, 0), marked(second, 1)
    if not one or not other:
        return one or other
    book = []
    for scan in scans:
        there = scan.near([mark.token for mark in other])
        book.append((there, pairs([key(mark.token) for mark in other], [key(token) for token in there])))

    out, waiting = [], []

    def put(chosen, left=()):
        # A verse may begin at a word that isn't taken. It then begins at the next one that is.
        waiting.extend(mark for mark in left if mark.first or mark.second)
        for mark in chosen:
            for late in waiting:
                mark = mark._replace(first=mark.first or late.first, second=mark.second or late.second, paragraph=mark.paragraph or late.paragraph)
            waiting.clear()
            out.append(mark)

    blocks = difflib.SequenceMatcher(None, [key(mark.token) for mark in one], [key(mark.token) for mark in other], autojunk=False)
    for same, i1, i2, j1, j2 in blocks.get_opcodes():
        a, b = one[i1:i2], other[j1:j2]
        if same == 'equal':
            put(Mark(y.token, x.first, y.second, x.paragraph or y.paragraph, True) for x, y in zip(a, b))
            continue
        said = [there[place[j1 - 1] + 1:place[j2]] for there, place in book if j1 - 1 in place and j2 in place]
        for_a, for_b = (sum([key(token) for token in run] == [key(mark.token) for mark in side] for run in said) for side in (a, b))
        verse = next((mark.first for mark in reversed(one[:i1 + 1]) if mark.first), None)
        words = [written(mark.token for mark in side) for side in (a, b)]
        asked = (*where, verse, *words)
        # In capitals is how the book opens a chapter, and not another reading.
        loud = [len(side) > 1 and side.isupper() and words[0].lower() == words[1].lower() for side in words]
        if asked in SETTLED:
            USED.add(asked)
            right = [NOTHING._replace(token=token) for token in tokens(SETTLED[asked])]
            # A verse that begins inside these words still does, as far from their end as before.
            for side in (a, b):
                for place, mark in enumerate(side):
                    if right and (mark.first or mark.second):
                        there = max(0, len(right) - len(side) + place)
                        right[there] = right[there]._replace(first=mark.first or right[there].first, second=mark.second or right[there].second,
                                                             paragraph=mark.paragraph or right[there].paragraph)
            put(right, () if right else a + b)
        elif for_a != for_b:
            put(*((a, b) if for_a > for_b else (b, a)))
        elif loud[0] or loud[1]:
            put(*((a, b) if loud[1] else (b, a)))
        elif len(a) > 100 and not b:
            put(a)
        else:
            doubts.append((*asked, [written(run) for run in said]))
            put(b, a)
    return out


def begun(where, marks):
    """The verse that begins at each word, or None, by both copies' numbers."""
    out = [mark.first or mark.second for mark in marks]
    alone = {mark.second: place for place, mark in enumerate(marks) if mark.second and not mark.first}
    for place, mark in enumerate(marks):
        there = alone.get(mark.first)
        if mark.first and not mark.second and there is not None:
            # They put the number a few words apart. Wherever they do, the second copy has it as the book
            # does, unless it only left those words out.
            missing = place < there and not any(between.shared for between in marks[place:there])
            out[there if missing else place] = None
    for (book, chapter, verse), words in BEGINS.items():
        if (book, chapter) == where:
            wanted = tokens(words)
            places = [place for place in range(len(marks)) if [mark.token for mark in marks[place:place + len(wanted)]] == wanted]
            if len(places) != 1:
                sys.exit(f'{book} {chapter}:{verse} should begin once with "{words}", and does {len(places)} times.')
            out[places[0]] = verse
    # Where the Septuagint has its verses in another order, the book prints them so, with their numbers. A
    # verse that comes before a lower number reads on here as part of the verse before it.
    lowest = None
    for place in reversed(range(len(out))):
        if out[place] and lowest and out[place] > lowest:
            out[place] = None
        lowest = out[place] or lowest
    return out


# --- The Old Testament -----------------------------------------------------------------------------

def first_copy(folder, chapters):
    """The pages of the copy with the printed numbers: {(book, chapter): [(name, address)]}."""
    base = f'{CCEL}/ccel/brenton/lxx/htm/'
    found = collections.defaultdict(list, {('Gen', 1): ['iii.htm'], ('Gen', 17): ['iii.16.htm']})
    books = {name: short for short, name in OLD.items()}
    for link, label in re.findall(r'<a[^>]*href="([^"#]+)[^"]*"[^>]*>(.*?)</a>', page(folder, 'toc.htm', base + 'TOC.htm'), flags=re.S):
        chapter = re.match(rf'({"|".join(books)}) (\d+)', clean(label))
        genesis = re.fullmatch(r'iii\.(\d+)\.htm', link)
        where = (books[chapter[1]], int(chapter[2])) if chapter else ('Gen', int(genesis[1])) if genesis else None
        if where in chapters and link not in found[where]:
            found[where].append(link)
    return {where: [(f'numbered-{where[0]}-{where[1]:02}-{link}', base + link) for link in found[where]] for where in chapters}


def second_copy(chapters):
    base = f'{CCEL}/bible/brenton'
    # The last chapter of the Proverbs is on two pages.
    more = {('Prov', 31): ['31_10-31.html']}
    return {(short, chapter): [(f'plain-{short}-{chapter:02}-{file}', f'{base}/{OLD[short]}/{file}')
                               for file in ['index.html' if chapter == 1 else f'{chapter}.html', *more.get((short, chapter), [])]]
            for short, chapter in chapters}


def brenton(folder, wanted):
    """{(book, chapter, verse): (starts a paragraph, text)}, for the chapters of the wanted verses."""
    chapters = sorted({verse[:2] for verse in wanted})
    first, second = first_copy(folder, chapters), second_copy(chapters)
    scans = [Print(page(folder, f'{name}.txt', f'https://archive.org/download/{name}/{name}_djvu.txt')) for name in SCANS]
    verses, doubts = {}, []
    for where in chapters:
        book, chapter = where
        marks = merged(where,
                       [verse for name, address in first[where] for verse in numbered(page(folder, name, address), chapter)],
                       [verse for name, address in second[where] for verse in listed(page(folder, name, address))],
                       scans, doubts)
        run = []
        for mark, verse in reversed(list(zip(marks, begun(where, marks)))):
            run.insert(0, mark)
            if verse:
                verses[book, *RENUMBERED.get((book, chapter, verse), (chapter, verse))] = (mark.paragraph, written(mark.token for mark in run))
                run = []
        if run:
            sys.exit(f'{book} {chapter} begins without a number: {written(mark.token for mark in run)}')
    for *where, slip, right in CORRECTED:
        starts, text = verses[tuple(where)]
        if text.count(slip) != 1:
            sys.exit(f'{where} should have "{slip}" once: {text}')
        verses[tuple(where)] = (starts, text.replace(slip, right))
    for where, begins in PARAGRAPHS.items():
        starts, text = verses[where]
        if starts == begins:
            sys.exit(f'{where} is as the book has it already')
        verses[where] = (begins, text)
    doubts = [doubt for doubt in doubts if (doubt[0], *RENUMBERED.get(doubt[:3], doubt[1:3])) in wanted]
    for doubt in doubts:
        print('Look this up in the book:', *doubt)
    unmet = set(SETTLED) - USED
    if doubts or unmet:
        sys.exit(f'{len(doubts)} differences are left to settle; these settled ones were not met: {unmet or "none"}')
    return verses


# --- The file --------------------------------------------------------------------------------------

ABOUT = """\
# The verses that the appointed readings of the Church's year use.
#
# Made by tools/church-year/scripture.py. Change that and run it again; don't edit this by hand.
# The New Testament is the King James Version, from eBible.org. The Old Testament is the Septuagint in
# Sir Lancelot Brenton's translation (London: Samuel Bagster and Sons, 1879), as the Christian Classics
# Ethereal Library has it, checked against the printed book. Both are in the public domain.
#
# Each chapter begins with "=" and its name. A verse is its number and its words, and ¶ stands before
# the words that begin a paragraph.
"""


def main():
    tree, folder = sys.argv[1:3]
    os.makedirs(folder, exist_ok=True)
    citations = list(readings())
    # Which verses there are isn't known until they are read, so this reaches past the ends of chapters.
    wanted = {(book, number, verse)
              for book, chapter, first, end, final in citations
              for number in range(chapter, end + 1)
              for verse in range(first if number == chapter else 1, (final if number == end else 99) + 1)}
    verses = king_james(tree) | brenton(folder, {verse for verse in wanted if verse[0] in OLD})
    for book, chapter, first, end, final in citations:
        for verse in ((book, chapter, first), (book, end, final)):
            if verse not in verses and verse not in ABSENT:
                sys.exit(f'{verse} is cited, and is not in the text')
    text, shown, count = ABOUT, None, 0
    books = {book: place for place, book in enumerate([*OLD, *NEW])}
    for book, chapter, verse in sorted(wanted & set(verses), key=lambda verse: (books[verse[0]], *verse[1:])):
        starts, words = verses[book, chapter, verse]
        if shown != (book, chapter):
            shown = book, chapter
            text += f'= {book} {chapter}\n'
        text += f'{verse} {"¶" if starts else ""}{words}\n'
        count += 1
    print(f'{count} verses, {len(text.encode()) // 1024} KB')
    path = f'{ROOT}/src/data/scripture.txt'
    if '--check' in sys.argv:
        with open(path, encoding='utf-8') as file:
            sys.exit(None if file.read() == text else f'{path} is not what this would write')
    with open(path, 'w', encoding='utf-8') as file:
        file.write(text)


if __name__ == '__main__':
    main()
