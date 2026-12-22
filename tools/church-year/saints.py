"""Makes src/data/saints.json: whom the Church remembers on each day of the year.

The names and dates are the Antiochian Orthodox Christian Archdiocese's, from its daily pages at
antiochian.org as orthocal collected them (https://github.com/brianglass/orthocal-python). A name goes in
only if another calendar keeps the same saint on that day or beside it: the Orthodox Church in America's,
orthocal's own, or the one Wikipedia's editors keep. What none of them knows is left out. So are the
lives of the saints: names and dates are facts, but a life is somebody's writing.

With orthocal in a folder of its own, as tools/church-year/build.py explains, and another new folder for
Wikipedia's 366 pages, which are fetched once:

    python3 -I tools/church-year/saints.py /tmp/orthocal /tmp/wikipedia

It prints the names it leaves out. With --check at the end it writes nothing, and says whether the file
is what it would write.
"""

import calendar
import collections
import datetime
import difflib
import functools
import glob
import html
import json
import os
import re
import sys
import time
import unicodedata
import urllib.parse
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

# --- What was decided by eye ----------------------------------------------------------------------

# Slips in the archdiocese's list, put right as the other calendars have them.
SLIPS = {
    '01-01': [('Nanzianzos', 'Nazianzus')],
    '01-07': [('Cedd, Bishop of Scotland', 'Cedd of Lastingham')],
    '01-12': [('Peter of Absalom', 'Peter Apselamus')],
    '01-13': [('Theotokos - Mediatress', 'Theotokos, the Mediatress')],
    '02-18': [('Bishop of Sinai', 'Bishop of Synnada')],
    '02-26': [('Claphas', 'Kalphes')],
    '03-05': [('Eulabios', 'Eulampios')],
    '03-17': [('Theocteristos', 'Theosteriktos')],
    '04-22': [('Clemente', 'Clement')],
    '05-10': [('Isodora', 'Isidora')],
    '06-15': [('Fortuanatos', 'Fortunatos')],
    '07-03': [('Karenesi', 'Karpenisi')],
    '07-10': [('Assa', 'Assos')],
    '07-12': [('Andre the', 'Andrew the')],
    '08-01': [('Priconissus', 'Proconnesus')],
    '08-08': [('Anastatios', 'Anastasios')],
    '08-10': [('Chitus of Athens, Bishop of Rome', 'Sixtus of Athens, Bishop of Rome')],
    '08-17': [('Samaria', 'Samarina')],
    '08-20': [('Luke of Bouleutos', 'Lucius the Senator')],
    '08-27': [('Hosisos', 'Hosius')],
    '09-24': [('Myrtidiotissis in Kythyra', 'Myrtidiotissa in Kythera')],
    '09-28': [('Nicopolis; Old Epirus', 'Nicopolis in Old Epirus')],
    '10-14': [('Praised Ignatius', 'Ignatius')],
    '11-10': [('Assa', 'Assos')],
    '11-12': [('Leondos Styppi', 'Leo Styppes')],
}
SPELLINGS = [('Thessolonica', 'Thessalonica'), ('Nicomedea', 'Nicomedia'), ('Euthemios', 'Euthymios'), ('Calcydon', 'Chalcedon'),
             ('Rememberance', 'Remembrance'), ('Peleponnesos', 'Peloponnesos'), ('First- Called', 'First-Called'),
             ('Dalmation Monastery', 'Dalmatian Monastery'), ('Tallini', 'Tallinn'), ('Andrianus', 'Adrianus'), ('Agathus', 'Agatho'),
             ('Lampasakos', 'Lampsakos'), ('Llandabarn', 'Llanbadarn'), ('Lycea', 'Lycia'), ('Caerelon', 'Caerleon'), ('Prevezis', 'Preveza'),
             ('Scholarus', 'Scholarios'), ('Pentopolis', 'Pentapolis'), ('Gortynia', 'Gortyna'), ('Maglorious', 'Maglorius'), ('Abyssina', 'Abyssinia'),
             ('of The Three', 'of the Three'), ('of The Bulgarians', 'of the Bulgarians'), (', The Mother', ', the Mother'), (', The Struggler', ', the Struggler')]

