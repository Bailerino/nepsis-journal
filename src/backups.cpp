#include "backups.h"
#include "journalstore.h"
#include "textfile.h"
#include "privatestorage.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFuture>
#include <QPromise>
#include <QThreadPool>
#include <QTemporaryDir>
#include <algorithm>

namespace {

constexpr int WeeklyKept = 8;
constexpr int BeforeRestoreKept = 3;
constexpr int ReplacedKept = 20;

const QString StampFormat = QStringLiteral("yyyy-MM-dd_HH-mm-ss");
const QString BeforeRestore = QStringLiteral("_before-restore");

// What Nepsis keeps beside the days. An older journal may still have its
// commemorations under their first name.
const QStringList Lists = {
    QStringLiteral("intercessions.md"),
    QStringLiteral("commemorations.md"),
    QStringLiteral("custom-quotes.md"),
};
const QString Settings = QStringLiteral("nepsis.json");

} // namespace

BackupStore::BackupStore(const QString &data, const QString &entries)
    : m_data(QDir::cleanPath(data))
    , m_entries(QDir(m_data).relativeFilePath(QDir::cleanPath(entries))) {}

BackupStore::Files BackupStore::filesIn(const QString &data, QStringList *leftOut) const {
    Files files;
    const auto add = [&](const QString &path, const QFileInfo &info) {
        if (info.isSymLink()) {
            if (leftOut)
                *leftOut << info.fileName();
        } else if (info.isFile())
            files.insert(path, {info.size(), info.lastModified()});
    };
    const QDir days(data + '/' + m_entries);
    if (QFileInfo(days.path()).isSymLink())
        return files;
    for (const QFileInfo &info : days.entryInfoList({QStringLiteral("*.md")}, QDir::Files)) {
        if (JournalStore::dayOf(info.fileName()).isValid())
            add(QDir::cleanPath(m_entries + '/' + info.fileName()), info);
    }
    for (const QString &name : Lists)
        add(name, QFileInfo(data + '/' + name));
    // Settings alone aren't worth a copy.
    if (!files.isEmpty())
        add(Settings, QFileInfo(data + '/' + Settings));
    return files;
}

