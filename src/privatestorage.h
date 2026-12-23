#pragma once

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>

namespace PrivateStorage {

constexpr auto FileMode = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
constexpr auto DirectoryMode = FileMode | QFileDevice::ExeOwner;

// Create missing parents privately from the outset. Never chmod an existing
// directory: it could be a user-selected folder shared with other programs.
inline bool makePath(const QString &path) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    return QDir().mkpath(path, DirectoryMode);
#else
    const QFileInfo dir(path);
    if (dir.isDir())
        return true;
    const QString parent = dir.absolutePath();
    return parent != dir.absoluteFilePath() && makePath(parent)
        && (QDir().mkdir(path, DirectoryMode) || QFileInfo(path).isDir());
#endif
}

// QSaveFile otherwise inherits the old file's mode on replacement. Set the
// new mode before writing any private bytes and retain atomic replacement.
inline QString open(QSaveFile &file) {
    const QFileInfo target(file.fileName());
    if (target.isSymLink() || (target.exists() && !target.isFile()))
        return QStringLiteral("Choose a regular file, not a link or a special file.");
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(FileMode))
        return file.errorString();
    return {};
}

} // namespace PrivateStorage
