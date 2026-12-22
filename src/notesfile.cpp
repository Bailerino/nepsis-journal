#include "notesfile.h"

#include <QFile>

bool NotesFile::setText(const QString &text) {
    if (m_onDisk.state == TextFile::Unreadable || text == m_text)
        return false;
    m_text = text;
    return true;
}

bool NotesFile::refresh() {
    const TextFile disk = TextFile::read(m_path);
    if (disk.sameOnDisk(m_onDisk))
        return false;
    const QString before = m_text;
    const bool unsaved = m_text != m_onDisk.text;
    m_onDisk = disk;
    if (!unsaved)
        m_text = disk.text;
    else if (const QString theirs = disk.text.trimmed(); !m_text.contains(theirs))
        m_text = m_text.trimmed() + QStringLiteral("\n\n") + theirs;
    return m_text != before;
}

bool NotesFile::save(QString *problem) {
    refresh();
    *problem = m_onDisk.problem;
    if (!problem->isEmpty())
        return m_text == m_onDisk.text;
    if (m_text == m_onDisk.text)
        return true;
    if (m_text.trimmed().isEmpty()) {
        QFile file(m_path);
        if (file.exists() && !file.remove()) {
            *problem = file.errorString();
            return false;
        }
    } else if (!TextFile::write(m_path, m_text.toUtf8(), problem)) {
        return false;
    }
    m_onDisk = TextFile::read(m_path);
    return true;
}
