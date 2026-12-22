#include "customquotes.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace {

QString stripQuotes(QString value) {
    value = value.trimmed();
    if (value.size() >= 2) {
        if ((value.startsWith('"') && value.endsWith('"'))
            || (value.startsWith(QChar(0x201C)) && value.endsWith(QChar(0x201D)))) {
            return value.mid(1, value.size() - 2).trimmed();
        }
    }
    return value;
}

} // namespace

CustomQuoteStore::CustomQuoteStore(const QString &filePath)
    : m_filePath(filePath) {}

QString CustomQuoteStore::toMarkdown(const QVector<PatristicQuote> &quotes) {
    QString out = QStringLiteral("# Custom Sayings\n\n");
    for (const auto &q : quotes) {
        const QString text = q.text.simplified();
        if (text.isEmpty())
            continue;
        QString author = q.author.simplified();
        if (author.isEmpty())
            author = QStringLiteral("Personal Note");
        const QString source = q.source.simplified();

        out += QStringLiteral("- \"") + text + QStringLiteral("\" — ") + author;
        if (!source.isEmpty())
            out += QStringLiteral(" (") + source + QStringLiteral(")");
        out += QStringLiteral("\n");
    }
    return out;
}

QVector<PatristicQuote> CustomQuoteStore::fromMarkdown(const QString &markdown) {
    QVector<PatristicQuote> list;
    QString text = markdown;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));

    int nextId = BaseQuoteId;
    for (const QString &rawLine : text.split('\n')) {
        const QString line = rawLine.trimmed();
        if (!line.startsWith(QStringLiteral("- ")) && !line.startsWith(QStringLiteral("* ")))
            continue;
        const QString body = line.mid(2).trimmed();
        if (body.isEmpty())
            continue;

        PatristicQuote quote;
        quote.id = nextId++;
        quote.iconKey = QStringLiteral("pantocrator");

        qsizetype sep = body.lastIndexOf(QStringLiteral(" — "));
        if (sep == -1)
            sep = body.lastIndexOf(QStringLiteral(" - "));

        if (sep > 0) {
            quote.text = stripQuotes(body.left(sep));
            QString attribution = body.mid(sep + 3).trimmed();
            if (attribution.endsWith(')')) {
                const qsizetype openParen = attribution.lastIndexOf(QStringLiteral(" ("));
                if (openParen > 0) {
                    quote.source = attribution.mid(openParen + 2, attribution.size() - openParen - 3).trimmed();
                    attribution = attribution.left(openParen).trimmed();
                }
            }
            quote.author = attribution.isEmpty() ? QStringLiteral("Personal Note") : attribution;
        } else {
            quote.text = stripQuotes(body);
            quote.author = QStringLiteral("Personal Note");
        }

        if (!quote.text.isEmpty())
            list.append(quote);
    }
    return list;
}

QVector<PatristicQuote> CustomQuoteStore::load() const {
    QFile file(m_filePath);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return fromMarkdown(QString::fromUtf8(file.readAll()));
}

bool CustomQuoteStore::save(const QVector<PatristicQuote> &quotes, QString *errorMessage) const {
    if (quotes.isEmpty()) {
        if (QFileInfo::exists(m_filePath))
            QFile::remove(m_filePath);
        return true;
    }

    const QString parentDir = QFileInfo(m_filePath).absolutePath();
    if (!QDir().mkpath(parentDir)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Could not create folder: ") + parentDir;
        return false;
    }

    QSaveFile file(m_filePath);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage)
            *errorMessage = file.errorString();
        return false;
    }

    const QByteArray bytes = toMarkdown(quotes).toUtf8();
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (errorMessage)
            *errorMessage = file.errorString();
        return false;
    }
    return true;
}
