#include "pomyanik.h"
#include "bulletfile.h"
#include "textfile.h"

#include <QFileInfo>
#include <QRegularExpression>

namespace {

const QString Living = QStringLiteral("living");
const QString InNeed = QStringLiteral("in_need");
const QString Departed = QStringLiteral("departed");

QString newFile() {
    return QStringLiteral("# Intercessions\n\n"
                          "## For the Living\n\n"
                          "## For Those in Need\n\n"
                          "## For the Departed\n");
}

QString newHeading(const QString &list) {
    if (list == Living)
        return QStringLiteral("For the Living");
    if (list == InNeed)
        return QStringLiteral("For Those in Need");
    return QStringLiteral("For the Departed");
}

// Which list a heading opens, in whatever words the user gave it. Anything
// else, a prayer they keep in the same file, isn't a list of names.
QString listUnder(const QString &heading) {
    const auto mentions = [&](const char *word) {
        return heading.contains(QLatin1String(word), Qt::CaseInsensitive);
    };
    if (mentions("living"))
        return Living;
    if (mentions("need") || mentions("suffer"))
        return InNeed;
    if (mentions("departed") || mentions("reposed"))
        return Departed;
    return {};
}

BulletFile::Accepts under(const QString &list) {
    return [list](const QString &heading) { return listUnder(heading) == list; };
}

// Where a name stands in the file now. The window's list can be a moment older
// than the file, so the text has to match before anything is taken out.
int find(const BulletFile &file, const QString &list, int index, const CommemorationEntry &expected) {
    int sameText = -1;
    int position = 0;
    for (int i = 0; i < file.bullets().size(); ++i) {
        const auto &bullet = file.bullets()[i];
        if (listUnder(bullet.heading) != list)
            continue;
        const bool matches = CommemorationEntry::fromText(bullet.text) == expected;
        if (matches && position == index)
            return i;
        if (matches && sameText == -1)
            sameText = i;
        ++position;
    }
    return sameText;
}

QDate dateIn(const QString &text) {
    static const QRegularExpression date(QStringLiteral("^(\\d{4})-(\\d{1,2})-(\\d{1,2})$"));
    const QRegularExpressionMatch match = date.match(text);
    return match.hasMatch() ? QDate(match.capturedView(1).toInt(), match.capturedView(2).toInt(), match.capturedView(3).toInt()) : QDate();
}

// The marks in a line that can be understood, the first of each kind, each with
// the space before it.
struct Marks {
    explicit Marks(const QString &line) {
        static const QRegularExpression mark(QStringLiteral("\\s*\\[\\s*(name day|reposed)\\s*:\\s*([^\\]]*?)\\s*\\]"),
                                             QRegularExpression::CaseInsensitiveOption);
        for (auto it = mark.globalMatch(line); it.hasNext();) {
            const QRegularExpressionMatch found = it.next();
            const bool ofRepose = found.capturedView(1).compare(QLatin1String("reposed"), Qt::CaseInsensitive) == 0;
            if (ofRepose && !reposed.hasMatch() && dateIn(found.captured(2)).isValid())
                reposed = found;
            else if (!ofRepose && !nameDay.hasMatch() && NameDay::fromText(found.captured(2)).isValid())
                nameDay = found;
        }
    }

    QRegularExpressionMatch nameDay;
    QRegularExpressionMatch reposed;
};

// A mark's new value goes where the old one stood. Without a value the mark goes,
// and one that is new comes last.
void setMark(QString &line, const QRegularExpressionMatch &old, const QString &kind, const QString &value) {
    if (value.isEmpty())
        line = line.remove(old.capturedStart(), old.capturedLength()).trimmed();
    else if (old.hasMatch())
        line.replace(old.capturedStart(2), old.capturedLength(2), value);
    else
        line += QStringLiteral(" [%1: %2]").arg(kind, value);
}

} // namespace

CommemorationEntry CommemorationEntry::fromText(const QString &text) {
    const Marks marks(text);
    QString words = text;
    // From the end, so that the first one's place is still right.
    const bool nameDayFirst = marks.nameDay.capturedStart() < marks.reposed.capturedStart();
    for (const QRegularExpressionMatch *mark : {nameDayFirst ? &marks.reposed : &marks.nameDay, nameDayFirst ? &marks.nameDay : &marks.reposed}) {
        if (mark->hasMatch())
            words.remove(mark->capturedStart(), mark->capturedLength());
    }
    const NameDay nameDay = NameDay::fromText(marks.nameDay.captured(2));
    const QDate reposed = dateIn(marks.reposed.captured(2));

    qsizetype separator = words.indexOf(QStringLiteral(" — "));
    if (separator == -1)
        separator = words.indexOf(QStringLiteral(" - "));
    if (separator <= 0)
        return {words.trimmed(), {}, nameDay, reposed};
    return {words.left(separator).trimmed(), words.mid(separator + 3).trimmed(), nameDay, reposed};
}

