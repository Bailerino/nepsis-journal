#pragma once

#include "patristics.h"

#include <QString>
#include <QVector>

class CustomQuoteStore {
public:
    explicit CustomQuoteStore(const QString &filePath);

    static constexpr int BaseQuoteId = 1000;

    QString filePath() const { return m_filePath; }
    QVector<PatristicQuote> load() const;
    bool save(const QVector<PatristicQuote> &quotes, QString *errorMessage = nullptr) const;

    static QString toMarkdown(const QVector<PatristicQuote> &quotes);
    static QVector<PatristicQuote> fromMarkdown(const QString &markdown);

private:
    QString m_filePath;
};
