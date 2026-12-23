#include "memories.h"

namespace {

// Both days' place in the Church's year, or nothing when they had different ones.
QString sharedPlace(const LiturgicalDay &today, const LiturgicalDay &then) {
    // From the Sunday of the Publican to All Saints the days go by Pascha. The
    // other feasts keep their dates, or the Sundays nearest to them.
    const bool byPascha = today.pascha == then.pascha && today.pascha >= -70 && today.pascha <= 56;
    const bool byDate = today.month == then.month && today.day == then.day;
    const bool sundays = today.date.dayOfWeek() == Qt::Sunday && then.date.dayOfWeek() == Qt::Sunday;
    if (!byPascha && !byDate && !sundays)
        return {};
    const QStringList kept = then.feastNames();
    for (const QString &feast : today.feastNames()) {
        if (kept.contains(feast))
            return feast;
    }
    return byPascha ? today.seasonName() : QString();
}

} // namespace

QString Memories::sinceThen(const QDate &today, const QDate &then) {
    for (const int months : {1, 3}) {
        if (today.addMonths(-months) == then)
            return tr("%Ln months ago", "", months);
    }
    const int years = today.year() - then.year();
    return years > 0 && today.addYears(-years) == then ? tr("%Ln years ago", "", years) : QString();
}

QList<Memories::Memory> Memories::on(const QDate &today, QSpan<const JournalEntry> days, CalendarStyle style) {
    const LiturgicalDay now = Liturgical::dayInfo(today, style);
    QList<Memory> inChurchYear, byDate;
    for (const JournalEntry &day : days) {
        if (day.date >= today)
            continue;
        if (const QString place = sharedPlace(now, Liturgical::dayInfo(day.date, style)); !place.isEmpty())
            inChurchYear << Memory{day, place, true};
        else if (const QString ago = sinceThen(today, day.date); !ago.isEmpty())
            byDate << Memory{day, ago, false};
    }
    return inChurchYear + byDate;
}
