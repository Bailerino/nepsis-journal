#pragma once

#include "remembrance.h"

#include <QDate>
#include <QString>
#include <QVector>
#include <functional>

class BulletFile;

// Somebody prayed for by name. In the file, after the bullet, it reads
// "Nicholas — my brother [name day: 12-06]" or "Maria [reposed: 2026-11-14]".
struct CommemorationEntry {
    QString name;
    QString note;
    NameDay nameDay = {};
    QDate reposed = {};

    // A mark that can't be understood is the user's own, and stays in the words.
    static CommemorationEntry fromText(const QString &text);
    QString text() const { return writtenInto({}); }
    // The line it was read from, with only what has changed written anew.
    QString writtenInto(const QString &line) const;

    bool operator==(const CommemorationEntry &other) const {
        return name == other.name && note == other.note && nameDay == other.nameDay && reposed == other.reposed;
    }
};

struct PomyanikData {
    QVector<CommemorationEntry> living;
    QVector<CommemorationEntry> inNeed;
    QVector<CommemorationEntry> departed;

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
    bool change(const QString &list, int index, const CommemorationEntry &was, const CommemorationEntry &entry,
                QString *problem = nullptr) const;
    bool move(const QString &from, int index, const CommemorationEntry &expected, const QString &to,
              QString *problem = nullptr) const;

private:
    QString sourcePath() const;
    bool edit(const std::function<bool(BulletFile &)> &change, QString *problem) const;

    QString m_filePath;
    QString m_legacyPath;
};
