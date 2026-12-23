#include "remembrance.h"

#include "dates.h"
#include "folding.h"

#include <QCalendar>
#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

// The days that go by Pascha or by the Sundays, and the names that are kept on them.
struct MoveableDay {
    const char *name;
    int pascha;      // days after Pascha, or
    int month;       // the first such weekday from a date in the Church's calendar on,
    int day;         // within so many days. When none of them is that weekday, it is
    Qt::DayOfWeek weekday; // kept on the date itself.
    int within;
    const char *whose; // when its name doesn't say
};

namespace {

const MoveableDay moveableDays[] = {
    {QT_TR_NOOP("First Saturday of Lent"), -43, 0, 0, {}, 0, QT_TR_NOOP("St. Theodore the Tyro and the Miracle of the Kollyva")},
    {QT_TR_NOOP("Lazarus Saturday"), -8, 0, 0, {}, 0, ""},
    {QT_TR_NOOP("Palm Sunday"), -7, 0, 0, {}, 0, ""},
    {QT_TR_NOOP("Holy Pascha"), 0, 0, 0, {}, 0, ""},
    {QT_TR_NOOP("Bright Tuesday"), 2, 0, 0, {}, 0, QT_TR_NOOP("Sts. Raphael, Nicholas, and Irene of Lesbos")},
    {QT_TR_NOOP("Bright Friday"), 5, 0, 0, {}, 0, QT_TR_NOOP("Life-Giving Spring of the Theotokos")},
    {QT_TR_NOOP("Thomas Sunday"), 7, 0, 0, {}, 0, ""},
    {QT_TR_NOOP("Sunday of the Myrrhbearers"), 14, 0, 0, {}, 0, ""},
    {QT_TR_NOOP("Sunday of the Samaritan Woman"), 28, 0, 0, {}, 0, ""},
    {QT_TR_NOOP("Sunday of All Saints"), 56, 0, 0, {}, 0, ""},
    {QT_TR_NOOP("First Saturday of November"), 0, 11, 1, Qt::Saturday, 7, QT_TR_NOOP("St. Raphael of Brooklyn")},
    {QT_TR_NOOP("Sunday of the Forefathers"), 0, 12, 11, Qt::Sunday, 7, ""},
    {QT_TR_NOOP("Sunday before the Nativity"), 0, 12, 18, Qt::Sunday, 7, ""},
    {QT_TR_NOOP("Sunday after the Nativity"), 0, 12, 26, Qt::Sunday, 6, ""},
};

QString translated(const char *text) {
    return *text ? QCoreApplication::translate("MoveableDay", text) : QString();
}

// A name as it sounds, near enough that Nikolaos and Nicolaus are one, or Fotini
// and Photini.
QString sound(const QString &name) {
    static const std::pair<QString, QString> spellings[] = {
        {QStringLiteral("\u00f8"), QStringLiteral("o")}, {QStringLiteral("\u00e6"), QStringLiteral("e")}, {QStringLiteral("\u0142"), QStringLiteral("l")},
        {QStringLiteral("ae"), QStringLiteral("e")}, {QStringLiteral("ph"), QStringLiteral("f")}, {QStringLiteral("th"), QStringLiteral("t")},
        {QStringLiteral("ch"), QStringLiteral("k")}, {QStringLiteral("kh"), QStringLiteral("k")}, {QStringLiteral("c"), QStringLiteral("k")},
        {QStringLiteral("y"), QStringLiteral("i")}, {QStringLiteral("j"), QStringLiteral("i")}, {QStringLiteral("w"), QStringLiteral("v")},
        {QStringLiteral("ou"), QStringLiteral("u")},
    };
    QString heard = Folding::plain(name);
    for (const auto &[spelled, as] : spellings)
        heard.replace(spelled, as);
    heard.erase(std::unique(heard.begin(), heard.end()), heard.end());
    if (heard.endsWith(QLatin1String("os")))
        heard.replace(heard.size() - 2, 1, 'u');
    return heard;
}

QStringList wordsOf(const QString &text) {
    static const QRegularExpression word(QStringLiteral("[\\p{L}\\p{M}]+"), QRegularExpression::UseUnicodePropertiesOption);
    QStringList words;
    for (auto it = word.globalMatch(text); it.hasNext();)
        words << it.next().captured();
    return words;
}

// What people are called besides their names, in the calendar and in a list of
// those one prays for.
bool isTitle(const QString &word) {
    static const QSet<QString> titles = [] {
        const QStringList words = wordsOf(QStringLiteral(
            "a abba abbess abbot actor all among ancestors apostle apostles archangel archbishop archbishops archdeacon ascetic ascetics "
            "baptist bishop bishops blessed brother brothers builder builders cave centurion child children christ church commander companion "
            "companions confessor confessors council cross daughters deacon deaconess disciple disciples ecumenical elder elders emperor empress "
            "enlightener equal evangelist family father fathers fellow fifth finding first fool forerunner forty founder founders four friends "
            "gardener general glorious god great greek healer her hermit hermitess hierarchs hierodeacon hieromartyr hieromartyrs him his holy "
            "icon icons image innocents king kinsman lord major man martyr martyred martyrs merciful metropolitan metropolitans miracle missionary "
            "monastery monk monks most mother mount my mystic neomartyr new nine novice nun nuns of our patriarch patriarchs patron physician pious "
            "poet pope precious presbyter priest prince princess prophet prophetess protection queen reader recluse relics righteous royal ruler "
            "rulers russian russians saint saints second senator serbian servant servants seven shepherd shepherds siblings sister sisters six "
            "soldier soldiers son sons st struggler sts synaxis syrian teacher ten the their theologian those three translation twelve two "
            "unmercenaries venerable virgin virgins who with woman women wonderworker year younger youths"));
        return QSet<QString>(words.cbegin(), words.cend());
    }();
    return titles.contains(Folding::plain(word));
}

// The names in what stands on the page: "Fr. Nicholas (Dad)" is Nicholas.
QStringList namesIn(const QString &text) {
    QStringList names = wordsOf(text);
    names.removeIf(isTitle);
    return names;
}

// Those an entry of the calendar is about. After "of" and the like stands where
// they come from, or whose mother they are; but the relics of somebody are theirs.
QStringList bearersIn(const QString &entry) {
    static const QRegularExpression part(QStringLiteral("[\\p{L}\\p{M}]+|[,;:(&]"), QRegularExpression::UseUnicodePropertiesOption);
    static const QSet<QString> elsewhere = {QStringLiteral("of"), QStringLiteral("in"), QStringLiteral("at"), QStringLiteral("from"),
                                            QStringLiteral("near"), QStringLiteral("to"), QStringLiteral("by"), QStringLiteral("who")};
    static const QSet<QString> theirs = {QStringLiteral("relics"), QStringLiteral("synaxis"), QStringLiteral("head"), QStringLiteral("body"),
                                         QStringLiteral("dormition"), QStringLiteral("nativity"), QStringLiteral("conception"), QStringLiteral("asleep"),
                                         QStringLiteral("icon"), QStringLiteral("temple"), QStringLiteral("tomb"), QStringLiteral("honor"),
                                         QStringLiteral("repose"), QStringLiteral("memory")};
    QStringList names;
    bool naming = true, named = false;
    QString before;
    for (auto it = part.globalMatch(entry); it.hasNext();) {
        const QString word = it.next().captured();
        const QString plain = Folding::plain(word);
        if (!word.front().isLetter() || word == QLatin1String("and") || word == QLatin1String("Seventy")) {
            naming = true;
            named = false;
        } else if (elsewhere.contains(word)) {
            naming = (word == QLatin1String("of") || word == QLatin1String("by")) && theirs.contains(before);
            named = false;
        } else if (word.front().isLower()) {
            naming = naming && !named;
        } else if (naming && !isTitle(word)) {
            names << word;
            named = true;
        }
        before = plain;
    }
    return names;
}

// The table of name days and the calendar of saints, by name.
struct Names {
    struct Row {
        QList<NameDay> days;
        QStringList forms;
    };
    struct Saint {
        NameDay day;
        QString name;
        QStringList bearers; // as they sound
        QStringList words;   // all of them, as they are compared
    };

