#!/usr/bin/env python3
"""Compare every text the app quotes with the page it is quoted from.

usage: tools/check-texts.py [--cache DIR] [TEXT…]

Opens the page each text names and looks for it there word for word: the sayings,
by their numbers, the readings for the fasts, by their days ("pascha-48"), and by
their names what Evagrius says of the eight thoughts ("anger") and the prayers
("each-name"). Run it when a text changes, with or without the ones to check. It
needs the internet, and takes half an hour the first time: CCEL asks for ten seconds
between pages.

Two kinds of page are read. CCEL's and Fr. Luke Dysinger's are typed out, so a text
must stand on them exactly, but for a slip in the typing that MISTYPED puts right as
the printed book has it. The Internet Archive's are photographs with a machine's
reading of them, which slips now and then, so each book is read in every copy listed
for it, and a word counts when one copy reads it so in its own place. Where none
does, look at the photograph, and say so in LOOKED_AT. The text must begin on the
page whose printed number is given.

Case, accents, punctuation and hyphens are not compared. "…" stands for words
left out, and the parts around it must follow each other on the page.
"""

import argparse
import difflib
import gzip
import hashlib
import html
import json
import re
import sys
import threading
import time
import unicodedata
import urllib.error
import urllib.request
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from urllib.parse import urlsplit

DATA = Path(__file__).resolve().parent.parent / "src" / "data"

# Seconds between two requests to the same site.
PAUSE = {"www.ccel.org": 10, "archive.org": 2}

# What the machine misread where the photograph shows the text as quoted, by the
# text's number and the complaint it causes. Any other complaint still counts.
LOOKED_AT = {
    (112, "no copy reads the man [who] beareth temptation"): "a worn o",
    (127, "something stands after to judge [shortcomings] which are"): "the heading of page 123",
    (137, "no copy reads continually no [act] of the"): "c and t cast as one letter",
    (142, "something stands after to do [where] repentance is"): "the heading of page 190",
    (234, "something stands after worship matter [i] worship the"): "the heading of page 16",
}

# Slips in CCEL's typing: what its page has, and what the photograph of the printed
# page shows.
MISTYPED = {
    # The Works of St. Chrysostom, vol. IX, p. 359
    "https://www.ccel.org/ccel/schaff/npnf109.xix.v.html": ("if thou seest in enemy", "if thou seest an enemy"),
    # St. Cyril's Catechetical Lectures, vol. VII, p. 12
    "https://www.ccel.org/ccel/schaff/npnf207.ii.vi.html": ("then art thyself the lawgiver", "thou art thyself the lawgiver"),
}


def words(text):
    """The words of a text, in a form that reads alike in every edition."""
    text = unicodedata.normalize("NFKD", text.replace("æ", "ae").replace("Æ", "Ae").replace("œ", "oe"))
    text = "".join(c for c in text if not unicodedata.combining(c)).lower()
    text = re.sub(r"[’‘'`´]", "", text)
    # A hyphen joins, whether it stands in the word or at the end of a line.
    text = re.sub(r"(?<=[a-z])[-‐‑¬\u00ad]\s*(?=[a-z])", "", text)
    return re.findall(r"[a-z]+", text)


def runs_of_four(sequence):
    return zip(sequence, sequence[1:], sequence[2:], sequence[3:])


class Library:
    """Pages from the internet, fetched once and at the pace each site asks for."""

    def __init__(self, cache):
        self.cache = cache
        self.locks = {}
        self.last = {}
        self.guard = threading.Lock()

    def get(self, url):
        kept = self.cache / (re.sub(r"[^A-Za-z0-9.]+", "_", url)[-120:] + "." + hashlib.sha1(url.encode()).hexdigest()[:8])
        if kept.exists():
            return kept.read_bytes()
        host = urlsplit(url).hostname
        with self.guard:
            lock = self.locks.setdefault(host, threading.Lock())
        with lock:
            for attempt in range(4):
                wait = self.last.get(host, 0) + PAUSE.get(host, 5) - time.monotonic()
                if wait > 0:
                    time.sleep(wait)
                try:
                    request = urllib.request.Request(url, headers={"User-Agent": "text-check/1.0"})
                    with urllib.request.urlopen(request, timeout=60) as answer:
                        body = answer.read()
                    break
                except urllib.error.HTTPError as error:
                    if error.code < 500 or attempt == 3:
                        raise
                except (urllib.error.URLError, TimeoutError):
                    if attempt == 3:
                        raise
                finally:
                    self.last[host] = time.monotonic()
        self.cache.mkdir(parents=True, exist_ok=True)
        kept.write_bytes(body)
        return body


