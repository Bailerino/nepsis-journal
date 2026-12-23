#include "today.h"

#include "churchday.h"
#include "dates.h"
#include "journalstore.h"
#include "settingsfile.h"

#include <QCommandLineParser>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTextStream>

namespace {

int refuse(const QString &why) {
    QTextStream(stderr) << "nepsis: " << why << '\n';
    return 1;
}

// The page of The Day, without the names its user prays for.
QVariantMap pageOf(const QDate &date, CalendarStyle style, Archdiocese archdiocese) {
    ChurchDay day(date);
    day.setPractice(style, archdiocese);
    return day.page();
}

// The spaces that keep a line from breaking are of no use outside a window.
QString plain(QString text) {
    return text.replace(QChar(QChar::Nbsp), ' ');
}

} // namespace

int Today::run(const QStringList &arguments, const QString &journal) {
    QCommandLineParser parser;
    parser.setApplicationDescription("Tells what the Church keeps today: the feast and the saints, the fast, and the readings.");
    parser.addPositionalArgument("today", "Tells the day, without opening the window.");
    const QCommandLineOption asJson("json", "Print it as JSON, for another program.");
    const QCommandLineOption another({"d", "date"}, "Tell another day (YYYY-MM-DD).", "date");
    parser.addOptions({asJson, another});
    parser.addHelpOption();
    parser.process(arguments);
    QStringList others = parser.positionalArguments();
    others.removeOne("today");
    if (!others.isEmpty())
        return refuse(QString("Unexpected argument '%1'.").arg(others.constFirst()));

    QDate date = QDate::currentDate();
    if (parser.isSet(another)) {
        date = QDate::fromString(parser.value(another), Qt::ISODate);
        if (!date.isValid())
            return refuse(QString("'%1' is not a date like 2026-12-25.").arg(parser.value(another)));
    }

    // Without them it can't tell whose calendar to go by, and the other
    // calendar's day would be wrong without looking wrong.
    SettingsFile settings(JournalStore(journal).metadataDirectory() + "/nepsis.json");
    const QJsonObject saved = settings.load();
    if (!settings.problem().isEmpty())
        return refuse(settings.path() + ": " + settings.problem());
    const CalendarStyle style = Liturgical::calendarStyleFromKey(saved.value("calendarStyle").toString());
    const Archdiocese archdiocese = ChurchYear::archdioceseFromKey(saved.value("archdiocese").toString());

    if (parser.isSet(asJson)) {
        QJsonObject day = json(date, style, archdiocese);
        // When this file changes, the day has to be asked for again.
        day.insert("settings", settings.path());
        QTextStream(stdout) << QJsonDocument(day).toJson();
    } else {
        QTextStream(stdout) << text(date, style, archdiocese);
    }
    return 0;
}

QJsonObject Today::json(const QDate &date, CalendarStyle style, Archdiocese archdiocese) {
    const LiturgicalDay day = Liturgical::dayInfo(date, style);
    const QVariantMap page = pageOf(date, style, archdiocese);
    QJsonArray readings;
    for (const QVariant &reading : page.value("readings").toList())
        readings << plain(reading.toMap().value("reference").toString());

    QJsonObject told = {
        {"date", date.toString(Qt::ISODate)},
        {"season", page.value("eyebrow").toString()},
        {"feasts", QJsonArray::fromStringList(ChurchDay::feasts(day, archdiocese))},
        {"title", page.value("title").toString()},
        {"others", QJsonArray::fromStringList(page.value("others").toStringList())},
        {"fast", ""},
        {"allowance", ""},
        {"reason", ""},
        {"readings", readings},
    };
    if (style == CalendarStyle::OldCalendar)
        told.insert("churchDate", page.value("churchDate").toString());
    if (const auto fast = ChurchYear::fast(day, style, archdiocese)) {
        const bool isFast = *fast != Fast::None;
        told.insert("isFast", isFast);
        told.insert("fast", ChurchYear::label(day, *fast));
        told.insert("allowance", isFast ? ChurchYear::allowance(*fast) : "");
        told.insert("reason", ChurchYear::reason(day, *fast));
    }
    return told;
}

QString Today::text(const QDate &date, CalendarStyle style, Archdiocese archdiocese) {
    const LiturgicalDay day = Liturgical::dayInfo(date, style);
    const QVariantMap page = pageOf(date, style, archdiocese);
    QStringList fast;
    if (const auto kept = ChurchYear::fast(day, style, archdiocese)) {
        // The others are told by what they allow.
        if (*kept == Fast::Strict)
            fast << ChurchYear::label(day, *kept) + '.';
        fast << ChurchYear::allowance(*kept) << ChurchYear::reason(day, *kept);
        fast.removeAll(QString());
    }
    const QList<QStringList> parts = {
        {Dates::inFull(date), page.value("churchDate").toString(), page.value("eyebrow").toString()},
        QStringList(page.value("title").toString()) + page.value("others").toStringList(),
        {fast.join(' '), ChurchDay::readingsInShort(day, style, archdiocese)},
    };
    QStringList told;
    for (QStringList lines : parts) {
        lines.removeAll(QString());
        if (!lines.isEmpty())
            told << lines.join('\n') + '\n';
    }
    return plain(told.join('\n'));
}
