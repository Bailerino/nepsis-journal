#pragma once

#include <QString>
#include <QVector>

struct CommemorationEntry {
    QString name;
    QString note;
};

struct PomyanikData {
    QVector<CommemorationEntry> living;
    QVector<CommemorationEntry> inNeed;
    QVector<CommemorationEntry> departed;

    int totalCount() const { return living.size() + inNeed.size() + departed.size(); }

    QString toMarkdown() const;
    static PomyanikData fromMarkdown(const QString &markdown);
};

class PomyanikStore {
public:
    explicit PomyanikStore(const QString &filePath);

    QString filePath() const { return m_filePath; }
    PomyanikData load() const;
    bool save(const PomyanikData &data, QString *errorMessage = nullptr) const;

private:
    QString m_filePath;
};
