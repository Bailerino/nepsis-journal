#include "journalstore.h"
#include "patristics.h"
#include "thoughts.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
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

QString formatList(const QStringList &marked) {
    return QStringLiteral("[") + marked.join(QStringLiteral(", ")) + QStringLiteral("]");
}

QStringList parseList(QString raw, const QStringList &chips) {
    raw = raw.trimmed();
    if (raw.startsWith('['))
        raw.remove(0, 1);
    if (raw.endsWith(']'))
        raw.chop(1);

    // A word of the user's own stays, though the page has no chip for it.
    QStringList result;
    for (const QString &part : raw.split(',', Qt::SkipEmptyParts)) {
        const QString item = unescapeYaml(part);
        const QString known = item.toLower();
        const QString kept = chips.contains(known) ? known : item;
        if (!kept.isEmpty() && !result.contains(kept))
            result << kept;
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

JournalEntry emptyEntryForDate(const QDate &date, CalendarStyle style = CalendarStyle::RevisedJulian) {
    JournalEntry entry;
    entry.date = date;
    entry.setQuote(Sayings::forDay(date, style));
    entry.reflectionPrompt = Patristics::promptForDate(date);
    return entry;
}

// The chips marked on a day, by the names its file has them under.
struct MarkedList {
    const char *key;
    QStringList JournalEntry::*marked;
    QStringList chips;
};

const MarkedList *markedListNamed(const QString &key) {
    static const MarkedList lists[] = {
        {"morning_states", &JournalEntry::morningStates, Patristics::canonicalStates()},
        {"evening_states", &JournalEntry::eveningStates, Patristics::canonicalStates()},
        {"morning_thoughts", &JournalEntry::morningThoughts, Thoughts::keys()},
        {"evening_thoughts", &JournalEntry::eveningThoughts, Thoughts::keys()},
    };
    for (const MarkedList &list : lists) {
        if (key == QLatin1String(list.key))
            return &list;
    }
    return nullptr;
}

// The app's own headings, however they are capitalised by hand. Empty for any
// other heading, which belongs to whatever text it stands in.
QString sectionNamed(const QString &heading) {
    for (const char *name : {"Morning", "Evening", "Through the Fast", "Reflection"}) {
        if (heading.compare(QLatin1String(name), Qt::CaseInsensitive) == 0)
            return QString::fromLatin1(name);
    }
    return {};
}

// The answer a "### " heading opens within a section, or none.
QString JournalEntry::*answerNamed(const QString &section, const QString &heading) {
    struct Answer {
        const char *section;
        const char *heading;
        QString JournalEntry::*text;
    };
    static const Answer answers[] = {
        {"Morning", "Gratitude", &JournalEntry::morningGratitude},
        {"Morning", "Watchfulness", &JournalEntry::morningWatchfulness},
        {"Morning", "Intention", &JournalEntry::morningIntention},
        {"Evening", "Thanksgiving", &JournalEntry::eveningThanksgiving},
        {"Evening", "Examination", &JournalEntry::eveningExamination},
        {"Evening", "Entrusting", &JournalEntry::eveningEntrusting},
    };
    for (const Answer &answer : answers) {
        if (section == QLatin1String(answer.section)
            && heading.compare(QLatin1String(answer.heading), Qt::CaseInsensitive) == 0)
            return answer.text;
    }
    return nullptr;
}

// A heading written twice gives its answer both texts.
void append(QString &text, const QString &more) {
    if (text.isEmpty())
        text = more;
    else if (!more.isEmpty())
        text += QStringLiteral("\n\n") + more;
}

} // namespace

void JournalEntry::setQuote(const PatristicQuote &quote) {
    quoteId = quote.id;
    quoteText = quote.text;
    quoteAuthor = quote.author;
    quoteSource = quote.source;
    iconKey = quote.iconKey;
}

bool JournalEntry::hasMorning() const {
    return !morningStates.isEmpty()
        || !morningThoughts.isEmpty()
        || !morningGratitude.trimmed().isEmpty()
        || !morningWatchfulness.trimmed().isEmpty()
        || !morningIntention.trimmed().isEmpty()
        || !underMorning.trimmed().isEmpty();
}

bool JournalEntry::hasEvening() const {
    return !eveningStates.isEmpty()
        || !eveningThoughts.isEmpty()
        || !eveningThanksgiving.trimmed().isEmpty()
        || !eveningExamination.trimmed().isEmpty()
        || !eveningEntrusting.trimmed().isEmpty()
        || !underEvening.trimmed().isEmpty();
}

bool JournalEntry::hasReflection() const {
    return !reflectionBody.trimmed().isEmpty();
}

bool JournalEntry::hasContent() const {
    return hasMorning() || hasEvening() || hasReflection() || !throughTheFast.trimmed().isEmpty() || !otherText().isEmpty();
}

QString JournalEntry::otherText() const {
    QString text = aboveHeadings;
    append(text, underMorning);
    append(text, underEvening);
    return text.trimmed();
}

int JournalEntry::wordCount() const {
    return countWords(morningGratitude)
         + countWords(morningWatchfulness)
         + countWords(morningIntention)
         + countWords(eveningThanksgiving)
         + countWords(eveningExamination)
         + countWords(eveningEntrusting)
         + countWords(throughTheFast)
         + countWords(reflectionBody)
         + countWords(otherText());
}

QString JournalEntry::excerpt() const {
    // The list of days is in sight of anyone nearby, so it doesn't tell what is
    // kept for confession: what there was to guard against, and what came.
    const QStringList candidates = {
        morningGratitude,
        morningIntention,
        eveningThanksgiving,
        eveningEntrusting,
        throughTheFast,
        reflectionBody,
        otherText(),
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
    out += QStringLiteral("morning_states: ") + formatList(morningStates) + QStringLiteral("\n");
    out += QStringLiteral("evening_states: ") + formatList(eveningStates) + QStringLiteral("\n");
    if (!morningThoughts.isEmpty())
        out += QStringLiteral("morning_thoughts: ") + formatList(morningThoughts) + QStringLiteral("\n");
    if (!eveningThoughts.isEmpty())
        out += QStringLiteral("evening_thoughts: ") + formatList(eveningThoughts) + QStringLiteral("\n");
    out += QStringLiteral("quote_id: ") + QString::number(quoteId) + QStringLiteral("\n");
    out += QStringLiteral("icon: ") + escapeYaml(iconKey) + QStringLiteral("\n");
    out += QStringLiteral("quote_text: ") + escapeYaml(quoteText) + QStringLiteral("\n");
    out += QStringLiteral("quote_author: ") + escapeYaml(quoteAuthor) + QStringLiteral("\n");
    out += QStringLiteral("quote_source: ") + escapeYaml(quoteSource) + QStringLiteral("\n");
    out += QStringLiteral("reflection_prompt: ") + escapeYaml(reflectionPrompt) + QStringLiteral("\n");
    for (const QString &extra : extraFrontmatterLines) {
        if (!extra.trimmed().isEmpty())
            out += extra + QStringLiteral("\n");
    }
    out += QStringLiteral("---\n\n");
    if (!aboveHeadings.isEmpty())
        out += aboveHeadings + QStringLiteral("\n\n");

    out += QStringLiteral("## Morning\n\n");
    if (!underMorning.isEmpty())
        out += underMorning + QStringLiteral("\n\n");
    out += QStringLiteral("### Gratitude\n") + normalizeSectionBody(morningGratitude) + QStringLiteral("\n\n");
    out += QStringLiteral("### Watchfulness\n") + normalizeSectionBody(morningWatchfulness) + QStringLiteral("\n\n");
    out += QStringLiteral("### Intention\n") + normalizeSectionBody(morningIntention) + QStringLiteral("\n\n");

    out += QStringLiteral("## Evening\n\n");
    if (!underEvening.isEmpty())
        out += underEvening + QStringLiteral("\n\n");
    out += QStringLiteral("### Thanksgiving\n") + normalizeSectionBody(eveningThanksgiving) + QStringLiteral("\n\n");
    out += QStringLiteral("### Examination\n") + normalizeSectionBody(eveningExamination) + QStringLiteral("\n\n");
    out += QStringLiteral("### Entrusting\n") + normalizeSectionBody(eveningEntrusting) + QStringLiteral("\n\n");

    // Only the fasts have it, so any other day's file says nothing of it.
    if (!throughTheFast.trimmed().isEmpty())
        out += QStringLiteral("## Through the Fast\n\n") + normalizeSectionBody(throughTheFast) + QStringLiteral("\n\n");

    out += QStringLiteral("## Reflection\n\n");
    out += normalizeSectionBody(reflectionBody) + QStringLiteral("\n");

    return out;
}

JournalEntry JournalEntry::fromMarkdown(const QDate &date, const QString &markdown, CalendarStyle style) {
    JournalEntry entry = emptyEntryForDate(date, style);
    QString text = markdown;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));

    QString body = text;
    if (text.startsWith(QStringLiteral("---\n"))) {
        // The closing line may be the file's last, with nothing after it.
        const qsizetype end = (text + '\n').indexOf(QStringLiteral("\n---\n"), 3);
        if (end != -1) {
            const QStringList front = text.mid(4, end - 4).split('\n');
            body = text.mid(end + 5);
            for (qsizetype i = 0; i < front.size(); ++i) {
                const QString line = front[i];
                const qsizetype colon = line.indexOf(':');
                // Indented lines belong to a value of the user's own.
                if (colon <= 0 || line.front().isSpace()) {
                    if (!line.trimmed().isEmpty())
                        entry.extraFrontmatterLines << line;
                    continue;
                }
                const QString key = line.left(colon).trimmed();
                QString value = line.mid(colon + 1).trimmed();
                const MarkedList *list = markedListNamed(key);
                // Obsidian writes a list as one "- item" line for each.
                while (list && i + 1 < front.size() && front[i + 1].trimmed().startsWith(QStringLiteral("- ")))
                    value += QStringLiteral(",") + front[++i].trimmed().mid(2);
                if (list) {
                    entry.*(list->marked) = parseList(value, list->chips);
                } else if (key == QStringLiteral("date")) {
                    const QDate parsed = QDate::fromString(unescapeYaml(value), Qt::ISODate);
                    if (parsed.isValid() && !entry.date.isValid())
                        entry.date = parsed;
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
                } else {
                    entry.extraFrontmatterLines << line;
                }
            }
        }
    }

    // Text goes to the last of the app's headings above it, and to
    // aboveHeadings, underMorning or underEvening before there is one.
    QString section;
    QString JournalEntry::*into = &JournalEntry::aboveHeadings;
    QStringList buffer;
    auto flush = [&] {
        append(entry.*into, normalizeSectionBody(buffer.join('\n')));
        buffer.clear();
    };

    for (const QString &line : body.split('\n')) {
        // Reflection is always the final section, so any Markdown headings
        // inside a user's reflection belong verbatim to reflectionBody.
        if (section == QStringLiteral("Reflection")) {
            buffer << line;
            continue;
        }
        if (line.startsWith(QStringLiteral("## "))) {
            const QString opened = sectionNamed(line.mid(3).trimmed());
            if (!opened.isEmpty()) {
                flush();
                section = opened;
                into = section == QStringLiteral("Morning")    ? &JournalEntry::underMorning
                     : section == QStringLiteral("Evening")    ? &JournalEntry::underEvening
                     : section == QStringLiteral("Reflection") ? &JournalEntry::reflectionBody
                                                               : &JournalEntry::throughTheFast;
                continue;
            }
        } else if (line.startsWith(QStringLiteral("### "))) {
            if (const auto answer = answerNamed(section, line.mid(4).trimmed())) {
                flush();
                into = answer;
                continue;
            }
        }
        buffer << line;
    }
    flush();

    return entry;
}

