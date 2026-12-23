#include "customquotes.h"
#include "textfile.h"

namespace {

const QString Unattributed = QStringLiteral("Personal Note");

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

PatristicQuote fromBullet(const QString &body) {
    PatristicQuote quote;
    quote.iconKey = QStringLiteral("pantocrator");
    quote.author = Unattributed;

    qsizetype separator = body.lastIndexOf(QStringLiteral(" — "));
    if (separator == -1)
        separator = body.lastIndexOf(QStringLiteral(" - "));
    if (separator <= 0) {
        quote.text = stripQuotes(body);
        return quote;
    }

    quote.text = stripQuotes(body.left(separator));
    QString attribution = body.mid(separator + 3).trimmed();
    if (attribution.endsWith(')')) {
        const qsizetype paren = attribution.lastIndexOf(QStringLiteral(" ("));
        if (paren > 0) {
            quote.source = attribution.mid(paren + 2, attribution.size() - paren - 3).trimmed();
            attribution = attribution.left(paren).trimmed();
        }
    }
    if (!attribution.isEmpty())
        quote.author = attribution;
    return quote;
}

QString toBullet(const PatristicQuote &quote) {
    const QString author = quote.author.simplified();
    const QString source = quote.source.simplified();
    QString line = QStringLiteral("- \"") + quote.text.simplified() + QStringLiteral("\" — ")
                 + (author.isEmpty() ? Unattributed : author);
    if (!source.isEmpty())
        line += QStringLiteral(" (") + source + QStringLiteral(")");
    return line;
}

} // namespace

CustomQuoteStore::CustomQuoteStore(const QString &filePath)
    : m_filePath(filePath) {}

QVector<PatristicQuote> CustomQuoteStore::fromMarkdown(const QString &markdown) {
    QVector<PatristicQuote> quotes;
    const BulletFile file(markdown);
    for (const auto &bullet : file.bullets()) {
        PatristicQuote quote = fromBullet(bullet.text);
        if (quote.text.isEmpty())
            continue;
        quote.id = BaseQuoteId + quotes.size();
        quotes.append(quote);
    }
    return quotes;
}

QVector<PatristicQuote> CustomQuoteStore::load(QString *problem) const {
    const TextFile file = TextFile::read(m_filePath);
    if (problem)
        *problem = file.problem;
    return fromMarkdown(file.text);
}

bool CustomQuoteStore::add(const PatristicQuote &quote, QString *problem) const {
    return change([&quote](BulletFile &bullets) {
        bullets.add({toBullet(quote)}, [](const QString &) { return true; }, QString());
    }, problem);
}

bool CustomQuoteStore::putBack(const Removed &removed, QString *problem) const {
    return change([&removed](BulletFile &bullets) { bullets.putBack(removed.lines, removed.place); }, problem);
}

bool CustomQuoteStore::change(const std::function<void(BulletFile &)> &with, QString *problem) const {
    const TextFile file = TextFile::read(m_filePath);
    if (file.state == TextFile::Unreadable) {
        if (problem)
            *problem = file.problem;
        return false;
    }
    BulletFile bullets(file.state == TextFile::Missing ? QStringLiteral("# Custom Sayings\n") : file.text);
    with(bullets);
    return TextFile::write(m_filePath, bullets.markdown().toUtf8(), problem);
}

bool CustomQuoteStore::remove(int index, const PatristicQuote &expected, QString *problem, Removed *removed) const {
    const TextFile file = TextFile::read(m_filePath);
    if (file.state != TextFile::Readable) {
        if (problem)
            *problem = file.problem;
        return false;
    }
    // The window's list can be a moment older than the file, so the text has
    // to match before a line is taken out.
    BulletFile bullets(file.text);
    int found = -1;
    int position = 0;
    for (int i = 0; i < bullets.bullets().size(); ++i) {
        const PatristicQuote quote = fromBullet(bullets.bullets()[i].text);
        if (quote.text.isEmpty())
            continue;
        const bool matches = quote.text == expected.text && quote.author == expected.author;
        if (matches && (found == -1 || position == index))
            found = i;
        ++position;
    }
    Removed taken;
    taken.lines = bullets.take(found, &taken.place);
    if (taken.lines.isEmpty() || !TextFile::write(m_filePath, bullets.markdown().toUtf8(), problem))
        return false;
    if (removed)
        *removed = taken;
    return true;
}