QVector<BackupStore::Copy> BackupStore::copies() const {
    QVector<Copy> copies;
    if (QFileInfo(folder()).isSymLink())
        return copies;
    for (const QFileInfo &info : QDir(folder()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
        Copy copy;
        copy.name = info.fileName();
        QString stamp = copy.name;
        if (stamp.endsWith(BeforeRestore)) {
            stamp.chop(BeforeRestore.size());
            copy.beforeRestore = true;
        }
        copy.made = QDateTime::fromString(stamp, StampFormat);
        if (!copy.made.isValid())
            continue; // not one of ours
        const Files files = filesIn(info.filePath());
        for (auto it = files.cbegin(); it != files.cend(); ++it)
            copy.days += JournalStore::dayOf(QFileInfo(it.key()).fileName()).isValid();
        copies.append(copy);
    }
    std::sort(copies.begin(), copies.end(), [](const Copy &a, const Copy &b) { return a.name > b.name; });
    return copies;
}

bool BackupStore::isDue(const QDateTime &now) const {
    const QVector<Copy> made = copies();
    if (made.isEmpty())
        return true;
    // A copy from the future comes from a clock that was wrong.
    const QDate newest = made.first().made.date();
    return newest <= now.date().addDays(-7) || newest > now.date();
}

BackupStore::Result BackupStore::make(const QDateTime &now) const {
    Result result;
    if (QFileInfo(m_data + '/' + m_entries).isSymLink()) {
        result.problem = TextFile::tr("Choose a journal folder without a symbolic link.");
        return result;
    }
    const Files files = filesIn(m_data, &result.leftOut);
    const QVector<Copy> made = copies();
    if (files.isEmpty() || (!made.isEmpty() && filesIn(folder() + '/' + made.first().name) == files))
        return result;

    QDateTime stamp = now;
    while (QFileInfo::exists(folder() + '/' + stamp.toString(StampFormat)))
        stamp = stamp.addSecs(1);
    result.made = copyTo(stamp.toString(StampFormat), files, &result);
    if (result.made)
        prune();
    return result;
}

bool BackupStore::copyTo(const QString &name, const Files &files, Result *result) const {
    // Under another name until it is whole, so a copy cut short by a full disk
    // or a power cut is never taken for a good one.
    if (QFileInfo(folder()).isSymLink() || !PrivateStorage::makePath(folder())) {
        result->problem = TextFile::tr("The folder %1 can't be created").arg(folder());
        return false;
    }
    QTemporaryDir partial(folder() + "/.partial-XXXXXX");
    if (!partial.isValid()) {
        result->problem = partial.errorString();
        return false;
    }
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        const QString to = partial.filePath(it.key());
        if (!PrivateStorage::makePath(QFileInfo(to).absolutePath())) {
            result->problem = TextFile::tr("The folder %1 can't be created").arg(QFileInfo(to).absolutePath());
            return false;
        }
        QFile original(m_data + '/' + it.key());
        // One that can't be read leaves a gap, and the rest is still copied.
        if (!original.open(QIODevice::ReadOnly)) {
            result->leftOut << QFileInfo(it.key()).fileName();
            continue;
        }
        // Copy the bytes, never the source permissions. The timestamp tells
        // the next backup whether this entry has changed.
        QFile copy(to);
        if (!copy.open(QIODevice::WriteOnly | QIODevice::NewOnly, PrivateStorage::FileMode)) {
            result->problem = copy.errorString();
            return false;
        }
        while (!original.atEnd()) {
            const QByteArray block = original.read(65536);
            if (original.error() != QFileDevice::NoError || copy.write(block) != block.size()) {
                result->problem = original.error() != QFileDevice::NoError ? original.errorString() : copy.errorString();
                return false;
            }
        }
        if (copy.pos() != it->size) {
            result->problem = TextFile::tr("A file changed during the backup. Please try again.");
            return false;
        }
        if (!copy.flush() || !copy.setFileTime(it->modified, QFileDevice::FileModificationTime)) {
            result->problem = copy.errorString();
            return false;
        }
    }
    if (!QDir().rename(partial.path(), folder() + '/' + name)) {
        result->problem = TextFile::tr("The folder %1 can't be created").arg(folder() + '/' + name);
        return false;
    }
    partial.setAutoRemove(false);
    return true;
}

BackupStore::Result BackupStore::restore(const QString &name, const QDateTime &now) const {
    Result result;
    const QString from = folder() + '/' + name;
    if (name.isEmpty() || name.startsWith('.') || name.contains('/') || QFileInfo(folder()).isSymLink()
        || QFileInfo(from).isSymLink() || QFileInfo(m_data + '/' + m_entries).isSymLink()) {
        result.problem = TextFile::tr("There is nothing in this copy");
        return result;
    }
    const Files wanted = filesIn(from, &result.leftOut);
    if (wanted.isEmpty()) {
        result.problem = TextFile::tr("There is nothing in this copy");
        return result;
    }

    const Files present = filesIn(m_data, &result.leftOut);
    if (!present.isEmpty()) {
        QDateTime stamp = now;
        while (QFileInfo::exists(folder() + '/' + stamp.toString(StampFormat) + BeforeRestore))
            stamp = stamp.addSecs(1);
        if (!copyTo(stamp.toString(StampFormat) + BeforeRestore, present, &result))
            return result;
    }

    for (auto it = wanted.cbegin(); it != wanted.cend(); ++it) {
        const QString path = m_data + '/' + it.key();
        const QString fileName = QFileInfo(path).fileName();
        // What couldn't be copied a moment ago isn't written over either.
        if (result.leftOut.contains(fileName))
            continue;
        QFile copy(from + '/' + it.key());
        if (!copy.open(QIODevice::ReadOnly)) {
            result.leftOut << fileName;
            continue;
        }
        const QByteArray bytes = copy.readAll();
        if (copy.error() != QFileDevice::NoError) {
            result.problem = copy.errorString();
            return result;
        }
        const TextFile current = TextFile::read(path);
        if (current.state == TextFile::Readable && current.bytes == bytes)
            continue;
        if (!TextFile::write(path, bytes, &result.problem))
            return result;
    }
    result.made = true;
    prune();
    return result;
}

