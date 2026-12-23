#pragma once

#include "journalbook.h"

#include <QFuture>
#include <QObject>
#include <QString>

class FilePicker;
class QUrl;

// Saves the book as it lies open, as a PDF to print or to keep: what is on its page
// and nothing else.
class BookSaver : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool busy READ isBusy NOTIFY changed)
    // What became of it: the file it was saved as, from ~ on, or what went wrong.
    // Both are empty again once the book is turned.
    Q_PROPERTY(QString savedAs READ savedAs NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

public:
    explicit BookSaver(const JournalBook &book, QObject *parent = nullptr);
    ~BookSaver() override;

    // For a test to answer instead of the desktop's file dialog.
    void setPicker(FilePicker *picker);

    bool isBusy() const { return m_busy; }
    QString savedAs() const;
    QString problem() const { return m_problem; }

    // Asks where to, and saves it there.
    Q_INVOKABLE void save();
    Q_INVOKABLE void show() const;
    Q_INVOKABLE void forget();

signals:
    void changed();

private:
    void write(const QUrl &file);
    void tell(const QString &file, const QString &problem);

    const JournalBook &m_book;
    FilePicker *m_picker = nullptr;
    QString m_title;
    QList<JournalBook::Paragraph> m_text;
    QString m_folder;
    QFuture<QString> m_job;
    bool m_busy = false;
    QString m_file;
    QString m_problem;
};
