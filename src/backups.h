#pragma once

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>
#include <functional>

// The copies themselves: folders in backups/ beside the journal, laid out as
// the journal is, so one can also be copied back by hand. They guard against
// mistakes. A failed disk takes them along with the journal.
//
// Confession notes are left out on purpose. Once they are cleared after
// confession, no copy of them should turn up later.
class BackupStore {
public:
    struct Copy {
        QString name;
        QDateTime made;
        int days = 0;
        bool beforeRestore = false;
    };
    struct Result {
        bool made = false; // or put back
        QStringList leftOut; // files that couldn't be read, by name
        QString problem;
    };

    // `data` holds intercessions.md and the settings, `entries` the days.
    BackupStore(const QString &data, const QString &entries);

    QString folder() const { return m_data + QStringLiteral("/backups"); }
    QVector<Copy> copies() const; // newest first

    // A copy is due when the newest is a week old.
    bool isDue(const QDateTime &now) const;
    // Copies the journal, unless nothing changed since the newest copy.
    Result make(const QDateTime &now) const;
    // Puts back what a copy holds. Days written since are kept, and the
    // present state is copied first, so this too can be taken back.
    Result restore(const QString &name, const QDateTime &now) const;

    // Keeps a version of a day that lost to another one.
    bool keepReplaced(const QDate &day, const QByteArray &bytes, const QDateTime &now, QString *problem) const;

private:
    struct Stamp {
        qint64 size = 0;
        QDateTime modified;
        bool operator==(const Stamp &other) const { return size == other.size && modified == other.modified; }
    };
    using Files = QHash<QString, Stamp>; // by path, relative to the journal's folder

    Files filesIn(const QString &data, QStringList *leftOut = nullptr) const;
    bool copyTo(const QString &name, const Files &files, Result *result) const;
    void prune() const;

    QString m_data;
    QString m_entries; // relative to m_data
};

// Makes the copies without holding up the window.
class Backups : public QObject {
    Q_OBJECT

    // Newest first: name, date, made, days, beforeRestore.
    Q_PROPERTY(QVariantList copies READ copies NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // What the last thing asked for came to: "", "made", "unchanged",
    // "restored" or "failed", and for the last, why.
    Q_PROPERTY(QString outcome READ outcome NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(QStringList leftOut READ leftOut NOTIFY changed)

public:
    Backups(const QString &data, const QString &entries, QObject *parent = nullptr);

    const BackupStore &store() const { return m_store; }
    QVariantList copies() const { return m_copies; }
    bool busy() const { return m_busy; }
    QString outcome() const { return m_outcome; }
    QString problem() const { return m_problem; }
    QStringList leftOut() const { return m_leftOut; }

    // Reads the list of copies, for a page that is about to show it.
    Q_INVOKABLE void refresh();
    void makeIfDue(const QDateTime &now);
    void makeNow(const QDateTime &now);
    void restore(const QString &name, const QDateTime &now);

signals:
    void changed();
    // A restore is over, whether or not all of it worked.
    void restored();

private:
    struct Done {
        BackupStore::Result result;
        QVector<BackupStore::Copy> copies;
        QString outcome;
        bool restoring = false;
    };
    void run(const std::function<Done(const BackupStore &)> &job);

    BackupStore m_store;
    QVariantList m_copies;
    bool m_busy = false;
    QString m_outcome;
    QString m_problem;
    QStringList m_leftOut;
};
