#include "bulletfile.h"

#include <algorithm>
#include <cstdlib>

namespace {

int indentation(const QString &line) {
    int depth = 0;
    while (depth < line.size() && line[depth].isSpace())
        ++depth;
    return depth;
}

bool isHeading(const QString &line) {
    return line.trimmed().startsWith(QStringLiteral("## "));
}

QString headingText(const QString &line) {
    return line.trimmed().mid(3).trimmed();
}

} // namespace

BulletFile::BulletFile(const QString &markdown)
    : m_lines(markdown.split('\n')) {
    readBullets();
}

void BulletFile::readBullets() {
    m_bullets.clear();
    QString heading;
    int depth = -1; // of the bullet being read, or -1 between bullets
    for (int i = 0; i < m_lines.size(); ++i) {
        const QString line = m_lines[i].trimmed();
        if (isHeading(line)) {
            heading = headingText(line);
            depth = -1;
        } else if (depth >= 0 && !line.isEmpty() && indentation(m_lines[i]) > depth) {
            ++m_bullets.last().count;
        } else if (line.startsWith(QStringLiteral("- ")) || line.startsWith(QStringLiteral("* "))) {
            m_bullets.append({heading, line.mid(2).trimmed(), i, 1});
            depth = indentation(m_lines[i]);
        } else {
            depth = -1;
        }
    }
}

QStringList BulletFile::take(int index, Place *from) {
    if (index < 0 || index >= m_bullets.size())
        return {};
    const Bullet bullet = m_bullets[index];
    const QStringList taken = m_lines.mid(bullet.line, bullet.count);
    m_lines.remove(bullet.line, bullet.count);
    readBullets();
    if (from)
        *from = {bullet.line, lineAt(bullet.line - 1), lineAt(bullet.line)};
    return taken;
}

void BulletFile::putBack(const QStringList &lines, const Place &place) {
    // Someone may have edited the file since. Between the same two lines is
    // best, then beside one of them; an empty line alone marks no place.
    int at = -1;
    int best = 0;
    for (int i = 0; i <= m_lines.size(); ++i) {
        const bool above = lineAt(i - 1) == place.above;
        const bool below = lineAt(i) == place.below;
        const int fit = above && below ? 2
            : (above && !place.above.trimmed().isEmpty()) || (below && !place.below.trimmed().isEmpty()) ? 1 : 0;
        const bool splitsABullet = std::any_of(m_bullets.cbegin(), m_bullets.cend(), [i](const Bullet &bullet) {
            return i > bullet.line && i < bullet.line + bullet.count;
        });
        if (fit == 0 || splitsABullet)
            continue;
        if (fit > best || (fit == best && std::abs(i - place.line) < std::abs(at - place.line))) {
            at = i;
            best = fit;
        }
    }
    if (at == -1) {
        add(lines, [](const QString &) { return true; }, QString());
        return;
    }
    for (const QString &line : lines)
        m_lines.insert(at++, line);
    readBullets();
}

void BulletFile::rewrite(int index, const QString &text) {
    if (index < 0 || index >= m_bullets.size())
        return;
    const Bullet bullet = m_bullets[index];
    QString &line = m_lines[bullet.line];
    line.replace(line.indexOf(bullet.text, indentation(line) + 2), bullet.text.size(), text);
    readBullets();
}

void BulletFile::add(const QStringList &lines, const Accepts &accepts, const QString &newHeading) {
    int at = -1;
    for (const Bullet &bullet : std::as_const(m_bullets)) {
        if (accepts(bullet.heading))
            at = bullet.line + bullet.count;
    }
    // A heading with no bullets yet may still have a line or two under it.
    for (int i = 0; at == -1 && i < m_lines.size(); ++i) {
        if (!isHeading(m_lines[i]) || !accepts(headingText(m_lines[i])))
            continue;
        at = i + 1;
        for (int j = at; j < m_lines.size() && !isHeading(m_lines[j]); ++j) {
            if (!m_lines[j].trimmed().isEmpty())
                at = j + 1;
        }
    }

    QStringList added = lines;
    if (at == -1) {
        while (!m_lines.isEmpty() && m_lines.last().trimmed().isEmpty())
            m_lines.removeLast();
        if (!m_lines.isEmpty())
            added.prepend(QString());
        if (!newHeading.isEmpty())
            added.insert(m_lines.isEmpty() ? 0 : 1, QStringLiteral("## ") + newHeading);
        added.append(QString());
        at = m_lines.size();
    }
    for (const QString &line : std::as_const(added))
        m_lines.insert(at++, line);
    readBullets();
}