JournalStore::JournalStore(const QString &directory)
    : m_directory(directory) {}

QString JournalStore::defaultDirectory() {
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return base + QStringLiteral("/entries");
}

// By the folder's name alone: the first time Nepsis is opened there is no folder
// yet, and what is saved then has to be found again.
QString JournalStore::metadataDirectory() const {
    const QFileInfo days(QDir(m_directory).absolutePath());
    return days.fileName() == QStringLiteral("entries") ? days.absolutePath() : m_directory;
}

void JournalStore::bringBackMisplaced() const {
    // Renaming never replaces a file that is there already.
    for (const char *name : {"nepsis.json", "intercessions.md", "commemorations.md", "custom-quotes.md", "confession-prep.md"})
        QFile::rename(m_directory + '/' + name, metadataDirectory() + '/' + name);
}

QString JournalStore::filePathForDate(const QDate &date) const {
    return m_directory + QStringLiteral("/") + date.toString(Qt::ISODate) + QStringLiteral(".md");
}

QDate JournalStore::dayOf(const QString &fileName) {
    const QDate date = QDate::fromString(fileName.left(10), Qt::ISODate);
    // Qt also reads 2026.12.22, which would be saved under another name.
    return fileName == date.toString(Qt::ISODate) + QStringLiteral(".md") ? date : QDate();
}

