#pragma once

#include "textfile.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <QString>
#include <functional>

// nepsis.json. Settings this version doesn't know, from a newer one or another
// hand, are kept, and a file that can't be understood is never written over.
class SettingsFile {
    Q_DECLARE_TR_FUNCTIONS(SettingsFile)

public:
    explicit SettingsFile(const QString &path) : m_path(path) {}

    QString path() const { return m_path; }

    // Why the file can't be understood. Until it can, nothing is saved to it.
    QString problem() const { return m_problem; }

    QJsonObject load();
    // True when the file isn't the one last loaded or saved.
    bool changedOnDisk() const { return !TextFile::read(m_path).sameOnDisk(m_onDisk); }

    // Makes a change to the settings as the file holds them now.
    bool save(const std::function<void(QJsonObject &)> &change, QString *problem);

private:
    QString m_path;
    QString m_problem;
    TextFile m_onDisk;
};
