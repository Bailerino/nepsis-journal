#include "thoughts.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>

#include <algorithm>
#include <cmath>

namespace {

// Fewer times than this are no pattern.
constexpr int enough = 3;

// Something is only said if chance alone would bring it about less often than this.
constexpr double doubt = 0.02;

// Abba Poemen's answer to a brother troubled by many thoughts.
constexpr int abbaPoemen = 270;

const char *const names[] = {
    QT_TR_NOOP("Gluttony"),
    QT_TR_NOOP("Lust"),
    QT_TR_NOOP("Love of money"),
    QT_TR_NOOP("Sadness"),
    QT_TR_NOOP("Anger"),
    QT_TR_NOOP("Acedia"),
    QT_TR_NOOP("Vainglory"),
    QT_TR_NOOP("Pride"),
};
constexpr int eight = std::size(names);

// A written day, with a bit for each thought marked on it.
struct Day {
    QDate date;
    unsigned morning = 0;
    unsigned evening = 0;
    unsigned marked() const { return morning | evening; }
};

unsigned bitsOf(const QStringList &marked) {
    unsigned bits = 0;
    for (const QString &key : marked) {
        if (const qsizetype i = Thoughts::keys().indexOf(key); i >= 0)
            bits |= 1u << i;
    }
    return bits;
}

// How likely it is to find a thought on at least `met` of `some` days by chance,
// when it was marked on `marked` of `all` days. The hypergeometric distribution:
// what comes of drawing `some` days blindly.
double byChance(int all, int marked, int some, int met) {
    const auto ways = [](int of, int pick) {
        return std::lgamma(of + 1.0) - std::lgamma(pick + 1.0) - std::lgamma(of - pick + 1.0);
    };
    double likely = 0;
    for (int hits = met; hits <= std::min(marked, some); ++hits) {
        if (some - hits <= all - marked)
            likely += std::exp(ways(marked, hits) + ways(all - marked, some - hits) - ways(all, some));
    }
    return likely;
}

// How often something was marked, on some of the days and on all of them.
struct Share {
    int some = 0;
    int met = 0;
    int all = 0;
    int marked = 0;

    void add(bool isOneOfThem, bool isMarked) {
        ++all;
        some += isOneOfThem;
        marked += isMarked;
        met += isOneOfThem && isMarked;
    }
    Share others() const { return {all - some, marked - met, all, marked}; }
    // The less likely, the clearer. The more there is to choose from, the more
    // easily chance finds something, so it is asked that much more.
    double doubtfulness(int choices) const {
        return met < enough ? 1.0 : choices * byChance(all, marked, some, met);
    }
};

struct Chapters {
    Chapters() {
        QFile file(QStringLiteral(":/data/thoughts.json"));
        if (!file.open(QIODevice::ReadOnly))
            qFatal("The eight thoughts are missing from the program");
        const QJsonObject data = QJsonDocument::fromJson(file.readAll()).object();
        const QJsonObject from = data.value(QStringLiteral("book")).toObject();
        book.title = from.value(QStringLiteral("title")).toString();
        book.author = from.value(QStringLiteral("author")).toString();
        book.translation = from.value(QStringLiteral("translation")).toString();
        book.link = from.value(QStringLiteral("link")).toString();
        for (const QJsonValue &thought : data.value(QStringLiteral("thoughts")).toArray()) {
            thoughts << Thoughts::Thought{thought[QStringLiteral("key")].toString(), thought[QStringLiteral("text")].toString(),
                                          QStringLiteral("%1, %2 %3, %4")
                                              .arg(book.author, book.title,
                                                   QString::number(thought[QStringLiteral("chapter")].toInt()),
                                                   book.translation)};
        }
    }

    QuotedBook book;
    QList<Thoughts::Thought> thoughts;
};

const Chapters &chapters() {
    static const Chapters loaded;
    return loaded;
}

} // namespace

const QList<Thoughts::Thought> &Thoughts::all() { return chapters().thoughts; }

const QuotedBook &Thoughts::book() { return chapters().book; }

PatristicQuote Thoughts::saying() { return Sayings::numbered(abbaPoemen); }

const QStringList &Thoughts::keys() {
    static const QStringList keys = [] {
        QStringList read;
        for (const Thought &thought : all())
            read << thought.key;
        return read;
    }();
    return keys;
}

QString Thoughts::name(const QString &key) {
    const qsizetype i = keys().indexOf(key);
    return i < 0 || i >= eight ? key : QCoreApplication::translate("Thoughts", names[i]);
}

QStringList Thoughts::on(const JournalEntry &day, bool morningsToo) {
    const QStringList marked = morningsToo ? day.eveningThoughts + day.morningThoughts : day.eveningThoughts;
    QStringList inOrder;
    for (const QString &key : keys() + marked) {
        if (marked.contains(key) && !inOrder.contains(key))
            inOrder << key;
    }
    return inOrder;
}

