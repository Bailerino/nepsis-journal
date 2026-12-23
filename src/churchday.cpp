#include "churchday.h"

#include "dates.h"
#include "remembrance.h"
#include "scripture.h"
#include "throughthefast.h"

#include <QLocale>

namespace {

// The Gospels that give a Sunday its name, as the archdiocese numbers them. The
// name goes with the Gospel, since which Sunday reads it changes with Pascha.
struct GospelSunday {
    const char *passage;
    bool ofLuke;
    int number;
};

const GospelSunday gospelSundays[] = {
    {"Matt 4:18-23", false, 2},   {"Matt 6:22-33", false, 3},   {"Matt 8:5-13", false, 4},    {"Matt 8:28-9:1", false, 5},
    {"Matt 9:1-8", false, 6},     {"Matt 9:27-35", false, 7},   {"Matt 14:14-22", false, 8},  {"Matt 14:22-34", false, 9},
    {"Matt 17:14-23", false, 10}, {"Matt 18:23-35", false, 11}, {"Matt 19:16-26", false, 12}, {"Matt 21:33-42", false, 13},
    {"Matt 22:2-14", false, 14},  {"Matt 22:35-46", false, 15}, {"Matt 25:14-30", false, 16}, {"Luke 5:1-11", true, 1},
    {"Luke 6:31-36", true, 2},    {"Luke 7:11-16", true, 3},    {"Luke 8:5-15", true, 4},     {"Luke 16:19-31", true, 5},
    {"Luke 8:26-39", true, 6},    {"Luke 8:41-56", true, 7},    {"Luke 10:25-37", true, 8},   {"Luke 12:16-21", true, 9},
    {"Luke 13:10-17", true, 10},  {"Luke 14:16-24", true, 11},  {"Luke 17:12-19", true, 12},  {"Luke 18:18-27", true, 13},
    {"Luke 18:35-43", true, 14},  {"Luke 19:1-10", true, 15},
};

} // namespace

ChurchDay::ChurchDay(const QDate &today, const Intercessions *names, QObject *parent)
    : QObject(parent)
    , m_names(names)
    , m_today(today)
    , m_date(today) {
    if (names)
        connect(names, &Intercessions::changed, this, &ChurchDay::changed);
}

void ChurchDay::show(const QString &isoDate) {
    setDate(QDate::fromString(isoDate, Qt::ISODate));
}

void ChurchDay::step(int days) {
    setDate(m_date.addDays(days));
}

void ChurchDay::showToday() {
    setDate(m_today);
}

void ChurchDay::setDate(const QDate &date) {
    if (!date.isValid() || date == m_date)
        return;
    m_date = date;
    emit changed();
    emit turned();
}

void ChurchDay::setToday(const QDate &today) {
    if (today == m_today)
        return;
    const bool goesOn = m_date == m_today && !m_held;
    m_today = today;
    if (goesOn)
        setDate(today);
    else
        emit changed();
}

void ChurchDay::setPractice(CalendarStyle style, Archdiocese archdiocese) {
    if (style == m_style && archdiocese == m_archdiocese)
        return;
    m_style = style;
    m_archdiocese = archdiocese;
    emit changed();
}