# The saints these days are named for, whose readings are read. The list has them after another.
LEADS = {'02-06': 'Photius the Great, Patriarch of Constantinople', '07-26': 'Paraskeve the Righteous Martyr of Rome'}

# The feasts, their eves and the days around them, which the app knows by itself, and what moves from
# year to year: St. Raphael of Brooklyn, the saints of Antioch and America, and the martyrs of Samothrace.
KNOWN = {
    '01-01 Circumcision of Our Lord and Savior Jesus Christ', '01-06 The Theophany of Our Lord and Saviour Jesus Christ',
    '02-02 The Presentation of Our Lord and Savior in the Temple', '03-25 Annunciation of the Theotokos',
    '06-29 Peter and Paul, the Holy Apostles', '08-06 Transfiguration of our Lord and Savior Jesus Christ',
    '08-15 The Dormition of our Most Holy Lady the Theotokos and Ever Virgin Mary',
    '08-29 Beheading of the Holy and Glorious Prophet, Forerunner and Baptist John',
    '09-08 The Nativity of Our Most Holy Lady the Theotokos and Ever-Virgin Mary', '09-14 The Elevation of the Venerable and Life-Giving Cross',
    '11-15 Nativity Fast Begins', '11-21 The Entrance of the Theotokos into the Temple', '12-25 The Nativity of Our Lord and Savior, Jesus Christ',
    '11-07 Bishop Raphael Hawaweeny of Brooklyn', '06-14 All Saints of Antioch and North America',
    '04-19 Martyrs Emmanuel, Theodore, George, Michael and the other George of Samothrace',
}
AROUND_A_FEAST = re.compile(r'(The )?(Fore-?feast|After-?feast|Apodosis|Leavetaking|Eve) of ', re.I)

# Names that only look confirmed: a namesake is kept that day, or the same saint stands there already.
NAMESAKES = {
    '01-20 John the Hieromartyr', '02-04 Theodosios the Righteous', '02-24 Boswell, Abbot of Melrose Abbey', '03-05 Mark the Ascetic',
    '04-13 Theodosios the Martyr', '05-05 The Righteous Martyr Ephraim the Younger', '05-14 Serapion the Holy Martyr',
    '06-15 Our Righteous Father Hieronymus', '07-16 1,015 Martyrs in Pisidia', '07-27 853 Martyrs of Thrace who were drowned',
    '08-30 The Holy New Martyrs of Serbia', '09-24 Stephen the Martyr', '09-29 Martyr Petronius', '10-04 John the Hermit',
    '11-18 Holy Martyr Romanus', '12-26 Constantius the Holy Martyr',
}

