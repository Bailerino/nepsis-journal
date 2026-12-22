#include "pomyanik.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace {

void appendSection(QString &out, const QString &heading, const QVector<CommemorationEntry> &items) {
    out += QStringLiteral("## ") + heading + QStringLiteral("\n");
    for (const auto &item : items) {
        const QString name = item.name.simplified();
        if (name.isEmpty())
            continue;
        const QString note = item.note.simplified();
        if (note.isEmpty())
            out += QStringLiteral("- ") + name + QStringLiteral("\n");
        else
            out += QStringLiteral("- ") + name + QStringLiteral(" — ") + note + QStringLiteral("\n");
    }
    out += QStringLiteral("\n");
}

} // namespace

QString PomyanikData::toMarkdown() const {
    QString out = QStringLiteral("# Commemorations (Pomyanik)\n\n");
    appendSection(out, QStringLiteral("For the Living"), living);
    appendSection(out, QStringLiteral("For Those in Need"), inNeed);
    appendSection(out, QStringLiteral("For the Departed"), departed);
    return out;
}

PomyanikData PomyanikData::fromMarkdown(const QString &markdown) {
    PomyanikData data;
    QString text = markdown;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));

    QVector<CommemorationEntry> *target = nullptr;
    for (const QString &rawLine : text.split('\n')) {
        const QString line = rawLine.trimmed();
        if (line.startsWith(QStringLiteral("## "))) {
            const QString heading = line.mid(3).trimmed().toLower();
            if (heading.contains(QStringLiteral("living")))
                target = &data.living;
            else if (heading.contains(QStringLiteral("need")) || heading.contains(QStringLiteral("suffer")))
                target = &data.inNeed;
            else if (heading.contains(QStringLiteral("departed")) || heading.contains(QStringLiteral("reposed")))
                target = &data.departed;
            else
                target = nullptr;
            continue;
        }
        if (!target)
            continue;
        if (!line.startsWith(QStringLiteral("- ")) && !line.startsWith(QStringLiteral("* ")))
            continue;

        const QString itemText = line.mid(2).trimmed();
        if (itemText.isEmpty())
            continue;

        CommemorationEntry entry;
        const qsizetype emDash = itemText.indexOf(QStringLiteral(" — "));
        const qsizetype enDash = emDash == -1 ? itemText.indexOf(QStringLiteral(" - ")) : -1;
        const qsizetype sep = emDash != -1 ? emDash : enDash;
        if (sep > 0) {
            entry.name = itemText.left(sep).trimmed();
            entry.note = itemText.mid(sep + 3).trimmed();
        } else {
            entry.name = itemText;
        }
        if (!entry.name.isEmpty())
            target->append(entry);
    }
    return data;
}

PomyanikStore::PomyanikStore(const QString &filePath)
    : m_filePath(filePath) {}

PomyanikData PomyanikStore::load() const {
    QFile file(m_filePath);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return PomyanikData::fromMarkdown(QString::fromUtf8(file.readAll()));
}

bool PomyanikStore::save(const PomyanikData &data, QString *errorMessage) const {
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

    const QByteArray bytes = data.toMarkdown().toUtf8();
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (errorMessage)
            *errorMessage = file.errorString();
        return false;
    }
    return true;
}
