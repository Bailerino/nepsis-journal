#pragma once

#include "churchyear.h"
#include "liturgical.h"

#include <QDate>
#include <QJsonObject>
#include <QString>
#include <QStringList>

// `nepsis today`: the day of the Church's year in a terminal or, with --json,
// for another program, such as the widget on the bar. It opens no window. Of
// the user's files it reads only the settings, for whose calendar they keep:
// never the journal, nor whom they pray for.
class Today {
public:
    // The command, which prints and is done. Takes the whole command line, and
    // the folder of the journal's days. Returns what the program ends with.
    static int run(const QStringList &arguments, const QString &journal);

    // In the desktop's language, but for the date:
    //   date         2026-12-23
    //   churchDate   its date on the Old Calendar, for who keeps it
    //   season       the season, the feast nearby and the tone
    //   feasts       what the day keeps, the leading feast first
    //   title        what it is named for: a feast, a Sunday, or a saint
    //   others       its other names
    //   isFast       not there in the years whose fasts aren't known
    //   fast         "Strict fast", or empty when nobody would expect one
    //   allowance    what may be eaten on a fast
    //   reason       why there is a fast, or none
    //   readings     the passages read
    static QJsonObject json(const QDate &date, CalendarStyle style, Archdiocese archdiocese);
    static QString text(const QDate &date, CalendarStyle style, Archdiocese archdiocese);
};
