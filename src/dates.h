#pragma once

#include <QDate>
#include <QString>
#include <optional>

// Dates as the desktop's language writes them, in its own order, with the parts
// that aren't wanted left out.
namespace Dates {

QString inFull(const QDate &date);                 // "Monday, December 21, 2026"
QString withoutWeekday(const QDate &date);         // "December 21, 2026"
QString dayAndMonth(const QDate &date);            // "December 21"
QString inShort(const QDate &date, bool withYear); // "Mon, Dec 21"

// For headings. Many languages write the names of days and months small, but not
// at the head of a page.
QString withoutYear(const QDate &date); // "Monday, December 21"
QString month(const QDate &date);       // "December"
QString year(const QDate &date);        // "2026"

// A date as somebody types it: "Dec 21", "21. december 2026", "12/21/26". The
// months go by their names in the desktop's language or in English, or by their
// first letters, and bare numbers come in the language's own order.
struct Typed {
    std::optional<int> year; // as it was typed, 26 or 2026
    int month = 0;
    int day = 0;
};
std::optional<Typed> read(const QString &text);

// The same for a day that is over: without its year, or with two figures of it,
// the latest there was. One that is still to come is returned as it was typed.
QDate past(const QString &text, const QDate &today);

} // namespace Dates