# Names the others spell too differently for the rule below, each looked up: "Boisil" for "Boswell".
LOOKED_UP = {
    '01-01 Emmelia, Mother of Basil the Great', '01-02 Theodota, the Mother of the Holy Anargyroi', '01-04 Righteous Apollinaria the Senator',
    '01-04 Synaxis of the 70 Holy Apostles', '01-05 Gregory of Akrita', '01-08 George of Hozeva',
    '01-10 Markianos, Priest and Oikonomos of the Great Church', '01-13 Synaxis of the Most Holy Theotokos, the Mediatress',
    '01-14 The Holy Fathers slain at Sinai and Raitho', '01-22 The Righteous Martyr Anastasius of Persia',
    '01-25 Kastinos, Archbishop of Constantinople', '01-28 Grace the Martyr', '01-31 Aed from Ferns', '02-03 Ansgar of Hamburg-Bremen',
    '02-05 Theodosios of Antioch', '02-06 The Martyr and Healer Julian (Ilyan) of Homs', '02-08 Theodore the Commander & Great Martyr',
    '02-11 Finding of the relics of Zachariah the Prophet, Father of the Holy Forerunner', '02-11 George the Serbian',
    '02-14 Holy Father Auxentius of the Mountain', '02-18 Agapetus the Confessor, Bishop of Synnada', '02-22 Anthousa the Martyr & her 12 Servants',
    '02-22 Our Righteous Fathers Thalassius and Baradatus', '02-22 The Finding of the Precious Relics of the Holy Martyrs in the Quarter of Eugenius',
    '02-25 Markellos, Bishop of Apamea', '02-26 John Kalphes the new Martyr', '03-01 The Holy Righteous Martyr Eudocia the Samaritan',
    '03-05 Conon the Isaurian', '03-05 Righteous Father Mark of Athens', '03-10 Michael Mauroudes the New-Martyr',
    '03-13 Pouplios the Martyr, Bishop of Athens', '03-17 Theosteriktos the Confessor', '03-29 Martyr Cyril the Deacon and Those with him',
    '04-03 Theodosia and Irene the Martyrs', '04-04 Nicetas the Hieromartyr, Struggler of Serrai (1808)',
    '04-04 Theonas, Archbishop of Thessaloniki, Founder and Renovator of the Sacred Monastery of Saint Anastasia of Pharmakolytria, Halkidiki',
    '04-07 Calliopus and Akylina the Martyrs', '04-14 Demetrios the New-Martyr of Arcadia', '04-17 Agapetos of Rome',
    '04-17 Symeon the Holy Martyr, Bishop of Persepolis, and those with him', '04-19 Aelphege the Hieromartyr of Canterbury',
    '04-22 Theodore of Sykeon', '04-23 George the Great Martyr and Triumphant', '05-02 Removal of the Relics of St. Athanasius the Great',
    '05-03 Oikoumenios the Wonderworker, Bishop of Trikka', '05-05 Ephraim the Neomartyr', '05-07 Pachomios the New Martyr of Patmos',
    '05-08 Synaxis of the Holy Powder (or manna) which emitted from the tomb of Saint John the Theologian',
    '05-11 Argyrios the New-Martyr of Epanomi', '05-11 Renewal of Constantinople', '05-14 Holy New Martyrs Mark and John',
    '05-15 Barbaros the Myrrhbearer of Kerkyra', '05-15 Placing of the Honorable Head of the Apostle Titus', '05-19 Theotima & Kyriake the Martyrs',
    '05-22 Holy New Martyrs Demetrius and Paul of Tripoli', '05-24 Meletios the Commander & his Companion Martyrs',
    '05-28 Nikitas, Bishop of Chalcedon', '05-30 Emilia, mother of Saint Basil the Great', '05-31 Eusebius and Haralambos the Monk-martyrs',
    '06-03 4 martyred Youths and Paula the Virgin', '06-04 Petroc, Abbot of Padstow', '06-08 Removal of the Relics of Theodore the Commander',
    '06-10 The Holy Martyrs of China', '06-12 Onuphrius of Egypt', '06-12 Peter the Athonite',
    '06-15 Father among the Saints Jonas, Metropolitan of Kiev', '06-19 Thaddeus (Jude) the Apostle & Brother of Our Lord',
    '06-21 Nikitas the New Martyr of Nisyros', '06-21 Terentios, Bishop of Iconium', '06-22 Anastasia the Serbian', '06-25 Methodius of Nevritos',
    '06-28 Sergios the Magister', '06-28 Synaxis of the Icon of our Most Holy Lady the Theotokos',
    '07-02 Deposition of the Precious Robe of the Theotokos in Blachernae', '07-03 Gerasimos the Holy Martyr of Karpenisi',
    '07-06 Loukia the Virgin-martyr', '07-06 Rixios and the 24 Companion Martyrs', '07-09 Dionysios the Orator',
    '07-09 Methodios the Hieromartyr, Bishop of Lampis', '07-10 10,000 Fathers martyred in Egypt',
    '07-12 Andrew the Commander & his Companion Martyrs', '07-14 Peter the New Hieromartyr and the four New Martyrs of Melissourgeio Kissamos',
    '07-15 Vladimir, Equal-to-the-Apostles of Kiev', '07-24 Kapiton, Himenaos and Hermogenes, the Martyrs', '07-29 Pious King Theodosius the New',
    '08-01 Timothy the Wonderworker, Archbishop of Proconnesus', '08-07 The Holy Ten Thousand Ascetics of Thebes',
    '08-08 Anastasios the Martyr from Bulgaria', '08-08 Our Holy Father Myronus the Wonderworker, Bishop of Crete',
    '08-10 Hippolytus the Martyr of Rome', '08-10 Sixtus of Athens, Bishop of Rome', '08-11 Our Holy Father Niphonus, Patriarch of Constantinople', '08-12 Soldier-martyrs of Crete',
    '08-13 Our Righteous Fathers Sergius, Stephanus, Castor and Palamonus', '08-14 Holy New Martyr Symeon of Trapezoundos (1653)',
    '08-14 The Holy Prophet Michaias (Micah)', '08-17 Demetrios the New, Righteous-Martyr of Samarina',
    '08-19 Andrew the General & Martyr & his 2,593 soldiers', '08-19 Theophanes the New Wonderworker of Macedonia',
    '08-20 Hierotheos, Bishop of Hungary', '08-20 Holy Martyr Lucius the Senator', '08-23 Our Righteous Father Nicholas of Sikelion',
    '08-28 Synaxis of the Kiev Cave Fathers', '08-29 Anastasios the New Martyr of Bulgaria', '08-30 Fiacre the Hermit of Meaux',
    '08-30 The Synaxis of the Holy Hierarchs of Serbia', '09-01 Ecclesiastical New Year',
    '09-01 Righteous Meletius, the Struggler of the Muioupolis Mountain',
    '09-01 Synaxis of the Recovery of the Icon of the Most Holy Theotokos of Miasenae', '09-04 Moses the Prophet & Godseer',
    '09-07 Daniel Katounakiotis of Smyrna', '09-13 Aristides the Philosopher', '09-16 Dorotheos the Hermit of Egypt',
    '09-16 Ninian the Enlightener of Scotland', '09-20 Hilarion the New Martyr of Crete', '09-20 John the Foreigner',
    '09-24 The Commemoration of the Miracle of the Theotokos Myrtidiotissa in Kythera',
    '09-26 Removal of the Honorable Head of Apostle Andrew the First-Called', '09-26 The Falling Asleep of St. John the Evangelist and Theologian',
    '09-27 Gideon the Righteous', '09-28 Our Righteous Father Alkeisonus, Metropolitan of Nicopolis in Old Epirus',
    '09-29 Malachi the New Righteous Martyr of Lindos', '09-30 Mardonios & Stratonikos the Martyrs', '10-09 Poplia the Confessor of Antioch',
    '10-10 The 14 Holy Elders of Optina Monastery', '10-10 The 200 Monk-martyrs of Nicomedia', '10-13 Chryssi the New Martyr of Greece',
    '10-14 Cosmas the Hagiopolite', '10-14 Ignatius, Archbishop of Methymna',
    '10-17 Removal and Placing of the Sacred Relics of the Holy and Righteous Lazarus', '10-19 John of Rilas',
    '10-24 Arethas the Great Martyr and His Fellow Martyrs', '10-26 The Holy Great Martyr Demetrius the Myrrh-streamer',
    '10-28 Holy Martyrs Terrence and Eunice', '10-28 Our Righteous Father Steven the Sabbaite',
    '10-28 Rostislav, the Great Illumined Duke of Moravia', '10-30 Cleopas and Artemas of the 70 Apostles', '11-01 David the Righteous of Evia',
    '11-03 Dedication of the Temple of the Holy Great Martyr George in Lydda', '11-03 George of Neapolis the New Martyr',
    '11-06 Luke the Monk of Taormina', '11-10 Holy Father Arsenius of Cappadocia', '11-10 Our Holy Father Gregory, Bishop of Assos',
    '11-12 Leo Styppes, Patriarch of Constantinople', '11-15 Guria, Shamuna, and Habib, Martyrs and Confessors of Edessa',
    '11-27 James the Great Martyr of Persia', '11-29 Paramonus, Philumenus, and their 370 Companion Martyrs in Bithynia',
    '11-30 Alexander the Wonderworker, Archbishop of Mithymna', '12-01 Ananias the Persian', '12-02 Our Righteous Father Cyril of Phileus',
    '12-06 Nicholas the New Martyr of Asia Minor', '12-07 Righteous Father Gerasimus, Ascetic of Euboia', '12-11 Holy Martyrs Miracus and Barsabas',
    '12-11 The Glorious King Nikephoros Phokas', '12-12 Spyridon the Wonderworker of Trymithous', '12-16 Memnonus, Archbishop of Ephesus',
    '12-18 Our Righteous Father Michael Syngellon the Confessor',
    '12-19 Martyrs Boniface, Probus, Ares, Timothy, Polyeuktos, Eutychios and Thessaloniki',
    '12-19 Our Righteous Father Gregentius, Bishop of Ethiopia', '12-22 Chrysogonos, Theodota, Evodias, & Eutychianus, the Martyrs',
    '12-22 The opening of the gates of the Great Church of God', '12-23 Paul, Archbishop of Neo-Caesarea',
    '12-23 Remembrance of the Founding of the Holy and Great Church of Christ, Hagia Sophia in Constantinople', '12-26 Synaxis of the Holy Theotokos',
}