void BackupStore::prune() const {
    int weekly = 0;
    int beforeRestore = 0;
    for (const Copy &copy : copies()) {
        const bool keep = copy.beforeRestore ? ++beforeRestore <= BeforeRestoreKept : ++weekly <= WeeklyKept;
        if (!keep)
            QDir(folder() + '/' + copy.name).removeRecursively();
    }
}

bool BackupStore::keepReplaced(const QDate &day, const QByteArray &bytes, const QDateTime &now, QString *problem) const {
    const QString replaced = folder() + QStringLiteral("/replaced");
    if (QFileInfo(folder()).isSymLink() || QFileInfo(replaced).isSymLink()) {
        if (problem)
            *problem = TextFile::tr("The folder %1 can't be created").arg(replaced);
        return false;
    }
    QString path;
    for (QDateTime stamp = now; path.isEmpty() || QFileInfo::exists(path); stamp = stamp.addSecs(1))
        path = replaced + '/' + day.toString(Qt::ISODate) + QStringLiteral("_replaced-") + stamp.toString(StampFormat)
             + QStringLiteral(".md");
    if (!TextFile::write(path, bytes, problem))
        return false;
    const QStringList kept = QDir(replaced).entryList({QStringLiteral("*_replaced-*.md")}, QDir::Files, QDir::Time);
    for (const QString &old : kept.mid(ReplacedKept))
        QFile::remove(replaced + '/' + old);
    return true;
}

Backups::Backups(const QString &data, const QString &entries, QObject *parent)
    : QObject(parent)
    , m_store(data, entries) {}

void Backups::run(const std::function<Done(const BackupStore &)> &job) {
    if (m_busy)
        return;
    m_busy = true;
    m_outcome.clear();
    m_problem.clear();
    m_leftOut.clear();
    emit changed();

    // The job has its own copy of the store. When Nepsis quits meanwhile, Qt
    // waits for the thread, so the copy is finished all the same.
    QPromise<Done> promise;
    promise.future().then(this, [this](const Done &done) {
        m_busy = false;
        m_outcome = done.outcome;
        m_problem = done.result.problem;
        m_leftOut = done.result.leftOut;
        m_copies.clear();
        for (const BackupStore::Copy &copy : done.copies) {
            m_copies.append(QVariantMap{
                {QStringLiteral("name"), copy.name},
                {QStringLiteral("date"), copy.made.date()},
                {QStringLiteral("made"), copy.made},
                {QStringLiteral("days"), copy.days},
                {QStringLiteral("beforeRestore"), copy.beforeRestore},
            });
        }
        emit changed();
        if (done.restoring)
            emit restored();
    });
    QThreadPool::globalInstance()->start([promise = std::move(promise), job, store = m_store]() mutable {
        promise.start();
        Done done = job(store);
        done.copies = store.copies();
        promise.addResult(done);
        promise.finish();
    });
}

void Backups::refresh() {
    run([](const BackupStore &) { return Done(); });
}

void Backups::makeIfDue(const QDateTime &now) {
    run([now](const BackupStore &store) {
        Done done;
        if (store.isDue(now))
            done.result = store.make(now);
        // Nobody asked for this one, so only a failure is worth a word.
        if (!done.result.problem.isEmpty())
            done.outcome = QStringLiteral("failed");
        return done;
    });
}

void Backups::makeNow(const QDateTime &now) {
    run([now](const BackupStore &store) {
        Done done;
        done.result = store.make(now);
        done.outcome = !done.result.problem.isEmpty() ? QStringLiteral("failed")
                     : done.result.made               ? QStringLiteral("made")
                                                      : QStringLiteral("unchanged");
        return done;
    });
}

void Backups::restore(const QString &name, const QDateTime &now) {
    run([name, now](const BackupStore &store) {
        Done done;
        done.restoring = true;
        done.result = store.restore(name, now);
        done.outcome = done.result.made ? QStringLiteral("restored") : QStringLiteral("failed");
        return done;
    });
}
