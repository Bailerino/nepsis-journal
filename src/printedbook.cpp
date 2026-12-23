#include "printedbook.h"
#include "privatestorage.h"

#include <QFontDatabase>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>
#include <QTextLayout>
#include <deque>

namespace {

using Paragraph = JournalBook::Paragraph;

const QString Typeface = QStringLiteral("EB Garamond");
const QColor Ink = Qt::black;
const QColor FadedInk(0x55, 0x55, 0x55);
const QColor Gold(0x8c, 0x6a, 0x1e);

// The page, in points: 72 to the inch.
constexpr qreal TextTop = 56;
constexpr qreal TextWidth = 317;
constexpr qreal TextHeight = 478;
constexpr qreal HeadTop = 30;
constexpr qreal NumberTop = 549;
constexpr qreal CrossTop = 76;
constexpr qreal CrossHeight = 19;
constexpr qreal TitleTop = 100;
constexpr qreal UnderTitle = 26;

// How a paragraph is set. Sizes and spaces are in points as well.
struct Look {
    qreal size;
    qreal above;
    QColor color = Ink;
    bool italic = false;
    bool capitals = false;
};

Look lookOf(Paragraph::Kind kind) {
    switch (kind) {
    case Paragraph::Month:
    case Paragraph::Week: return {10, 34, Gold, false, true};
    case Paragraph::Date: return {14.5, 22};
    case Paragraph::Feast: return {10, 1, Gold};
    case Paragraph::Hearts: return {10, 1, FadedInk, true};
    case Paragraph::Question: return {11, 6, FadedInk, true};
    case Paragraph::Words: break;
    }
    return {11, 6};
}
const Look Title = {24, 0};
const Look Head = {7.5, 0, FadedInk, false, true};
const Look Number = {10, 0, FadedInk};
const Look Ask = {11, 0, FadedInk, true};

QFont fontOf(const Look &look, qreal point) {
    QFont font(Typeface);
    font.setPixelSize(qRound(look.size * point));
    font.setItalic(look.italic);
    // Paper has no pixels to fit the letters to.
    font.setHintingPreference(QFont::PreferNoHinting);
    // Any wider, and other programs take each letter for a word.
    if (look.capitals)
        font.setLetterSpacing(QFont::PercentageSpacing, 110);
    return font;
}

QTextCharFormat formatOf(const Look &look, qreal point) {
    QTextCharFormat format;
    format.setFont(fontOf(look, point));
    format.setForeground(look.color);
    return format;
}

// The typeface joins these letters in signs that a PDF has no letters for, and
// whoever searches it wouldn't find the word. Unicode's own characters for them
// look the same, and are found.
QString joined(QString text) {
    static constexpr std::pair<const char *, char16_t> signs[] = {
        {"ffi", 0xfb03}, {"ffl", 0xfb04}, {"ff", 0xfb00}, {"fi", 0xfb01}, {"fl", 0xfb02},
    };
    for (const auto &[letters, sign] : signs)
        text.replace(QLatin1String(letters), QString(QChar(sign)));
    return text;
}

} // namespace

PrintedBook::PrintedBook(const QString &title, const QList<Paragraph> &text)
    : m_title(title)
    , m_text(text) {
    m_locale.setNumberOptions(QLocale::OmitGroupSeparator); // of the pages
    // The window has loaded the typeface for itself.
    if (!QFontDatabase::hasFamily(Typeface)) {
        QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/EBGaramond.ttf"));
        QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/EBGaramond-Italic.ttf"));
    }
}

QString PrintedBook::save(const QString &path) const {
    QSaveFile file(path);
    const QString problem = PrivateStorage::open(file);
    if (!problem.isEmpty())
        return problem;
    draw(&file);
    return file.commit() ? QString() : file.errorString();
}

