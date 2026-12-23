#include "booksaver.h"

#include "portalfilepicker.h"
#include "printedbook.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QPromise>
#include <QStandardPaths>
#include <QThreadPool>
#include <QUrl>

BookSaver::BookSaver(const JournalBook &book, QObject *parent)
    : QObject(parent)
    , m_book(book) {
    connect(&book, &JournalBook::turned, this, &BookSaver::forget);
}

// The pages are drawn with fonts that go when the program does.
BookSaver::~BookSaver() {
    m_job.waitForFinished();
}

void BookSaver::setPicker(FilePicker *picker) {
    m_picker = picker;
    connect(picker, &FilePicker::chosen, this, &BookSaver::write);
    connect(picker, &FilePicker::failed, this, [this](const QString &why) { tell({}, why); });
}

QString BookSaver::savedAs() const {
    const QString home = QDir::homePath() + '/';
    return m_file.startsWith(home) ? QStringLiteral("~/") + m_file.mid(home.size()) : m_file;
}

void BookSaver::save() {
    const QList<JournalBook::Paragraph> text = m_book.paragraphs();
    if (m_busy || text.isEmpty())
        return;
    forget();
    // The book may be turned while the dialog is open.
    m_title = m_book.title();
    m_text = text;
    if (!m_picker)
        setPicker(new PortalFilePicker(QStringLiteral("org.freedesktop.portal.Desktop"), this));
    QString folder = m_folder;
    if (!QFileInfo(folder).isDir())
        folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (!QFileInfo(folder).isDir())
        folder = QDir::homePath();
    m_picker->savePdf(QUrl::fromLocalFile(folder + QStringLiteral("/Nepsis ") + m_title + QStringLiteral(".pdf")));
}

void BookSaver::write(const QUrl &file) {
    if (!file.isLocalFile()) {
        tell({}, tr("Nepsis can only save to a folder on this computer."));
        return;
    }
    const QString path = file.toLocalFile();
    m_folder = QFileInfo(path).absolutePath();
    m_busy = true;
    tell({}, {});

    // A year takes a moment, and the window goes on meanwhile.
    QPromise<QString> promise;
    m_job = promise.future();
    m_job.then(this, [this, path](const QString &problem) {
        m_busy = false;
        tell(problem.isEmpty() ? path : QString(), problem.isEmpty() ? QString() : tr("The book couldn't be saved: %1").arg(problem));
    });
    QThreadPool::globalInstance()->start([promise = std::move(promise), book = PrintedBook(m_title, m_text), path]() mutable {
        promise.start();
        promise.addResult(book.save(path));
        promise.finish();
    });
}

void BookSaver::show() const {
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_file));
}

void BookSaver::forget() {
    if (!m_file.isEmpty() || !m_problem.isEmpty())
        tell({}, {});
}

void BookSaver::tell(const QString &file, const QString &problem) {
    m_file = file;
    m_problem = problem;
    emit changed();
}
