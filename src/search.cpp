#include "search.h"

#include "dates.h"
#include "patristics.h"
#include "thoughts.h"

#include <QRegularExpression>
#include <QVarLengthArray>
#include <QtAlgorithms>
#include <algorithm>
#include <array>
#include <vector>

namespace {

// What a character is compared as: without case or accents, so that an accent
// written by itself is nothing, and with a straight apostrophe for a curled one.
// Worked out once for each, since a search goes through every letter written.
const QString &comparedAs(QChar c) {
    static std::array<std::vector<QString>, 256> rows;
    std::vector<QString> &row = rows[c.unicode() >> 8];
    if (row.empty()) {
        row.reserve(256);
        for (int i = 0; i < 256; ++i) {
            QString as = QString(QChar(char16_t((c.unicode() & 0xff00) | i))).normalized(QString::NormalizationForm_KD);
            as.removeIf([](QChar part) { return part.category() == QChar::Mark_NonSpacing; });
            row.push_back(as.replace(QChar(0x2019), QChar('\'')).toCaseFolded());
        }
    }
    return row[c.unicode() & 0xff];
}

// A text as it is compared, with one space for any number of them, and where in
// it each of its characters came from.
QString plain(const QString &text, QList<qsizetype> *from = nullptr) {
    QVarLengthArray<QChar, 1024> plain;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (c.isSpace()) {
            if (!plain.isEmpty() && plain.back() != ' ')
                plain.append(' ');
        } else if (c.unicode() < 0x80) {
            plain.append(c >= 'A' && c <= 'Z' ? QChar(char16_t(c.unicode() + 32)) : c);
        } else {
            const QString &as = comparedAs(c);
            plain.append(as.constData(), as.size());
        }
        if (from)
            from->resize(plain.size(), i);
    }
    if (from)
        *from << text.size();
    return QString(plain.constData(), plain.size());
}

struct Stretch {
    qsizetype from = 0;
    qsizetype to = 0;
};

// In the order they stand, with those that touch or overlap made into one.
QList<Stretch> joined(QList<Stretch> stretches) {
    std::sort(stretches.begin(), stretches.end(), [](const Stretch &a, const Stretch &b) { return a.from < b.from; });
    QList<Stretch> result;
    for (const Stretch &next : std::as_const(stretches)) {
        if (!result.isEmpty() && next.from <= result.last().to)
            result.last().to = std::max(result.last().to, next.to);
        else
            result << next;
    }
    return result;
}

// A little of the text around these words, cut between words where the script
// has spaces between them.
Stretch around(const QString &text, const Stretch &words, qsizetype before, qsizetype after) {
    const auto midCharacter = [&text](qsizetype i) { return text[i].isLowSurrogate() || text[i].isMark(); };
    Stretch part{words.from - before, words.to + after};
    // To leave out only a few letters isn't worth a mark for it.
    if (part.from < 12)
        part.from = 0;
    if (part.to > text.size() - 12)
        part.to = text.size();
    if (part.from > 0) {
        qsizetype space = part.from;
        while (space < words.from && !text[space].isSpace())
            ++space;
        if (space < words.from)
            part.from = space + 1;
        while (part.from < words.from && midCharacter(part.from))
            ++part.from;
    }
    if (part.to < text.size()) {
        qsizetype space = part.to;
        while (space > words.to && !text[space].isSpace())
            --space;
        if (space > words.to)
            part.to = space;
        while (part.to > words.to && midCharacter(part.to))
            --part.to;
    }
    return part;
}

struct Place {
    QString answer;
    int page;
    QString text;
};

QString named(const QStringList &states, const QStringList &thoughts) {
    QStringList names;
    for (const QString &state : states)
        names << Patristics::stateName(state);
    for (const QString &thought : thoughts)
        names << Thoughts::name(thought);
    return names.join(QStringLiteral(" · "));
}

// What the user wrote on a day, in the order it is quoted from when several
// places have the words: what is kept for confession comes after the rest.
QList<Place> placesIn(const JournalEntry &day) {
    return {
        {QStringLiteral("morningGratitude"), 0, day.morningGratitude},
        {QStringLiteral("morningIntention"), 0, day.morningIntention},
        {QStringLiteral("eveningThanksgiving"), 1, day.eveningThanksgiving},
        {QStringLiteral("eveningEntrusting"), 1, day.eveningEntrusting},
        {QStringLiteral("reflectionBody"), 2, day.reflectionBody},
        {QStringLiteral("otherText"), -1, day.otherText()},
        {QStringLiteral("morningWatchfulness"), 0, day.morningWatchfulness},
        {QStringLiteral("eveningExamination"), 1, day.eveningExamination},
        {QString(), 0, named(day.morningStates, day.morningThoughts)},
        {QString(), 1, named(day.eveningStates, day.eveningThoughts)},
    };
}

} // namespace