# --- Comparing names ------------------------------------------------------------------------------

# Words that say what a saint was, not who.
TITLES = set('''a an the of and in at from with who which was were are his her their our to on by for him them or as that is those not
saint saints st sts holy righteous venerable martyr martyrs new hieromartyr hieromartyrs greatmartyr great monk monks nun nuns
bishop bishops archbishop patriarch pope metropolitan father fathers mother mothers abbot abbess apostle apostles prophet prophets
equal wonderworker confessor confessors virgin virgins deacon presbyter priest priests king emperor empress queen prince princess
lord savior saviour god christ jesus theotokos synaxis translation relics finding commemoration repose uncovering icon church
companion companions others many disciples disciple brothers brother sister sisters sons son daughter daughters children wife husband
younger elder first second third nativity eve soldier soldiers unmercenary unmercenaries blessed ascetic hermit city monastery skete lavra
mount protomartyr newmartyr removal bearer north south east west ones one two three four five six seven eight nine ten seventy miracle miracles memory
opening dedication consecration'''.split())

SAME = [group.split() for group in '''James Iakovos Jacob Iacov|John Ioannis Ioannes Ivan Juan|George Georgios Yuri|Peter Petros Petroc
Paul Pavlos Pavel|Mary Maria Mariam|Elias Elijah Ilias|Elisha Elissaios Elisseus|Basil Vasilios Vasily Basileios|Luke Loukas Lucas
Mark Markos Marcus|Andrew Andreas|Matthew Matthaios|Stephen Stephanos Stefan|Gregory Gregorios|Nicholas Nikolaos Nicolas Nicholaus
Anthony Antonios Antonius Antony|Constantine Konstantinos|Alexander Alexandros|Demetrius Dimitrios Demetrios Dimitri
Catherine Katherine Ekaterini|Helen Eleni Helena|Barbara Varvara|Cyril Kyrillos Kirill|Joseph Iosif|Isaiah Esaias|Jeremiah Ieremias
Zechariah Zacharias Zachariah|Hilarion Ilarion|Hyacinth Hyakinthos Hyacinthus|Julian Ioulianos Julianus|Juliana Iouliani|Julia Ioulia
Justin Ioustinos|Lawrence Laurence Lavrentios Laurentius|Sabbas Savvas Sabas Sava|Silas Silvanus Silouan Sylvanus|Simon Symeon Simeon Symon
Theodore Theodoros|Timothy Timotheos Timotheus|Titus Titos|Eustathius Eustathios Eustace|Ambrose Ambrosios Amvrosy|Jerome Hieronymus
Irene Eirene|Philip Philippos|Clement Klemes Clemes|Hippolytus Hippolytos|Martin Martinos|Maximus Maximos|Daniel Danilo|Moses Moyses
Ephraim Ephrem|Athanasia Athanasios|Eleutherius Eleftherios|Job Iov|Susanna Sosanna|Vincent Vikentios|Victor Viktor|Photius Photios
Photine Photini Photina Svetlana'''.replace('\n', '|').split('|')]


