#include "bulletfile.h"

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

QStringList BulletFile::take(int index) {
    if (index < 0 || index >= m_bullets.size())
        return {};
    const Bullet bullet = m_bullets[index];
    const QStringList taken = m_lines.mid(bullet.line, bullet.count);
    m_lines.remove(bullet.line, bullet.count);
    readBullets();
    return taken;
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
