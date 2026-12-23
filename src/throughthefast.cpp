#include "throughthefast.h"

#include <QHash>

namespace {

// By the day as the data names it: "pascha-48", counted from Pascha, or "11-15"
// in the Church's calendar.
QHash<QString, Passage> readReadings() {
    QHash<QString, Passage> readings;
    const QJsonObject data = Library::dataFile(QStringLiteral("fasts.json"));
    for (auto day = data.begin(); day != data.end(); ++day) {
        Passage reading = Library::passage(day.value());
        reading.from = Library::book(day.value()[QStringLiteral("book")].toString()).author;
        readings.insert(day.key(), reading);
    }
    return readings;
}

} // namespace

namespace ThroughTheFast {

std::optional<Passage> reading(const LiturgicalDay &day) {
    static const QHash<QString, Passage> readings = readReadings();
    const QString name = day.pascha < 0 && day.pascha >= -48
        ? QStringLiteral("pascha%1").arg(day.pascha)
        : QStringLiteral("%1-%2").arg(day.month, 2, 10, QLatin1Char('0')).arg(day.day, 2, 10, QLatin1Char('0'));
    const auto found = readings.constFind(name);
    return found == readings.cend() ? std::nullopt : std::optional(*found);
}

int dayOfForty(const LiturgicalDay &day) {
    if (day.season == Season::NativityFast)
        return day.month == 11 ? day.day - 14 : day.day + 16;
    return day.pascha >= -48 && day.pascha <= -9 ? day.pascha + 49 : 0;
}

QStringList books() {
    QStringList books;
    for (const QJsonValue &reading : Library::dataFile(QStringLiteral("fasts.json"))) {
        if (const QString book = reading[QStringLiteral("book")].toString(); !books.contains(book))
            books << book;
    }
    return books;
}

} // namespace ThroughTheFast
