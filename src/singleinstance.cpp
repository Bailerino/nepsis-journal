#include "singleinstance.h"

#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QStandardPaths>
#include <QThread>

namespace {

const QByteArray Taken = QByteArrayLiteral("taken\n");

// The folder without links in its path, also before the journal's first day,
// when the last part of it doesn't exist yet.
QString canonicalPath(const QString &path) {
    const QFileInfo info(path);
    if (info.exists() || info.isRoot())
        return info.canonicalFilePath();
    return canonicalPath(info.absolutePath()) + '/' + info.fileName();
}

QString socketPath(const QString &journal, const QString &runtimeFolder) {
    const QByteArray path = canonicalPath(journal).toUtf8();
    const QByteArray hash = QCryptographicHash::hash(path, QCryptographicHash::Sha256).toHex().left(16);
    const QString folder = runtimeFolder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
                                                   : runtimeFolder;
    return folder + QStringLiteral("/nepsis-") + QString::fromLatin1(hash);
}

} // namespace

SingleInstance::SingleInstance(const QString &journal, const QString &runtimeFolder, QObject *parent)
    : QObject(parent)
    , m_socket(socketPath(journal, runtimeFolder))
    , m_lock(m_socket + QStringLiteral(".lock")) {
    // Held for as long as the window is open. Qt still sees when the process
    // that made it is gone, and takes the lock over.
    m_lock.setStaleLockTime(0);
}

bool SingleInstance::claim(const QJsonObject &request, int patienceMs) {
    if (m_lock.tryLock(0)) {
        QLocalServer::removeServer(m_socket);
        m_server.setSocketOptions(QLocalServer::UserAccessOption);
        connect(&m_server, &QLocalServer::newConnection, this, &SingleInstance::answer);
        m_server.listen(m_socket);
        return true;
    }
    if (m_lock.error() != QLockFile::LockFailedError)
        return true;

    // The other may have started only a moment ago and not be listening yet.
    const QDeadlineTimer patience(patienceMs);
    QLocalSocket socket;
    while (true) {
        socket.connectToServer(m_socket);
        if (socket.waitForConnected(int(patience.remainingTime())))
            break;
        if (patience.hasExpired())
            return true;
        QThread::msleep(50);
    }
    socket.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    while (!socket.canReadLine()) {
        if (!socket.waitForReadyRead(int(patience.remainingTime())))
            return true;
    }
    return socket.readLine() != Taken;
}

void SingleInstance::answer() {
    while (QLocalSocket *socket = m_server.nextPendingConnection()) {
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        const auto read = [this, socket] {
            if (!socket->canReadLine())
                return;
            const QJsonObject request = QJsonDocument::fromJson(socket->readLine()).object();
            socket->write(Taken);
            socket->flush();
            emit requested(request);
        };
        connect(socket, &QLocalSocket::readyRead, this, read);
        read();
    }
}
