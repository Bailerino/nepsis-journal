#include "liturgical.h"

namespace {

struct CalendarDate {
    int year = 0;
    int month = 0;
    int day = 0;
};

// Exact conversion from astronomical Julian Day Number to the Julian calendar.
CalendarDate toJulianCalendar(const QDate &gregorian) {
    const qint64 jdn = gregorian.toJulianDay();
    const qint64 c = jdn + 32082;
    const qint64 d = (4 * c + 3) / 1461;
    const qint64 e = c - (1461 * d) / 4;
    const qint64 m = (5 * e + 2) / 153;
    CalendarDate out;
    out.day = static_cast<int>(e - (153 * m + 2) / 5 + 1);
    out.month = static_cast<int>(m + 3 - 12 * (m / 10));
    out.year = static_cast<int>(d - 4800 + (m / 10));
    return out;
}

// The names are marked for the catalogs here and translated when shown.
struct FixedFeast {
    int month;
    int day;
    const char *name;
    const char *icon;
    bool great;
};

const FixedFeast fixedFeasts[] = {
    {1, 1, QT_TR_NOOP("Circumcision of the Lord"), "", false},
    {1, 5, QT_TR_NOOP("Eve of Theophany"), "", false},
    {1, 6, QT_TR_NOOP("Theophany of the Lord"), "pantocrator", true},
    {2, 2, QT_TR_NOOP("Presentation of the Lord"), "vladimirskaya", true},
    {3, 25, QT_TR_NOOP("Annunciation of the Theotokos"), "vladimirskaya", true},
    {6, 29, QT_TR_NOOP("Sts. Peter & Paul"), "pantocrator", false},
    {8, 6, QT_TR_NOOP("Transfiguration of the Lord"), "pantocrator", true},
    {8, 15, QT_TR_NOOP("Dormition of the Theotokos"), "vladimirskaya", true},
    {8, 29, QT_TR_NOOP("Beheading of St. John the Baptist"), "pantocrator", false},
    {9, 8, QT_TR_NOOP("Nativity of the Theotokos"), "vladimirskaya", true},
    {9, 14, QT_TR_NOOP("Exaltation of the Holy Cross"), "pantocrator", true},
    {11, 21, QT_TR_NOOP("Entry of the Theotokos"), "vladimirskaya", true},
    {12, 24, QT_TR_NOOP("Eve of the Nativity"), "", false},
    {12, 25, QT_TR_NOOP("Nativity of Christ"), "vladimirskaya", true},
};

struct PaschalFeast {
    int pascha;
    const char *name;
    const char *icon;
    bool great;
    bool leads; // named before a fixed feast that falls on the same day
};

const PaschalFeast paschalFeasts[] = {
    {-70, QT_TR_NOOP("Sunday of the Publican & the Pharisee"), "", false, false},
    {-63, QT_TR_NOOP("Sunday of the Prodigal Son"), "", false, false},
    {-56, QT_TR_NOOP("Judgment Sunday (Meatfare)"), "", false, false},
    {-49, QT_TR_NOOP("Forgiveness Sunday (Cheesefare)"), "", false, true},
    {-42, QT_TR_NOOP("Sunday of Orthodoxy"), "pantocrator", false, false},
    {-35, QT_TR_NOOP("Sunday of St. Gregory Palamas"), "palamas", false, false},
    {-28, QT_TR_NOOP("Sunday of the Holy Cross"), "pantocrator", false, false},
    {-21, QT_TR_NOOP("Sunday of St. John Climacus"), "ladder", false, false},
    {-14, QT_TR_NOOP("Sunday of St. Mary of Egypt"), "climacus", false, false},
    {-8, QT_TR_NOOP("Lazarus Saturday"), "", false, true},
    {-7, QT_TR_NOOP("Palm Sunday"), "pantocrator", true, true},
    {-6, QT_TR_NOOP("Great & Holy Monday"), "pantocrator", false, true},
    {-5, QT_TR_NOOP("Great & Holy Tuesday"), "pantocrator", false, true},
    {-4, QT_TR_NOOP("Great & Holy Wednesday"), "pantocrator", false, true},
    {-3, QT_TR_NOOP("Great & Holy Thursday"), "pantocrator", false, true},
    {-2, QT_TR_NOOP("Great & Holy Friday"), "pantocrator", false, true},
    {-1, QT_TR_NOOP("Great & Holy Saturday"), "pantocrator", false, true},
    {0, QT_TR_NOOP("Holy Pascha"), "pantocrator", true, true},
    {7, QT_TR_NOOP("Thomas Sunday"), "", false, false},
    {14, QT_TR_NOOP("Sunday of the Myrrhbearers"), "", false, false},
    {21, QT_TR_NOOP("Sunday of the Paralytic"), "", false, false},
    {24, QT_TR_NOOP("Mid-Pentecost"), "", false, false},
    {28, QT_TR_NOOP("Sunday of the Samaritan Woman"), "", false, false},
    {35, QT_TR_NOOP("Sunday of the Blind Man"), "", false, false},
    {39, QT_TR_NOOP("Ascension of the Lord"), "pantocrator", true, true},
    {42, QT_TR_NOOP("Sunday of the Fathers of the First Council"), "", false, false},
    {49, QT_TR_NOOP("Holy Pentecost"), "trinity", true, true},
    {56, QT_TR_NOOP("Sunday of All Saints"), "", false, false},
};

Season seasonOf(int pascha, int month, int day) {
    const auto within = [&](int m1, int d1, int m2, int d2) {
        const int at = month * 100 + day;
        return at >= m1 * 100 + d1 && at <= m2 * 100 + d2;
    };
    if (within(8, 1, 8, 14))
        return Season::DormitionFast;
    if (within(11, 15, 12, 24))
        return Season::NativityFast;
    if (within(12, 25, 12, 31) || within(1, 1, 1, 4))
        return Season::Christmastide;
    // When Pascha is late the Apostles' Fast is over before it can begin.
    if (pascha >= 57 && within(1, 1, 6, 28))
        return Season::ApostlesFast;
    if (pascha < -70 || pascha > 55)
        return Season::None;
    if (pascha <= -56)
        return Season::Triodion;
    if (pascha <= -49)
        return Season::CheesefareWeek;
    if (pascha <= -7)
        return Season::GreatLent;
    if (pascha <= -1)
        return Season::HolyWeek;
    if (pascha <= 6)
        return Season::BrightWeek;
    return pascha <= 49 ? Season::Paschaltide : Season::TrinityWeek;
}

} // namespace

