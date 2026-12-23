#pragma once

#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

// A Markdown file of bullet points that people also edit by hand. The bullets
// are Nepsis's to change; every other line is theirs. A change takes out or
// adds one bullet and leaves the rest of the file exactly as it was.
class BulletFile {
public:
    struct Bullet {
        QString heading; // the "## " heading it stands under
        QString text;
        int line = 0;
        int count = 1; // with the indented lines below it, which belong to it
    };
    using Accepts = std::function<bool(const QString &heading)>;

    explicit BulletFile(const QString &markdown);

    const QVector<Bullet> &bullets() const { return m_bullets; }
    QString markdown() const { return m_lines.join('\n'); }

    // Takes a bullet out and returns its lines, to put elsewhere or forget.
    QStringList take(int index);

    // Writes other words after a bullet. The bullet itself, and the lines that
    // belong to it, stay as they are.
    void rewrite(int index, const QString &text);

    // Adds lines after the last bullet under a heading that `accepts` takes,
    // or under that heading while it has none. When there is no such heading,
    // they go to the end, under `newHeading` unless that is empty.
    void add(const QStringList &lines, const Accepts &accepts, const QString &newHeading);

private:
    void readBullets();

    QStringList m_lines;
    QVector<Bullet> m_bullets;
};
