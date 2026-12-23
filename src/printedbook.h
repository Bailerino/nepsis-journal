#pragma once

#include "journalbook.h"

#include <QList>
#include <QLocale>
#include <QString>

class QIODevice;

// The journal's book on paper: A5 pages in EB Garamond, as a PDF. It is set like a
// printed one: a month of a year begins a new page, a heading stays with what it
// heads, and no line of a paragraph is left alone at the foot of a page or the head
// of the next.
class PrintedBook {
public:
    // Made on the GUI thread, and saved on any.
    PrintedBook(const QString &title, const QList<JournalBook::Paragraph> &text);

    // Returns what went wrong, or nothing.
    QString save(const QString &path) const;

    // A line of the text, which is first laid out down one endless page.
    struct Line {
        enum Place { Stays, MayBegin, Begins }; // whether a page may begin with it, or has to
        qreal top;
        qreal bottom;
        Place place = MayBegin;
    };
    // The line each page begins with, when so much fits on the first of them and so
    // much on the others.
    static QList<qsizetype> beginnings(const QList<Line> &lines, qreal firstRoom, qreal room);

private:
    void draw(QIODevice *file) const;
    Line::Place placeOf(qsizetype paragraph, int line, int count) const;

    QString m_title;
    QList<JournalBook::Paragraph> m_text;
    QLocale m_locale;
};
