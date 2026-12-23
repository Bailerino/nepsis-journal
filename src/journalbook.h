#pragma once

#include "journalstore.h"

#include <QDate>
#include <QList>
#include <QObject>
#include <QQuickTextDocument>
#include <QSpan>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>

// The journal as a book to read: a month, a fast or a year of it on one page, the
// oldest day first. Where nothing is written there is no page.
class JournalBook : public QObject {
    Q_OBJECT

    // How much is on a page: "month", "fast" or "year".
    Q_PROPERTY(QString span READ span WRITE setSpan NOTIFY changed)
    // "December 2026", "Nativity Fast 2026" or "2026", and what the pages before
    // and after are called: empty where there are none. These and the text are in
    // the desktop's language: read translator.language beside them.
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString earlier READ earlier NOTIFY changed)
    Q_PROPERTY(QString later READ later NOTIFY changed)
    // The page in HTML, for a style sheet to dress. Its paragraphs have the classes
    // part (a month or a week), date, feast, hearts, question and words, as below; a
    // date is a link with its ISO date, and what the words were under is an .ask.
    Q_PROPERTY(QString text READ text NOTIFY changed)
    // The examinations and the thoughts are left out until they are asked for, and
    // again once the book is closed.
    Q_PROPERTY(bool withExaminations READ withExaminations WRITE setWithExaminations NOTIFY changed)
    // Where it lies open: on this day, and so far below its heading. No day is the
    // beginning of the page.
    Q_PROPERTY(QString placeDay READ placeDay NOTIFY turned)
    Q_PROPERTY(qreal placeBelow READ placeBelow NOTIFY turned)

public:
    // The page paragraph by paragraph, for whoever sets it.
    struct Paragraph {
        enum Kind {
            Month,    // of a year
            Week,     // of Great Lent
            Date,     // a day
            Feast,    // what the Church kept on it
            Hearts,   // how the heart was, morning and evening
            Question, // what the reflection answers
            Words     // what was written
        };
        Kind kind;
        QString text;
        QString ask = {}; // the heading the words were under
        QDate day = {};   // of a date

        // It runs from the side its words do, whatever the desktop's language is.
        bool isRightToLeft() const { return (text.isEmpty() ? ask : text).isRightToLeft(); }
    };

    // The written days from a date on, the latest first, or all of them without one.
    using Reader = std::function<QSpan<const JournalEntry>(const QDate &since)>;
    explicit JournalBook(Reader days, QObject *parent = nullptr);

    QString span() const { return m_span; }
    void setSpan(const QString &span);
    QString title() const { return titleOf(here()); }
    QString earlier() const { return titleOf(here() - 1); }
    QString later() const { return titleOf(here() + 1); }
    QList<Paragraph> paragraphs() const;
    QString text() const;
    bool withExaminations() const { return m_withExaminations; }
    void setWithExaminations(bool with);
    QString placeDay() const { return m_onDay ? m_at.toString(Qt::ISODate) : QString(); }
    qreal placeBelow() const { return m_below; }

    Q_INVOKABLE void step(int pages);
    // Opens it on a day.
    void turnTo(const QDate &day);
    Q_INVOKABLE void close(const QString &day, qreal below);

    // In the text as an item shows it: the day at a place, and where a day begins,
    // or the next one that is there.
    Q_INVOKABLE static QString dayAt(const QQuickTextDocument *shown, int place);
    Q_INVOKABLE static int beginningOf(const QQuickTextDocument *shown, const QString &day);

    void setCalendar(CalendarStyle calendar);
    void journalChanged();

signals:
    void changed();
    // The reader is to be taken to the place it lies open at.
    void turned();

private:
    struct Part {
        QDate first;
        QDate last;
    };
    std::optional<Part> partWith(const QDate &day) const;
    const QList<Part> &parts() const;
    qsizetype here() const;
    QString titleOf(qsizetype part) const;
    QString sectionOf(const QDate &date) const;
    QList<Paragraph> pageOf(const JournalEntry &day) const;
    QList<Paragraph> answer(const QString &heading, const QStringList &thoughts, const QString &words) const;

    Reader m_days;
    CalendarStyle m_calendar = CalendarStyle::RevisedJulian;
    QString m_span = QStringLiteral("month");
    bool m_withExaminations = false;
    // No date is the last page there is.
    QDate m_at;
    bool m_onDay = false;
    qreal m_below = 0;

    // Found when they are asked for, so nothing is spent on a closed book.
    mutable QList<Part> m_parts;
    mutable bool m_partsKnown = false;
};
