#pragma once

#include <QString>
#include <QVector>
#include <functional>

class BulletFile;

struct CommemorationEntry {
    QString name;
    QString note;

    // As it stands in the file, after the bullet.
    QString text() const;
    static CommemorationEntry fromText(const QString &text);
    bool operator==(const CommemorationEntry &other) const { return name == other.name && note == other.note; }
};

struct PomyanikData {
    QVector<CommemorationEntry> living;
    QVector<CommemorationEntry> inNeed;
    QVector<CommemorationEntry> departed;

    int totalCount() const { return living.size() + inNeed.size() + departed.size(); }
    bool operator==(const PomyanikData &other) const {
        return living == other.living && inNeed == other.inNeed && departed == other.departed;
    }

    static PomyanikData fromMarkdown(const QString &markdown);
};

// The commemoration book, intercessions.md. People edit it by hand too, so a
// change here rereads the file and touches only the line it concerns. The
// lists are "living", "in_need" and "departed".
class PomyanikStore {
public:
    // The older file is read until the new one exists.
    explicit PomyanikStore(const QString &filePath = {}, const QString &legacyPath = {});

    QString filePath() const { return m_filePath; }

    // When the file can't be read the lists are empty and `problem` says why.
    PomyanikData load(QString *problem = nullptr) const;

    bool add(const QString &list, const CommemorationEntry &entry, QString *problem = nullptr) const;
    bool remove(const QString &list, int index, const CommemorationEntry &expected, QString *problem = nullptr) const;
    bool move(const QString &from, int index, const CommemorationEntry &expected, const QString &to,
              QString *problem = nullptr) const;

private:
    QString sourcePath() const;
    bool change(const std::function<bool(BulletFile &)> &edit, QString *problem) const;

    QString m_filePath;
    QString m_legacyPath;
};
