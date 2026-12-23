#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QString>

// A printed book the app quotes from.
struct QuotedBook {
    QString title;
    QString author; // empty when the title says enough
    QString translation;
    QString series;
    QString published;
    int year = 0;
    QString link;
};

// Words as they stand in one of the books.
struct Passage {
    Q_GADGET
    Q_PROPERTY(QString text MEMBER text CONSTANT)
    Q_PROPERTY(QString from MEMBER from CONSTANT)
    Q_PROPERTY(QString reference MEMBER reference CONSTANT)
    Q_PROPERTY(QString link MEMBER link CONSTANT)

public:
    QString text;
    QString from;      // whose words they are, when the book holds those of many
    QString reference; // the book, the place in it, the translator and the year
    QString link;      // the page itself
};

// The books the app's texts are taken from. The data files name each by a key, and
// tools/check-texts.py has looked up every text on its page.
namespace Library {

const QuotedBook &book(const QString &key);

// "The Paradise of the Holy Fathers, vol. II, p. 69, tr. E. A. Wallis Budge (1907)"
QString reference(const QString &book, const QString &place);

// A text as a data file has it: {text, from, book, place, link}.
Passage passage(const QJsonValue &written);

// One of the data files. The app can't do without them.
QJsonObject dataFile(const QString &name);

} // namespace Library