def dysingers_page(library, url):
    """The words of one of Fr. Luke Dysinger's pages, which have the Greek beside the
    English. What he adds in brackets, and the terms he explains, are left out."""
    page, _, chapter = url.partition("#")
    page = library.get(page).decode("cp1252", "replace")
    # From the chapter's own mark to the next one's.
    marks = [m for m in re.finditer(r'<a\b[^>]*\bname="?([^">]+)', page, flags=re.I)]
    at = next((i for i, mark in enumerate(marks) if mark[1] == chapter), None)
    if at is None:
        raise ValueError(f"no chapter {chapter} on this page")
    after = next((mark.start() for mark in marks[at:] if mark[1] != chapter), len(page))
    page = html.unescape(re.sub(r"<[^>]*>", "", page[marks[at].start():after]))
    return words(re.sub(r"\[[^\]]*\]-?|\([^)]*\)", " ", page))


def typed_page(library, url):
    """The words of a CCEL page, without its notes and the printed pages' numbers."""
    if urlsplit(url).hostname == "www.ldysinger.com":
        return dysingers_page(library, url)
    page = library.get(url).decode("utf-8", "replace")
    start = page.find('class="book-content"')
    if start < 0:
        raise ValueError("no text on this page")
    end = page.find('<div class="footnotes">', start)
    page = page[start:end if end > 0 else page.find('id="content-foot"', start)]
    page = re.sub(r'<sup class="Note".*?</sup>', "", page, flags=re.S)
    page = re.sub(r'<span class="mnote".*?</span>\s*</span>', " ", page, flags=re.S)
    page = re.sub(r'<span class="pb".*?</span>', "", page, flags=re.S)
    page = re.sub(r"</?(?:p|div|h\d|br|td|tr|li|blockquote)\b[^>]*>", " ", page)
    return words(html.unescape(re.sub(r"<[^>]*>", "", page[page.find(">") + 1:])))


class Scan:
    """A photographed book, as the Internet Archive's machine reads it."""

    def __init__(self, library, name):
        listing = json.loads(library.get(f"https://archive.org/metadata/{name}/files"))
        files = [entry["name"] for entry in listing["result"]]

        def read(ending):
            found = next(f for f in files if f.endswith(ending))
            body = library.get(f"https://archive.org/download/{name}/{found}")
            return gzip.decompress(body).decode("utf-8") if ending.endswith(".gz") else body.decode("utf-8")

        text = read("_hocr_searchtext.txt.gz")
        printed = [text[entry[0]:entry[1]] for entry in json.loads(read("_hocr_pageindex.json.gz"))]
        self.pages = [words(page) for page in printed]
        self.numbers = self.printed_numbers(printed)
        # The reader counts its photographs from "n0". Some books have one more or
        # one fewer in their text, which shows in the numbers the archive knows.
        listed = [page.get("pageNumber", "") for page in json.loads(read("_page_numbers.json"))["pages"]]
        shifts = Counter(self.numbers.index(int(number)) - n for n, number in enumerate(listed)
                         if number.isdecimal() and int(number) in self.numbers)
        self.shift = shifts.most_common(1)[0][0] if shifts else 0
        self.runs = defaultdict(set)
        for i, page in enumerate(self.pages):
            for run in runs_of_four(page):
                self.runs[run].add(i)

    @staticmethod
    def printed_numbers(printed):
        """The number printed at the head or foot of each page.

        The machine misses some and misreads others, so a page takes the number
        that most of the pages around it point to. (The archive also lists page
        numbers, but not always for every photograph, so they can't be matched
        up by counting.)
        """
        offsets = []
        for i, page in enumerate(printed):
            # The machine often sets the first figure of a number apart.
            edges = re.sub(r"(?<=\d) (?=\d)", "", page.strip()[:70] + "\n" + page.strip()[-12:])
            offsets.append({int(mark) - i for mark in re.findall(r"(?<![\w-])\d+(?![\w-])", edges)})
        steady = []
        for i in range(len(printed)):
            near = Counter(offset for marks in offsets[max(0, i - 10):i + 11] for offset in marks).most_common(2)
            clear = near and near[0][1] >= 4 and (len(near) == 1 or near[0][1] >= 2 * near[1][1])
            steady.append(near[0][0] if clear else None)
        numbers = []
        for i, offset in enumerate(steady):
            if offset is None:
                before = next((o for o in reversed(steady[:i]) if o is not None), None)
                offset = before if before == next((o for o in steady[i:] if o is not None), None) else None
            numbers.append(i + offset if offset is not None and i + offset > 0 else None)
        return numbers

    def page(self, name):
        """The page a link opens: "85" by its printed number, "n30" by counting."""
        if name.startswith("n"):
            return int(name[1:]) + self.shift
        return self.numbers.index(int(name)) if int(name) in self.numbers else None

    def opened_at(self, at):
        """The words of a page and of the next, where a text may run on."""
        return self.pages[at] + (self.pages[at + 1] if at + 1 < len(self.pages) else [])

    def places(self, piece):
        """The pages that share most with a text, the likeliest first."""
        shared = Counter(i for run in set(runs_of_four(piece)) for i in self.runs.get(run, ()))
        return sorted(shared, key=lambda i: (-shared[i], i))


