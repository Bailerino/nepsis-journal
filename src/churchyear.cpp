#include "churchyear.h"

#include <QByteArray>
#include <QFile>

#include <array>

namespace {

constexpr int firstYear = 2000;
constexpr int lastYear = 2099;
constexpr int monthsOfOneCalendar = (lastYear - firstYear + 1) * 12;

bool isCovered(const QDate &date) {
    return date.isValid() && date.year() >= firstYear && date.year() <= lastYear;
}

int monthIndex(bool old, int year, int month) {
    return (old ? monthsOfOneCalendar : 0) + (year - firstYear) * 12 + month - 1;
}

// The table's text, the readings by their numbers, and each month's line. The
// lines are read as they are asked for: a word for each day.
struct Table {
    Table() {
        QFile file(QStringLiteral(":/data/church-year.txt"));
        if (!file.open(QIODevice::ReadOnly))
            qFatal("The table of the Church's year is missing from the program");
        text = file.readAll();
        for (QByteArrayView rest(text); !rest.isEmpty();) {
            const qsizetype end = rest.indexOf('\n');
            const QByteArrayView line = end < 0 ? rest : rest.first(end);
            rest = end < 0 ? QByteArrayView() : rest.sliced(end + 1);
            // "new 2026-12 F272,641 S273,642 …"
            const bool old = line.startsWith("old ");
            if (old || line.startsWith("new ")) {
                months[monthIndex(old, line.sliced(4, 4).toInt(), line.sliced(9, 2).toInt())] = line.sliced(12);
            } else if (!line.isEmpty() && line[0] >= '1' && line[0] <= '9') {
                // "272 E 1Tim 5:11-21". They are numbered from 1 without a gap.
                const qsizetype space = line.indexOf(' ');
                const char kind = line[space + 1];
                readings << Reading{kind == 'E' ? Reading::Epistle : kind == 'G' ? Reading::Gospel : Reading::OldTestament,
                                    line.sliced(space + 3)};
            }
        }
    }

    QByteArrayView day(const QDate &date, CalendarStyle style) const {
        QByteArrayView words = months[monthIndex(style == CalendarStyle::OldCalendar, date.year(), date.month())];
        for (int skipped = 1; skipped < date.day(); ++skipped)
            words = words.sliced(words.indexOf(' ') + 1);
        const qsizetype end = words.indexOf(' ');
        return end < 0 ? words : words.first(end);
    }

    QByteArray text;
    QList<Reading> readings;
    std::array<QByteArrayView, 2 * monthsOfOneCalendar> months;
};

const Table &table() {
    static const Table loaded;
    return loaded;
}

Fast fastFor(char letter) {
    switch (letter) {
    case 'D':
        return Fast::Dairy;
    case 'F':
        return Fast::Fish;
    case 'W':
        return Fast::WineAndOil;
    case 'V':
        return Fast::Wine;
    case 'S':
        return Fast::Strict;
    default:
        return Fast::None;
    }
}

bool isWednesdayOrFriday(const QDate &date) {
    return date.dayOfWeek() == Qt::Wednesday || date.dayOfWeek() == Qt::Friday;
}

// Where the Antiochian Archdiocese's own calendar departs from the Greek one
// that the table holds, as published from 2023 to 2026.
Fast antiochian(Fast greek, const LiturgicalDay &day) {
    if ((day.pascha == -3 && greek == Fast::WineAndOil) || (day.pascha == -1 && greek == Fast::Strict))
        return Fast::Wine; // Holy Thursday and Holy Saturday
    if (greek == Fast::None || !isWednesdayOrFriday(day.date))
        return greek;
    if (day.pascha > 7 && day.pascha < 39)
        return Fast::None; // until Ascension
    if (day.pascha > 39 && day.pascha < 49)
        return Fast::Strict; // and from then to Pentecost
    // Dates on which two of its years agree. One year alone proves little: its
    // calendar gives the same day a different fast from year to year.
    struct Date {
        int month;
        int day;
        Fast fast;
    };
    static const Date dates[] = {
        {6, 30, Fast::Strict},     {7, 2, Fast::Strict},  {7, 5, Fast::WineAndOil},
        {9, 24, Fast::WineAndOil}, {10, 1, Fast::Strict}, {10, 6, Fast::Strict},
    };
    for (const Date &date : dates) {
        if (date.month == day.month && date.day == day.day)
            return date.fast;
    }
    return greek;
}

// The two readings that Antioch has changed every time, in what it published
// from 2018 to 2026. Each belongs to one day of the year. The other
// differences each came once, or were given up again.
Reading antiochian(Reading reading) {
    if (reading.passage == "Rom 2:10-16")
        // The second Sunday after Pentecost, on which it keeps all the saints
        // of Antioch, where the disciples were first called Christians.
        reading.passage = "Acts 11:19-30";
    else if (reading.passage == "1Tim 4:4-8")
        reading.passage = "1Tim 4:4-8, 16";
    return reading;
}

// Weeks in which Wednesday and Friday are like any other day.
bool isFreeWeek(const LiturgicalDay &day) {
    return day.season == Season::BrightWeek || day.season == Season::TrinityWeek
        || day.season == Season::Christmastide || (day.pascha > -70 && day.pascha < -63);
}

} // namespace

