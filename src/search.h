#pragma once

#include "journalstore.h"

#include <QString>
#include <QStringList>
#include <optional>

// Words looked for in the journal. A day is found when every one of them stands
// somewhere in it, whatever its case and accents. Words in quotation marks are
// looked for as they stand, together.
class Search {
public:
    explicit Search(const QString &query);

    bool isEmpty() const { return m_words.isEmpty(); }

    struct Found {
        // The words where they stand, each in <b>, with a little of what is
        // around them. Empty when only the day's date has them.
        QString passage;
        // The page of the day they are on: 0 is Morning, 1 Evening, 2 Reflection,
        // and -1 is for what every page shows.
        int page = -1;
        // The answer they are in, and where in it the first of them begins.
        QString answer;
        qsizetype at = 0;
        // Nothing the user wrote has them, only the day's saying.
        bool inSaying = false;
    };
    // Given a page, only what the user wrote on it is looked through.
    std::optional<Found> in(const JournalEntry &day, CalendarStyle style, int page = -1) const;

private:
    void quote(const QString &text, Found &found) const;

    QStringList m_words;
};