    Names();
    static const Names &all() {
        static const Names names;
        return names;
    }

    // Every way a name is spelled, as they sound: those of its row in the table, or
    // only itself. Two names can sound alike, so its own spelling counts first.
    const Row *rowOf(const QString &name) const {
        const int row = spelled.value(Folding::plain(name), sounding.value(sound(name), -1));
        return row < 0 ? nullptr : &rows[row];
    }
    QSet<QString> soundsOf(const QString &name) const {
        QSet<QString> sounds = {sound(name)};
        if (const Row *row = rowOf(name)) {
            for (const QString &form : row->forms)
                sounds << sound(form);
        }
        return sounds;
    }

    QList<Row> rows;
    QHash<QString, int> spelled;
    QHash<QString, int> sounding;
    QList<Saint> saints; // in the order of the year
    QHash<QString, QList<int>> bearing;
};

Names::Names() {
    QFile file(QStringLiteral(":/data/name-days.txt"));
    if (!file.open(QIODevice::ReadOnly))
        qFatal("The table of name days is missing from the program");
    for (const QString &line : QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts)) {
        if (line.startsWith('#'))
            continue;
        const qsizetype colon = line.indexOf(QStringLiteral(": "));
        Row row{{}, line.mid(colon + 2).split(QStringLiteral(", "))};
        for (const QString &day : line.first(colon).split(QStringLiteral(", ")))
            row.days << NameDay::fromText(day);
        for (const QString &form : std::as_const(row.forms)) {
            spelled.insert(Folding::plain(form), int(rows.size()));
            if (const QString heard = sound(form); !sounding.contains(heard))
                sounding.insert(heard, int(rows.size()));
        }
        rows << row;
    }
    for (QDate date(2000, 1, 1); date.year() == 2000; date = date.addDays(1)) {
        for (const QString &name : Liturgical::saintsOn(date.month(), date.day())) {
            Saint saint{NameDay(date.month(), date.day()), name, {}, wordsOf(Folding::plain(name))};
            for (const QString &bearer : bearersIn(name)) {
                saint.bearers << sound(bearer);
                bearing[saint.bearers.last()] << int(saints.size());
            }
            saints << saint;
        }
    }
}

