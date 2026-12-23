#pragma once

#include "churchyear.h"
#include "journalstore.h"
#include "sayings.h"

#include <QCoreApplication>
#include <QList>
#include <QSpan>
#include <QString>
#include <QStringList>

// The eight thoughts that trouble a heart, as the desert Fathers learned to tell
// them apart, from gluttony to pride. Evagrius of Pontus wrote them down, and the
// app describes each in his words.
class Thoughts {
    Q_DECLARE_TR_FUNCTIONS(Thoughts)

public:
    struct Thought {
        QString key; // as a day's file has it: "anger"
        QString text;
        QString reference;
    };

    // In the order Evagrius gives them.
    static const QList<Thought> &all();
    static const QuotedBook &book();
    static const QStringList &keys();
    // In the desktop's language. A word of the user's own comes back as it is.
    static QString name(const QString &key);
    // Why they come, and what is asked of whoever they come to.
    static PatristicQuote saying();

    // What came on a day, and with the mornings also what there was to guard
    // against: each once, in the order above, and then words of the user's own.
    static QStringList on(const JournalEntry &day, bool morningsToo);

    // How often each was marked on these days, once for a day, in the same order.
    struct Count {
        QString key;
        int days = 0;
    };
    static QList<Count> count(QSpan<const JournalEntry> days, bool morningsToo);

    // When a thought tends to come. It is told, never weighed: nothing is said of a
    // thought marked on fewer than three days, nor what chance could as well explain.
    struct Rhythm {
        enum Time { AnyTime, Mornings, Evenings };
        enum Fasting { AnyFast, OnFasts, OffFasts };

        QString key;
        int days = 0;
        Time time = AnyTime;
        int weekday = 0; // Monday is 1, and 0 is none more than another
        Fasting fasting = AnyFast;
        QString nextDay; // the thought that tends to come the day after
    };
    // The days are the latest first, as the journal keeps them.
    static QList<Rhythm> rhythms(QSpan<const JournalEntry> days, CalendarStyle style, Archdiocese archdiocese);
    static QString inWords(const Rhythm &rhythm);
};
