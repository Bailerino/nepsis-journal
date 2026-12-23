#include "journalbook.h"

#include "dates.h"
#include "patristics.h"
#include "thoughts.h"

#include <QLocale>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <algorithm>

namespace {

using Paragraph = JournalBook::Paragraph;

// What the user wrote, with every space and line as it stands. A blank line parts
// two paragraphs, and the first of them follows the heading it was under.
QList<Paragraph> wordForWord(const QString &words, const QString &ask = {}) {
    static const QRegularExpression blankLines(QStringLiteral("\\n\\s*\\n"));
    static const QRegularExpression blankEnds(QStringLiteral("^(?:\\s*\\n)+|\\s+$"));
    QList<Paragraph> all;
    for (const QString &part : QString(words).remove(blankEnds).split(blankLines, Qt::SkipEmptyParts))
        all << Paragraph{Paragraph::Words, part, all.isEmpty() ? ask : QString()};
    return all;
}

QString html(const Paragraph &paragraph) {
    static constexpr const char *classes[] = {"part", "part", "date", "feast", "hearts", "question", "words"};
    QString text = paragraph.text.toHtmlEscaped();
    if (paragraph.kind == Paragraph::Date)
        text = QStringLiteral("<a href=\"%1\">%2</a>").arg(paragraph.day.toString(Qt::ISODate), text);
    if (!paragraph.ask.isEmpty())
        text.prepend(QStringLiteral("<span class=\"ask\">%1</span> ").arg(paragraph.ask.toHtmlEscaped()));
    return QStringLiteral("<p class=\"%1\" dir=\"%2\" style=\"white-space: pre-wrap\">%3</p>")
        .arg(QLatin1String(classes[paragraph.kind]), QLatin1String(paragraph.isRightToLeft() ? "rtl" : "ltr"), text);
}

// Each day is headed by a link with its date, so the text itself tells where a
// day begins.
QString dayHeadedBy(const QTextBlock &line) {
    return line.begin().atEnd() ? QString() : line.begin().fragment().charFormat().anchorHref();
}

} // namespace

JournalBook::JournalBook(Reader days, QObject *parent)
    : QObject(parent)
    , m_days(std::move(days)) {}

std::optional<JournalBook::Part> JournalBook::partWith(const QDate &day) const {
    if (m_span == QStringLiteral("year"))
        return Part{QDate(day.year(), 1, 1), QDate(day.year(), 12, 31)};
    if (m_span == QStringLiteral("month"))
        return Part{QDate(day.year(), day.month(), 1), QDate(day.year(), day.month(), day.daysInMonth())};
    // Holy Week is read with the Great Lent that leads to it.
    const auto fastOn = [this](const QDate &date) {
        const Season season = Liturgical::dayInfo(date, m_calendar).season;
        return season == Season::HolyWeek ? Season::GreatLent : season;
    };
    const Season fast = fastOn(day);
    if (fast != Season::GreatLent && fast != Season::ApostlesFast && fast != Season::DormitionFast && fast != Season::NativityFast)
        return std::nullopt;
    Part part{day, day};
    while (fastOn(part.first.addDays(-1)) == fast)
        part.first = part.first.addDays(-1);
    while (fastOn(part.last.addDays(1)) == fast)
        part.last = part.last.addDays(1);
    return part;
}

const QList<JournalBook::Part> &JournalBook::parts() const {
    if (!m_partsKnown) {
        m_parts.clear();
        const QSpan<const JournalEntry> days = m_days({});
        for (auto day = days.rbegin(); day != days.rend(); ++day) {
            if (!m_parts.isEmpty() && day->date <= m_parts.last().last)
                continue;
            if (const auto part = partWith(day->date); part && !pageOf(*day).isEmpty())
                m_parts << *part;
        }
        m_partsKnown = true;
    }
    return m_parts;
}