const int mostSuggestions = 6;

void suggest(QList<Remembrance::Suggestion> &days, const NameDay &day, const QString &whose) {
    const bool known = std::any_of(days.cbegin(), days.cend(), [&day](const auto &other) { return other.day == day; });
    if (!known && days.size() < mostSuggestions)
        days << Remembrance::Suggestion{day, whose};
}

} // namespace

NameDay::NameDay(int month, int day) {
    // The year 2000 has every day a year can have.
    if (QDate::isValid(2000, month, day)) {
        m_month = month;
        m_day = day;
    }
}

NameDay NameDay::fromText(const QString &text) {
    static const QRegularExpression date(QStringLiteral("^(\\d{1,2})-(\\d{1,2})$"));
    const QString written = text.simplified();
    if (const QRegularExpressionMatch match = date.match(written); match.hasMatch())
        return NameDay(match.capturedView(1).toInt(), match.capturedView(2).toInt());
    NameDay day;
    for (const MoveableDay &moveable : moveableDays) {
        if (written.compare(QLatin1String(moveable.name), Qt::CaseInsensitive) == 0)
            day.m_moveable = &moveable;
    }
    return day;
}

QString NameDay::text() const {
    if (m_moveable)
        return QString::fromLatin1(m_moveable->name);
    if (!isValid())
        return {};
    return QStringLiteral("%1-%2").arg(m_month, 2, 10, QLatin1Char('0')).arg(m_day, 2, 10, QLatin1Char('0'));
}

