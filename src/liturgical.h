#pragma once

#include <QDate>
#include <QString>

enum class CalendarStyle {
    RevisedJulian,
    OldCalendar,
};

struct LiturgicalDay {
    QString seasonName;
    QString feastName;
    QString fastingLevel;   // "fast_free", "none", "wine_oil", "fish", "strict"
    QString fastingLabel;
    QString suggestedIconKey;
    bool isFastDay = false;
    bool isGreatFeast = false;

    QString summaryLine() const;
};

namespace Liturgical {

QDate orthodoxPascha(int year);
QString calendarStyleKey(CalendarStyle style);
CalendarStyle calendarStyleFromKey(const QString &key);
LiturgicalDay dayInfo(const QDate &date, CalendarStyle style = CalendarStyle::RevisedJulian);

} // namespace Liturgical