bool JournalStore::exists(const QDate &date) const {
    return QFileInfo::exists(filePathForDate(date));
}

JournalEntry JournalStore::load(const QDate &date, CalendarStyle style) const {
    return entryIn(TextFile::read(filePathForDate(date)), date, style);
}

JournalEntry JournalStore::entryIn(const TextFile &file, const QDate &date, CalendarStyle style) {
    if (file.state == TextFile::Readable)
        return JournalEntry::fromMarkdown(date, file.text, style);
    JournalEntry entry = emptyEntryForDate(date, style);
    entry.fileProblem = file.problem;
    return entry;
}

bool JournalStore::save(const JournalEntry &entry, QString *errorMessage) const {
    if (!entry.date.isValid()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Invalid journal date.");
        return false;
    }

    if (!entry.fileProblem.isEmpty()) {
        if (errorMessage)
            *errorMessage = entry.fileProblem;
        return false;
    }

    const QString path = filePathForDate(entry.date);
    const TextFile file = fileFor(entry);
    if (file.state == TextFile::Readable)
        return TextFile::write(path, file.bytes, errorMessage);
    QFile old(path);
    if (old.exists() && !old.remove()) {
        if (errorMessage)
            *errorMessage = old.errorString();
        return false;
    }
    return true;
}

TextFile JournalStore::fileFor(const JournalEntry &entry) {
    TextFile file;
    // No ghost files for days the user only looked at, and none left behind for
    // one they cleared, unless it still holds tags of theirs.
    if (!entry.hasContent() && entry.extraFrontmatterLines.isEmpty())
        return file;
    file.state = TextFile::Readable;
    file.text = entry.toMarkdown();
    file.bytes = file.text.toUtf8();
    return file;
}