// The part the reader is in, or the last before it, or else the first of all.
qsizetype JournalBook::here() const {
    const QList<Part> &all = parts();
    if (!m_at.isValid())
        return all.size() - 1;
    qsizetype here = all.isEmpty() ? -1 : 0;
    while (here + 1 < all.size() && all[here + 1].first <= m_at)
        ++here;
    return here;
}

QString JournalBook::titleOf(qsizetype part) const {
    if (part < 0 || part >= parts().size())
        return {};
    const QDate first = parts()[part].first;
    if (m_span == QStringLiteral("year"))
        return Dates::year(first);
    if (m_span == QStringLiteral("month"))
        return Dates::month(first) + ' ' + Dates::year(first);
    const LiturgicalDay day = Liturgical::dayInfo(first, m_calendar);
    return (day.season == Season::GreatLent ? LiturgicalDay::tr("Great Lent") : day.seasonName()) + ' ' + Dates::year(first);
}

// What a day stands under in a long page: its month in a year, and its week in
// Great Lent.
QString JournalBook::sectionOf(const QDate &date) const {
    if (m_span == QStringLiteral("month"))
        return {};
    if (m_span == QStringLiteral("year"))
        return QLocale().toUpper(Dates::month(date));
    // Two days belong to no week of the fast. Lazarus Saturday ends the sixth, and
    // Palm Sunday opens Holy Week.
    const int pascha = Liturgical::dayInfo(date, m_calendar).pascha;
    const QDate beside = date.addDays(pascha == -8 ? -1 : pascha == -7 ? 1 : 0);
    return QLocale().toUpper(Liturgical::dayInfo(beside, m_calendar).seasonName());
}

QString JournalBook::text() const {
    QString text;
    for (const Paragraph &paragraph : paragraphs())
        text += html(paragraph);
    return text;
}

QList<Paragraph> JournalBook::paragraphs() const {
    const qsizetype part = here();
    if (part < 0)
        return {};
    struct Page {
        QString section;
        QList<Paragraph> text;
    };
    QList<Page> pages;
    const QDate last = parts()[part].last;
    const QSpan<const JournalEntry> days = m_days(parts()[part].first);
    for (auto day = days.rbegin(); day != days.rend() && day->date <= last; ++day) {
        if (const QList<Paragraph> text = pageOf(*day); !text.isEmpty())
            pages << Page{sectionOf(day->date), text};
    }
    const bool divided = std::any_of(pages.cbegin(), pages.cend(), [&](const Page &page) { return page.section != pages.first().section; });
    QList<Paragraph> all;
    QString section;
    for (const Page &page : std::as_const(pages)) {
        if (divided && page.section != section) {
            section = page.section;
            all << Paragraph{m_span == QStringLiteral("year") ? Paragraph::Month : Paragraph::Week, section};
        }
        all << page.text;
    }
    return all;
}

QList<Paragraph> JournalBook::pageOf(const JournalEntry &day) const {
    const auto named = [](const QStringList &states) {
        QStringList names;
        for (const QString &state : states)
            names << Patristics::stateName(state);
        return names.join(QStringLiteral(", "));
    };
    QStringList hearts;
    if (!day.morningStates.isEmpty())
        hearts << tr("Morning: %1").arg(named(day.morningStates));
    if (!day.eveningStates.isEmpty())
        hearts << tr("Evening: %1").arg(named(day.eveningStates));

    QList<Paragraph> words = wordForWord(day.aboveHeadings) + wordForWord(day.underMorning)
        + answer(tr("Gratitude"), {}, day.morningGratitude)
        + answer(tr("Watchfulness"), day.morningThoughts, day.morningWatchfulness)
        + answer(tr("Intention"), {}, day.morningIntention)
        + wordForWord(day.underEvening)
        + answer(tr("Thanksgiving"), {}, day.eveningThanksgiving);
    if (m_withExaminations)
        words += answer(tr("Examination"), day.eveningThoughts, day.eveningExamination);
    words += answer(tr("Entrusting"), {}, day.eveningEntrusting) + answer(tr("Through the Fast"), {}, day.throughTheFast);
    if (day.hasReflection())
        words << Paragraph{Paragraph::Question, Patristics::inWords(day.reflectionPrompt)} << wordForWord(day.reflectionBody);
    if (hearts.isEmpty() && words.isEmpty())
        return {};

    QList<Paragraph> all = {{Paragraph::Date, Dates::withoutYear(day.date), {}, day.date}};
    if (const QStringList feasts = Liturgical::dayInfo(day.date, m_calendar).feastNames(); !feasts.isEmpty())
        all << Paragraph{Paragraph::Feast, feasts.join(QStringLiteral(" · "))};
    if (!hearts.isEmpty())
        all << Paragraph{Paragraph::Hearts, hearts.join(QStringLiteral(" · "))};
    return all + words;
}