// The day in one year of the Church, by the civil calendar.
QDate NameDay::in(int year, CalendarStyle style) const {
    const QDate pascha = Liturgical::orthodoxPascha(year);
    if (m_moveable && m_moveable->month == 0)
        return pascha.addDays(m_moveable->pascha);

    const auto inChurch = [&](int month, int day) {
        return style == CalendarStyle::OldCalendar ? QDate(year, month, day, QCalendar(QCalendar::System::Julian)) : QDate(year, month, day);
    };
    if (m_moveable) {
        const QDate first = inChurch(m_moveable->month, m_moveable->day);
        const int wait = (m_moveable->weekday - first.dayOfWeek() + 7) % 7;
        return wait < m_moveable->within ? first.addDays(wait) : first;
    }
    QDate date = inChurch(m_month, m_day);
    if (!date.isValid())
        date = inChurch(2, 28);
    // St. George waits for Pascha to be over, and St. Mark, whom the last days of
    // Holy Week would hide, for the Tuesday after it.
    const qint64 since = pascha.daysTo(date);
    if (m_month == 4 && m_day == 23 && since <= 0)
        return pascha.addDays(1);
    if (m_month == 4 && m_day == 25 && since >= -8 && since <= 1)
        return pascha.addDays(2);
    return date;
}

QDate NameDay::next(const QDate &from, CalendarStyle style) const {
    if (!isValid() || !from.isValid())
        return {};
    // December on the Old Calendar ends in January.
    for (int year = from.year() - 1; year <= from.year() + 1; ++year) {
        if (const QDate date = in(year, style); date >= from)
            return date;
    }
    return {};
}

QString NameDay::inWords() const {
    if (m_moveable)
        return translated(m_moveable->name);
    return isValid() ? Dates::dayAndMonth(QDate(2000, m_month, m_day)) : QString();
}

QString NameDay::whose(const QString &name) const {
    if (m_moveable)
        return translated(m_moveable->whose);
    QSet<QString> own, sounds;
    bool isUsual = false;
    for (const QString &word : namesIn(name)) {
        own << sound(word);
        sounds.unite(Names::all().soundsOf(word));
        const Names::Row *row = Names::all().rowOf(word);
        isUsual = isUsual || (row && row->days.contains(*this));
    }
    const QStringList saints = Liturgical::saintsOn(m_month, m_day);
    // One who is called just so comes before one with another form of the name:
    // Hannah and St. Anna are remembered on the same day.
    for (const QSet<QString> &called : {own, sounds}) {
        for (const QString &saint : saints) {
            const QStringList bearers = bearersIn(saint);
            if (std::any_of(bearers.cbegin(), bearers.cend(), [&called](const QString &bearer) { return called.contains(sound(bearer)); }))
                return saint;
        }
    }
    QStringList remembered = {Liturgical::feastOn(m_month, m_day)};
    if (!isUsual)
        remembered << saints.value(0);
    remembered.removeAll(QString());
    return remembered.join(QStringLiteral(" \u00b7 "));
}

