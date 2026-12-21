#include "journalstore.h"
#include "patristics.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <algorithm>

namespace {

QString escapeYaml(const QString &value) {
    QString escaped = value;
    escaped.replace('\\', QStringLiteral("\\\\"));
    escaped.replace('"', QStringLiteral("\\\""));
    escaped.replace('\n', QStringLiteral(" "));
    return QStringLiteral("\"") + escaped + QStringLiteral("\"");
}

QString unescapeYaml(QString value) {
    value = value.trimmed();
    if (value.size() >= 2 && value.startsWith('"') && value.endsWith('"')) {
        value = value.mid(1, value.size() - 2);
        value.replace(QStringLiteral("\\\""), QStringLiteral("\""));
        value.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
    } else if (value.size() >= 2 && value.startsWith('\'') && value.endsWith('\'')) {
        value = value.mid(1, value.size() - 2);
    }
    return value;
}

QString formatStateList(const QStringList &states) {
    return QStringLiteral("[") + states.join(QStringLiteral(", ")) + QStringLiteral("]");
}

QStringList parseStateList(QString raw) {
    raw = raw.trimmed();
    if (raw.startsWith('['))
        raw.remove(0, 1);
    if (raw.endsWith(']'))
        raw.chop(1);

    const QStringList valid = Patristics::canonicalStates();
    QStringList result;
    for (const QString &part : raw.split(',', Qt::SkipEmptyParts)) {
        const QString item = unescapeYaml(part).toLower();
        if (valid.contains(item) && !result.contains(item))
            result << item;
    }
    return result;
}

int countWords(const QString &text) {
    static const QRegularExpression wordRe(QStringLiteral("\\S+"));
    int count = 0;
    for (auto it = wordRe.globalMatch(text); it.hasNext(); it.next())
        ++count;
    return count;
}

QString normalizeSectionBody(QString text) {
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    while (text.startsWith('\n'))
        text.remove(0, 1);
    while (text.endsWith('\n'))
        text.chop(1);
    return text;
}

JournalEntry emptyEntryForDate(const QDate &date) {
    JournalEntry entry;
    entry.date = date;
    const PatristicQuote quote = Patristics::quoteForDate(date);
    entry.quoteId = quote.id;
    entry.quoteText = quote.text;
    entry.quoteAuthor = quote.author;
    entry.quoteSource = quote.source;
    entry.iconKey = quote.iconKey;
    entry.reflectionPrompt = Patristics::promptForDate(date);
    return entry;
}

} // namespace

bool JournalEntry::hasMorning() const {
    return !morningStates.isEmpty()
        || !morningGratitude.trimmed().isEmpty()
        || !morningWatchfulness.trimmed().isEmpty()
        || !morningIntention.trimmed().isEmpty();
}

bool JournalEntry::hasEvening() const {
    return !eveningStates.isEmpty()
        || !eveningThanksgiving.trimmed().isEmpty()
        || !eveningExamination.trimmed().isEmpty()
        || !eveningEntrusting.trimmed().isEmpty();
}

bool JournalEntry::hasReflection() const {
    return !reflectionBody.trimmed().isEmpty();
}

bool JournalEntry::hasContent() const {
    return hasMorning() || hasEvening() || hasReflection();
}

int JournalEntry::wordCount() const {
    return countWords(morningGratitude)
         + countWords(morningWatchfulness)
         + countWords(morningIntention)
         + countWords(eveningThanksgiving)
         + countWords(eveningExamination)
         + countWords(eveningEntrusting)
         + countWords(reflectionBody);
}

QString JournalEntry::excerpt() const {
    const QStringList candidates = {
        morningGratitude,
        morningWatchfulness,
        morningIntention,
        eveningThanksgiving,
        eveningExamination,
        eveningEntrusting,
        reflectionBody,
    };
    for (const QString &candidate : candidates) {
        QString cleaned = candidate.simplified();
        if (!cleaned.isEmpty()) {
            if (cleaned.size() > 96)
                cleaned = cleaned.left(95).trimmed() + QStringLiteral("…");
            return cleaned;
        }
    }
    return {};
}