@functools.lru_cache(None)
def fold(word):
    """A name as one form for its Greek, Latin and Slavic spellings."""
    word = unicodedata.normalize('NFKD', word.lower())
    word = ''.join(letter for letter in word if letter.isalpha())
    for spelled, plain in (('ph', 'f'), ('kh', 'c'), ('ch', 'c'), ('ck', 'c'), ('k', 'c'), ('q', 'c'), ('x', 'cs'), ('ae', 'e'), ('ai', 'e'),
                           ('oe', 'e'), ('oi', 'i'), ('ei', 'i'), ('eu', 'ev'), ('au', 'av'), ('ou', 'u'), ('y', 'i'), ('j', 'i'), ('w', 'v'),
                           ('th', 't'), ('h', ''), ('z', 's'), ('b', 'v'), ('gg', 'ng'), ('tz', 's'), ('ts', 's')):
        word = word.replace(spelled, plain)
    word = re.sub(r'(.)\1+', r'\1', word)
    return re.sub(r'(ios|ius|eos|eus|os|us|on|um|as|es|is|ia|ea|e|a|o|i|s)$', '', word) if len(word) > 4 else word


FOLDED = [frozenset(map(fold, group)) for group in SAME]


@functools.lru_cache(None)
def same(a, b):
    if a == b or any(a in group and b in group for group in FOLDED):
        return True
    return min(len(a), len(b)) >= 4 and difflib.SequenceMatcher(None, a, b, autojunk=False).ratio() >= 0.84