namespace Remembrance {

QString Memorial::inWords() const {
    switch (day) {
    case 3:
        return tr("3rd day");
    case 9:
        return tr("9th day");
    case 40:
        return tr("40th day");
    default:
        return tr("%Ln years", "", years);
    }
}

QList<Memorial> memorials(const QDate &reposed, const QDate &from) {
    if (!reposed.isValid() || !from.isValid())
        return {};
    QList<Memorial> coming;
    for (const int day : {3, 9, 40}) {
        if (const QDate date = reposed.addDays(day - 1); date >= from)
            coming << Memorial{date, day, 0};
    }
    int years = std::max(1, from.year() - reposed.year());
    if (reposed.addYears(years) < from)
        ++years;
    coming << Memorial{reposed.addYears(years), 0, years};
    return coming;
}

bool isSaturdayOfSouls(const LiturgicalDay &day, Archdiocese archdiocese) {
    if (day.pascha == -57 || day.pascha == 48)
        return true;
    return archdiocese == Archdiocese::Greek && (day.pascha == -50 || day.pascha == -43);
}

QDate nextSaturdayOfSouls(const QDate &from, Archdiocese archdiocese) {
    QDate day = from.addDays((Qt::Saturday - from.dayOfWeek() + 7) % 7);
    while (day.isValid() && !isSaturdayOfSouls(Liturgical::dayInfo(day), archdiocese))
        day = day.addDays(7);
    return day;
}

bool hasMemorialServices(const LiturgicalDay &day, Archdiocese archdiocese) {
    const bool aboutPascha = day.pascha >= (archdiocese == Archdiocese::Greek ? -8 : 0) && day.pascha <= 7;
    const bool circumcision = day.month == 1 && day.day == 1;
    return !aboutPascha && !day.isGreatFeast && !circumcision;
}

QList<Suggestion> nameDays(const QString &name) {
    const Names &names = Names::all();
    const QStringList words = namesIn(name);
    QList<Suggestion> days;
    for (const QString &word : words) {
        if (const Names::Row *row = names.rowOf(word)) {
            for (const NameDay &day : row->days)
                suggest(days, day, day.whose(word));
        }
    }
    for (const QString &word : words) {
        QList<int> bearing;
        for (const QString &heard : names.soundsOf(word))
            bearing << names.bearing.value(heard);
        std::sort(bearing.begin(), bearing.end());
        for (const int saint : std::as_const(bearing))
            suggest(days, names.saints[saint].day, names.saints[saint].name);
    }
    return days;
}

QList<Suggestion> matching(const QString &typed, const QString &name) {
    if (const auto date = Dates::read(typed)) {
        const NameDay day(date->month, date->day);
        return {{day, day.whose(name)}};
    }
    const NameDay allSaints = NameDay::fromText(QStringLiteral("Sunday of All Saints"));
    if (typed.trimmed().isEmpty()) {
        const QList<Suggestion> days = nameDays(name);
        return days.isEmpty() ? QList<Suggestion>{{allSaints, {}}} : days;
    }

    // One letter begins too many names, however often it is typed.
    const QStringList begun = wordsOf(Folding::plain(typed));
    if (sound(begun.join(QString())).size() < 2)
        return {};
    // Every word typed has to begin one of theirs.
    const auto match = [&begun](const QStringList &words, bool heard = false) {
        return std::all_of(begun.cbegin(), begun.cend(), [&](const QString &start) {
            return std::any_of(words.cbegin(), words.cend(), [&](const QString &word) {
                return word.startsWith(start) || (heard && word.startsWith(sound(start)));
            });
        });
    };
    QList<Suggestion> days;
    const Names &names = Names::all();
    // The usual day of a name, then the days that move, the saints of that name, and
    // those with such a word in what they are called.
    for (const Names::Row &row : names.rows) {
        const auto form = std::find_if(row.forms.cbegin(), row.forms.cend(), [&match](const QString &form) { return match({Folding::plain(form)}); });
        if (form == row.forms.cend())
            continue;
        const NameDay &day = row.days.first();
        const QString whose = day.whose(*form);
        suggest(days, day, whose.isEmpty() && !day.isMoveable() ? *form : whose);
    }
    for (const MoveableDay &moveable : moveableDays) {
        const QString called = translated(moveable.name) + ' ' + QLatin1String(moveable.name) + ' ' + translated(moveable.whose);
        if (match(wordsOf(Folding::plain(called))))
            suggest(days, NameDay::fromText(QLatin1String(moveable.name)), translated(moveable.whose));
    }
    for (const Names::Saint &saint : names.saints) {
        if (match(saint.bearers, true))
            suggest(days, saint.day, saint.name);
    }
    for (const Names::Saint &saint : names.saints) {
        if (match(saint.words))
            suggest(days, saint.day, saint.name);
    }
    return days;
}

} // namespace Remembrance