QList<Paragraph> JournalBook::answer(const QString &heading, const QStringList &thoughts, const QString &words) const {
    QStringList names;
    if (m_withExaminations) {
        for (const QString &thought : thoughts)
            names << Thoughts::name(thought);
    }
    const QString ask = (names.isEmpty() ? heading : tr("%1 · %2").arg(heading, names.join(QStringLiteral(", ")))) + '.';
    QList<Paragraph> all = wordForWord(words, ask);
    if (all.isEmpty() && !names.isEmpty())
        all << Paragraph{Paragraph::Words, {}, ask};
    return all;
}

void JournalBook::setSpan(const QString &span) {
    if (span == m_span
        || (span != QStringLiteral("month") && span != QStringLiteral("fast") && span != QStringLiteral("year")))
        return;
    const qsizetype before = here();
    const Part read = before < 0 ? Part() : parts()[before];
    m_span = span;
    m_partsKnown = false;
    // November opens the fast that begins in it, not the last one before it.
    if (m_at.isValid()) {
        for (const Part &part : parts()) {
            if (part.last >= m_at && part.first <= read.last) {
                m_at = qMax(m_at, part.first);
                break;
            }
        }
    }
    m_onDay = false;
    emit changed();
    emit turned();
}

void JournalBook::setWithExaminations(bool with) {
    if (with == m_withExaminations)
        return;
    m_withExaminations = with;
    m_partsKnown = false; // a day may have nothing else on it
    emit changed();
}

void JournalBook::step(int pages) {
    const qsizetype to = here() + pages;
    if (to < 0 || to >= parts().size())
        return;
    m_at = parts()[to].first;
    m_onDay = false;
    emit changed();
    emit turned();
}

void JournalBook::turnTo(const QDate &day) {
    if (!day.isValid())
        return;
    m_at = day;
    m_onDay = true;
    m_below = 0;
    emit changed();
    emit turned();
}

void JournalBook::close(const QString &day, qreal below) {
    const QDate date = QDate::fromString(day, Qt::ISODate);
    if (date.isValid())
        m_at = date;
    m_onDay = date.isValid();
    m_below = below;
    setWithExaminations(false);
}

QString JournalBook::dayAt(const QQuickTextDocument *shown, int place) {
    QTextBlock line = shown->textDocument()->findBlock(place);
    while (line.isValid() && dayHeadedBy(line).isEmpty())
        line = line.previous();
    return line.isValid() ? dayHeadedBy(line) : QString();
}

int JournalBook::beginningOf(const QQuickTextDocument *shown, const QString &day) {
    int beginning = 0;
    for (QTextBlock line = shown->textDocument()->begin(); line.isValid(); line = line.next()) {
        const QString headed = dayHeadedBy(line);
        if (headed.isEmpty())
            continue;
        beginning = line.position();
        if (headed >= day) // these dates sort as text
            break;
    }
    return beginning;
}

void JournalBook::setCalendar(CalendarStyle calendar) {
    if (calendar == m_calendar)
        return;
    m_calendar = calendar;
    journalChanged();
}

void JournalBook::journalChanged() {
    m_partsKnown = false;
    emit changed();
}
