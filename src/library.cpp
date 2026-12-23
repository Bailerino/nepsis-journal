#include "library.h"

#include <QFile>
#include <QHash>
#include <QJsonDocument>

namespace {

QHash<QString, QuotedBook> readBooks() {
    QHash<QString, QuotedBook> books;
    const QJsonObject data = Library::dataFile(QStringLiteral("books.json"));
    for (auto entry = data.begin(); entry != data.end(); ++entry) {
        const QJsonObject book = entry.value().toObject();
        const auto field = [&book](const char *name) { return book.value(QLatin1String(name)).toString(); };
        books.insert(entry.key(), {field("title"), field("author"), field("translation"), field("series"),
                                   field("published"), book.value(QStringLiteral("year")).toInt(), field("link")});
    }
    return books;
}

} // namespace

namespace Library {

QJsonObject dataFile(const QString &name) {
    QFile file(QStringLiteral(":/data/") + name);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("%s is missing from the program", qPrintable(name));
    return QJsonDocument::fromJson(file.readAll()).object();
}

const QuotedBook &book(const QString &key) {
    static const QHash<QString, QuotedBook> books = readBooks();
    static const QuotedBook none;
    const auto found = books.constFind(key);
    return found == books.cend() ? none : *found;
}

QString reference(const QString &key, const QString &place) {
    const QuotedBook &from = book(key);
    return QStringLiteral("%1, %2, %3 (%4)").arg(from.title, place, from.translation, QString::number(from.year));
}

Passage passage(const QJsonValue &written) {
    const auto field = [&written](const char *name) { return written[QLatin1String(name)].toString(); };
    Passage passage;
    passage.text = field("text");
    passage.from = field("from");
    passage.reference = reference(field("book"), field("place"));
    passage.link = field("link");
    return passage;
}

} // namespace Library
