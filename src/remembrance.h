#pragma once

#include "churchyear.h"
#include "liturgical.h"

#include <QCoreApplication>
#include <QDate>
#include <QList>
#include <QString>

struct MoveableDay;

// The day a name is kept, which comes round every year: a date in the Church's
// calendar, as St. Nicholas has December 6, or a day that moves, as Lazarus
// Saturday does.
class NameDay {
public:
    NameDay() = default;
    NameDay(int month, int day);

    // As it stands in the file: "12-06", or "Lazarus Saturday". Not valid when the
    // text is neither.
    static NameDay fromText(const QString &text);
    QString text() const;

    bool isValid() const { return m_month != 0 || m_moveable; }
    bool isMoveable() const { return m_moveable; }
    bool operator==(const NameDay &other) const {
        return m_month == other.m_month && m_day == other.m_day && m_moveable == other.m_moveable;
    }

    // When it is kept next, from this date on, by the civil calendar.
    QDate next(const QDate &from, CalendarStyle style) const;

    // In the desktop's language: "December 6", "Lazarus Saturday".
    QString inWords() const;
    // Whose day it is, for somebody of this name: the first saint who has it too,
    // however it is spelled, or the feast the name is from, as Stavros is from the
    // Holy Cross. For a name with no part in that day, its feast and first saint.
    // Empty when the day says it all, or the calendar doesn't have the saint.
    QString whose(const QString &name) const;

private:
    QDate in(int year, CalendarStyle style) const;

    int m_month = 0;
    int m_day = 0;
    const MoveableDay *m_moveable = nullptr;
};

namespace Remembrance {

// A day on which the departed are remembered by name: the third, the ninth and the
// fortieth, counting the day of death as the first, and then every year.
struct Memorial {
    Q_DECLARE_TR_FUNCTIONS(Memorial)

public:
    QDate date;
    int day = 0;   // 3, 9 or 40, or 0 for
    int years = 0; // so many years

    QString inWords() const; // "40th day", "2 years"
};

// Those that come from this date on, the next whole year being the last.
QList<Memorial> memorials(const QDate &reposed, const QDate &from);

// The Saturdays on which all the departed are remembered: before Meatfare Sunday
// and before Pentecost, and in the Greek Archdiocese before Forgiveness Sunday and
// on the first of Lent too.
bool isSaturdayOfSouls(const LiturgicalDay &day, Archdiocese archdiocese);
QDate nextSaturdayOfSouls(const QDate &from, Archdiocese archdiocese);

// No memorial service is held from Pascha to Thomas Sunday, nor on Palm Sunday or
// another feast of the Lord or of the Theotokos. In the Greek Archdiocese there is
// none from Lazarus Saturday on.
bool hasMemorialServices(const LiturgicalDay &day, Archdiocese archdiocese);

// A day a name may be kept on, and whose day it is.
struct Suggestion {
    NameDay day;
    QString whose;
};

// The days for somebody of this name, the usual one first, six at most. A name no
// saint bears has none.
QList<Suggestion> nameDays(const QString &name);
// The days that answer to what is typed: a date, or the beginnings of a saint's or
// a day's names. Before anything is typed, those of the name itself, or the Sunday
// of All Saints for one no saint bears.
QList<Suggestion> matching(const QString &typed, const QString &name);

} // namespace Remembrance