QStringList LiturgicalDay::feastNames() const {
    QStringList names;
    for (const char *feast : feasts)
        names << QCoreApplication::translate("LiturgicalDay", feast);
    return names;
}

QString LiturgicalDay::seasonName() const {
    switch (season) {
    case Season::None:
        return {};
    case Season::Triodion:
        return tr("Triodion");
    case Season::CheesefareWeek:
        return tr("Cheesefare Week");
    case Season::GreatLent:
        // Its weeks end with Lazarus Saturday, though the fast goes on.
        return pascha < -8 ? tr("Great Lent · Week %1").arg((pascha + 48) / 7 + 1) : tr("Great Lent");
    case Season::HolyWeek:
        return tr("Holy Week");
    case Season::BrightWeek:
        return tr("Bright Week");
    case Season::Paschaltide:
        return tr("Paschaltide");
    case Season::TrinityWeek:
        return tr("Trinity Week");
    case Season::ApostlesFast:
        return tr("Apostles' Fast");
    case Season::DormitionFast:
        return tr("Dormition Fast");
    case Season::NativityFast:
        return tr("Nativity Fast");
    case Season::Christmastide:
        return tr("Christmastide");
    }
    return {};
}

namespace Liturgical {

QDate orthodoxPascha(int year) {
    // Meeus Julian Easter algorithm, converted to Gregorian.
    const int a = year % 4;
    const int b = year % 7;
    const int c = year % 19;
    const int d = (19 * c + 15) % 30;
    const int e = (2 * a + 4 * b - d + 34) % 7;
    const int month = (d + e + 114) / 31; // 3 = March, 4 = April
    const int day = ((d + e + 114) % 31) + 1;

    const int julianToGregorian = (year / 100) - (year / 400) - 2;
    return QDate(year, month, day).addDays(julianToGregorian);
}

QString calendarStyleKey(CalendarStyle style) {
    return style == CalendarStyle::OldCalendar
        ? QStringLiteral("julian")
        : QStringLiteral("revised_julian");
}

CalendarStyle calendarStyleFromKey(const QString &key) {
    return key == QStringLiteral("julian")
        ? CalendarStyle::OldCalendar
        : CalendarStyle::RevisedJulian;
}

LiturgicalDay dayInfo(const QDate &date, CalendarStyle style) {
    LiturgicalDay info;
    if (!date.isValid())
        return info;

    const CalendarDate fixed = style == CalendarStyle::OldCalendar
        ? toJulianCalendar(date)
        : CalendarDate{date.year(), date.month(), date.day()};
    info.date = date;
    info.month = fixed.month;
    info.day = fixed.day;
    info.pascha = static_cast<int>(orthodoxPascha(date.year()).daysTo(date));
    info.season = seasonOf(info.pascha, info.month, info.day);
    // Weeks lived under one feast keep its icon.
    if (info.season == Season::BrightWeek)
        info.suggestedIconKey = QStringLiteral("pantocrator");
    else if (info.season == Season::TrinityWeek)
        info.suggestedIconKey = QStringLiteral("trinity");

    const auto keep = [&info](const auto &feast, bool leads) {
        info.feasts.insert(leads ? info.feasts.cbegin() : info.feasts.cend(), feast.name);
        info.isGreatFeast |= feast.great;
        if (*feast.icon && leads)
            info.suggestedIconKey = QString::fromLatin1(feast.icon);
    };
    for (const FixedFeast &feast : fixedFeasts) {
        if (feast.month == info.month && feast.day == info.day)
            keep(feast, true);
    }
    for (const PaschalFeast &feast : paschalFeasts) {
        if (feast.pascha == info.pascha)
            keep(feast, feast.leads || info.feasts.isEmpty());
    }
    return info;
}

} // namespace Liturgical