@functools.lru_cache(None)
def names_in(text):
    words = re.findall(r"[^\W\d_]+(?:['’][^\W\d_]+)*", text)
    return tuple(fold(word) for word in words if word[0].isupper() and word.lower() not in TITLES and len(word) > 1)


def confirmed(name, lines, sure):
    """Whether one line has every name, or two of them and half; or a calendar has most of a long list."""
    mine = names_in(name)
    if not mine:
        return False
    together = collections.defaultdict(set)
    for where, line in lines:
        hits = {at for at, one in enumerate(mine) if any(same(one, other) for other in names_in(line))}
        if len(hits) >= 2 and len(hits) * 2 >= len(mine) or not sure and len(hits) == len(mine):
            return True
        together[where] |= hits
    return len(mine) >= 3 and any(len(hits) * 4 >= len(mine) * 3 for hits in together.values())


# --- The calendars --------------------------------------------------------------------------------


def wikipedia(folder):
    """Its page for each day, (month, day, text), fetched forty at a time when the folder doesn't have them."""
    titles = [f'{calendar.month_name[month]} {day} (Eastern Orthodox liturgics)'
              for month in range(1, 13) for day in range(1, calendar.monthrange(2024, month)[1] + 1)]
    os.makedirs(folder, exist_ok=True)
    for start in range(0, len(titles), 40):
        kept = f'{folder}/{start:03}.json'
        if not os.path.exists(kept):
            query = {'action': 'query', 'prop': 'revisions', 'rvprop': 'content', 'rvslots': 'main', 'redirects': 1, 'format': 'json',
                     'formatversion': 2, 'maxlag': 5, 'titles': '|'.join(titles[start:start + 40])}
            request = urllib.request.Request(f'https://en.wikipedia.org/w/api.php?{urllib.parse.urlencode(query)}', headers={'User-Agent': 'text-check/1.0'})
            with urllib.request.urlopen(request, timeout=60) as answer, open(kept, 'wb') as file:
                file.write(answer.read())
            time.sleep(2)
        with open(kept, encoding='utf-8') as file:
            for page in json.load(file)['query']['pages']:
                month, day = re.match(r'(\w+) (\d+)', page['title']).groups()
                yield list(calendar.month_name).index(month), int(day), page['revisions'][0]['slots']['main']['content']


