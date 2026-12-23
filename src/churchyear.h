#pragma once

#include "liturgical.h"

#include <QByteArrayView>
#include <QCoreApplication>
#include <QDate>
#include <QList>
#include <QString>

#include <optional>

// Whose fasts the app shows. Both archdioceses keep the same feasts, and fast
// differently on some days of the year.
enum class Archdiocese {
    Antiochian,
    Greek,
};

// What a day's fast leaves out, from nothing to the strictest.
enum class Fast {
    None,
    Dairy, // meat only, in the week before Lent
    Fish,
    WineAndOil,
    Wine,
    Strict,
};

// A passage appointed for a day, as the table cites it: Scripture has its words.
struct Reading {
    enum Kind {
        Epistle,
        Gospel,
        OldTestament,
    };
    Kind kind = Epistle;
    QByteArrayView passage;
};

// The Church's year as it is published. The fasts and readings follow more
// rules than belong in a journal, so they are looked up in a table made once,
// by tools/church-year/build.py, for the years 2000 to 2099.
class ChurchYear {
    Q_DECLARE_TR_FUNCTIONS(ChurchYear)

public:
    static QString archdioceseKey(Archdiocese archdiocese);
    static Archdiocese archdioceseFromKey(const QString &key);

    // Nothing outside the years the table covers.
    static std::optional<Fast> fast(const LiturgicalDay &day, CalendarStyle style, Archdiocese archdiocese);
    static QList<Reading> readings(const LiturgicalDay &day, CalendarStyle style, Archdiocese archdiocese);

    // "Wine and oil allowed". Empty on a day nobody would expect to be a fast.
    static QString label(const LiturgicalDay &day, Fast fast);
    // What may be eaten, in a sentence, and why.
    static QString allowance(Fast fast);
    static QString reason(const LiturgicalDay &day, Fast fast);
};
