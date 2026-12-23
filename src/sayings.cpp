#include "sayings.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QPair>
#include <QStringList>

#include <algorithm>
#include <array>
#include <numeric>

namespace {

// Some days of the year as the data names them: "12-25" or "12-25..12-31" by
// the Church's calendar, "pascha-21" or "pascha..pascha+6" counted from
// Pascha, "lent" with Holy Week, "fast" for all four fasts, or "any".
struct Days {
    enum Kind { Never, Dates, FromPascha, Lent, Fasts, Any };
    Kind kind = Never;
    int first = 0; // month * 100 + day, or days since Pascha
    int last = 0;

    bool include(const LiturgicalDay &day) const {
        switch (kind) {
        case Never:
            return false;
        case Dates:
            return day.month * 100 + day.day >= first && day.month * 100 + day.day <= last;
        case FromPascha:
            return day.pascha >= first && day.pascha <= last;
        case Lent:
            return day.season == Season::GreatLent || day.season == Season::HolyWeek;
        case Fasts:
            return day.season == Season::GreatLent || day.season == Season::HolyWeek
                || day.season == Season::ApostlesFast || day.season == Season::DormitionFast
                || day.season == Season::NativityFast;
        case Any:
            return true;
        }
        return false;
    }
};

Days daysNamed(const QString &name) {
    if (name == QLatin1String("any"))
        return {Days::Any};
    if (name == QLatin1String("lent"))
        return {Days::Lent};
    if (name == QLatin1String("fast"))
        return {Days::Fasts};
    const QStringList ends = name.split(QStringLiteral(".."));
    const QLatin1String pascha("pascha");
    const bool fromPascha = name.startsWith(pascha);
    const auto number = [&](const QString &end) {
        if (fromPascha)
            return end.size() > pascha.size() ? end.mid(pascha.size()).toInt() : 0;
        return end.left(2).toInt() * 100 + end.mid(3).toInt();
    };
    return {fromPascha ? Days::FromPascha : Days::Dates, number(ends.first()), number(ends.last())};
}

QVector<Days> daysIn(const QJsonValue &list) {
    QVector<Days> days;
    for (const QJsonValue &name : list.toArray())
        days.append(daysNamed(name.toString()));
    return days;
}

struct Saying {
    PatristicQuote quote;
    QVector<Days> days; // none for a saying that fits any day
    QVector<Days> authorsDays;
};

QJsonObject readObject(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("The sayings are missing from the program");
    return QJsonDocument::fromJson(file.readAll()).object();
}

struct Collection {
    Collection() {
        const QJsonObject library = readObject(QStringLiteral(":/data/books.json"));
        const QJsonObject data = readObject(QStringLiteral(":/data/sayings.json"));
        const QJsonObject authors = data.value(QStringLiteral("authors")).toObject();
        QHash<QString, int> shelf;
        for (const QJsonValue &value : data.value(QStringLiteral("sayings")).toArray()) {
            const QString key = value[QStringLiteral("book")].toString();
            if (!shelf.contains(key)) {
                const QJsonObject book = library.value(key).toObject();
                const auto field = [&book](const char *name) { return book.value(QLatin1String(name)).toString(); };
                shelf.insert(key, books.size());
                books.append(QuotedBook{field("title"), field("author"), field("translation"), field("series"),
                                        field("published"), book.value(QStringLiteral("year")).toInt(),
                                        field("link")});
            }
            const QuotedBook &book = books.at(shelf.value(key));
            const QJsonObject author = authors.value(value[QStringLiteral("author")].toString()).toObject();

            Saying saying;
            saying.quote.id = value[QStringLiteral("id")].toInt();
            saying.quote.text = value[QStringLiteral("text")].toString();
            saying.quote.author = author.value(QStringLiteral("name")).toString();
            saying.quote.source = QStringLiteral("%1, %2, %3 (%4)")
                                      .arg(book.title, value[QStringLiteral("place")].toString(), book.translation,
                                           QString::number(book.year));
            saying.quote.iconKey = value[QStringLiteral("icon")].toString();
            saying.quote.link = value[QStringLiteral("link")].toString();
            saying.days = daysIn(value[QStringLiteral("days")]);
            saying.authorsDays = daysIn(author.value(QStringLiteral("days")));
            quotes.append(saying.quote);
            sayings.append(saying);
        }
    }