void PrintedBook::draw(QIODevice *file) const {
    QPdfWriter writer(file);
    writer.setPageSize(QPageSize(QPageSize::A5));
    writer.setPageMargins({});
    writer.setTitle(m_title);
    writer.setCreator(QStringLiteral("Nepsis"));
    QPainter painter(&writer);
    const qreal point = writer.resolution() / 72.0;
    const qreal left = (writer.width() - TextWidth * point) / 2;

    // First the text is set in lines, down one endless page.
    std::deque<QTextLayout> set;
    QList<Line> lines;
    QList<QTextLine> toDraw;
    QList<qsizetype> from; // the paragraph of each
    qreal y = 0;
    for (qsizetype i = 0; i < m_text.size(); ++i) {
        const Paragraph &paragraph = m_text[i];
        const Look look = lookOf(paragraph.kind);
        const bool underPart = i > 0 && m_text[i - 1].kind <= Paragraph::Week;
        const QString ask = paragraph.ask.isEmpty() ? QString() : joined(paragraph.ask) + ' ';
        const QString words = joined(paragraph.text).replace('\n', QChar::LineSeparator);

        QTextLayout &layout = set.emplace_back(ask + words, fontOf(look, point));
        layout.setFormats({{0, int(ask.size()), formatOf(Ask, point)}, {int(ask.size()), int(words.size()), formatOf(look, point)}});
        const bool rightToLeft = paragraph.isRightToLeft();
        QTextOption option(paragraph.kind <= Paragraph::Week ? Qt::AlignHCenter : rightToLeft ? Qt::AlignRight : Qt::AlignLeft);
        option.setTextDirection(rightToLeft ? Qt::RightToLeft : Qt::LeftToRight);
        option.setTabStopDistance(20 * point);
        // An address too long for a line isn't cut off at its end.
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(option);

        y += (underPart ? 14 : look.above) * point;
        layout.beginLayout();
        for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
            line.setLineWidth(TextWidth * point);
            line.setPosition({0, y});
            lines << Line{y, y + line.height()};
            toDraw << line;
            from << i;
            y += line.height();
        }
        layout.endLayout();
        for (int line = 0, count = layout.lineCount(); line < count; ++line)
            lines[lines.size() - count + line].place = placeOf(i, line, count);
    }

    const auto write = [&](const Look &look, qreal top, const QString &text) {
        painter.setFont(fontOf(look, point));
        painter.setPen(look.color);
        QRectF taken;
        painter.drawText(QRectF(left, top * point, TextWidth * point, 1), Qt::AlignHCenter | Qt::TextWordWrap | Qt::TextDontClip, joined(text), &taken);
        return taken.bottom();
    };

    // The first page has the cross of Nepsis's own icon, and the title under it.
    painter.save();
    painter.translate(writer.width() / 2.0, CrossTop * point);
    painter.scale(CrossHeight / 38 * point, CrossHeight / 38 * point);
    painter.translate(-14, 0);
    painter.setPen(QPen(Gold, 4, Qt::SolidLine, Qt::RoundCap));
    painter.drawLines(QList<QLineF>{{14, 2, 14, 36}, {8, 7, 20, 7}, {2, 15, 26, 15}, {7, 26, 21, 30}});
    painter.restore();
    qreal top = write(Title, TitleTop, m_title) + UnderTitle * point;

    const qreal end = (TextTop + TextHeight) * point;
    const QList<qsizetype> pages = beginnings(lines, end - top, TextHeight * point);
    QString head = m_locale.toUpper(m_title);
    for (qsizetype page = 0; page < pages.size(); ++page) {
        const qsizetype first = pages[page];
        const Paragraph &beginning = m_text[from[first]];
        if (page > 0) {
            writer.newPage();
            top = TextTop * point;
            if (beginning.kind != Paragraph::Month)
                write(Head, HeadTop, head);
            write(Number, NumberTop, m_locale.toString(page + 1));
        }
        if (beginning.kind == Paragraph::Month)
            head = beginning.text;
        for (qsizetype i = first; i < pages.value(page + 1, lines.size()); ++i)
            toDraw[i].draw(&painter, {left, top - lines[first].top});
    }
}

// A page may begin with a day, or with a paragraph of what was written, but not
// between a heading and what it heads. A paragraph is parted only where it leaves
// two lines at least on either side.
PrintedBook::Line::Place PrintedBook::placeOf(qsizetype paragraph, int line, int count) const {
    const Paragraph::Kind kind = m_text[paragraph].kind;
    if (line > 0)
        return line >= 2 && count - line >= 2 ? Line::MayBegin : Line::Stays;
    if (paragraph == 0)
        return Line::MayBegin;
    // The kinds are in the order in which one stands under another.
    return kind == Paragraph::Month ? Line::Begins : m_text[paragraph - 1].kind < kind ? Line::Stays : Line::MayBegin;
}

QList<qsizetype> PrintedBook::beginnings(const QList<Line> &lines, qreal firstRoom, qreal room) {
    QList<qsizetype> pages;
    for (qsizetype first = 0; first < lines.size();) {
        const qreal end = lines[first].top + (pages.isEmpty() ? firstRoom : room);
        pages << first;
        qsizetype next = first + 1;
        while (next < lines.size() && lines[next].place != Line::Begins && lines[next].bottom <= end)
            ++next;
        // Back to a line that may begin the next page, if there is one.
        qsizetype turn = next;
        while (turn > first && turn < lines.size() && lines[turn].place == Line::Stays)
            --turn;
        first = turn > first ? turn : next;
    }
    return pages;
}
