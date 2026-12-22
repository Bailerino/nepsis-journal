#include "pomyanik.h"
#include "bulletfile.h"
#include "textfile.h"

#include <QFileInfo>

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
        const bool matches = CommemorationEntry::fromText(bullet.text).text() == expected.text();
        if (matches && position == index)
            return i;
        if (matches && sameText == -1)
            sameText = i;
        ++position;
    }
    return sameText;
}

} // namespace

QString CommemorationEntry::text() const {
    const QString cleanName = name.simplified();
    const QString cleanNote = note.simplified();
    return cleanNote.isEmpty() ? cleanName : cleanName + QStringLiteral(" — ") + cleanNote;
}

CommemorationEntry CommemorationEntry::fromText(const QString &text) {
    qsizetype separator = text.indexOf(QStringLiteral(" — "));
    if (separator == -1)
        separator = text.indexOf(QStringLiteral(" - "));
    if (separator <= 0)
        return {text.trimmed(), {}};
    return {text.left(separator).trimmed(), text.mid(separator + 3).trimmed()};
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

bool PomyanikStore::change(const std::function<bool(BulletFile &)> &edit, QString *problem) const {
    const TextFile file = TextFile::read(sourcePath());
    if (file.state == TextFile::Unreadable) {
        if (problem)
            *problem = file.problem;
        return false;
    }
    BulletFile bullets(file.state == TextFile::Missing ? newFile() : file.text);
    return edit(bullets) && TextFile::write(m_filePath, bullets.markdown().toUtf8(), problem);
}

bool PomyanikStore::add(const QString &list, const CommemorationEntry &entry, QString *problem) const {
    return change([&](BulletFile &file) {
        file.add({QStringLiteral("- ") + entry.text()}, under(list), newHeading(list));
        return true;
    }, problem);
}

bool PomyanikStore::remove(const QString &list, int index, const CommemorationEntry &expected,
                           QString *problem) const {
    return change([&](BulletFile &file) {
        return !file.take(find(file, list, index, expected)).isEmpty();
    }, problem);
}

bool PomyanikStore::move(const QString &from, int index, const CommemorationEntry &expected, const QString &to,
                         QString *problem) const {
    return change([&](BulletFile &file) {
        const QStringList lines = file.take(find(file, from, index, expected));
        if (lines.isEmpty())
            return false;
        file.add(lines, under(to), newHeading(to));
        return true;
    }, problem);
}
