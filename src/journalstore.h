#pragma once

#include "liturgical.h"
#include "sayings.h"
#include "textfile.h"

#include <QDate>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

struct JournalEntry {
    QDate date;

    // The day's saying, kept in its file whole: what was read that day stays
    // with it when the app's own sayings change.
    int quoteId = 0;
    QString quoteText;
    QString quoteAuthor;
    QString quoteSource;
    QString iconKey;
    QStringList extraFrontmatterLines;

    QStringList morningStates;
    QStringList eveningStates;
    // Which of the eight thoughts there was to guard against, and which came.
    QStringList morningThoughts;
    QStringList eveningThoughts;

    QString morningGratitude;
    QString morningWatchfulness;
    QString morningIntention;

    QString eveningThanksgiving;
    QString eveningExamination;
    QString eveningEntrusting;

    // Beside the Fathers' words for a day of the fast.
    QString throughTheFast;

    QString reflectionPrompt;
    QString reflectionBody;

    // What someone wrote in the file by hand outside the app's headings: above
    // them all, or under Morning or Evening before the first question. It is
    // kept where it was, word for word.
    QString aboveHeadings;
    QString underMorning;
    QString underEvening;

    // Why the day's file couldn't be read. Such an entry only stands in for the
    // file, and is never saved over it.
    QString fileProblem;

    void setQuote(const PatristicQuote &quote);

    bool hasMorning() const;
    bool hasEvening() const;
    bool hasReflection() const;
    bool hasContent() const;
    QString otherText() const;
    int wordCount() const;
    // A few of its words, for the list of days.
    QString excerpt() const;

    QString toMarkdown() const;
    // The day comes from `date`, the file's name. A date inside the file counts
    // only without one: a day copied to start another still holds the old date.
    static JournalEntry fromMarkdown(const QDate &date, const QString &markdown,
                                     CalendarStyle style = CalendarStyle::RevisedJulian);
};

// Enough to tell whether a day's file has changed without reading it.
struct FileStamp {
    qint64 size = 0;
    qint64 modified = 0;
    bool operator==(const FileStamp &other) const { return size == other.size && modified == other.modified; }
};
using JournalStamps = QHash<QDate, FileStamp>;

// The days that are new or have changed, and what the folder holds now.
struct JournalChanges {
    JournalStamps stamps;
    QVector<JournalEntry> entries;
};

class JournalStore {
public:
    explicit JournalStore(const QString &directory = defaultDirectory());

    static QString defaultDirectory();
    QString directory() const { return m_directory; }
    // Where everything else is kept: beside the folder of the days.
    QString metadataDirectory() const;
    // Up to version 0.3 the first start, which found no folder, saved these
    // among the days, where no later one looked for them.
    void bringBackMisplaced() const;
    QString filePathForDate(const QDate &date) const;
    // The day a file is for, or no date when its name isn't a day's.
    static QDate dayOf(const QString &fileName);
    bool exists(const QDate &date) const;

    JournalEntry load(const QDate &date, CalendarStyle style = CalendarStyle::RevisedJulian) const;
    // The entry in a day's file that has been read already.
    static JournalEntry entryIn(const TextFile &file, const QDate &date, CalendarStyle style);
    bool save(const JournalEntry &entry, QString *errorMessage = nullptr) const;
    // What saving an entry leaves on the disk: no file at all for an empty one.
    static TextFile fileFor(const JournalEntry &entry);
    // Reads only the days that differ from `known`, so with none it reads all.
    JournalChanges changesSince(const JournalStamps &known, CalendarStyle style) const;
    FileStamp stamp(const QDate &date) const;

    static int calculateStreak(const QVector<JournalEntry> &entries,
                               const QDate &today = QDate::currentDate());
    static int calculateLongestStreak(const QVector<JournalEntry> &entries);

private:
    QString m_directory;
};
