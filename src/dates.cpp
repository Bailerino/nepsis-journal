#include "dates.h"

#include "folding.h"

#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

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

struct Word {
    QString text;
    bool isNumber = false;
    bool afterNumber = false; // with nothing between them, as in "14th"
};

QList<Word> wordsOf(const QString &text) {
    static const QRegularExpression word(QStringLiteral("\\p{Nd}+|[\\p{L}\\p{M}]+"), QRegularExpression::UseUnicodePropertiesOption);
    QList<Word> words;
    qsizetype end = -1;
    for (auto it = word.globalMatch(text); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        words << Word{match.captured(), match.capturedView().front().isDigit(), match.capturedStart() == end && words.last().isNumber};
        end = match.capturedEnd();
    }
    return words;
}

struct MonthName {
    QString name;
    int month = 0;
};

// As the first month is in Vietnamese, "tháng 1".
bool goesByNumber(const QString &month) {
    return std::any_of(month.cbegin(), month.cend(), [](QChar c) { return c.isDigit(); });
}

// The names of the months, as they are compared, the longest first. A month that
// goes by its number has none.
QList<MonthName> monthNames() {
    QList<MonthName> names;
    for (const QLocale &locale : {QLocale(), QLocale(QLocale::English)}) {
        for (int month = 1; month <= 12; ++month) {
            for (const QLocale::FormatType length : {QLocale::LongFormat, QLocale::ShortFormat}) {
                for (const QString &name : {locale.monthName(month, length), locale.standaloneMonthName(month, length)}) {
                    QString plain = Folding::plain(name);
                    while (!plain.isEmpty() && !plain.back().isLetterOrNumber() && !plain.back().isMark())
                        plain.chop(1);
                    if (!plain.isEmpty() && !goesByNumber(plain))
                        names << MonthName{plain, month};
                }
            }
        }
    }
    std::stable_sort(names.begin(), names.end(), [](const MonthName &a, const MonthName &b) { return a.name.size() > b.name.size(); });
    return names;
}

// Takes the name of a month out of the text and says which it is, or 0.
int takeMonth(QString &text, const QList<MonthName> &names) {
    // Hebrew writes "in December" as one word.
    static const QRegularExpression tied(QStringLiteral("((?:(?!M)[\\p{L}\\p{M}])+)M{3,4}"), QRegularExpression::UseUnicodePropertiesOption);
    const QString before = Folding::plain(tied.match(longFormat()).captured(1));
    const auto isLetter = [&text](qsizetype at) { return at >= 0 && at < text.size() && (text[at].isLetter() || text[at].isMark()); };
    for (const MonthName &month : names) {
        for (qsizetype at = text.indexOf(month.name); at >= 0; at = text.indexOf(month.name, at + 1)) {
            qsizetype start = at;
            if (!before.isEmpty() && text.first(at).endsWith(before))
                start -= before.size();
            if (isLetter(start - 1) || isLetter(at + month.name.size()))
                continue;
            text.replace(start, at + month.name.size() - start, QStringLiteral(" "));
            return month.month;
        }
    }
    return 0;
}

// The words a date is written with besides its month: the days of the week, and
// the "de" of "14 de noviembre de 2026". They are read off whole dates as well,
// since Japanese, Chinese and Thai write some of them together.
QSet<QString> wordsInDates() {
    // Not the letters of the words between the quotes.
    static const QRegularExpression numbers(QStringLiteral("(?:(?<!d)d{1,2}(?!d)|M+|y+)(?=(?:[^']*'[^']*')*[^']*$)"));
    QStringList texts = {QStringLiteral("the of")};
    for (const QLocale &locale : {QLocale(), QLocale(QLocale::English)}) {
        const QString format = locale.dateFormat(QLocale::LongFormat).replace(numbers, QStringLiteral("1"));
        for (int day = 1; day <= 7; ++day) {
            texts << locale.toString(QDate(2026, 6, day), format) << locale.toString(QDate(2026, 6, day), ::withoutWeekday(format));
            for (const QLocale::FormatType length : {QLocale::LongFormat, QLocale::ShortFormat})
                texts << locale.dayName(day, length) << locale.standaloneDayName(day, length);
        }
        const QString month = locale.monthName(1);
        if (goesByNumber(month))
            texts << month;
    }
    QSet<QString> words;
    for (const QString &text : std::as_const(texts)) {
        for (const Word &word : wordsOf(Folding::plain(text)))
            words << word.text;
    }
    return words;
}

} // namespace

