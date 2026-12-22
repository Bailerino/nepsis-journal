#include "scripture.h"

#include <QByteArray>
#include <QFile>
#include <QHash>

namespace {

struct Book {
    const char *shortName;
    const char *name;
};

const Book books[] = {
    {"Gen", QT_TR_NOOP("Genesis")},
    {"Prov", QT_TR_NOOP("Proverbs")},
    {"Isa", QT_TR_NOOP("Isaiah")},
    {"Joel", QT_TR_NOOP("Joel")},
    {"Zech", QT_TR_NOOP("Zechariah")},
    {"Matt", QT_TR_NOOP("Matthew")},
    {"Mark", QT_TR_NOOP("Mark")},
    {"Luke", QT_TR_NOOP("Luke")},
    {"John", QT_TR_NOOP("John")},
    {"Acts", QT_TR_NOOP("Acts")},
    {"Rom", QT_TR_NOOP("Romans")},
    {"1Cor", QT_TR_NOOP("1 Corinthians")},
    {"2Cor", QT_TR_NOOP("2 Corinthians")},
    {"Gal", QT_TR_NOOP("Galatians")},
    {"Eph", QT_TR_NOOP("Ephesians")},
    {"Phil", QT_TR_NOOP("Philippians")},
    {"Col", QT_TR_NOOP("Colossians")},
    {"1Thess", QT_TR_NOOP("1 Thessalonians")},
    {"2Thess", QT_TR_NOOP("2 Thessalonians")},
    {"1Tim", QT_TR_NOOP("1 Timothy")},
    {"2Tim", QT_TR_NOOP("2 Timothy")},
    {"Titus", QT_TR_NOOP("Titus")},
    {"Phlm", QT_TR_NOOP("Philemon")},
    {"Heb", QT_TR_NOOP("Hebrews")},
    {"Jas", QT_TR_NOOP("James")},
    {"1Pet", QT_TR_NOOP("1 Peter")},
    {"2Pet", QT_TR_NOOP("2 Peter")},
    {"1John", QT_TR_NOOP("1 John")},
    {"2John", QT_TR_NOOP("2 John")},
    {"3John", QT_TR_NOOP("3 John")},
    {"Jude", QT_TR_NOOP("Jude")},
};

QString nameOf(QByteArrayView shortName) {
    for (const Book &book : books) {
        if (shortName == book.shortName)
            return QCoreApplication::translate("Scripture", book.name);
    }
    return QString::fromLatin1(shortName);
}

// The verses between two places of one book.
struct Span {
    QByteArrayView book;
    int chapter = 0;
    int verse = 0;
    int lastChapter = 0;
    int lastVerse = 0;
};

// What a citation leaves out is as it was before: "Titus 1:1-5; 2:15-3:2, 12-15"
// stays in Titus, and its last verses are of the third chapter.
QList<Span> spansOf(QByteArrayView citation) {
    QList<Span> spans;
    QByteArrayView book;
    int chapter = 0;
    const auto verseOf = [&chapter](QByteArrayView place) {
        const qsizetype colon = place.indexOf(':');
        if (colon >= 0)
            chapter = place.first(colon).toInt();
        return place.sliced(colon + 1).toInt();
    };
    for (qsizetype at = 0; at < citation.size();) {
        qsizetype end = at;
        while (end < citation.size() && citation[end] != ';' && citation[end] != ',')
            ++end;
        QByteArrayView part = citation.sliced(at, end - at).trimmed();
        at = end + 1;
        if (const qsizetype space = part.indexOf(' '); space > 0) {
            book = part.first(space);
            part = part.sliced(space + 1);
        }
        const qsizetype dash = part.indexOf('-');
        Span span;
        span.book = book;
        span.verse = verseOf(dash < 0 ? part : part.first(dash));
        span.chapter = chapter;
        span.lastVerse = dash < 0 ? span.verse : verseOf(part.sliced(dash + 1));
        span.lastChapter = chapter;
        spans << span;
    }
    return spans;
}

// The file's text, and each chapter's lines in it: "10 ¶For the law …".
struct Text {
    Text() {
        QFile file(QStringLiteral(":/data/scripture.txt"));
        if (!file.open(QIODevice::ReadOnly))
            qFatal("The text of the readings is missing from the program");
        all = file.readAll();
        QByteArrayView name;
        qsizetype begins = 0;
        const QByteArrayView text(all);
        for (qsizetype at = 0; at < text.size();) {
            const qsizetype end = text.indexOf('\n', at);
            const QByteArrayView line = text.sliced(at, end - at);
            if (line.startsWith("= ")) {
                if (!name.isEmpty())
                    chapters.insert(name, text.sliced(begins, at - begins));
                name = line.sliced(2);
                begins = end + 1;
            }
            at = end + 1;
        }
        chapters.insert(name, text.sliced(begins));
    }

