#pragma once

#include "textfile.h"

#include <QString>

// A page of notes that is saved as a whole, confession-prep.md. It is the
// user's file as well as the app's, so what another editor or computer wrote
// in the meantime is joined to what was written here, never lost to it.
class NotesFile {
public:
    explicit NotesFile(const QString &path) : m_path(path) { refresh(); }

    QString path() const { return m_path; }
    QString text() const { return m_text; }
    // Why the file can't be read. Until it can, no text is taken: it couldn't
    // be saved without destroying what is there.
    QString problem() const { return m_onDisk.problem; }

    bool setText(const QString &text);
    // Rereads the file. True when text() changed.
    bool refresh();
    // Without any text there is no file.
    bool save(QString *problem);

private:
    QString m_path;
    QString m_text;
    TextFile m_onDisk;
};