namespace Dates {

QString inFull(const QDate &date) {
    return QLocale().toString(date, QLocale::LongFormat);
}

QString withoutWeekday(const QDate &date) {
    return QLocale().toString(date, ::withoutWeekday(longFormat()));
}

QString dayAndMonth(const QDate &date) {
    return QLocale().toString(date, ::withoutWeekday(::withoutYear(longFormat())));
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

std::optional<Typed> read(const QString &text) {
    const QList<MonthName> months = monthNames();
    const QSet<QString> inDates = wordsInDates();
    QString rest = Folding::plain(text);
    Typed date;
    date.month = takeMonth(rest, months);

    QList<int> numbers;
    QList<qsizetype> figures;
    for (const Word &word : wordsOf(rest)) {
        if (word.isNumber) {
            int number = 0;
            for (const QChar digit : word.text.first(std::min<qsizetype>(word.text.size(), 5)))
                number = number * 10 + digit.digitValue();
            numbers << number;
            figures << word.text.size();
            continue;
        }
        if (inDates.contains(word.text) || (word.afterNumber && word.text.size() < 3))
            continue;
        // The first letters of one month, and of no other.
        QSet<int> begun;
        for (const MonthName &month : months) {
            if (word.text.size() >= 3 && month.name.startsWith(word.text))
                begun << month.month;
        }
        if (date.month != 0 || begun.size() != 1)
            return {};
        date.month = *begun.cbegin();
    }

    const auto isYear = [&figures](int i) { return figures[i] == 4; };
    const bool named = date.month != 0;
    if (numbers.size() < (named ? 1 : 2) || numbers.size() > (named ? 2 : 3))
        return {};
    // A year has two figures or four, and a day no more than two.
    if (std::any_of(figures.cbegin(), figures.cend(), [](qsizetype count) { return count == 3 || count > 4; }))
        return {};
    // The year comes first when it is written out there, or when the language
    // writes it first and no other number can be it.
    const QString order = QLocale().dateFormat(QLocale::ShortFormat);
    if (numbers.size() == (named ? 2 : 3)) {
        const bool first = isYear(0) || (!named && order.indexOf('y') < order.indexOf('d') && !isYear(2));
        date.year = first ? numbers.takeFirst() : numbers.takeLast();
    }
    if (!named) {
        const bool monthFirst = order.indexOf('M') < order.indexOf('d');
        date.month = monthFirst ? numbers.takeFirst() : numbers.takeLast();
        // Nobody means a thirteenth month.
        if (date.month > 12)
            std::swap(date.month, numbers.first());
    }
    date.day = numbers.first();
    // A year of two figures may be a leap year, for all that is known here.
    const int year = date.year.value_or(2000);
    if (!QDate::isValid(year < 100 ? 2000 : year, date.month, date.day))
        return {};
    return date;
}

QDate past(const QString &text, const QDate &today) {
    const std::optional<Typed> typed = read(text);
    if (!typed)
        return {};
    const auto in = [&typed](int year) { return QDate(year, typed->month, typed->day); };
    if (typed->year && *typed->year >= 100)
        return in(*typed->year);
    if (typed->year) {
        const int year = today.year() - today.year() % 100 + *typed->year;
        return in(year) > today ? in(year - 100) : in(year);
    }
    int year = today.year();
    while (!in(year).isValid() || in(year) > today)
        --year;
    return in(year);
}

} // namespace Dates
