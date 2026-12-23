#!/usr/bin/env python3
"""Check the table of name days, src/data/name-days.txt.

usage: python3 -I tools/check-name-days.py FOLDER

FOLDER is one of its own, for the two lists of the name days kept in Greece that the
table is compared with. They are fetched into it the first time.

Every day in the table must be the feast of a saint of that name in the app's calendar,
src/data/saints.json, or stand beside the name in one of the Greek lists. Names are
compared by their first sound and their consonants, which Nicholas, Nikolai and Νικόλαος
have in common. What neither knows is listed below, with where it comes from.

It also prints, to be judged by eye, the rows whose usual day isn't the usual one in
Greece. The Antiochian calendar comes first there: it keeps some saints on other days.
"""

import json
import re
import sys
import unicodedata
import urllib.request
from collections import defaultdict
from pathlib import Path

DATA = Path(__file__).resolve().parent.parent / "src" / "data"

LISTS = {
    "https://raw.githubusercontent.com/alexstyl/Greek-namedays/255fa1d94460605a4bfd26355e535da85fb92110/":
        ["recurring_namedays.json", "relative_to_easter.json"],
    "https://raw.githubusercontent.com/pasiopou/grecal/4820f71f254912683958c6fec5116bedde1e52c6/data/":
        ["feasts.yaml", "names.yaml"],
}

# The days that move, by the names the app gives them, as days from Pascha.
FROM_PASCHA = {
    "First Saturday of Lent": -43, "Lazarus Saturday": -8, "Palm Sunday": -7, "Holy Pascha": 0, "Bright Tuesday": 2,
    "Bright Friday": 5, "Thomas Sunday": 7, "Sunday of the Myrrhbearers": 14, "Sunday of the Samaritan Woman": 28,
    "Sunday of All Saints": 56,
}

# Those the app's calendar doesn't name beside the day. The forefathers and ancestors of
# Christ are listed at https://en.wikipedia.org/wiki/Sunday_of_the_Holy_Forefathers, many of
# them at https://www.oca.org/saints/all-lives/2011/12/11 too. The Sunday after the Nativity is
# Joseph the Betrothed's, David the King's and James the Brother of the Lord's, and the first
# Saturday of November St. Raphael of Brooklyn's in the Antiochian Archdiocese. St. Dorothy of
# Caesarea is at https://www.oca.org/saints/lives/2026/02/06.
REMEMBERED = {
    "Sunday of the Forefathers": "Adam Eve Abel Seth Enoch Noah Abraham Sarah Isaac Rebecca Jacob Rachel Levi Judah "
                                 "Benjamin Aaron Miriam Deborah Gideon Ruth Jesse Nathan Solomon Josiah Nehemiah "
                                 "Esther Judith Susanna",
    "Sunday before the Nativity": "Leah Reuben Asher Jared Ezra",
    "Sunday after the Nativity": "Joseph David James",
    "First Saturday of November": "Raphael",
    "02-06": "Dorothy",
}

GREEK = {
    "α": "a", "β": "v", "γ": "g", "δ": "d", "ε": "e", "ζ": "z", "η": "i", "θ": "t", "ι": "i", "κ": "k", "λ": "l", "μ": "m",
    "ν": "n", "ξ": "ks", "ο": "o", "π": "p", "ρ": "r", "σ": "s", "ς": "s", "τ": "t", "υ": "i", "φ": "f", "χ": "k", "ψ": "ps", "ω": "o",
}


def fold(name):
    name = unicodedata.normalize("NFKD", name)
    return "".join(c for c in name if not unicodedata.combining(c)).lower()


def sounds(name):
    """The first sound of a name and its consonants, the same however it is spelled."""
    name = fold(name)
    if re.search("[α-ω]", name):
        for letters, sound in (("αμπ", "amb"), ("μπ", "b"), ("αυ", "αβ"), ("ευ", "εβ"), ("γγ", "νγ"), ("αι", "ε"), ("ει", "ι"), ("οι", "ι"), ("ου", "u")):
            name = name.replace(letters, sound)
        name = "".join(GREEK.get(c, c) for c in name)
    for letters, sound in (("ph", "f"), ("th", "t"), ("ch", "k"), ("kh", "k"), ("x", "ks"), ("c", "k"), ("q", "k"), ("b", "v"), ("w", "v"), ("ei", "i")):
        name = name.replace(letters, sound)
    name = re.sub(r"(?<=[ae])[uv](?=[aeiouy]*[^aeiouy])", "", name)  # Eugene, Evgenios
    name = re.sub(r"[^a-z]|(?<!^)h|^h", "", name)
    first = re.sub("[jy]", "i", name[:1])
    return first, re.sub(r"(.)\1+", r"\1", re.sub("[aeiouyj]", "", name))


