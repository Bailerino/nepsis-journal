#pragma once

#include <QDate>
#include <QString>

// Dates as the desktop's language writes them, in its own order, with the parts
// that aren't wanted left out.
namespace Dates {

QString inFull(const QDate &date);                 // "Monday, December 21, 2026"
QString dayAndMonth(const QDate &date);            // "December 21"
QString inShort(const QDate &date, bool withYear); // "Mon, Dec 21"

// For headings. Many languages write the names of days and months small, but not
// at the head of a page.
QString withoutYear(const QDate &date); // "Monday, December 21"
QString month(const QDate &date);       // "December"
QString year(const QDate &date);        // "2026"

} // namespace Dates