Search::Search(const QString &query) {
    QString asked = query;
    for (const char16_t mark : {u'\u201c', u'\u201d', u'\u201e', u'\u00ab', u'\u00bb'})
        asked.replace(QChar(mark), QChar('"'));
    // A phrase may still want its closing mark while it is being typed.
    static const QRegularExpression term(QStringLiteral("\"([^\"]*)\"?|[^\\s\"]+"));
    for (auto it = term.globalMatch(asked); it.hasNext() && m_words.size() < 32;) {
        const QRegularExpressionMatch match = it.next();
        QString word = plain(match.hasCaptured(1) ? match.captured(1) : match.captured());
        while (!word.isEmpty() && word.back().isPunct())
            word.chop(1);
        while (!word.isEmpty() && word.front().isPunct())
            word.remove(0, 1);
        word = word.trimmed();
        if (!word.isEmpty() && !m_words.contains(word))
            m_words << word;
    }
}

std::optional<Search::Found> Search::in(const JournalEntry &day, CalendarStyle style, int page) const {
    // Which of the words a text has, a bit for each.
    const auto wordsIn = [this](const QString &text) {
        quint32 has = 0;
        if (text.isEmpty())
            return has;
        const QString searched = plain(text);
        for (qsizetype i = 0; i < m_words.size(); ++i)
            has |= quint32(searched.contains(m_words[i])) << i;
        return has;
    };
    const quint32 all = wordsIn(m_words.join('\n'));
    quint32 had = 0;

    Found found;
    Place best;
    quint32 bestHas = 0;
    const auto look = [&](const Place &place) {
        const quint32 has = wordsIn(place.text);
        had |= has;
        if (qPopulationCount(has) <= qPopulationCount(bestHas))
            return false;
        best = place;
        bestHas = has;
        return true;
    };

    for (const Place &place : placesIn(day)) {
        if (page < 0 || place.page < 0 || place.page == page)
            look(place);
    }
    const quint32 written = bestHas;
    if (page < 0 && !written) {
        const Place saying{{}, -1, day.quoteAuthor + QStringLiteral(": ") + day.quoteText};
        found.inSaying = look(saying);
    } else if (page < 0) {
        had |= wordsIn(day.quoteAuthor + ' ' + day.quoteText);
    }
    // The day's own names come last: they take the longest to work out, and
    // most days are found, or not, without them.
    if (had != all)
        had |= wordsIn(day.date.toString(Qt::ISODate) + ' ' + Dates::inFull(day.date));
    if (had != all) {
        const Place feast{{}, -1, Liturgical::dayInfo(day.date, style).feastNames().join(QStringLiteral(" · "))};
        if (written)
            had |= wordsIn(feast.text);
        else if (look(feast))
            found.inSaying = false;
    }
    if (had != all)
        return {};

    if (bestHas) {
        found.page = best.page;
        found.answer = best.answer;
        quote(best.text, found);
    }
    return found;
}

void Search::quote(const QString &text, Found &found) const {
    QList<qsizetype> from;
    const QString searched = plain(text, &from);
    // A character that stands for two, like the ligature fi, is taken whole.
    const auto endOf = [&](qsizetype end) {
        while (end < searched.size() && from[end] == from[end - 1])
            ++end;
        return from[end];
    };

    QList<Stretch> marks, shown;
    for (const QString &word : m_words) {
        // It is shown where a word begins with it, if there is such a place.
        Stretch chosen;
        bool begins = false;
        for (qsizetype at = searched.indexOf(word); at >= 0; at = searched.indexOf(word, at + 1)) {
            const Stretch mark{from[at], endOf(at + word.size())};
            marks << mark;
            const bool beginning = at == 0 || !searched[at - 1].isLetterOrNumber();
            if (chosen.to == 0 || (beginning && !begins)) {
                chosen = mark;
                begins = beginning;
            }
        }
        if (chosen.to > 0)
            shown << chosen;
    }
    marks = joined(marks);
    shown = joined(shown);
    found.at = shown.first().from;

    QList<Stretch> parts;
    for (const Stretch &words : std::as_const(shown))
        parts << around(text, words, 18, std::max<qsizetype>(24, 100 / shown.size()));
    parts = joined(parts);

    const QString more(QChar(0x2026));
    qsizetype last = 0;
    for (const Stretch &part : std::as_const(parts)) {
        if (part.from > 0)
            found.passage += last > 0 ? QStringLiteral(" %1 ").arg(more) : more;
        QString words;
        const auto write = [&](qsizetype from, qsizetype to, bool marked) {
            QString piece;
            for (const QChar c : QStringView(text).sliced(from, to - from)) {
                if (!c.isSpace())
                    piece += c;
                else if (!piece.endsWith(' ') && !(piece.isEmpty() && words.endsWith(' ')))
                    piece += ' ';
            }
            words += marked ? QStringLiteral("<b>") + piece.toHtmlEscaped() + QStringLiteral("</b>") : piece.toHtmlEscaped();
        };
        qsizetype at = part.from;
        for (const Stretch &mark : std::as_const(marks)) {
            if (mark.to <= at || mark.from >= part.to)
                continue;
            write(at, std::max(at, mark.from), false);
            write(std::max(at, mark.from), std::min(mark.to, part.to), true);
            at = std::min(mark.to, part.to);
        }
        write(at, part.to, false);
        found.passage += words.trimmed();
        last = part.to;
    }
    if (last < text.trimmed().size())
        found.passage += more;
}