def fetch(folder):
    folder.mkdir(parents=True, exist_ok=True)
    for base, names in LISTS.items():
        for name in names:
            if not (folder / name).exists():
                print("fetching", base + name)
                with urllib.request.urlopen(base + name, timeout=60) as page:
                    (folder / name).write_bytes(page.read())


def greek_days(folder):
    """Who is kept on each day in Greece, and the usual day of each name, by its sounds."""
    names, usual = defaultdict(set), defaultdict(list)

    def keep(day, name, first=True):
        names[day].add(sounds(name))
        if first and day not in usual[sounds(name)]:
            usual[sounds(name)].append(day)

    for group in json.loads((folder / "recurring_namedays.json").read_text(encoding="utf-8"))["data"]:
        day, month = group["date"].split("/")
        for name in group["names"]:
            keep(f"{month}-{day}", name)
    for group in json.loads((folder / "relative_to_easter.json").read_text(encoding="utf-8"))["special"]:
        for name in [group["main"], *group["variations"]]:
            keep(group["toEaster"], name)

    # The second list is YAML of the plainest kind.
    feasts, feast = {}, None
    for line in (folder / "feasts.yaml").read_text(encoding="utf-8").splitlines():
        if re.match(r"\w.*:$", line):
            feast = feasts.setdefault(line[:-1], {})
        elif feast is not None and ": " in line:
            key, value = line.strip().split(": ", 1)
            feast[key] = value.strip("'\"")

    def day_of(key):
        feast = feasts[key]
        if feast["type"] == "offset_from_easter":
            return int(feast["offset"])
        if feast["type"] == "saint_george":
            return "04-23"
        if feast.get("rule") == "sunday_on_or_after":
            return "Sunday of the Forefathers"
        return "%02d-%02d" % (int(feast["month"]), int(feast["day"]))

    groups, part = [], None
    for line in (folder / "names.yaml").read_text(encoding="utf-8").splitlines():
        if line.startswith("- id:"):
            groups.append({"names": [], "days": []})
        elif match := re.match(r"  (\w+):\s*(.*)$", line):
            part = match[1]
            if part == "feast":
                groups[-1]["days"].append(match[2])
        elif match := re.match(r"  - (.+)$", line):
            groups[-1]["names" if part == "names" else "days"].append(match[1])
    for group in groups:
        for i, key in enumerate(group["days"]):
            for name in group["names"]:
                keep(day_of(key), name, first=i == 0)
    return names, usual


def table():
    for number, line in enumerate((DATA / "name-days.txt").read_text(encoding="utf-8").splitlines(), 1):
        if line and not line.startswith("#"):
            days, forms = line.split(": ")
            yield number, days.split(", "), forms.split(", ")


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    folder = Path(sys.argv[1])
    fetch(folder)
    greek, usual = greek_days(folder)
    saints = json.loads((DATA / "saints.json").read_text(encoding="utf-8"))
    calendar = {day: {sounds(word) for name in names for word in re.findall(r"[^\W\d_]+", name)} for day, names in saints.items()}

    problems, seen, days_checked = [], {}, 0
    for number, days, forms in table():
        keys = {sounds(form) for form in forms}
        for form in forms:
            if fold(form) in seen:
                problems.append(f"line {number}: {form} stands on line {seen[fold(form)]} too")
            seen[fold(form)] = number
        for day in days:
            days_checked += 1
            known = greek[FROM_PASCHA.get(day, day)] | calendar.get(day, set())
            known |= {sounds(name) for name in REMEMBERED.get(day, "").split()}
            if day not in FROM_PASCHA and day not in REMEMBERED and day not in saints:
                problems.append(f"line {number}: {day} isn't a day of the year")
            if not keys & known:
                problems.append(f"line {number}: nobody is called {forms[0]} on {day}")

        kept = usual.get(sounds(forms[0]))
        first = FROM_PASCHA.get(days[0], days[0])
        if kept and first not in kept:
            print(f"  {forms[0]}: {days[0]} here, in Greece {', '.join(map(str, kept))}")

    for problem in problems:
        print(problem)
    print(f"{len(seen)} names, {days_checked} days, {len(problems)} problems")
    sys.exit(1 if problems else 0)


if __name__ == "__main__":
    main()