QString CommemorationEntry::writtenInto(const QString &line) const {
    const CommemorationEntry was = fromText(line);
    QString text = line;
    if (name != was.name || note != was.note) {
        text = name.simplified();
        if (const QString words = note.simplified(); !words.isEmpty())
            text += QStringLiteral(" — ") + words;
        const Marks marks(line);
        for (const QRegularExpressionMatch &mark : {marks.nameDay, marks.reposed}) {
            if (mark.hasMatch())
                text += ' ' + mark.captured().trimmed();
        }
    }
    if (!(nameDay == was.nameDay))
        setMark(text, Marks(text).nameDay, QStringLiteral("name day"), nameDay.text());
    if (reposed != was.reposed)
        setMark(text, Marks(text).reposed, QStringLiteral("reposed"), reposed.toString(Qt::ISODate));
    return text;
}

PomyanikData PomyanikData::fromMarkdown(const QString &markdown) {
    PomyanikData data;
    const BulletFile file(markdown);
    for (const auto &bullet : file.bullets()) {
        const QString list = listUnder(bullet.heading);
        const CommemorationEntry entry = CommemorationEntry::fromText(bullet.text);
        if (entry.name.isEmpty())
            continue;
        if (list == Living)
            data.living.append(entry);
        else if (list == InNeed)
            data.inNeed.append(entry);
        else if (list == Departed)
            data.departed.append(entry);
    }
    return data;
}

PomyanikStore::PomyanikStore(const QString &filePath, const QString &legacyPath)
    : m_filePath(filePath)
    , m_legacyPath(legacyPath) {}

QString PomyanikStore::sourcePath() const {
    const QFileInfo current(m_filePath);
    const bool useLegacy = !current.exists() && !current.isSymLink() && QFileInfo::exists(m_legacyPath);
    return useLegacy ? m_legacyPath : m_filePath;
}

PomyanikData PomyanikStore::load(QString *problem) const {
    const TextFile file = TextFile::read(sourcePath());
    if (problem)
        *problem = file.problem;
    return PomyanikData::fromMarkdown(file.text);
}

bool PomyanikStore::edit(const std::function<bool(BulletFile &)> &change, QString *problem) const {
    const TextFile file = TextFile::read(sourcePath());
    if (file.state == TextFile::Unreadable) {
        if (problem)
            *problem = file.problem;
        return false;
    }
    BulletFile bullets(file.state == TextFile::Missing ? newFile() : file.text);
    if (!change(bullets))
        return false;
    const bool same = file.state == TextFile::Readable && bullets.markdown() == file.text;
    return same || TextFile::write(m_filePath, bullets.markdown().toUtf8(), problem);
}

bool PomyanikStore::add(const QString &list, const CommemorationEntry &entry, QString *problem) const {
    return edit([&](BulletFile &file) {
        file.add({QStringLiteral("- ") + entry.text()}, under(list), newHeading(list));
        return true;
    }, problem);
}

bool PomyanikStore::remove(const QString &list, int index, const CommemorationEntry &expected,
                           QString *problem) const {
    return edit([&](BulletFile &file) {
        return !file.take(find(file, list, index, expected)).isEmpty();
    }, problem);
}

bool PomyanikStore::change(const QString &list, int index, const CommemorationEntry &was,
                           const CommemorationEntry &entry, QString *problem) const {
    return edit([&](BulletFile &file) {
        const int at = find(file, list, index, was);
        if (at == -1)
            return false;
        file.rewrite(at, entry.writtenInto(file.bullets()[at].text));
        return true;
    }, problem);
}

bool PomyanikStore::move(const QString &from, int index, const CommemorationEntry &expected, const QString &to,
                         QString *problem) const {
    return edit([&](BulletFile &file) {
        const QStringList lines = file.take(find(file, from, index, expected));
        if (lines.isEmpty())
            return false;
        file.add(lines, under(to), newHeading(to));
        return true;
    }, problem);
}
