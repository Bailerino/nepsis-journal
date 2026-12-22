#pragma once

#include <QCoreApplication>
#include <QDate>
#include <QString>
#include <QStringList>
#include <QVarLengthArray>

enum class CalendarStyle {
    RevisedJulian,
    OldCalendar,
};

enum class Season {
    None,
    Triodion,
    CheesefareWeek,
    GreatLent,
    HolyWeek,
    BrightWeek,
    Paschaltide,
    TrinityWeek,
    ApostlesFast,
    DormitionFast,
    NativityFast,
    Christmastide,
};

// A day's place in the Church's year. What it fasts from is in ChurchYear.
struct LiturgicalDay {
    Q_DECLARE_TR_FUNCTIONS(LiturgicalDay)

public:
    QDate date;
    int month = 0;  // its date in the Church's calendar, which the fixed feasts
    int day = 0;    // go by: thirteen days behind the civil one on the Old
    int pascha = 0; // days since this year's Pascha, negative before it
    Season season = Season::None;
    // The feasts it keeps, in English, the leading one first. Two can meet, as
    // when the Annunciation falls on a Sunday of Lent.
    QVarLengthArray<const char *, 2> feasts;
    QString suggestedIconKey;
    bool isGreatFeast = false;

    // In the desktop's language as it is now, so ask when showing them.
    QStringList feastNames() const;
    QString seasonName() const;
};

namespace Liturgical {

QDate orthodoxPascha(int year);
QString calendarStyleKey(CalendarStyle style);
CalendarStyle calendarStyleFromKey(const QString &key);
LiturgicalDay dayInfo(const QDate &date, CalendarStyle style = CalendarStyle::RevisedJulian);

} // namespace Liturgical