QVariantMap ChurchDay::page() const {
    const LiturgicalDay day = Liturgical::dayInfo(m_date, m_style);
    const QList<Reading> readings = ChurchYear::readings(day, m_style, m_archdiocese);

    QStringList names = feasts(day, m_archdiocese);
    if (names.isEmpty())
        names << sundayName(day, readings, m_archdiocese);
    names += saints(day, m_archdiocese);
    names.removeAll(QString());

    QStringList eyebrow = {day.seasonName(), day.feastNearby()};
    if (const int tone = day.tone())
        eyebrow << tr("Tone %1").arg(QLocale().toString(tone));
    eyebrow.removeAll(QString());

    QVariantMap page;
    page.insert(QStringLiteral("eyebrow"), eyebrow.join(QStringLiteral("  ·  ")));
    page.insert(QStringLiteral("title"), names.value(0));
    page.insert(QStringLiteral("others"), names.mid(1));
    page.insert(QStringLiteral("churchDate"), m_style == CalendarStyle::OldCalendar
                    ? tr("%1 on the Old Calendar").arg(Dates::dayAndMonth(QDate(2000, day.month, day.day))) : QString());

    if (const auto fast = ChurchYear::fast(day, m_style, m_archdiocese)) {
        const bool isFast = *fast != Fast::None;
        QStringList note = {isFast ? ChurchYear::allowance(*fast) : QString(), ChurchYear::reason(day, *fast)};
        note.removeAll(QString());
        page.insert(QStringLiteral("isFast"), isFast);
        page.insert(QStringLiteral("fast"), isFast ? ChurchYear::label(day, *fast) : tr("No fast"));
        page.insert(QStringLiteral("fastNote"), note.join(' '));
    }

    if (m_names) {
        const Intercessions::Remembered remembered = m_names->rememberedOn(day);
        page.insert(QStringLiteral("remembered"), remembered.lines);
        page.insert(QStringLiteral("rememberedNote"), remembered.note);
    }

    QVariantList passages;
    for (const Reading &reading : readings) {
        const bool old = reading.kind == Reading::OldTestament;
        passages.append(QVariantMap{
            {QStringLiteral("kind"), old ? tr("OLD TESTAMENT") : reading.kind == Reading::Epistle ? tr("EPISTLE") : tr("GOSPEL")},
            {QStringLiteral("reference"), Scripture::reference(reading.passage)},
            {QStringLiteral("text"), Scripture::richText(reading.passage)},
            {QStringLiteral("translation"), old ? tr("Sir Lancelot Brenton's translation of the Septuagint") : tr("King James Version")},
        });
    }
    page.insert(QStringLiteral("readings"), passages);

    if (const auto reading = ThroughTheFast::reading(day)) {
        QString eyebrow = tr("THROUGH THE FAST");
        if (const int number = ThroughTheFast::dayOfForty(day))
            eyebrow += QStringLiteral("  ·  ") + tr("DAY %1 OF %2").arg(QLocale().toString(number), QLocale().toString(40));
        page.insert(QStringLiteral("throughTheFast"), QVariantMap{
            {QStringLiteral("eyebrow"), eyebrow},
            {QStringLiteral("from"), reading->from},
            {QStringLiteral("text"), reading->text.toHtmlEscaped()},
            {QStringLiteral("reference"), reading->reference},
            {QStringLiteral("link"), reading->link},
        });
    }
    return page;
}

QString ChurchDay::readingsInShort(const LiturgicalDay &day, CalendarStyle style, Archdiocese archdiocese) {
    QStringList references;
    for (const Reading &reading : ChurchYear::readings(day, style, archdiocese))
        references << Scripture::reference(reading.passage);
    return references.join(QStringLiteral("  ·  "));
}

QStringList ChurchDay::feasts(const LiturgicalDay &day, Archdiocese archdiocese) {
    QStringList names = day.feastNames();
    const QString souls = QCoreApplication::translate("LiturgicalDay", "Saturday of Souls");
    if (Remembrance::isSaturdayOfSouls(day, archdiocese) && !names.contains(souls))
        names << souls;
    return names;
}

QStringList ChurchDay::saints(const LiturgicalDay &day, Archdiocese archdiocese) {
    QStringList names;
    // The first bishop consecrated in America, glorified in 2000. His day
    // follows the week and not the date.
    if (archdiocese == Archdiocese::Antiochian && day.month == 11 && day.day <= 7 && day.date.dayOfWeek() == Qt::Saturday)
        names << QStringLiteral("Raphael, Bishop of Brooklyn");
    return names + Liturgical::saintsOn(day.month, day.day);
}

QString ChurchDay::sundayName(const LiturgicalDay &day, const QList<Reading> &readings, Archdiocese archdiocese) {
    if (day.date.dayOfWeek() != Qt::Sunday)
        return {};
    if (archdiocese == Archdiocese::Antiochian && day.pascha == 63)
        return tr("Sunday of All Saints of Antioch and North America");
    for (const Reading &reading : readings) {
        if (reading.kind != Reading::Gospel)
            continue;
        if (reading.passage == "Matt 15:21-28")
            return tr("Sunday of the Canaanite Woman");
        for (const GospelSunday &sunday : gospelSundays) {
            if (reading.passage != sunday.passage)
                continue;
            // English counts with four endings, so each has its own text.
            QString name;
            switch (sunday.number) {
            case 1:
                name = tr("%1st Sunday of Luke");
                break;
            case 2:
                name = sunday.ofLuke ? tr("%1nd Sunday of Luke") : tr("%1nd Sunday of Matthew");
                break;
            case 3:
                name = sunday.ofLuke ? tr("%1rd Sunday of Luke") : tr("%1rd Sunday of Matthew");
                break;
            default:
                name = sunday.ofLuke ? tr("%1th Sunday of Luke") : tr("%1th Sunday of Matthew");
            }
            return name.arg(QLocale().toString(sunday.number));
        }
    }
    return {};
}