def exactly_on(page, piece, start):
    """Where a piece ends on a page if it stands there word for word, else -1."""
    for i in range(start, len(page) - len(piece) + 1):
        if page[i:i + len(piece)] == piece:
            return i + len(piece)
    return -1


def spelled(page, at, letters, step):
    """Whether these letters stand on a page from a word on, however the machine
    divided them into words."""
    found = ""
    while 0 <= at < len(page) and len(found) < len(letters):
        found = found + page[at] if step > 0 else page[at] + found
        at += step
    return found == letters


def reading(page, piece):
    """How one scan reads a piece: which words are as quoted, between which of
    them nothing else stands, and where on the page the first of them is."""
    blocks = [b for b in difflib.SequenceMatcher(None, page, piece, autojunk=False).get_matching_blocks() if b.size]
    if not blocks:
        return set(), set(), None
    # The longest stretch shows where the text stands. Words matched further off
    # than a page heading could push them are chance.
    best = max(range(len(blocks)), key=lambda i: blocks[i].size)
    kept = [blocks[best]]
    for block in reversed(blocks[:best]):
        if kept[0].a - (block.a + block.size) <= kept[0].b - (block.b + block.size) + 14:
            kept.insert(0, block)
    for block in blocks[best + 1:]:
        if block.a - (kept[-1].a + kept[-1].size) <= block.b - (kept[-1].b + kept[-1].size) + 14:
            kept.append(block)
    read, joined = set(), set()
    for block in kept:
        read.update(range(block.b, block.b + block.size))
        joined.update(range(block.b, block.b + block.size - 1))
    # Between them, the machine may only have broken a word at the end of a line,
    # or run two together.
    for before, after in zip(kept, kept[1:]):
        here = range(before.b + before.size, after.b)
        if "".join(page[before.a + before.size:after.a]) == "".join(piece[i] for i in here):
            read.update(here)
            joined.update(range(here.start - 1, here.stop))
    if spelled(page, kept[0].a - 1, "".join(piece[:kept[0].b]), -1):
        read.update(range(kept[0].b))
        joined.update(range(kept[0].b))
    end = kept[-1].b + kept[-1].size
    if spelled(page, kept[-1].a + kept[-1].size, "".join(piece[end:]), 1):
        read.update(range(end, len(piece)))
        joined.update(range(end - 1, len(piece) - 1))
    return read, joined, kept[0].a - kept[0].b


