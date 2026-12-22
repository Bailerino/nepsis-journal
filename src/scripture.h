#pragma once

#include <QByteArrayView>
#include <QCoreApplication>
#include <QList>
#include <QString>

// The passages read in church, by the citations the table of the Church's year
// has them under: "Acts 1:12-17, 21-26". The words are the King James Version's
// and, for the Old Testament, Brenton's Septuagint. The text holds only the
// verses that are read, and is loaded when the first passage is asked for.
class Scripture {
    Q_DECLARE_TR_FUNCTIONS(Scripture)

public:
    struct Verse {
        // Its number, and the chapter or the book before it where the number
        // alone would mislead: "27:1", "John 13:3".
        QString label;
        QString text;
        bool startsParagraph = false;
    };

    // "Acts 1:12–17, 21–26", with the book in the desktop's language.
    static QString reference(QByteArrayView citation);
    static QList<Verse> verses(QByteArrayView citation);
    // The passage in paragraphs, each verse's label in a span of class "verse"
    // for the page to style.
    static QString richText(QByteArrayView citation);
};
