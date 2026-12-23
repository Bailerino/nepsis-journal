#pragma once

#include "liturgical.h"

#include <QDate>
#include <QString>
#include <QVector>

struct PatristicQuote {
    int id = 0;
    QString text;
    QString author;
    QString source;
    QString iconKey;
    QString link; // the page it stands on, for the app's own
};

// A book the sayings are taken from.
struct QuotedBook {
    QString title;
    QString author; // empty when the title says enough
    QString translation;
    QString series;
    QString published;
    int year = 0;
    QString link;
};

// The sayings that come with the app. Each stands word for word in the book it
// names: tools/check-texts.py has looked it up on its page.
namespace Sayings {

const QVector<PatristicQuote> &all();
// In the order the sayings come to them.
const QVector<QuotedBook> &books();

// The saying a day opens with: one of its feast's or its saint's own when
// there is one, or else one for the season, or for any day. The same day in
// the same calendar always opens with the same one.
PatristicQuote forDay(const QDate &date, CalendarStyle style = CalendarStyle::RevisedJulian);

// Every saying that fits the day, the one above first and then the nearest to
// it, with the user's own among them.
QVector<PatristicQuote> roundFor(const QDate &date, CalendarStyle style = CalendarStyle::RevisedJulian,
                                 const QVector<PatristicQuote> &own = {});

// The saying with this number, or an empty one.
PatristicQuote numbered(int id);

// The page a day's saying stands on. Empty unless it is one of the app's.
QString linkFor(int id, const QString &text);

} // namespace Sayings