QString JournalEntry::toMarkdown() const {
    QString out;
    out += QStringLiteral("---\n");
    out += QStringLiteral("date: ") + date.toString(Qt::ISODate) + QStringLiteral("\n");
    out += QStringLiteral("morning_states: ") + formatStateList(morningStates) + QStringLiteral("\n");
    out += QStringLiteral("evening_states: ") + formatStateList(eveningStates) + QStringLiteral("\n");
    out += QStringLiteral("quote_id: ") + QString::number(quoteId) + QStringLiteral("\n");
    out += QStringLiteral("icon: ") + escapeYaml(iconKey) + QStringLiteral("\n");
    out += QStringLiteral("quote_text: ") + escapeYaml(quoteText) + QStringLiteral("\n");
    out += QStringLiteral("quote_author: ") + escapeYaml(quoteAuthor) + QStringLiteral("\n");
    out += QStringLiteral("quote_source: ") + escapeYaml(quoteSource) + QStringLiteral("\n");
    out += QStringLiteral("reflection_prompt: ") + escapeYaml(reflectionPrompt) + QStringLiteral("\n");
    out += QStringLiteral("---\n\n");

    out += QStringLiteral("## Morning\n\n");
    out += QStringLiteral("### Gratitude\n") + normalizeSectionBody(morningGratitude) + QStringLiteral("\n\n");
    out += QStringLiteral("### Watchfulness\n") + normalizeSectionBody(morningWatchfulness) + QStringLiteral("\n\n");
    out += QStringLiteral("### Intention\n") + normalizeSectionBody(morningIntention) + QStringLiteral("\n\n");

    out += QStringLiteral("## Evening\n\n");
    out += QStringLiteral("### Thanksgiving\n") + normalizeSectionBody(eveningThanksgiving) + QStringLiteral("\n\n");
    out += QStringLiteral("### Examination\n") + normalizeSectionBody(eveningExamination) + QStringLiteral("\n\n");
    out += QStringLiteral("### Entrusting\n") + normalizeSectionBody(eveningEntrusting) + QStringLiteral("\n\n");

    out += QStringLiteral("## Reflection\n\n");
    out += normalizeSectionBody(reflectionBody) + QStringLiteral("\n");

    return out;
}

JournalEntry JournalEntry::fromMarkdown(const QDate &date, const QString &markdown) {
    JournalEntry entry = emptyEntryForDate(date);
    QString text = markdown;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));

    QString body = text;
    if (text.startsWith(QStringLiteral("---\n"))) {
        const qsizetype end = text.indexOf(QStringLiteral("\n---\n"), 4);
        if (end != -1) {
            const QString front = text.mid(4, end - 4);
            body = text.mid(end + 5);
            for (const QString &line : front.split('\n')) {
                const qsizetype colon = line.indexOf(':');
                if (colon <= 0)
                    continue;
                const QString key = line.left(colon).trimmed();
                const QString value = line.mid(colon + 1).trimmed();
                if (key == QStringLiteral("date")) {
                    const QDate parsed = QDate::fromString(unescapeYaml(value), Qt::ISODate);
                    if (parsed.isValid())
                        entry.date = parsed;
                } else if (key == QStringLiteral("morning_states")) {
                    entry.morningStates = parseStateList(value);
                } else if (key == QStringLiteral("evening_states")) {
                    entry.eveningStates = parseStateList(value);
                } else if (key == QStringLiteral("quote_id")) {
                    bool ok = false;
                    const int id = value.toInt(&ok);
                    if (ok)
                        entry.quoteId = id;
                } else if (key == QStringLiteral("icon")) {
                    const QString keyVal = unescapeYaml(value);
                    if (!keyVal.isEmpty())
                        entry.iconKey = keyVal;
                } else if (key == QStringLiteral("quote_text")) {
                    const QString val = unescapeYaml(value);
                    if (!val.isEmpty())
                        entry.quoteText = val;
                } else if (key == QStringLiteral("quote_author")) {
                    const QString val = unescapeYaml(value);
                    if (!val.isEmpty())
                        entry.quoteAuthor = val;
                } else if (key == QStringLiteral("quote_source")) {
                    const QString val = unescapeYaml(value);
                    if (!val.isEmpty())
                        entry.quoteSource = val;
                } else if (key == QStringLiteral("reflection_prompt")) {
                    const QString val = unescapeYaml(value);
                    if (!val.isEmpty())
                        entry.reflectionPrompt = val;
                }
            }
        }
    }

    QString currentH2;
    QString currentH3;
    QStringList buffer;

    auto flushSection = [&] {
        const QString content = normalizeSectionBody(buffer.join('\n'));
        buffer.clear();
        if (currentH2 == QStringLiteral("Morning")) {
            if (currentH3 == QStringLiteral("Gratitude"))
                entry.morningGratitude = content;
            else if (currentH3 == QStringLiteral("Watchfulness"))
                entry.morningWatchfulness = content;
            else if (currentH3 == QStringLiteral("Intention"))
                entry.morningIntention = content;
        } else if (currentH2 == QStringLiteral("Evening")) {
            if (currentH3 == QStringLiteral("Thanksgiving"))
                entry.eveningThanksgiving = content;
            else if (currentH3 == QStringLiteral("Examination"))
                entry.eveningExamination = content;
            else if (currentH3 == QStringLiteral("Entrusting"))
                entry.eveningEntrusting = content;
        } else if (currentH2 == QStringLiteral("Reflection")) {
            entry.reflectionBody = content;
        }
    };

    for (const QString &line : body.split('\n')) {
        if (line.startsWith(QStringLiteral("## "))) {
            flushSection();
            currentH2 = line.mid(3).trimmed();
            currentH3.clear();
        } else if (line.startsWith(QStringLiteral("### ")) && currentH2 != QStringLiteral("Reflection")) {
            flushSection();
            currentH3 = line.mid(4).trimmed();
        } else {
            buffer << line;
        }
    }
    flushSection();

    return entry;
}

