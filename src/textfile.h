#pragma once

#include <QByteArray>
#include <QCoreApplication>
#include <QString>

// One of the user's own text files. Reading tells a file that isn't there from
// one that is there but can't be read: writing over the second would destroy
// it, so everything that saves has to know the difference.
struct TextFile {
    Q_DECLARE_TR_FUNCTIONS(TextFile)

public:
    enum State { Missing, Readable, Unreadable };

    State state = Missing;
    QByteArray bytes;
    QString text;
    QString problem; // why it can't be read, in words for the window

    bool sameOnDisk(const TextFile &other) const { return state == other.state && bytes == other.bytes; }

    static TextFile read(const QString &path);

    // Replaces the file in one move, so a failure leaves the old one whole.
    static bool write(const QString &path, const QByteArray &bytes, QString *problem = nullptr);
};
