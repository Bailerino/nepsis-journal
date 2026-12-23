#pragma once

#include "bulletfile.h"
#include "sayings.h"

#include <QString>
#include <QVector>
#include <functional>

// The user's own sayings, custom-quotes.md. People edit it by hand too, so a
// change here rereads the file and touches only the line it concerns.
class CustomQuoteStore {
public:
    explicit CustomQuoteStore(const QString &filePath);

    static constexpr int BaseQuoteId = 1000;

    // A saying's lines as they stood in the file, and where.
    struct Removed {
        QStringList lines;
        BulletFile::Place place;
    };

    QString filePath() const { return m_filePath; }

    // When the file can't be read there are no sayings and `problem` says why.
    QVector<PatristicQuote> load(QString *problem = nullptr) const;

    bool add(const PatristicQuote &quote, QString *problem = nullptr) const;
    bool remove(int index, const PatristicQuote &expected, QString *problem = nullptr, Removed *removed = nullptr) const;
    bool putBack(const Removed &removed, QString *problem = nullptr) const;

    static QVector<PatristicQuote> fromMarkdown(const QString &markdown);

private:
    // A file that isn't there yet is begun; one that can't be read is left alone.
    bool change(const std::function<void(BulletFile &)> &with, QString *problem) const;

    QString m_filePath;
};