QString ChurchYear::archdioceseKey(Archdiocese archdiocese) {
    return archdiocese == Archdiocese::Greek ? QStringLiteral("greek") : QStringLiteral("antiochian");
}

Archdiocese ChurchYear::archdioceseFromKey(const QString &key) {
    return key == QStringLiteral("greek") ? Archdiocese::Greek : Archdiocese::Antiochian;
}

std::optional<Fast> ChurchYear::fast(const LiturgicalDay &day, CalendarStyle style, Archdiocese archdiocese) {
    if (!isCovered(day.date))
        return std::nullopt;
    const Fast greek = fastFor(table().day(day.date, style).at(0));
    return archdiocese == Archdiocese::Greek ? greek : antiochian(greek, day);
}

QList<Reading> ChurchYear::readings(const LiturgicalDay &day, CalendarStyle style, Archdiocese archdiocese) {
    QList<Reading> out;
    if (!isCovered(day.date))
        return out;
    QByteArrayView numbers = table().day(day.date, style).sliced(1);
    while (!numbers.isEmpty()) {
        const qsizetype comma = numbers.indexOf(',');
        const Reading reading = table().readings.at((comma < 0 ? numbers : numbers.first(comma)).toInt() - 1);
        numbers = comma < 0 ? QByteArrayView() : numbers.sliced(comma + 1);
        out << (archdiocese == Archdiocese::Antiochian ? antiochian(reading) : reading);
    }
    return out;
}

QString ChurchYear::label(const LiturgicalDay &day, Fast fast) {
    switch (fast) {
    case Fast::None:
        if (isWednesdayOrFriday(day.date) || (isFreeWeek(day) && day.date.dayOfWeek() != Qt::Sunday))
            return tr("No fast");
        return {};
    case Fast::Dairy:
        return tr("No meat");
    case Fast::Fish:
        return tr("Fish allowed");
    case Fast::WineAndOil:
        return tr("Wine and oil allowed");
    case Fast::Wine:
        return tr("Wine allowed");
    case Fast::Strict:
        return tr("Strict fast");
    }
    return {};
}

QString ChurchYear::allowance(Fast fast) {
    switch (fast) {
    case Fast::None:
        return tr("No fast.");
    case Fast::Dairy:
        return tr("Everything but meat is allowed.");
    case Fast::Fish:
        return tr("Fish, wine, and oil are allowed, but no meat, dairy, or eggs.");
    case Fast::WineAndOil:
        return tr("Wine and oil are allowed, but no meat, fish, dairy, or eggs.");
    case Fast::Wine:
        return tr("Wine is allowed, but no meat, fish, dairy, eggs, or oil.");
    case Fast::Strict:
        return tr("No meat, fish, dairy, eggs, wine, or oil.");
    }
    return {};
}

QString ChurchYear::reason(const LiturgicalDay &day, Fast fast) {
    if (fast == Fast::None) {
        if (day.season == Season::BrightWeek)
            return tr("Bright Week has no fasts.");
        if (day.season == Season::TrinityWeek)
            return tr("The week after Pentecost has no fasts.");
        if (day.season == Season::Christmastide)
            return tr("There are no fasts from the Nativity to the eve of Theophany.");
        if (isFreeWeek(day))
            return tr("The week after the Sunday of the Publican & the Pharisee has no fasts.");
        if (day.month == 1 && day.day == 6)
            return tr("The feast of Theophany is never a fast.");
        if (day.season == Season::Paschaltide && isWednesdayOrFriday(day.date))
            return tr("The Antiochian Archdiocese keeps no fasts from Pascha to Ascension.");
        return {};
    }
    switch (day.season) {
    case Season::GreatLent:
        return tr("Part of Great Lent.");
    case Season::HolyWeek:
        return tr("Part of Holy Week.");
    case Season::ApostlesFast:
        return tr("Part of the Apostles' Fast.");
    case Season::DormitionFast:
        return tr("Part of the Dormition Fast.");
    case Season::NativityFast:
        return tr("Part of the Nativity Fast.");
    case Season::CheesefareWeek:
        return tr("Meat is given up a week before the rest of the Lenten fast begins.");
    default:
        break;
    }
    if (day.month == 1 && day.day == 5)
        return tr("The eve of Theophany is a fast.");
    if (day.month == 8 && day.day == 29)
        return tr("The Beheading of St. John the Baptist is a fast, whatever the weekday.");
    if (day.month == 9 && day.day == 14)
        return tr("The Exaltation of the Holy Cross is a fast, whatever the weekday.");
    return tr("Wednesdays and Fridays are fasts through most of the year.");
}
