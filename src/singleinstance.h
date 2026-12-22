#pragma once

#include <QJsonObject>
#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <QString>

// One window for each journal. Two on the same one would both save the same
// day, so opening Nepsis again brings the open window forward instead.
class SingleInstance : public QObject {
    Q_OBJECT

public:
    // Journals in different folders are kept apart.
    explicit SingleInstance(const QString &journal, const QString &runtimeFolder = {}, QObject *parent = nullptr);

    // False when another Nepsis has the journal open and took the request.
    // True also when it didn't answer: a second window is safer than none,
    // since saving checks the file first.
    bool claim(const QJsonObject &request, int patienceMs = 2000);

signals:
    void requested(const QJsonObject &request);

private:
    void answer();

    QString m_socket;
    QLockFile m_lock;
    QLocalServer m_server;
};