    QVector<QuotedBook> books;
    QVector<Saying> sayings;
    QVector<PatristicQuote> quotes;
};

const Collection &collection() {
    static const Collection loaded;
    return loaded;
}

// How near a saying is to a day, the nearest first: "Christ is born" on the
// Nativity itself comes before what is meant for the days after it too.
enum Nearness { ItsDay, ItsWeek, ItsAuthorsDay, ItsSeason, AnyDay, NotToday };

Nearness nearness(const Saying &saying, const LiturgicalDay &day) {
    Nearness nearest = saying.days.isEmpty() ? AnyDay : NotToday;
    for (const Days &days : saying.days) {
        if (!days.include(day))
            continue;
        if (days.kind == Days::Dates || days.kind == Days::FromPascha)
            nearest = qMin(nearest, days.first == days.last ? ItsDay : ItsWeek);
        else if (days.kind == Days::Lent)
            nearest = qMin(nearest, ItsSeason);
        else // too few speak of fasting to fill the other three fasts
            nearest = qMin(nearest, AnyDay);
    }
    if (nearest == ItsSeason || nearest == AnyDay) {
        for (const Days &days : saying.authorsDays) {
            if (days.include(day))
                return ItsAuthorsDay;
        }
    }
    return nearest;
}

// So many places in an order of their own: each comes once, and seldom next to
// its neighbour, which is often from the same book.
QVector<int> shuffled(int count, qint64 seed) {
    int step = qMax(1, qRound(count * 0.618));
    while (std::gcd(step, count) != 1)
        ++step;
    QVector<int> order;
    order.reserve(count);
    for (int i = 0; i < count; ++i)
        order.append(static_cast<int>((seed + qint64(i) * step) % count));
    return order;
}

// The place in the collection of each day's saying, from one Pascha to the
// day before the next. A feast's own take turns from year to year. Otherwise
// it is, of those nearest to the day, the one that has waited longest.
QVector<int> openingsFrom(int year, CalendarStyle style) {
    const QVector<Saying> &sayings = collection().sayings;
    const int count = sayings.size();
    const QDate pascha = Liturgical::orthodoxPascha(year);

    // The day each was last heard, counted from this Pascha. They start in an
    // order that differs from year to year, with those of the Lent just past
    // behind the rest: no others were heard in it, so none returns too soon.
    QVector<int> heard(count);
    int waiting = -2 * count;
    for (int place : shuffled(count, year)) {
        const QVector<Days> &days = sayings.at(place).days;
        const bool inLent = std::any_of(days.cbegin(), days.cend(), [](const Days &d) { return d.kind == Days::Lent; });
        heard[place] = inLent ? waiting + count : waiting;
        ++waiting;
    }

    QVector<int> openings(static_cast<int>(pascha.daysTo(Liturgical::orthodoxPascha(year + 1))));
    for (int today = 0; today < openings.size(); ++today) {
        const LiturgicalDay day = Liturgical::dayInfo(pascha.addDays(today), style);
        QVector<int> group;
        Nearness nearest = NotToday;
        for (int i = 0; i < count; ++i) {
            const Nearness near = nearness(sayings.at(i), day);
            // One heard a few days ago isn't heard again, even on a day of its
            // own. The days after a feast are more than its few sayings, so
            // those may come back sooner, with others in between.
            const int rest = near == ItsWeek ? 4 : near <= ItsAuthorsDay ? 14 : 0;
            if (near == NotToday || near > nearest || today - heard.at(i) < rest)
                continue;
            if (near < nearest)
                group.clear();
            nearest = near;
            group.append(i);
        }
        const int chosen = nearest == ItsDay
            ? group.at(year % group.size())
            : *std::min_element(group.cbegin(), group.cend(), [&](int a, int b) { return heard.at(a) < heard.at(b); });
        openings[today] = chosen;
        heard[chosen] = today;
    }
    return openings;
}

int openingOn(const LiturgicalDay &day, CalendarStyle style) {
    if (!day.date.isValid())
        return 0;
    const int year = day.pascha < 0 ? day.date.year() - 1 : day.date.year();
    // Days are read on another thread too, when files change.
    static QMutex mutex;
    static QHash<QPair<int, int>, QVector<int>> known;
    const QMutexLocker locker(&mutex);
    QVector<int> &openings = known[{year, static_cast<int>(style)}];
    if (openings.isEmpty())
        openings = openingsFrom(year, style);
    return openings.at(static_cast<int>(Liturgical::orthodoxPascha(year).daysTo(day.date)));
}

// A feast keeps its own icon, whatever is read beneath it.
PatristicQuote withIconOf(const LiturgicalDay &day, PatristicQuote quote) {
    if (!day.suggestedIconKey.isEmpty())
        quote.iconKey = day.suggestedIconKey;
    return quote;
}

} // namespace

namespace Sayings {

const QVector<PatristicQuote> &all() {
    return collection().quotes;
}

const QVector<QuotedBook> &books() {
    return collection().books;
}

PatristicQuote numbered(int id) {
    for (const PatristicQuote &quote : all()) {
        if (quote.id == id)
            return quote;
    }
    return {};
}

PatristicQuote forDay(const QDate &date, CalendarStyle style) {
    const LiturgicalDay day = Liturgical::dayInfo(date, style);
    return withIconOf(day, all().at(openingOn(day, style)));
}

QVector<PatristicQuote> roundFor(const QDate &date, CalendarStyle style, const QVector<PatristicQuote> &own) {
    const LiturgicalDay day = Liturgical::dayInfo(date, style);
    const int opening = openingOn(day, style);
    std::array<QVector<int>, NotToday> groups;
    for (int i = 0; i < all().size(); ++i) {
        const Nearness near = nearness(collection().sayings.at(i), day);
        if (near != NotToday && i != opening)
            groups[near].append(i);
    }

    const qint64 number = date.isValid() ? date.toJulianDay() : 0;
    QVector<PatristicQuote> round = {withIconOf(day, all().at(opening))};
    QVector<PatristicQuote> waiting;
    for (int place : shuffled(own.size(), number))
        waiting.append(withIconOf(day, own.at(place)));
    for (int near = ItsDay; near < NotToday; ++near) {
        const QVector<int> &group = groups[near];
        for (int place : shuffled(group.size(), number)) {
            round.append(withIconOf(day, all().at(group.at(place))));
            // The feast is heard out first. After that the user's own come
            // often enough to be met.
            if (near > ItsAuthorsDay && round.size() % 3 == 2 && !waiting.isEmpty())
                round.append(waiting.takeFirst());
        }
    }
    return round + waiting;
}

QString linkFor(int id, const QString &text) {
    for (const PatristicQuote &quote : all()) {
        if (quote.id == id && quote.text == text)
            return quote.link;
    }
    return {};
}

} // namespace Sayings