JournalChanges JournalStore::changesSince(const JournalStamps &known, CalendarStyle style) const {
    JournalChanges changes;
    for (const QFileInfo &info : QDir(m_directory).entryInfoList({QStringLiteral("*.md")}, QDir::Files)) {
        const QDate date = dayOf(info.fileName());
        if (!date.isValid())
            continue;
        const FileStamp now{info.size(), info.lastModified().toMSecsSinceEpoch()};
        changes.stamps.insert(date, now);
        if (const auto before = known.constFind(date); before == known.cend() || !(*before == now))
            changes.entries.append(load(date, style));
    }
    return changes;
}

FileStamp JournalStore::stamp(const QDate &date) const {
    const QFileInfo info(filePathForDate(date));
    return {info.size(), info.lastModified().toMSecsSinceEpoch()};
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

int JournalStore::calculateLongestStreak(const QVector<JournalEntry> &entries) {
    QList<QDate> dates;
    QSet<QDate> seen;
    for (const auto &entry : entries) {
        if (entry.date.isValid() && entry.hasContent() && !seen.contains(entry.date)) {
            seen.insert(entry.date);
            dates.append(entry.date);
        }
    }
    if (dates.isEmpty())
        return 0;
    std::sort(dates.begin(), dates.end());
    int best = 1;
    int run = 1;
    for (int i = 1; i < dates.size(); ++i) {
        if (dates[i - 1].daysTo(dates[i]) == 1) {
            ++run;
            if (run > best)
                best = run;
        } else {
            run = 1;
        }
    }
    return best;
}