def scanned(library, scans, text, place, link, copies):
    """What no copy of a photographed book reads as the text has it."""
    name, opened = re.fullmatch(r"https://archive\.org/details/([^/]+)/page/(n?\d+)/mode/1up", link).groups()
    for copy in [name, *copies]:
        if copy not in scans:
            scans[copy] = Scan(library, copy)
    cited = scans[name].page(opened)
    number = scans[name].numbers[cited] if cited is not None else None
    if number is None:
        return [f"the page {opened} has no number"]
    given = re.search(r"\bp\. (\d+)", place)
    if given and int(given[1]) != number:
        return [f"the link opens page {number}, not {given[1]}"]
    pieces = [piece for piece in map(words, text.split("…")) if piece]
    if not any(cited in scans[name].places(piece) for piece in pieces):
        return [f"nothing like it on page {number}"]
    # A few words shared by chance are not the text, so half of it must be there.
    read, _, begins = reading(scans[name].opened_at(cited), pieces[0])
    if len(read) < len(pieces[0]) / 2 or not 0 <= begins < len(scans[name].pages[cited]):
        return [f"it doesn't begin on page {number}"]
    # Another copy may number its pages differently, so it is searched instead.
    pages = [scans[name].opened_at(cited)]
    longest = max(pieces, key=len)
    for copy in copies:
        places = scans[copy].places(longest)[:2]
        if len(places) == 2 and abs(places[0] - places[1]) == 1:
            places.sort()
        page = scans[copy].opened_at(places[0]) if places else []
        if len(reading(page, longest)[0]) >= len(longest) / 2:
            pages.append(page)
    problems = []
    for piece in pieces:
        read, joined = set(), set()
        for page in pages:
            r, j, _ = reading(page, piece)
            read |= r
            joined |= j
        for i, word in enumerate(piece):
            around = " ".join(piece[max(0, i - 2):i]) + f" [{word}] " + " ".join(piece[i + 1:i + 3])
            if i not in read:
                problems.append(f"no copy reads {around.strip()}")
            elif i + 1 < len(piece) and i + 1 in read and i not in joined:
                problems.append(f"something stands after {around.strip()}")
    return problems


def typed(library, text, link):
    """What a typed page doesn't have as the text has it."""
    page = typed_page(library, link)
    problems = []
    if link in MISTYPED:
        slip, printed = MISTYPED[link]
        typed_out = " ".join(page)
        if typed_out.count(slip) != 1:
            problems.append(f"MISTYPED can go: the page no longer has {slip}")
        page = typed_out.replace(slip, printed).split()
    at = 0
    for piece in filter(None, map(words, text.split("…"))):
        end = exactly_on(page, piece, at)
        if end < 0:
            close = difflib.SequenceMatcher(None, page, piece, autojunk=False).find_longest_match()
            problems.append(f"not there: {' '.join(piece[:8])}… (only {close.size} of {len(piece)} words in a row)")
        else:
            at = end
    return problems


def main():
    parser = argparse.ArgumentParser(description="Compare the texts the app quotes with their pages.")
    parser.add_argument("--cache", type=Path, default=Path.home() / ".cache" / "nepsis-texts",
                        help="folder that keeps the pages fetched")
    parser.add_argument("texts", nargs="*", metavar="TEXT", help="check only these, by number or name")
    args = parser.parse_args()

    def read(name):
        return json.loads((DATA / name).read_text(encoding="utf-8"))

    books = read("books.json")
    texts = read("sayings.json")["sayings"]
    texts += [{"id": thought["key"], **thought} for thought in read("thoughts.json")["thoughts"]]
    texts += [{"id": name, **prayer} for name, prayer in read("prayers.json").items()]
    texts += [{"id": day, **reading} for day, reading in read("fasts.json").items()]
    if args.texts:
        if unknown := set(args.texts) - {str(t["id"]) for t in texts}:
            parser.error(f"there is no text {min(unknown)}")
        texts = [t for t in texts if str(t["id"]) in args.texts]
    library = Library(args.cache)
    scans = {}

    def check(site):
        results = []
        for entry in texts:
            if urlsplit(entry["link"]).hostname != site:
                continue
            try:
                if site == "archive.org":
                    problems = scanned(library, scans, entry["text"], entry["place"], entry["link"],
                                       books[entry["book"]].get("copies", []))
                else:
                    problems = typed(library, entry["text"], entry["link"])
            except (OSError, ValueError, StopIteration) as error:
                problems = [f"couldn't be checked: {error}"]
            results.append((entry, problems))
        return results

    sites = sorted({urlsplit(t["link"]).hostname for t in texts})
    with ThreadPoolExecutor(max_workers=len(sites) or 1) as pool:
        results = [r for site in pool.map(check, sites) for r in site]

    wrong = 0
    for entry, problems in sorted(results, key=lambda r: str(r[0]["id"])):
        problems = [p for p in problems if (entry["id"], p) not in LOOKED_AT]
        if problems:
            wrong += 1
            print(f"{entry['id']}  {entry['link']}")
            for problem in problems:
                print(f"     {problem}")
    print(f"{len(results) - wrong} of {len(results)} texts stand on their pages word for word")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