    QByteArray all;
    QHash<QByteArrayView, QByteArrayView> chapters;
};

QByteArrayView chapterLines(QByteArrayView book, int chapter) {
    static const Text text;
    return text.chapters.value(book.toByteArray() + ' ' + QByteArray::number(chapter));
}

} // namespace

QString Scripture::reference(QByteArrayView citation) {
    QString out;
    QByteArrayView rest = citation;
    while (!rest.isEmpty()) {
        qsizetype end = rest.indexOf(';');
        QByteArrayView part = (end < 0 ? rest : rest.first(end)).trimmed();
        rest = end < 0 ? QByteArrayView() : rest.sliced(end + 1);
        if (!out.isEmpty())
            out += QStringLiteral("; ");
        // A line never breaks between the book and its chapter.
        if (const qsizetype space = part.indexOf(' '); space > 0 && part[space - 1] != ',') {
            out += nameOf(part.first(space)).replace(' ', QChar(QChar::Nbsp)) + QChar(QChar::Nbsp);
            part = part.sliced(space + 1);
        }
        out += QString::fromLatin1(part).replace('-', QChar(0x2013));
    }
    return out;
}

QList<Scripture::Verse> Scripture::verses(QByteArrayView citation) {
    QList<Verse> out;
    QByteArrayView book;
    int chapter = 0;
    for (const Span &span : spansOf(citation)) {
        bool first = true;
        for (int within = span.chapter; within <= span.lastChapter; ++within) {
            QByteArrayView lines = chapterLines(span.book, within);
            while (!lines.isEmpty()) {
                const qsizetype end = lines.indexOf('\n');
                QByteArrayView line = lines.first(end);
                lines = lines.sliced(end + 1);
                const qsizetype space = line.indexOf(' ');
                const int number = line.first(space).toInt();
                if ((within == span.chapter && number < span.verse) || (within == span.lastChapter && number > span.lastVerse))
                    continue;
                line = line.sliced(space + 1);
                Verse verse;
                verse.startsParagraph = first || within != chapter || line.startsWith("¶");
                if (line.startsWith("¶"))
                    line = line.sliced(qstrlen("¶"));
                verse.text = QString::fromUtf8(line);
                verse.label = QString::number(number);
                // The heading has already named the place the passage begins at.
                if (!out.isEmpty() && (within != chapter || span.book != book))
                    verse.label.prepend(QString::number(within) + ':');
                if (!out.isEmpty() && span.book != book)
                    verse.label.prepend(nameOf(span.book) + QChar(QChar::Nbsp));
                book = span.book;
                chapter = within;
                first = false;
                out << verse;
            }
        }
    }
    return out;
}

QString Scripture::richText(QByteArrayView citation) {
    QString out;
    for (const Verse &verse : verses(citation)) {
        if (verse.startsParagraph)
            out += out.isEmpty() ? QStringLiteral("<p>") : QStringLiteral("</p><p>");
        else
            out += ' ';
        // The space after a number never breaks, so it stays with its verse. Qt
        // knows only one such space, which is as small as the number in here.
        out += QStringLiteral("<span class=\"verse\">") + verse.label.toHtmlEscaped() + QChar(QChar::Nbsp)
            + QStringLiteral("</span>") + verse.text.toHtmlEscaped();
    }
    return out.isEmpty() ? out : out + QStringLiteral("</p>");
}