QList<Thoughts::Count> Thoughts::count(QSpan<const JournalEntry> days, bool morningsToo) {
    QList<Count> counts;
    for (const QString &key : keys())
        counts << Count{key};
    for (const JournalEntry &day : days) {
        for (const QString &key : on(day, morningsToo)) {
            auto known = std::find_if(counts.begin(), counts.end(), [&key](const Count &count) { return count.key == key; });
            if (known == counts.end())
                known = counts.insert(counts.end(), Count{key});
            ++known->days;
        }
    }
    counts.removeIf([](const Count &count) { return count.days == 0; });
    return counts;
}

QList<Thoughts::Rhythm> Thoughts::rhythms(QSpan<const JournalEntry> journal, CalendarStyle style, Archdiocese archdiocese) {
    QList<Day> days;
    for (const JournalEntry &entry : journal)
        days.prepend(Day{entry.date, bitsOf(entry.morningThoughts), bitsOf(entry.eveningThoughts)});
    // The days written before the first was marked, or after the last, don't tell
    // that none came: nobody was asking.
    const auto unmarked = [](const Day &day) { return day.marked() == 0; };
    while (!days.isEmpty() && unmarked(days.first()))
        days.removeFirst();
    while (!days.isEmpty() && unmarked(days.last()))
        days.removeLast();
    const bool marksMornings = std::any_of(days.cbegin(), days.cend(), [](const Day &day) { return day.morning != 0; });
    const bool marksEvenings = std::any_of(days.cbegin(), days.cend(), [](const Day &day) { return day.evening != 0; });

    QList<Rhythm> out;
    QList<bool> fasts;
    for (int i = 0; i < eight; ++i) {
        const unsigned bit = 1u << i;
        Rhythm rhythm;
        int mornings = 0;
        int evenings = 0;
        for (const Day &day : std::as_const(days)) {
            rhythm.days += (day.marked() & bit) != 0;
            mornings += (day.morning & bit) != 0;
            evenings += (day.evening & bit) != 0;
        }
        if (rhythm.days < enough)
            continue;
        rhythm.key = keys().at(i);

        // Whoever marks only one of the two has nothing to compare.
        if (marksMornings && marksEvenings) {
            if (mornings >= enough && mornings >= 2 * evenings)
                rhythm.time = Rhythm::Mornings;
            else if (evenings >= enough && evenings >= 2 * mornings)
                rhythm.time = Rhythm::Evenings;
        }

        double least = doubt;
        for (int weekday = Qt::Monday; weekday <= Qt::Sunday; ++weekday) {
            Share share;
            for (const Day &day : std::as_const(days))
                share.add(day.date.dayOfWeek() == weekday, day.marked() & bit);
            if (const double doubtful = share.doubtfulness(7); doubtful < least) {
                least = doubtful;
                rhythm.weekday = weekday;
            }
        }

        // Wednesday or Friday would make it seem to come on fasts, so a weekday
        // already told is left out here.
        if (fasts.isEmpty()) {
            for (const Day &day : std::as_const(days)) {
                const auto fast = ChurchYear::fast(Liturgical::dayInfo(day.date, style), style, archdiocese);
                fasts << (fast && *fast != Fast::None);
            }
        }
        Share onFasts;
        for (qsizetype at = 0; at < days.size(); ++at) {
            if (days[at].date.dayOfWeek() != rhythm.weekday)
                onFasts.add(fasts[at], days[at].marked() & bit);
        }
        if (onFasts.doubtfulness(2) < doubt)
            rhythm.fasting = Rhythm::OnFasts;
        else if (onFasts.others().doubtfulness(2) < doubt)
            rhythm.fasting = Rhythm::OffFasts;

        // What comes the day after and wasn't there yet.
        least = doubt;
        for (int next = 0; next < eight; ++next) {
            Share share;
            for (qsizetype at = 0; at + 1 < days.size(); ++at) {
                if (next != i && days[at].date.addDays(1) == days[at + 1].date)
                    share.add(days[at].marked() & bit, days[at + 1].marked() & ~days[at].marked() & (1u << next));
            }
            if (const double doubtful = share.doubtfulness(eight - 1); doubtful < least) {
                least = doubtful;
                rhythm.nextDay = keys().at(next);
            }
        }
        out << rhythm;
    }
    return out;
}

QString Thoughts::inWords(const Rhythm &rhythm) {
    QStringList told;
    switch (rhythm.time) {
    case Rhythm::AnyTime:
        told << tr("Marked on %Ln days.", "", rhythm.days);
        break;
    case Rhythm::Mornings:
        told << tr("Marked on %Ln days, mostly in the morning.", "", rhythm.days);
        break;
    case Rhythm::Evenings:
        told << tr("Marked on %Ln days, mostly in the evening.", "", rhythm.days);
        break;
    }
    if (rhythm.weekday)
        told << tr("More often on a %1 than on other days.").arg(QLocale().dayName(rhythm.weekday));
    if (rhythm.fasting == Rhythm::OnFasts)
        told << tr("More often on fast days than on others.");
    else if (rhythm.fasting == Rhythm::OffFasts)
        told << tr("More often on days without a fast.");
    if (!rhythm.nextDay.isEmpty())
        told << tr("The next day often brings: %1.").arg(name(rhythm.nextDay));
    return told.join(' ');
}