def other_calendars(tree, folder):
    """{'12-22': [('OCA', 'Great Martyr Anastasia …'), …]}"""
    lines = collections.defaultdict(list)
    with open(f'{tree}/data/oca_raw/saints-2026.json', encoding='utf-8') as file:
        for date, saints in json.load(file).items():
            lines[date[5:]] += [('OCA', saint['title']) for saint in saints]
    with open(f'{tree}/fixtures/commemorations.json', encoding='utf-8') as file:
        records = collections.defaultdict(dict)
        for record in json.load(file):
            records[record['model'].split('.')[1]][record['pk']] = record['fields']
    dates = {key: f'{day["month"]:02}-{day["day"]:02}' for key, day in records['daycommemoration'].items() if day.get('month')}
    for key, date in dates.items():
        lines[date].append(('orthocal', records['daycommemoration'][key].get('title') or ''))
    for link in records['daycommemorationsaint'].values():
        saint = records['saint'].get(link['saint'], {})
        date = dates.get(link.get('day_commemoration') or link.get('daycommemoration'))
        if date:
            lines[date].append(('orthocal', f'{saint.get("full_name") or ""} {saint.get("name") or ""}'))
    for month, day, text in wikipedia(folder):
        text = re.sub(r'<ref[^>]*?/>|<ref.*?</ref>', '', text, flags=re.S)
        text = re.sub(r'\[\[(?:[^|\]]*\|)?([^\]]*)\]\]', r'\1', text)
        text = re.sub(r"'''?", '', html.unescape(text))
        lines[f'{month:02}-{day:02}'] += [('Wikipedia', re.sub(r'\{\{efn.*', '', line.lstrip('*:# '))) for line in text.split('\n')
                                          if line.startswith(('*', ':*', '#', '::'))]
    return lines


def beside(date, days):
    return (datetime.date(2024, int(date[:2]), int(date[3:])) + datetime.timedelta(days)).strftime('%m-%d')


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    tree, folder = sys.argv[1:3]
    lines = other_calendars(tree, folder)
    with open(f'{tree}/data/antiochian_fixed_saints.json', encoding='utf-8') as file:
        listed = {date: day['fixed_commemorations'] for date, day in sorted(json.load(file).items())}
    kept, left_out, used = {}, [], set()
    for date, names in listed.items():
        kept[date] = []
        for name in names:
            for slip, right in SPELLINGS + SLIPS.get(date, []):
                name = name.replace(slip, right)
            name = re.sub(r'(\d), (\d{3})\b', r'\1,\2', name)
            entry = f'{date} {name}'
            used.add(entry)
            if entry in KNOWN or AROUND_A_FEAST.match(name):
                continue
            by_rule = confirmed(name, lines[date], False) or any(confirmed(name, lines[beside(date, days)], True) for days in (-1, 1))
            if entry in LOOKED_UP or by_rule and entry not in NAMESAKES:
                kept[date].append(name)
            else:
                left_out.append(entry)
    for date, name in LEADS.items():
        kept[date].sort(key=lambda each: each != name)
    unused = sorted((KNOWN | NAMESAKES | LOOKED_UP | {f'{date} {name}' for date, name in LEADS.items()}) - used)
    text = '{\n' + ',\n'.join(f'"{date}": {json.dumps(names, ensure_ascii=False)}' for date, names in kept.items()) + '\n}\n'
    print(f'{sum(map(len, kept.values()))} names; {len(left_out)} left out: {"; ".join(left_out)}')
    print('Days without a name:', ' '.join(date for date, names in kept.items() if not names) or 'none')
    if unused:
        sys.exit(f'These decisions fit nothing in the list: {"; ".join(unused)}')
    path = f'{ROOT}/src/data/saints.json'
    if '--check' in sys.argv:
        with open(path, encoding='utf-8') as file:
            sys.exit(None if file.read() == text else f'{path} is not what this would write')
    with open(path, 'w', encoding='utf-8') as file:
        file.write(text)


if __name__ == '__main__':
    main()
