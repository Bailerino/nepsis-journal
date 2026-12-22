#pragma once

#include "patristics.h"

#include <QString>
#include <QVector>

// The user's own sayings, custom-quotes.md. People edit it by hand too, so a
// change here rereads the file and touches only the line it concerns.
class CustomQuoteStore {
public:
    explicit CustomQuoteStore(const QString &filePath);

    static constexpr int BaseQuoteId = 1000;

    QString filePath() const { return m_filePath; }

    // When the file can't be read there are no sayings and `problem` says why.
    QVector<PatristicQuote> load(QString *problem = nullptr) const;

    bool add(const PatristicQuote &quote, QString *problem = nullptr) const;
    bool remove(int index, const PatristicQuote &expected, QString *problem = nullptr) const;

    static QVector<PatristicQuote> fromMarkdown(const QString &markdown);

private:
    QString m_filePath;
};
