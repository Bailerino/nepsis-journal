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

CalendarDate fixedDateForStyle(const QDate &date, CalendarStyle style) {
    if (style == CalendarStyle::OldCalendar)
        return toJulianCalendar(date);
    return {date.year(), date.month(), date.day()};
}

} // namespace

QString LiturgicalDay::summaryLine() const {
    QStringList parts;
    if (!feastName.isEmpty())
        parts << feastName;
    else if (!seasonName.isEmpty())
        parts << seasonName;

    if (!fastingLabel.isEmpty())
        parts << fastingLabel;
    return parts.join(QStringLiteral("  ·  "));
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

    const QDate pascha = orthodoxPascha(date.year());
    const qint64 delta = pascha.daysTo(date);
    const int dow = date.dayOfWeek(); // 1=Mon .. 7=Sun
    const bool isWeekend = (dow == 6 || dow == 7);
    const bool isWedOrFri = (dow == 3 || dow == 5);

    const CalendarDate fixed = fixedDateForStyle(date, style);
    const int fMonth = fixed.month;
    const int fDay = fixed.day;

    // 1. Fixed feasts & icon pairings.
    if (fMonth == 1 && fDay == 6) {
        info.feastName = QStringLiteral("Theophany of the Lord");
        info.isGreatFeast = true;
        info.suggestedIconKey = QStringLiteral("pantocrator");
    } else if (fMonth == 2 && fDay == 2) {
        info.feastName = QStringLiteral("Presentation of the Lord");
        info.isGreatFeast = true;
        info.suggestedIconKey = QStringLiteral("vladimirskaya");
    } else if (fMonth == 3 && fDay == 25) {
        info.feastName = QStringLiteral("Annunciation of the Theotokos");
        info.isGreatFeast = true;
        info.suggestedIconKey = QStringLiteral("vladimirskaya");
    } else if (fMonth == 6 && fDay == 29) {
        info.feastName = QStringLiteral("Sts. Peter & Paul");
        info.suggestedIconKey = QStringLiteral("pantocrator");
    } else if (fMonth == 8 && fDay == 6) {
        info.feastName = QStringLiteral("Transfiguration of the Lord");
        info.isGreatFeast = true;
        info.suggestedIconKey = QStringLiteral("pantocrator");
    } else if (fMonth == 8 && fDay == 15) {
        info.feastName = QStringLiteral("Dormition of the Theotokos");
        info.isGreatFeast = true;
        info.suggestedIconKey = QStringLiteral("vladimirskaya");
    } else if (fMonth == 8 && fDay == 29) {
        info.feastName = QStringLiteral("Beheading of St. John the Baptist");
        info.suggestedIconKey = QStringLiteral("pantocrator");
    } else if (fMonth == 9 && fDay == 8) {
        info.feastName = QStringLiteral("Nativity of the Theotokos");
        info.isGreatFeast = true;
        info.suggestedIconKey = QStringLiteral("vladimirskaya");
    } else if (fMonth == 9 && fDay == 14) {
        info.feastName = QStringLiteral("Exaltation of the Holy Cross");
        info.isGreatFeast = true;
        info.suggestedIconKey = QStringLiteral("pantocrator");
    } else if (fMonth == 11 && fDay == 21) {
        info.feastName = QStringLiteral("Entry of the Theotokos");
        info.isGreatFeast = true;
        info.suggestedIconKey = QStringLiteral("vladimirskaya");
    } else if (fMonth == 12 && fDay == 25) {
        info.feastName = QStringLiteral("Nativity of Christ");
        info.isGreatFeast = true;
        info.suggestedIconKey = QStringLiteral("vladimirskaya");
    }

    // 2. Moveable seasons & feasts (takes precedence for Pascha / Holy Week / Pentecost).
    bool inFastFreeWeek = false;
    bool inGreatLent = false;
    bool inHolyWeek = false;
    bool inApostlesFast = false;
    bool inDormitionFast = false;
    bool inNativityFast = false;
    bool inCheesefare = false;

    if (delta >= -70 && delta <= -64) {
        info.seasonName = QStringLiteral("Triodion");
        inFastFreeWeek = true;
    } else if (delta >= -63 && delta <= -57) {
        info.seasonName = QStringLiteral("Triodion");
    } else if (delta >= -56 && delta <= -49) {
        info.seasonName = QStringLiteral("Cheesefare Week");
        inCheesefare = true;
        if (delta == -49)
            info.feastName = QStringLiteral("Forgiveness Sunday");
    } else if (delta >= -48 && delta <= -9) {
        const int week = static_cast<int>((delta + 48) / 7) + 1;
        info.seasonName = QStringLiteral("Great Lent · Week %1").arg(week);
        inGreatLent = true;
        if (delta == -42 && info.feastName.isEmpty()) {
            info.feastName = QStringLiteral("Sunday of Orthodoxy");
            info.suggestedIconKey = QStringLiteral("pantocrator");
        } else if (delta == -35 && info.feastName.isEmpty()) {
            info.feastName = QStringLiteral("Sunday of St. Gregory Palamas");
            info.suggestedIconKey = QStringLiteral("palamas");
        } else if (delta == -28 && info.feastName.isEmpty()) {
            info.feastName = QStringLiteral("Sunday of the Holy Cross");
            info.suggestedIconKey = QStringLiteral("pantocrator");
        } else if (delta == -21 && info.feastName.isEmpty()) {
            info.feastName = QStringLiteral("Sunday of St. John Climacus");
            info.suggestedIconKey = QStringLiteral("ladder");
        } else if (delta == -14 && info.feastName.isEmpty()) {
            info.feastName = QStringLiteral("Sunday of St. Mary of Egypt");
            info.suggestedIconKey = QStringLiteral("climacus");
        }
    } else if (delta == -8) {
        info.seasonName = QStringLiteral("Great Lent");
        info.feastName = QStringLiteral("Lazarus Saturday");
        inGreatLent = true;
    } else if (delta == -7) {
        info.seasonName = QStringLiteral("Great Lent");
        info.feastName = QStringLiteral("Palm Sunday");
        info.isGreatFeast = true;
        info.suggestedIconKey = QStringLiteral("pantocrator");
        inGreatLent = true;
    } else if (delta >= -6 && delta <= -1) {
        info.seasonName = QStringLiteral("Holy Week");
        inHolyWeek = true;
        if (delta == -2)
            info.feastName = QStringLiteral("Great & Holy Friday");
        else if (delta == -1)
            info.feastName = QStringLiteral("Great & Holy Saturday");
        info.suggestedIconKey = QStringLiteral("pantocrator");
    } else if (delta == 0) {
        info.seasonName = QStringLiteral("Pascha");
        info.feastName = QStringLiteral("Holy Pascha");
        info.isGreatFeast = true;
        info.suggestedIconKey = QStringLiteral("pantocrator");
        inFastFreeWeek = true;
    } else if (delta >= 1 && delta <= 6) {
        info.seasonName = QStringLiteral("Bright Week");
        inFastFreeWeek = true;
        info.suggestedIconKey = QStringLiteral("pantocrator");
    } else if (delta >= 7 && delta <= 48) {
        info.seasonName = QStringLiteral("Paschaltide");
        if (delta == 39) {
            info.feastName = QStringLiteral("Ascension of the Lord");
            info.isGreatFeast = true;
            info.suggestedIconKey = QStringLiteral("pantocrator");
        }
    } else if (delta == 49) {
        info.seasonName = QStringLiteral("Pentecost");
        info.feastName = QStringLiteral("Holy Pentecost");
        info.isGreatFeast = true;
        info.suggestedIconKey = QStringLiteral("trinity");
        inFastFreeWeek = true;
    } else if (delta >= 50 && delta <= 55) {
        info.seasonName = QStringLiteral("Trinity Week");
        inFastFreeWeek = true;
        info.suggestedIconKey = QStringLiteral("trinity");
    } else if (delta == 56) {
        info.seasonName = QStringLiteral("All Saints");
        if (info.feastName.isEmpty())
            info.feastName = QStringLiteral("Sunday of All Saints");
    }

    // Fixed fasting & festive seasons.
    const bool inChristmastide = (fMonth == 12 && fDay >= 25) || (fMonth == 1 && fDay <= 4);
    if (inChristmastide) {
        if (info.seasonName.isEmpty())
            info.seasonName = QStringLiteral("Christmastide");
        inFastFreeWeek = true;
    }

    if (delta >= 57 && (fMonth < 6 || (fMonth == 6 && fDay <= 28))) {
        info.seasonName = QStringLiteral("Apostles' Fast");
        inApostlesFast = true;
    } else if (fMonth == 8 && fDay >= 1 && fDay <= 14) {
        info.seasonName = QStringLiteral("Dormition Fast");
        inDormitionFast = true;
    } else if ((fMonth == 11 && fDay >= 15) || (fMonth == 12 && fDay <= 24)) {
        info.seasonName = QStringLiteral("Nativity Fast");
        inNativityFast = true;
    }

    // 3. Fasting discipline.
    const bool strictFixedDay = (fMonth == 1 && fDay == 5)
                             || (fMonth == 8 && fDay == 29)
                             || (fMonth == 9 && fDay == 14);
    const bool fishFeastInFast = (fMonth == 3 && fDay == 25)
                              || (delta == -7)
                              || (fMonth == 8 && fDay == 6)
                              || (fMonth == 11 && fDay == 21);

    if (inFastFreeWeek) {
        info.fastingLevel = QStringLiteral("fast_free");
        info.fastingLabel = QStringLiteral("Fast-Free");
        info.isFastDay = false;
    } else if (inHolyWeek) {
        info.fastingLevel = QStringLiteral("strict");
        info.fastingLabel = QStringLiteral("Strict Fast");
        info.isFastDay = true;
    } else if (strictFixedDay) {
        info.fastingLevel = QStringLiteral("strict");
        info.fastingLabel = QStringLiteral("Strict Fast");
        info.isFastDay = true;
    } else if (fishFeastInFast && (inGreatLent || inDormitionFast || inNativityFast || isWedOrFri)) {
        info.fastingLevel = QStringLiteral("fish");
        info.fastingLabel = QStringLiteral("Fish, Wine & Oil");
        info.isFastDay = true;
    } else if (inGreatLent) {
        if (isWeekend) {
            info.fastingLevel = QStringLiteral("wine_oil");
            info.fastingLabel = QStringLiteral("Wine & Oil");
        } else {
            info.fastingLevel = QStringLiteral("strict");
            info.fastingLabel = QStringLiteral("Strict Fast");
        }
        info.isFastDay = true;
    } else if (inDormitionFast) {
        if (isWeekend) {
            info.fastingLevel = QStringLiteral("wine_oil");
            info.fastingLabel = QStringLiteral("Wine & Oil");
        } else {
            info.fastingLevel = QStringLiteral("strict");
            info.fastingLabel = QStringLiteral("Strict Fast");
        }
        info.isFastDay = true;
    } else if (inNativityFast) {
        const bool strictEve = (fMonth == 12 && fDay >= 20);
        if (strictEve && !isWeekend) {
            info.fastingLevel = QStringLiteral("strict");
            info.fastingLabel = QStringLiteral("Strict Fast");
        } else if (isWeekend && !strictEve) {
            info.fastingLevel = QStringLiteral("fish");
            info.fastingLabel = QStringLiteral("Fish, Wine & Oil");
        } else if (isWeekend) {
            info.fastingLevel = QStringLiteral("wine_oil");
            info.fastingLabel = QStringLiteral("Wine & Oil");
        } else {
            info.fastingLevel = QStringLiteral("strict");
            info.fastingLabel = QStringLiteral("Fast Day");
        }
        info.isFastDay = true;
    } else if (inApostlesFast) {
        if (isWeekend) {
            info.fastingLevel = QStringLiteral("fish");
            info.fastingLabel = QStringLiteral("Fish, Wine & Oil");
        } else if (isWedOrFri) {
            info.fastingLevel = QStringLiteral("strict");
            info.fastingLabel = QStringLiteral("Strict Fast");
        } else {
            info.fastingLevel = QStringLiteral("wine_oil");
            info.fastingLabel = QStringLiteral("Fast Day");
        }
        info.isFastDay = true;
    } else if (inCheesefare) {
        info.fastingLevel = QStringLiteral("wine_oil");
        info.fastingLabel = QStringLiteral("Dairy Allowed");
        info.isFastDay = true;
    } else if (isWedOrFri) {
        if (delta >= 7 && delta <= 48) {
            info.fastingLevel = QStringLiteral("wine_oil");
            info.fastingLabel = QStringLiteral("Fast · Wine & Oil");
        } else {
            info.fastingLevel = QStringLiteral("strict");
            info.fastingLabel = QStringLiteral("Fast Day");
        }
        info.isFastDay = true;
    } else {
        info.fastingLevel = QStringLiteral("none");
        info.fastingLabel.clear();
        info.isFastDay = false;
    }

    return info;
}

} // namespace Liturgical
