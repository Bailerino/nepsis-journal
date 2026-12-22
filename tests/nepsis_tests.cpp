#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "customquotes.h"
#include "journalstore.h"
#include "liturgical.h"
#include "patristics.h"
#include "pomyanik.h"
#include "reminders.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class NepsisTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void patristicsIconsAndQuotesLoadCleanly() {
        QVERIFY(Patristics::sacredIcons().size() >= 8);
        QVERIFY(Patristics::quotes().size() >= 36);
        QVERIFY(Patristics::reflectionPrompts().size() >= 24);

        for (const SacredIcon &icon : Patristics::sacredIcons()) {
            QString qrcPath = icon.resourcePath;
            qrcPath.replace(QStringLiteral("qrc:/"), QStringLiteral(":/"));
            QImage image(qrcPath);
            QVERIFY2(!image.isNull(), qPrintable("Failed to load icon: " + qrcPath));
            QVERIFY(image.width() >= 200);
            QVERIFY(image.height() >= 200);
        }

        const QDate day(2026, 12, 21);
        const PatristicQuote first = Patristics::quoteForDate(day);
        QCOMPARE(first.id, Patristics::quoteForDate(day).id);
        const PatristicQuote second = Patristics::nextQuote(first.id);
        QVERIFY(second.id != first.id);
    }

    void markdownRoundTripAndAtomicSave() {
        QTemporaryDir dir;
        JournalStore store(dir.path());
        const QDate day(2026, 12, 21);

        JournalEntry entry = store.load(day);
        entry.morningStates = {QStringLiteral("peaceful"), QStringLiteral("grateful")};
        entry.eveningStates = {QStringLiteral("watchful")};
        entry.morningGratitude = QStringLiteral("Quiet morning light and health.");
        entry.morningWatchfulness = QStringLiteral("Guard against impatience\nand distraction.");
        entry.morningIntention = QStringLiteral("Listen attentively to others.");
        entry.eveningThanksgiving = QStringLiteral("A peaceful walk after work.");
        entry.eveningExamination = QStringLiteral("Spoke too quickly once—apologized.");
        entry.eveningEntrusting = QStringLiteral("Placing tomorrow's worries in God's hands.");
        entry.reflectionBody = QStringLiteral("Stillness begins with slowing down.\n\nLord Jesus Christ, have mercy.");

        QString error;
        QVERIFY2(store.save(entry, &error), qPrintable(error));
        QVERIFY(store.exists(day));

        const JournalEntry loaded = store.load(day);
        QCOMPARE(loaded.date, day);
        QCOMPARE(loaded.morningStates, entry.morningStates);
        QCOMPARE(loaded.eveningStates, entry.eveningStates);
        QCOMPARE(loaded.morningGratitude, entry.morningGratitude);
        QCOMPARE(loaded.morningWatchfulness, entry.morningWatchfulness);
        QCOMPARE(loaded.morningIntention, entry.morningIntention);
        QCOMPARE(loaded.eveningThanksgiving, entry.eveningThanksgiving);
        QCOMPARE(loaded.eveningExamination, entry.eveningExamination);
        QCOMPARE(loaded.eveningEntrusting, entry.eveningEntrusting);
        QCOMPARE(loaded.reflectionBody, entry.reflectionBody);
        QCOMPARE(loaded.quoteAuthor, entry.quoteAuthor);
        QVERIFY(loaded.wordCount() > 30);
    }

    void emptyDateCreatesNoGhostFile() {
        QTemporaryDir dir;
        JournalStore store(dir.path());
        const QDate day(2026, 12, 21);

        JournalEntry empty = store.load(day);
        QVERIFY(!empty.hasContent());
        QVERIFY(store.save(empty));
        QVERIFY(!store.exists(day));

        empty.morningGratitude = QStringLiteral("Thankful.");
        QVERIFY(store.save(empty));
        QVERIFY(store.exists(day));

        empty.morningGratitude.clear();
        QVERIFY(store.save(empty));
        QVERIFY(!store.exists(day));
    }

    void backendStreakSearchAndFilters() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);

        Backend backend(dir.path(), today);
        backend.toggleMorningState(QStringLiteral("peaceful"));
        backend.setMorningGratitude(QStringLiteral("Grateful for morning stillness."));
        QVERIFY(backend.saveNow());

        backend.previousDay();
        QCOMPARE(backend.currentDate(), today.addDays(-1));
        backend.setEveningThanksgiving(QStringLiteral("Thankful for mercy and candlelight."));
        QVERIFY(backend.saveNow());

        QCOMPARE(backend.streakDays(), 2);
        QCOMPARE(backend.totalEntries(), 2);

        backend.setHistoryFilter(QStringLiteral("morning"));
        QCOMPARE(backend.entries().size(), 1);
        backend.setHistoryFilter(QStringLiteral("evening"));
        QCOMPARE(backend.entries().size(), 1);
        backend.setHistoryFilter(QStringLiteral("all"));
        QCOMPARE(backend.entries().size(), 2);

        backend.setSearchQuery(QStringLiteral("candlelight"));
        QCOMPARE(backend.entries().size(), 1);
        QCOMPARE(backend.entries().first().toMap().value(QStringLiteral("dateIso")).toString(),
                 QStringLiteral("2026-12-20"));
    }

    void markdownPreservesReflectionHeadingsAndExtraFrontmatter() {
        QTemporaryDir dir;
        JournalStore store(dir.path());
        const QDate day(2026, 12, 21);

        const QString externalMd = QStringLiteral(
            "---\n"
            "date: 2026-12-21\n"
            "morning_states: [peaceful]\n"
            "tags: [lent, stillness]\n"
            "custom_key: preserved\n"
            "---\n\n"
            "## Morning\n\n"
            "### Gratitude\n"
            "Quiet sunrise.\n\n"
            "### Watchfulness\n"
            "### Custom Note\n"
            "Keep guarding speech.\n\n"
            "### Intention\n"
            "Be patient.\n\n"
            "## Evening\n\n"
            "### Thanksgiving\n"
            "### Examination\n"
            "### Entrusting\n\n"
            "## Reflection\n\n"
            "## Notes from Liturgy\n"
            "First paragraph.\n\n"
            "### Evening Thought\n"
            "Second paragraph.\n");

        JournalEntry parsed = JournalEntry::fromMarkdown(day, externalMd);
        QVERIFY(parsed.reflectionBody.contains(QStringLiteral("## Notes from Liturgy")));
        QVERIFY(parsed.reflectionBody.contains(QStringLiteral("### Evening Thought")));
        QVERIFY(parsed.morningWatchfulness.contains(QStringLiteral("### Custom Note")));
        QVERIFY(parsed.extraFrontmatterLines.contains(QStringLiteral("tags: [lent, stillness]")));
        QVERIFY(parsed.extraFrontmatterLines.contains(QStringLiteral("custom_key: preserved")));

        QVERIFY(store.save(parsed));
        const JournalEntry reloaded = store.load(day);
        QCOMPARE(reloaded.reflectionBody, parsed.reflectionBody);
        QCOMPARE(reloaded.morningWatchfulness, parsed.morningWatchfulness);
        QCOMPARE(reloaded.extraFrontmatterLines, parsed.extraFrontmatterLines);
    }

    void midnightRolloverUpdatesTodayAndStreak() {
        QTemporaryDir dir;
        const QDate day1(2026, 12, 20);
        const QDate day2(2026, 12, 21);

        // Case 1: Clean/empty day advances automatically on rollover.
        Backend cleanBackend(dir.path(), day1);
        QCOMPARE(cleanBackend.currentDate(), day1);
        QVERIFY(cleanBackend.isToday());
        cleanBackend.refreshToday(day2);
        QCOMPARE(cleanBackend.currentDate(), day2);
        QVERIFY(cleanBackend.isToday());

        // Case 2: Active unsaved writing is preserved and isToday updates cleanly.
        Backend dirtyBackend(dir.path(), day1);
        dirtyBackend.setMorningGratitude(QStringLiteral("Still writing late at night"));
        dirtyBackend.refreshToday(day2);
        QCOMPARE(dirtyBackend.currentDate(), day1);
        QVERIFY(!dirtyBackend.isToday());
        QVERIFY(dirtyBackend.canGoNext());
        QVERIFY(dirtyBackend.saveNow());
        QCOMPARE(dirtyBackend.streakDays(), 1);
    }

    void externalFileSyncReloadsCleanAndFlagsDirtyConflict() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        Backend backend(dir.path(), today);
        backend.setMorningGratitude(QStringLiteral("Original text"));
        QVERIFY(backend.saveNow());

        // External edit while clean reloads automatically.
        JournalStore store(dir.path());
        JournalEntry external = store.load(today);
        external.morningGratitude = QStringLiteral("Updated from Syncthing");
        QVERIFY(store.save(external));
        QTRY_COMPARE_WITH_TIMEOUT(backend.morningGratitude(), QStringLiteral("Updated from Syncthing"), 3000);
        QVERIFY(!backend.externalConflict());

        // External edit while user has unsaved edits flags conflict without overwriting.
        backend.setMorningGratitude(QStringLiteral("Unsaved local edit"));
        external.morningGratitude = QStringLiteral("Conflicting remote edit");
        QVERIFY(store.save(external));
        QTRY_VERIFY_WITH_TIMEOUT(backend.externalConflict(), 3000);
        QCOMPARE(backend.morningGratitude(), QStringLiteral("Unsaved local edit"));

        backend.reloadFromDisk();
        QVERIFY(!backend.externalConflict());
        QCOMPARE(backend.morningGratitude(), QStringLiteral("Conflicting remote edit"));
    }

    void liturgicalComputusFeastsAndFastingRules() {
        // Known Orthodox Pascha dates (Gregorian).
        QCOMPARE(Liturgical::orthodoxPascha(2025), QDate(2025, 4, 20));
        QCOMPARE(Liturgical::orthodoxPascha(2026), QDate(2026, 4, 12));
        QCOMPARE(Liturgical::orthodoxPascha(2027), QDate(2027, 5, 2));

        // 2026 Pascha & Bright Week (Fast-Free).
        const LiturgicalDay pascha2026 = Liturgical::dayInfo(QDate(2026, 4, 12));
        QCOMPARE(pascha2026.feastName, QStringLiteral("Holy Pascha"));
        QVERIFY(!pascha2026.isFastDay);
        QCOMPARE(pascha2026.fastingLevel, QStringLiteral("fast_free"));

        const LiturgicalDay brightWed = Liturgical::dayInfo(QDate(2026, 4, 15));
        QCOMPARE(brightWed.seasonName, QStringLiteral("Bright Week"));
        QVERIFY(!brightWed.isFastDay);

        // Great Lent 2026: Clean Monday is Feb 23, Climacus Sunday is March 22 (delta = -21).
        const LiturgicalDay cleanMon = Liturgical::dayInfo(QDate(2026, 2, 23));
        QVERIFY(cleanMon.seasonName.startsWith(QStringLiteral("Great Lent")));
        QVERIFY(cleanMon.isFastDay);
        QCOMPARE(cleanMon.fastingLevel, QStringLiteral("strict"));

        const LiturgicalDay climacusSun = Liturgical::dayInfo(QDate(2026, 3, 22));
        QCOMPARE(climacusSun.feastName, QStringLiteral("Sunday of St. John Climacus"));
        QCOMPARE(climacusSun.suggestedIconKey, QStringLiteral("ladder"));
        QCOMPARE(Patristics::quoteForDate(QDate(2026, 3, 22), climacusSun).iconKey, QStringLiteral("ladder"));

        // Revised Julian vs Old Calendar Nativity (Dec 25 vs Jan 7).
        const LiturgicalDay newCalNativity = Liturgical::dayInfo(QDate(2026, 12, 25), CalendarStyle::RevisedJulian);
        QCOMPARE(newCalNativity.feastName, QStringLiteral("Nativity of Christ"));
        QVERIFY(!newCalNativity.isFastDay);

        const LiturgicalDay oldCalNativity = Liturgical::dayInfo(QDate(2026, 1, 7), CalendarStyle::OldCalendar);
        QCOMPARE(oldCalNativity.feastName, QStringLiteral("Nativity of Christ"));
        QVERIFY(!oldCalNativity.isFastDay);
    }

    void pomyanikRoundTripAndMutations() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        Backend backend(dir.path(), today);

        backend.addCommemoration(QStringLiteral("living"), QStringLiteral("Maria"), QStringLiteral("peace and joy"));
        backend.addCommemoration(QStringLiteral("in_need"), QStringLiteral("David"), QStringLiteral("healing"));
        backend.addCommemoration(QStringLiteral("departed"), QStringLiteral("Nicholas"), QString());
        QCOMPARE(backend.totalCommemorations(), 3);
        QCOMPARE(backend.livingList().size(), 1);
        QCOMPARE(backend.inNeedList().size(), 1);
        QCOMPARE(backend.departedList().size(), 1);

        backend.moveCommemoration(QStringLiteral("in_need"), 0, QStringLiteral("living"));
        QCOMPARE(backend.livingList().size(), 2);
        QCOMPARE(backend.inNeedList().size(), 0);

        // Reload in a fresh Backend to confirm commemorations.md persisted cleanly.
        Backend reloaded(dir.path(), today);
        QCOMPARE(reloaded.totalCommemorations(), 3);
        QCOMPARE(reloaded.livingList().size(), 2);
        QCOMPARE(reloaded.departedList().first().toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("Nicholas"));

        reloaded.removeCommemoration(QStringLiteral("living"), 0);
        QCOMPARE(reloaded.totalCommemorations(), 2);
    }

    void intercessionsMigratesLegacyCommemorationsFile() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        QVERIFY(write(dir.path() + "/commemorations.md",
                      "# Commemorations (Pomyanik)\n\n## For the Living\n- Sophia — peace\n"));

        Backend backend(dir.path(), today);
        QCOMPARE(backend.livingList().size(), 1);
        QCOMPARE(backend.livingList().first().toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("Sophia"));

        backend.addCommemoration(QStringLiteral("departed"), QStringLiteral("Peter"), QString());
        QVERIFY(QFileInfo::exists(dir.path() + "/intercessions.md"));
        Backend reloaded(dir.path(), today);
        QCOMPARE(reloaded.livingList().size(), 1);
        QCOMPARE(reloaded.departedList().size(), 1);
    }

    void customPromptsOverrideAndResetCleanly() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        Backend backend(dir.path(), today);
        QVERIFY(!backend.hasCustomPrompts());

        backend.setCustomPrompt(QStringLiteral("morningGratitude"), QStringLiteral("Name three blessings this morning."));
        QVERIFY(backend.hasCustomPrompts());
        QCOMPARE(backend.customPrompts().value(QStringLiteral("morningGratitude")).toString(),
                 QStringLiteral("Name three blessings this morning."));

        Backend reloaded(dir.path(), today);
        QCOMPARE(reloaded.customPrompts().value(QStringLiteral("morningGratitude")).toString(),
                 QStringLiteral("Name three blessings this morning."));

        reloaded.resetCustomPrompts();
        QVERIFY(!reloaded.hasCustomPrompts());
    }

    void customQuotesRoundTripAndCycleWithPatristics() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        Backend backend(dir.path(), today);
        backend.addCustomQuote(QStringLiteral("Refuse to hurry past a quiet moment."),
                               QStringLiteral("Fr. Nicholas"),
                               QStringLiteral("Parish Homily"));
        QCOMPARE(backend.customQuotes().size(), 1);
        QVERIFY(QFileInfo::exists(dir.path() + "/custom-quotes.md"));

        Backend reloaded(dir.path(), today);
        QCOMPARE(reloaded.customQuotes().size(), 1);

        bool reachedCustom = false;
        for (int i = 0; i < Patristics::quotes().size() + 2; ++i) {
            reloaded.cycleQuote();
            if (reloaded.quoteText() == QStringLiteral("Refuse to hurry past a quiet moment.")) {
                reachedCustom = true;
                break;
            }
        }
        QVERIFY(reachedCustom);

        reloaded.removeCustomQuote(0);
        QCOMPARE(reloaded.customQuotes().size(), 0);
    }

    void remindersWriteAndRemoveSystemdUnits() {
        QTemporaryDir dir;
        const QString fakeSystemctl = dir.path() + "/systemctl";
        QVERIFY(write(fakeSystemctl, "#!/bin/bash\necho \"$@\" >> '" + dir.path().toUtf8() + "/calls'\n"));
        QFile::setPermissions(fakeSystemctl, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

        const QString fakeNotify = dir.path() + "/notify-send";
        QVERIFY(write(fakeNotify, "#!/bin/bash\necho \"$@\" >> '" + dir.path().toUtf8() + "/notifies'\n"));
        QFile::setPermissions(fakeNotify, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

        ReminderManager mgr(dir.path() + "/units", fakeSystemctl, fakeNotify);
        QVERIFY(!mgr.apply(true, QStringLiteral("25:99"), false, QStringLiteral("21:00")));
        QVERIFY(!mgr.errorMessage().isEmpty());

        QVERIFY(mgr.apply(true, QStringLiteral("07:30"), true, QStringLiteral("21:00")));
        QVERIFY(QFileInfo::exists(dir.path() + "/units/nepsis-morning.timer"));
        QVERIFY(QFileInfo::exists(dir.path() + "/units/nepsis-morning.service"));
        QVERIFY(QFileInfo::exists(dir.path() + "/units/nepsis-evening.timer"));
        QVERIFY(QFileInfo::exists(dir.path() + "/units/nepsis-evening.service"));
        QTRY_VERIFY(lines(dir.path() + "/calls") >= 3);

        mgr.sendTestNotification(QStringLiteral("morning"));
        QTRY_COMPARE(lines(dir.path() + "/notifies"), 1);

        QVERIFY(mgr.apply(false, QStringLiteral("07:30"), false, QStringLiteral("21:00")));
        QVERIFY(!QFileInfo::exists(dir.path() + "/units/nepsis-morning.timer"));
        QVERIFY(!QFileInfo::exists(dir.path() + "/units/nepsis-evening.timer"));
        QTRY_VERIFY(lines(dir.path() + "/calls") >= 6);
    }

    void confessionPrepAggregationAndMarkConfessed() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        Backend backend(dir.path(), today);

        backend.toggleEveningState(QStringLiteral("restless"));
        backend.setEveningExamination(QStringLiteral("Spoke impatiently during a busy afternoon."));
        QVERIFY(backend.saveNow());

        backend.previousDay();
        backend.toggleMorningState(QStringLiteral("distracted"));
        backend.toggleEveningState(QStringLiteral("restless"));
        backend.setMorningWatchfulness(QStringLiteral("Guard against checking news."));
        backend.setEveningExamination(QStringLiteral("Lost stillness before dinner."));
        QVERIFY(backend.saveNow());

        backend.goToToday();
        QCOMPARE(backend.confessionItems().size(), 2);
        QCOMPARE(backend.confessionStateCounts().first().toMap().value(QStringLiteral("stateKey")).toString(),
                 QStringLiteral("restless"));
        QCOMPARE(backend.confessionStateCounts().first().toMap().value(QStringLiteral("count")).toInt(), 2);

        backend.setConfessionNotes(QStringLiteral("Impatience and distraction."));
        QVERIFY(backend.saveNow());
        const QString summary = backend.formatConfessionSummary();
        QVERIFY(summary.contains(QStringLiteral("Impatience and distraction.")));
        QVERIFY(summary.contains(QStringLiteral("Spoke impatiently")));

        // Marking confessed advances bookmark and clears notes, while preserving daily journal files.
        backend.markConfessedToday(true);
        QCOMPARE(backend.lastConfessionDate(), QStringLiteral("2026-12-21"));
        QVERIFY(backend.confessionNotes().isEmpty());
        QCOMPARE(backend.confessionItems().size(), 0);
        QCOMPARE(backend.totalEntries(), 2);
    }

    void miniCalendarFiltersAndPatternsSummary() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        Backend backend(dir.path(), today);

        // Today: began restless, ended peaceful, plus a reflection.
        backend.toggleMorningState(QStringLiteral("restless"));
        backend.toggleEveningState(QStringLiteral("peaceful"));
        backend.setReflectionBody(QStringLiteral("Quiet reflection for today."));
        QVERIFY(backend.saveNow());

        // One month ago: memory checkpoint.
        backend.selectDate(QStringLiteral("2026-11-21"));
        backend.toggleMorningState(QStringLiteral("grateful"));
        backend.setMorningGratitude(QStringLiteral("Grateful for autumn stillness."));
        QVERIFY(backend.saveNow());

        backend.goToToday();

        // Filter by reflection & state of the heart.
        backend.setHistoryFilter(QStringLiteral("reflection"));
        QCOMPARE(backend.entries().size(), 1);
        backend.setHistoryFilter(QStringLiteral("all"));
        backend.setStateFilter(QStringLiteral("grateful"));
        QCOMPARE(backend.entries().size(), 1);
        backend.setStateFilter(QString());
        QCOMPARE(backend.entries().size(), 2);

        // Mini calendar returns 42 day cells and marks Dec 21 correctly.
        const QVariantList cells = backend.calendarMonthDays(2026, 12);
        QCOMPARE(cells.size(), 42);
        bool foundToday = false;
        for (const QVariant &v : cells) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("dateIso")).toString() == QStringLiteral("2026-12-21")) {
                foundToday = true;
                QVERIFY(m.value(QStringLiteral("isToday")).toBool());
                QVERIFY(m.value(QStringLiteral("hasMorning")).toBool());
                QVERIFY(m.value(QStringLiteral("hasEvening")).toBool());
                QVERIFY(m.value(QStringLiteral("hasReflection")).toBool());
            }
        }
        QVERIFY(foundToday);

        // Patterns view: Morning -> Evening settling shift and 1-month memory.
        backend.setPatternsRange(QStringLiteral("all"));
        const QVariantMap patterns = backend.patternsData();
        QCOMPARE(patterns.value(QStringLiteral("daysPracticed")).toInt(), 2);
        QCOMPARE(patterns.value(QStringLiteral("unsettledDays")).toInt(), 1);
        QCOMPARE(patterns.value(QStringLiteral("settledByEvening")).toInt(), 1);
        QCOMPARE(patterns.value(QStringLiteral("memories")).toList().size(), 1);
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeFollowsTheTextSizeLive() {
        QTemporaryDir dir, config;
        const QString shell = config.filePath("shell.toml");
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/shell.toml", "[font]\nbase-size = 13\n"));
        Theme theme(dir.path(), nullptr, {}, {}, shell);
        QCOMPARE(theme.textSize(), 13);
        // The user's own file wins, and only its [font] table counts.
        QVERIFY(write(shell, "[bar]\nbase-size = 30\n\n[font]\nbase-size = 16 # larger\n"));
        QTRY_COMPARE(theme.textSize(), 16);
        QVERIFY(QFile::remove(shell));
        QTRY_COMPARE(theme.textSize(), 13);
    }

    void quietTextStaysReadable() {
        // Catppuccin Latte's soft foreground, and a plain dark theme.
        for (const QByteArray &colors : {QByteArray("background = \"#eff1f5\"\nforeground = \"#4c4f69\"\n"),
                                         QByteArray("background = \"#000000\"\nforeground = \"#fbfbf2\"\n")}) {
            QTemporaryDir dir;
            QVERIFY(QDir(dir.path()).mkpath("theme"));
            QVERIFY(write(dir.path() + "/theme/colors.toml", colors));
            Theme theme(dir.path());
            QVERIFY(Theme::contrast(theme.mutedText(), theme.background()) >= 4.5);
            QVERIFY(Theme::contrast(theme.secondaryText(), theme.background())
                    >= Theme::contrast(theme.mutedText(), theme.background()));
        }
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAnswersKeyboardAndPersistsJournal() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        const QDate today(2026, 12, 21);
        Backend backend(dir.path() + "/entries", today);

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // Verify the real Orthodox icon image loaded cleanly.
        auto *dailyIcon = item(window->contentItem(), "dailyIconImage");
        QVERIFY(dailyIcon);
        QCOMPARE(dailyIcon->property("status").toInt(), 1); // Image.Ready

        // Switch through Morning, Evening, and Reflection via Ctrl+1/2/3.
        QTest::keyClick(window, Qt::Key_1, Qt::ControlModifier);
        QCOMPARE(window->property("mode").toInt(), 0);
        QTest::keyClick(window, Qt::Key_2, Qt::ControlModifier);
        QCOMPARE(window->property("mode").toInt(), 1);
        QTest::keyClick(window, Qt::Key_3, Qt::ControlModifier);
        QCOMPARE(window->property("mode").toInt(), 2);
        QTest::keyClick(window, Qt::Key_1, Qt::ControlModifier);

        // Type into Morning Gratitude and persist via Ctrl+S.
        auto *editor = item(window->contentItem(), "morningGratitudeEditor");
        QVERIFY(editor);
        editor->forceActiveFocus();
        for (const char ch : QByteArray("Thankful for stillness"))
            QTest::keyClick(window, ch);
        // The saying steps back while writing, and returns when Escape puts the pen down.
        auto *saying = item(window->contentItem(), "quoteCard");
        QVERIFY(saying);
        QVERIFY(saying->property("compact").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(!editor->hasActiveFocus());
        QVERIFY(!saying->property("compact").toBool());
        QCOMPARE(window->property("serifFont").toString(), QString("EB Garamond"));
        QTest::keyClick(window, Qt::Key_S, Qt::ControlModifier);
        QCOMPARE(backend.morningGratitude(), QString("Thankful for stillness"));
        QVERIFY(QFileInfo::exists(dir.path() + "/entries/2026-12-21.md"));

        // Navigate to previous day and back to today; verify text reloads cleanly.
        QTest::keyClick(window, Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(backend.currentDate(), today.addDays(-1));
        QCOMPARE(editor->property("text").toString(), QString());
        QTest::keyClick(window, Qt::Key_T, Qt::ControlModifier);
        QCOMPARE(backend.currentDate(), today);
        QCOMPARE(editor->property("text").toString(), QString("Thankful for stillness"));

        // Open and close the Icon Contemplation lightbox via Ctrl+I and Escape.
        auto *lightbox = window->findChild<QObject *>("iconLightbox");
        QVERIFY(lightbox);
        QTest::keyClick(window, Qt::Key_I, Qt::ControlModifier);
        QTRY_VERIFY(lightbox->property("opened").toBool());
        // Space moves on to another icon, and it fills most of the window.
        const QString firstIcon = backend.iconKey();
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(backend.iconKey() != firstIcon);
        auto *contemplated = item(lightbox->property("contentItem").value<QQuickItem *>(), "contemplatedIcon");
        QVERIFY(contemplated);
        QVERIFY(contemplated->height() > window->height() * 0.7);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!lightbox->property("visible").toBool());

        // Switch through secondary sanctuary views (Intercessions, Confession, Patterns, Settings) and back with Esc.
        QTest::keyClick(window, Qt::Key_P, Qt::ControlModifier);
        QCOMPARE(window->property("activeView").toString(), QStringLiteral("intercessions"));
        QTest::keyClick(window, Qt::Key_K, Qt::ControlModifier);
        QCOMPARE(window->property("activeView").toString(), QStringLiteral("confession"));
        QTest::keyClick(window, Qt::Key_M, Qt::ControlModifier);
        QCOMPARE(window->property("activeView").toString(), QStringLiteral("patterns"));
        QTest::keyClick(window, Qt::Key_Comma, Qt::ControlModifier);
        QCOMPARE(window->property("activeView").toString(), QStringLiteral("settings"));
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(window->property("activeView").toString(), QStringLiteral("journal"));

        // Open and close keyboard shortcuts overlay via F1 and Escape.
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        // The weekday letters stand over their days.
        for (int column : {0, 3, 6}) {
            auto *weekday = item(window->contentItem(), QString("weekday_%1").arg(column));
            auto *day = item(window->contentItem(), QString("day_%1").arg(column));
            QVERIFY(weekday && day);
            QCOMPARE(weekday->mapToScene(QPointF(weekday->width() / 2, 0)).x(),
                     day->mapToScene(QPointF(day->width() / 2, 0)).x());
        }

        // Closing the search lets every day back into the list.
        auto *search = item(window->contentItem(), "searchField");
        QVERIFY(search);
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QVERIFY(search->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Z);
        backend.setStateFilter("heavy");
        QCOMPARE(backend.entries().size(), 0);
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(!search->isVisible());
        QCOMPARE(backend.entries().size(), 1);

        const auto type = [&](const QByteArray &text) {
            for (const char ch : text)
                QTest::keyClick(window, ch);
        };

        // A name and its note go into the commemoration book from the keyboard.
        QTest::keyClick(window, Qt::Key_P, Qt::ControlModifier);
        auto *name = item(window->contentItem(), "intercessionName_departed");
        auto *note = item(window->contentItem(), "intercessionNote_departed");
        QVERIFY(name && note && !note->isVisible());
        name->forceActiveFocus();
        type("Nicholas");
        QVERIFY(note->isVisible());
        note->forceActiveFocus();
        type("grandfather");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend.departedList().size(), 1);
        QCOMPARE(backend.departedList().first().toMap().value("note").toString(), QString("grandfather"));
        QVERIFY(item(window->contentItem(), "commemoration_departed_0"));

        // Past examinations stay folded until asked for, and fold on leaving.
        QTest::keyClick(window, Qt::Key_K, Qt::ControlModifier);
        auto *gathered = item(window->contentItem(), "gatheredExaminations");
        auto *toggle = item(window->contentItem(), "gatheredToggle");
        QVERIFY(gathered && toggle && !gathered->isVisible());
        QTest::mouseClick(window, Qt::LeftButton, {}, toggle->mapToScene(QPointF(5, 5)).toPoint());
        QVERIFY(gathered->isVisible());
        QTest::keyClick(window, Qt::Key_Escape);
        QTest::keyClick(window, Qt::Key_K, Qt::ControlModifier);
        QVERIFY(!gathered->isVisible());

        // Resetting the prompts also clears a field the user has typed in.
        QTest::keyClick(window, Qt::Key_Comma, Qt::ControlModifier);
        auto *prompt = item(window->contentItem(), "customPrompt_morningGratitude");
        QVERIFY(prompt);
        prompt->forceActiveFocus();
        type("What is good");
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(backend.hasCustomPrompts());
        prompt->setFocus(false);
        window->contentItem()->forceActiveFocus();
        backend.resetCustomPrompts();
        QCOMPARE(prompt->property("text").toString(), QString());
        QTest::keyClick(window, Qt::Key_Escape);

        // In the narrowest window every view is still reachable, from a drawer.
        auto *sidebar = item(window->contentItem(), "historySidebar");
        QVERIFY(sidebar && sidebar->isVisible());
        window->resize(window->minimumWidth(), 800);
        QTRY_VERIFY(!sidebar->isVisible());
        for (const QString name : {"Intercessions", "Confession", "Patterns", "Settings", "Journal"}) {
            QTest::keyClick(window, Qt::Key_B, Qt::ControlModifier);
            QVERIFY(sidebar->isVisible());
            QTRY_COMPARE(window->property("drawerSlide").toDouble(), 0.0);
            auto *nav = item(window->contentItem(), "nav" + name);
            QVERIFY(nav);
            QTest::mouseClick(window, Qt::LeftButton, {}, nav->mapToScene(QPointF(20, nav->height() / 2)).toPoint());
            QCOMPARE(window->property("activeView").toString(), name.toLower());
            QTRY_VERIFY(!sidebar->isVisible());
        }
        QTest::keyClick(window, Qt::Key_B, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!sidebar->isVisible());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(NepsisTests)
#include "nepsis_tests.moc"
