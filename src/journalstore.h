#pragma once

#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

struct JournalEntry {
    QDate date;

    int quoteId = 0;
    QString quoteText;
    QString quoteAuthor;
    QString quoteSource;
    QString iconKey;

    QStringList morningStates;
    QStringList eveningStates;

    QString morningGratitude;
    QString morningWatchfulness;
    QString morningIntention;

    QString eveningThanksgiving;
    QString eveningExamination;
    QString eveningEntrusting;

    QString reflectionPrompt;
    QString reflectionBody;

    bool hasMorning() const;
    bool hasEvening() const;
    bool hasReflection() const;
    bool hasContent() const;
    int wordCount() const;
    QString excerpt() const;

    QString toMarkdown() const;
    static JournalEntry fromMarkdown(const QDate &date, const QString &markdown);
};

class JournalStore {
public:
    explicit JournalStore(const QString &directory = defaultDirectory());

    static QString defaultDirectory();
    QString directory() const { return m_directory; }
    QString filePathForDate(const QDate &date) const;
    bool exists(const QDate &date) const;

    JournalEntry load(const QDate &date) const;
    bool save(const JournalEntry &entry, QString *errorMessage = nullptr) const;
    QVector<JournalEntry> loadAll() const;

    static int calculateStreak(const QVector<JournalEntry> &entries,
                               const QDate &today = QDate::currentDate());

private:
    QString m_directory;
};
