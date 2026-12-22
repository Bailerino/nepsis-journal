#include "textfile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringDecoder>

TextFile TextFile::read(const QString &path) {
    TextFile result;
    const QFileInfo info(path);
    // A link to a drive that isn't mounted doesn't "exist", but it still
    // stands for a file, so it counts as one that can't be read.
    if (!info.exists() && !info.isSymLink())
        return result;

    result.state = Unreadable;
    if (info.isDir()) {
        result.problem = tr("There is a folder with its name");
        return result;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.problem = file.errorString();
        return result;
    }
    result.bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        result.problem = file.errorString();
        return result;
    }
    // Stateless, so a character cut off at the end counts as an error too.
    QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    result.text = utf8(result.bytes);
    if (utf8.hasError()) {
        result.text.clear();
        result.problem = tr("It isn't UTF-8 text");
        return result;
    }
    result.state = Readable;
    return result;
}

bool TextFile::write(const QString &path, const QByteArray &bytes, QString *problem) {
    const QString folder = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(folder)) {
        if (problem)
            *problem = tr("The folder %1 can't be created").arg(folder);
        return false;
    }
    // Without the fallback, a folder that takes no temporary file fails the
    // save instead of having the old file cut short and rewritten in place.
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        if (problem)
            *problem = file.errorString();
        return false;
    }
    return true;
}