JournalStore::JournalStore(const QString &directory)
    : m_directory(directory) {}

QString JournalStore::defaultDirectory() {
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return base + QStringLiteral("/entries");
}

QString JournalStore::filePathForDate(const QDate &date) const {
    return m_directory + QStringLiteral("/") + date.toString(Qt::ISODate) + QStringLiteral(".md");
}

bool JournalStore::exists(const QDate &date) const {
    return QFileInfo::exists(filePathForDate(date));
}

JournalEntry JournalStore::load(const QDate &date) const {
    const QString path = filePathForDate(date);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return emptyEntryForDate(date);
    return JournalEntry::fromMarkdown(date, QString::fromUtf8(file.readAll()));
}

bool JournalStore::save(const JournalEntry &entry, QString *errorMessage) const {
    if (!entry.date.isValid()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Invalid journal date.");
        return false;
    }

    const QString path = filePathForDate(entry.date);
    // Do not create empty ghost files for dates the user only browsed past.
    if (!entry.hasContent()) {
        if (QFileInfo::exists(path)) {
            if (!QFile::remove(path)) {
                if (errorMessage)
                    *errorMessage = QStringLiteral("Could not remove cleared entry.");
                return false;
            }
        }
        return true;
    }

    if (!QDir().mkpath(m_directory)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Could not create journal folder: ") + m_directory;
        return false;
    }

    // Atomic replacement via QSaveFile; disable direct fallback so a failure
    // never truncates an existing reflection.
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage)
            *errorMessage = file.errorString();
        return false;
    }

    const QByteArray bytes = entry.toMarkdown().toUtf8();
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (errorMessage)
            *errorMessage = file.errorString();
        return false;
    }
    return true;
}

QVector<JournalEntry> JournalStore::loadAll() const {
    QVector<JournalEntry> entries;
    QDir dir(m_directory);
    if (!dir.exists())
        return entries;

    static const QRegularExpression dateFileRe(QStringLiteral("^(\\d{4}-\\d{2}-\\d{2})\\.md$"));
    for (const QFileInfo &info : dir.entryInfoList({QStringLiteral("*.md")}, QDir::Files)) {
        const auto match = dateFileRe.match(info.fileName());
        if (!match.hasMatch())
            continue;
        const QDate date = QDate::fromString(match.captured(1), Qt::ISODate);
        if (!date.isValid())
            continue;
        const JournalEntry entry = load(date);
        if (entry.hasContent())
            entries.append(entry);
    }

    std::sort(entries.begin(), entries.end(), [](const JournalEntry &a, const JournalEntry &b) {
        return a.date > b.date;
    });
    return entries;
}

int JournalStore::calculateStreak(const QVector<JournalEntry> &entries, const QDate &today) {
    QSet<QDate> dates;
    for (const auto &entry : entries) {
        if (entry.date.isValid() && entry.hasContent())
            dates.insert(entry.date);
    }
    if (dates.isEmpty())
        return 0;

    // A streak stays alive if today has an entry, or if today hasn't been
    // written yet but yesterday has.
    QDate cursor = dates.contains(today) ? today : today.addDays(-1);
    int streak = 0;
    while (dates.contains(cursor)) {
        ++streak;
        cursor = cursor.addDays(-1);
    }
    return streak;
}
