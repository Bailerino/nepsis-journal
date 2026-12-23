#include "dates.h"

#include <QLocale>
#include <QRegularExpression>

namespace {

QString longFormat() {
    return QLocale().dateFormat(QLocale::LongFormat);
}

// Each part goes with the comma or the words that tie it to the rest, which some
// languages set apart with a space that never breaks.
QString withoutYear(QString format) {
    static const QRegularExpression year(QStringLiteral("(?:[\\s,\u060c]|'[^']*')*y+(?:\\s*(?:'[^']*'|[\u5e74\ub144]))?\\.?"),
                                         QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression leftAtTheStart(QStringLiteral("^[\\s.,]+"), QRegularExpression::UseUnicodePropertiesOption);
    return format.remove(year).remove(leftAtTheStart);
}

QString withoutWeekday(QString format) {
    static const QRegularExpression weekday(QStringLiteral("d{3,4}(?:[\\s,\u060c]|'[^']*')*"), QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression leftAtTheEnds(QStringLiteral("^[\\s.,]+|[\\s,]+$"), QRegularExpression::UseUnicodePropertiesOption);
    return format.remove(weekday).remove(leftAtTheEnds);
}

QString heading(QString words) {
    if (!words.isEmpty())
        words[0] = words[0].toTitleCase();
    return words;
}

} // namespace

namespace Dates {

QString inFull(const QDate &date) {
    return QLocale().toString(date, QLocale::LongFormat);
}

QString dayAndMonth(const QDate &date) {
    return QLocale().toString(date, withoutWeekday(::withoutYear(longFormat())));
}

QString inShort(const QDate &date, bool withYear) {
    QString format = longFormat();
    format.replace(QStringLiteral("dddd"), QStringLiteral("ddd")).replace(QStringLiteral("MMMM"), QStringLiteral("MMM"));
    return QLocale().toString(date, withYear ? format : ::withoutYear(format));
}

QString withoutYear(const QDate &date) {
    return heading(QLocale().toString(date, ::withoutYear(longFormat())));
}

QString month(const QDate &date) {
    return heading(QLocale().standaloneMonthName(date.month()));
}

QString year(const QDate &date) {
    return QLocale().toString(date, QStringLiteral("yyyy"));
}

} // namespace Dates
