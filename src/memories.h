#pragma once

#include "journalstore.h"

#include <QCoreApplication>
#include <QDate>
#include <QList>
#include <QSpan>
#include <QString>

// The earlier days that today brings back: those that had its place in the
// Church's year, so that Pascha stands beside Pascha whatever their dates, and
// those that had its date.
class Memories {
    Q_DECLARE_TR_FUNCTIONS(Memories)

public:
    struct Memory {
        JournalEntry day;
        QString why; // "Holy Pascha", or "2 years ago"
        bool inChurchYear = false;
    };
    // The Church's year first, then the dates. Each keeps the order of the days,
    // which in the journal have the latest first.
    static QList<Memory> on(const QDate &today, QSpan<const JournalEntry> days, CalendarStyle style);

private:
    static QString sinceThen(const QDate &today, const QDate &then);
};
