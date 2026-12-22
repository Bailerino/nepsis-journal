#pragma once

#include "liturgical.h"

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
    QStringList extraFrontmatterLines;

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
    static JournalEntry fromMarkdown(const QDate &date, const QString &markdown,
                                     CalendarStyle style = CalendarStyle::RevisedJulian);
};

class JournalStore {
public:
    explicit JournalStore(const QString &directory = defaultDirectory());

    static QString defaultDirectory();
    QString directory() const { return m_directory; }
    QString metadataDirectory() const;
    QString filePathForDate(const QDate &date) const;
    bool exists(const QDate &date) const;

    JournalEntry load(const QDate &date, CalendarStyle style = CalendarStyle::RevisedJulian) const;
    bool save(const JournalEntry &entry, QString *errorMessage = nullptr) const;
    QVector<JournalEntry> loadAll(CalendarStyle style = CalendarStyle::RevisedJulian) const;

    static int calculateStreak(const QVector<JournalEntry> &entries,
                               const QDate &today = QDate::currentDate());
    static int calculateLongestStreak(const QVector<JournalEntry> &entries);

private:
    QString m_directory;
};
