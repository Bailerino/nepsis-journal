#include <QAccessible>
#include <QClipboard>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QGlyphRun>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibraryInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QRawFont>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QThread>
#include <QtQuickTest/quicktest.h>
#include <QtTest>
#include <csignal>
#include <functional>
#include <numeric>
#include <sys/resource.h>
#include <sys/stat.h>

#include "backend.h"
#include "backups.h"
#include "bulletfile.h"
#include "churchday.h"
#include "churchyear.h"
#include "customquotes.h"
#include "dates.h"
#include "folding.h"
#include "intercessions.h"
#include "journalbook.h"
#include "journalstore.h"
#include "liturgical.h"
#include "memories.h"
#include "patristics.h"
#include "pomyanik.h"
#include "portalfilepicker.h"
#include "printedbook.h"
#include "remembrance.h"
#include "reminders.h"
#include "sayings.h"
#include "scripture.h"
#include "search.h"
#include "singleinstance.h"
#include "theme.h"
#include "thoughts.h"
#include "throughthefast.h"
#include "today.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

QByteArray read(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// The user's own lines that are no longer anywhere in the file.
QStringList linesGone(const QByteArray &before, const QByteArray &after) {
    const QList<QByteArray> kept = after.split('\n');
    QStringList gone;
    for (const QByteArray &line : before.split('\n')) {
        if (!line.trimmed().isEmpty() && !kept.contains(line))
            gone << QString::fromUtf8(line);
    }
    return gone;
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// The lines of a page that are shown with nothing in them, by what they stand in.
QStringList blankLines(QQuickItem *page) {
    QStringList blank;
    for (QQuickItem *child : page->childItems()) {
        if (!child->isVisible())
            continue;
        if (child->inherits("QQuickText") && child->height() > 0 && child->property("text").toString().isEmpty())
            blank << QString::fromLatin1(page->metaObject()->className()) + ' ' + page->objectName();
        blank << blankLines(child);
    }
    return blank;
}

JournalEntry markedDay(const QDate &date, const QStringList &evening, const QStringList &morning = {}) {
    JournalEntry entry;
    entry.date = date;
    entry.eveningThoughts = evening;
    entry.morningThoughts = morning;
    return entry;
}

// So many days written one after the other, with a thought on those named by
// their place, the first being 0.
QList<JournalEntry> daysFrom(const QDate &first, int count, const QMap<QString, QList<int>> &evenings) {
    QList<JournalEntry> days;
    for (int i = 0; i < count; ++i) {
        QStringList came;
        for (auto it = evenings.cbegin(); it != evenings.cend(); ++it) {
            if (it.value().contains(i))
                came << it.key();
        }
        days << markedDay(first.addDays(i), came);
    }
    return days;
}

// What is said of each thought marked on these days, which come oldest first.
QMap<QString, QString> toldOf(QList<JournalEntry> days, Archdiocese archdiocese = Archdiocese::Antiochian) {
    std::reverse(days.begin(), days.end());
    QMap<QString, QString> told;
    for (const Thoughts::Rhythm &rhythm : Thoughts::rhythms(days, CalendarStyle::RevisedJulian, archdiocese))
        told.insert(rhythm.key, Thoughts::inWords(rhythm));
    return told;
}

// A journal with something written on each of these days, the latest first.
struct Pages {
    explicit Pages(const QList<QDate> &dates) {
        for (const QDate &date : dates) {
            days << JournalEntry();
            days.last().date = date;
            days.last().morningGratitude = date.toString(Qt::ISODate);
        }
    }
    JournalBook::Reader reader() {
        return [this](const QDate &since) {
            qsizetype count = 0;
            while (count < days.size() && days[count].date >= since)
                ++count;
            return QSpan<const JournalEntry>(days.constData(), count);
        };
    }
    QList<JournalEntry> days;
};

// The lines of the book as a reader has them.
QStringList told(const JournalBook &book) {
    QTextDocument page;
    page.setHtml(book.text());
    return page.toPlainText().split('\n');
}

// A PDF as other programs read it: here poppler's.
struct Pdf {
    explicit Pdf(const QString &path) {
        QString text = asked("pdftotext", {"-layout", path, "-"});
        // Some letters are joined in one character, which a search takes for them.
        for (const auto &[joined, letters] : {std::pair("\ufb00", "ff"), {"\ufb01", "fi"}, {"\ufb02", "fl"}, {"\ufb03", "ffi"}, {"\ufb04", "ffl"}})
            text.replace(joined, letters);
        for (const QString &page : text.split('\f', Qt::SkipEmptyParts)) {
            pages << QStringList();
            for (const QString &line : page.split('\n')) {
                if (!line.trimmed().isEmpty())
                    pages.last() << line.simplified();
            }
        }
        static const QRegularExpression placed("<word xMin=\"(.+?)\" yMin=\"(.+?)\" xMax=\"(.+?)\" yMax=\"(.+?)\">(.*?)</word>");
        for (const QString &page : asked("pdftotext", {"-bbox", path, "-"}).split("<page ").mid(1)) {
            places << QList<Place>();
            for (auto word = placed.globalMatch(page); word.hasNext();) {
                const QRegularExpressionMatch found = word.next();
                const auto at = [&found](int i) { return found.captured(i).toDouble(); };
                places.last() << Place{found.captured(5), QRectF(QPointF(at(1), at(2)), QPointF(at(3), at(4)))};
            }
        }
        info = asked("pdfinfo", {path});
        for (const QString &row : asked("pdffonts", {path}).split('\n', Qt::SkipEmptyParts).mid(2))
            fonts << row.simplified();
    }
    static QString asked(const QString &tool, const QStringList &arguments) {
        QProcess program;
        program.start(tool, arguments);
        if (!program.waitForFinished(20000) || program.exitCode() != 0)
            qWarning().noquote() << tool << program.errorString() << program.readAllStandardError();
        return QString::fromUtf8(program.readAllStandardOutput());
    }
    // All its words, whatever line they stand in.
    QString words() const {
        QStringList all;
        for (const QStringList &page : pages)
            all << page;
        return all.join(' ').simplified();
    }

    // Where a word stands on its page, in points.
    struct Place {
        QString word;
        QRectF at;
    };

    QList<QStringList> pages; // the lines of each
    QList<QList<Place>> places;
    QString info;
    QStringList fonts;
};

// Stands in for the desktop's file dialog. A test answers it with chosen().
struct FakePicker : FilePicker {
    void savePdf(const QUrl &suggested) override { asked << suggested; }
    QList<QUrl> asked;
};

// Stands in for xdg-desktop-portal, under a name of its own on the same bus.
struct FakePortal : QDBusVirtualObject {
    FakePortal() {
        bus.registerVirtualObject("/org/freedesktop/portal/desktop", this, QDBusConnection::SubPath);
        bus.registerService(name);
    }
    ~FakePortal() override { QDBusConnection::disconnectFromBus("nepsis-tests-portal"); }

    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override {
        if (message.member() == "Close") {
            closed << message.path();
        } else if (message.member() == "SaveFile" && message.interface() == "org.freedesktop.portal.FileChooser") {
            asked << message.arguments();
            const QString token = qdbus_cast<QVariantMap>(message.arguments().at(2)).value("handle_token").toString();
            requests << "/org/freedesktop/portal/desktop/request/" + message.service().mid(1).replace('.', '_') + '/' + (path.isEmpty() ? token : path);
            connection.send(refuses ? message.createErrorReply("org.freedesktop.portal.Error.Failed", "No dialog today")
                                    : message.createReply(QVariant::fromValue(QDBusObjectPath(requests.last()))));
        }
        return true;
    }
    // 0 is a file that was chosen, 1 that nothing was.
    void answer(const QString &request, uint response, const QVariantMap &results) {
        QDBusMessage signal = QDBusMessage::createSignal(request, "org.freedesktop.portal.Request", "Response");
        signal << response << results;
        bus.send(signal);
        settle();
    }
    // Once the bus has answered both sides, whatever was sent before has arrived.
    void settle() const {
        const QDBusMessage ping = QDBusMessage::createMethodCall("org.freedesktop.DBus", "/", "org.freedesktop.DBus.Peer", "Ping");
        bus.call(ping);
        QDBusConnection::sessionBus().call(ping);
        QCoreApplication::processEvents();
    }

    const QString name = QStringLiteral("org.nepsis.TestPortal%1").arg(QCoreApplication::applicationPid());
    QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "nepsis-tests-portal");
    QString path;         // of the requests, when it isn't what the caller expects
    bool refuses = false;
    QList<QVariantList> asked;
    QStringList requests;
    QStringList closed;
};

// Puts the program's own language back, which a Translator changes, so that no
// test hangs on the one before it.
struct LanguageKept {
    ~LanguageKept() {
        QLocale::setDefault(locale);
        QGuiApplication::setLayoutDirection(direction);
    }
    const QLocale locale;
    const Qt::LayoutDirection direction = QGuiApplication::layoutDirection();
};

// The app comes in English only, so the tests bring a translation of their own to see
// that it can speak another language: the English words with "Zz" before each, and the
// dates of a desktop in German. This is the folder with both.
QString catalogsForTests() {
    static const QTemporaryDir folder;
    static const bool written = [] {
        const QByteArray english = read(":/i18n/en.json");
        QJsonObject other = QJsonDocument::fromJson(english).object();
        for (auto it = other.begin(); it != other.end(); ++it) {
            if (it.value().isString()) {
                it.value() = "Zz " + it.value().toString();
                continue;
            }
            QJsonObject forms = it.value().toObject();
            for (auto form = forms.begin(); form != forms.end(); ++form)
                form.value() = "Zz " + form.value().toString();
            it.value() = forms;
        }
        return write(folder.path() + "/en.json", english)
            && write(folder.path() + "/de.json", QJsonDocument(other).toJson());
    }();
    return written ? folder.path() : QString();
}

// The app's own language, as its window has it: "A year ago", not "1 years ago".
struct Speaking {
    explicit Speaking(const QByteArray &language = "en")
        : written(write(dir.path() + "/language", language + '\n'))
        , translator(dir.path() + "/language", catalogsForTests()) {
        QCoreApplication::installTranslator(&translator);
    }
    ~Speaking() { QCoreApplication::removeTranslator(&translator); }

    LanguageKept kept;
    QTemporaryDir dir;
    bool written;
    Translator translator;
};

// The program itself, started where there is no display and no session, as over
// ssh or by a timer, by a user whose home is this folder.
struct Printed {
    Printed(const QString &home, const QStringList &arguments, const QString &dataFolder = {}) {
        QProcessEnvironment environment;
        environment.insert("HOME", home);
        environment.insert("XDG_RUNTIME_DIR", home);
        environment.insert("LC_ALL", "C.UTF-8");
        if (!dataFolder.isEmpty())
            environment.insert("NEPSIS_DATA_DIR", dataFolder);
        QProcess program;
        program.setProcessEnvironment(environment);
        program.start(QCoreApplication::applicationDirPath() + "/nepsis", arguments);
        if (program.waitForFinished(20000) && program.exitStatus() == QProcess::NormalExit)
            exitCode = program.exitCode();
        out = QString::fromUtf8(program.readAllStandardOutput());
        errors = QString::fromUtf8(program.readAllStandardError());
    }
    QJsonObject json() const { return QJsonDocument::fromJson(out.toUtf8()).object(); }

    int exitCode = -1; // unless it came to its own end
    QString out;
    QString errors;
};

// Every file and folder there is in a folder, hidden ones too.
QStringList everythingIn(const QString &folder) {
    QStringList found;
    QDirIterator files(folder, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (files.hasNext())
        found << QDir(folder).relativeFilePath(files.next());
    found.sort();
    return found;
}

// The widget on Omarchy's bar, with stand-ins for the shell around it.
struct BarWidget {
    explicit BarWidget(const QVariantMap &settings = {}, bool vertical = false) {
        const QString shell = QFINDTESTDATA("shell/qs");
        engine.setImportPathList({QFileInfo(shell).absolutePath(), QLibraryInfo::path(QLibraryInfo::QmlImportsPath)});
        QObject::connect(&engine, &QQmlEngine::warnings, &engine, [this](const QList<QQmlError> &errors) {
            for (const QQmlError &error : errors)
                warnings << error.toString();
        });
        QQmlComponent host(&engine);
        host.setData("import QtQuick\n"
                     "QtObject {\n"
                     "    property bool vertical: false\n"
                     "    property bool sessionLocked: false\n"
                     "    property var ran: []\n"
                     "    property string tooltip\n"
                     "    function run(command) { ran = ran.concat([command]) }\n"
                     "    function showTooltip(target, text) { tooltip = text }\n"
                     "}\n", {});
        bar.reset(host.create());
        bar->setProperty("vertical", vertical);
        QQmlComponent file(&engine, QUrl::fromLocalFile(QFINDTESTDATA("../share/omarchy-plugin/BarWidget.qml")));
        widget.reset(file.createWithInitialProperties({{"bar", QVariant::fromValue(bar.data())}, {"settings", settings}}));
        for (const QQmlError &error : file.errors())
            warnings << error.toString();
    }
    ~BarWidget() {
        for (const QString &warning : std::as_const(warnings))
            QTest::qFail(qPrintable(warning), __FILE__, __LINE__);
    }

    QObject *part(const char *name) const { return widget->findChild<QObject *>(name); }
    QObject *button() const { return part("button"); }
    QString label() const { return button()->property("labelText").toString(); }
    QString tooltip() const { return button()->property("tooltipText").toString(); }

    // Whether it has asked nepsis, and waits for the answer.
    bool asks() const { return part("process")->property("running").toBool(); }
    void answer(const QJsonObject &day, int exitCode = 0) { answer(QJsonDocument(day).toJson(), exitCode); }
    void answer(const QByteArray &printed, int exitCode = 0) {
        QMetaObject::invokeMethod(part("process"), "ended", Q_ARG(QVariant, exitCode), Q_ARG(QVariant, QString::fromUtf8(printed)));
    }
    bool hover(bool over) const { return button()->setProperty("tooltipHovered", over); }

    QQmlEngine engine;
    QScopedPointer<QObject> bar;
    QScopedPointer<QObject> widget;
    QStringList warnings;
};

// The app's real window, on a journal in a folder of its own.
struct TestWindow {
    TestWindow(const QString &folder, const QDate &today)
        : translator(folder + "/language", catalogsForTests())
        , theme(folder)
        , backend(folder + "/entries", today) {
        QCoreApplication::installTranslator(&translator);
        QObject::connect(&engine, &QQmlEngine::warnings, &engine, [this](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        if (!engine.rootObjects().isEmpty())
            window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    }
    ~TestWindow() { QCoreApplication::removeTranslator(&translator); }

    bool isReady() {
        if (!window || !QTest::qWaitForWindowExposed(window))
            return false;
        window->requestActivate();
        return QTest::qWaitForWindowActive(window);
    }
    // The new size arrives as an event, and the page is laid out for it after that.
    bool resize(const QSize &size) {
        window->resize(size);
        return QTest::qWaitFor([&] { return window->contentItem()->size() == size.toSizeF(); }) && QQuickTest::qWaitForPolish(window);
    }
    QQuickItem *find(const QString &name) { return item(window->contentItem(), name); }
    void press(int key, Qt::KeyboardModifiers modifiers = {}) { QTest::keyClick(window, Qt::Key(key), modifiers); }
    void type(const QByteArray &text) {
        for (const char ch : text)
            QTest::keyClick(window, ch);
    }
    // Keeps a picture of a state only reached by hand, to look at, when
    // NEPSIS_SHOTS names a folder for it.
    void picture(const QString &name) {
        if (const QString folder = qEnvironmentVariable("NEPSIS_SHOTS"); !folder.isEmpty()) {
            QTest::qWait(300);
            window->grabWindow().save(folder + '/' + name + ".png");
        }
    }
    // Lands where the item stands once the layout has settled, as a hand's click
    // would: what has just been opened still moves for a frame.
    void click(QQuickItem *on) {
        QVERIFY(on);
        QVERIFY(QQuickTest::qWaitForPolish(window));
        QTest::mouseClick(window, Qt::LeftButton, {}, on->mapToScene(QPointF(on->width() / 2, on->height() / 2)).toPoint());
    }

    LanguageKept kept;
    Translator translator;
    Theme theme;
    Backend backend;
    QStringList warnings;
    QQmlApplicationEngine engine;
    QQuickWindow *window = nullptr;
};

// Three lines on every day of 2026 from January to October, on the first of
// November and to the 20th of December, with an examination under them.
bool writeTheYear(const QString &folder) {
    const QByteArray words = QByteArray("Bread on the table, and enough of it for whoever came in from the rain. ").repeated(3);
    bool written = QDir(folder).mkpath("entries");
    for (QDate date(2026, 1, 1); date <= QDate(2026, 12, 20); date = date.addDays(date.month() == 11 ? 30 : 1))
        written = written && write(folder + "/entries/" + date.toString(Qt::ISODate) + ".md",
                                   "## Morning\n\n### Gratitude\n" + words + "\n\n## Evening\n\n### Examination\nI was sharp.\n");
    return written;
}

// The book as it lies open in the window.
struct OpenBook {
    explicit OpenBook(TestWindow &app) : app(app), sheet(app.find("mainFlick")) {}

    QQuickItem *words() const { return app.find("bookText"); }
    QString text() const { return words()->property("text").toString(); }
    QQuickTextDocument *shown() const { return words()->property("textDocument").value<QQuickTextDocument *>(); }

    qreal scrolled() const { return sheet->property("contentY").toReal(); }
    void scrollBy(qreal by) const { sheet->setProperty("contentY", scrolled() + by); }
    qreal end() const { return sheet->property("contentHeight").toReal() - sheet->height(); }
    // How far a day's heading is below the place where the eye rests, a third of
    // the way down the window.
    qreal headed(const QString &day) const {
        QRectF line;
        QMetaObject::invokeMethod(words(), "positionToRectangle", Q_RETURN_ARG(QRectF, line), Q_ARG(int, JournalBook::beginningOf(shown(), day)));
        return words()->mapToItem(sheet, line.topLeft()).y() - sheet->height() / 3;
    }
    // Once the page is laid out anew and the reader's place is found in it.
    bool isSettled() const {
        return QQuickTest::qWaitForPolish(app.window)
            && QTest::qWaitFor([this] { return !app.find("bookView")->property("onceLaidOut").value<QJSValue>().isCallable(); });
    }

    TestWindow &app;
    QQuickItem *sheet;
};

// The Day in the window, with what the Fathers say on a day of the fast and the
// place to write beside it.
struct OpenDay {
    explicit OpenDay(TestWindow &app) : app(app), sheet(app.find("mainFlick")) {}

    QString view() const { return app.window->property("activeView").toString(); }
    QString shown() const { return app.backend.churchDay()->dateIso(); }
    QQuickItem *editor() const { return app.find("fastWritingEditor"); }
    QString written() const { return editor()->property("text").toString(); }
    qreal scrolled() const { return sheet->property("contentY").toReal(); }
    qreal end() const { return sheet->property("contentHeight").toReal() - sheet->height(); }
    bool isShown(const QString &name) const { return app.find(name) && app.find(name)->isVisible(); }
    // The first line of what an item shows, from the top of the page's window.
    qreal below(const QString &name) const { return app.find(name)->mapToItem(sheet, QPointF()).y(); }
    // The writing at the foot of the page, with the pen in it.
    bool takePen() const {
        if (!QQuickTest::qWaitForPolish(app.window))
            return false;
        app.press(Qt::Key_End);
        const bool there = QTest::qWaitFor([this] { return qFuzzyCompare(scrolled(), end()); });
        app.press(Qt::Key_Tab);
        return there && editor()->hasActiveFocus();
    }

    TestWindow &app;
    QQuickItem *sheet;
};

// The key by which a name is known, from its place in one of the lists.
int keyOf(const Intercessions &names, const QString &list, int index) {
    const QVariantList all = list == "living" ? names.living() : list == "in_need" ? names.inNeed() : names.departed();
    return all.value(index).toMap().value("key").toInt();
}

// The page of names in the window, and what stands in one of its rows.
struct OpenNames {
    explicit OpenNames(TestWindow &app) : app(app) {}

    QQuickItem *row(const QString &list, int index) const { return app.find(QString("nameRow_%1_%2").arg(list).arg(index)); }
    QQuickItem *in(const QString &list, int index, const QString &what) const { return item(row(list, index), what); }
    bool isOpen(const QString &list, int index) const { return row(list, index) && row(list, index)->property("opened").toBool(); }
    // Every name that is open: never more than one.
    QStringList open() const {
        QStringList found;
        for (const QString list : {"living", "in_need", "departed"}) {
            for (int i = 0; row(list, i); ++i) {
                if (isOpen(list, i))
                    found << QString("%1 %2").arg(list).arg(i);
            }
        }
        return found;
    }
    QString text(const QString &list, int index, const QString &what) const {
        const QQuickItem *shown = in(list, index, what);
        return shown && shown->isVisible() ? shown->property("text").toString() : QString();
    }
    bool hasKeyboard(const QString &list, int index, const QString &what) const {
        const QQuickItem *there = in(list, index, what);
        return there && there->hasActiveFocus();
    }
    // Writes something else in a field that has the keyboard.
    void writeInstead(const QByteArray &text) const {
        app.press(Qt::Key_A, Qt::ControlModifier);
        app.press(Qt::Key_Delete);
        app.type(text);
    }
    // The pointer arrives from beside it: one that doesn't move isn't noticed.
    void hover(QQuickItem *on) const {
        QVERIFY(on);
        QVERIFY(QQuickTest::qWaitForPolish(app.window));
        const QPoint there = on->mapToScene(QPointF(on->width() / 2, on->height() / 2)).toPoint();
        QTest::mouseMove(app.window, there + QPoint(4, 0));
        QTest::mouseMove(app.window, there);
    }

    TestWindow &app;
};

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), or mark for later with
// QT_TR_NOOP(), and whether a call passes it a count. It walks the code a token
// at a time, so a string never hides a comment or the other way round, C++'s
// adjacent literals join, and QML's single quotes count. A text that isn't a
// literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr" && word != "QT_TR_NOOP") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

// Stands in for the browser and remembers what it was asked to open.
class Browser : public QObject {
    Q_OBJECT

public:
    explicit Browser(const QString &scheme = QStringLiteral("https")) : scheme(scheme) { QDesktopServices::setUrlHandler(scheme, this, "open"); }
    ~Browser() override { QDesktopServices::unsetUrlHandler(scheme); }
    Q_INVOKABLE void open(const QUrl &page) { pages << page; }

    const QString scheme;
    QList<QUrl> pages;
};

class NepsisTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void iconsLoadAndNameTheirSource() {
        QVERIFY(Patristics::sacredIcons().size() >= 8);
        for (const SacredIcon &icon : Patristics::sacredIcons()) {
            QString path = icon.resourcePath;
            const QImage image(path.replace(QStringLiteral("qrc:/"), QStringLiteral(":/")));
            QVERIFY2(!image.isNull(), qPrintable("Failed to load icon: " + path));
            QVERIFY(image.width() >= 200);
            QVERIFY(image.height() >= 200);
            QVERIFY(qstrlen(icon.title) > 0 && qstrlen(icon.provenance) > 0);
            QVERIFY2(icon.link.startsWith("https://commons.wikimedia.org/wiki/File:"), qPrintable(icon.key));
        }
    }

    // The words themselves are compared with their books by tools/check-texts.py,
    // which needs the internet. This is what can be told without it.
    void everySayingHasItsFullReference() {
        const auto object = [](const QString &path) { return QJsonDocument::fromJson(read(path)).object(); };
        const QJsonObject books = object(":/data/books.json");
        const QJsonObject data = object(":/data/sayings.json");
        const QJsonObject authors = data["authors"].toObject();
        const QJsonArray sayings = data["sayings"].toArray();
        QVERIFY(sayings.size() >= 120);

        static const QRegularExpression days("^(any|lent|fast|\\d\\d-\\d\\d(\\.\\.\\d\\d-\\d\\d)?"
                                             "|pascha([+-]\\d+)?(\\.\\.pascha[+-]\\d+)?)$");
        QSet<QString> icons;
        for (const SacredIcon &icon : Patristics::sacredIcons())
            icons << icon.key;

        QStringList faults;
        const auto check = [&faults](bool fine, const QString &what) {
            if (!fine)
                faults << what;
        };
        const auto checkDays = [&](const QJsonValue &names, const QString &of) {
            for (const QJsonValue &name : names.toArray())
                check(days.match(name.toString()).hasMatch(), of + ": days " + name.toString());
        };
        QSet<int> ids;
        QSet<QString> quoted, heard;
        for (const QJsonValue &saying : sayings) {
            const int id = saying["id"].toInt();
            const QString of = QString::number(id);
            // Below 100 are the app's first sayings and from 1000 on the
            // user's own. Both stand in files already written.
            check(id >= 100 && id < CustomQuoteStore::BaseQuoteId && !ids.contains(id), of + ": id");
            const QString text = saying["text"].toString();
            check(!text.isEmpty() && text == text.simplified() && !text.contains('"'), of + ": text");
            check(authors.contains(saying["author"].toString()), of + ": author");
            check(books.contains(saying["book"].toString()), of + ": book");
            check(!saying["place"].toString().isEmpty(), of + ": place");
            check(icons.contains(saying["icon"].toString()), of + ": icon");
            const QString link = saying["link"].toString();
            check(link.startsWith("https://archive.org/") || link.startsWith("https://www.ccel.org/"), of + ": link");
            checkDays(saying["days"], of);
            ids << id;
            quoted << saying["book"].toString();
            heard << saying["author"].toString();
        }
        for (const QJsonValue &reading : object(":/data/fasts.json"))
            quoted << reading["book"].toString();
        for (const QString &key : books.keys()) {
            const QJsonObject book = books[key].toObject();
            for (const char *field : {"title", "translation", "published", "link"})
                check(!book[QLatin1String(field)].toString().isEmpty(), key + ": " + field);
            // What was printed before 1931 is free for all to use.
            check(book["year"].toInt() > 1800 && book["year"].toInt() < 1931, key + ": year");
            check(quoted.contains(key), key + ": quoted nowhere");
        }
        for (const QString &key : authors.keys()) {
            check(!authors[key]["name"].toString().isEmpty(), key + ": name");
            checkDays(authors[key]["days"], key);
            check(heard.contains(key), key + ": says nothing");
        }
        QVERIFY2(faults.isEmpty(), qPrintable(faults.join("; ")));

        // And all of it reaches the page.
        QCOMPARE(Sayings::all().size(), sayings.size());
        QCOMPARE(Sayings::all().first().author, QStringLiteral("Abba Poemen"));
        QCOMPARE(Sayings::all().first().source,
                 QStringLiteral("The Paradise of the Holy Fathers, vol. II, p. 69, tr. E. A. Wallis Budge (1907)"));
    }

    // The settings list every book once, and those of one Father together, whether
    // the sayings or the fasts quote them. A few books are nobody's in particular.
    void theSourcesListEachBookOnce() {
        QTemporaryDir dir;
        const Backend backend(dir.path(), QDate(2026, 12, 23));
        QStringList books, fathers;
        for (const QVariant &value : backend.quotedBooks()) {
            const QVariantMap book = value.toMap();
            const QString author = book["author"].toString();
            books << author + ": " + book["title"].toString();
            if (!author.isEmpty() && (fathers.isEmpty() || fathers.last() != author))
                fathers << author;
        }
        QCOMPARE(books.size(), QJsonDocument::fromJson(read(":/data/books.json")).object().size());
        QVERIFY2(books.removeDuplicates() == 0, qPrintable(books.join("; ")));
        QVERIFY2(fathers.removeDuplicates() == 0, qPrintable(fathers.join("; ")));
        // One that only the fasts are read from comes after his others.
        QCOMPARE(books.indexOf("St. Athanasius the Great: Festal Letters"),
                 books.indexOf("St. Athanasius the Great: On the Incarnation of the Word") + 1);
        QStringList ofTheFasts = ThroughTheFast::books();
        QCOMPARE(ofTheFasts.removeDuplicates(), 0);
    }

    // Great Lent with Holy Week, and the Nativity Fast, have a reading for each of
    // their days, in either calendar, and no other day has one.
    void everyDayOfTheFastsHasItsReading() {
        QStringList faults, heard;
        for (const CalendarStyle style : {CalendarStyle::RevisedJulian, CalendarStyle::OldCalendar}) {
            QStringList read;
            for (QDate date(2027, 1, 14); date < QDate(2028, 1, 14); date = date.addDays(1)) {
                const LiturgicalDay day = Liturgical::dayInfo(date, style);
                const bool inFast = day.season == Season::GreatLent || day.season == Season::HolyWeek || day.season == Season::NativityFast;
                const auto reading = ThroughTheFast::reading(day);
                if (reading.has_value() != inFast)
                    faults << date.toString(Qt::ISODate) + (inFast ? ": nothing to read" : ": read outside a fast");
                if (!reading)
                    continue;
                read << reading->text;
                const qsizetype words = reading->text.split(' ').size();
                if (words < 60 || words > 180 || reading->text != reading->text.simplified() || reading->text.contains('"'))
                    faults << date.toString(Qt::ISODate) + ": text";
                static const QRegularExpression whole("^\\S.+, \\S.+, (tr\\.|Oxford translation).+ \\(18\\d\\d\\)$");
                if (reading->from.isEmpty() || !whole.match(reading->reference).hasMatch())
                    faults << date.toString(Qt::ISODate) + ": " + reading->from + " | " + reading->reference;
                if (!reading->link.startsWith("https://www.ccel.org/ccel/schaff/"))
                    faults << date.toString(Qt::ISODate) + ": " + reading->link;
            }
            QCOMPARE(read.size(), 88);
            QCOMPARE(QSet<QString>(read.cbegin(), read.cend()).size(), 88);
            if (heard.isEmpty())
                heard = read;
            QCOMPARE(read, heard);
        }
        QVERIFY2(faults.isEmpty(), qPrintable(faults.join("; ")));

        // Each is read on the day it was chosen for.
        const auto on = [](const QDate &date, CalendarStyle style = CalendarStyle::RevisedJulian) {
            return ThroughTheFast::reading(Liturgical::dayInfo(date, style)).value_or(Passage());
        };
        QVERIFY(on({2027, 3, 15}).text.startsWith("Let us all take up our sacrifices"));
        QCOMPARE(on({2027, 3, 15}).from, QString("St. Athanasius the Great"));
        QVERIFY2(on({2027, 3, 15}).reference.startsWith("Festal Letters, XLV, "), qPrintable(on({2027, 3, 15}).reference));
        QVERIFY(on({2027, 4, 24}).text.contains("Lazarus")); // his Saturday
        QCOMPARE(on({2026, 12, 6}).text, on({2026, 12, 19}, CalendarStyle::OldCalendar).text); // St. Nicholas
    }

    // Both fasts are of forty days. Lent's end on the Friday before Lazarus is
    // raised, and Holy Week comes after them.
    void theFortyDaysAreCounted() {
        const auto counted = [](const QDate &first, int days, CalendarStyle style) {
            QList<int> numbers;
            for (int i = 0; i < days; ++i)
                numbers << ThroughTheFast::dayOfForty(Liturgical::dayInfo(first.addDays(i), style));
            return numbers;
        };
        QList<int> forty(40);
        std::iota(forty.begin(), forty.end(), 1);
        for (const CalendarStyle style : {CalendarStyle::RevisedJulian, CalendarStyle::OldCalendar}) {
            // Cheesefare Sunday, the forty days, and nine more to Pascha.
            QCOMPARE(counted({2027, 3, 14}, 50, style), QList<int>{0} + forty + QList<int>(9, 0));
            const QDate eve = style == CalendarStyle::RevisedJulian ? QDate(2027, 11, 14) : QDate(2027, 11, 27);
            QCOMPARE(counted(eve, 42, style), QList<int>{0} + forty + QList<int>{0});
        }
    }

    // So is what the names are read with, from the Church's own book.
    void theNamesAreReadInTheChurchsWords() {
        QTemporaryDir dir;
        const Intercessions names(dir.path() + "/intercessions.md", dir.path() + "/commemorations.md", QDate(2026, 12, 23));
        const auto standsOn = [](const Passage &prayer, int page) {
            return prayer.reference == QStringLiteral("Service Book of the Holy Orthodox-Catholic Apostolic Church, p. %1, "
                                                      "tr. Isabel Florence Hapgood (1906)").arg(page)
                && prayer.link == QStringLiteral("https://archive.org/details/cu31924029363128/page/%1/mode/1up").arg(page);
        };
        const Passage each = names.atEachName(), forgotten = names.forTheForgotten();
        QCOMPARE(each.text, QStringLiteral("Call to remembrance, O Lord, …"));
        QVERIFY2(standsOn(each, 74), qPrintable(each.reference));
        QVERIFY2(forgotten.text.startsWith("And those whom we, through ignorance, or forgetfulness, or the multitude of names,"),
                 qPrintable(forgotten.text));
        QCOMPARE(forgotten.from, QStringLiteral("The Liturgy of St. Basil the Great"));
        QVERIFY2(standsOn(forgotten, 109), qPrintable(forgotten.reference));
    }

    void everyDayOpensWithASayingThatFits() {
        const auto ids = [](const QVector<PatristicQuote> &quotes) {
            QSet<int> found;
            for (const PatristicQuote &quote : quotes)
                found << quote.id;
            return found;
        };
        struct Year {
            int year;
            CalendarStyle style;
            QMap<int, int> daysOf; // on how many of its days a saying can come
        };
        const QMap<int, int> alike = {
            {100, 365}, // for any day
            {109, 365}, // for the ladder's days, and any other
            {183, 1},   // "Christ is born, glorify ye Him."
            {156, 7},   // from the Nativity to the year's end
            {192, 1},   // of Thomas, on his Sunday
            {180, 7},   // for Bright Week
            {225, 9},   // from the Ascension to its leave-taking
            {206, 48},  // for Great Lent, with Holy Week
        };
        QVector<Year> years = {{2026, CalendarStyle::RevisedJulian, alike}, {2027, CalendarStyle::RevisedJulian, alike},
                               {2026, CalendarStyle::OldCalendar, alike},   {2027, CalendarStyle::OldCalendar, alike}};
        // Of fasting, for all four fasts: the Apostles' differs in length.
        years[0].daysOf[198] = 48 + 21 + 14 + 40;
        years[1].daysOf[198] = 48 + 1 + 14 + 40;
        years[2].daysOf[198] = 48 + 34 + 14 + 40;
        years[3].daysOf[198] = 48 + 14 + 14 + 40;

        QSet<int> met;
        for (const Year &expected : std::as_const(years)) {
            QMap<int, int> daysOf;
            for (QDate date(expected.year, 1, 1); date.year() == expected.year; date = date.addDays(1)) {
                const LiturgicalDay day = Liturgical::dayInfo(date, expected.style);
                const PatristicQuote opening = Sayings::forDay(date, expected.style);
                const QVector<PatristicQuote> round = Sayings::roundFor(date, expected.style);
                const QByteArray on = date.toString(Qt::ISODate).toLatin1();
                QVERIFY2(!opening.text.isEmpty() && !opening.source.isEmpty(), on);
                QVERIFY2(!round.isEmpty() && round.first().id == opening.id, on);
                const QSet<int> found = ids(round);
                QVERIFY2(found.size() == round.size(), on); // each comes once
                for (int id : found)
                    ++daysOf[id];
                met << opening.id;
                // A feast keeps its icon, whatever is read beneath it.
                for (const PatristicQuote &quote : round)
                    QVERIFY2(day.suggestedIconKey.isEmpty() || quote.iconKey == day.suggestedIconKey, on);
            }
            for (auto it = expected.daysOf.cbegin(); it != expected.daysOf.cend(); ++it) {
                QVERIFY2(daysOf.value(it.key()) == it.value(),
                         qPrintable(QStringLiteral("%1 on %2 days of %3").arg(it.key()).arg(daysOf.value(it.key())).arg(expected.year)));
            }
        }
        // Two years in two calendars are enough for all of them to have their turn.
        QStringList unmet;
        for (const PatristicQuote &quote : Sayings::all()) {
            if (!met.contains(quote.id))
                unmet << QString::number(quote.id);
        }
        QVERIFY2(unmet.isEmpty(), qPrintable(unmet.join(' ')));
    }

    void feastsAndSaintsHaveTheirOwnSayings() {
        const auto opening = [](const QDate &date, CalendarStyle style = CalendarStyle::RevisedJulian) {
            return Sayings::forDay(date, style);
        };
        const QVector<QPair<QDate, QSet<int>>> feasts = {
            {{2026, 2, 22}, {115, 120, 126, 161, 208}},           // Forgiveness Sunday
            {{2026, 3, 1}, {234, 235, 259}},                      // of the icons, on the Sunday of Orthodoxy
            {{2026, 3, 8}, {111, 253}},                           // St. Gregory Palamas
            {{2026, 3, 22}, {109, 240}},                          // the ladder, for St. John Climacus
            {{2026, 4, 9}, {157}},                                // Great Thursday
            {{2026, 4, 10}, {188, 189}},                          // Great Friday
            {{2026, 4, 11}, {190}},                               // Great Saturday
            {{2026, 4, 12}, {179, 237, 238}},                     // Pascha
            {{2026, 4, 15}, {180, 187, 237, 238}},                // Bright Week
            {{2026, 4, 19}, {192}},                               // Thomas Sunday
            {{2026, 5, 21}, {225}},                               // the Ascension
            {{2026, 5, 31}, {186}},                               // Pentecost
            {{2026, 8, 6}, {224}},                                // the Transfiguration
            {{2027, 1, 6}, {185}},                                // Theophany
            {{2026, 12, 28}, {156, 169, 181, 184, 227}},          // the days after the Nativity
            {{2026, 12, 25}, {183, 222}},                         // the Nativity
        };
        for (const auto &[date, ids] : feasts) {
            const int id = opening(date).id;
            QVERIFY2(ids.contains(id), qPrintable(date.toString(Qt::ISODate) + ": " + QString::number(id)));
        }
        const QSet<int> &nativity = feasts.last().second;
        QVERIFY(nativity.contains(opening({2027, 1, 7}, CalendarStyle::OldCalendar).id));
        QVERIFY(!nativity.contains(opening({2026, 12, 25}, CalendarStyle::OldCalendar).id));

        QCOMPARE(opening({2027, 1, 17}).author, QStringLiteral("St. Anthony the Great"));
        QCOMPARE(opening({2026, 11, 13}).author, QStringLiteral("St. John Chrysostom"));
        QCOMPARE(opening({2026, 11, 26}, CalendarStyle::OldCalendar).author, QStringLiteral("St. John Chrysostom"));
        QCOMPARE(opening({2027, 1, 1}).author, QStringLiteral("St. Basil the Great"));
        QCOMPARE(opening({2027, 1, 1}).iconKey, QStringLiteral("basil"));

        // A feast that has more than one hears each in its turn.
        QSet<int> heard;
        for (int year = 2026; year < 2029; ++year)
            heard << opening(Liturgical::orthodoxPascha(year)).id;
        QCOMPARE(heard, QSet<int>({179, 237, 238}));
        QVERIFY(opening({2026, 12, 25}).id != opening({2027, 12, 25}).id);

        // Asked for another, the Nativity is heard out before anything else:
        // what is for the day itself, then what is for the days after it too.
        PatristicQuote theirs;
        theirs.text = QStringLiteral("Refuse to hurry.");
        const QVector<PatristicQuote> round =
            Sayings::roundFor({2026, 12, 25}, CalendarStyle::RevisedJulian, {theirs, theirs});
        const auto between = [&round](int from, int to) {
            QSet<int> ids;
            for (int i = from; i < to; ++i)
                ids << round.at(i).id;
            return ids;
        };
        QCOMPARE(between(0, 2), nativity);
        QCOMPARE(between(2, 7), QSet<int>({156, 169, 181, 184, 227}));

        // So are the saint's own on their day, in Lent as well.
        bool hisAreOver = false;
        for (const PatristicQuote &quote : Sayings::roundFor({2026, 3, 18})) {
            const bool his = quote.author == QLatin1String("St. Cyril of Jerusalem");
            QVERIFY2(!his || !hisAreOver, qPrintable(quote.text));
            hisAreOver = !his;
        }
        QVERIFY(hisAreOver);
    }

    void noSayingComesBackTooSoon() {
        // Those for the days that follow a feast, which are fewer than the days.
        QSet<int> ofFeasts;
        const QJsonObject data = QJsonDocument::fromJson(read(":/data/sayings.json")).object();
        for (const QJsonValue &saying : data["sayings"].toArray()) {
            for (const QJsonValue &days : saying["days"].toArray()) {
                if (days.toString().contains(".."))
                    ofFeasts << saying["id"].toInt();
            }
        }
        QStringList tooSoon;
        for (CalendarStyle style : {CalendarStyle::RevisedJulian, CalendarStyle::OldCalendar}) {
            QHash<int, QDate> last;
            for (QDate date(2026, 1, 1); date.year() < 2041; date = date.addDays(1)) {
                const int id = Sayings::forDay(date, style).id;
                if (last.contains(id) && last[id].daysTo(date) < (ofFeasts.contains(id) ? 4 : 14))
                    tooSoon << QStringLiteral("%1 on %2 and %3").arg(id).arg(last[id].toString(Qt::ISODate), date.toString(Qt::ISODate));
                last[id] = date;
            }
        }
        QVERIFY2(tooSoon.isEmpty(), qPrintable(tooSoon.join("; ")));
    }

    // Qt has no year before the first, whose Pascha this January would go by. A file
    // with such a date must not keep the rest of the journal shut.
    void theFirstOfAllDaysOpensToo() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/0001-01-01.md", "## Reflection\n\nLong ago.\n"));
        Backend backend(dir.path(), QDate(2026, 12, 23));
        QCOMPARE(backend.entries().size(), 1);
        backend.selectDate(QStringLiteral("0001-01-01"));
        QCOMPARE(backend.reflectionBody(), QStringLiteral("Long ago."));
        for (const auto style : {CalendarStyle::RevisedJulian, CalendarStyle::OldCalendar}) {
            for (QDate date(1, 1, 1); date.year() == 1; date = date.addDays(1))
                QVERIFY2(!Sayings::forDay(date, style).text.isEmpty(), qPrintable(date.toString(Qt::ISODate)));
        }
        backend.previousDay();
        QVERIFY(!backend.quoteText().isEmpty());
    }

    void markdownRoundTripAndAtomicSave() {
        QTemporaryDir dir;
        JournalStore store(dir.path());
        const QDate day(2026, 12, 21);

        JournalEntry entry = store.load(day);
        entry.morningStates = {QStringLiteral("peaceful"), QStringLiteral("grateful")};
        entry.eveningStates = {QStringLiteral("watchful")};
        entry.morningGratitude = QStringLiteral("Quiet morning light and health.");
        entry.morningWatchfulness = QStringLiteral("Guard against impatience\nand distraction.");
        entry.morningIntention = QStringLiteral("Listen attentively to others.");
        entry.eveningThanksgiving = QStringLiteral("A peaceful walk after work.");
        entry.eveningExamination = QStringLiteral("Spoke too quickly once—apologized.");
        entry.eveningEntrusting = QStringLiteral("Placing tomorrow's worries in God's hands.");
        entry.reflectionBody = QStringLiteral("Stillness begins with slowing down.\n\nLord Jesus Christ, have mercy.");

        QString error;
        QVERIFY2(store.save(entry, &error), qPrintable(error));
        QVERIFY(store.exists(day));

        const JournalEntry loaded = store.load(day);
        QCOMPARE(loaded.date, day);
        QCOMPARE(loaded.morningStates, entry.morningStates);
        QCOMPARE(loaded.eveningStates, entry.eveningStates);
        QCOMPARE(loaded.morningGratitude, entry.morningGratitude);
        QCOMPARE(loaded.morningWatchfulness, entry.morningWatchfulness);
        QCOMPARE(loaded.morningIntention, entry.morningIntention);
        QCOMPARE(loaded.eveningThanksgiving, entry.eveningThanksgiving);
        QCOMPARE(loaded.eveningExamination, entry.eveningExamination);
        QCOMPARE(loaded.eveningEntrusting, entry.eveningEntrusting);
        QCOMPARE(loaded.reflectionBody, entry.reflectionBody);
        QCOMPARE(loaded.quoteAuthor, entry.quoteAuthor);
        QVERIFY(loaded.wordCount() > 30);
    }

    // What is written through the fast has a heading of its own in the day's file,
    // before the reflection, which holds everything to the end.
    void theFastsWritingHasItsPlaceInTheFile() {
        QTemporaryDir dir;
        JournalStore store(dir.path());
        const QDate day(2026, 12, 23);
        const QString path = dir.path() + "/2026-12-23.md";

        // A day without any says nothing of it.
        JournalEntry entry = store.load(day);
        entry.eveningEntrusting = "My brother.";
        entry.reflectionBody = "Snow.";
        QVERIFY(store.save(entry));
        QVERIFY(!read(path).contains("Fast"));
        const int words = entry.wordCount();

        entry.throughTheFast = "\nThe manger, again.\n\n### Later\nAnd the ox.\n";
        QVERIFY(store.save(entry));
        QVERIFY2(read(path).endsWith("### Entrusting\nMy brother.\n\n"
                                     "## Through the Fast\n\nThe manger, again.\n\n### Later\nAnd the ox.\n\n"
                                     "## Reflection\n\nSnow.\n"), read(path).constData());
        const JournalEntry loaded = store.load(day);
        QCOMPARE(loaded.throughTheFast, QString("The manger, again.\n\n### Later\nAnd the ox."));
        QCOMPARE(loaded.eveningEntrusting, QString("My brother."));
        QCOMPARE(loaded.reflectionBody, QString("Snow."));
        QCOMPARE(loaded.otherText(), QString());
        QCOMPARE(loaded.toMarkdown(), QString::fromUtf8(read(path)));
        QCOMPARE(entry.wordCount(), words + 8);

        // By itself it is reason enough to keep the day, and spaces are not.
        JournalEntry alone = store.load(day.addDays(-1));
        alone.throughTheFast = " \n";
        QVERIFY(!alone.hasContent());
        QVERIFY(store.save(alone));
        QVERIFY(!store.exists(alone.date));
        alone.throughTheFast = "The star.";
        QVERIFY(alone.hasContent() && !alone.hasMorning() && !alone.hasEvening() && !alone.hasReflection());
        QVERIFY(store.save(alone));
        QCOMPARE(store.load(alone.date).throughTheFast, QString("The star."));

        // In the list of days it comes after what was entrusted.
        QCOMPARE(alone.excerpt(), QString("The star."));
        QCOMPARE(entry.excerpt(), QString("My brother."));
        entry.eveningEntrusting.clear();
        QCOMPARE(entry.excerpt(), QString("The manger, again. ### Later And the ox."));

        // Inside a reflection the same words are only words.
        const QString reflected = "Snow.\n\n## Through the Fast\nA title of mine.";
        QCOMPARE(JournalEntry::fromMarkdown(day, "## Reflection\n\n" + reflected + '\n').reflectionBody, reflected);
    }

    void theThoughtsStandAtTheTopOfTheDaysFile() {
        QTemporaryDir dir;
        JournalStore store(dir.path());
        const QDate day(2026, 12, 21);
        const QString path = dir.path() + "/2026-12-21.md";

        // A day without them says nothing of them.
        JournalEntry entry = store.load(day);
        entry.morningGratitude = QStringLiteral("Snow.");
        QVERIFY(store.save(entry));
        QVERIFY(!read(path).contains("thoughts"));

        entry.morningThoughts = {QStringLiteral("anger")};
        entry.eveningThoughts = {QStringLiteral("vainglory"), QStringLiteral("anger")};
        QVERIFY(store.save(entry));
        QVERIFY2(read(path).contains("\nmorning_thoughts: [anger]\nevening_thoughts: [vainglory, anger]\n"), read(path).constData());
        const JournalEntry loaded = store.load(day);
        QCOMPARE(loaded.morningThoughts, entry.morningThoughts);
        QCOMPARE(loaded.eveningThoughts, entry.eveningThoughts);
        QCOMPARE(loaded.toMarkdown(), entry.toMarkdown());

        // Marking one is enough to have written that half of the day.
        JournalEntry marked;
        marked.date = day;
        marked.eveningThoughts = {QStringLiteral("pride")};
        QVERIFY(marked.hasEvening() && !marked.hasMorning() && marked.hasContent());
        std::swap(marked.morningThoughts, marked.eveningThoughts);
        QVERIFY(marked.hasMorning() && !marked.hasEvening() && marked.hasContent());

        // Written by hand: a list of lines, capitals, and a word of their own.
        const JournalEntry byHand = JournalEntry::fromMarkdown(
            day, "---\nmorning_thoughts: [Anger, \"Envy\"]\nevening_thoughts:\n  - Pride\n  - despair\ntags: [lent]\n---\n");
        QCOMPARE(byHand.morningThoughts, QStringList({"anger", "Envy"}));
        QCOMPARE(byHand.eveningThoughts, QStringList({"pride", "despair"}));
        QCOMPARE(byHand.extraFrontmatterLines, QStringList("tags: [lent]"));
        QVERIFY(byHand.toMarkdown().contains("\nmorning_thoughts: [anger, Envy]\nevening_thoughts: [pride, despair]\n"));
    }

    void theEightThoughtsAreToldInEvagriussWords() {
        QCOMPARE(Thoughts::keys(), QStringList({"gluttony", "lust", "avarice", "sadness", "anger", "acedia", "vainglory", "pride"}));
        int chapter = 7;
        for (const Thoughts::Thought &thought : Thoughts::all()) {
            QVERIFY2(thought.text.size() > 80, qPrintable(thought.key));
            QCOMPARE(thought.reference,
                     QStringLiteral("Evagrius of Pontus, Praktikos %1, tr. Luke Dysinger, O.S.B.").arg(chapter++));
            // Each has a name of its own, and not only the word in the file.
            QVERIFY2(Thoughts::name(thought.key) != thought.key, qPrintable(thought.key));
        }
        QCOMPARE(Thoughts::name("avarice"), QString("Love of money"));
        QCOMPARE(Thoughts::name("despair"), QString("despair"));
        QCOMPARE(Thoughts::saying().author, QString("Abba Poemen"));
        QVERIFY(Thoughts::saying().text.contains("prevent thy thoughts from coming"));
        QVERIFY(!Thoughts::saying().source.isEmpty() && !Thoughts::saying().link.isEmpty());

        // A day's own, and how many days each came on.
        const JournalEntry monday = markedDay({2026, 12, 21}, {"pride", "envy", "anger"}, {"lust", "anger"});
        QCOMPARE(Thoughts::on(monday, false), QStringList({"anger", "pride", "envy"}));
        QCOMPARE(Thoughts::on(monday, true), QStringList({"lust", "anger", "pride", "envy"}));
        const QList<JournalEntry> days{monday, markedDay({2026, 12, 20}, {"pride"}), markedDay({2026, 12, 19}, {}, {"pride"})};
        const auto counted = [&days](bool morningsToo) {
            QStringList all;
            for (const Thoughts::Count &count : Thoughts::count(days, morningsToo))
                all << QStringLiteral("%1 %2").arg(count.key).arg(count.days);
            return all.join(", ");
        };
        QCOMPARE(counted(false), QString("anger 1, pride 2, envy 1"));
        QCOMPARE(counted(true), QString("lust 1, anger 1, pride 3, envy 1"));
    }

    // The days are in the fall of 2026, when only Wednesdays, Fridays and the
    // Exaltation of the Cross are fast days, until the Nativity Fast.
    void aThoughtIsToldOnlyOnceItIsAPattern() {
        const Speaking english;
        const QDate monday(2026, 8, 31);
        using Told = QMap<QString, QString>;

        // Twice is nothing yet. Three times is told, without a reason that isn't there.
        QCOMPARE(toldOf(daysFrom(monday, 30, {{"anger", {0, 10}}})), Told());
        QCOMPARE(toldOf(daysFrom(monday, 30, {{"anger", {0, 10, 19}}})), Told({{"anger", "Marked on 3 days."}}));

        // Morning and evening are compared only by someone who marks both.
        QList<JournalEntry> days = daysFrom(monday, 30, {{"anger", {0, 10, 19, 24}}});
        days[3].morningThoughts = days[8].morningThoughts = days[15].morningThoughts = QStringList("pride");
        QCOMPARE(toldOf(days), Told({{"anger", "Marked on 4 days, mostly in the evening."},
                                     {"pride", "Marked on 3 days, mostly in the morning."}}));
        // Three evenings against two mornings is neither. A day marked twice is one day.
        days = daysFrom(monday, 30, {{"anger", {0, 10, 19}}});
        days[0].morningThoughts = days[5].morningThoughts = QStringList("anger");
        QCOMPARE(toldOf(days), Told({{"anger", "Marked on 4 days."}}));
        for (JournalEntry &day : days)
            std::swap(day.morningThoughts, day.eveningThoughts);
        QCOMPARE(toldOf(days), Told({{"anger", "Marked on 4 days."}}));

        // The same weekday, and the fast it falls on isn't told as well.
        QCOMPARE(toldOf(daysFrom(monday, 70, {{"anger", {4, 11, 18, 25, 32, 39}}})),
                 Told({{"anger", "Marked on 6 days. More often on a Friday than on other days."}}));

        // On fasts, whatever the weekday: two weeks of the Nativity Fast, after
        // two weeks that weren't. The Greeks keep the same fast.
        const QList<JournalEntry> fast = daysFrom({2026, 11, 2}, 28, {{"pride", {0}}, {"acedia", {14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27}}});
        const QString onFasts = "Marked on 14 days. More often on fast days than on others.";
        QCOMPARE(toldOf(fast), Told({{"acedia", onFasts}}));
        QCOMPARE(toldOf(fast, Archdiocese::Greek), Told({{"acedia", onFasts}}));
        QCOMPARE(toldOf(daysFrom(monday, 56, {{"gluttony", {0, 1, 3, 12, 13, 17, 21, 26, 29, 36, 41, 55}}})),
                 Told({{"gluttony", "Marked on 12 days. More often on days without a fast."}}));

        // After Pascha only the Greeks fast on Wednesdays and Fridays.
        const QList<JournalEntry> bright = daysFrom({2026, 4, 20}, 31, {{"pride", {2, 4, 9, 11, 16, 18, 23, 25, 30}}});
        const QString onWednesdays = "Marked on 9 days. More often on a Wednesday than on other days.";
        QCOMPARE(toldOf(bright), Told({{"pride", onWednesdays}}));
        QCOMPARE(toldOf(bright, Archdiocese::Greek), Told({{"pride", onWednesdays + " More often on fast days than on others."}}));

        // What the day after brings that wasn't there yet.
        QCOMPARE(toldOf(daysFrom(monday, 40, {{"anger", {0, 8, 17, 27, 38}}, {"sadness", {1, 9, 18, 28, 39}}})),
                 Told({{"anger", "Marked on 5 days. The next day often brings: Sadness."}, {"sadness", "Marked on 5 days."}}));
        // The next written day isn't the next day.
        days = daysFrom(monday, 40, {{"anger", {0, 8, 17, 27}}, {"sadness", {2, 10, 19, 29}}});
        for (int skipped : {28, 18, 9, 1})
            days.removeAt(skipped);
        QCOMPARE(toldOf(days), Told({{"anger", "Marked on 4 days."}, {"sadness", "Marked on 4 days."}}));
        // Nor is it news when it was there already.
        QCOMPARE(toldOf(daysFrom(monday, 40, {{"anger", {0, 8, 17, 27}}, {"sadness", {0, 1, 8, 9, 17, 18, 27, 28}}})).value("anger"),
                 QString("Marked on 4 days."));
    }

    void thePatternsFollowTheCalendarInTheSettings() {
        QTemporaryDir dir;
        for (const JournalEntry &day : daysFrom({2026, 11, 2}, 28, {{"pride", {0}}, {"acedia", {14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27}}}))
            QVERIFY(write(dir.path() + '/' + day.date.toString(Qt::ISODate) + ".md", day.toMarkdown().toUtf8() + "\nWritten.\n"));
        Backend backend(dir.path(), QDate(2026, 11, 29));
        backend.setPatternsRange("all");
        QCOMPARE(backend.totalEntries(), 28);
        const auto words = [&backend] { return backend.thoughtPatterns().value("rhythms").toList().first().toMap().value("words").toString(); };
        const QString onFasts = "Marked on 14 days. More often on fast days than on others.";
        QCOMPARE(words(), onFasts);
        // By the Old Calendar the fast has only just begun.
        QSignalSpy changed(&backend, &Backend::patternsChanged);
        backend.setCalendarStyle("julian");
        QCOMPARE(changed.size(), 1);
        QCOMPARE(words(), QString("Marked on 14 days."));
        backend.setArchdiocese("greek");
        QCOMPARE(changed.size(), 2);
        backend.setCalendarStyle("revised_julian");
        QCOMPARE(words(), onFasts);
    }

    // Months written before anyone marked a thought, or after the last time,
    // don't say that none came.
    void theDaysAroundTheMarkedOnesTellNothing() {
        const QList<int> inTheFast{77, 79, 82, 84, 87, 89, 92, 94, 95, 98};
        const QString alone = "Marked on 10 days.";
        QCOMPARE(toldOf(daysFrom({2026, 8, 31}, 99, {{"acedia", inTheFast}})).value("acedia"), alone);
        QCOMPARE(toldOf(daysFrom({2026, 11, 16}, 91, {{"acedia", {0, 2, 5, 7, 10, 12, 15, 17, 18, 21}}})).value("acedia"), alone);
        // With one marked in the summer and one long after Christmas, they do.
        QCOMPARE(toldOf(daysFrom({2026, 8, 31}, 168, {{"acedia", inTheFast}, {"pride", {0, 167}}})).value("acedia"),
                 QString("Marked on 10 days. More often on fast days than on others."));
    }

    // Thoughts that come on no day in particular are seldom told as if they did.
    void chanceIsNotToldAsAPattern() {
        int journals = 0;
        QStringList mistaken;
        for (quint32 seed = 1; seed <= 300; ++seed) {
            QRandomGenerator dice(seed);
            QMap<QString, QList<int>> marked;
            for (const char *key : {"anger", "acedia"}) {
                for (int day = 0; day < 90; ++day) {
                    if (dice.bounded(100) < 20)
                        marked[key] << day;
                }
            }
            const QMap<QString, QString> told = toldOf(daysFrom({2026, 9, 1}, 90, marked));
            for (const QString &words : told) {
                ++journals;
                if (words.count('.') > 1)
                    mistaken << words;
            }
        }
        QVERIFY(journals > 590);
        QVERIFY2(mistaken.size() < journals / 20, qPrintable(QString::number(mistaken.size()) + '\n' + mistaken.join('\n')));
    }

    void emptyDateCreatesNoGhostFile() {
        QTemporaryDir dir;
        JournalStore store(dir.path());
        const QDate day(2026, 12, 21);

        JournalEntry empty = store.load(day);
        QVERIFY(!empty.hasContent());
        QVERIFY(store.save(empty));
        QVERIFY(!store.exists(day));

        empty.morningGratitude = QStringLiteral("Thankful.");
        QVERIFY(store.save(empty));
        QVERIFY(store.exists(day));

        empty.morningGratitude.clear();
        QVERIFY(store.save(empty));
        QVERIFY(!store.exists(day));
    }

    void backendStreakSearchAndFilters() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);

        Backend backend(dir.path(), today);
        backend.toggleMorningState(QStringLiteral("peaceful"));
        backend.setMorningGratitude(QStringLiteral("Grateful for morning stillness."));
        QVERIFY(backend.saveNow());

        backend.previousDay();
        QCOMPARE(backend.currentDate(), today.addDays(-1));
        backend.setEveningThanksgiving(QStringLiteral("Thankful for mercy and candlelight."));
        QVERIFY(backend.saveNow());

        QCOMPARE(backend.streakDays(), 2);
        QCOMPARE(backend.totalEntries(), 2);

        backend.setHistoryFilter(QStringLiteral("morning"));
        QCOMPARE(backend.entries().size(), 1);
        backend.setHistoryFilter(QStringLiteral("evening"));
        QCOMPARE(backend.entries().size(), 1);
        backend.setHistoryFilter(QStringLiteral("all"));
        QCOMPARE(backend.entries().size(), 2);

        backend.setSearchQuery(QStringLiteral("candlelight"));
        QCOMPARE(backend.entries().size(), 1);
        QCOMPARE(backend.entries().first().toMap().value(QStringLiteral("dateIso")).toString(),
                 QStringLiteral("2026-12-20"));
    }

    // What today brings back: the same day of the Church's year, on whatever date
    // it fell, and then the same date.
    void todayBringsBackItsEarlierYears() {
        const Speaking english;
        const auto remembered = [](const QDate &today, const QList<QDate> &written, CalendarStyle style = CalendarStyle::RevisedJulian) {
            QList<JournalEntry> days;
            for (const QDate &date : written) {
                days << JournalEntry();
                days.last().date = date;
            }
            // Those of the Church's year are marked, as they are in gold on the page.
            QStringList told;
            for (const Memories::Memory &memory : Memories::on(today, days, style))
                told << memory.day.date.toString(Qt::ISODate) + (memory.inChurchYear ? " * " : " ") + memory.why;
            return told;
        };
        // An ordinary day: a month, three months, and every year.
        QCOMPARE(remembered(QDate(2026, 10, 7), {{2026, 10, 7}, {2026, 9, 7}, {2026, 8, 7}, {2026, 7, 7}, {2025, 10, 8}, {2025, 10, 7}, {2024, 10, 7}, {2016, 10, 7}}),
                 (QStringList{"2026-09-07 A month ago", "2026-07-07 3 months ago", "2025-10-07 A year ago", "2024-10-07 2 years ago", "2016-10-07 10 years ago"}));
        QCOMPARE(remembered(QDate(2026, 12, 22), {}), QStringList());
        // Pascha lines up with Pascha, and the days that hang on it with theirs.
        QCOMPARE(remembered(QDate(2027, 5, 2), {{2026, 5, 2}, {2026, 4, 12}, {2025, 5, 2}, {2025, 4, 20}}),
                 (QStringList{"2026-04-12 * Holy Pascha", "2025-04-20 * Holy Pascha", "2026-05-02 A year ago", "2025-05-02 2 years ago"}));
        QCOMPARE(remembered(QDate(2027, 3, 16), {{2026, 2, 24}}), QStringList{"2026-02-24 * Great Lent \u00b7 Week 1"});
        QCOMPARE(remembered(QDate(2027, 6, 27), {{2026, 6, 7}}), QStringList{"2026-06-07 * Sunday of All Saints"});
        QCOMPARE(remembered(QDate(2027, 6, 28), {{2026, 6, 8}}), QStringList()); // the first day after
        QCOMPARE(remembered(QDate(2027, 2, 21), {{2026, 2, 1}}), QStringList{"2026-02-01 * Sunday of the Publican & the Pharisee"});
        QCOMPARE(remembered(QDate(2027, 2, 20), {{2026, 1, 31}}), QStringList()); // the last day before
        // One of the two Saturdays of Souls isn't the other.
        QCOMPARE(remembered(QDate(2027, 3, 6), {{2026, 5, 30}, {2026, 2, 14}}), QStringList{"2026-02-14 * Saturday of Souls"});
        // A feast that keeps its date is told once, by its name.
        QCOMPARE(remembered(QDate(2026, 12, 25), {{2025, 12, 25}, {2024, 12, 25}}),
                 (QStringList{"2025-12-25 * Nativity of Christ", "2024-12-25 * Nativity of Christ"}));
        QCOMPARE(remembered(QDate(2026, 12, 25), {{2026, 11, 25}, {2025, 12, 25}}),
                 (QStringList{"2025-12-25 * Nativity of Christ", "2026-11-25 A month ago"}));
        // The feast itself, open to be written on, isn't a memory yet.
        QCOMPARE(remembered(QDate(2026, 12, 25), {{2027, 12, 25}, {2026, 12, 25}}), QStringList());
        // A Sunday that is named for a feast beside it goes with the feast.
        QCOMPARE(remembered(QDate(2026, 12, 20), {{2025, 12, 21}, {2025, 12, 20}}),
                 (QStringList{"2025-12-21 * Sunday before the Nativity", "2025-12-20 A year ago"}));
        // On the Old Calendar that Sunday may fall on either side of the New Year.
        QCOMPARE(remembered(QDate(2034, 12, 31), {{2034, 1, 1}}, CalendarStyle::OldCalendar), QStringList{"2034-01-01 * Sunday before the Nativity"});
        QCOMPARE(remembered(QDate(2027, 1, 7), {{2026, 1, 7}, {2025, 12, 25}}, CalendarStyle::OldCalendar), QStringList{"2026-01-07 * Nativity of Christ"});
        // When two feasts meet, each past year is told by the one it shares.
        QCOMPARE(remembered(QDate(2029, 3, 25), {{2028, 4, 2}, {2028, 3, 25}}),
                 (QStringList{"2028-04-02 * Sunday of St. Mary of Egypt", "2028-03-25 * Annunciation of the Theotokos"}));
        // The last days of a long month, and the day that comes every fourth year.
        QCOMPARE(remembered(QDate(2026, 10, 31), {{2026, 9, 30}, {2026, 7, 31}}), (QStringList{"2026-09-30 A month ago", "2026-07-31 3 months ago"}));
        QCOMPARE(remembered(QDate(2032, 2, 29), {{2031, 2, 28}, {2028, 2, 29}}), (QStringList{"2031-02-28 A year ago", "2028-02-29 4 years ago"}));
        QCOMPARE(remembered(QDate(2026, 10, 7), {{2027, 10, 7}, {2026, 11, 7}}), QStringList());
    }

    // A date without its year, in the order and with the words of the language.
    void datesLeaveOutTheirYear_data() {
        QTest::addColumn<QString>("withoutYear");
        QTest::addColumn<QString>("dayAndMonth");
        QTest::addColumn<QString>("inShort");
        QTest::addColumn<QString>("month");
        QTest::newRow("en_US") << "Monday, December 21" << "December 21" << "Mon, Dec 21" << "December";
        QTest::newRow("da_DK") << "Mandag den 21. december" << "21. december" << "man. den 21. dec." << "December";
        QTest::newRow("es_ES") << "Lunes, 21 de diciembre" << "21 de diciembre" << "lun, 21 de dic" << "Diciembre";
        QTest::newRow("ru_RU") << "Понедельник, 21 декабря" << "21 декабря" << "пн, 21 дек." << "Декабрь";
        QTest::newRow("hu_HU") << "December 21., hétfő" << "december 21." << "dec. 21., H" << "December";
        QTest::newRow("ja_JP") << "12月21日月曜日" << "12月21日" << "12月21日月" << "12月";
        QTest::newRow("ur_PK") << "پیر، 21 دسمبر" << "21 دسمبر" << "پیر، 21 دسمبر" << "دسمبر";
        QTest::newRow("ko_KR") << "12월 21일 월요일" << "12월 21일" << "12월 21일 월" << "12월";
    }
    void datesLeaveOutTheirYear() {
        const LanguageKept kept;
        QLocale::setDefault(QLocale(QString::fromLatin1(QTest::currentDataTag())));
        const QDate date(2026, 12, 21);
        QTEST(Dates::withoutYear(date), "withoutYear");
        QTEST(Dates::dayAndMonth(date), "dayAndMonth");
        QTEST(Dates::inShort(date, false), "inShort");
        QTEST(Dates::month(date), "month");
    }

    // The journal read as a book turns by whole months, fasts and years, over
    // those with nothing in them.
    void theBookTurnsOverWhatIsEmpty() {
        const Speaking english;
        Pages days({{2027, 5, 2}, {2027, 3, 15}, {2027, 2, 3}, {2026, 12, 20}, {2026, 12, 3}, {2026, 11, 2}, {2026, 8, 10}, {2025, 7, 5}, {2025, 6, 20}});
        JournalBook book(days.reader());
        // Every title there is, from the last to the first.
        const auto titles = [&book] {
            while (!book.later().isEmpty())
                book.step(1);
            QStringList all = {book.title()};
            while (!book.earlier().isEmpty()) {
                const QString next = book.earlier();
                book.step(-1);
                if (book.title() != next)
                    all << "expected " + next;
                all << book.title();
            }
            return all;
        };
        QCOMPARE(book.span(), QString("month"));
        QCOMPARE(book.title(), QString("May 2027")); // the last, until it is turned
        QCOMPARE(titles(), (QStringList{"May 2027", "March 2027", "February 2027", "December 2026", "November 2026", "August 2026", "July 2025", "June 2025"}));
        QSignalSpy turned(&book, &JournalBook::turned);
        book.step(-1); // there is nothing before the first
        QCOMPARE(turned.count(), 0);
        book.step(1);
        QCOMPARE(turned.count(), 1);
        QCOMPARE(book.title(), QString("July 2025"));

        book.setSpan("year");
        QCOMPARE(titles(), (QStringList{"2027", "2026", "2025"}));
        book.setSpan("fast");
        QCOMPARE(titles(), (QStringList{"Great Lent 2027", "Nativity Fast 2026", "Dormition Fast 2026", "Apostles' Fast 2025"}));
        book.setSpan("week");
        QCOMPARE(book.span(), QString("fast"));

        // An examination is no page until it is asked for.
        days.days[7].morningGratitude.clear();
        days.days[7].eveningExamination = "I was idle.";
        book.journalChanged();
        book.setSpan("year");
        QCOMPARE(titles(), (QStringList{"2027", "2026", "2025"}));
        book.setSpan("month");
        QCOMPARE(titles().last(), QString("June 2025"));
        QCOMPARE(book.later(), QString("August 2026"));
        book.setWithExaminations(true);
        QCOMPARE(book.later(), QString("July 2025"));
        book.setWithExaminations(false);
        QCOMPARE(book.later(), QString("August 2026"));

        Pages none({});
        JournalBook empty(none.reader());
        QCOMPARE(empty.title() + empty.earlier() + empty.later() + empty.text(), QString());
        empty.step(1);
        empty.setSpan("year");
        QCOMPARE(empty.title(), QString());
    }

    // Another span opens on what was being read, or on what begins in it.
    void theBookStaysWhereItIsRead() {
        const Speaking english;
        Pages days({{2027, 6, 1}, {2027, 3, 20}, {2027, 3, 2}, {2026, 12, 28}, {2026, 12, 3}, {2026, 11, 20}, {2026, 11, 2}, {2026, 8, 10}, {2025, 12, 1}});
        JournalBook book(days.reader());
        const auto from = [&book](const QDate &date, const QString &span) {
            book.setSpan("month");
            book.turnTo(date);
            book.setSpan(span);
            return book.title();
        };
        QCOMPARE(from(QDate(2026, 12, 3), "year"), QString("2026"));
        book.setSpan("month");
        QCOMPARE(book.title(), QString("December 2026"));
        QCOMPARE(from(QDate(2026, 12, 3), "fast"), QString("Nativity Fast 2026"));
        QCOMPARE(from(QDate(2026, 11, 2), "fast"), QString("Nativity Fast 2026")); // begins in that month
        QCOMPARE(from(QDate(2027, 3, 2), "fast"), QString("Great Lent 2027"));
        QCOMPARE(from(QDate(2026, 12, 28), "fast"), QString("Nativity Fast 2026")); // has just ended
        QCOMPARE(from(QDate(2027, 6, 1), "fast"), QString("Great Lent 2027")); // the last before it
        QCOMPARE(from(QDate(2026, 10, 5), "month"), QString("August 2026")); // nothing is written in October
        QCOMPARE(from(QDate(2024, 1, 1), "month"), QString("December 2025")); // nor before this

        // It lies open on the day it was turned to, until another page is.
        const auto place = [&book] { return book.placeDay() + QStringLiteral(" %1").arg(book.placeBelow()); };
        QSignalSpy turned(&book, &JournalBook::turned);
        book.turnTo(QDate(2026, 12, 3));
        QCOMPARE(place(), QString("2026-12-03 0"));
        QCOMPARE(turned.count(), 1);
        book.step(-1);
        QCOMPARE(book.placeDay(), QString());
        book.turnTo(QDate(2026, 12, 3));
        book.setSpan("year");
        QCOMPARE(book.placeDay(), QString());
        QCOMPARE(turned.count(), 4);
        book.close("2026-08-10", 120.5);
        QCOMPARE(place(), QString("2026-08-10 120.5"));
        QCOMPARE(turned.count(), 4); // no one is reading it now
        book.turnTo(QDate(2026, 12, 28));
        QCOMPARE(place(), QString("2026-12-28 0"));
        book.close({}, 0); // left at the head of its page, above the first day
        QCOMPARE(book.placeDay(), QString());
        QCOMPARE(book.title(), QString("2026"));

        // A fast kept by the Old Calendar goes on into the new year, and bears the
        // name of the year it began in.
        Pages january({{2027, 1, 3}});
        JournalBook januaryBook(january.reader());
        januaryBook.setSpan("fast");
        QCOMPARE(januaryBook.title(), QString());
        januaryBook.setCalendar(CalendarStyle::OldCalendar);
        QCOMPARE(januaryBook.title(), QString("Nativity Fast 2026"));
        Pages old({{2027, 1, 7}, {2027, 1, 3}, {2026, 12, 20}, {2026, 11, 27}});
        JournalBook oldBook(old.reader());
        oldBook.setCalendar(CalendarStyle::OldCalendar);
        oldBook.setSpan("fast");
        QCOMPARE(oldBook.title(), QString("Nativity Fast 2026"));
        QCOMPARE(oldBook.earlier() + oldBook.later(), QString());
        QCOMPARE(told(oldBook), (QStringList{"Sunday, December 20", "Gratitude. 2026-12-20", "Sunday, January 3", "Sunday before the Nativity", "Gratitude. 2027-01-03"}));
        // What is written next is in it at once, and turns no page.
        oldBook.setSpan("month");
        oldBook.step(-1);
        QCOMPARE(oldBook.title(), QString("December 2026"));
        old.days.prepend(old.days.first());
        old.days.first().date = QDate(2027, 2, 1);
        oldBook.journalChanged();
        QCOMPARE(oldBook.title(), QString("December 2026"));
        oldBook.step(1);
        QCOMPARE(oldBook.later(), QString("February 2027"));
    }

    // A day in the book has all that was written on it, word for word and in the
    // file's order. The examination and the thoughts are there only when asked for.
    void theBookHasEveryWordOfADay() {
        const Speaking english;
        Pages days({{2026, 12, 21}, {2026, 12, 20}, {2026, 12, 19}, {2026, 12, 18}});
        JournalEntry &day = days.days[1];
        day.aboveHeadings = "Copied from the\n  train.";
        day.morningStates = QStringList{"peaceful"};
        day.eveningStates = QStringList{"grateful", "a <b>word</b> of mine"};
        day.morningThoughts = QStringList{"anger"};
        day.eveningThoughts = QStringList{"pride", "acedia"};
        day.underMorning = "Before the first question.";
        day.morningGratitude = "\n  Bread & <b>salt</b>.\n \n\nAnd  two   spaces,\nthen a line of its own.\n";
        day.morningWatchfulness = "The road.";
        day.morningIntention = "Patience.";
        day.underEvening = "Late.";
        day.eveningThanksgiving = "The river.";
        day.eveningExamination = "I was sharp.";
        day.eveningEntrusting = "My brother.";
        day.throughTheFast = "The manger.\n\nAnd the ox.";
        day.reflectionPrompt = "Whom did you serve?";
        day.reflectionBody = "Nobody, I think.\n\n## Dreams\nA house.";
        // Only what is kept for confession is written on this one.
        days.days[2] = JournalEntry();
        days.days[2].date = QDate(2026, 12, 19);
        days.days[2].eveningExamination = "I was idle.";
        days.days[2].eveningThoughts = QStringList{"sadness"};
        days.days[3].morningGratitude.clear();
        days.days[3].morningStates = QStringList{"hopeful"};
        days.days[3].reflectionPrompt = "Whom did you serve?"; // asked, and not answered
        days.days[3].eveningThoughts = QStringList{"envy"}; // a mark of my own, with nothing said of it
        JournalBook book(days.reader());
        const QStringList usual = {
            "Friday, December 18", "Morning: Hopeful",
            "Sunday, December 20", "Sunday before the Nativity", "Morning: Peaceful \u00b7 Evening: Grateful, a <b>word</b> of mine",
            "Copied from the", "  train.", "Before the first question.",
            "Gratitude.   Bread & <b>salt</b>.", "And  two   spaces,", "then a line of its own.",
            "Watchfulness. The road.", "Intention. Patience.", "Late.", "Thanksgiving. The river.", "Entrusting. My brother.",
            "Through the Fast. The manger.", "And the ox.", "Whom did you serve?", "Nobody, I think.", "## Dreams", "A house.",
            "Monday, December 21", "Gratitude. 2026-12-21"};
        QCOMPARE(told(book), usual);
        QSignalSpy changed(&book, &JournalBook::changed);
        book.setWithExaminations(true);
        QCOMPARE(changed.count(), 1);
        QStringList whole = usual;
        whole.replace(whole.indexOf("Watchfulness. The road."), "Watchfulness \u00b7 Anger. The road.");
        whole.insert(whole.indexOf("Entrusting. My brother."), "Examination \u00b7 Pride, Acedia. I was sharp.");
        whole = whole.mid(0, 2) + QStringList{"Examination \u00b7 envy. ", "Saturday, December 19", "Examination \u00b7 Sadness. I was idle."} + whole.mid(2);
        QCOMPARE(told(book), whole);
        // What is written in Arabic or Hebrew runs its own way, and the rest its own.
        days.days[0].morningGratitude = "\u05e9\u05dc\u05d5\u05dd";
        book.journalChanged();
        QTextDocument page;
        page.setHtml(book.text());
        const auto runs = [&page](const QString &words) { return page.find(words).block().textDirection(); };
        QCOMPARE(runs("\u05e9\u05dc\u05d5\u05dd"), Qt::RightToLeft);
        QCOMPARE(runs("The river."), Qt::LeftToRight);
        days.days[0].morningGratitude = "2026-12-21";
        // Whoever opens the book next doesn't find them.
        book.close({}, 0);
        QVERIFY(!book.withExaminations());
        QCOMPARE(told(book), usual);
        // A question of the app's own is asked in the desktop's language.
        const QString question = "End the day in thanksgiving: name three quiet mercies that might easily go unnoticed.";
        day.reflectionPrompt = question;
        QVERIFY(told(book).contains(question));
        const Speaking german("de");
        const QString asked = QCoreApplication::translate("Patristics", question.toUtf8());
        QVERIFY(asked != question && told(book).contains(asked));
    }

    // A year has its months, and Great Lent its weeks.
    void theBookIsDividedIntoParts() {
        const Speaking english;
        Pages days({{2027, 5, 1}, {2027, 4, 25}, {2027, 4, 24}, {2027, 4, 23}, {2027, 3, 15}, {2027, 1, 9}, {2026, 12, 25}});
        for (JournalEntry &day : days.days)
            day.morningGratitude.clear(), day.morningStates = QStringList{"hopeful"};
        JournalBook book(days.reader());
        const auto headings = [&book] {
            QStringList all;
            for (const QString &line : told(book)) {
                if (!line.startsWith("Morning"))
                    all << line;
            }
            return all;
        };
        book.setSpan("year");
        QCOMPARE(headings(), (QStringList{"JANUARY", "Saturday, January 9", "MARCH", "Monday, March 15", "Clean Monday",
                                          "APRIL", "Friday, April 23", "Saturday, April 24", "Lazarus Saturday", "Sunday, April 25", "Palm Sunday",
                                          "MAY", "Saturday, May 1", "Great & Holy Saturday"}));
        book.step(-1); // the one month written in it needs no name
        QCOMPARE(headings(), (QStringList{"Friday, December 25", "Nativity of Christ"}));
        book.step(1);
        book.setSpan("fast");
        // Lazarus Saturday ends the sixth week, and Palm Sunday opens the last.
        QCOMPARE(headings(), (QStringList{"GREAT LENT \u00b7 WEEK 1", "Monday, March 15", "Clean Monday",
                                          "GREAT LENT \u00b7 WEEK 6", "Friday, April 23", "Saturday, April 24", "Lazarus Saturday",
                                          "HOLY WEEK", "Sunday, April 25", "Palm Sunday", "Saturday, May 1", "Great & Holy Saturday"}));
        // A month is short enough without.
        book.turnTo(QDate(2027, 4, 25));
        book.setSpan("month");
        QCOMPARE(headings(), (QStringList{"Friday, April 23", "Saturday, April 24", "Lazarus Saturday", "Sunday, April 25", "Palm Sunday"}));
    }

    // The journal tells the book where to open, and what is written.
    void theBookFollowsTheJournal() {
        const Speaking english;
        QTemporaryDir dir;
        for (const char *day : {"2027-01-07", "2026-11-20", "2026-11-03", "2026-03-10"})
            QVERIFY(write(dir.path() + '/' + day + ".md", "## Morning\n\n### Gratitude\nBread.\n"));
        Backend backend(dir.path(), QDate(2026, 12, 20));
        QVERIFY(backend.settle());
        JournalBook *book = backend.book();
        const auto open = [book] { return QStringLiteral("%1, at %2 %3").arg(book->title(), book->placeDay()).arg(book->placeBelow()); };
        QCOMPARE(open(), QString("November 2026, at  0")); // not at a day to come
        // It opens on an earlier day that was looked at, and going back to today
        // doesn't take it from there.
        backend.selectDate("2026-03-10");
        QCOMPARE(open(), QString("March 2026, at 2026-03-10 0"));
        backend.goToToday();
        QCOMPARE(open(), QString("March 2026, at 2026-03-10 0"));
        // Nor does the open day, read again when its file has changed.
        backend.selectDate("2026-03-10");
        book->close("2026-11-03", 12);
        QVERIFY(write(dir.path() + "/2026-03-10.md", "## Morning\n\n### Gratitude\nBread and salt.\n"));
        QTRY_COMPARE(backend.morningGratitude(), QString("Bread and salt."));
        QCOMPARE(open(), QString("November 2026, at 2026-11-03 12"));
        // The first words of a month are a new page in it.
        QCOMPARE(book->later(), QString());
        backend.goToToday();
        backend.setMorningGratitude("Snow.");
        QVERIFY(backend.saveNow());
        QCOMPARE(book->later(), QString("December 2026"));
        book->step(1);
        QCOMPARE(told(*book), (QStringList{"Sunday, December 20", "Sunday before the Nativity", "Gratitude. Snow."}));
        // Its feasts are those of the calendar that is kept.
        backend.setCalendarStyle("julian");
        QCOMPARE(told(*book), (QStringList{"Sunday, December 20", "Gratitude. Snow."}));
    }

    void aPageEndsWhereItMay() {
        using Line = PrintedBook::Line;
        // Lines of ten, one under another. S stays with the one above it, M may
        // begin a page, and B has to.
        const auto beginnings = [](const QByteArray &places, qreal firstRoom, qreal room) {
            QList<Line> lines;
            for (qsizetype i = 0; i < places.size(); ++i)
                lines << Line{i * 10.0, i * 10.0 + 10, places[i] == 'S' ? Line::Stays : places[i] == 'B' ? Line::Begins : Line::MayBegin};
            return PrintedBook::beginnings(lines, firstRoom, room);
        };
        using Pages = QList<qsizetype>;
        QCOMPARE(beginnings("", 100, 100), Pages());
        QCOMPARE(beginnings("M", 100, 100), Pages({0}));
        QCOMPARE(beginnings("MMMMMMMMMM", 100, 100), Pages({0})); // it is just full
        QCOMPARE(beginnings("MMMMMMMMMMMMMMMMMMMMMMMMM", 100, 100), Pages({0, 10, 20}));
        QCOMPARE(beginnings("MMMMMMMMMMMMMMMMMMMMMMMMM", 50, 100), Pages({0, 5, 15}));
        // A heading and what it heads go over together.
        QCOMPARE(beginnings("MMMMMMMMMSSMMMMMMMMMM", 100, 100), Pages({0, 8, 18}));
        QCOMPARE(beginnings("MMMMMBMMMMMMMMMMM", 100, 100), Pages({0, 5, 15}));
        QCOMPARE(beginnings("BMMM", 100, 100), Pages({0}));
        // Where nothing gives way the page is filled all the same.
        QCOMPARE(beginnings("MSSSSSSSSSSSSSSSSSSSSSSSS", 100, 100), Pages({0, 10, 20}));
        QCOMPARE(beginnings("MSSSSB", 30, 30), Pages({0, 3, 5}));
        QCOMPARE(beginnings("MMM", 5, 5), Pages({0, 1, 2})); // each line is higher than a page
        // The space above a line goes with the page before it.
        QCOMPARE(PrintedBook::beginnings({{0, 10}, {90, 100}, {150, 160}, {240, 250}, {260, 270}}, 100, 100), Pages({0, 2, 4}));
    }

    // On paper the book holds what it does in the window, and other programs can
    // read it.
    void theBookIsSetOnPaper() {
        const Speaking english;
        QTemporaryDir dir;
        Pages days({{2026, 12, 21}, {2026, 12, 20}});
        JournalEntry &day = days.days[1];
        day.morningStates = QStringList{"peaceful"};
        day.eveningThoughts = QStringList{"pride"};
        day.morningGratitude = "\n  The first <b>snow</b> & an office.\n \n\nAnd  two   spaces,\nthen a line of its own.\n";
        day.eveningExamination = "I was sharp.";
        day.throughTheFast = "\u039a\u03cd\u03c1\u03b9\u03b5 \u1f10\u03bb\u03ad\u03b7\u03c3\u03bf\u03bd.";
        day.reflectionPrompt = "Whom did you serve?";
        day.reflectionBody = "Nobody, I think.";
        JournalBook book(days.reader());
        const auto printed = [&dir](const JournalBook &book) {
            const QString path = dir.path() + "/book.pdf";
            const QString problem = PrintedBook(book.title(), book.paragraphs()).save(path);
            if (!problem.isEmpty())
                qWarning().noquote() << problem;
            return Pdf(path);
        };
        const Pdf pdf = printed(book);
        QCOMPARE(pdf.pages.size(), 1);
        QCOMPARE(pdf.pages.value(0), (QStringList{
            "December 2026",
            "Sunday, December 20", "Sunday before the Nativity", "Morning: Peaceful",
            "Gratitude. The first <b>snow</b> & an office.", "And two spaces,", "then a line of its own.",
            "Through the Fast. \u039a\u03cd\u03c1\u03b9\u03b5 \u1f10\u03bb\u03ad\u03b7\u03c3\u03bf\u03bd.", "Whom did you serve?", "Nobody, I think.",
            "Monday, December 21", "Gratitude. 2026-12-21"}));
        // What is examined is in it only when the page in the window has it.
        book.setWithExaminations(true);
        QVERIFY(printed(book).pages.value(0).contains("Examination \u00b7 Pride. I was sharp."));

        // The typeface goes along, whole enough for another computer.
        QVERIFY2(pdf.fonts.size() == 2 && pdf.fonts.join(' ').contains("EBGaramond-Regular") && pdf.fonts.join(' ').contains("EBGaramond-Italic"),
                 qPrintable(pdf.fonts.join('\n')));
        for (const QString &font : pdf.fonts)
            QVERIFY2(font.contains("Identity-H yes"), qPrintable(font)); // embedded
        QVERIFY2(pdf.info.contains("(A5)"), qPrintable(pdf.info));
        QVERIFY(pdf.info.contains(QRegularExpression("Title: +December 2026\n")));
        // It doesn't say whose it is.
        QVERIFY(pdf.info.contains(QRegularExpression("Creator: +Nepsis\n")) && !pdf.info.contains(QRegularExpression("Author: +\\S")));
    }

    // A day on which only the heart was marked is whole on its page as well.
    void aDayStaysWithItsHeading() {
        QTemporaryDir dir;
        using Paragraph = JournalBook::Paragraph;
        QList<Paragraph> text;
        QRandomGenerator random(2026);
        for (int day = 1; day <= 400; ++day) {
            text << Paragraph{Paragraph::Date, "Day " + QString::number(day)};
            if (random.bounded(2))
                text << Paragraph{Paragraph::Feast, "A feast"};
            text << Paragraph{Paragraph::Hearts, "Peaceful"};
        }
        QCOMPARE(PrintedBook("Title", text).save(dir.path() + "/book.pdf"), QString());
        const Pdf pdf(dir.path() + "/book.pdf");
        QVERIFY(pdf.pages.size() > 30);
        for (qsizetype i = 0; i < pdf.pages.size(); ++i) {
            const QStringList lines = pdf.pages[i].mid(1, pdf.pages[i].size() - (i == 0 ? 1 : 2));
            QVERIFY2(lines.first().startsWith("Day") && lines.last() == "Peaceful", qPrintable(lines.join('\n')));
        }
    }

    // Words begin at the side they are read from, and none is cut off at the edge.
    void theBookKeepsToItsMargins() {
        QTemporaryDir dir;
        using Paragraph = JournalBook::Paragraph;
        const auto placed = [&dir](const QString &words) {
            const QString path = dir.path() + "/book.pdf";
            PrintedBook("Title", {{Paragraph::Words, words}}).save(path);
            return Pdf(path).places.value(0).mid(1);
        };
        const qreal left = placed("Snow").value(0).at.left();
        const qreal right = 420 - left;
        QVERIFY2(left > 45 && left < 60, qPrintable(QString::number(left)));
        // "Peace", and a line under it.
        QMap<int, qreal> ends; // of each line, by its height
        for (const Pdf::Place &letters : placed("\u05e9\u05dc\u05d5\u05dd\n\u05e9\u05dc\u05d5\u05dd \u05e9\u05dc\u05d5\u05dd"))
            ends[qRound(letters.at.top())] = qMax(ends[qRound(letters.at.top())], letters.at.right());
        QCOMPARE(ends.size(), 2);
        for (const qreal end : std::as_const(ends))
            QVERIFY2(qAbs(end - right) < 1.5, qPrintable(QString::number(end)));
        const QList<Pdf::Place> list = placed("Bring:\n\tbread");
        QCOMPARE(list.size(), 2);
        QVERIFY2(list[1].at.left() > left + 12 && list[1].at.left() < left + 40, qPrintable(QString::number(list[1].at.left())));
        QString address = "https://example.org/";
        while (address.size() < 300)
            address += "aVeryLongName";
        QString whole;
        for (const Pdf::Place &part : placed(address)) {
            QVERIFY(part.at.left() >= left - 1 && part.at.right() <= right + 1);
            whole += part.word;
        }
        QCOMPARE(whole, address);
    }

    // A year of days, short ones and long, and every rule of a printed page.
    void aLongBookIsSetLikeOne() {
        const Speaking english;
        QTemporaryDir dir;
        QRandomGenerator random(1229);
        // Each paragraph is counted, and each word in it, so a line tells where it
        // is from: the third word of the twelfth paragraph is "12.3".
        int paragraphs = 0;
        QMap<int, int> lengths;
        const auto words = [&](int most) {
            QStringList all;
            for (int i = random.bounded(3) + 1; i > 0; --i) {
                const int length = random.bounded(most) + 1;
                lengths[++paragraphs] = length;
                QStringList paragraph;
                for (int word = 1; word <= length; ++word)
                    paragraph << QStringLiteral("%1.%2").arg(paragraphs).arg(word);
                all << paragraph.join(' ');
            }
            return all.join("\n\n");
        };
        Pages days({});
        for (QDate date(2026, 1, 1); date.year() == 2026; date = date.addDays(random.bounded(3) + 1)) {
            JournalEntry day;
            day.date = date;
            if (random.bounded(2))
                day.morningStates = QStringList{"hopeful"};
            day.morningGratitude = words(random.bounded(4) ? 25 : 260);
            if (random.bounded(3) == 0)
                day.eveningThanksgiving = words(60);
            if (random.bounded(3) == 0) {
                day.reflectionPrompt = "Whom did you serve?";
                day.reflectionBody = words(120);
            }
            days.days.prepend(day);
        }
        JournalBook book(days.reader());
        book.setSpan("year");
        const QList<JournalBook::Paragraph> text = book.paragraphs();
        QCOMPARE(PrintedBook(book.title(), text).save(dir.path() + "/year.pdf"), QString());
        const Pdf pdf(dir.path() + "/year.pdf");
        QVERIFY2(pdf.pages.size() > 100, qPrintable(QString::number(pdf.pages.size())));

        QSet<QString> parts, headings;
        for (const JournalBook::Paragraph &paragraph : text) {
            if (paragraph.kind == JournalBook::Paragraph::Month)
                parts << paragraph.text;
            else if (paragraph.kind != JournalBook::Paragraph::Words)
                headings << paragraph.text;
        }
        QCOMPARE(parts.size(), 12);
        static const QRegularExpression counted("(\\d+)\\.(\\d+)");
        const auto paragraphOf = [](const QString &line) { return counted.match(line).captured(1).toInt(); };
        QStringList read;
        QString part;
        int below = 0; // the lines of the paragraph that goes on, on the page before
        int goesOn = 0;
        for (qsizetype i = 0; i < pdf.pages.size(); ++i) {
            QStringList lines = pdf.pages[i];
            const QByteArray at = "page " + QByteArray::number(i + 1) + ":\n" + lines.join('\n').toUtf8();
            // The first has the title, and the others their number at the foot, and
            // at the head the month they are from, once.
            if (i == 0)
                QCOMPARE(lines.takeFirst(), QString("2026"));
            else
                QVERIFY2(lines.takeLast() == QString::number(i + 1), at);
            const bool begins = parts.contains(lines.first()) && lines.first() != part;
            QVERIFY2(parts.contains(lines.first()) && (begins || i > 0), at);
            part = lines.takeFirst();
            for (const QString &line : std::as_const(lines))
                QVERIFY2(!parts.contains(line), at); // which begins a page of its own
            // Nothing is headed on one page and stands on the next.
            QVERIFY2(!headings.contains(lines.last()), at);
            // A paragraph that is parted has two lines at least on either side.
            const auto linesOf = [&](int paragraph) {
                return std::count_if(lines.cbegin(), lines.cend(), [&](const QString &line) { return paragraph > 0 && paragraphOf(line) == paragraph; });
            };
            if (goesOn > 0 && paragraphOf(lines.first()) == goesOn)
                QVERIFY2(below >= 2 && linesOf(goesOn) >= 2, at);
            goesOn = paragraphOf(lines.last());
            below = linesOf(goesOn);
            for (auto word = counted.globalMatch(lines.join(' ')); word.hasNext();)
                read << word.next().captured(0);
        }
        // The text keeps clear of the edges, the title and the page's number, and it
        // fills the page, but for a heading that goes over with what it heads.
        for (qsizetype i = 0; i < pdf.pages.size(); ++i) {
            QRectF text;
            qreal number = 595;
            qreal title = 0;
            for (const Pdf::Place &place : pdf.places[i]) {
                if (counted.match(place.word).hasMatch())
                    text |= place.at;
                else if (i > 0 && place.word == QString::number(i + 1) && place.at.top() > 500)
                    number = place.at.top();
                else if (i == 0 && place.word == "2026")
                    title = place.at.bottom();
            }
            const QByteArray at = "page " + QByteArray::number(i + 1) + ": " + QByteArray::number(text.bottom());
            QVERIFY2(text.left() > 45 && text.right() < 375 && text.top() > qMax(50.0, title) && text.bottom() < qMin(540.0, number), at);
            const bool lastOfMonth = i + 1 == pdf.pages.size() || pdf.places[i + 1][0].at.top() > 50;
            QVERIFY2(lastOfMonth || text.bottom() > 420, at);
        }
        // Every word is there, once and in its place.
        QStringList written;
        for (auto length = lengths.cbegin(); length != lengths.cend(); ++length) {
            for (int word = 1; word <= length.value(); ++word)
                written << QStringLiteral("%1.%2").arg(length.key()).arg(word);
        }
        QCOMPARE(read.size(), written.size());
        QCOMPARE(read, written);

        // The weeks of a fast follow one another down the page, and it is headed by
        // the fast's name.
        book.setSpan("fast");
        book.turnTo({2026, 3, 20});
        QCOMPARE(PrintedBook(book.title(), book.paragraphs()).save(dir.path() + "/fast.pdf"), QString());
        const Pdf fast(dir.path() + "/fast.pdf");
        QCOMPARE(fast.pages.value(0).value(0), QString("Great Lent 2026"));
        int weeks = 0;
        int amidst = 0;
        for (qsizetype i = 0; i < fast.pages.size(); ++i) {
            for (qsizetype line = 1; line < fast.pages[i].size(); ++line) {
                const bool week = fast.pages[i][line].startsWith("GREAT LENT \u00b7 WEEK") || fast.pages[i][line] == "HOLY WEEK";
                weeks += week;
                amidst += week && line > 1;
                QVERIFY2(!week || line + 2 < fast.pages[i].size(), qPrintable(fast.pages[i].join('\n')));
            }
            QVERIFY2(i == 0 || fast.pages[i].first() == "GREAT LENT 2026", qPrintable(fast.pages[i].join('\n')));
        }
        QCOMPARE(weeks, 7);
        QVERIFY2(amidst >= 3, qPrintable(QString::number(amidst)));
    }

    void theBookIsSavedWhereItIsWanted() {
        const Speaking english;
        QTemporaryDir dir;
        Pages days({{2026, 12, 21}, {2026, 11, 3}});
        JournalBook book(days.reader());
        BookSaver saver(book);
        FakePicker picker;
        saver.setPicker(&picker);
        const auto outcome = [&saver] { return saver.savedAs() + '|' + saver.problem(); };
        const auto choose = [&](const QUrl &file) {
            emit picker.chosen(file);
            return QTest::qWaitFor([&] { return !saver.isBusy(); });
        };

        // It is asked for first, under a name that tells what it is.
        saver.save();
        QCOMPARE(picker.asked.size(), 1);
        QCOMPARE(picker.asked[0].fileName(), QString("Nepsis December 2026.pdf"));
        QVERIFY(QFileInfo(picker.asked[0].toLocalFile()).absoluteDir().exists());
        QVERIFY(!saver.isBusy());
        QCOMPARE(outcome(), QString("|"));

        // What was on the page when it was asked is what is saved.
        book.step(-1);
        QSignalSpy changed(&saver, &BookSaver::changed);
        const QString file = dir.path() + "/A book of mine.pdf";
        emit picker.chosen(QUrl::fromLocalFile(file));
        QVERIFY(saver.isBusy());
        saver.save(); // one at a time
        QCOMPARE(picker.asked.size(), 1);
        QTRY_VERIFY(!saver.isBusy());
        QVERIFY(changed.count() >= 2);
        QCOMPARE(outcome(), file + '|');
        QVERIFY(Pdf(file).words().contains("December 21"));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden), QStringList{"A book of mine.pdf"});
        // The next one begins where that one went, and the outcome goes with it.
        saver.save();
        QCOMPARE(picker.asked.last(), QUrl::fromLocalFile(dir.path() + "/Nepsis November 2026.pdf"));
        QCOMPARE(outcome(), QString("|"));
        QVERIFY(choose(picker.asked.last()));
        QCOMPARE(outcome(), dir.path() + "/Nepsis November 2026.pdf|");
        book.step(1); // it tells of the page that lies open
        QCOMPARE(outcome(), QString("|"));

        // A file that can't be written is told, and what stood there stays.
        saver.save();
        QVERIFY(choose(QUrl::fromLocalFile(dir.path() + "/no such folder/book.pdf")));
        QVERIFY2(saver.savedAs().isEmpty() && !saver.problem().isEmpty(), qPrintable(outcome()));
        saver.forget();
        QCOMPARE(outcome(), QString("|"));
        const QString locked = dir.path() + "/locked";
        QVERIFY(QDir().mkpath(locked) && write(locked + "/book.pdf", "Another book"));
        QVERIFY(QFile::setPermissions(locked, QFile::ReadOwner | QFile::ExeOwner));
        saver.save();
        QVERIFY(choose(QUrl::fromLocalFile(locked + "/book.pdf")));
        QVERIFY(QFile::setPermissions(locked, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(!saver.problem().isEmpty());
        QCOMPARE(read(locked + "/book.pdf"), QByteArray("Another book"));
        // Neither does a disk that fills up leave half a book.
        {
            QVERIFY(write(dir.path() + "/full.pdf", "Another book"));
            const auto before = std::signal(SIGXFSZ, SIG_IGN);
            rlimit limit;
            QCOMPARE(getrlimit(RLIMIT_FSIZE, &limit), 0);
            const rlimit small{4096, limit.rlim_max};
            saver.save();
            QCOMPARE(setrlimit(RLIMIT_FSIZE, &small), 0);
            const bool done = choose(QUrl::fromLocalFile(dir.path() + "/full.pdf"));
            setrlimit(RLIMIT_FSIZE, &limit);
            std::signal(SIGXFSZ, before);
            QVERIFY(done);
            QVERIFY2(saver.savedAs().isEmpty() && saver.problem().startsWith("The book couldn't be saved: "), qPrintable(outcome()));
            QCOMPARE(read(dir.path() + "/full.pdf"), QByteArray("Another book"));
        }
        saver.save();
        QVERIFY(choose(QUrl("sftp://elsewhere/book.pdf")));
        QCOMPARE(outcome(), QString("|Nepsis can only save to a folder on this computer."));
        saver.save();
        emit picker.failed("There is no dialog.");
        QCOMPARE(outcome(), QString("|There is no dialog."));

        // Under ~ it is told as the user knows it.
        const QByteArray home = qgetenv("HOME");
        qputenv("HOME", dir.path().toUtf8());
        saver.save();
        QVERIFY(choose(QUrl::fromLocalFile(file)));
        const QString told = saver.savedAs();
        qputenv("HOME", home);
        QCOMPARE(told, QString("~/A book of mine.pdf"));
        // Whoever closes the program meanwhile has the book all the same.
        const QString last = dir.path() + "/last.pdf";
        {
            BookSaver leaving(book);
            leaving.setPicker(&picker);
            leaving.save();
            emit picker.chosen(QUrl::fromLocalFile(last));
        }
        QVERIFY(QFileInfo::exists(last));
        QCOMPARE(Pdf(last).pages.size(), 1);

        // There is nothing to save of an empty book.
        Pages none({});
        JournalBook empty(none.reader());
        BookSaver idle(empty);
        idle.setPicker(&picker);
        const qsizetype asked = picker.asked.size();
        idle.save();
        QCOMPARE(picker.asked.size(), asked);
    }

    void thePickerAsksTheDesktop() {
        const Speaking english;
        FakePortal portal;
        QVERIFY2(portal.bus.isConnected(), qPrintable(portal.bus.lastError().message()));
        PortalFilePicker picker(portal.name);
        QSignalSpy chosen(&picker, &FilePicker::chosen);
        QSignalSpy failed(&picker, &FilePicker::failed);
        const QUrl suggested = QUrl::fromLocalFile("/home/me/Documents/Nepsis December 2026.pdf");

        picker.savePdf(suggested);
        QTRY_COMPARE(portal.asked.size(), 1);
        QCOMPARE(portal.asked[0].at(1).toString(), QString("Save the Book"));
        const auto options = qdbus_cast<QVariantMap>(portal.asked[0].at(2));
        QCOMPARE(options["current_name"].toString(), QString("Nepsis December 2026.pdf"));
        QCOMPARE(options["current_folder"].toByteArray(), QByteArray("/home/me/Documents\0", 19));
        QCOMPARE(options["accept_label"].toString(), QString("Save"));
        QCOMPARE(options["filters"].value<QDBusArgument>().currentSignature(), QString("a(sa(us))"));
        const QUrl file = QUrl::fromLocalFile("/home/me/Documents/50% \u00b7 mine.pdf");
        portal.answer(portal.requests[0], 0, {{"uris", QStringList{file.toString(QUrl::FullyEncoded)}}});
        QTRY_COMPARE(chosen.count(), 1);
        QCOMPARE(chosen[0][0].toUrl(), file);

        // Nothing is said of a dialog that was closed.
        picker.savePdf(suggested);
        QTRY_COMPARE(portal.asked.size(), 2);
        portal.answer(portal.requests[1], 1, {{"uris", QStringList{"file:///tmp/closed.pdf"}}});
        // One that is never answered doesn't stand in the way of the next, and its
        // answer isn't taken for that one's.
        picker.savePdf(suggested);
        QTRY_COMPARE(portal.asked.size(), 3);
        QVERIFY(portal.closed.isEmpty());
        picker.savePdf(suggested);
        QTRY_COMPARE(portal.asked.size(), 4);
        QCOMPARE(portal.closed, QStringList{portal.requests[2]});
        portal.answer(portal.requests[2], 0, {{"uris", QStringList{"file:///tmp/late.pdf"}}});
        portal.answer(portal.requests[3], 0, {{"uris", QStringList{"file:///tmp/new.pdf"}}});
        QTRY_COMPARE(chosen.count(), 2);
        QCOMPARE(chosen[1][0].toUrl(), QUrl("file:///tmp/new.pdf"));

        // An old portal names the request itself.
        portal.path = "another";
        picker.savePdf(suggested);
        QTRY_COMPARE(portal.asked.size(), 5);
        portal.settle(); // the picker has heard where to listen
        portal.answer(portal.requests[4], 0, {{"uris", QStringList{"file:///tmp/old.pdf"}}});
        QTRY_COMPARE(chosen.count(), 3);
        portal.path.clear();

        QCOMPARE(failed.count(), 0);
        portal.refuses = true;
        picker.savePdf(suggested);
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY2(failed[0][0].toString().contains("No dialog today"), qPrintable(failed[0][0].toString()));
        // What was refused needn't be closed, and an answer may hold nothing.
        portal.refuses = false;
        picker.savePdf(suggested);
        QTRY_COMPARE(portal.asked.size(), 7);
        QCOMPARE(portal.closed.size(), 1);
        portal.answer(portal.requests[6], 0, {});
        // Neither is it waited for when there is none at all.
        PortalFilePicker alone(portal.name + ".missing");
        QSignalSpy missing(&alone, &FilePicker::failed);
        alone.savePdf(suggested);
        QTRY_COMPARE(missing.count(), 1);
        // A dialog doesn't outlive the program that asked.
        {
            PortalFilePicker leaving(portal.name);
            leaving.savePdf(suggested);
            QTRY_COMPARE(portal.asked.size(), 8);
        }
        QTRY_COMPARE(portal.closed.size(), 2);
        QCOMPARE(portal.closed[1], portal.requests[7]);
        QCOMPARE(chosen.count(), 3);
    }

    // The typeface came with signs that it drew instead of certain words, after an
    // asterisk or a caret.
    void everyWordIsDrawnInItsOwnLetters() {
        for (const QString file : {":/fonts/EBGaramond.ttf", ":/fonts/EBGaramond-Italic.ttf"}) {
            const QRawFont font(file, 20);
            QVERIFY(font.isValid());
            for (const QString word : {"*second*", "*source*", "*common*", "*direct*", "*unknown*", "*mediated*", "*recommend*",
                                       "*co-author*", "*gossip*", "^second", "^source", "2^2", "x^10"}) {
                QTextLayout layout(word);
                layout.setRawFont(font);
                layout.beginLayout();
                layout.createLine();
                layout.endLayout();
                const QList<QGlyphRun> drawn = layout.glyphRuns();
                QCOMPARE(drawn.size(), 1);
                QVERIFY2(drawn[0].glyphIndexes() == font.glyphIndexesForString(word), qPrintable(file + ' ' + word));
            }
        }
    }

    // Every word has to stand somewhere in the day, whatever its case and accents.
    void theSearchFindsADayByAllItsWords() {
        const Speaking english;
        JournalEntry day;
        day.date = QDate(2027, 5, 2);
        day.setQuote(Sayings::numbered(270));
        day.morningStates = QStringList{"peaceful"};
        day.eveningThoughts = QStringList{"vainglory", "envy"};
        day.morningGratitude = "Théa brought bread, and my brother\u2019s letter came.";
        day.eveningExamination = "I was short with Søren at the table.";
        day.reflectionBody = "\u03a7\u03c1\u03b9\u03c3\u03c4\u1f78\u03c2 \u1f08\u03bd\u03ad\u03c3\u03c4\u03b7!\nThe holy\nfire came.";
        day.aboveHeadings = "Written on the train.";
        const auto found = [&day](const QString &query, int page = -1) {
            return Search(query).in(day, CalendarStyle::RevisedJulian, page).has_value();
        };
        for (const QString query : {"bread", "BREAD", "thea", "THÉA", "the\u0301a", "bread table", "table bread thea", "brea tabl",
                                    "brother's", "\"holy fire\"", "\u201choly fire\u201d", "\"holy fi", "bread, table.", "(bread)",
                                    "\u03c7\u03c1\u03b9\u03c3\u03c4\u03bf\u03c3 \u03b1\u03bd\u03b5\u03c3\u03c4\u03b7", "train",
                                    // how the heart was, what came, the date, the feast, and the saying
                                    "peaceful", "vainglory", "envy bread", "2027-05", "sunday bread", "may pascha", "poemen",
                                    "bread pascha", "bread poemen"})
            QVERIFY2(found(query), qPrintable(query));
        for (const QString query : {"wine", "bread wine", "april bread", "nativity", "restless", "2026", "\"fire holy\"", "\"fire ho",
                                    "\u201cfire holy\u201d", "\u201efire holy\u201c", "\u00abfire holy\u00bb", "\u00bbfire holy\u00ab"})
            QVERIFY2(!found(query), qPrintable(query));
        // Nothing to look for isn't a search, and finds nothing out.
        for (const QString query : {"", "  ", "?", "\"\""})
            QVERIFY2(Search(query).isEmpty(), qPrintable(query));
        // With one page of the day, only what stands on it counts.
        QVERIFY(found("bread", 0) && !found("bread", 1) && !found("bread", 2));
        QVERIFY(found("table", 1) && !found("table bread", 1) && found("holy", 2) && !found("poemen", 2));
        QVERIFY(found("table sunday", 1) && found("vainglory", 1) && !found("vainglory", 0));
        QVERIFY(found("train", 0) && found("train", 1) && found("train", 2)); // which stands on none of them
        // A day known by its feast, or by what was written, isn't told by its saying.
        const auto bySaying = [&day](const QString &query) { return Search(query).in(day, CalendarStyle::RevisedJulian)->inSaying; };
        QVERIFY(bySaying("poemen") && !bySaying("bread poemen"));
        day.reflectionBody.clear(); // which has "holy" too
        QVERIFY(!bySaying("holy pascha") && !bySaying("poemen holy pascha"));
    }

    // The passage tells why the day was found.
    void theSearchShowsWhereTheWordsStand() {
        const Speaking english;
        JournalEntry day;
        day.date = QDate(2026, 12, 22);
        const auto passage = [&day](const QString &query) {
            const auto found = Search(query).in(day, CalendarStyle::RevisedJulian);
            return found ? found->passage : QStringLiteral("(not found)");
        };
        day.morningGratitude = "Bread & <salt>, and the salted road.";
        QCOMPARE(passage("SALT"), QString("Bread &amp; &lt;<b>salt</b>&gt;, and the <b>salt</b>ed road."));
        QCOMPARE(passage("salt salted"), QString("Bread &amp; &lt;<b>salt</b>&gt;, and the <b>salted</b> road."));
        QCOMPARE(passage("\"the salted road\" salt"), QString("Bread &amp; &lt;<b>salt</b>&gt;, and <b>the salted road</b>."));
        QCOMPARE(passage("d&<"), QString("(not found)"));
        QCOMPARE(passage("\"& <salt>, and\""), QString("Bread &amp; <b>&lt;salt&gt;, and</b> the salted road."));
        // Spaces and line breaks are only spaces here, and accents stay as written.
        // A printer's ligature is one character, and marked whole.
        day.morningGratitude = "The\u0301a  and\n\nThéodore, of\ufb01ce";
        QCOMPARE(passage("\"thea and theo\""), QString("<b>The\u0301a and Théo</b>dore, of\ufb01ce"));
        QCOMPARE(passage("off"), QString("The\u0301a and Théodore, <b>of\ufb01</b>ce"));
        QCOMPARE(passage("tuesday"), QString());

        // In a long text it begins a little before the first of the words.
        QString before, after;
        for (int i = 0; i < 60; ++i) {
            before += QString("early%1 ").arg(i);
            after += QString(" later%1").arg(i);
        }
        day.reflectionBody = before + "mercy" + after;
        QCOMPARE(passage("mercy"), "\u2026early58 early59 <b>mercy</b>" + after.left(after.indexOf(" later13")) + "\u2026");
        // Of several places it is the first that is shown, and a few letters more
        // are shown too rather than left out.
        day.reflectionBody = "mercy" + after + " mercy";
        QVERIFY2(passage("mercy").startsWith("<b>mercy</b> later0 "), qPrintable(passage("mercy")));
        day.reflectionBody = "mercy" + QString(" word").repeated(21);
        QCOMPARE(passage("mercy"), "<b>mercy</b>" + QString(" word").repeated(21));
        // A phrase may be cut where the passage ends.
        day.reflectionBody = QString("ab cd ").repeated(40);
        QVERIFY2(passage("\"ab cd\"").endsWith("<b>ab cd</b> <b>ab</b>\u2026"), qPrintable(passage("\"ab cd\"")));
        // Words that stand far apart are both shown, in the order they stand, and
        // less of what is around them.
        day.reflectionBody = before + "mercy" + after;
        const QString both = passage("later50 mercy");
        QVERIFY2(both.contains("<b>mercy</b> later0") && both.contains(" \u2026 later48 later49 <b>later50</b>"), qPrintable(both));
        QVERIFY2(both.size() < 200, qPrintable(both));
        // A word that begins with it is shown rather than one that only has it inside.
        day.reflectionBody = "My heart " + before + "art of prayer";
        QVERIFY2(passage("art").endsWith("<b>art</b> of prayer"), qPrintable(passage("art")));
        // Nothing is cut in two where a script has no spaces between its words.
        for (const QString beside : {"", "\u7684"}) { // so that both halves of a character are met
            day.reflectionBody = QString("\U0002070e").repeated(100) + beside + "\u6148\u60b2" + beside + QString("\U0002070e").repeated(100);
            const QString mercy = passage("\u6148\u60b2");
            QVERIFY2(mercy.contains("\U0002070e" + beside + "<b>\u6148\u60b2</b>" + beside + "\U0002070e"), qPrintable(mercy));
            QVERIFY(mercy.isValidUtf16());
        }

        // Where a click leads: the page of the day, the answer, and the place in it.
        day = JournalEntry();
        day.date = QDate(2026, 12, 22);
        day.morningGratitude = "A warm kitchen.";
        day.eveningEntrusting = "  My\n\nbrother\u2019s exam and the kitchen roof.";
        const auto led = [&day](const QString &query) {
            const auto found = Search(query).in(day, CalendarStyle::RevisedJulian);
            return found ? QString("%1 %2 %3").arg(found->page).arg(found->answer).arg(found->at) : QString();
        };
        QCOMPARE(led("roof"), QString("1 eveningEntrusting %1").arg(day.eveningEntrusting.indexOf("roof")));
        QCOMPARE(led("exam"), QString("1 eveningEntrusting %1").arg(day.eveningEntrusting.indexOf("exam")));
        QCOMPARE(led("kitchen"), QString("0 morningGratitude 7"));
        QCOMPARE(led("kitchen roof"), QString("1 eveningEntrusting %1").arg(day.eveningEntrusting.indexOf("kitchen")));
        // The place that has the most of the words is the one that is quoted.
        day.morningWatchfulness = "Impatience in the kitchen, on the stairs.";
        day.eveningExamination = "I lost patience in the kitchen, on the roof.";
        QCOMPARE(led("kitchen"), QString("0 morningGratitude 7"));
        QCOMPARE(led("stairs"), QString("0 morningWatchfulness %1").arg(day.morningWatchfulness.indexOf("stairs")));
        QCOMPARE(led("patience roof"), QString("1 eveningExamination 7"));
        // What is kept for confession is quoted only when nothing else has the words.
        const QList<QString JournalEntry::*> places = {
            &JournalEntry::morningGratitude, &JournalEntry::morningIntention, &JournalEntry::eveningThanksgiving,
            &JournalEntry::eveningEntrusting, &JournalEntry::reflectionBody, &JournalEntry::throughTheFast, &JournalEntry::aboveHeadings,
            &JournalEntry::morningWatchfulness, &JournalEntry::eveningExamination};
        for (const auto place : places)
            day.*place = "A lamp.";
        QStringList quoted;
        for (const auto place : places) {
            quoted << led("lamp");
            (day.*place).clear();
        }
        QCOMPARE(quoted, (QStringList{"0 morningGratitude 2", "0 morningIntention 2", "1 eveningThanksgiving 2", "1 eveningEntrusting 2",
                                      "2 reflectionBody 2", "-1 throughTheFast 2", "-1 otherText 2", "0 morningWatchfulness 2", "1 eveningExamination 2"}));
    }

    // The list of days while searching: the user's own words first, and then the
    // days whose saying has them.
    void theListTellsWhyADayWasFound() {
        QTemporaryDir dir;
        Backend backend(dir.path(), QDate(2026, 12, 22));
        const auto writeOn = [&backend](const char *day, const char *gratitude) {
            backend.selectDate(day);
            backend.setMorningGratitude(gratitude);
            return backend.saveNow();
        };
        const auto listed = [&backend] {
            QStringList days;
            for (const QVariant &day : backend.entries())
                days << day.toMap().value("dateIso").toString() + (day.toMap().value("opensSayings").toBool() ? " sayings" : "");
            return days;
        };
        QVERIFY(writeOn("2026-12-20", "Candles, and snow."));
        const QString word = Search(backend.quoteAuthor()).isEmpty() ? QString() : backend.quoteAuthor().section(' ', -1);
        QVERIFY(word.size() > 3);
        QVERIFY(writeOn("2026-12-19", "Soup at the parish."));
        QVERIFY(writeOn("2026-12-18", ("I read " + word + " by candlelight.").toUtf8()));
        QCOMPARE(listed(), (QStringList{"2026-12-20", "2026-12-19", "2026-12-18"}));
        QVERIFY(!backend.entries().first().toMap().contains("passage"));

        backend.setSearchQuery("candle");
        QCOMPARE(listed(), (QStringList{"2026-12-20", "2026-12-18"}));
        QCOMPARE(backend.entries().first().toMap().value("passage").toString(), QString("<b>Candle</b>s, and snow."));
        backend.setSearchQuery("candle soup");
        QCOMPARE(listed(), QStringList());
        backend.setSearchQuery("candle light");
        QCOMPARE(listed(), QStringList{"2026-12-18"});
        backend.setSearchQuery(word);
        QCOMPARE(listed().first(), QString("2026-12-18"));
        QVERIFY2(listed().contains("2026-12-20 sayings"), qPrintable(listed().join(", ")));
        // The filter for a page looks through what the user wrote on it.
        backend.setHistoryFilter("morning");
        QCOMPARE(listed(), QStringList{"2026-12-18"});
        backend.setHistoryFilter("evening");
        QCOMPARE(listed(), QStringList());
    }

    void markdownPreservesReflectionHeadingsAndExtraFrontmatter() {
        QTemporaryDir dir;
        JournalStore store(dir.path());
        const QDate day(2026, 12, 21);

        const QString externalMd = QStringLiteral(
            "---\n"
            "date: 2026-12-21\n"
            "morning_states: [peaceful]\n"
            "tags: [lent, stillness]\n"
            "custom_key: preserved\n"
            "---\n\n"
            "## Morning\n\n"
            "### Gratitude\n"
            "Quiet sunrise.\n\n"
            "### Watchfulness\n"
            "### Custom Note\n"
            "Keep guarding speech.\n\n"
            "### Intention\n"
            "Be patient.\n\n"
            "## Evening\n\n"
            "### Thanksgiving\n"
            "### Examination\n"
            "### Entrusting\n\n"
            "## Reflection\n\n"
            "## Notes from Liturgy\n"
            "First paragraph.\n\n"
            "### Evening Thought\n"
            "Second paragraph.\n");

        JournalEntry parsed = JournalEntry::fromMarkdown(day, externalMd);
        QVERIFY(parsed.reflectionBody.contains(QStringLiteral("## Notes from Liturgy")));
        QVERIFY(parsed.reflectionBody.contains(QStringLiteral("### Evening Thought")));
        QVERIFY(parsed.morningWatchfulness.contains(QStringLiteral("### Custom Note")));
        QVERIFY(parsed.extraFrontmatterLines.contains(QStringLiteral("tags: [lent, stillness]")));
        QVERIFY(parsed.extraFrontmatterLines.contains(QStringLiteral("custom_key: preserved")));

        QVERIFY(store.save(parsed));
        const JournalEntry reloaded = store.load(day);
        QCOMPARE(reloaded.reflectionBody, parsed.reflectionBody);
        QCOMPARE(reloaded.morningWatchfulness, parsed.morningWatchfulness);
        QCOMPARE(reloaded.extraFrontmatterLines, parsed.extraFrontmatterLines);
    }

    // Files people write or edit by hand, outside what the app itself writes.
    void handWritingIsNeverLost_data() {
        QTest::addColumn<QByteArray>("before");
        QTest::newRow("straight under Morning") << QByteArray("## Morning\n\nWoke early. Snow on the roof.\n");
        QTest::newRow("a note with no headings") << QByteArray("Father Thomas said to begin again every day.\n");
        QTest::newRow("above the first heading")
            << QByteArray("# Tuesday\n\nA line at the top.\n\n## Morning\n\n### Gratitude\n\nThe quiet house.\n");
        QTest::newRow("a section of their own")
            << QByteArray("## Dreams\n\nI was walking by the sea.\n\n## Morning\n\n### Gratitude\n\nThe quiet house.\n");
        QTest::newRow("a heading written twice")
            << QByteArray("## Morning\n\n### Gratitude\n\nFirst thing.\n\n### Gratitude\n\nSecond thing.\n");
        QTest::newRow("under Evening, after an answer")
            << QByteArray("## Evening\nA long day.\n\n### Thanksgiving\nSoup.\n\n### My own heading\nMore.\n");
        QTest::newRow("a feeling of their own")
            << QByteArray("---\nmorning_states: [peaceful, joyful]\n---\n\n## Morning\n\n### Gratitude\nSun.\n");
        QTest::newRow("through the fast, by hand")
            << QByteArray("## Through the Fast\nThe manger.\n\n### Later\nThe ox.\n\n## Morning\n\n### Gratitude\nSun.\n");
        QTest::newRow("through the fast, twice")
            << QByteArray("## Through the Fast\nThe manger.\n\n## Evening\nLate.\n\n## Through the Fast\nThe ox.\n");
        QTest::newRow("front matter left open") << QByteArray("---\nJust a line under a rule.\n");
        QTest::newRow("only tags") << QByteArray("---\ntags: [lent]\n---\n");
    }

    // A heading typed by hand counts however it is capitalised, and one written
    // twice gives both its texts.
    void theFastsHeadingIsFoundAsItIsWritten() {
        const auto written = [](const QString &markdown) { return JournalEntry::fromMarkdown({2026, 12, 23}, markdown); };
        QCOMPARE(written("## through the fast\nThe manger.\n").throughTheFast, QString("The manger."));
        const JournalEntry twice = written("## THROUGH THE FAST\nThe manger.\n\n## Evening\nLate.\n\n## Through the Fast\nThe ox.\n");
        QCOMPARE(twice.throughTheFast, QString("The manger.\n\nThe ox."));
        QCOMPARE(twice.underEvening, QString("Late."));
        QCOMPARE(written("## Through the Fasts\nA book.\n").throughTheFast, QString());
    }

    void handWritingIsNeverLost() {
        QFETCH(QByteArray, before);
        QTemporaryDir dir;
        const QDate today(2026, 12, 22);
        const QString path = dir.path() + "/2026-12-22.md";
        QVERIFY(write(path, before));

        // Opening the day and quitting leaves the file exactly as it was.
        {
            Backend backend(dir.path(), today);
            QVERIFY(backend.settle());
        }
        QCOMPARE(read(path), before);

        // Writing in the app adds to the file and takes nothing away.
        {
            Backend backend(dir.path(), today);
            backend.setEveningEntrusting(QStringLiteral("Tomorrow is Yours."));
            QVERIFY(backend.saveNow());
        }
        QByteArray after = read(path);
        QVERIFY(after.contains("Tomorrow is Yours."));
        if (before.contains("joyful"))
            QVERIFY2(after.contains("joyful"), after.constData());
        else
            QCOMPARE(linesGone(before, after), QStringList());

        // And clearing it again doesn't delete what they wrote themselves.
        {
            Backend backend(dir.path(), today);
            backend.setEveningEntrusting(QString());
            QVERIFY(backend.saveNow());
        }
        after = read(path);
        QVERIFY(!after.contains("Tomorrow is Yours."));
        if (!before.contains("joyful"))
            QCOMPARE(linesGone(before, after), QStringList());
    }

    void openingAndQuittingChangesNothing() {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/entries");
        const QMap<QString, QByteArray> files = {
            {"entries/2026-12-22.md", "## Morning\n\n### Gratitude\n\nThe quiet house.\n"},
            {"entries/2026-12-21.md", "An older note.\n"},
            {"intercessions.md", "# Our family\n\n## The living\n- Nicholas\n  - his new job\n\nPrayed on Fridays.\n"},
            {"custom-quotes.md", "# Sayings\n\nFrom Fr. Thomas:\n- \"Begin again.\" \u2014 Fr. Thomas\n"},
            {"confession-prep.md", "Impatience.\n"},
            {"nepsis.json", "{\"calendarStyle\": \"julian\", \"fromTheFuture\": 7}\n"},
        };
        for (auto it = files.cbegin(); it != files.cend(); ++it)
            QVERIFY(write(dir.path() + "/" + it.key(), it.value()));
        {
            Backend backend(dir.path() + "/entries", QDate(2026, 12, 22));
            backend.previousDay();
            backend.goToToday();
            QVERIFY(backend.settle());
        }
        for (auto it = files.cbegin(); it != files.cend(); ++it)
            QCOMPARE(read(dir.path() + "/" + it.key()), it.value());
    }

    // Not UTF-8, a link to a file that isn't there, and a folder in the way:
    // the test may run as root, whom no permission stops.
    void aFileThatCannotBeReadIsLeftAlone() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 22);
        const QByteArray latin1("## Morning\n\nCaf\xe9 with Fr. Thomas.\n");
        QVERIFY(write(dir.path() + "/2026-12-22.md", latin1));
        QVERIFY(QFile::link(dir.path() + "/unplugged/2026-12-21.md", dir.path() + "/2026-12-21.md"));
        QVERIFY(QDir().mkpath(dir.path() + "/2026-12-20.md"));

        Backend backend(dir.path(), today);
        for (int day = 0; day < 3; ++day) {
            QVERIFY(!backend.property("fileProblem").toString().isEmpty());
            // Nothing written on such a page could be saved, so nothing is taken.
            backend.setMorningGratitude(QStringLiteral("Typed over it"));
            backend.toggleMorningState(QStringLiteral("peaceful"));
            QVERIFY(backend.morningGratitude().isEmpty());
            QVERIFY(backend.morningStates().isEmpty());
            backend.saveNow();
            backend.previousDay();
        }
        QVERIFY(backend.property("fileProblem").toString().isEmpty());
        QCOMPARE(read(dir.path() + "/2026-12-22.md"), latin1);
        QVERIFY(QFileInfo(dir.path() + "/2026-12-21.md").isSymLink());
        QVERIFY(QFileInfo(dir.path() + "/2026-12-20.md").isDir());
    }

    // Someone who copies one day's file to start another leaves the old date
    // inside it. The file's name says which day it is.
    void theFileNameDecidesTheDay() {
        QTemporaryDir dir;
        const QByteArray original("---\ndate: 2026-12-20\n---\n\n## Morning\n\n### Gratitude\nThe first day.\n");
        QVERIFY(write(dir.path() + "/2026-12-20.md", original));
        QVERIFY(write(dir.path() + "/2026-12-21.md", original));

        Backend backend(dir.path(), QDate(2026, 12, 21));
        QCOMPARE(backend.currentDateIso(), QStringLiteral("2026-12-21"));
        backend.setMorningGratitude(QStringLiteral("The second day."));
        QVERIFY(backend.saveNow());
        QCOMPARE(read(dir.path() + "/2026-12-20.md"), original);
        QVERIFY(read(dir.path() + "/2026-12-21.md").contains("The second day."));
    }

    void aFailedSaveKeepsTheWriting() {
        QTemporaryDir dir;
        const QString folder = dir.path() + "/entries";
        Backend backend(folder, QDate(2026, 12, 22));
        backend.setMorningGratitude(QStringLiteral("Not saved yet."));
        // A file where the folder should be, so no save can work.
        QVERIFY(write(folder, "in the way"));
        QVERIFY(!backend.saveNow());
        QCOMPARE(backend.saveStatus(), QStringLiteral("error"));

        // Leaving the day would lose it, so the app stays.
        backend.previousDay();
        QCOMPARE(backend.currentDateIso(), QStringLiteral("2026-12-22"));
        backend.selectDate(QStringLiteral("2026-12-01"));
        QCOMPARE(backend.morningGratitude(), QStringLiteral("Not saved yet."));

        QVERIFY(QFile::remove(folder));
        backend.previousDay();
        QCOMPARE(backend.currentDateIso(), QStringLiteral("2026-12-21"));
        QVERIFY(read(folder + "/2026-12-22.md").contains("Not saved yet."));
    }

    // The question "keep mine, or reload?" is the user's to answer: autosave,
    // changing days and quitting all leave it standing, with both versions.
    void aChangeOnDiskWaitsForAnAnswer() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 22);
        const QString folder = dir.path() + "/entries";
        const QString path = folder + "/2026-12-22.md";
        const QByteArray theirs("## Morning\n\n### Gratitude\nWritten in another editor.\n");
        {
            Backend backend(folder, today);
            backend.setMorningGratitude(QStringLiteral("First."));
            QVERIFY(backend.saveNow());
            backend.setMorningGratitude(QStringLiteral("Written here."));
            QVERIFY(write(path, theirs));
            QTRY_VERIFY_WITH_TIMEOUT(backend.externalConflict(), 3000);
            QTest::qWait(900); // longer than the autosave's pause
            QCOMPARE(read(path), theirs);
            backend.previousDay();
            QCOMPARE(read(path), theirs);
            // Another day still says that this one waits.
            QCOMPARE(backend.waitingDay(), today);
            backend.openWaitingDay();
            QVERIFY(backend.externalConflict());
            QCOMPARE(backend.morningGratitude(), QStringLiteral("Written here."));
            QVERIFY(backend.settle());
        }
        QCOMPARE(read(path), theirs);
        {
            Backend backend(folder, today);
            QVERIFY(backend.externalConflict());
            QCOMPARE(backend.morningGratitude(), QStringLiteral("Written here."));
            backend.dismissExternalConflict();
            QVERIFY(!backend.externalConflict());
            QVERIFY(read(path).contains("Written here."));
        }
        // The version not chosen is still there, whichever one it was.
        const QDir replaced(dir.path() + "/backups/replaced");
        QStringList kept = replaced.entryList(QDir::Files);
        QCOMPARE(kept.size(), 1);
        QCOMPARE(read(replaced.filePath(kept.first())), theirs);
        QVERIFY(!QFileInfo::exists(dir.path() + "/unsaved"));

        Backend backend(folder, today);
        QVERIFY(!backend.externalConflict());
        QCOMPARE(backend.morningGratitude(), QStringLiteral("Written here."));
        backend.setMorningGratitude(QStringLiteral("Given up later."));
        QVERIFY(write(path, theirs));
        QVERIFY(!backend.saveNow());
        backend.reloadFromDisk();
        QCOMPARE(backend.morningGratitude(), QStringLiteral("Written in another editor."));
        QCOMPARE(read(path), theirs);
        kept = replaced.entryList(QDir::Files);
        QCOMPARE(kept.size(), 2);
        QVERIFY(std::any_of(kept.cbegin(), kept.cend(), [&](const QString &name) {
            return read(replaced.filePath(name)).contains("Given up later.");
        }));
    }

    // On The Day one writes in the journal of the day that is shown there, which is
    // opened with the first key when the journal is on another.
    void writingThroughTheFastGoesToItsDay() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 23);
        const auto file = [&dir](const char *day) { return read(dir.path() + '/' + day + ".md"); };
        QVERIFY(write(dir.path() + "/2026-12-20.md", "## Morning\n\n### Gratitude\nSun.\n\n## Through the Fast\nThe star.\n"));
        const QByteArray untouched = file("2026-12-20");
        Backend backend(dir.path(), today);
        QSignalSpy changed(&backend, &Backend::fastWritingChanged);
        QCOMPARE(backend.fastWriting(), QString());

        // Today's, which is open.
        QVERIFY(backend.writeThroughTheFast("The manger."));
        QCOMPARE(backend.throughTheFast(), QString("The manger."));
        QCOMPARE(backend.fastWriting(), QString("The manger."));
        QVERIFY(changed.count() > 0);
        backend.setThroughTheFast("The manger, again."); // and from the journal's page
        QCOMPARE(backend.fastWriting(), QString("The manger, again."));

        // Another day's is read without opening it.
        changed.clear();
        backend.churchDay()->show("2026-12-20");
        QVERIFY(changed.count() > 0);
        QCOMPARE(backend.fastWriting(), QString("The star."));
        QCOMPARE(backend.currentDate(), today);
        QCOMPARE(file("2026-12-20"), untouched);
        // Writing opens it, once the page before it is saved.
        QVERIFY(backend.writeThroughTheFast("The star. And"));
        QCOMPARE(backend.currentDateIso(), QString("2026-12-20"));
        QVERIFY(file("2026-12-23").contains("## Through the Fast\n\nThe manger, again.\n"));
        QCOMPARE(backend.morningGratitude(), QString("Sun."));
        QVERIFY(backend.saveNow());
        QVERIFY(file("2026-12-20").contains("## Through the Fast\n\nThe star. And\n"));
        QVERIFY(file("2026-12-20").contains("Sun."));
        backend.churchDay()->show("2026-12-23");
        QCOMPARE(backend.fastWriting(), QString("The manger, again."));

        // A day with nothing on it yet, and with nothing again.
        backend.churchDay()->show("2026-12-19");
        QCOMPARE(backend.fastWriting(), QString());
        QVERIFY(backend.writeThroughTheFast("An ox."));
        QVERIFY(backend.saveNow());
        QVERIFY(file("2026-12-19").contains("An ox."));
        QVERIFY(backend.writeThroughTheFast(""));
        QVERIFY(backend.saveNow());
        QVERIFY(!QFileInfo::exists(dir.path() + "/2026-12-19.md"));

        // It follows what another program writes there.
        backend.churchDay()->show("2026-12-20");
        changed.clear();
        QVERIFY(write(dir.path() + "/2026-12-20.md", "## Through the Fast\nWritten elsewhere.\n"));
        QTRY_COMPARE_WITH_TIMEOUT(backend.fastWriting(), QString("Written elsewhere."), 3000);
        QVERIFY(changed.count() > 0);

        // Midnight takes an empty page of the journal with it. What is being written
        // goes to the day it was begun on.
        backend.goToToday();
        backend.setThroughTheFast("");
        QVERIFY(backend.saveNow());
        backend.churchDay()->showToday();
        backend.churchDay()->setHeld(true);
        backend.refreshToday(today.addDays(1));
        QCOMPARE(backend.currentDate(), today.addDays(1));
        QCOMPARE(backend.churchDay()->date(), today);
        QVERIFY(backend.writeThroughTheFast("Late."));
        QCOMPARE(backend.currentDate(), today);
        QVERIFY(backend.saveNow());
        QVERIFY(file("2026-12-23").contains("Late."));
    }

    // Where words couldn't be kept, or would replace what the reader hasn't seen,
    // none are taken, and what is there is shown.
    void writingThroughTheFastIsRefusedWhereItWouldBeLost() {
        const QDate today(2026, 12, 23);
        {
            QTemporaryDir dir;
            const QByteArray latin1("## Through the Fast\nCaf\xe9.\n");
            QVERIFY(write(dir.path() + "/2026-12-21.md", latin1));
            QVERIFY(write(dir.path() + "/2026-12-20.md", "## Through the Fast\nThe star.\n"));
            Backend backend(dir.path(), today);
            // A day still to come.
            backend.churchDay()->show("2026-12-24");
            QVERIFY(!backend.writeThroughTheFast("Tomorrow."));
            QCOMPARE(backend.currentDate(), today);
            QVERIFY(!backend.hasReflection() && backend.throughTheFast().isEmpty());
            // One whose file can't be read, which then says so.
            backend.churchDay()->show("2026-12-21");
            QVERIFY(!backend.writeThroughTheFast("Typed over it."));
            QCOMPARE(backend.currentDateIso(), QString("2026-12-21"));
            QVERIFY(!backend.fileProblem().isEmpty());
            QCOMPARE(backend.fastWriting(), QString());
            QVERIFY(backend.settle());
            QCOMPARE(read(dir.path() + "/2026-12-21.md"), latin1);
            // One another program has written on a moment ago.
            backend.churchDay()->show("2026-12-20");
            QCOMPARE(backend.fastWriting(), QString("The star."));
            QVERIFY(write(dir.path() + "/2026-12-20.md", "## Through the Fast\nThe star, and the ox.\n"));
            QVERIFY(!backend.writeThroughTheFast("The star. M"));
            QCOMPARE(backend.fastWriting(), QString("The star, and the ox."));
            QVERIFY(backend.writeThroughTheFast("The star, and the ox. M"));
            QVERIFY(backend.saveNow());
            QVERIFY(read(dir.path() + "/2026-12-20.md").contains("The star, and the ox. M"));
        }
        {
            // The journal's own page can't be saved, so it stays open.
            QTemporaryDir dir;
            const QString folder = dir.path() + "/entries";
            Backend backend(folder, today);
            backend.setMorningGratitude("Not saved yet.");
            QVERIFY(write(folder, "in the way"));
            backend.churchDay()->show("2026-12-20");
            QVERIFY(!backend.writeThroughTheFast("The star."));
            QCOMPARE(backend.currentDate(), today);
            QCOMPARE(backend.morningGratitude(), QString("Not saved yet."));
            QCOMPARE(backend.fastWriting(), QString());
        }
        {
            // A day with two versions opens on the one that was set aside.
            QTemporaryDir dir;
            const QString path = dir.path() + "/entries/2026-12-23.md";
            Backend backend(dir.path() + "/entries", today);
            backend.setThroughTheFast("First.");
            QVERIFY(backend.saveNow());
            backend.setThroughTheFast("Written here.");
            QVERIFY(write(path, "## Through the Fast\nWritten in another editor.\n"));
            QVERIFY(!backend.saveNow());
            backend.previousDay();
            backend.churchDay()->showToday();
            QVERIFY(backend.fastWriting() != QString("Written here."));
            QVERIFY(!backend.writeThroughTheFast(backend.fastWriting() + " M"));
            QVERIFY(backend.externalConflict());
            QCOMPARE(backend.fastWriting(), QString("Written here."));
            QVERIFY(backend.writeThroughTheFast("Written here. M"));
            QCOMPARE(read(path), QByteArray("## Through the Fast\nWritten in another editor.\n"));
        }
    }

    // Each key puts the save off, but not for ever.
    void typingWithoutAPauseIsSaved() {
        QTemporaryDir dir;
        Backend backend(dir.path(), QDate(2026, 12, 22));
        backend.setSavePace(200, 500);
        QElapsedTimer clock;
        clock.start();
        QString text;
        while (clock.elapsed() < 900) {
            text += 'a';
            backend.setMorningGratitude(text);
            QTest::qWait(20);
        }
        QVERIFY(read(dir.path() + "/2026-12-22.md").contains("aaaaa"));
    }

    // Another program changes other days: the list follows, and reads only them.
    void theListFollowsChangesToOtherDays() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/2026-12-19.md", "Three days ago.\n"));
        QVERIFY(write(dir.path() + "/2026-12-20.md", "Two days ago.\n"));
        Backend backend(dir.path(), QDate(2026, 12, 22));
        QCOMPARE(backend.totalEntries(), 2);

        QVERIFY(write(dir.path() + "/2026-12-21.md", "Yesterday.\n"));
        QTRY_COMPARE(backend.totalEntries(), 3);
        QVERIFY(QFile::remove(dir.path() + "/2026-12-19.md"));
        QTRY_COMPARE(backend.totalEntries(), 2);
        // Written in place, which no folder watch tells of, and then noticed
        // together with something else.
        QVERIFY(write(dir.path() + "/2026-12-20.md", "Two days ago, at length.\n"));
        QVERIFY(write(dir.path() + "/2026-12-18.md", "Earlier still.\n"));
        QTRY_COMPARE(backend.totalEntries(), 3);
        backend.setSearchQuery(QStringLiteral("at length"));
        QCOMPARE(backend.entries().size(), 1);

        JournalStore store(dir.path());
        const JournalStamps known = store.changesSince({}, CalendarStyle::RevisedJulian).stamps;
        QCOMPARE(known.size(), 3);
        QVERIFY(store.changesSince(known, CalendarStyle::RevisedJulian).entries.isEmpty());
        QVERIFY(write(dir.path() + "/2026-12-18.md", "Earlier still, longer.\n"));
        const auto changes = store.changesSince(known, CalendarStyle::RevisedJulian);
        QCOMPARE(changes.entries.size(), 1);
        QCOMPARE(changes.entries.first().date, QDate(2026, 12, 18));
        // Qt reads these as dates too, but they aren't names Nepsis gives.
        QVERIFY(!JournalStore::dayOf(QStringLiteral("2026.12.22.md")).isValid());
        QVERIFY(!JournalStore::dayOf(QStringLiteral("2026-12-22 copy.md")).isValid());
        QVERIFY(JournalStore::dayOf(QStringLiteral("2026-12-22.md")).isValid());
    }

    void confessionNotesFromTwoPlacesAreJoined() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/confession-prep.md";
        QVERIFY(write(path, "Impatience."));
        Backend backend(dir.path(), QDate(2026, 12, 22));
        backend.setConfessionNotes(QStringLiteral("Impatience, and haste."));
        QVERIFY(write(path, "Envy, noted on the other computer."));
        QVERIFY(backend.settle());
        QCOMPARE(read(path), QByteArray("Impatience, and haste.\n\nEnvy, noted on the other computer."));
        QCOMPARE(backend.confessionNotes().toUtf8(), read(path));
        // Cleared there after confession, they are cleared here too.
        QVERIFY(QFile::remove(path));
        QTRY_VERIFY(backend.confessionNotes().isEmpty());
        QVERIFY(backend.settle());
        QVERIFY(!QFileInfo::exists(path));
    }

    void newAndReplacedFilesArePrivate() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString root = dir.path() + "/nepsis";
        const QString days = root + "/entries";
        const QString day = days + "/2026-12-01.md";
        const QString pdf = dir.path() + "/book.pdf";
        const auto mode = [](const QString &path) {
            struct stat st{};
            return ::lstat(QFile::encodeName(path).constData(), &st) == 0 ? int(st.st_mode & 0777) : -1;
        };
        // Even a permissive environment must leave every new component private.
        QVERIFY(::chmod(QFile::encodeName(dir.path()).constData(), 0755) == 0);
        JournalEntry entry;
        entry.date = QDate(2026, 12, 1);
        entry.morningGratitude = "A test day";
        const JournalStore journal(days);
        QVERIFY(journal.save(entry));
        QCOMPARE(mode(root), 0700);
        QCOMPARE(mode(days), 0700);
        QCOMPARE(mode(day), 0600);
        QVERIFY(::chmod(QFile::encodeName(day).constData(), 0644) == 0);
        entry.morningGratitude = "An edit";
        QVERIFY(journal.save(entry));
        QCOMPARE(mode(day), 0600);

        QString error;
        NotesFile notes(root + "/confession-prep.md");
        notes.setText("Fictional notes");
        QVERIFY(notes.save(&error));
        QCOMPARE(mode(notes.path()), 0600);
        SettingsFile settings(root + "/nepsis.json");
        QVERIFY(settings.save([](QJsonObject &s) { s.insert("demo", true); }, &error));
        QCOMPARE(mode(settings.path()), 0600);
        const PrintedBook book("Test", {{JournalBook::Paragraph::Words, "Example"}});
        QCOMPARE(book.save(pdf), QString());
        QCOMPARE(mode(pdf), 0600);
        QVERIFY(::chmod(QFile::encodeName(pdf).constData(), 0644) == 0);
        QCOMPARE(book.save(pdf), QString());
        QCOMPARE(mode(pdf), 0600);
        QCOMPARE(mode(dir.path()), 0755); // preserve the chosen export folder

        const QDateTime now(entry.date, QTime(9, 0));
        const BackupStore store(root, days);
        const QByteArray before = read(day);
        QVERIFY(::chmod(QFile::encodeName(day).constData(), 0644) == 0);
        QVERIFY(store.make(now).made);
        const QString name = store.copies().first().name;
        const QString backup = store.folder() + "/" + name;
        QCOMPARE(mode(store.folder()), 0700);
        QCOMPARE(mode(backup), 0700);
        QCOMPARE(mode(backup + "/entries"), 0700);
        QCOMPARE(mode(backup + "/entries/2026-12-01.md"), 0600);
        QCOMPARE(mode(backup + "/nepsis.json"), 0600);
        QVERIFY(!QFileInfo::exists(backup + "/confession-prep.md"));
        QVERIFY(write(day, "Another edit"));
        QVERIFY(store.restore(name, now.addSecs(1)).made);
        QCOMPARE(read(day), before);
        QCOMPARE(mode(day), 0600);
        QVERIFY(store.keepReplaced(entry.date, before, now, &error));
        QCOMPARE(mode(store.folder() + "/replaced"), 0700);
        QCOMPARE(mode(store.folder() + "/replaced/2026-12-01_replaced-2026-12-01_09-00-00.md"), 0600);
    }

    void privateWritesRespectLinksAndReadOnlyFiles() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString target = dir.path() + "/outside";
        const QString link = dir.path() + "/2026-12-02.md";
        QVERIFY(write(target, "Original"));
        QVERIFY(QFile::link(target, link));
        QString error;
        QVERIFY(!TextFile::write(link, "Change", &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(QFileInfo(link).isSymLink());
        QVERIFY(QFile::setPermissions(target, QFile::ReadOwner));
        QVERIFY(!TextFile::write(target, "Change", &error));
        QCOMPARE(read(target), QByteArray("Original"));

        const BackupStore store(dir.path(), dir.path());
        const QDateTime now(QDate(2026, 12, 1), QTime(9, 0));
        QVERIFY(store.make(now).leftOut.contains("2026-12-02.md"));
        QTemporaryDir outside;
        QVERIFY(outside.isValid());
        QVERIFY(QFile::link(outside.path(), store.folder()));
        QVERIFY(write(dir.path() + "/2026-12-01.md", "Sample"));
        QVERIFY(!store.make(now).problem.isEmpty());
        QVERIFY(!store.restore("..", now).made);
        QVERIFY(!store.keepReplaced(now.date(), "Text", now, &error));
        QVERIFY(QDir(outside.path()).isEmpty());
    }

    void weeklyCopiesAreMadeAndKept() {
        QTemporaryDir dir;
        const QString data = dir.path();
        const QDateTime start(QDate(2026, 12, 1), QTime(9, 0));
        const BackupStore store(data, data + "/entries");
        // Nothing to copy, and settings alone aren't worth it.
        QVERIFY(QDir().mkpath(data + "/entries"));
        QVERIFY(write(data + "/nepsis.json", "{}"));
        QVERIFY(store.isDue(start));
        QVERIFY(!store.make(start).made);

        const QString day = data + "/entries/2026-12-01.md";
        QVERIFY(write(day, "The first day.\n"));
        QVERIFY(QFile::setPermissions(day, QFile::ReadOwner)); // read-only by choice
        QVERIFY(write(data + "/entries/notes.md", "Not a day.\n"));
        QVERIFY(write(data + "/intercessions.md", "## For the Living\n- Anna\n"));
        QVERIFY(write(data + "/confession-prep.md", "Between God and me.\n"));
        const BackupStore::Result first = store.make(start);
        QVERIFY2(first.made, qPrintable(first.problem));
        const QString copy = store.folder() + "/2026-12-01_09-00-00";
        QCOMPARE(read(copy + "/entries/2026-12-01.md"), QByteArray("The first day.\n"));
        QCOMPARE(read(copy + "/intercessions.md"), read(data + "/intercessions.md"));
        QVERIFY(QFileInfo::exists(copy + "/nepsis.json"));
        QVERIFY(!QFileInfo::exists(copy + "/confession-prep.md"));
        QVERIFY(!QFileInfo::exists(copy + "/entries/notes.md"));
        QVERIFY(!QFileInfo::exists(store.folder() + "/.partial"));
        QCOMPARE(store.copies().first().days, 1);

        QVERIFY(!store.isDue(start.addDays(6)));
        QVERIFY(store.isDue(start.addDays(7)));
        QVERIFY(store.isDue(start.addDays(-1))); // the clock was wrong once
        QVERIFY(!store.make(start.addDays(7)).made); // nothing has changed

        for (int week = 1; week <= 9; ++week) {
            QVERIFY(write(data + QString("/entries/2026-11-%1.md").arg(week, 2, 10, QChar('0')), "A day.\n"));
            QVERIFY(store.make(start.addDays(7 * week)).made);
        }
        QCOMPARE(store.copies().size(), 8);
        QCOMPARE(store.copies().first().made, start.addDays(63));
        QCOMPARE(store.copies().last().made, start.addDays(14));
    }

    void aDamagedJournalCanBePutBack() {
        QTemporaryDir dir;
        const QString data = dir.path();
        const QString entries = data + "/entries";
        const QDate today(2026, 12, 22);
        QVERIFY(QDir().mkpath(entries));
        QVERIFY(write(entries + "/2026-12-20.md", "## Morning\n\n### Gratitude\nSunday.\n"));
        QVERIFY(write(entries + "/2026-12-21.md", "## Morning\n\n### Gratitude\nMonday.\n"));
        QVERIFY(write(data + "/intercessions.md", "## For the Living\n- Anna\n"));
        QVERIFY(write(data + "/nepsis.json", "{\"lastConfessionDate\": \"2026-12-01\", \"calendarStyle\": \"julian\"}"));

        Backend backend(entries, today);
        backend.backUpNow();
        QTRY_COMPARE(backend.backups()->outcome(), QStringLiteral("made"));
        QCOMPARE(backend.backups()->copies().size(), 1);
        backend.backUpNow();
        QTRY_COMPARE(backend.backups()->outcome(), QStringLiteral("unchanged"));

        // One day lost, one spoiled, a name gone, and life goes on.
        QVERIFY(QFile::remove(entries + "/2026-12-20.md"));
        QVERIFY(write(entries + "/2026-12-21.md", "asdf"));
        backend.intercessions()->remove(keyOf(*backend.intercessions(), "living", 0));
        backend.setMorningGratitude(QStringLiteral("Tuesday."));
        QVERIFY(backend.saveNow());
        backend.setCalendarStyle(QStringLiteral("revised_julian"));
        backend.markConfessedToday(true);
        QCOMPARE(backend.intercessions()->living().size(), 0);

        const QString copy = backend.backups()->copies().first().toMap().value("name").toString();
        backend.restoreBackup(copy);
        QTRY_COMPARE(backend.backups()->outcome(), QStringLiteral("restored"));
        QVERIFY(read(entries + "/2026-12-20.md").contains("Sunday."));
        QVERIFY(read(entries + "/2026-12-21.md").contains("Monday."));
        QVERIFY(read(entries + "/2026-12-22.md").contains("Tuesday.")); // written since
        QTRY_COMPARE(backend.totalEntries(), 3);
        QCOMPARE(backend.intercessions()->living().size(), 1);
        QCOMPARE(backend.calendarStyle(), QStringLiteral("julian"));
        // Putting back older settings doesn't undo a confession.
        QCOMPARE(backend.lastConfessionDate(), QStringLiteral("2026-12-22"));

        // What was there before can be put back in turn.
        const QVariantMap before = backend.backups()->copies().first().toMap();
        QVERIFY(before.value("beforeRestore").toBool());
        backend.restoreBackup(before.value("name").toString());
        QTRY_COMPARE(backend.backups()->outcome(), QStringLiteral("restored"));
        QCOMPARE(read(entries + "/2026-12-21.md"), QByteArray("asdf"));
    }

    void aSecondStartHandsOverToTheFirst() {
        QTemporaryDir dir;
        const QString journal = dir.path() + "/entries"; // not made yet
        SingleInstance first(journal, dir.path());
        QVERIFY(first.claim({}));
        QJsonObject received;
        connect(&first, &SingleInstance::requested, this, [&](const QJsonObject &request) { received = request; });

        // Another Nepsis is another process, so here it needs its own thread.
        const auto start = [&](const QString &folder) {
            bool claimed = false;
            QScopedPointer<QThread> other(QThread::create([&] {
                SingleInstance second(folder, dir.path());
                claimed = second.claim({{"view", "patterns"}}, 1500);
            }));
            other->start();
            while (!other->wait(0))
                QTest::qWait(5);
            return claimed;
        };
        QVERIFY(!start(journal));
        QCOMPARE(received.value("view").toString(), QStringLiteral("patterns"));
        QVERIFY(QDir().mkpath(journal));
        QVERIFY(!start(journal + "/../entries/"));
        QVERIFY(start(dir.path() + "/another"));
    }

    // A change on disk that arrives in the moment before a save.
    void savingNeverWritesOverAChangeItHasNotSeen() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/2026-12-22.md";
        Backend backend(dir.path(), QDate(2026, 12, 22));
        backend.setMorningGratitude(QStringLiteral("First."));
        QVERIFY(backend.saveNow());
        const QByteArray theirs("## Morning\n\n### Gratitude\nWritten in another editor.\n");
        backend.setMorningGratitude(QStringLiteral("Written here."));
        QVERIFY(write(path, theirs));
        QVERIFY(!backend.saveNow());
        QVERIFY(backend.externalConflict());
        QCOMPARE(read(path), theirs);
    }

    void intercessionsKeepWhatWasWrittenByHand() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        QVERIFY(write(path, "# Our family\n\nPrayed on Fridays.\n\n"
                            "## For the Living: family\n- Nicholas \u2014 my brother\n  - his new job\n- Anna\n\n"
                            "## A prayer we like\nO Lord, save Thy people.\n\n"
                            "## For the Departed\n- Peter\n"));
        Backend backend(dir.path(), QDate(2026, 12, 22));
        QCOMPARE(backend.intercessions()->living().size(), 2);
        backend.intercessions()->add(QStringLiteral("living"), QStringLiteral("Sophia"), QString());
        backend.intercessions()->add(QStringLiteral("in_need"), QStringLiteral("David"), QStringLiteral("healing"));
        backend.intercessions()->remove(keyOf(*backend.intercessions(), "living", 1));
        backend.intercessions()->move(keyOf(*backend.intercessions(), "living", 0), QStringLiteral("departed"));
        QCOMPARE(read(path),
                 QByteArray("# Our family\n\nPrayed on Fridays.\n\n"
                            "## For the Living: family\n- Sophia\n\n"
                            "## A prayer we like\nO Lord, save Thy people.\n\n"
                            "## For the Departed\n- Peter\n- Nicholas \u2014 my brother\n  - his new job\n\n"
                            "## For Those in Need\n- David \u2014 healing\n"));
    }

    void sayingsKeepWhatWasWrittenByHand() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/custom-quotes.md";
        QVERIFY(write(path, "# Sayings\n\nFrom Fr. Thomas:\n- \"Begin again.\" \u2014 Fr. Thomas\n\nFrom books:\n- \"Be still.\"\n"));
        Backend backend(dir.path(), QDate(2026, 12, 22));
        QCOMPARE(backend.customQuotes().size(), 2);
        backend.removeCustomQuote(0);
        backend.addCustomQuote(QStringLiteral("Hurry slowly."), QStringLiteral("Grandmother"));
        QCOMPARE(read(path),
                 QByteArray("# Sayings\n\nFrom Fr. Thomas:\n\nFrom books:\n- \"Be still.\"\n"
                            "- \"Hurry slowly.\" \u2014 Grandmother\n"));
    }

    void aRemovedSayingGoesBackWhereItStood() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/custom-quotes.md";
        const QByteArray before("# Sayings\n\nFrom Fr. Thomas:\n* Begin again. - Fr. Thomas\n  - said at Pascha\n- \"Be still.\"\n\n"
                                "From books:\n- \"Hurry slowly.\" \u2014 Grandmother\n");
        QVERIFY(write(path, before));
        Backend backend(dir.path(), QDate(2026, 12, 22));
        const int all = backend.customQuotes().size();
        const auto text = [&backend](int index) { return backend.customQuotes().value(index).toMap().value("text").toString(); };
        QVERIFY(backend.removedQuote().isEmpty());
        backend.restoreCustomQuote(); // nothing to put back
        QCOMPARE(read(path), before);

        // Word for word, with the lines under it, wherever it stood.
        for (int i = 0; i < all; ++i) {
            const QString words = text(i);
            backend.removeCustomQuote(i);
            QCOMPARE(backend.customQuotes().size(), all - 1);
            QCOMPARE(backend.removedQuote().value("text").toString(), words);
            QCOMPARE(backend.removedQuote().value("index").toInt(), i);
            backend.restoreCustomQuote();
            QCOMPARE(read(path), before);
            QVERIFY(backend.removedQuote().isEmpty());
        }

        // Several come back one by one, the last removed first.
        while (!backend.customQuotes().isEmpty())
            backend.removeCustomQuote(0);
        QCOMPARE(text(0), QString());
        for (int i = 0; i < all; ++i)
            backend.restoreCustomQuote();
        QCOMPARE(read(path), before);

        // The file may have been written in since, above the place and beside it.
        backend.removeCustomQuote(1);
        backend.addCustomQuote("Give thanks.", "Fr. Thomas");
        QVERIFY(write(path, "A line of mine\n\n" + read(path)));
        backend.restoreCustomQuote();
        QCOMPARE(read(path), "A line of mine\n\n" + before + "- \"Give thanks.\" \u2014 Fr. Thomas\n");

        // Or be gone altogether.
        backend.removeCustomQuote(0);
        QVERIFY(QFile::remove(path));
        backend.restoreCustomQuote();
        QCOMPARE(read(path), QByteArray("# Custom Sayings\n\n* Begin again. - Fr. Thomas\n  - said at Pascha\n"));

        backend.removeCustomQuote(0);
        backend.forgetRemovedQuotes();
        QVERIFY(backend.removedQuote().isEmpty());
        backend.restoreCustomQuote();
        QCOMPARE(backend.customQuotes().size(), 0);
    }

    // What can't be put back yet isn't forgotten either.
    void aRemovedSayingWaitsForAFileThatCanBeRead() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/custom-quotes.md";
        QVERIFY(write(path, "- \"Be still.\"\n"));
        Backend backend(dir.path(), QDate(2026, 12, 22));
        backend.removeCustomQuote(0);
        QVERIFY(QFile::remove(path) && QDir().mkpath(path));
        backend.restoreCustomQuote();
        QCOMPARE(backend.removedQuote().value("text").toString(), QString("Be still."));
        QVERIFY(QDir().rmdir(path) && write(path, "\n"));
        backend.restoreCustomQuote();
        QCOMPARE(backend.customQuotes().size(), 1);
        QVERIFY(backend.removedQuote().isEmpty());
    }

    void listsAndSettingsThatCannotBeReadAreLeftAlone() {
        QTemporaryDir dir;
        const QByteArray names("## For the Living\n- Ren\xe9\n");
        const QByteArray sayings("- \"Caf\xe9\"\n");
        const QByteArray notes("Pri\xe8re\n");
        const QByteArray settings("{ \"calendarStyle\": \"julian\", oops\n");
        QVERIFY(write(dir.path() + "/intercessions.md", names));
        QVERIFY(write(dir.path() + "/custom-quotes.md", sayings));
        QVERIFY(write(dir.path() + "/confession-prep.md", notes));
        QVERIFY(write(dir.path() + "/nepsis.json", settings));

        Backend backend(dir.path(), QDate(2026, 12, 22));
        backend.intercessions()->add(QStringLiteral("living"), QStringLiteral("Anna"), QString());
        QCOMPARE(backend.intercessions()->living().size(), 0);
        QVERIFY(!backend.property("notice").toString().isEmpty());
        backend.addCustomQuote(QStringLiteral("Begin again."), QString());
        QCOMPARE(backend.customQuotes().size(), 0);
        backend.setConfessionNotes(QStringLiteral("Typed over it"));
        backend.setMiniCalendarExpanded(false);
        backend.saveNow();
        QCOMPARE(read(dir.path() + "/intercessions.md"), names);
        QCOMPARE(read(dir.path() + "/custom-quotes.md"), sayings);
        QCOMPARE(read(dir.path() + "/confession-prep.md"), notes);
        QCOMPARE(read(dir.path() + "/nepsis.json"), settings);
    }

    // What is wrong with the list of names is said, and said again to whoever
    // tries to add one to it.
    void aListThatCannotBeReadIsNamed() {
        const Speaking english;
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        QVERIFY(write(path, "## For the Living\n- Ren\xe9\n"));
        Backend backend(dir.path(), QDate(2026, 12, 22));
        QVERIFY2(backend.notice().contains("intercessions.md"), qPrintable(backend.notice()));
        backend.dismissNotice();
        QCOMPARE(backend.notice(), QString());
        backend.intercessions()->add("living", "Anna");
        QVERIFY2(backend.notice().contains("intercessions.md"), qPrintable(backend.notice()));
        // Put right by hand, it is read, and there is nothing more to say.
        QVERIFY(write(path, "## For the Living\n- Ren\xc3\xa9\n"));
        QTRY_COMPARE(backend.intercessions()->living().size(), 1);
        QCOMPARE(backend.notice(), QString());
    }

    void settingsKeepWhatThisVersionDoesNotKnow() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/nepsis.json";
        QVERIFY(write(path, "{\"calendarStyle\": \"julian\", \"fromTheFuture\": 7}"));
        Backend backend(dir.path(), QDate(2026, 12, 22));
        backend.setMiniCalendarExpanded(false);
        const QJsonObject saved = readCatalog(path);
        QCOMPARE(saved.value("fromTheFuture").toInt(), 7);
        QCOMPARE(saved.value("calendarStyle").toString(), QStringLiteral("julian"));
        QCOMPARE(saved.value("miniCalendarExpanded").toBool(true), false);
    }

    void midnightRolloverUpdatesTodayAndStreak() {
        QTemporaryDir dir;
        const QDate day1(2026, 12, 20);
        const QDate day2(2026, 12, 21);

        // Case 1: Clean/empty day advances automatically on rollover.
        Backend cleanBackend(dir.path(), day1);
        QCOMPARE(cleanBackend.currentDate(), day1);
        QVERIFY(cleanBackend.isToday());
        cleanBackend.refreshToday(day2);
        QCOMPARE(cleanBackend.currentDate(), day2);
        QVERIFY(cleanBackend.isToday());
        QVERIFY(cleanBackend.churchDay()->isToday()); // and The Day with it
        QCOMPARE(cleanBackend.churchDay()->date(), day2);

        // Case 2: Active unsaved writing is preserved and isToday updates cleanly.
        Backend dirtyBackend(dir.path(), day1);
        dirtyBackend.setMorningGratitude(QStringLiteral("Still writing late at night"));
        dirtyBackend.refreshToday(day2);
        QCOMPARE(dirtyBackend.currentDate(), day1);
        QVERIFY(!dirtyBackend.isToday());
        QVERIFY(dirtyBackend.canGoNext());
        QVERIFY(dirtyBackend.saveNow());
        QCOMPARE(dirtyBackend.streakDays(), 1);
    }

    void externalFileSyncReloadsCleanAndFlagsDirtyConflict() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        Backend backend(dir.path(), today);
        backend.setMorningGratitude(QStringLiteral("Original text"));
        QVERIFY(backend.saveNow());

        // External edit while clean reloads automatically.
        JournalStore store(dir.path());
        JournalEntry external = store.load(today);
        external.morningGratitude = QStringLiteral("Updated from Syncthing");
        QVERIFY(store.save(external));
        QTRY_COMPARE_WITH_TIMEOUT(backend.morningGratitude(), QStringLiteral("Updated from Syncthing"), 3000);
        QVERIFY(!backend.externalConflict());

        // External edit while user has unsaved edits flags conflict without overwriting.
        backend.setMorningGratitude(QStringLiteral("Unsaved local edit"));
        external.morningGratitude = QStringLiteral("Conflicting remote edit");
        QVERIFY(store.save(external));
        QTRY_VERIFY_WITH_TIMEOUT(backend.externalConflict(), 3000);
        QCOMPARE(backend.morningGratitude(), QStringLiteral("Unsaved local edit"));

        backend.reloadFromDisk();
        QVERIFY(!backend.externalConflict());
        QCOMPARE(backend.morningGratitude(), QStringLiteral("Conflicting remote edit"));
    }

    void feastsAndSeasonsFollowTheChurchsYear() {
        // Known Orthodox Pascha dates (Gregorian).
        QCOMPARE(Liturgical::orthodoxPascha(2025), QDate(2025, 4, 20));
        QCOMPARE(Liturgical::orthodoxPascha(2026), QDate(2026, 4, 12));
        QCOMPARE(Liturgical::orthodoxPascha(2027), QDate(2027, 5, 2));

        struct Day {
            QDate date;
            QStringList feasts;
            QString season;
            QString icon;
        };
        const QVector<Day> newCalendar = {
            {{2026, 1, 31}, {}, "", ""},
            {{2026, 2, 1}, {"Sunday of the Publican & the Pharisee"}, "Triodion", ""},
            {{2026, 2, 15}, {"Judgment Sunday (Meatfare)"}, "Triodion", ""},
            {{2026, 2, 16}, {}, "Cheesefare Week", ""},
            {{2026, 2, 22}, {"Forgiveness Sunday (Cheesefare)"}, "Cheesefare Week", ""},
            {{2026, 2, 14}, {"Saturday of Souls"}, "Triodion", ""},
            {{2026, 2, 23}, {"Clean Monday"}, "Great Lent · Week 1", ""},
            {{2026, 2, 24}, {}, "Great Lent · Week 1", ""},
            {{2026, 2, 28}, {"St. Theodore the Tyro and the Miracle of the Kollyva"}, "Great Lent · Week 1", ""},
            {{2026, 3, 26}, {"Great Canon of St. Andrew of Crete"}, "Great Lent · Week 5", ""},
            {{2026, 3, 28}, {"Saturday of the Akathist"}, "Great Lent · Week 5", ""},
            {{2026, 3, 22}, {"Sunday of St. John Climacus"}, "Great Lent · Week 4", "ladder"},
            {{2026, 3, 25}, {"Annunciation of the Theotokos"}, "Great Lent · Week 5", "vladimirskaya"},
            {{2026, 3, 29}, {"Sunday of St. Mary of Egypt"}, "Great Lent · Week 5", ""},
            {{2026, 4, 4}, {"Lazarus Saturday"}, "Great Lent", ""},
            {{2026, 4, 6}, {"Great & Holy Monday"}, "Holy Week", "pantocrator"},
            {{2026, 4, 12}, {"Holy Pascha"}, "Bright Week", "pantocrator"},
            {{2026, 4, 15}, {"Bright Wednesday"}, "Bright Week", "pantocrator"},
            {{2026, 4, 17}, {"Bright Friday", "Life-Giving Spring of the Theotokos"}, "Bright Week", "pantocrator"},
            {{2026, 4, 19}, {"Thomas Sunday"}, "Paschaltide", ""},
            {{2026, 5, 6}, {"Mid-Pentecost"}, "Paschaltide", ""},
            {{2026, 5, 31}, {"Holy Pentecost"}, "Paschaltide", "trinity"},
            {{2026, 5, 30}, {"Saturday of Souls"}, "Paschaltide", ""},
            {{2026, 6, 1}, {"Monday of the Holy Spirit"}, "Trinity Week", "trinity"},
            {{2026, 6, 2}, {}, "Trinity Week", "trinity"},
            {{2026, 6, 7}, {"Sunday of All Saints"}, "", ""},
            {{2026, 6, 8}, {}, "Apostles' Fast", ""},
            {{2026, 6, 29}, {"Sts. Peter & Paul"}, "", "pantocrator"},
            {{2026, 8, 6}, {"Transfiguration of the Lord"}, "Dormition Fast", "pantocrator"},
            {{2026, 11, 14}, {}, "", ""},
            {{2026, 11, 15}, {}, "Nativity Fast", ""},
            // Sundays named for what stands beside them.
            {{2026, 7, 19}, {"Sunday of the Fathers of the Fourth Council"}, "", ""},
            {{2026, 9, 13}, {"Sunday before the Holy Cross"}, "", ""},
            {{2026, 9, 20}, {"Sunday after the Holy Cross"}, "", ""},
            {{2026, 10, 11}, {"Sunday of the Fathers of the Seventh Council"}, "", ""},
            {{2026, 12, 20}, {"Sunday before the Nativity"}, "Nativity Fast", ""},
            {{2023, 12, 24}, {"Eve of the Nativity", "Sunday before the Nativity"}, "Nativity Fast", ""},
            {{2026, 12, 27}, {"Sunday after the Nativity"}, "Christmastide", ""},
            {{2027, 1, 3}, {"Sunday before Theophany"}, "Christmastide", ""},
            {{2027, 1, 10}, {"Sunday after Theophany"}, "", ""},
            {{2026, 12, 25}, {"Nativity of Christ"}, "Christmastide", "vladimirskaya"},
            {{2027, 1, 5}, {"Eve of Theophany"}, "", ""},
            // Pascha so late that the Apostles' Fast is over before it begins.
            {{2024, 7, 1}, {}, "", ""},
            // Two feasts on one day, the greater one first.
            {{2029, 3, 25}, {"Annunciation of the Theotokos", "Sunday of St. Mary of Egypt"}, "Great Lent · Week 5",
             "vladimirskaya"},
        };
        const QVector<Day> oldCalendar = {
            {{2026, 1, 7}, {"Nativity of Christ"}, "Christmastide", "vladimirskaya"},
            {{2026, 4, 7}, {"Great & Holy Tuesday", "Annunciation of the Theotokos"}, "Holy Week", "pantocrator"},
            {{2026, 7, 11}, {}, "Apostles' Fast", ""},
            {{2026, 7, 12}, {"Sts. Peter & Paul"}, "", "pantocrator"},
            {{2026, 1, 11}, {"Sunday after the Nativity"}, "Christmastide", ""},
            // A great feast comes before what the day of the week is called.
            {{2010, 2, 15}, {"Presentation of the Lord", "Clean Monday"}, "Great Lent · Week 1", "vladimirskaya"},
            {{2026, 12, 25}, {}, "Nativity Fast", ""},
            {{2027, 1, 18}, {"Eve of Theophany"}, "", ""},
            {{2075, 4, 7}, {"Holy Pascha", "Annunciation of the Theotokos"}, "Bright Week", "pantocrator"},
        };
        const auto check = [](const QVector<Day> &days, CalendarStyle style) {
            for (const Day &expected : days) {
                const LiturgicalDay day = Liturgical::dayInfo(expected.date, style);
                const auto describe = [&](const QStringList &feasts, const QString &season, const QString &icon) {
                    return expected.date.toString(Qt::ISODate) + ": " + (feasts + QStringList{season, icon}).join(" | ");
                };
                QCOMPARE(describe(day.feastNames(), day.seasonName(), day.suggestedIconKey),
                         describe(expected.feasts, expected.season, expected.icon));
            }
        };
        check(newCalendar, CalendarStyle::RevisedJulian);
        check(oldCalendar, CalendarStyle::OldCalendar);
    }

    void fastsMatchThePublishedCalendars() {
        // The days on which Antioch's own calendar differs from what the app
        // shows, each departing from its rule in that year alone.
        const QStringList known = {
            "2023-02-17", "2023-07-26", "2024-04-18", "2024-12-17", "2025-06-04", "2025-07-11", "2025-12-17",
            "2026-01-14", "2026-02-27", "2026-03-23", "2026-03-26", "2026-06-24", "2026-07-10", "2026-11-11",
        };
        QMap<QByteArray, int> compared;
        QMap<QByteArray, QStringList> misses;
        const QString path = QFINDTESTDATA("data/published-fasts.txt");
        for (const QByteArray &line : read(path).split('\n')) {
            const QList<QByteArray> words = line.split(' ');
            if (line.startsWith('#') || words.size() != 3)
                continue;
            const Archdiocese archdiocese = ChurchYear::archdioceseFromKey(QString::fromLatin1(words[0]));
            const QDate first = QDate::fromString(QString::fromLatin1(words[1] + "-01"), Qt::ISODate);
            for (int i = 0; i < words[2].size(); ++i) {
                if (words[2][i] == '.')
                    continue;
                const LiturgicalDay day = Liturgical::dayInfo(first.addDays(i));
                const auto fast = ChurchYear::fast(day, CalendarStyle::RevisedJulian, archdiocese);
                ++compared[words[0]];
                if (!fast || "NDFWVS"[int(*fast)] != words[2][i])
                    misses[words[0]] << day.date.toString(Qt::ISODate);
            }
        }
        QCOMPARE(compared.value("greek"), 3683);
        QCOMPARE(misses.value("greek"), QStringList());
        QCOMPARE(compared.value("antiochian"), 971);
        QCOMPARE(misses.value("antiochian"), known);
    }

    void everyFastSaysWhatAndWhy() {
        const QString weekly("Wednesdays and Fridays are fasts through most of the year.");
        const QString untilAscension("The Antiochian Archdiocese keeps no fasts from Pascha to Ascension.");
        QStringList wrong;
        for (const CalendarStyle style : {CalendarStyle::RevisedJulian, CalendarStyle::OldCalendar}) {
            for (const Archdiocese archdiocese : {Archdiocese::Antiochian, Archdiocese::Greek}) {
                for (QDate date(2000, 1, 1); date.year() < 2100; date = date.addDays(1)) {
                    const LiturgicalDay day = Liturgical::dayInfo(date, style);
                    const auto fast = ChurchYear::fast(day, style, archdiocese);
                    const bool weekday = date.dayOfWeek() == Qt::Wednesday || date.dayOfWeek() == Qt::Friday;
                    const QString label = fast ? ChurchYear::label(day, *fast) : QString();
                    const QString reason = fast ? ChurchYear::reason(day, *fast) : QString();
                    if (!fast || ((*fast != Fast::None || weekday) && (label.isEmpty() || reason.isEmpty()))
                        || (reason == weekly && !weekday)
                        || (reason == untilAscension && archdiocese == Archdiocese::Greek))
                        wrong << date.toString(Qt::ISODate) + ' ' + ChurchYear::archdioceseKey(archdiocese) + ' '
                                + Liturgical::calendarStyleKey(style) + ": " + label + " / " + reason;
                }
            }
        }
        QCOMPARE(wrong.mid(0, 20), QStringList());

        // Outside the table's years it says nothing rather than guess.
        for (const QDate &date : {QDate(1999, 12, 31), QDate(2100, 1, 1), QDate()}) {
            const LiturgicalDay day = Liturgical::dayInfo(date);
            QVERIFY(!ChurchYear::fast(day, CalendarStyle::RevisedJulian, Archdiocese::Antiochian));
        }
    }

    void theGoldLineTellsTheFastOfTheChosenArchdiocese() {
        QTemporaryDir dir;
        const auto said = [&](const QDate &date) {
            Backend backend(dir.path() + "/entries", date);
            return (backend.liturgicalSummary() + " / " + backend.fastNote()).replace(QChar(QChar::Nbsp), ' ');
        };
        // Both of these were called fasts before.
        QCOMPARE(said({2027, 1, 6}), QStringLiteral("Theophany of the Lord  ·  No fast / The feast of Theophany is never a fast."));
        QCOMPARE(said({2027, 3, 7}), QStringLiteral("Judgment Sunday (Meatfare) / "));
        QCOMPARE(said({2026, 12, 22}), QStringLiteral("Nativity Fast  ·  Strict fast / "
                                                     "No meat, fish, dairy, eggs, wine, or oil. Part of the Nativity Fast."));
        // An ordinary Thursday has nothing to say.
        QCOMPARE(said({2026, 7, 9}), QStringLiteral(" / "));

        const QDate holyThursday(2027, 4, 29);
        QVERIFY(said(holyThursday).startsWith("Great & Holy Thursday  ·  Wine allowed / "));
        QVERIFY(said({2027, 5, 12}).contains("keeps no fasts from Pascha to Ascension"));
        {
            Backend backend(dir.path() + "/entries", holyThursday);
            QCOMPARE(backend.archdiocese(), QStringLiteral("antiochian"));
            QVERIFY(!backend.showStreaks());
            QSignalSpy changed(&backend, &Backend::liturgicalChanged);
            backend.setArchdiocese(QStringLiteral("greek"));
            backend.setShowStreaks(true);
            QCOMPARE(changed.count(), 1);
        }
        QVERIFY(said(holyThursday).startsWith("Great & Holy Thursday  ·  Wine and oil allowed / "));
        QVERIFY(said({2027, 5, 12}).startsWith("Paschaltide  ·  Wine and oil allowed / "));
        Backend backend(dir.path() + "/entries", holyThursday);
        QCOMPARE(backend.archdiocese(), QStringLiteral("greek"));
        QVERIFY(backend.showStreaks());
    }

    void daysAroundTheFeastsBelongToThem() {
        struct Day {
            QDate date;
            QString belongs;
        };
        // As the Antiochian Archdiocese names them.
        const QVector<Day> days = {
            {{2027, 1, 2}, "Forefeast of Theophany"},
            {{2027, 1, 5}, ""}, // the Eve has its own name
            {{2027, 1, 6}, ""},
            {{2027, 1, 7}, "Afterfeast of Theophany"},
            {{2027, 1, 14}, "Leavetaking of Theophany"},
            {{2027, 1, 15}, ""},
            {{2027, 2, 1}, "Forefeast of the Presentation"},
            {{2027, 2, 9}, "Leavetaking of the Presentation"},
            {{2037, 2, 3}, ""}, // not so near to Lent
            {{2027, 3, 24}, "Forefeast of the Annunciation"},
            {{2027, 3, 26}, ""},
            {{2018, 3, 24}, "Forefeast of the Annunciation"},
            {{2026, 5, 20}, "Leavetaking of Pascha"},
            {{2026, 5, 21}, ""},
            {{2026, 5, 22}, "Afterfeast of the Ascension"},
            {{2026, 5, 29}, "Leavetaking of the Ascension"},
            {{2026, 6, 6}, "Leavetaking of Pentecost"},
            {{2026, 8, 5}, "Forefeast of the Transfiguration"},
            {{2026, 8, 13}, "Leavetaking of the Transfiguration"},
            {{2026, 8, 14}, "Forefeast of the Dormition"},
            {{2026, 8, 23}, "Leavetaking of the Dormition"},
            {{2026, 9, 7}, "Forefeast of the Nativity of the Theotokos"},
            {{2026, 9, 12}, "Leavetaking of the Nativity of the Theotokos"},
            {{2026, 9, 13}, "Forefeast of the Exaltation of the Cross"},
            {{2026, 9, 21}, "Leavetaking of the Exaltation of the Cross"},
            {{2026, 11, 20}, "Forefeast of the Entry of the Theotokos"},
            {{2026, 11, 25}, "Leavetaking of the Entry of the Theotokos"},
            {{2026, 12, 19}, ""},
            {{2026, 12, 22}, "Forefeast of the Nativity of Christ"},
            {{2026, 12, 24}, ""},
            {{2026, 12, 26}, "Afterfeast of the Nativity of Christ"},
            {{2026, 12, 31}, "Leavetaking of the Nativity of Christ"},
        };
        for (const Day &day : days)
            QCOMPARE(day.date.toString(Qt::ISODate) + ' ' + Liturgical::dayInfo(day.date, CalendarStyle::RevisedJulian).feastNearby(),
                     day.date.toString(Qt::ISODate) + ' ' + day.belongs);
        QCOMPARE(Liturgical::dayInfo({2027, 1, 4}, CalendarStyle::OldCalendar).feastNearby(),
                 QStringLiteral("Forefeast of the Nativity of Christ"));
    }

    void tonesFollowTheWeeks() {
        const auto tones = [](QDate date, int days, int step = 1) {
            QList<int> found;
            for (; days > 0; --days, date = date.addDays(step))
                found << Liturgical::dayInfo(date, CalendarStyle::RevisedJulian).tone();
            return found;
        };
        // From Lazarus Saturday to the week after Thomas Sunday: Bright Week
        // has a tone for each day, and the great days have their own hymns.
        QCOMPARE(tones({2026, 4, 3}, 19), QList<int>({1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 3, 4, 5, 6, 8, 0, 1, 1}));
        // The Sundays of 2026 from the Ascension on, with Pentecost.
        QCOMPARE(tones({2026, 5, 24}, 10, 7), QList<int>({6, 0, 8, 1, 2, 3, 4, 5, 6, 7}));
        QCOMPARE(tones({2026, 5, 21}, 1), QList<int>({0}));
        // The feasts of the Lord, among their neighbours.
        QCOMPARE(tones({2026, 12, 24}, 3), QList<int>({4, 0, 4}));
        QCOMPARE(tones({2027, 1, 5}, 3), QList<int>({6, 0, 6}));
        QCOMPARE(tones({2026, 8, 5}, 3), QList<int>({8, 0, 8}));
        QCOMPARE(tones({2026, 9, 13}, 3), QList<int>({6, 0, 6}));
        QCOMPARE(tones({2026, 10, 4}, 2, 7), QList<int>({1, 2})); // as a parish's bulletin has them
    }

    void everyPassageHasItsWords() {
        QMap<QByteArray, QString> passages; // and a day that reads each
        for (const CalendarStyle style : {CalendarStyle::RevisedJulian, CalendarStyle::OldCalendar}) {
            for (QDate date(2000, 1, 1); date.year() < 2100; date = date.addDays(1)) {
                const LiturgicalDay day = Liturgical::dayInfo(date, style);
                for (const Archdiocese archdiocese : {Archdiocese::Antiochian, Archdiocese::Greek}) {
                    const QList<Reading> readings = ChurchYear::readings(day, style, archdiocese);
                    QVERIFY2(!readings.isEmpty(), qPrintable(date.toString(Qt::ISODate)));
                    for (const Reading &reading : readings)
                        passages.insert(reading.passage.toByteArray(), date.toString(Qt::ISODate));
                }
            }
        }
        QVERIFY(passages.size() > 600);

        static const QRegularExpression firstVerse("(\\d+):(\\d+)"), lastVerse("(\\d+)$"), number("(?:(\\d+):)?(\\d+)$");
        // The Septuagint's Proverbs don't have these, or join them to another.
        const QSet<QString> absent = {"1:16", "4:7", "8:33", "11:4", "11:11", "13:6", "16:2", "16:3", "16:4", "21:5", "23:23"};
        QStringList faults;
        QSet<QString> books;
        for (auto it = passages.cbegin(); it != passages.cend(); ++it) {
            const QString cited = QString::fromLatin1(it.key());
            const auto check = [&](bool fine, const QString &what) {
                if (!fine)
                    faults << cited + " (" + it.value() + "): " + what;
            };
            const QList<Scripture::Verse> verses = Scripture::verses(it.key());
            check(!verses.isEmpty(), "no words");
            if (verses.isEmpty())
                continue;
            check(verses.first().label == firstVerse.match(cited).captured(2), "begins at " + verses.first().label);
            check(number.match(verses.last().label).captured(2) == lastVerse.match(cited).captured(1)
                      || (cited == "Prov 15:20-16:9" && verses.last().text.endsWith("the ungodly man is kept for the evil day.")),
                  "ends at " + verses.last().label);
            check(verses.first().startsParagraph, "no first paragraph");
            QString chapter = firstVerse.match(cited).captured(1);
            int before = verses.first().label.toInt() - 1;
            for (const Scripture::Verse &verse : verses) {
                const auto label = number.match(verse.label);
                const int at = label.captured(2).toInt();
                if (!label.captured(1).isEmpty())
                    chapter = label.captured(1);
                int next = before + 1;
                while (cited.startsWith("Prov ") && absent.contains(chapter + ':' + QString::number(next)))
                    ++next;
                // Out of turn only where the citation has a gap, or passes to
                // another chapter.
                check(at == next || (at == 1 && !label.captured(1).isEmpty())
                          || cited.contains(QRegularExpression("[;,] (?:\\w+ )?(?:\\d+:)?" + QString::number(at) + "\\b")),
                      QStringLiteral("%1 after %2").arg(verse.label).arg(before));
                check(!verse.text.isEmpty() && verse.text == verse.text.simplified() && !verse.text.contains(QRegularExpression("[¶=<>\\d]")),
                      verse.label + ": " + verse.text);
                before = at;
            }
            for (const QString &part : Scripture::reference(it.key()).split("; ")) {
                if (part.contains(QChar(QChar::Nbsp)))
                    books << part.left(part.lastIndexOf(QChar(QChar::Nbsp))).replace(QChar(QChar::Nbsp), ' ');
            }
        }
        QVERIFY2(faults.isEmpty(), qPrintable(faults.mid(0, 12).join('\n')));
        // None of them under the table's short name.
        QCOMPARE(books, QSet<QString>({"Genesis", "Proverbs", "Isaiah", "Joel", "Zechariah", "Matthew", "Mark", "Luke", "John", "Acts",
                                       "Romans", "1 Corinthians", "2 Corinthians", "Galatians", "Ephesians", "Philippians", "Colossians",
                                       "1 Thessalonians", "2 Thessalonians", "1 Timothy", "2 Timothy", "Titus", "Philemon", "Hebrews",
                                       "James", "1 Peter", "2 Peter", "1 John", "2 John", "3 John", "Jude"}));
    }

    void passagesAreQuotedWordForWord() {
        const auto labels = [](const char *citation) {
            QStringList out;
            for (const Scripture::Verse &verse : Scripture::verses(citation))
                out << (verse.startsParagraph ? "¶" : "") + QString(verse.label).replace(QChar(QChar::Nbsp), ' ');
            return out.join(' ');
        };
        const auto words = [](const char *citation) { return Scripture::verses(citation).first().text; };
        // The King James Version, and Brenton's Septuagint.
        QCOMPARE(words("John 1:1-17"), QStringLiteral("In the beginning was the Word, and the Word was with God, and the Word was God."));
        QCOMPARE(words("Heb 9:8-23"), QStringLiteral("The Holy Ghost this signifying, that the way into the holiest of all was not yet made "
                                                     "manifest, while as the first tabernacle was yet standing:"));
        QCOMPARE(words("Gen 1:1-13"), QStringLiteral("In the beginning God made the heaven and the earth."));
        QCOMPARE(words("Isa 1:1-20"), QStringLiteral("The vision which Esaias the son of Amos saw, which he saw against Juda and against "
                                                     "Jerusalem, in the reign of Ozias, and Joatham, and Achaz, and Ezekias, who reigned "
                                                     "over Judea."));

        // A gap begins a paragraph. Where the chapter or the book changes, the
        // verse says so.
        QCOMPARE(labels("Acts 1:12-17, 21-26"), QStringLiteral("¶12 13 14 ¶15 16 17 ¶21 22 23 24 25 26"));
        QCOMPARE(labels("Matt 8:28-9:1"), QStringLiteral("¶28 29 30 31 32 33 34 ¶9:1"));
        const QString thursday = labels("Matt 26:1-20; John 13:3-17; Matt 26:21-39; Luke 22:43-44; Matt 26:40-27:2");
        QVERIFY2(thursday.contains(" 20 ¶John 13:3 4 ") && thursday.contains(" 17 ¶Matthew 26:21 22 "), qPrintable(thursday));
        QVERIFY2(thursday.contains(" 39 ¶Luke 22:43 44 ¶Matthew 26:40 41 ") && thursday.endsWith(" 75 ¶27:1 2"), qPrintable(thursday));
        QCOMPARE(Scripture::reference("Titus 1:1-5; 2:15-3:2, 12-15"),
                 QStringLiteral("Titus\u00a01:1–5; 2:15–3:2, 12–15"));
        QCOMPARE(Scripture::reference("1Tim 4:4-8, 16"), QStringLiteral("1\u00a0Timothy\u00a04:4–8, 16"));
        QVERIFY(Scripture::verses("Obad 1:1-9").isEmpty()); // which is never read

        // On the page a number is never left at the end of a line, with its
        // verse on the next.
        const QString html = Scripture::richText("Matt 26:1-20; John 13:3-17; Matt 26:21-39; Luke 22:43-44; Matt 26:40-27:2");
        QVERIFY(html.startsWith("<p><span class=\"verse\">1\u00a0</span>And it came to pass"));
        QTextDocument page;
        page.setHtml(html);
        int lines = 0;
        for (int width = 220; width < 900; width += 20) {
            page.setTextWidth(width);
            QVERIFY(page.size().height() > 0); // which lays it out
            for (QTextBlock block = page.begin(); block.isValid(); block = block.next()) {
                for (int i = 0; i < block.layout()->lineCount(); ++i, ++lines) {
                    const QTextLine line = block.layout()->lineAt(i);
                    const QString text = block.text().mid(line.textStart(), line.textLength()).trimmed();
                    QVERIFY2(!text.back().isDigit(), qPrintable(text));
                }
            }
        }
        QVERIFY2(lines > 1000, qPrintable(QString::number(lines)));
    }

    void readingsFollowTheArchdioceseAndTheCalendar() {
        struct Day {
            QDate date;
            QString antioch;
            QString greek; // where it differs
        };
        const auto read = [](const QDate &date, CalendarStyle style, Archdiocese archdiocese) {
            return ChurchDay::readingsInShort(Liturgical::dayInfo(date, style), style, archdiocese).replace(QChar(QChar::Nbsp), ' ');
        };
        // As the two archdioceses published them.
        const QVector<Day> days = {
            {{2026, 12, 22}, "Hebrews 9:8–23  ·  Mark 10:2–12", ""},
            {{2026, 12, 25}, "Galatians 4:4–7  ·  Matthew 2:1–12", ""},
            {{2026, 2, 23}, "Isaiah 1:1–20  ·  Genesis 1:1–13  ·  Proverbs 1:1–20", ""},
            {{2026, 4, 12}, "Acts 1:1–8  ·  John 1:1–17", ""},
            {{2026, 6, 14}, "Acts 11:19–30  ·  Matthew 4:18–23", "Romans 2:10–16  ·  Matthew 4:18–23"},
            {{2026, 11, 27}, "1 Timothy 4:4–8, 16  ·  Luke 19:12–28", "1 Timothy 4:4–8  ·  Luke 19:12–28"},
        };
        for (const Day &day : days) {
            QCOMPARE(read(day.date, CalendarStyle::RevisedJulian, Archdiocese::Antiochian), day.antioch);
            QCOMPARE(read(day.date, CalendarStyle::RevisedJulian, Archdiocese::Greek), day.greek.isEmpty() ? day.antioch : day.greek);
        }
        QCOMPARE(read({2027, 1, 7}, CalendarStyle::OldCalendar, Archdiocese::Antiochian), days.at(1).antioch);
        QVERIFY(read({2026, 12, 25}, CalendarStyle::OldCalendar, Archdiocese::Antiochian) != days.at(1).antioch);
        // The table ends there.
        QCOMPARE(read({1999, 12, 31}, CalendarStyle::RevisedJulian, Archdiocese::Greek), QString());
        QCOMPARE(read({2100, 1, 1}, CalendarStyle::RevisedJulian, Archdiocese::Greek), QString());
    }

    void everyDayHasAName() {
        const Speaking english;
        ChurchDay page(QDate(2026, 12, 22));
        // Whatever is kept, the page has a title, a fast and readings.
        for (const CalendarStyle style : {CalendarStyle::RevisedJulian, CalendarStyle::OldCalendar}) {
            for (const Archdiocese archdiocese : {Archdiocese::Antiochian, Archdiocese::Greek}) {
                page.setPractice(style, archdiocese);
                for (page.show("2027-12-31"); page.date() >= QDate(2024, 1, 1); page.step(-1)) {
                    const QVariantMap day = page.page();
                    const QString title = day["title"].toString();
                    QVERIFY2(!title.isEmpty() && !day["fast"].toString().isEmpty() && !day["readings"].toList().isEmpty(),
                             qPrintable(page.dateIso()));
                    QVERIFY2(!day["others"].toStringList().contains(title), qPrintable(page.dateIso() + ' ' + title));
                }
            }
        }

        const auto describe = [&](const QString &date) {
            page.show(date);
            const QVariantMap day = page.page();
            return QStringList{day["eyebrow"].toString().replace("  ·  ", " · "), day["title"].toString(), day["others"].toStringList().value(0)};
        };
        page.setPractice(CalendarStyle::RevisedJulian, Archdiocese::Antiochian);
        QCOMPARE(describe("2026-12-22"), QStringList({"Nativity Fast · Forefeast of the Nativity of Christ · Tone 4", "Anastasia the Great Martyr",
                                                      "Chrysogonos, Theodota, Evodias, & Eutychianus, the Martyrs"}));
        QCOMPARE(describe("2026-12-25").at(1), QStringLiteral("Nativity of Christ"));
        // Sundays go by their Gospel when nothing greater names them.
        QCOMPARE(describe("2026-10-04"), QStringList({"Tone 1", "2nd Sunday of Luke", "Hierotheus, Bishop of Athens"}));
        QCOMPARE(describe("2026-07-05").at(1), QStringLiteral("5th Sunday of Matthew"));
        QCOMPARE(describe("2025-09-28").at(1), QStringLiteral("1st Sunday of Luke"));
        // The fourth of Luke, which the Fathers of the Council take over.
        QCOMPARE(describe("2025-10-12"), QStringList({"Tone 1", "Sunday of the Fathers of the Seventh Council",
                                                      "Probus, Andronicus, & Tarachus, Martyrs of Tarsus"}));
        QCOMPARE(describe("2027-02-14").at(1), QStringLiteral("Sunday of the Canaanite Woman"));
        QCOMPARE(describe("2026-06-14"), QStringList({"Apostles' Fast · Tone 1", "Sunday of All Saints of Antioch and North America",
                                                      "Holy Prophet Elisseus (Elisha)"}));
        // Antioch's own bishop of Brooklyn, on the first Saturday of November.
        QCOMPARE(describe("2026-11-07").at(1), QStringLiteral("Raphael, Bishop of Brooklyn"));
        QVERIFY(describe("2026-11-14").at(1) != QStringLiteral("Raphael, Bishop of Brooklyn"));
        QCOMPARE(page.page()["churchDate"].toString(), QString());
        page.setPractice(CalendarStyle::RevisedJulian, Archdiocese::Greek);
        QCOMPARE(describe("2026-06-14").at(1), QStringLiteral("2nd Sunday of Matthew"));
        QVERIFY(describe("2026-11-07").at(1) != QStringLiteral("Raphael, Bishop of Brooklyn"));
        // On the Old Calendar the saints are those of its own date.
        page.setPractice(CalendarStyle::OldCalendar, Archdiocese::Antiochian);
        QCOMPARE(describe("2027-01-04"), QStringList({"Nativity Fast · Forefeast of the Nativity of Christ · Tone 6", "Anastasia the Great Martyr",
                                                      "Chrysogonos, Theodota, Evodias, & Eutychianus, the Martyrs"}));
        QCOMPARE(page.page()["churchDate"].toString(), QStringLiteral("December 22 on the Old Calendar"));
        // Beyond the table there is still the day, without its fast and readings.
        page.show("2101-12-25");
        QVERIFY(!page.page()["title"].toString().isEmpty() && page.page()["readings"].toList().isEmpty());
        QVERIFY(!page.page().contains("fast"));
    }

    // What the Fathers say on a day of the fast stands on its page, and whose words
    // they are is told on the journal's.
    void theDayHasItsReadingThroughTheFast() {
        const Speaking english;
        ChurchDay page(QDate(2026, 12, 23));
        const auto told = [&page](const QString &day, const QString &what) {
            page.show(day);
            return page.page()["throughTheFast"].toMap()[what].toString();
        };
        QCOMPARE(told("2026-12-23", "eyebrow"), QString("THROUGH THE FAST  ·  DAY 39 OF 40"));
        const Passage reading = ThroughTheFast::reading(Liturgical::dayInfo({2026, 12, 23})).value_or(Passage());
        QCOMPARE(told("2026-12-23", "from"), reading.from);
        QCOMPARE(told("2026-12-23", "reference"), reading.reference);
        QCOMPARE(told("2026-12-23", "link"), reading.link);
        // It is shown as HTML, and is not HTML itself.
        QTextDocument shown;
        shown.setHtml(told("2026-12-23", "text"));
        QCOMPARE(shown.toPlainText(), reading.text);
        QCOMPARE(told("2027-04-28", "eyebrow"), QString("THROUGH THE FAST")); // Great Wednesday
        page.show("2026-12-25");
        QVERIFY(!page.page().contains("throughTheFast"));

        page.setPractice(CalendarStyle::OldCalendar, Archdiocese::Antiochian);
        QCOMPARE(told("2026-12-23", "eyebrow"), QString("THROUGH THE FAST  ·  DAY 26 OF 40"));
        {
            const Speaking persian("fa");
            QVERIFY2(told("2026-12-23", "eyebrow").contains(QLocale().toString(26)), qPrintable(told("2026-12-23", "eyebrow")));
            QVERIFY(told("2026-12-23", "eyebrow").contains(QLocale().toString(40)));
            QVERIFY(QLocale().toString(26) != "26");
        }

        QTemporaryDir dir;
        Backend backend(dir.path(), QDate(2026, 12, 28));
        const auto read = [&backend](const QString &day) {
            backend.selectDate(day);
            return backend.fastReadingFrom();
        };
        const auto whose = [](const QDate &date) { return ThroughTheFast::reading(Liturgical::dayInfo(date)).value_or(Passage()).from; };
        QCOMPARE(read("2026-12-22"), whose({2026, 12, 22}));
        QCOMPARE(read("2026-12-25"), QString());
        backend.setCalendarStyle("julian");
        QCOMPARE(read("2026-12-25"), whose({2026, 12, 12}));
    }

    void theDaysPageHasADateOfItsOwn() {
        ChurchDay page(QDate(2026, 12, 22));
        QSignalSpy changes(&page, &ChurchDay::changed);
        QSignalSpy turned(&page, &ChurchDay::turned);
        QVERIFY(page.isToday() && page.canWrite());
        page.show("2026-12-22"); // where it is already
        page.show("tomorrow");
        QCOMPARE(changes.count(), 0);
        page.setPractice(CalendarStyle::OldCalendar, Archdiocese::Greek);
        QCOMPARE(changes.count(), 1);
        QCOMPARE(turned.count(), 0);
        page.step(1);
        QCOMPARE(turned.count(), 1);
        QCOMPARE(page.dateIso(), QStringLiteral("2026-12-23"));
        QVERIFY(!page.isToday() && !page.canWrite());
        // Midnight makes it today, and the next one leaves it where it is not
        // looking at today.
        page.setToday(QDate(2026, 12, 23));
        QVERIFY(page.isToday() && page.canWrite());
        QCOMPARE(turned.count(), 1);
        page.setToday(QDate(2026, 12, 24));
        QCOMPARE(page.dateIso(), QStringLiteral("2026-12-24"));
        QCOMPARE(turned.count(), 2);
        page.show("2026-04-12");
        page.setToday(QDate(2026, 12, 25));
        QCOMPARE(page.dateIso(), QStringLiteral("2026-04-12"));
        QVERIFY(page.canWrite());
        page.showToday();
        QCOMPARE(page.dateIso(), QStringLiteral("2026-12-25"));
        // Nor does it turn a page that is being written on.
        page.setHeld(true);
        page.setToday(QDate(2026, 12, 26));
        QCOMPARE(page.dateIso(), QStringLiteral("2026-12-25"));
        QVERIFY(!page.isToday() && page.canWrite());
        page.setHeld(false);
        QCOMPARE(page.dateIso(), QStringLiteral("2026-12-25"));
        page.showToday();
        page.setToday(QDate(2026, 12, 27));
        QCOMPARE(page.dateIso(), QStringLiteral("2026-12-27"));
    }

    void todayIsToldToOtherPrograms() {
        const Speaking english;
        const auto told = [](const QDate &date, CalendarStyle style = CalendarStyle::RevisedJulian,
                             Archdiocese archdiocese = Archdiocese::Antiochian) { return Today::json(date, style, archdiocese); };

        const QJsonObject tuesday = told({2026, 12, 22});
        QCOMPARE(tuesday["date"].toString(), QString("2026-12-22"));
        QCOMPARE(tuesday["season"].toString(), QString("Nativity Fast  ·  Forefeast of the Nativity of Christ  ·  Tone 4"));
        QCOMPARE(tuesday["title"].toString(), QString("Anastasia the Great Martyr"));
        QCOMPARE(tuesday["others"].toArray().at(0).toString(), QString("Chrysogonos, Theodota, Evodias, & Eutychianus, the Martyrs"));
        QCOMPARE(tuesday["feasts"], QJsonValue(QJsonArray()));
        QCOMPARE(tuesday["isFast"], QJsonValue(true));
        QCOMPARE(tuesday["fast"].toString(), QString("Strict fast"));
        QCOMPARE(tuesday["allowance"].toString(), QString("No meat, fish, dairy, eggs, wine, or oil."));
        QCOMPARE(tuesday["reason"].toString(), QString("Part of the Nativity Fast."));
        QCOMPARE(tuesday["readings"], QJsonValue(QJsonArray({"Hebrews 9:8–23", "Mark 10:2–12"})));
        QVERIFY(!tuesday.contains("churchDate"));

        // A feast names its day and is told apart from it, so that a bar can
        // leave out the saints of an ordinary one.
        const QJsonObject theophany = told({2027, 1, 6});
        QCOMPARE(theophany["feasts"], QJsonValue(QJsonArray({"Theophany of the Lord"})));
        QCOMPARE(theophany["title"].toString(), QString("Theophany of the Lord"));
        QVERIFY(!theophany["others"].toArray().contains("Theophany of the Lord"));
        QCOMPARE(theophany["isFast"], QJsonValue(false));
        QCOMPARE(theophany["fast"].toString(), QString("No fast")); // on a Wednesday
        QCOMPARE(theophany["allowance"], QJsonValue(""));
        QCOMPARE(theophany["reason"].toString(), QString("The feast of Theophany is never a fast."));
        // On an ordinary Tuesday nobody asks.
        QCOMPARE(told({2026, 7, 7})["isFast"], QJsonValue(false));
        for (const char *name : {"fast", "allowance", "reason"})
            QCOMPARE(told({2026, 7, 7})[name], QJsonValue(""));

        // As the user keeps it.
        QCOMPARE(told({2026, 5, 6})["fast"].toString(), QString("No fast"));
        QCOMPARE(told({2026, 5, 6}, CalendarStyle::RevisedJulian, Archdiocese::Greek)["fast"].toString(), QString("Fish allowed"));
        const QJsonObject old = told({2027, 1, 7}, CalendarStyle::OldCalendar);
        QCOMPARE(old["feasts"], QJsonValue(QJsonArray({"Nativity of Christ"})));
        QCOMPARE(old["churchDate"].toString(), QString("December 25 on the Old Calendar"));

        // Beyond the table's years it doesn't say whether there is a fast.
        const QJsonObject later = told({2101, 12, 25});
        QCOMPARE(later["feasts"], QJsonValue(QJsonArray({"Nativity of Christ"})));
        QVERIFY(!later.contains("isFast"));
        for (const char *name : {"fast", "allowance", "reason"})
            QCOMPARE(later[name], QJsonValue(""));
        QCOMPARE(later["readings"], QJsonValue(QJsonArray()));
    }

    void todayIsToldInATerminal() {
        const Speaking english;
        const auto told = [](const QDate &date, CalendarStyle style = CalendarStyle::RevisedJulian) {
            return Today::text(date, style, Archdiocese::Antiochian);
        };
        QCOMPARE(told({2026, 7, 7}), QString("Tuesday, July 7, 2026\n"
                                             "Tone 4\n"
                                             "\n"
                                             "Kyriake the Great Martyr\n"
                                             "Thomas the Righteous of Malea\n"
                                             "Akakios of Sinai\n"
                                             "Willibald, Bishop of Eichstatt\n"
                                             "\n"
                                             "No fast.\n"
                                             "Galatians 3:23–4:5  ·  Mark 5:24–34\n"));
        QVERIFY2(told({2026, 12, 22}).contains("\nStrict fast. No meat, fish, dairy, eggs, wine, or oil. Part of the Nativity Fast.\n"),
                 qPrintable(told({2026, 12, 22})));
        // A fast that isn't strict is told by what it allows.
        QVERIFY2(told({2026, 4, 9}).contains("\n\nWine is allowed, but no meat, fish, dairy, eggs, or oil. Part of Holy Week.\n"),
                 qPrintable(told({2026, 4, 9})));
        QVERIFY2(told({2026, 4, 12}).contains("\n\nNo fast. Bright Week has no fasts.\n"), qPrintable(told({2026, 4, 12})));
        QVERIFY2(told({2027, 1, 7}, CalendarStyle::OldCalendar).startsWith("Thursday, January 7, 2027\nDecember 25 on the Old Calendar\n"),
                 qPrintable(told({2027, 1, 7}, CalendarStyle::OldCalendar)));
        // What isn't known is left out, with no gap where it would stand.
        for (const QDate &date : {QDate(2101, 12, 25), QDate(2026, 12, 25), QDate(2027, 5, 2)}) {
            const QString day = told(date);
            QVERIFY2(!day.contains("\n\n\n") && day.endsWith('\n') && !day.endsWith("\n\n"), qPrintable(day));
            QCOMPARE(day.contains("ast."), date.year() < 2100);
        }
    }

    // Over ssh, in a script, and for the bar, which has no use for a window.
    void theProgramTellsTheDayWithoutADisplay() {
        QTemporaryDir home;
        const QString date = QDate::currentDate().toString(Qt::ISODate);
        const Printed today(home.path(), {"today", "--json"});
        QCOMPARE(today.exitCode, 0);
        QCOMPARE(today.errors, QString());
        QVERIFY2(today.json()["date"] == date || today.json()["date"] == QDate::currentDate().toString(Qt::ISODate), qPrintable(today.out));
        QCOMPARE(today.json()["settings"].toString(), home.path() + "/.local/share/nepsis/nepsis.json");
        const Printed feast(home.path(), {"--date", "2027-01-06", "today"});
        QCOMPARE(feast.exitCode, 0);
        QVERIFY2(feast.out.startsWith("Wednesday, January 6, 2027\n") && feast.out.contains("\nTheophany of the Lord\n"), qPrintable(feast.out));
        // And it leaves nothing behind.
        QCOMPARE(everythingIn(home.path()), QStringList());

        // As the settings have it. This Wednesday between Pascha and the
        // Ascension is a fast for the one archdiocese and not for the other.
        QVERIFY(QDir().mkpath(home.path() + "/greek"));
        QVERIFY(write(home.path() + "/greek/nepsis.json", R"({"archdiocese": "greek"})"));
        QCOMPARE(Printed(home.path(), {"today", "--json", "--date", "2026-05-06"}).json()["isFast"], QJsonValue(false));
        QCOMPARE(Printed(home.path(), {"today", "--json", "--date", "2026-05-06"}, home.path() + "/greek/entries").json()["isFast"],
                 QJsonValue(true));

        // With the desktop's dates, from right to left too, and in English where
        // there is no translation.
        QVERIFY(QDir().mkpath(home.path() + "/.config/omarchy") && QDir().mkpath(home.path() + "/journal"));
        QVERIFY(write(home.path() + "/.config/omarchy/language", "de\n"));
        QVERIFY(write(home.path() + "/journal/nepsis.json", R"({"calendarStyle": "julian", "archdiocese": "greek"})"));
        const Printed german(home.path(), {"today", "--json", "--date=2027-01-07"}, home.path() + "/journal/entries");
        QCOMPARE(german.json()["feasts"], QJsonValue(QJsonArray({"Nativity of Christ"})));
        QCOMPARE(german.json()["settings"].toString(), home.path() + "/journal/nepsis.json");
        const Printed dated(home.path(), {"today", "--date=2027-01-07"}, home.path() + "/journal/entries");
        QVERIFY2(dated.out.startsWith("Donnerstag, 7. Januar 2027\n"), qPrintable(dated.out));
        QCOMPARE(Printed(home.path(), {"today", "--json", "--date", "2027-01-07"}).json()["feasts"], QJsonValue(QJsonArray()));
        QVERIFY(write(home.path() + "/.config/omarchy/language", "ar\n"));
        const Printed arabic(home.path(), {"today"});
        QCOMPARE(arabic.exitCode, 0);
        QVERIFY(!arabic.out.isEmpty());

        for (const char *option : {"--version", "--help", "-h"}) {
            const Printed asked(home.path(), {option});
            QCOMPARE(asked.exitCode, 0);
            QVERIFY2(asked.out.contains("nepsis"), qPrintable(asked.out + asked.errors));
        }
        QVERIFY(Printed(home.path(), {"--help"}).out.contains("nepsis today"));
        QVERIFY(Printed(home.path(), {"today", "--help"}).out.contains("--json"));
    }

    void theProgramSaysWhatIsWrong() {
        QTemporaryDir home;
        const auto refuses = [&home](const QStringList &arguments, const QString &why) {
            const Printed asked(home.path(), arguments, home.path() + "/entries");
            if (asked.exitCode == 1 && asked.out.isEmpty() && asked.errors.contains(why) && asked.errors.count('\n') < 4)
                return true;
            qWarning().noquote() << arguments << asked.exitCode << asked.out << asked.errors;
            return false;
        };
        QVERIFY(refuses({"today", "--date", "Christmas"}, "Christmas"));
        QVERIFY(refuses({"today", "--date", "2027-02-30"}, "2027-02-30"));
        QVERIFY(refuses({"today", "--jason"}, "jason"));
        QVERIFY(refuses({"today", "tomorrow"}, "tomorrow"));
        QVERIFY(refuses({"tomorrow", "today"}, "tomorrow"));
        // The settings say whose calendar it is, and a guess could be another's.
        QVERIFY(write(home.path() + "/nepsis.json", "{\"calendarStyle\": "));
        QVERIFY(refuses({"today"}, home.path() + "/nepsis.json"));
        QVERIFY(refuses({"today", "--json"}, home.path() + "/nepsis.json"));
        QCOMPARE(everythingIn(home.path()), QStringList({"nepsis.json"}));
    }

    // Nothing that was written, and nobody's name, can come up on the bar.
    void todayKeepsWhatIsPrivate() {
        QTemporaryDir home;
        QVERIFY(QDir().mkpath(home.path() + "/entries"));
        QVERIFY(write(home.path() + "/entries/2026-12-06.md", "## Morning\n\n### Gratitude\nA quiet word\n\n## Through the Fast\nAnother word\n"));
        QVERIFY(write(home.path() + "/intercessions.md", "# Intercessions\n\n## For the Living\n- Nicholas \u2014 my brother [name day: 12-06]\n\n"
                                                         "## For the Departed\n- Wulfstan [reposed: 2025-12-06]\n"));
        QVERIFY(write(home.path() + "/confession-prep.md", "A hard word\n"));
        {
            Backend backend(home.path() + "/entries", QDate(2026, 12, 6));
            QVERIFY(backend.churchDay()->page()["remembered"].toStringList().join(' ').contains("Wulfstan"));
        }
        for (const QStringList &way : {QStringList{"today", "--date", "2026-12-06"}, QStringList{"today", "--json", "--date", "2026-12-06"}}) {
            const Printed told(home.path(), way, home.path() + "/entries");
            QCOMPARE(told.exitCode, 0);
            QVERIFY(told.out.contains("Nicholas the Wonderworker"));
            for (const char *word : {"brother", "Wulfstan", "word"})
                QVERIFY2(!told.out.contains(word), qPrintable(told.out));
        }
    }

    void theBarSaysWhatIsKeptAndEaten() {
        const Speaking english;
        const auto told = [](const QDate &date) { return Today::json(date, CalendarStyle::RevisedJulian, Archdiocese::Antiochian); };
        BarWidget widget;
        QVERIFY(widget.widget && widget.button());
        QCOMPARE(widget.widget->property("moduleName").toString(), QString("bailerino.nepsis"));
        QCOMPARE(widget.part("process")->property("command").toStringList(), QStringList({"nepsis", "today", "--json"}));
        // It asks as it appears, and until it knows says nothing.
        QVERIFY(widget.asks());
        QCOMPARE(widget.label() + widget.tooltip(), QString());
        QVERIFY(!widget.button()->property("dimmed").toBool());

        const QList<std::pair<QDate, QString>> days = {
            {{2026, 12, 22}, "Strict fast"},
            {{2026, 7, 7}, ""}, // an ordinary Tuesday
            {{2026, 12, 25}, "Nativity of Christ  ·  No fast"},
            {{2026, 11, 21}, "Entry of the Theotokos  ·  Fish allowed"},
            {{2026, 7, 6}, ""},
            {{2027, 1, 6}, "Theophany of the Lord  ·  No fast"},
            {{2027, 5, 2}, "Holy Pascha"},
            // Only the leading one of two, and no more of a long name than a bar
            // has room for.
            {{2026, 4, 14}, "Bright Tuesday  ·  No fast"},
            {{2026, 8, 29}, "Beheading of St. John the Baptist  ·  Wine and oil allowed"},
            {{2025, 10, 12}, "Sunday of the Fathers…"},
            {{2026, 2, 28}, "St. Theodore the Tyro…  ·  Wine and oil allowed"},
        };
        for (const auto &[date, words] : days) {
            widget.answer(told(date));
            QCOMPARE(widget.label(), words);
            QVERIFY(!widget.button()->property("dimmed").toBool());
        }

        // The rest comes up on hovering, in lines that fit a screen.
        widget.answer(told({2026, 12, 22}));
        QCOMPARE(widget.tooltip(), QString("Nativity Fast  ·  Forefeast of the Nativity of Christ  ·  Tone 4\n"
                                           "\n"
                                           "Anastasia the Great Martyr\n"
                                           "\n"
                                           "No meat, fish, dairy, eggs, wine, or oil.\n"
                                           "Part of the Nativity Fast.\n"
                                           "\n"
                                           "Hebrews 9:8–23\n"
                                           "Mark 10:2–12"));
        QStringList said;
        for (QDate date(2026, 1, 1); date.year() < 2028; date = date.addDays(1)) {
            widget.answer(told(date));
            for (const QString &line : widget.tooltip().split('\n')) {
                QVERIFY2(line.size() <= 72 && line == line.trimmed(), qPrintable(date.toString(Qt::ISODate) + ": " + line));
                said << line;
            }
            QVERIFY(!widget.tooltip().contains("\n\n\n") && !widget.tooltip().startsWith('\n') && !widget.tooltip().endsWith('\n'));
            QVERIFY2(widget.label().size() <= 60, qPrintable(widget.label()));
        }
        QVERIFY(said.contains("Matthew 26:1–20; John 13:3–17; Matthew 26:21–39; Luke 22:43–44;"));
        widget.answer(Today::json({2027, 1, 7}, CalendarStyle::OldCalendar, Archdiocese::Antiochian));
        QVERIFY2(widget.tooltip().startsWith("December 25 on the Old Calendar\n"), qPrintable(widget.tooltip()));

        // It opens the page this is from.
        QMetaObject::invokeMethod(widget.button(), "pressed", Q_ARG(int, Qt::LeftButton));
        QCOMPARE(widget.bar->property("ran").toStringList(), QStringList("nepsis --mode day"));
    }

    // Drawn, and not written: the character for it belongs to the emoji font,
    // which makes a purple sign of it.
    void theBarHasACrossOfItsOwnColor() {
        BarWidget widget;
        QCOMPARE(widget.button()->property("text").toString(), QString());
        auto *icon = widget.button()->property("iconComponent").value<QQmlComponent *>();
        QVERIFY(icon);
        const QScopedPointer<QObject> made(icon->create(qmlContext(widget.widget.data())));
        auto *cross = qobject_cast<QQuickItem *>(made.data());
        QVERIFY2(cross, qPrintable(icon->errorString()));
        widget.button()->setProperty("foreground", QColor("#abcdef"));
        QCOMPARE(cross->property("color").value<QColor>(), QColor("#abcdef"));

        QQuickWindow window;
        window.setColor(Qt::black);
        window.resize(cross->width() + 20, cross->height() + 20);
        cross->setParentItem(window.contentItem());
        cross->setPosition({10, 10});
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const QImage picture = window.grabWindow();
        const auto drawn = [&](qreal x, qreal y) {
            const QColor color = picture.pixelColor(((QPointF(x * cross->width(), y * cross->height()) + QPointF(10, 10))
                                                     * picture.devicePixelRatio()).toPoint());
            return color.blue() > 120;
        };
        // The upright and its three bars, the lowest one higher on the left.
        for (const double y : {0.03, 0.5, 0.97})
            QVERIFY(drawn(0.5, y) && !drawn(0.2, y) && !drawn(0.8, y));
        QVERIFY(drawn(0.3, 0.147) && drawn(0.7, 0.147) && !drawn(0.05, 0.147));
        QVERIFY(drawn(0.05, 0.382) && drawn(0.95, 0.382));
        QVERIFY(drawn(0.25, 0.71) && drawn(0.75, 0.82) && !drawn(0.25, 0.85) && !drawn(0.75, 0.68));
        cross->setParentItem(nullptr);
    }

    void theBarHasRoomForTheCrossAlone() {
        const Speaking english;
        const QJsonObject feast = Today::json({2026, 11, 21}, CalendarStyle::RevisedJulian, Archdiocese::Antiochian);
        BarWidget upright({}, true);
        BarWidget wordless({{"words", false}});
        BarWidget typed({{"words", "false"}}); // as `omarchy bar set` keeps it without --json
        BarWidget wordy({{"words", true}});
        for (BarWidget *widget : {&upright, &wordless, &typed, &wordy}) {
            widget->answer(feast);
            QCOMPARE(widget->label().isEmpty(), widget != &wordy);
            QVERIFY(widget->tooltip().contains("Entry of the Theotokos\n"));
        }
    }

    // Midnight passes unnoticed while the computer sleeps, since a timer sleeps
    // with it. Nothing asks again and again whether it has.
    void theBarKeepsUpWithTheDay() {
        const QJsonObject today = {{"date", QDate::currentDate().toString(Qt::ISODate)}, {"title", "Today"}, {"settings", "/home/me/nepsis.json"}};
        const QJsonObject yesterday = {{"date", QDate::currentDate().addDays(-1).toString(Qt::ISODate)}, {"title", "Yesterday"}};
        BarWidget widget;
        QObject *midnight = widget.part("midnight");
        QVERIFY(midnight && midnight->property("running").toBool() && !midnight->property("repeat").toBool());
        const qint64 left = QDateTime::currentDateTime().msecsTo(QDate::currentDate().addDays(1).startOfDay());
        QVERIFY2(qAbs(midnight->property("interval").toLongLong() - qMax<qint64>(left, 60000)) < 5000, qPrintable(QString::number(left)));
        // A timer that strikes a moment early isn't set for that moment again
        // and again, and a day of one digit is written with two.
        QQmlComponent file(&widget.engine);
        file.setData("import QtQml\n"
                     "import \"Day.js\" as Day\n"
                     "QtObject {\n"
                     "    property int left: Day.untilMidnight(new Date(2026, 6, 7, 23, 59, 59, 900))\n"
                     "    property bool found: Day.isFor({date: \"2026-07-07\"}, new Date(2026, 6, 7))\n"
                     "}\n", QUrl::fromLocalFile(QFINDTESTDATA("../share/omarchy-plugin/BarWidget.qml")));
        const QScopedPointer<QObject> days(file.create());
        QVERIFY2(days, qPrintable(file.errorString()));
        QCOMPARE(days->property("left").toInt(), 60000);
        QVERIFY(days->property("found").toBool());

        const auto unlock = [&widget] {
            widget.bar->setProperty("sessionLocked", true);
            if (widget.asks())
                return false; // it has time until someone looks
            widget.bar->setProperty("sessionLocked", false);
            return widget.asks();
        };
        const auto hover = [&widget] {
            widget.hover(true);
            const bool asks = widget.asks();
            widget.hover(false);
            return asks;
        };
        const auto strikes = [&widget, midnight] {
            QMetaObject::invokeMethod(midnight, "triggered");
            return widget.asks() && midnight->property("running").toBool();
        };
        for (const std::function<bool()> &event : {std::function<bool()>(unlock), std::function<bool()>(hover), std::function<bool()>(strikes)}) {
            widget.answer(today);
            QVERIFY(!event());
            widget.answer(yesterday);
            QVERIFY(event());
        }
        // What is under the pointer is changed under it, and nothing comes up
        // when no one is there to look.
        widget.answer(yesterday);
        QCOMPARE(widget.bar->property("tooltip").toString(), QString());
        widget.hover(true);
        widget.answer(today);
        QCOMPARE(widget.bar->property("tooltip").toString(), widget.tooltip());
        QVERIFY(widget.tooltip().contains("Today"));
        widget.hover(false);

        // Another calendar, archdiocese or language is another day.
        QObject *settings = widget.part("file");
        QCOMPARE(settings->property("path").toString(), QString("/home/me/nepsis.json"));
        QVERIFY(settings->property("watchChanges").toBool() && !settings->property("preload").toBool());
        const int watched = settings->property("watched").toInt();
        QMetaObject::invokeMethod(settings, "fileChanged");
        QVERIFY(widget.asks());
        QVERIFY(settings->property("watched").toInt() > watched); // the file is another one now
        widget.answer(today);
        QVERIFY(!widget.asks());
        auto *i18n = widget.engine.singletonInstance<QObject *>("qs.Commons", "I18n");
        QVERIFY(i18n);
        i18n->setProperty("language", "de");
        QVERIFY(widget.asks());
    }

    void theBarSaysWhenItCannotTell() {
        const Speaking english;
        const QJsonObject day = Today::json(QDate::currentDate(), CalendarStyle::RevisedJulian, Archdiocese::Antiochian);
        BarWidget widget;
        const auto cannot = [&widget] {
            return widget.label().isEmpty() && widget.tooltip() == "unknown" && widget.button()->property("dimmed").toBool();
        };
        // Neither a program that isn't there, nor one that fails, nor another
        // than ours, whatever it prints. Each leaves nothing of the day before.
        const auto isMissing = [&widget] { return QMetaObject::invokeMethod(widget.part("process"), "neverBegan"); };
        QVERIFY(isMissing() && cannot());
        widget.answer(day);
        QVERIFY(!cannot());
        QVERIFY(isMissing() && cannot());
        const QList<std::pair<QByteArray, int>> answers = {
            {QJsonDocument(day).toJson(), 1}, {"", 0}, {"nepsis: no", 0}, {"[]", 0}, {"null", 0}, {"{\"title\": \"A day\"}", 0}, {"{\"date\": 5}", 0},
        };
        for (const auto &[printed, exitCode] : answers) {
            QVERIFY(widget.hover(true)); // it tries again when someone looks
            QVERIFY(widget.hover(false));
            QVERIFY(widget.asks());
            widget.answer(day);
            QVERIFY(!cannot());
            widget.answer(printed, exitCode);
            QVERIFY2(cannot(), printed.constData());
        }
        // What is missing or of another kind is left out.
        widget.answer("{\"date\": \"2026-12-25\", \"feasts\": \"Nativity\", \"fast\": 3, \"readings\": [4, \"Mark 1:1\"], \"title\": null}");
        QCOMPARE(widget.label(), QString());
        QCOMPARE(widget.tooltip(), QString("Mark 1:1"));
    }

    void theBarWidgetIsWhole() {
        const QString folder = QFileInfo(QFINDTESTDATA("../share/omarchy-plugin/manifest.json")).absolutePath();
        const QJsonObject manifest = readCatalog(folder + "/manifest.json");
        QCOMPARE(manifest["id"].toString(), QString("bailerino.nepsis"));
        QVERIFY(QFileInfo::exists(folder + '/' + manifest["entryPoints"]["barWidget"].toString()));
        // It asks for a command that came with this version of the program.
        QCOMPARE(Printed(QDir::tempPath(), {"--version"}).out.trimmed(), "nepsis " + manifest["version"].toString());

        const QJsonObject english = readCatalog(folder + "/i18n/en.json");
        const QString code = QString::fromUtf8(read(folder + "/BarWidget.qml"));
        QStringList used;
        for (auto it = QRegularExpression("strings\\.t\\(\"([^\"]+)\"\\)").globalMatch(code); it.hasNext();)
            used << it.next().captured(1);
        used.sort();
        QCOMPARE(used, english.keys());
    }

    void pomyanikRoundTripAndMutations() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        Backend backend(dir.path(), today);

        backend.intercessions()->add(QStringLiteral("living"), QStringLiteral("Maria"), QStringLiteral("peace and joy"));
        backend.intercessions()->add(QStringLiteral("in_need"), QStringLiteral("David"), QStringLiteral("healing"));
        backend.intercessions()->add(QStringLiteral("departed"), QStringLiteral("Nicholas"), QString());
        QCOMPARE(backend.intercessions()->living().size(), 1);
        QCOMPARE(backend.intercessions()->inNeed().size(), 1);
        QCOMPARE(backend.intercessions()->departed().size(), 1);
        QCOMPARE(read(dir.path() + "/intercessions.md"),
                 QByteArray("# Intercessions\n\n## For the Living\n- Maria \u2014 peace and joy\n\n"
                            "## For Those in Need\n- David \u2014 healing\n\n## For the Departed\n- Nicholas\n"));

        backend.intercessions()->move(keyOf(*backend.intercessions(), "in_need", 0), QStringLiteral("living"));
        QCOMPARE(backend.intercessions()->living().size(), 2);
        QCOMPARE(backend.intercessions()->inNeed().size(), 0);

        // Reload in a fresh Backend to confirm commemorations.md persisted cleanly.
        Backend reloaded(dir.path(), today);
        QCOMPARE(reloaded.intercessions()->living().size(), 2);
        QCOMPARE(reloaded.intercessions()->departed().first().toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("Nicholas"));

        reloaded.intercessions()->remove(keyOf(*reloaded.intercessions(), "living", 0));
        QCOMPARE(reloaded.intercessions()->living().size(), 1);
    }

    void intercessionsMigratesLegacyCommemorationsFile() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        QVERIFY(write(dir.path() + "/commemorations.md",
                      "# Commemorations (Pomyanik)\n\n## For the Living\n- Sophia — peace\n"));

        Backend backend(dir.path(), today);
        QCOMPARE(backend.intercessions()->living().size(), 1);
        QCOMPARE(backend.intercessions()->living().first().toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("Sophia"));

        backend.intercessions()->add(QStringLiteral("departed"), QStringLiteral("Peter"), QString());
        QVERIFY(QFileInfo::exists(dir.path() + "/intercessions.md"));
        Backend reloaded(dir.path(), today);
        QCOMPARE(reloaded.intercessions()->living().size(), 1);
        QCOMPARE(reloaded.intercessions()->departed().size(), 1);
    }

    void aNamesDayIsReadFromItsLine_data() {
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("note");
        QTest::addColumn<QString>("nameDay");
        QTest::addColumn<QDate>("reposed");
        const auto row = [](const char *what, const char *line, const char *name, const char *note, const char *nameDay, const QDate &reposed) {
            QTest::newRow(what) << QString(line) << QString(name) << QString(note) << QString(nameDay) << reposed;
        };
        row("name day", "Nicholas — my brother [name day: 12-06]", "Nicholas", "my brother", "12-06", {});
        row("repose", "Maria [reposed: 2026-11-14]", "Maria", "", "", QDate(2026, 11, 14));
        row("both", "Anna [name day: 07-25] — grandmother [reposed: 1987-02-03]", "Anna", "grandmother", "07-25", QDate(1987, 2, 3));
        row("moveable", "Lazarus [name day: Lazarus Saturday]", "Lazarus", "", "Lazarus Saturday", {});
        row("typed loosely", "Nicholas [ Name Day :12-6 ] - my brother", "Nicholas", "my brother", "12-06", {});
        row("at the start", "[name day: 12-06] Nicholas", "Nicholas", "", "12-06", {});
        row("leap day", "Cassian [name day: 02-29]", "Cassian", "", "02-29", {});
        // What isn't understood is the user's, and stays in sight.
        row("not a day", "Nicholas [name day: 13-06]", "Nicholas [name day: 13-06]", "", "", {});
        row("in words", "Nicholas — my brother [name day: in December]", "Nicholas", "my brother [name day: in December]", "", {});
        row("not a date", "Maria [reposed: 2026-02-30]", "Maria [reposed: 2026-02-30]", "", "", {});
        row("another mark", "Maria [baptized: 2020-04-19] [name day: 08-15]", "Maria [baptized: 2020-04-19]", "", "08-15", {});
        row("a second one", "Maria [name day: 08-15] [name day: 11-21]", "Maria [name day: 11-21]", "", "08-15", {});
        row("a second repose", "Maria [reposed: 2026-11-14] [reposed: 2025-01-02]", "Maria [reposed: 2025-01-02]", "", "", QDate(2026, 11, 14));
    }

    void aNamesDayIsReadFromItsLine() {
        QFETCH(QString, line);
        const CommemorationEntry entry = CommemorationEntry::fromText(line);
        QTEST(entry.name, "name");
        QTEST(entry.note, "note");
        QTEST(entry.nameDay.text(), "nameDay");
        QTEST(entry.reposed, "reposed");
        // Nothing to change changes nothing, however it was typed.
        QCOMPARE(entry.writtenInto(line), line);
    }

    void aChangedNameChangesOnlyItself() {
        const QString line = QStringLiteral("Anna  - grandmother [ Name day:7-25 ]  [baptized: 1931-04-12] (Aleppo)");
        CommemorationEntry anna = CommemorationEntry::fromText(line);
        QCOMPARE(anna.name, QStringLiteral("Anna"));
        QCOMPARE(anna.note, QStringLiteral("grandmother  [baptized: 1931-04-12] (Aleppo)"));

        anna.nameDay = NameDay(12, 9);
        QCOMPARE(anna.writtenInto(line), QStringLiteral("Anna  - grandmother [ Name day:12-09 ]  [baptized: 1931-04-12] (Aleppo)"));
        anna.nameDay = {};
        QCOMPARE(anna.writtenInto(line), QStringLiteral("Anna  - grandmother  [baptized: 1931-04-12] (Aleppo)"));
        anna.nameDay = NameDay(7, 25);
        anna.reposed = QDate(2026, 11, 14);
        QCOMPARE(anna.writtenInto(line), line + QStringLiteral(" [reposed: 2026-11-14]"));

        CommemorationEntry nicholas = CommemorationEntry::fromText(QStringLiteral("[name day: 12-06] Nicholas"));
        nicholas.nameDay = {};
        QCOMPARE(nicholas.writtenInto(QStringLiteral("[name day: 12-06] Nicholas")), QStringLiteral("Nicholas"));

        // New words take the place of the old ones, and the marks stay after them.
        CommemorationEntry both = CommemorationEntry::fromText(QStringLiteral("Anna [name day: 07-25] — aunt [reposed: 1987-02-03]"));
        both.name = QStringLiteral("  Hanna ");
        QCOMPARE(both.writtenInto(QStringLiteral("Anna [name day: 07-25] — aunt [reposed: 1987-02-03]")),
                 QStringLiteral("Hanna — aunt [name day: 07-25] [reposed: 1987-02-03]"));
        both.note.clear();
        both.reposed = {};
        QCOMPARE(both.writtenInto(QStringLiteral("Anna [name day: 07-25] — aunt [reposed: 1987-02-03]")),
                 QStringLiteral("Hanna [name day: 07-25]"));
    }

    void oneNameIsChangedAndTheRestOfTheFileIsNot() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        const QByteArray before("# Our family\r\n\r\n## The living\r\n* Nicholas \u2014 my brother\r\n    - his new job\r\n"
                                "  - Anna\r\n- Nicholas \u2014 my brother\r\n\r\n## Reposed\r\n- Peter [reposed: long ago]\r\n");
        QVERIFY(write(path, before));
        const PomyanikStore store(path);
        const auto change = [&](const QString &list, int index, const std::function<void(CommemorationEntry &)> &edit) {
            const PomyanikData data = store.load();
            CommemorationEntry entry = (list == "living" ? data.living : data.departed).at(index);
            const CommemorationEntry was = entry;
            edit(entry);
            return store.change(list, index, was, entry);
        };
        // The second of two that read alike, and one under another's line.
        QVERIFY(change("living", 1, [](CommemorationEntry &entry) { entry.nameDay = NameDay(12, 6); }));
        QCOMPARE(read(path), QByteArray(before).replace("brother\r\n\r\n", "brother [name day: 12-06]\r\n\r\n"));
        QVERIFY(change("living", 1, [](CommemorationEntry &entry) { entry.nameDay = {}; }));
        QCOMPARE(read(path), before);
        QVERIFY(change("departed", 0, [](CommemorationEntry &entry) { entry.name = "Peter"; entry.reposed = QDate(1987, 2, 3); }));
        QCOMPARE(read(path), QByteArray(before).replace("[reposed: long ago]", "[reposed: 1987-02-03]"));
        // What was meanwhile taken out by hand is not put back, nor taken elsewhere.
        QVERIFY(!store.change("living", 0, {"Sophia", {}, {}, {}}, {"Sophia", "aunt", {}, {}}));
        QVERIFY(!store.move("living", 0, {"Sophia", {}, {}, {}}, "departed"));
        QCOMPARE(read(path), QByteArray(before).replace("[reposed: long ago]", "[reposed: 1987-02-03]"));
        // What was moved up or down is found where it is now, and its bullet isn't its name.
        QVERIFY(write(path, "## The living\n- -\n- Anna\n"));
        QVERIFY(store.change("living", 0, {"Anna", {}, {}, {}}, {"Hanna", {}, {}, {}}));
        QVERIFY(store.change("living", 0, {"-", {}, {}, {}}, {"Basil", {}, {}, {}}));
        QCOMPARE(read(path), QByteArray("## The living\n- Basil\n- Hanna\n"));
        BulletFile file(QStringLiteral("- Anna\n"));
        file.rewrite(0, QStringLiteral("Hanna"));
        QCOMPARE(file.bullets().first().text, QStringLiteral("Hanna"));
        // Nothing to change is no reason to write.
        QVERIFY(write(path, before));
        QVERIFY(QFile::setPermissions(path, QFile::ReadOwner));
        QVERIFY(QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::ExeOwner));
        const bool same = change("living", 0, [](CommemorationEntry &) {});
        QVERIFY(QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(same);
    }

    void aNameDayComesRoundEveryYear_data() {
        QTest::addColumn<QString>("day");
        QTest::addColumn<bool>("old");
        QTest::addColumn<QDate>("from");
        QTest::addColumn<QDate>("next");
        const auto row = [](const char *what, const char *day, bool old, const QDate &from, const QDate &next) {
            QTest::newRow(what) << QString(day) << old << from << next;
        };
        row("the day itself", "12-06", false, {2026, 12, 6}, {2026, 12, 6});
        row("the day after", "12-06", false, {2026, 12, 7}, {2027, 12, 6});
        row("over the new year", "01-07", false, {2026, 12, 31}, {2027, 1, 7});
        row("Old Calendar", "12-06", true, {2026, 12, 7}, {2026, 12, 19});
        row("Old Calendar, last year's December", "12-25", true, {2027, 1, 1}, {2027, 1, 7});
        row("leap day", "02-29", false, {2027, 12, 1}, {2028, 2, 29});
        row("leap day in another year", "02-29", false, {2026, 12, 1}, {2027, 2, 28});
        row("leap day, Old Calendar", "02-29", true, {2027, 12, 1}, {2028, 3, 13});
        // Pascha is April 12 in 2026 and May 2 in 2027.
        row("before Pascha", "Lazarus Saturday", false, {2026, 4, 5}, {2027, 4, 24});
        row("Palm Sunday", "Palm Sunday", false, {2027, 1, 1}, {2027, 4, 25});
        row("Pascha", "Holy Pascha", false, {2027, 1, 1}, {2027, 5, 2});
        row("Bright Tuesday", "Bright Tuesday", false, {2027, 1, 1}, {2027, 5, 4});
        row("Bright Friday", "Bright Friday", false, {2027, 1, 1}, {2027, 5, 7});
        row("Thomas Sunday", "Thomas Sunday", false, {2027, 1, 1}, {2027, 5, 9});
        row("Myrrhbearers", "Sunday of the Myrrhbearers", false, {2027, 1, 1}, {2027, 5, 16});
        row("Samaritan Woman", "Sunday of the Samaritan Woman", false, {2027, 1, 1}, {2027, 5, 30});
        row("All Saints", "Sunday of All Saints", false, {2027, 1, 1}, {2027, 6, 27});
        row("in Lent", "First Saturday of Lent", false, {2026, 12, 23}, {2027, 3, 20});
        row("a Sunday in December", "Sunday of the Forefathers", false, {2026, 12, 13}, {2026, 12, 13});
        row("a Sunday in December, the next", "Sunday of the Forefathers", false, {2026, 12, 14}, {2027, 12, 12});
        row("a Sunday in December, Old Calendar", "Sunday of the Forefathers", true, {2026, 12, 14}, {2026, 12, 27});
        row("a Sunday in December, when the tenth is one", "Sunday of the Forefathers", false, {2028, 1, 1}, {2028, 12, 17});
        row("before the Nativity, when the seventeenth is one", "Sunday before the Nativity", false, {2028, 1, 1}, {2028, 12, 24});
        row("before the Nativity", "Sunday before the Nativity", false, {2027, 1, 1}, {2027, 12, 19});
        row("a Saturday in November", "First Saturday of November", false, {2026, 11, 1}, {2026, 11, 7});
        row("a Saturday in November, the first", "First Saturday of November", false, {2025, 10, 1}, {2025, 11, 1});
        row("a year without that Sunday", "Sunday after the Nativity", false, {2022, 12, 20}, {2022, 12, 26});
        // St. George is not kept in Lent, nor St. Mark in Holy Week.
        row("George after Pascha", "04-23", false, {2026, 4, 1}, {2026, 4, 23});
        row("George in Lent", "04-23", false, {2026, 12, 23}, {2027, 5, 3});
        row("George on Pascha", "04-23", false, {2006, 4, 1}, {2006, 4, 24});
        row("George, Old Calendar", "04-23", true, {2026, 12, 23}, {2027, 5, 6});
        row("Mark after Pascha", "04-25", false, {2026, 4, 1}, {2026, 4, 25});
        row("Mark on Palm Sunday", "04-25", false, {2026, 12, 23}, {2027, 5, 4});
        row("Mark on Bright Monday", "04-25", false, {2011, 4, 1}, {2011, 4, 26});
        row("Mark on Lazarus Saturday", "04-25", false, {2043, 1, 1}, {2043, 5, 5});
        row("Mark in Lent", "04-25", false, {2024, 1, 1}, {2024, 4, 25});
    }
    void aNameDayComesRoundEveryYear() {
        QFETCH(QString, day);
        QFETCH(bool, old);
        QFETCH(QDate, from);
        QTEST(NameDay::fromText(day).next(from, old ? CalendarStyle::OldCalendar : CalendarStyle::RevisedJulian), "next");
    }

    void aNameDayIsToldInWords() {
        const QString nobody = QStringLiteral("Zebulon");
        {
            const Speaking english;
            QCOMPARE(NameDay(12, 6).inWords(), QStringLiteral("December 6"));
            QCOMPARE(NameDay::fromText(" lazarus  saturday").inWords(), QStringLiteral("Lazarus Saturday"));
            QCOMPARE(NameDay().inWords(), QString());
            // Whose day it is: a saint of the name, however it is spelled, or else the feast.
            QCOMPARE(NameDay(12, 6).whose("Uncle Klaus"), QStringLiteral("Nicholas the Wonderworker, Archbishop of Myra"));
            QCOMPARE(NameDay(6, 27).whose("Lukas"), QStringLiteral("Luke the Hermit"));
            QCOMPARE(NameDay(1, 19).whose("Makários"), QStringLiteral("Macarius the Great of Egypt"));
            QCOMPARE(NameDay(9, 23).whose("Ivan"), QStringLiteral("The Conception of St. John the Baptist"));
            QCOMPARE(NameDay(1, 6).whose("Fani"), QStringLiteral("Theophany of the Lord"));
            QCOMPARE(NameDay(9, 14).whose("Stavros"), QStringLiteral("Exaltation of the Holy Cross"));
            // Nobody of that name is remembered then, neither the mother of a St. Basil
            // nor a bishop: it tells the day, by its feast and its first saint.
            QCOMPARE(NameDay(5, 30).whose("Basil"), Liturgical::saintsOn(5, 30).first());
            QVERIFY(Liturgical::saintsOn(5, 30).join(' ').contains("Basil") && !Liturgical::saintsOn(5, 30).first().contains("Basil"));
            const QString newYear = QStringLiteral("Circumcision of the Lord \u00b7 Basil the Great, Archbishop of Caesarea in Cappadocia");
            QCOMPARE(NameDay(1, 1).whose("The Bishop"), newYear);
            QCOMPARE(NameDay(1, 1).whose(nobody), newYear);
            QCOMPARE(NameDay(1, 1).whose("Vasili"), QStringLiteral("Basil the Great, Archbishop of Caesarea in Cappadocia"));
            QCOMPARE(NameDay(12, 6).whose(nobody), QStringLiteral("Nicholas the Wonderworker, Archbishop of Myra"));
            QCOMPARE(NameDay::fromText("First Saturday of Lent").whose(nobody), QStringLiteral("St. Theodore the Tyro and the Miracle of the Kollyva"));
            QCOMPARE(NameDay::fromText("Lazarus Saturday").whose(nobody), QString());
        }
        const Speaking german("de");
        QCOMPARE(NameDay(12, 6).inWords(), QStringLiteral("6. Dezember"));
        QCOMPARE(NameDay::fromText("Lazarus Saturday").inWords(), QStringLiteral("Zz Lazarus Saturday"));
        QCOMPARE(NameDay(1, 6).whose("Fani"), QStringLiteral("Zz Theophany of the Lord"));
        // The file is the same in every language.
        QCOMPARE(NameDay::fromText("Lazarus Saturday").text(), QStringLiteral("Lazarus Saturday"));
    }

    void theDepartedAreRememberedOnTheirDays() {
        const Speaking english;
        const auto coming = [](const QDate &reposed, const QDate &from) {
            QStringList days;
            for (const Remembrance::Memorial &memorial : Remembrance::memorials(reposed, from))
                days << memorial.inWords() + ' ' + memorial.date.toString(Qt::ISODate);
            return days;
        };
        // The day of death is the first of the forty.
        const QDate day(2026, 11, 14);
        const QStringList all = {"3rd day 2026-11-16", "9th day 2026-11-22", "40th day 2026-12-23", "1 year 2027-11-14"};
        QCOMPARE(coming(day, day), all);
        QCOMPARE(coming(day, {2026, 1, 1}), all);
        QCOMPARE(coming(day, {2026, 12, 23}), all.mid(2));
        QCOMPARE(coming(day, {2026, 12, 24}), all.mid(3));
        QCOMPARE(coming(day, {2027, 11, 14}), all.mid(3));
        QCOMPARE(coming(day, {2027, 11, 15}), QStringList{"2 years 2028-11-14"});
        QCOMPARE(coming(day, {2057, 1, 1}), QStringList{"31 years 2057-11-14"});
        QCOMPARE(coming({2024, 2, 29}, {2025, 1, 1}), QStringList{"1 year 2025-02-28"});
        QCOMPARE(coming({2024, 2, 29}, {2028, 1, 1}), QStringList{"4 years 2028-02-29"});
        QCOMPARE(coming({}, day), QStringList());
    }

    void allTheDepartedAreRememberedOnTheirSaturdays() {
        const auto saturdays = [](Archdiocese archdiocese) {
            QStringList days;
            for (QDate day(2027, 1, 1); (day = Remembrance::nextSaturdayOfSouls(day, archdiocese)).year() == 2027; day = day.addDays(1))
                days << day.toString("MM-dd");
            return days;
        };
        QCOMPARE(saturdays(Archdiocese::Antiochian), (QStringList{"03-06", "06-19"}));
        QCOMPARE(saturdays(Archdiocese::Greek), (QStringList{"03-06", "03-13", "03-20", "06-19"}));
        QCOMPARE(Remembrance::nextSaturdayOfSouls({2027, 6, 20}, Archdiocese::Antiochian), QDate(2028, 2, 19));

        // The days of 2027 on which no memorial service is held, outside the feasts of fixed date.
        const auto without = [](Archdiocese archdiocese, CalendarStyle style, const QDate &from, const QDate &to) {
            QStringList days;
            for (QDate day = from; day <= to; day = day.addDays(1)) {
                if (!Remembrance::hasMemorialServices(Liturgical::dayInfo(day, style), archdiocese))
                    days << day.toString("MM-dd");
            }
            return days.join(' ');
        };
        const CalendarStyle current = CalendarStyle::RevisedJulian;
        const QDate from(2027, 4, 1), to(2027, 7, 31);
        QCOMPARE(without(Archdiocese::Antiochian, current, from, to), QStringLiteral("04-25 05-02 05-03 05-04 05-05 05-06 05-07 05-08 05-09 06-10 06-20"));
        QCOMPARE(without(Archdiocese::Greek, current, from, to),
                 QStringLiteral("04-24 04-25 04-26 04-27 04-28 04-29 04-30 05-01 05-02 05-03 05-04 05-05 05-06 05-07 05-08 05-09 06-10 06-20"));
        QCOMPARE(without(Archdiocese::Antiochian, current, {2027, 8, 1}, {2028, 1, 31}), QStringLiteral("08-06 08-15 09-08 09-14 11-21 12-25 01-01 01-06"));
        QCOMPARE(without(Archdiocese::Antiochian, CalendarStyle::OldCalendar, {2027, 1, 1}, {2027, 1, 31}), QStringLiteral("01-07 01-14 01-19"));
    }

    void aNameSuggestsItsDays() {
        const Speaking english;
        const auto days = [](const QString &name) {
            QStringList days;
            for (const Remembrance::Suggestion &suggestion : Remembrance::nameDays(name))
                days << suggestion.day.text() + ' ' + suggestion.whose;
            return days;
        };
        QCOMPARE(days("Nicholas").value(0), QStringLiteral("12-06 Nicholas the Wonderworker, Archbishop of Myra"));
        QCOMPARE(days("George").value(0), QStringLiteral("04-23 George the Great Martyr and Triumphant"));
        QCOMPARE(days("Theodore").value(0), QStringLiteral("First Saturday of Lent St. Theodore the Tyro and the Miracle of the Kollyva"));
        // Titles and what isn't a name are passed over, and so are accents and small letters.
        QCOMPARE(days("Fr. Nicholas"), days("Nicholas"));
        QCOMPARE(days("nicholás"), days("Nicholas"));
        QCOMPARE(days("Nicholas (Dad)"), days("Nicholas"));
        // However it is spelled, as long as it sounds the same.
        QCOMPARE(days("Nikollas"), days("Nicholas"));
        QCOMPARE(days("Atanasios"), days("Athanasios"));
        // Two that sound alike and aren't the same name.
        QCOMPARE(days("Joan").value(0), QStringLiteral("06-27 Joanna the Myrrhbearer"));
        QCOMPARE(days("Ioan").value(0).left(5), QStringLiteral("01-07"));
        QCOMPARE(days("Nicky").value(0).left(5), QStringLiteral("12-06"));
        QCOMPARE(days("Niki").value(0).left(5), QStringLiteral("04-16"));
        // The usual day isn't always the first of the year.
        QCOMPARE(days("Makarios").value(0), QStringLiteral("01-19 Macarius the Great of Egypt"));
        // One the table doesn't have is looked for in the calendar, by its sound.
        QCOMPARE(days("Athenodoros").value(0), QStringLiteral("11-07 Martyr Athenodorus"));
        QVERIFY(!days("Georgia").join('\n').contains("Nina"));
        QCOMPARE(days("Nicandrus").value(0), QStringLiteral("01-29 Ignatius and Nicandrus of Sinai"));
        QVERIFY(days("Titus").contains("05-15 Placing of the Honorable Head of the Apostle Titus"));
        QVERIFY(days("Philemon").contains("02-19 The Holy Apostles of the Seventy Philemon, Apphia, Archippus, and Onesimus"));
        QCOMPARE(days("John").mid(0, 3), (QStringList{"01-07 Synaxis of John the Holy Glorious Prophet, Baptist, & Forerunner",
                                                      "06-24 Nativity of the Forerunner John the Baptist",
                                                      "05-08 Synaxis of the Holy Powder (or manna) which emitted from the tomb of Saint John the Theologian"}));
        // Of two on one day, the one who is called just so.
        QCOMPARE(days("Anna").value(0), QStringLiteral("12-09 The Conception by St. Anna of the Most Holy Theotokos"));
        QCOMPARE(days("Hannah").value(0), QStringLiteral("12-09 Hannah the Righteous, mother of Samuel the Prophet"));
        // The first name comes first.
        QCOMPARE(days("Luke George").value(0).left(5), QStringLiteral("10-18"));
        QVERIFY(days("Luke George").join('\n').contains("04-23"));
        for (const char *name : {"John", "Theodore", "Mary Catherine Anna"}) {
            const QStringList found = days(name);
            QVERIFY2(found.size() <= 6 && QSet<QString>(found.cbegin(), found.cend()).size() == found.size(), name);
        }
        // Neither what they were called besides, as St. Theodore was the Tyro.
        for (const char *name : {"", "Zebulon", "Bishop", "Our soldiers", "All the sick", "The new King and Queen", "A. B.", "Tyro"})
            QCOMPARE(days(name), QStringList());
    }

    // The table is checked against the calendars by tools/check-name-days.py. Here, that
    // the app understands it: every name finds its own row, whichever sounds the same.
    void everyNameInTheTableFindsItsDays() {
        const Speaking english;
        QFile file(QStringLiteral(":/data/name-days.txt"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        int names = 0;
        for (const QString &line : QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts)) {
            if (line.startsWith('#'))
                continue;
            const QStringList days = line.section(": ", 0, 0).split(", ");
            for (const QString &day : days)
                QCOMPARE(NameDay::fromText(day).text(), day);
            for (const QString &name : line.section(": ", 1).split(", ")) {
                const QList<Remembrance::Suggestion> found = Remembrance::nameDays(name);
                QVERIFY2(!found.isEmpty() && found.first().day.text() == days.first(), qPrintable(name));
                // The others of that name follow in the order of the year.
                QStringList others;
                for (const Remembrance::Suggestion &suggestion : found) {
                    if (!days.contains(suggestion.day.text()))
                        others << suggestion.day.text();
                }
                QVERIFY2(std::is_sorted(others.cbegin(), others.cend()), qPrintable(name));
                ++names;
            }
        }
        QCOMPARE(names, 1436);
    }

    void aDayIsFoundByWhatIsTyped() {
        const Speaking english;
        const auto found = [](const QString &typed, const QString &name) {
            QStringList days;
            for (const Remembrance::Suggestion &suggestion : Remembrance::matching(typed, name))
                days << suggestion.day.text() + ' ' + suggestion.whose;
            return days;
        };
        // A date, and whose it is: a saint of that name, the feast, or the day's first.
        QCOMPARE(found("Dec 6", "Nick"), QStringList{"12-06 Nicholas the Wonderworker, Archbishop of Myra"});
        QCOMPARE(found("June 27", "Lukas"), QStringList{"06-27 Luke the Hermit"});
        QCOMPARE(found("1/6", "Bob"), QStringList{"01-06 Theophany of the Lord \u00b7 Theophan the Recluse"});
        // The calendar has no St. Basilissa on her day: it goes by her name, not by
        // another's who is remembered then.
        QVERIFY(found("basi", "Bob").contains("01-08 Basilissa"));
        QCOMPARE(NameDay(1, 8).whose("Basilissa"), QString());
        QCOMPARE(NameDay(1, 8).whose("Bob"), QStringLiteral("George of Hozeva"));
        QCOMPARE(found("12 December", "Bob"), QStringList{"12-12 Spyridon the Wonderworker of Trymithous"});
        QCOMPARE(found("February 30", "Bob"), QStringList());
        // The beginning of a saint's name, by any of its spellings, the usual day first.
        QCOMPARE(found("nich", "Bob").value(0), QStringLiteral("12-06 Nicholas the Wonderworker, Archbishop of Myra"));
        QCOMPARE(found("klau", "Bob").value(0), QStringLiteral("12-06 Nicholas the Wonderworker, Archbishop of Myra"));
        QCOMPARE(found("Makar", "Bob").value(0).left(5), QStringLiteral("01-19"));
        QCOMPARE(found("nicholas planas", "Bob"), QStringList{"03-02 Our Holy Father Nicholas Planas"});
        QCOMPARE(found("raphael brook", "Bob"),
                 (QStringList{"First Saturday of November St. Raphael of Brooklyn", "02-27 Raphael of Brooklyn"}));
        QCOMPARE(found("teofilac", "Bob"), QStringList{"03-08 Theophylact the Confessor, Bishop of Nicomedia"});
        QVERIFY(found("alex", "Bob").size() == 6 && !found("alex", "Bob").join(' ').contains("Alexandria"));
        // Or of the name of a day that moves.
        QCOMPARE(found("palm", "Bob").value(0), QStringLiteral("Palm Sunday "));
        QCOMPARE(found("lazar", "Bob").value(0), QStringLiteral("Lazarus Saturday "));
        QCOMPARE(found("Sunday of the For", "Bob"), QStringList{"Sunday of the Forefathers "});
        QVERIFY(found("ma", "Bob").size() == 6);
        for (const char *typed : {"m", "zzz", "nicholas zzz", "12"})
            QCOMPARE(found(typed, "Nicholas"), QStringList());
        // Before anything is typed, the days of the name itself. Whoever has no saint of
        // theirs has the Sunday of all of them.
        QCOMPARE(found(" ", "Nick").value(0).left(5), QStringLiteral("12-06"));
        QCOMPARE(found("", "Zebulon"), QStringList{"Sunday of All Saints "});
        const Speaking german("de");
        QCOMPARE(found("zz palm", "Bob"), QStringList{"Palm Sunday "});
        QCOMPARE(found("6. dezember", "Nick").value(0).left(5), QStringLiteral("12-06"));
    }

    void aDateIsReadAsItIsTyped_data() {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("read");
        const auto row = [](const char *locale, const char *typed, const char *read) {
            QTest::newRow(qPrintable(QString::fromUtf8(locale) + ' ' + QString::fromUtf8(typed))) << QString::fromUtf8(typed) << QString(read);
        };
        row("en_US", "November 14, 2026", "2026-11-14");
        row("en_US", "14 nov 2026", "2026-11-14");
        row("en_US", "Saturday, November 14th, 2026", "2026-11-14");
        row("en_US", "the 14th of November", "0-11-14");
        row("en_US", "11/14/2026", "2026-11-14");
        row("en_US", "11/14/26", "26-11-14");
        row("en_US", "14/11/2026", "2026-11-14");
        row("en_US", "2026-11-14", "2026-11-14");
        row("en_US", "Dec 6", "0-12-6");
        row("en_US", "dec. 6", "0-12-6");
        row("en_US", "6dec", "0-12-6");
        row("en_US", "12/6", "0-12-6");
        row("en_US", "Feb 29", "0-2-29");
        row("en_US", "1987 Feb 3", "1987-2-3");
        row("en_US", "3/2/00", "0-3-2");
        // Not a date, or not all of one.
        for (const char *typed : {"", "Dec", "6", "2026", "December 2026", "Nov 31", "Feb 29 2026", "13/13", "0/5", "ju 3", "Nicholas", "March 5 grandmother",
                                  "1 2 3 4", "Dec Nov 6", "Dec 6 7 8", "99999999999 Dec", "Nov 14, 20266", "Nov 14, 126", "11/14/126", "no 6", "6weeks Dec"})
            row("en_US", typed, "");
        row("da_DK", "14. november 2026", "2026-11-14");
        row("da_DK", "den 6. december", "0-12-6");
        row("da_DK", "6/12", "0-12-6");
        row("da_DK", "14.11.26", "26-11-14");
        row("da_DK", "2026-11-14", "2026-11-14");
        row("da_DK", "October 6", "0-10-6");
        row("ja_JP", "2026年11月14日", "2026-11-14");
        row("ja_JP", "11/14", "0-11-14");
        row("ja_JP", "26/11/14", "26-11-14");
        row("ja_JP", "11/14/2026", "2026-11-14");
        row("da_DK", "Saturday, November 14, 2026", "2026-11-14");
        row("fr_FR", "6 juin", "0-6-6");
        row("fr_FR", "6 jui", ""); // June or July
        row("ru_RU", "14 ноября 2026 г.", "2026-11-14");
        row("ru_RU", "14 ноябрь", "0-11-14");
        row("fa_IR", "۲۰۲۶/۱۱/۱۴", "2026-11-14");
    }
    void aDateIsReadAsItIsTyped() {
        QFETCH(QString, typed);
        const LanguageKept kept;
        QLocale::setDefault(QLocale(QString::fromLatin1(QTest::currentDataTag()).left(5)));
        const auto date = Dates::read(typed);
        QTEST(date ? QStringLiteral("%1-%2-%3").arg(date->year.value_or(0)).arg(date->month).arg(date->day) : QString(), "read");
    }

    // Whatever language Omarchy speaks, what the app writes in a field it can read again.
    void onlyAccentsAreLeftOutWhenWordsAreCompared() {
        QCOMPARE(Folding::plain(QStringLiteral("Theotókos  ἅγιος")), Folding::plain(QStringLiteral("THEOTOKOS ΑΓΙΟΣ")));
        // Hebrew and Arabic are read without their points.
        QCOMPARE(Folding::plain(QStringLiteral("שָׁלוֹם")), Folding::plain(QStringLiteral("שלום")));
        QCOMPARE(Folding::plain(QStringLiteral("سَلَام")), Folding::plain(QStringLiteral("سلام")));
        // A vowel in Hindi, Bengali or Thai is a mark on its letter too.
        QVERIFY(Folding::plain(QStringLiteral("जून")) != Folding::plain(QStringLiteral("जन")));
        QVERIFY(Folding::plain(QStringLiteral("কুল")) != Folding::plain(QStringLiteral("কল")));
        QVERIFY(Folding::plain(QStringLiteral("กิน")) != Folding::plain(QStringLiteral("กน")));
    }

    void everyLanguageReadsTheDatesItWrites() {
        const LanguageKept kept;
        QStringList languages;
        for (const char *name : {"en_US", "da_DK", "ar_AE", "fi_FI", "fr_FR", "el_GR", "hu_HU", "hi_IN", "is_IS", "ja_JP", "ko_KR", "es_MX", "fil_PH",
                                 "pt_PT", "sv_SE", "tr_TR", "vi_VN", "ur_PK", "bn_BD", "ca_AD", "si_LK", "ta_LK", "th_TH", "uz_UZ", "it_IT", "zh_CN",
                                 "pl_PL", "lt_LT", "ga_IE", "nl_NL", "nb_NO", "ru_RU", "id_ID", "de_DE", "sw_TZ", "fa_IR", "ms_MY", "uk_UA", "ro_RO",
                                 "cs_CZ", "sr_RS", "he_IL", "bg_BG", "sk_SK", "hr_HR", "sl_SI", "zh_TW", "et_EE", "lv_LV", "pt_BR"}) {
            QLocale::setDefault(QLocale(QString::fromLatin1(name)));
            QStringList misread;
            for (QDate day(2028, 1, 1); day.year() == 2028; day = day.addDays(3)) {
                const auto short_ = Dates::read(Dates::dayAndMonth(day));
                if (!short_ || short_->month != day.month() || short_->day != day.day() || short_->year)
                    misread << Dates::dayAndMonth(day);
                for (const QString &written : {Dates::withoutWeekday(day), Dates::inFull(day)}) {
                    const auto whole = Dates::read(written);
                    if (!whole || QDate(whole->year.value_or(0), whole->month, whole->day) != day)
                        misread << written;
                }
            }
            if (!misread.isEmpty())
                languages << QString::fromLatin1(name) + ": " + misread.first();
        }
        QCOMPARE(languages.join(QStringLiteral("; ")), QString());
        QLocale::setDefault(QLocale("en_US"));
        QCOMPARE(Dates::withoutWeekday({2026, 12, 21}), QStringLiteral("December 21, 2026"));
        QLocale::setDefault(QLocale("da_DK"));
        QCOMPARE(Dates::withoutWeekday({2026, 12, 21}), QStringLiteral("21. december 2026"));
    }

    void aDayThatIsPastCanLeaveOutItsYear() {
        const LanguageKept kept;
        QLocale::setDefault(QLocale("en_US"));
        const QDate today(2026, 12, 23);
        QCOMPARE(Dates::past("November 14", today), QDate(2026, 11, 14));
        QCOMPARE(Dates::past("December 23", today), today);
        QCOMPARE(Dates::past("December 24", today), QDate(2025, 12, 24));
        QCOMPARE(Dates::past("Feb 29", today), QDate(2024, 2, 29));
        QCOMPARE(Dates::past("3/2/87", today), QDate(1987, 3, 2));
        QCOMPARE(Dates::past("3/2/26", today), QDate(2026, 3, 2));
        QCOMPARE(Dates::past("12/24/26", today), QDate(1926, 12, 24));
        QCOMPARE(Dates::past("2/29/00", today), QDate(2000, 2, 29));
        // One that is still to come is told as it was typed.
        QCOMPARE(Dates::past("December 24, 2026", today), QDate(2026, 12, 24));
        QCOMPARE(Dates::past("Feb 29, 87", today), QDate());
        QCOMPARE(Dates::past("grandmother", today), QDate());
    }

    void everyNameTellsItsDays() {
        const Speaking english;
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        QVERIFY(write(path, "## For the Living\n- Nicholas \u2014 my brother [name day: 12-06]\n- Anna\n- George [name day: 04-23]\n- Zebulon\n\n"
                            "## For Those in Need\n- Luke [name day: 10-18]\n\n"
                            "## For the Departed\n- Maria [reposed: 2026-11-14]\n- Peter\n"));
        Intercessions names(path, {}, QDate(2026, 12, 22));
        QSignalSpy changed(&names, &Intercessions::changed);
        names.load();
        names.load(); // and nothing is new
        QCOMPARE(changed.size(), 1);
        const auto field = [](const QVariantList &list, int index, const char *key) { return list.value(index).toMap().value(key); };
        QCOMPARE(names.living().size(), 4);
        QCOMPARE(field(names.living(), 0, "name").toString(), QStringLiteral("Nicholas"));
        QCOMPARE(field(names.living(), 0, "note").toString(), QStringLiteral("my brother"));
        QCOMPARE(field(names.living(), 0, "nameDay").toString(), QStringLiteral("December 6"));
        QCOMPARE(field(names.living(), 0, "whose").toString(), QStringLiteral("Nicholas the Wonderworker, Archbishop of Myra"));
        QCOMPARE(field(names.living(), 0, "next").toString(), QStringLiteral("Mon, Dec 6"));
        QVERIFY(!field(names.living(), 0, "suggested").isValid());
        // St. George waits for Pascha, which is on May 2 in 2027.
        QCOMPARE(field(names.living(), 2, "nameDay").toString(), QStringLiteral("April 23"));
        QCOMPARE(field(names.living(), 2, "next").toString(), QStringLiteral("Mon, May 3"));
        // Without a name day, the usual one is suggested, if the name has any.
        QCOMPARE(field(names.living(), 1, "nameDay").toString(), QString());
        QCOMPARE(field(names.living(), 1, "next").toString(), QString());
        const QVariantMap suggested = field(names.living(), 1, "suggested").toMap();
        QCOMPARE(suggested.value("day").toString(), QStringLiteral("12-09"));
        QCOMPARE(suggested.value("words").toString(), QStringLiteral("December 9"));
        QVERIFY(!field(names.living(), 3, "suggested").isValid());
        QCOMPARE(field(names.inNeed(), 0, "next").toString(), QStringLiteral("Mon, Oct 18"));

        QCOMPARE(field(names.departed(), 0, "reposed").toString(), QStringLiteral("November 14, 2026"));
        QCOMPARE(field(names.departed(), 0, "next").toString(), QStringLiteral("40th day \u00b7 Wed, Dec 23"));
        QVERIFY(!field(names.departed(), 0, "isToday").toBool());
        QVERIFY(!field(names.departed(), 0, "suggested").isValid());
        QCOMPARE(field(names.departed(), 1, "reposed").toString(), QString());
        QCOMPARE(field(names.departed(), 1, "next").toString(), QString());
        QCOMPARE(names.saturdayOfSouls(), QStringLiteral("Sat, Mar 6"));

        // The next day.
        changed.clear();
        names.setToday(QDate(2026, 12, 23));
        QCOMPARE(changed.size(), 1);
        QVERIFY(field(names.departed(), 0, "isToday").toBool());
        QCOMPARE(field(names.departed(), 0, "next").toString(), QStringLiteral("40th day \u00b7 today"));
        names.setToday(QDate(2027, 12, 6));
        QVERIFY(field(names.living(), 0, "isToday").toBool());
        QCOMPARE(field(names.living(), 0, "next").toString(), QStringLiteral("Name day today"));

        // A year that has its own calendar moves the days with it.
        names.setToday(QDate(2026, 12, 22));
        changed.clear();
        names.setPractice(CalendarStyle::OldCalendar, Archdiocese::Greek);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(field(names.living(), 0, "nameDay").toString(), QStringLiteral("December 6"));
        QCOMPARE(field(names.living(), 0, "next").toString(), QStringLiteral("Sun, Dec 19"));
        QCOMPARE(field(names.living(), 1, "suggested").toMap().value("words").toString(), QStringLiteral("December 9 on the Old Calendar"));
        names.setToday(QDate(2027, 3, 7));
        QCOMPARE(names.saturdayOfSouls(), QStringLiteral("Sat, Mar 13"));
        names.setToday(QDate(2027, 3, 13));
        QCOMPARE(names.saturdayOfSouls(), QStringLiteral("today"));
        // A day that goes by Pascha is the same on both calendars.
        names.add("in_need", "Theodore");
        QCOMPARE(field(names.inNeed(), 1, "suggested").toMap().value("words").toString(), QStringLiteral("First Saturday of Lent"));
    }

    void theMemorialsToComeSayWhenThereIsNoService() {
        const Speaking english;
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        // The fortieth day is the Nativity of Christ.
        QVERIFY(write(path, "## For the Departed\n- Maria [reposed: 2026-11-16]\n"));
        Intercessions names(path, {}, QDate(2026, 11, 20));
        names.load();
        QStringList coming;
        for (const QVariant &memorial : names.departed().first().toMap().value("memorials").toList()) {
            const QVariantMap map = memorial.toMap();
            coming << map.value("words").toString() + " | " + map.value("date").toString() + (map.value("served").toBool() ? "" : " | no service");
        }
        QCOMPARE(coming, (QStringList{"9th day | Tue, Nov 24, 2026", "40th day | Fri, Dec 25, 2026 | no service", "1 year | Tue, Nov 16, 2027"}));
    }

    // The page holds on to a name by its key, whatever becomes of it in the file, so
    // that what is being written about it can't go to somebody else.
    void aNameKeepsItsKey() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        Intercessions names(path, {}, QDate(2026, 12, 23));
        const auto becomes = [&](const QByteArray &text) {
            const bool written = write(path, text);
            names.load();
            return written;
        };
        // Each name in the file, by the letter given to its key when it was first seen.
        QList<int> known;
        const auto letters = [&] {
            QStringList found;
            for (const QString list : {"living", "in_need", "departed"}) {
                for (int i = 0; const int key = keyOf(names, list, i); ++i) {
                    if (!known.contains(key))
                        known << key;
                    found << QChar('a' + int(known.indexOf(key)));
                }
                found << "|";
            }
            return found.join(QString());
        };
        QVERIFY(becomes("## Living\n- Nicholas\n- Anna — my sister\n- Basil\n\n## Departed\n- Maria\n"));
        QCOMPARE(letters(), QStringLiteral("abc||d|"));

        // Others come and go around it.
        QVERIFY(becomes("## Living\n- Peter\n- Nicholas\n- Anna — my sister\n- Basil\n\n## Departed\n- Maria\n"));
        QCOMPARE(letters(), QStringLiteral("eabc||d|"));
        QVERIFY(becomes("## Living\n- Anna — my sister\n- Peter\n- Basil\n\n## Departed\n- Maria\n"));
        QCOMPARE(letters(), QStringLiteral("bec||d|"));
        // Its note or its day is written, or the name itself, by whomever.
        QVERIFY(becomes("## Living\n- Anna — my little sister\n- Peter [name day: 06-29]\n- Paul\n\n## Departed\n- Maria\n"));
        QCOMPARE(letters(), QStringLiteral("bec||d|"));
        names.rename(keyOf(names, "living", 1), "Petros");
        names.setNote(keyOf(names, "living", 0), "");
        QCOMPARE(letters(), QStringLiteral("bec||d|"));
        // It goes to another list.
        names.move(keyOf(names, "living", 0), "departed");
        QCOMPARE(letters(), QStringLiteral("ec||db|"));
        // Two who are written alike are still two.
        QVERIFY(becomes("## Living\n- Petros [name day: 06-29]\n- Paul\n- Paul\n\n## Departed\n- Maria\n- Anna\n"));
        QCOMPARE(letters(), QStringLiteral("ecf||db|"));
        names.rename(keyOf(names, "living", 1), "Paula");
        QCOMPARE(letters(), QStringLiteral("ecf||db|"));
        QCOMPARE(names.living().at(1).toMap().value("name").toString(), QStringLiteral("Paula"));

        // Whoever is gone doesn't lend their key to those who come, and nothing
        // that is still written for them lands on anybody.
        const int gone = keyOf(names, "living", 1);
        names.remove(gone);
        QCOMPARE(letters(), QStringLiteral("ef||db|"));
        QVERIFY(becomes("## Living\n- Petros [name day: 06-29]\n- Tabitha\n- Lydia\n- Paul\n\n## Departed\n- Maria\n- Anna\n"));
        QCOMPARE(letters(), QStringLiteral("eghf||db|"));
        // Of several who come when others go, nobody can say who is whom.
        QVERIFY(becomes("## Living\n- Petros [name day: 06-29]\n- Silas\n- Titus\n- Jude\n\n## Departed\n- Maria\n- Anna\n"));
        QCOMPARE(letters(), QStringLiteral("eijk||db|"));
        const QByteArray now = read(path);
        names.setNote(gone, "my friend");
        names.rename(gone, "Paulina");
        names.setNameDay(gone, "06-29");
        names.move(gone, "departed");
        names.remove(gone);
        QCOMPARE(names.setRepose(gone, "nov 14"), QString());
        QCOMPARE(read(path), now);

        // Two of one name are told apart by what is written of each.
        QVERIFY(becomes("## Living\n- Paul \u2014 a friend\n- Paul \u2014 my son\n"));
        const int first = keyOf(names, "living", 0), second = keyOf(names, "living", 1);
        QVERIFY(first != 0 && second != 0 && first != second);
        QVERIFY(becomes("## Living\n- Paul \u2014 my son\n- Paul \u2014 a friend\n"));
        QCOMPARE(keyOf(names, "living", 0), second);
        QCOMPARE(keyOf(names, "living", 1), first);
    }

    void aDayIsGivenToAName() {
        const Speaking english;
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        QVERIFY(write(path, "Prayed on Fridays.\n\n## The living\n* Nicholas  - my brother\n\n## Reposed\n- Maria\n"));
        Intercessions names(path, {}, QDate(2026, 12, 22));
        names.load();
        QSignalSpy changed(&names, &Intercessions::changed);
        names.setNameDay(keyOf(names, "living", 0), "12-06");
        QCOMPARE(changed.size(), 1);
        QCOMPARE(names.living().first().toMap().value("nameDay").toString(), QStringLiteral("December 6"));
        QCOMPARE(names.setRepose(keyOf(names, "departed", 0), "nov 14"), QString());
        QCOMPARE(names.departed().first().toMap().value("reposed").toString(), QStringLiteral("November 14, 2026"));
        QCOMPARE(read(path), QByteArray("Prayed on Fridays.\n\n## The living\n* Nicholas  - my brother [name day: 12-06]\n\n"
                                        "## Reposed\n- Maria [reposed: 2026-11-14]\n"));

        // What isn't a day, or is still to come, is said and not saved.
        const QByteArray saved = read(path);
        QCOMPARE(names.setRepose(keyOf(names, "departed", 0), "in the autumn"), QStringLiteral("Write it as a date, such as February 3, 1987."));
        QCOMPARE(names.setRepose(keyOf(names, "departed", 0), "December 24, 2026"), QStringLiteral("This day is still to come."));
        names.setNameDay(keyOf(names, "living", 0), "13-06");
        QCOMPARE(read(path), saved);

        // An empty one takes the day away.
        QCOMPARE(names.setRepose(keyOf(names, "departed", 0), " "), QString());
        names.setNameDay(keyOf(names, "living", 0), "");
        QCOMPARE(read(path), QByteArray("Prayed on Fridays.\n\n## The living\n* Nicholas  - my brother\n\n## Reposed\n- Maria\n"));
        QCOMPARE(names.setRepose(keyOf(names, "departed", 7), "nov 14"), QString());

        const QVariantList found = names.nameDaysFor("nich", "Bob");
        QCOMPARE(found.first().toMap(), (QVariantMap{{"day", "12-06"}, {"words", "December 6"}, {"whose", "Nicholas the Wonderworker, Archbishop of Myra"}}));
    }

    void aNameIsCorrectedAndMoved() {
        const Speaking english;
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        QVERIFY(write(path, "## The living\n- Nicholas  the  elder  - my  brother [name day: 12-06]\n- Anna\n\n## Reposed\n- Maria\n"));
        Intercessions names(path, {}, QDate(2026, 12, 22));
        names.load();
        const QByteArray before = read(path);
        // The same words, whatever the space between them, are no change, and nobody is without a name.
        names.rename(keyOf(names, "living", 0), " Nicholas the elder");
        names.setNote(keyOf(names, "living", 0), "my brother ");
        names.rename(keyOf(names, "living", 0), "  ");
        names.rename(keyOf(names, "living", 9), "Peter");
        QCOMPARE(read(path), before);
        names.rename(keyOf(names, "living", 1), "Anna  Maria");
        names.setNote(keyOf(names, "living", 1), "my aunt");
        QVERIFY(read(path).contains("- Anna Maria \u2014 my aunt\n"));
        names.setNote(keyOf(names, "living", 1), "");
        QVERIFY(read(path).contains("- Anna Maria\n"));

        // One who has reposed keeps their name day in the file, and tells where they are now.
        names.move(keyOf(names, "living", 0), "departed");
        QCOMPARE(names.living().size(), 1);
        QVERIFY(read(path).endsWith("## Reposed\n- Maria\n- Nicholas  the  elder  - my  brother [name day: 12-06]\n"));
        QVERIFY(!names.departed().at(1).toMap().contains("nameDay"));
        const QByteArray moved = read(path);
        names.move(keyOf(names, "departed", 0), "departed");
        names.move(keyOf(names, "departed", 5), "living");
        names.move(keyOf(names, "departed", 0), "elsewhere");
        QCOMPARE(names.add("elsewhere", "Sophia"), 0);
        QCOMPARE(read(path), moved);
        const int peter = names.add("living", " Peter ", " a  friend");
        QCOMPARE(peter, keyOf(names, "living", 1));
        QCOMPARE(names.add("living", " ", "nobody"), 0);
        QCOMPARE(names.living().at(1).toMap().value("note").toString(), QStringLiteral("a friend"));
        names.remove(keyOf(names, "living", 0));
        QCOMPARE(names.living().size(), 1);

        // A change that can't be saved says why.
        QSignalSpy failed(&names, &Intercessions::failed);
        QVERIFY(QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::ExeOwner));
        const int unsaved = names.add("living", "Sophia");
        QVERIFY(QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QCOMPARE(unsaved, 0);
        QCOMPARE(names.living().size(), 1);
        QCOMPARE(failed.size(), 1);
        failed.clear();
        QVERIFY(QFile::remove(path));
        QVERIFY(QDir().mkpath(path));
        QCOMPARE(names.add("living", "Sophia"), 0);
        QCOMPARE(failed.size(), 1);
        QVERIFY(!failed.first().first().toString().isEmpty());
    }

    void theDaySaysWhoIsRemembered() {
        const Speaking english;
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        QVERIFY(write(path, "## For the Living\n- Nicholas [name day: 12-06]\n- Anna [name day: 07-25]\n\n"
                            "## For Those in Need\n- Klaus [name day: 12-06]\n\n"
                            "## For the Departed\n- Maria [reposed: 2026-10-28]\n- Peter [reposed: 2023-12-06]\n- John [name day: 12-06]\n"));
        Intercessions names(path, {}, QDate(2026, 12, 22));
        names.load();
        const auto on = [&names](const QDate &date, CalendarStyle style = CalendarStyle::RevisedJulian) {
            return names.rememberedOn(Liturgical::dayInfo(date, style)).lines;
        };
        // Whoever has reposed is remembered by their repose, and no longer by their name day.
        QCOMPARE(on({2026, 12, 6}), (QStringList{"Name day: Nicholas and Klaus", "Memorial: Maria (40th day) and Peter (3 years)"}));
        QCOMPARE(on({2027, 7, 25}), QStringList{"Name day: Anna"});
        QCOMPARE(on({2026, 12, 22}), QStringList());
        QCOMPARE(on({2023, 12, 6}), QStringList{"Name day: Nicholas and Klaus"});
        QCOMPARE(on({2027, 3, 6}), QStringList{"Remember the departed by name"});
        QCOMPARE(on({2027, 3, 13}), QStringList());
        names.setPractice(CalendarStyle::OldCalendar, Archdiocese::Greek);
        QCOMPARE(on({2027, 3, 13}, CalendarStyle::OldCalendar), QStringList{"Remember the departed by name"});
        QCOMPARE(on({2026, 12, 19}, CalendarStyle::OldCalendar), QStringList{"Name day: Nicholas and Klaus"});

        // A memorial on a feast of the Lord is held on another day.
        names.setPractice(CalendarStyle::RevisedJulian, Archdiocese::Antiochian);
        names.setRepose(keyOf(names, "departed", 0), "November 16, 2026");
        const auto feast = names.rememberedOn(Liturgical::dayInfo({2026, 12, 25}));
        QCOMPARE(feast.lines, QStringList{"Memorial: Maria (40th day)"});
        QCOMPARE(feast.note, QStringLiteral("No memorial service is held on this day. Ask your priest which day to keep instead."));
        QCOMPARE(names.rememberedOn(Liturgical::dayInfo({2026, 11, 24})).note, QString());
        QCOMPARE(names.rememberedOn(Liturgical::dayInfo({2027, 5, 2})).note, QString()); // nobody's memorial
        for (int i = 0; i < 3; ++i)
            names.remove(keyOf(names, "departed", 0));
        QCOMPARE(on({2027, 3, 6}), QStringList());
    }

    void thePagesOfADayRememberTheNames() {
        const Speaking english;
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/intercessions.md", "## For the Living\n- Nicholas\n\n## For the Departed\n- Maria [reposed: 2026-11-16]\n"));
        Backend backend(dir.path(), QDate(2026, 12, 6));
        QCOMPARE(backend.remembered(), QString());
        QSignalSpy told(&backend, &Backend::rememberedChanged);
        QSignalSpy liturgical(&backend, &Backend::liturgicalChanged);
        QSignalSpy turned(backend.churchDay(), &ChurchDay::turned);
        QSignalSpy page(backend.churchDay(), &ChurchDay::changed);
        backend.intercessions()->setNameDay(keyOf(*backend.intercessions(), "living", 0), "12-06");
        QCOMPARE(told.size(), 1);
        QCOMPARE(page.size(), 1);
        QCOMPARE(liturgical.size(), 0); // the fast and the readings stay as they were
        QCOMPARE(backend.remembered(), QStringLiteral("Name day: Nicholas"));
        QCOMPARE(backend.churchDay()->page().value("remembered").toStringList(), QStringList{"Name day: Nicholas"});
        QCOMPARE(backend.churchDay()->page().value("rememberedNote").toString(), QString());
        // The page has changed, but the reader is still on the same day.
        QCOMPARE(turned.size(), 0);
        backend.churchDay()->show("2026-12-25");
        QCOMPARE(turned.size(), 1);
        QCOMPARE(backend.churchDay()->page().value("remembered").toStringList(), QStringList{"Memorial: Maria (40th day)"});
        QVERIFY(!backend.churchDay()->page().value("rememberedNote").toString().isEmpty());
        backend.previousDay();
        QCOMPARE(backend.remembered(), QString());

        // At midnight the names and the pages go on to the next day together.
        backend.churchDay()->showToday();
        turned.clear();
        backend.refreshToday(QDate(2026, 12, 7));
        QCOMPARE(turned.size(), 1);
        QCOMPARE(backend.intercessions()->living().first().toMap().value("next").toString(), QStringLiteral("Mon, Dec 6"));
        // A name changed by another hand is changed in the window.
        QVERIFY(write(dir.path() + "/intercessions.md", "## For the Living\n- Klaus\n"));
        QTRY_COMPARE(backend.intercessions()->living().first().toMap().value("name").toString(), QStringLiteral("Klaus"));
    }

    void theGreekArchdioceseHasMoreSaturdaysOfSouls() {
        const Speaking english;
        QTemporaryDir dir;
        Backend backend(dir.path(), QDate(2027, 3, 20));
        const auto onTheDay = [&backend](const char *iso) {
            backend.churchDay()->show(QString::fromLatin1(iso));
            const QVariantMap page = backend.churchDay()->page();
            return QStringList{page.value("title").toString()} + page.value("others").toStringList();
        };
        const QString souls = QStringLiteral("Saturday of Souls"), theodore = QStringLiteral("St. Theodore the Tyro and the Miracle of the Kollyva");
        QCOMPARE(onTheDay("2027-03-06").count(souls), 1);
        QVERIFY(!onTheDay("2027-03-13").contains(souls));
        QVERIFY(!onTheDay("2027-03-20").contains(souls));
        QVERIFY(!backend.liturgicalSummary().contains(souls));
        QCOMPARE(backend.intercessions()->saturdayOfSouls(), QStringLiteral("Sat, Jun 19"));
        backend.setArchdiocese("greek");
        QCOMPARE(backend.intercessions()->saturdayOfSouls(), QStringLiteral("today"));
        QCOMPARE(onTheDay("2027-03-06").count(souls), 1);
        QCOMPARE(onTheDay("2027-03-13").first(), souls);
        QCOMPARE(onTheDay("2027-03-20").first(2), (QStringList{theodore, souls}));
        QVERIFY(backend.liturgicalSummary().contains(souls));
    }

    void customPromptsOverrideAndResetCleanly() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        Backend backend(dir.path(), today);
        QVERIFY(!backend.hasCustomPrompts());

        backend.setCustomPrompt(QStringLiteral("morningGratitude"), QStringLiteral("Name three blessings this morning."));
        QVERIFY(backend.hasCustomPrompts());
        QCOMPARE(backend.customPrompts().value(QStringLiteral("morningGratitude")).toString(),
                 QStringLiteral("Name three blessings this morning."));

        Backend reloaded(dir.path(), today);
        QCOMPARE(reloaded.customPrompts().value(QStringLiteral("morningGratitude")).toString(),
                 QStringLiteral("Name three blessings this morning."));

        reloaded.resetCustomPrompts();
        QVERIFY(!reloaded.hasCustomPrompts());
    }

    void anotherSayingGoesRoundThemAllWithTheUsersOwn() {
        QTemporaryDir dir;
        const QDate today(2026, 7, 21);
        const QStringList own = {QStringLiteral("Refuse to hurry past a quiet moment."),
                                 QStringLiteral("Be kind to the one in front of you.")};
        {
            Backend backend(dir.path(), today);
            backend.addCustomQuote(own.first(), QStringLiteral("Fr. Nicholas"), QStringLiteral("Parish Homily"));
            backend.addCustomQuote(own.last(), QStringLiteral("Fr. Nicholas"));
            QCOMPARE(backend.customQuotes().size(), 2);
            QVERIFY(QFileInfo::exists(dir.path() + "/custom-quotes.md"));
        }

        Backend backend(dir.path(), today);
        QCOMPARE(backend.customQuotes().size(), 2);
        const QString opening = backend.quoteText();
        QVERIFY(!backend.quoteLink().isEmpty());
        QStringList shown;
        do {
            shown << backend.quoteText();
            if (own.contains(backend.quoteText())) {
                QCOMPARE(backend.quoteAuthor(), QStringLiteral("Fr. Nicholas"));
                QVERIFY(backend.quoteLink().isEmpty());
            }
            backend.cycleQuote();
        } while (backend.quoteText() != opening && shown.size() < 1000);
        // Every one that fits the day, once each, and theirs early enough to be met.
        QCOMPARE(QSet<QString>(shown.cbegin(), shown.cend()).size(), shown.size());
        QCOMPARE(shown.size(), Sayings::roundFor(today).size() + own.size());
        for (const QString &text : own)
            QVERIFY2(shown.indexOf(text) > 0 && shown.indexOf(text) <= 5, qPrintable(text));

        // However many they have gathered, all are heard.
        const QVector<PatristicQuote> many(300, Sayings::all().first());
        QCOMPARE(Sayings::roundFor(today, CalendarStyle::RevisedJulian, many).size(),
                 Sayings::roundFor(today).size() + many.size());

        backend.removeCustomQuote(0);
        QCOMPARE(backend.customQuotes().size(), 1);
    }

    void aDayKeepsTheSayingItWasWrittenWith() {
        QTemporaryDir dir;
        const QDate today(2026, 7, 21), written(2026, 7, 20);
        const QByteArray saying = "quote_id: 0\n"
                                  "icon: \"vladimirskaya\"\n"
                                  "quote_text: \"Acquire a peaceful spirit, and around you thousands will be saved.\"\n"
                                  "quote_author: \"St. Seraphim of Sarov\"\n"
                                  "quote_source: \"Spiritual Instructions\"\n";
        const QString path = dir.path() + "/2026-07-20.md";
        QVERIFY(write(path, "---\ndate: 2026-07-20\n" + saying + "---\n\n## Morning\n\n### Gratitude\nQuiet light.\n"));

        Backend backend(dir.path(), today);
        backend.selectDate(QStringLiteral("2026-07-20"));
        QCOMPARE(backend.quoteAuthor(), QStringLiteral("St. Seraphim of Sarov"));
        QCOMPARE(backend.quoteSource(), QStringLiteral("Spiritual Instructions"));
        QVERIFY(backend.quoteLink().isEmpty());
        backend.setEveningThanksgiving(QStringLiteral("A walk."));
        QVERIFY(backend.saveNow());
        const QStringList gone = linesGone(saying, read(path));
        QVERIFY2(gone.isEmpty(), qPrintable(gone.join('\n') + "\n\nin\n\n" + read(path)));

        // Asked for another, it takes the one the day would open with now.
        backend.cycleQuote();
        const PatristicQuote now = Sayings::forDay(written);
        QCOMPARE(backend.quoteText(), now.text);
        QCOMPARE(backend.quoteLink(), now.link);
        QVERIFY(backend.saveNow());
        const JournalEntry saved = JournalStore(dir.path()).load(written);
        QCOMPARE(saved.quoteId, now.id);
        QCOMPARE(saved.quoteText, now.text);
        QCOMPARE(saved.quoteSource, now.source);
        QCOMPARE(saved.eveningThanksgiving, QStringLiteral("A walk."));

        // Words changed by hand no longer stand on the page, so none is offered.
        QCOMPARE(Sayings::linkFor(now.id, now.text), now.link);
        QVERIFY(Sayings::linkFor(now.id, now.text + QStringLiteral(" Amen.")).isEmpty());
    }

    void remindersWriteAndRemoveSystemdUnits() {
        QTemporaryDir dir;
        const QString fakeSystemctl = dir.path() + "/systemctl";
        QVERIFY(write(fakeSystemctl, "#!/bin/bash\necho \"$@\" >> '" + dir.path().toUtf8() + "/calls'\n"));
        QFile::setPermissions(fakeSystemctl, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

        const QString fakeNotify = dir.path() + "/notify-send";
        QVERIFY(write(fakeNotify, "#!/bin/bash\necho \"$@\" >> '" + dir.path().toUtf8() + "/notifies'\n"));
        QFile::setPermissions(fakeNotify, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

        ReminderManager mgr(dir.path() + "/units", fakeSystemctl, fakeNotify);
        QVERIFY(!mgr.apply(true, QStringLiteral("25:99"), false, QStringLiteral("21:00")));
        QVERIFY(!mgr.errorMessage().isEmpty());

        QVERIFY(mgr.apply(true, QStringLiteral("07:30"), true, QStringLiteral("21:00")));
        QVERIFY(QFileInfo::exists(dir.path() + "/units/nepsis-morning.timer"));
        QVERIFY(QFileInfo::exists(dir.path() + "/units/nepsis-morning.service"));
        QVERIFY(QFileInfo::exists(dir.path() + "/units/nepsis-evening.timer"));
        QVERIFY(QFileInfo::exists(dir.path() + "/units/nepsis-evening.service"));
        QTRY_VERIFY(lines(dir.path() + "/calls") >= 3);

        mgr.sendTestNotification(QStringLiteral("morning"));
        QTRY_COMPARE(lines(dir.path() + "/notifies"), 1);

        QVERIFY(mgr.apply(false, QStringLiteral("07:30"), false, QStringLiteral("21:00")));
        QVERIFY(!QFileInfo::exists(dir.path() + "/units/nepsis-morning.timer"));
        QVERIFY(!QFileInfo::exists(dir.path() + "/units/nepsis-evening.timer"));
        QTRY_VERIFY(lines(dir.path() + "/calls") >= 6);
    }

    void confessionPrepAggregationAndMarkConfessed() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        Backend backend(dir.path(), today);

        backend.toggleEveningState(QStringLiteral("restless"));
        backend.setEveningExamination(QStringLiteral("Spoke impatiently during a busy afternoon."));
        QVERIFY(backend.saveNow());

        backend.previousDay();
        backend.toggleMorningState(QStringLiteral("distracted"));
        backend.toggleEveningState(QStringLiteral("restless"));
        backend.setMorningWatchfulness(QStringLiteral("Guard against checking news."));
        backend.setEveningExamination(QStringLiteral("Lost stillness before dinner."));
        QVERIFY(backend.saveNow());

        backend.goToToday();
        QCOMPARE(backend.confessionItems().size(), 2);
        QCOMPARE(backend.confessionStateCounts().first().toMap().value(QStringLiteral("stateKey")).toString(),
                 QStringLiteral("restless"));
        QCOMPARE(backend.confessionStateCounts().first().toMap().value(QStringLiteral("count")).toInt(), 2);

        backend.setConfessionNotes(QStringLiteral("Impatience and distraction."));
        QVERIFY(backend.saveNow());
        const QString summary = backend.formatConfessionSummary(true, true);
        QVERIFY(summary.contains(QStringLiteral("Impatience and distraction.")));
        QVERIFY(summary.contains(QStringLiteral("Spoke impatiently")));
        QVERIFY(summary.contains(QStringLiteral("\nRecurring states: Restless (2), Distracted (1)\n")));

        // Marking confessed advances the bookmark. The notes are erased only when
        // that is asked, and the daily journal files never.
        backend.markConfessedToday();
        QCOMPARE(backend.lastConfessionDate(), QStringLiteral("2026-12-21"));
        QCOMPARE(backend.confessionNotes(), QStringLiteral("Impatience and distraction."));
        backend.markConfessedToday(true);
        QCOMPARE(backend.lastConfessionDate(), QStringLiteral("2026-12-21"));
        QVERIFY(backend.confessionNotes().isEmpty());
        QCOMPARE(backend.confessionItems().size(), 0);
        QCOMPARE(backend.totalEntries(), 2);
    }

    void confessionTellsWhichThoughtsCame() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        Backend backend(dir.path(), today);
        const auto counted = [&backend] {
            QStringList all;
            for (const QVariant &count : backend.confessionThoughtCounts())
                all << count.toMap().value("label").toString() + ' ' + count.toMap().value("count").toString();
            return all.join(", ");
        };

        backend.toggleEveningThought("anger");
        backend.toggleEveningThought("pride");
        backend.setEveningExamination("Spoke impatiently.");
        backend.previousDay();
        // A day with nothing but a thought marked is gathered too.
        backend.toggleEveningThought("anger");
        backend.previousDay();
        backend.toggleMorningThought("love");
        backend.toggleMorningThought("avarice");
        backend.goToToday();

        QCOMPARE(backend.confessionItems().size(), 2);
        QCOMPARE(backend.confessionItems().at(0).toMap().value("thoughts").toStringList(), QStringList({"Anger", "Pride"}));
        QCOMPARE(backend.confessionItems().at(1).toMap().value("thoughts").toStringList(), QStringList("Anger"));
        QCOMPARE(counted(), QString("Anger 2, Pride 1"));
        QCOMPARE(backend.formatConfessionSummary(false, true),
                 QString("# Confession Preparation\nWindow: 2026-11-22 to 2026-12-21\n\n"
                         "Recurring thoughts: Anger (2), Pride (1)\n\n"
                         "## Examination of Conscience\n\n"
                         "### 2026-12-21\nThoughts: Anger, Pride\nSpoke impatiently.\n\n"
                         "### 2026-12-20\nThoughts: Anger\n"));

        // What there was to guard against belongs to the mornings.
        QSignalSpy changed(&backend, &Backend::confessionChanged);
        backend.setIncludeMorningWatchfulness(true);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(backend.confessionItems().size(), 3);
        QCOMPARE(counted(), QString("Love of money 1, Anger 2, Pride 1"));

        // What came before the last confession, or on days to come, isn't counted.
        QVERIFY(write(dir.path() + "/2026-12-25.md", "---\nevening_thoughts: [lust]\n---\n"));
        backend.markConfessedToday();
        QCOMPARE(counted(), QString());
        QVERIFY(!backend.formatConfessionSummary().contains("houghts"));
        backend.refreshToday(QDate(2026, 12, 22));
        backend.goToToday();
        backend.toggleEveningThought("acedia");
        QTRY_COMPARE(backend.totalEntries(), 5);
        QCOMPARE(counted(), QString("Acedia 1"));
        backend.setConfessionRange("all");
        QCOMPARE(counted(), QString("Love of money 1, Anger 2, Acedia 1, Pride 1"));
    }

    void miniCalendarFiltersAndPatternsSummary() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        Backend backend(dir.path(), today);

        // Today: began restless, ended peaceful, plus a reflection.
        backend.toggleMorningState(QStringLiteral("restless"));
        backend.toggleEveningState(QStringLiteral("peaceful"));
        backend.setReflectionBody(QStringLiteral("Quiet reflection for today."));
        QVERIFY(backend.saveNow());

        // One month ago: memory checkpoint.
        backend.selectDate(QStringLiteral("2026-11-21"));
        backend.toggleMorningState(QStringLiteral("grateful"));
        backend.setMorningGratitude(QStringLiteral("Grateful for autumn stillness."));
        QVERIFY(backend.saveNow());

        backend.goToToday();

        // Filter by reflection & state of the heart.
        backend.setHistoryFilter(QStringLiteral("reflection"));
        QCOMPARE(backend.entries().size(), 1);
        backend.setHistoryFilter(QStringLiteral("all"));
        backend.setStateFilter(QStringLiteral("grateful"));
        QCOMPARE(backend.entries().size(), 1);
        backend.setStateFilter(QString());
        QCOMPARE(backend.entries().size(), 2);

        // Mini calendar returns 42 day cells and marks Dec 21 correctly.
        const QVariantList cells = backend.calendarMonthDays(2026, 12);
        QCOMPARE(cells.size(), 42);
        bool foundToday = false;
        for (const QVariant &v : cells) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("dateIso")).toString() == QStringLiteral("2026-12-21")) {
                foundToday = true;
                QVERIFY(m.value(QStringLiteral("isToday")).toBool());
                QVERIFY(m.value(QStringLiteral("hasMorning")).toBool());
                QVERIFY(m.value(QStringLiteral("hasEvening")).toBool());
                QVERIFY(m.value(QStringLiteral("hasReflection")).toBool());
            }
        }
        QVERIFY(foundToday);

        // Patterns view: Morning -> Evening settling shift and 1-month memory.
        backend.setPatternsRange(QStringLiteral("all"));
        const QVariantMap patterns = backend.patternsData();
        QCOMPARE(patterns.value(QStringLiteral("daysPracticed")).toInt(), 2);
        QCOMPARE(patterns.value(QStringLiteral("unsettledDays")).toInt(), 1);
        QCOMPARE(patterns.value(QStringLiteral("settledByEvening")).toInt(), 1);
        const Speaking english;
        QCOMPARE(backend.memories().size(), 1);
        const QVariantMap memory = backend.memories().first().toMap();
        QCOMPARE(memory.value("dateIso").toString(), QStringLiteral("2026-11-21"));
        // Both days keep the Entry of the Theotokos a month apart: only its own date has it.
        QCOMPARE(memory.value("why").toString(), QStringLiteral("A month ago"));
        QCOMPARE(memory.value("excerpt").toString(), QStringLiteral("Grateful for autumn stillness."));
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeFollowsTheTextSizeLive() {
        QTemporaryDir dir, config;
        const QString shell = config.filePath("shell.toml");
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/shell.toml", "[font]\nbase-size = 13\n"));
        Theme theme(dir.path(), nullptr, {}, {}, shell);
        QCOMPARE(theme.textSize(), 13);
        // The user's own file wins, and only its [font] table counts.
        QVERIFY(write(shell, "[bar]\nbase-size = 30\n\n[font]\nbase-size = 16 # larger\n"));
        QTRY_COMPARE(theme.textSize(), 16);
        QVERIFY(QFile::remove(shell));
        QTRY_COMPARE(theme.textSize(), 13);
    }

    void quietTextStaysReadable() {
        // Catppuccin Latte's soft foreground, and a plain dark theme.
        for (const QByteArray &colors : {QByteArray("background = \"#eff1f5\"\nforeground = \"#4c4f69\"\n"),
                                         QByteArray("background = \"#000000\"\nforeground = \"#fbfbf2\"\n")}) {
            QTemporaryDir dir;
            QVERIFY(QDir(dir.path()).mkpath("theme"));
            QVERIFY(write(dir.path() + "/theme/colors.toml", colors));
            Theme theme(dir.path());
            QVERIFY(Theme::contrast(theme.mutedText(), theme.background()) >= 4.5);
            QVERIFY(Theme::contrast(theme.secondaryText(), theme.background())
                    >= Theme::contrast(theme.mutedText(), theme.background()));
        }
    }

    // A button is seen by its outline alone, on the page, in the sidebar and,
    // with the stronger one, on the tint of a banner.
    void outlinesStandOutInEveryTheme() {
        const auto over = [](const QColor &front, double opacity, const QColor &back) {
            const auto mix = [opacity](float f, float b) { return float(f * opacity + b * (1 - opacity)); };
            return QColor::fromRgbF(mix(front.redF(), back.redF()), mix(front.greenF(), back.greenF()), mix(front.blueF(), back.blueF()));
        };
        // Omarchy's own, dark and light: Tokyo Night, Kanagawa, Matte Black,
        // Catppuccin Latte, Rosé Pine and White.
        const QList<QList<QByteArray>> themes = {
            {"#1a1b26", "#a9b1d6", "#7aa2f7"}, {"#1f1f28", "#dcd7ba", "#dcd7ba"}, {"#121212", "#bebebe", "#e68e0d"},
            {"#eff1f5", "#4c4f69", "#1e66f5"}, {"#faf4ed", "#575279", "#56949f"}, {"#ffffff", "#000000", "#6e6e6e"},
        };
        for (const auto &colors : themes) {
            QTemporaryDir dir;
            QVERIFY(QDir(dir.path()).mkpath("theme"));
            QVERIFY(write(dir.path() + "/theme/colors.toml", "background = \"" + colors[0] + "\"\nforeground = \"" + colors[1]
                                                                 + "\"\naccent = \"" + colors[2] + "\"\n"));
            Theme theme(dir.path());
            const QColor page = theme.background();
            QCOMPARE(page, QColor(QString(colors[0])));
            const QColor sidebar = over(theme.light() ? Qt::black : Qt::white, 0.028, page);
            QVERIFY2(Theme::contrast(theme.outline(), page) >= 3, colors[0].constData());
            QVERIFY2(Theme::contrast(theme.outline(), sidebar) >= 3, colors[0].constData());
            QVERIFY2(Theme::contrast(theme.mutedText(), over(theme.accent(), 0.16, page)) >= 3, colors[0].constData());
        }
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        const LanguageKept kept;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        const LanguageKept kept;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/de.json", R"({"Save": "Sichern"})"));
        const LanguageKept kept;
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "de\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Sichern"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        const LanguageKept kept;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    // The first time Nepsis is opened there is no folder for it yet. What isn't a
    // day's page goes beside the days all the same, where it is found again.
    void theFirstTimeKeepsEverythingInItsPlace() {
        QTemporaryDir home;
        const QString folder = home.path() + "/share/nepsis";
        {
            Backend backend(folder + "/entries", QDate(2026, 12, 23));
            backend.setArchdiocese("greek");
            backend.intercessions()->add("living", "Maria", "");
            backend.setConfessionNotes("To be told");
            backend.setMorningGratitude("The first page");
            QVERIFY(backend.settle());
        }
        QCOMPARE(everythingIn(folder), QStringList({"confession-prep.md", "entries", "entries/2026-12-23.md", "intercessions.md", "nepsis.json"}));
        Backend again(folder + "/entries/", QDate(2026, 12, 23)); // as a shell completes it
        QCOMPARE(again.archdiocese(), QString("greek"));
        QCOMPARE(again.confessionNotes(), QString("To be told"));
        QCOMPARE(again.intercessions()->living().size(), 1);
        QCOMPARE(again.morningGratitude(), QString("The first page"));
    }

    // It used to put them among the days, where no later start looked for them.
    void whatWasMisplacedIsBroughtBack() {
        QTemporaryDir named;
        QVERIFY(QDir().mkpath(named.path() + "/entries"));
        QVERIFY(write(named.path() + "/entries/intercessions.md", "# Intercessions\n\n## For the Living\n- Sophia\n"));
        QCOMPARE(Backend(named.path() + "/entries", QDate(2026, 12, 23)).intercessions()->living().size(), 1);
        QCOMPARE(everythingIn(named.path()), QStringList({"entries", "intercessions.md"}));

        QTemporaryDir home;
        QVERIFY(QDir().mkpath(home.path() + "/entries"));
        const QMap<QString, QByteArray> misplaced = {
            {"nepsis.json", R"({"archdiocese": "greek"})"},
            {"confession-prep.md", "To be told\n"},
            {"custom-quotes.md", "- A saying of my own \u2014 Grandmother\n"},
            {"commemorations.md", "# Intercessions\n\n## For the Living\n- Maria\n"},
            {"intercessions.md", "# Intercessions\n\n## For the Living\n- Sophia\n"},
        };
        for (auto it = misplaced.cbegin(); it != misplaced.cend(); ++it)
            QVERIFY(write(home.path() + "/entries/" + it.key(), it.value()));
        // What was written since then is never replaced.
        const QByteArray since = "# Intercessions\n\n## For the Living\n- Anna\n";
        QVERIFY(write(home.path() + "/intercessions.md", since));
        QVERIFY(write(home.path() + "/entries/2026-12-20.md", "## Morning\n\n### Gratitude\nA day\n"));
        QVERIFY(write(home.path() + "/entries/a note of mine.md", "Mine\n"));
        {
            Backend backend(home.path() + "/entries", QDate(2026, 12, 23));
            QCOMPARE(backend.archdiocese(), QString("greek"));
            QCOMPARE(backend.confessionNotes(), QString("To be told\n"));
            QCOMPARE(backend.customQuotes().size(), 1);
            QCOMPARE(backend.intercessions()->living().size(), 1);
        }
        QCOMPARE(everythingIn(home.path()),
                 QStringList({"commemorations.md", "confession-prep.md", "custom-quotes.md", "entries", "entries/2026-12-20.md",
                              "entries/a note of mine.md", "entries/intercessions.md", "intercessions.md", "nepsis.json"}));
        for (auto it = misplaced.cbegin(); it != misplaced.cend(); ++it)
            QCOMPARE(read(home.path() + '/' + it.key()), it.key() == "intercessions.md" ? since : it.value());
        QCOMPARE(read(home.path() + "/entries/intercessions.md"), misplaced["intercessions.md"]);
    }

    // What the editors show when they appear was not typed. A space that doesn't
    // break would come back from them as an ordinary one.
    void openingTheWindowChangesNothing() {
        QTemporaryDir dir;
        const QMap<QString, QByteArray> files = {
            {"/entries/2026-12-23.md", "## Morning\n\n### Gratitude\nUp at 7\u00a0with the snow.\n\n## Through the Fast\nThe\u00a0ox.\n"},
            {"/entries/2026-12-20.md", "## Through the Fast\nNo\u00a0room.\n"},
            {"/confession-prep.md", "Ask Fr.\u00a0Thomas.\n"},
        };
        QVERIFY(QDir().mkpath(dir.path() + "/entries"));
        for (auto it = files.cbegin(); it != files.cend(); ++it)
            QVERIFY(write(dir.path() + it.key(), it.value()));
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        QVERIFY(!app.find("quoteCard")->property("compact").toBool());

        // Nor does The Day take the journal along to the day it opens on.
        app.backend.churchDay()->show("2026-12-20");
        app.window->setProperty("activeView", "day");
        QCOMPARE(app.find("fastWritingEditor")->property("text").toString(), QString("No room."));
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-23"));
        app.press(Qt::Key_K, Qt::ControlModifier);
        app.press(Qt::Key_Space);
        QVERIFY(app.find("confessionNotesEditor")->isVisible());

        app.press(Qt::Key_Q, Qt::ControlModifier);
        QTRY_VERIFY(!app.window->isVisible());
        for (auto it = files.cbegin(); it != files.cend(); ++it)
            QCOMPARE(read(dir.path() + it.key()), it.value());
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // Which calendar and fasts are shown is asked once, and seeing the question
    // writes nothing.
    void theCalendarIsAskedAboutOnce() {
        QTemporaryDir dir;
        const auto asked = [](TestWindow &app) { return app.find("practiceBanner")->isVisible(); };
        const auto files = [&dir] { return QDir(dir.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden); };
        {
            TestWindow app(dir.path(), QDate(2026, 12, 23));
            QVERIFY(app.isReady());
            QVERIFY(asked(app));
            QCOMPARE(app.find("practiceBanner")->property("text").toString(),
                     QString("Showing the New Calendar and the fasts of the Antiochian Archdiocese."));
            app.picture("first-opening");
            // It stands where the calendar is seen, and not over the settings.
            app.press(Qt::Key_G, Qt::ControlModifier);
            QVERIFY(asked(app));
            app.press(Qt::Key_Comma, Qt::ControlModifier);
            QVERIFY(!asked(app));
            app.press(Qt::Key_Escape);
            QVERIFY(asked(app));
        }
        QCOMPARE(files(), QStringList());
        // Not answered, it is asked again.
        {
            TestWindow app(dir.path(), QDate(2026, 12, 23));
            QVERIFY(app.isReady());
            QVERIFY(asked(app));
            app.click(app.find("keepPractice"));
            QVERIFY(!asked(app));
            QCOMPARE(app.window->property("activeView").toString(), QString("journal"));
            QCOMPARE(app.backend.calendarStyle(), QString("revised_julian"));
            QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
        }
        {
            TestWindow app(dir.path(), QDate(2026, 12, 23));
            QVERIFY(app.isReady());
            QVERIFY(!asked(app));
        }

        // "Change" leads to the choice, and is an answer too.
        QTemporaryDir other;
        {
            TestWindow app(other.path(), QDate(2026, 12, 23));
            QVERIFY(app.isReady());
            app.click(app.find("changePractice"));
            QCOMPARE(app.window->property("activeView").toString(), QString("settings"));
            QVERIFY(app.find("calendar_julian")->isVisible());
            app.press(Qt::Key_Escape);
            QVERIFY(!asked(app));
        }
        TestWindow app(other.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        QVERIFY(!asked(app));
    }

    // One who has used Nepsis before is asked too, about what they have chosen,
    // unless they choose in the settings first.
    void thoseWhoChoseBeforeAreAskedOnce() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/nepsis.json", R"({"calendarStyle": "julian", "archdiocese": "greek", "showStreaks": true})"));
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        QCOMPARE(app.find("practiceBanner")->property("text").toString(),
                 QString("Showing the Old Calendar and the fasts of the Greek Archdiocese."));
        // The choice that is already made can be made again.
        app.press(Qt::Key_Comma, Qt::ControlModifier);
        app.click(app.find("calendar_julian"));
        QVERIFY(app.backend.practiceConfirmed());
        QCOMPARE(app.backend.calendarStyle(), QString("julian"));
        QVERIFY(app.backend.showStreaks());
        app.press(Qt::Key_Escape);
        QVERIFY(!app.find("practiceBanner")->isVisible());
        Backend later(dir.path() + "/entries", QDate(2026, 12, 23));
        QVERIFY(later.practiceConfirmed());
        QCOMPARE(later.archdiocese(), QString("greek"));
    }

    // What the window says about files it leaves alone, and before it would
    // lose anything.
    void windowNeverHidesOrDropsWriting() {
        QTemporaryDir dir;
        const QString entries = dir.path() + "/entries";
        const QByteArray latin1("Caf\xe9 with Fr. Thomas.\n");
        QVERIFY(QDir().mkpath(entries));
        QVERIFY(write(entries + "/2026-12-22.md", latin1));
        QVERIFY(write(entries + "/2026-12-21.md", "Father Thomas said to begin again.\n\n## Morning\n\n### Gratitude\nSnow.\n"));
        QVERIFY(write(dir.path() + "/intercessions.md", latin1));
        TestWindow app(dir.path(), QDate(2026, 12, 22));
        QVERIFY(app.isReady());
        app.press(Qt::Key_1, Qt::ControlModifier);

        // A day that can't be read says so, and takes no writing.
        QVERIFY(app.find("fileProblemBanner")->isVisible());
        auto *editor = app.find("morningGratitudeEditor");
        editor->forceActiveFocus();
        app.type("lost words");
        QCOMPARE(editor->property("text").toString(), QString());
        QCOMPARE(read(entries + "/2026-12-22.md"), latin1);
        // So does a list, until the user has seen it.
        auto *notice = app.find("noticeBanner");
        QVERIFY(notice->isVisible());
        app.backend.dismissNotice();
        QVERIFY(!notice->isVisible());
        app.backend.intercessions()->add(QStringLiteral("living"), QStringLiteral("Anna"));
        QVERIFY(notice->isVisible());
        app.backend.dismissNotice();

        // What was written by hand is shown under the page.
        QVERIFY(!app.find("otherWriting")->isVisible());
        app.press(Qt::Key_Left, Qt::AltModifier);
        QVERIFY(!app.find("fileProblemBanner")->isVisible());
        QVERIFY(app.find("otherWriting")->isVisible());
        QCOMPARE(app.find("otherWriting")->property("text").toString(), QStringLiteral("Father Thomas said to begin again."));
        // It follows the last answer, with no blank space left for a taller tab.
        QQuickItem *last = app.find("morningIntentionEditor");
        const qreal gap = app.find("otherWriting")->mapToScene({}).y() - last->mapToScene({0, last->height()}).y();
        QVERIFY2(gap > 0 && gap < 120, qPrintable(QString::number(gap)));
        QCOMPARE(editor->property("text").toString(), QStringLiteral("Snow."));

        // Closing with a day that can't be saved asks first; Escape stays.
        app.press(Qt::Key_Left, Qt::AltModifier);
        editor->forceActiveFocus();
        app.type("Kept");
        QVERIFY(QDir(entries).rename(entries, dir.path() + "/moved"));
        QVERIFY(write(entries, "in the way"));
        auto *dialog = app.window->findChild<QObject *>("unsavedDialog");
        QVERIFY(dialog);
        app.press(Qt::Key_Q, Qt::ControlModifier);
        QTRY_VERIFY(dialog->property("opened").toBool());
        QVERIFY(app.window->isVisible());
        QVERIFY(app.find("saveErrorBanner")->isVisible());
        app.picture("unsaved-dialog");
        app.press(Qt::Key_Escape);
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QCOMPARE(editor->property("text").toString(), QStringLiteral("Kept"));

        // Once it can be saved, the same key saves and closes.
        QVERIFY(QFile::remove(entries));
        app.press(Qt::Key_Q, Qt::ControlModifier);
        QTRY_VERIFY(!app.window->isVisible());
        QVERIFY(read(entries + "/2026-12-20.md").contains("Kept"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // The settings page's new choices, and what follows from them.
    void windowFollowsTheFastsStreaksAndLanguage() {
        QTemporaryDir dir;
        const QString entries = dir.path() + "/entries";
        QVERIFY(QDir().mkpath(entries));
        QVERIFY(write(entries + "/2027-04-28.md", "## Morning\n\n### Gratitude\nRain.\n"));
        QVERIFY(write(entries + "/2027-04-29.md", "## Morning\n\n### Gratitude\nBread.\n"));
        TestWindow app(dir.path(), QDate(2027, 4, 29));
        QVERIFY(app.isReady());
        const auto text = [&](const char *name) {
            return app.find(name)->property("text").toString().replace(QChar(QChar::Nbsp), ' ');
        };
        QCOMPARE(text("liturgicalSummaryLabel"), QStringLiteral("Great & Holy Thursday  ·  Wine allowed"));
        QCOMPARE(app.backend.formatShortDate(QDate(2027, 4, 29)), QStringLiteral("Thu, Apr 29"));

        // Streaks stay out of sight until they are asked for.
        QCOMPARE(text("streakLabel"), QStringLiteral("Daily Watchfulness"));
        app.press(Qt::Key_M, Qt::ControlModifier);
        QVERIFY(!app.find("longestStreak")->isVisible());
        app.press(Qt::Key_Comma, Qt::ControlModifier);
        app.click(app.find("fastsOf_greek"));
        QCOMPARE(app.backend.archdiocese(), QStringLiteral("greek"));
        auto *streaks = app.find("showStreaks");
        QVERIFY(!streaks->property("checked").toBool());
        streaks->forceActiveFocus();
        app.press(Qt::Key_Space);
        QVERIFY(app.backend.showStreaks());
        QCOMPARE(text("streakLabel"), QStringLiteral("2 day streak"));
        app.press(Qt::Key_M, Qt::ControlModifier);
        QVERIFY(app.find("longestStreak")->isVisible());
        app.press(Qt::Key_Escape);
        QCOMPARE(text("liturgicalSummaryLabel"), QStringLiteral("Great & Holy Thursday  ·  Wine and oil allowed"));

        // Feasts, fasts and questions change with the desktop's language; the
        // day's file keeps its question in English.
        const QString question = app.backend.reflectionPrompt();
        QVERIFY(Patristics::reflectionPrompts().contains(question));
        QVERIFY(write(dir.path() + "/language", "de\n"));
        QTRY_COMPARE(text("liturgicalSummaryLabel"),
                     QStringLiteral("Zz Great & Holy Thursday  ·  Zz Wine and oil allowed"));
        QVERIFY(app.backend.reflectionPrompt() != question);
        QCOMPARE(app.backend.formatShortDate(QDate(2027, 4, 29)), QStringLiteral("Do., 29. Apr."));
        app.backend.setReflectionBody(QStringLiteral("Quiet."));
        QVERIFY(app.backend.saveNow());
        QVERIFY(read(entries + "/2027-04-29.md").contains(question.toUtf8()));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void windowShowsWhatASecondStartAskedFor() {
        QTemporaryDir dir;
        TestWindow app(dir.path(), QDate(2026, 12, 22));
        QVERIFY(app.isReady());
        const auto ask = [&](const QVariantMap &request) {
            QVERIFY(QMetaObject::invokeMethod(app.window, "openRequest", Q_ARG(QVariant, request)));
        };
        ask({{"date", ""}, {"view", "patterns"}, {"mode", -1}});
        QCOMPARE(app.window->property("activeView").toString(), QStringLiteral("patterns"));
        // Started without a wish, it only comes forward.
        ask({{"date", ""}, {"view", ""}, {"mode", -1}});
        QCOMPARE(app.window->property("activeView").toString(), QStringLiteral("patterns"));
        ask({{"date", "2026-12-20"}, {"view", "journal"}, {"mode", 1}});
        QCOMPARE(app.window->property("activeView").toString(), QStringLiteral("journal"));
        QCOMPARE(app.window->property("mode").toInt(), 1);
        QCOMPARE(app.backend.currentDateIso(), QStringLiteral("2026-12-20"));
        // The Day is today's unless another is named, and leaves the journal be.
        ask({{"date", ""}, {"view", "day"}, {"mode", -1}});
        QCOMPARE(app.window->property("activeView").toString(), QStringLiteral("day"));
        QCOMPARE(app.backend.churchDay()->dateIso(), QStringLiteral("2026-12-22"));
        ask({{"date", "2027-05-02"}, {"view", "day"}, {"mode", -1}});
        QCOMPARE(app.backend.churchDay()->dateIso(), QStringLiteral("2027-05-02"));
        QCOMPARE(app.backend.currentDateIso(), QStringLiteral("2026-12-20"));

        // A copy can be made and put back from the settings page.
        app.backend.setMorningGratitude(QStringLiteral("Before."));
        app.press(Qt::Key_Comma, Qt::ControlModifier);
        app.backend.backUpNow();
        QTRY_VERIFY(app.find("putBack_0"));
        app.backend.setMorningGratitude(QStringLiteral("After."));
        QVERIFY(app.backend.saveNow());
        auto *flick = app.find("putBack_0");
        QVERIFY(flick->isEnabled());
        QMetaObject::invokeMethod(flick, "clicked");
        auto *confirm = app.find("confirmPutBack_0");
        QVERIFY(confirm && confirm->isVisible());
        app.picture("put-back");
        QMetaObject::invokeMethod(confirm, "clicked");
        QTRY_COMPARE(app.backend.morningGratitude(), QStringLiteral("Before."));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // Left to guess, Qt takes such words for markup and shows something else, or
    // fetches a picture that they name.
    void whatTheUserWroteIsShownAsItStands() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkdir("entries"));
        QVERIFY(write(dir.path() + "/entries/2025-12-23.md", "## Morning\n\n### Gratitude\n<i>a memory</i>\n"));
        QVERIFY(write(dir.path() + "/entries/2026-12-22.md",
                      "---\nevening_states: [<i>a state</i>]\nevening_thoughts: [<i>a thought</i>]\n---\n\n"
                      "## Morning\n\n### Watchfulness\n<i>a guard</i>\n\n## Evening\n\n### Examination\n<i>a failing</i>\n"));
        QVERIFY(write(dir.path() + "/entries/2026-12-23.md",
                      "---\nquote_text: \"<i>a saying</i>\"\nquote_author: \"<i>an elder</i>\"\nquote_source: \"<i>a letter</i>\"\n---\n\n"
                      "<i>by hand</i>\n\n## Morning\n\n### Gratitude\n<i>a gift</i>\n"));
        QVERIFY(write(dir.path() + "/intercessions.md",
                      "## For the Living\n\n- <i>a name</i> — <i>a note</i> [name day: 12-23]\n"));
        QVERIFY(write(dir.path() + "/custom-quotes.md", "- \"<i>my saying</i>\" — <i>my elder</i> (<i>my source</i>)\n"));
        QVERIFY(write(dir.path() + "/confession-prep.md", "<i>my notes</i>\n"));
        QVERIFY(write(dir.path() + "/nepsis.json", "{\"customPrompts\": {\"morningGratitude\": \"<i>my question</i>\"}}"));

        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        app.window->setProperty("mode", 0);
        app.backend.setIncludeMorningWatchfulness(true);
        QString met;
        QStringList guessed;
        const std::function<void(const QString &, QQuickItem *)> look = [&](const QString &view, QQuickItem *in) {
            const QString shown = in->property("text").toString();
            if (shown.contains(QStringLiteral("<i>")) && in->property("textFormat").isValid()) {
                met += shown + '\n';
                if (in->property("textFormat").toInt() != Qt::PlainText)
                    guessed << view + ": " + shown;
            }
            for (QQuickItem *child : in->childItems()) {
                if (child->isVisible())
                    look(view, child);
            }
        };
        for (const QString view : {"journal", "day", "intercessions", "confession", "patterns", "settings"}) {
            QMetaObject::invokeMethod(app.window, "showView", Q_ARG(QVariant, view));
            app.find("confessionView")->setProperty("covered", false);
            app.find("confessionView")->setProperty("gatheredShown", true);
            QVERIFY(QQuickTest::qWaitForPolish(app.window));
            look(view, app.window->contentItem());
        }
        QVERIFY2(guessed.isEmpty(), qPrintable('\n' + guessed.join('\n')));
        for (const char *words : {"a memory", "a state", "a thought", "a guard", "a failing", "a saying", "an elder", "a letter", "by hand", "a gift",
                                  "a name", "a note", "my saying", "my elder", "my source", "my notes", "my question"})
            QVERIFY2(met.contains(QStringLiteral("<i>%1</i>").arg(QLatin1String(words))), words);
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void theDayOpensFromEverywhereAndKeepsItsDate() {
        QTemporaryDir dir;
        TestWindow app(dir.path(), QDate(2026, 12, 22));
        QVERIFY(app.isReady());
        QVERIFY(app.resize({1200, 900}));
        const auto view = [&] { return app.window->property("activeView").toString(); };
        const auto text = [&](const char *name) {
            auto *label = app.find(name);
            return label ? label->property("text").toString().replace(QChar(QChar::Nbsp), ' ') : QStringLiteral("(missing)");
        };
        const auto title = [&] { return app.find("dayHeader")->property("title").toString(); };
        const auto isShown = [&](const char *name) { return app.find(name) && app.find(name)->isVisible(); };

        QCOMPARE(text("appointedReadingsLabel"), QStringLiteral("Hebrews 9:8–23  ·  Mark 10:2–12"));
        // From the keyboard, the sidebar, and the two lines above the saying.
        app.press(Qt::Key_G, Qt::ControlModifier);
        QCOMPARE(view(), QStringLiteral("day"));
        QCOMPARE(title(), QStringLiteral("Anastasia the Great Martyr"));
        QCOMPARE(text("dayFast"), QStringLiteral("Strict fast"));
        QVERIFY(text("dayFastNote").endsWith("ask your priest how to keep it."));
        QCOMPARE(text("readingReference_0"), QStringLiteral("Hebrews 9:8–23"));
        QCOMPARE(text("readingReference_1"), QStringLiteral("Mark 10:2–12"));
        app.press(Qt::Key_Escape);
        QCOMPARE(view(), QStringLiteral("journal"));
        QVERIFY(!app.find("dayHeader"));
        for (const char *line : {"liturgicalSummaryLabel", "appointedReadingsLabel"}) {
            app.click(item(app.find(line), "words"));
            QCOMPARE(view(), QStringLiteral("day"));
            app.press(Qt::Key_G, Qt::ControlModifier);
            QCOMPARE(view(), QStringLiteral("journal"));
        }
        app.click(app.find("navDay"));
        QCOMPARE(view(), QStringLiteral("day"));

        // It looks ahead, where the journal can't follow.
        QVERIFY(!isShown("todayButton") && isShown("writeOnThisDay"));
        app.press(Qt::Key_Right, Qt::AltModifier);
        app.click(app.find("nextDayButton"));
        QCOMPARE(app.backend.churchDay()->dateIso(), QStringLiteral("2026-12-24"));
        QCOMPARE(app.backend.currentDateIso(), QStringLiteral("2026-12-22"));
        QCOMPARE(title(), QStringLiteral("Eve of the Nativity"));
        QVERIFY(isShown("todayButton") && !isShown("writeOnThisDay"));
        app.click(app.find("day_26"));
        QCOMPARE(app.backend.churchDay()->dateIso(), QStringLiteral("2026-12-25"));
        QCOMPARE(view(), QStringLiteral("day"));
        QCOMPARE(title(), QStringLiteral("Nativity of Christ"));
        QCOMPARE(text("dayFast"), QStringLiteral("No fast"));
        QVERIFY(!text("dayFastNote").contains("priest"));
        app.click(app.find("todayButton"));
        QVERIFY(app.backend.churchDay()->isToday());

        // From a day that has come, a step to its page in the journal.
        app.press(Qt::Key_Left, Qt::AltModifier);
        QTRY_VERIFY(isShown("writeOnThisDay"));
        app.press(Qt::Key_End);
        auto *flick = app.find("mainFlick");
        QTRY_COMPARE(flick->property("contentY").toReal(), flick->property("contentHeight").toReal() - flick->height());
        app.click(app.find("writeOnThisDay"));
        QCOMPARE(view(), QStringLiteral("journal"));
        QCOMPARE(app.backend.currentDateIso(), QStringLiteral("2026-12-21"));
        // There the days to come are still out of reach, and The Day opens on
        // the journal's own.
        app.click(app.find("day_26"));
        QCOMPARE(app.backend.currentDateIso(), QStringLiteral("2026-12-21"));
        app.press(Qt::Key_M, Qt::ControlModifier);
        app.click(app.find("day_20"));
        QCOMPARE(view(), QStringLiteral("journal"));
        QCOMPARE(app.backend.currentDateIso(), QStringLiteral("2026-12-19"));
        app.press(Qt::Key_G, Qt::ControlModifier);
        QCOMPARE(app.backend.churchDay()->dateIso(), QStringLiteral("2026-12-19"));

        // It follows the settings and the desktop's language.
        app.backend.setCalendarStyle(Liturgical::calendarStyleKey(CalendarStyle::OldCalendar));
        QCOMPARE(text("dayChurchDate"), QStringLiteral("December 6 on the Old Calendar"));
        QVERIFY(write(dir.path() + "/language", "de\n"));
        QTRY_COMPARE(text("dayChurchDate"), QStringLiteral("Zz 6. Dezember on the Old Calendar"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // On a day of the fast the journal's page names the Father who is read, and leads
    // to his words, with a place under them to write.
    void theFastIsReadAndWrittenOnTheDay() {
        Browser browser;
        QTemporaryDir dir;
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        QVERIFY(app.resize({1000, 700}));
        const OpenDay day(app);
        const auto text = [&app](const QString &name) { return app.find(name)->property("text").toString(); };
        const Passage reading = ThroughTheFast::reading(Liturgical::dayInfo({2026, 12, 23})).value_or(Passage());

        QCOMPARE(text("fastReadingLabel"), "Through the fast: " + reading.from);
        QVERIFY(!day.isShown("throughTheFastEditor"));
        app.click(item(app.find("fastReadingLabel"), "words"));
        QCOMPARE(day.view(), QString("day"));
        // His words begin at the top of the window, and not the page.
        QTRY_VERIFY(day.scrolled() > 200 && (qAbs(day.below("fastReadingEyebrow") - 28) < 1 || qAbs(day.scrolled() - day.end()) < 1));
        QVERIFY(day.below("fastReadingEyebrow") > 27 && day.below("fastReadingEyebrow") < day.sheet->height() / 2);
        QCOMPARE(text("fastReadingEyebrow"), QString("THROUGH THE FAST  \u00b7  DAY 39 OF 40"));
        QCOMPARE(text("fastReadingFrom"), reading.from);
        QTextDocument words;
        words.setHtml(text("fastReadingText"));
        QCOMPARE(words.toPlainText(), reading.text);
        QCOMPARE(text("fastReadingReference"), reading.reference);
        app.click(item(app.find("fastReadingReference"), "words"));
        QCOMPARE(browser.pages, QList<QUrl>{QUrl(reading.link)});
        QVERIFY(day.isShown("fastWritingEditor"));
        QCOMPARE(blankLines(app.find("dayView")), QStringList());
        app.picture("fast-reading");

        // Tab takes the pen. What is typed then turns no page, up to the end of it.
        QVERIFY(day.takePen());
        const qreal at = day.scrolled();
        app.type("The manger is ");
        app.press(Qt::Key_Home);
        app.press(Qt::Key_Down);
        app.press(Qt::Key_End);
        app.press(Qt::Key_PageUp);
        app.press(Qt::Key_Down);
        app.press(Qt::Key_End);
        app.type("low.");
        QTest::qWait(200);
        QCOMPARE(day.written(), QString("The manger is low."));
        QCOMPARE(day.scrolled(), at);
        QCOMPARE(app.backend.throughTheFast(), QString("The manger is low."));
        QCOMPARE(text("footerHint"), QString("Esc Back to Reading  \u00b7  F1 Shortcuts"));
        app.picture("fast-writing");
        // The page follows the pen down, however much is written.
        for (int i = 0; i < 12; ++i)
            app.press(Qt::Key_Return);
        QVERIFY(QQuickTest::qWaitForPolish(app.window));
        const qreal foot = day.editor()->property("cursorRectangle").toRectF().bottom() + day.below("fastWritingEditor");
        QVERIFY2(foot > 0 && foot < day.sheet->height(), qPrintable(QString::number(foot)));
        for (int i = 0; i < 12; ++i)
            app.press(Qt::Key_Backspace);
        QCOMPARE(day.written(), QString("The manger is low."));
        // Escape puts it down, and then the page is read again.
        app.press(Qt::Key_Escape);
        QCOMPARE(day.view(), QString("day"));
        QVERIFY(!day.editor()->hasActiveFocus());
        QCOMPARE(text("footerHint"), QString("Space Read On  \u00b7  F1 Shortcuts"));
        app.type("x");
        app.press(Qt::Key_Home);
        QTRY_COMPARE(day.scrolled(), 0.0);
        QCOMPARE(day.written(), QString("The manger is low."));
        app.press(Qt::Key_Escape);
        QCOMPARE(day.view(), QString("journal"));
        QTRY_VERIFY(read(dir.path() + "/entries/2026-12-23.md").contains("## Through the Fast\n\nThe manger is low.\n"));

        // Outside the fasts there is nothing of it, and before its day nowhere to write.
        app.press(Qt::Key_G, Qt::ControlModifier);
        app.press(Qt::Key_Right, Qt::AltModifier);
        QCOMPARE(day.shown(), QString("2026-12-24"));
        QVERIFY(day.isShown("fastReadingText") && !day.isShown("fastWritingEditor"));
        app.press(Qt::Key_Right, Qt::AltModifier);
        QVERIFY(!day.isShown("fastReadingText") && !day.isShown("fastWritingEditor"));
        app.backend.churchDay()->show("2026-11-14");
        QVERIFY(!day.isShown("fastReadingText") && !day.isShown("fastWritingEditor"));
        app.press(Qt::Key_Escape);
        app.backend.selectDate("2026-11-14");
        QVERIFY(!day.isShown("fastReadingLabel"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // Whatever day the journal is on, what is written on The Day goes to the day it
    // shows, and the page stays where it is.
    void anotherDayOfTheFastIsWrittenOn() {
        QTemporaryDir dir;
        const QString entries = dir.path() + "/entries/";
        QVERIFY(QDir().mkpath(entries));
        QVERIFY(write(entries + "2026-12-20.md", "## Through the Fast\nThe star.\n\n## Morning\n\n### Gratitude\nSnow.\n"));
        QVERIFY(write(entries + "2026-12-18.md", "Caf\xe9.\n"));
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        QVERIFY(app.resize({1000, 640}));
        const OpenDay day(app);
        app.press(Qt::Key_1, Qt::ControlModifier);
        app.find("morningGratitudeEditor")->forceActiveFocus();
        app.type("Bread.");
        app.press(Qt::Key_G, Qt::ControlModifier);
        app.click(app.find("day_21"));
        QCOMPARE(day.shown(), QString("2026-12-20"));
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-23"));
        QCOMPARE(day.written(), QString("The star."));

        QVERIFY(day.takePen());
        QVERIFY(day.scrolled() > 100);
        const qreal at = day.scrolled();
        app.press(Qt::Key_End, Qt::ControlModifier);
        app.type(" And an ox.");
        QCOMPARE(day.written(), QString("The star. And an ox."));
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-20"));
        QTest::qWait(250);
        QCOMPARE(day.scrolled(), at);
        QVERIFY(day.editor()->hasActiveFocus());
        QVERIFY(read(entries + "2026-12-23.md").contains("Bread."));
        // Turning the page puts the pen down.
        app.press(Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(day.scrolled(), 0.0);
        QVERIFY(!day.editor()->hasActiveFocus());
        app.type("x");
        QCOMPARE(day.written(), QString());
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-20"));
        QVERIFY(app.backend.saveNow());
        const QByteArray saved = read(entries + "2026-12-20.md");
        QVERIFY2(saved.contains("## Through the Fast\n\nThe star. And an ox.\n") && saved.contains("Snow."), saved.constData());

        // A day whose file can't be read takes nothing, and says why.
        app.press(Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(day.shown(), QString("2026-12-18"));
        QVERIFY(!day.isShown("fileProblemBanner"));
        QVERIFY(day.takePen());
        app.type("gone");
        QCOMPARE(day.written(), QString());
        QVERIFY(day.isShown("fileProblemBanner") && !day.editor()->isEnabled());
        app.press(Qt::Key_Right, Qt::AltModifier);
        QVERIFY(!day.isShown("fileProblemBanner") && day.editor()->isEnabled());

        // Nor does one that was changed elsewhere a moment ago: it shows the change.
        app.press(Qt::Key_Right, Qt::AltModifier);
        QCOMPARE(day.shown(), QString("2026-12-20"));
        QVERIFY(day.takePen());
        QVERIFY(write(entries + "2026-12-20.md", "## Through the Fast\nThe star, and the ox.\n"));
        app.type("M");
        QCOMPARE(day.written(), QString("The star, and the ox."));
        // While it is being written, the choice between the two is asked for here.
        app.press(Qt::Key_End, Qt::ControlModifier);
        app.type(" Mine.");
        QVERIFY(write(entries + "2026-12-20.md", "## Through the Fast\nTheirs.\n"));
        app.press(Qt::Key_S, Qt::ControlModifier);
        QVERIFY(app.backend.externalConflict());
        QVERIFY(day.isShown("externalConflictBanner"));
        app.press(Qt::Key_Left, Qt::AltModifier);
        QVERIFY(!day.isShown("externalConflictBanner"));
        app.press(Qt::Key_Right, Qt::AltModifier);
        QVERIFY(day.isShown("externalConflictBanner"));
        app.backend.reloadFromDisk();
        QCOMPARE(day.written(), QString("Theirs."));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // Words of a passage can be marked and copied while the pen is in the writing,
    // and midnight doesn't take the page from under it.
    void thePenAndThePageOfTheDay() {
        QTemporaryDir dir;
        TestWindow app(dir.path(), QDate(2026, 12, 22));
        QVERIFY(app.isReady());
        QVERIFY(app.resize({1000, 640}));
        const OpenDay day(app);
        app.press(Qt::Key_G, Qt::ControlModifier);
        QVERIFY(day.takePen());
        app.type("Late");
        auto *words = app.find("fastReadingText");
        QMetaObject::invokeMethod(words, "select", Q_ARG(int, 0), Q_ARG(int, 9));
        const QString marked = words->property("selectedText").toString();
        QCOMPARE(marked.size(), 9);
        app.press(Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), marked);
        // Of the passage and the readings, only one is marked at a time.
        QMetaObject::invokeMethod(app.find("readingText_0"), "select", Q_ARG(int, 3), Q_ARG(int, 15));
        QCOMPARE(words->property("selectedText").toString(), QString());

        // A click on the bare page puts the pen down here too.
        QVERIFY(day.takePen());
        QTest::mouseClick(app.window, Qt::LeftButton, {}, day.sheet->mapToScene({10, day.sheet->height() / 2}).toPoint());
        QVERIFY(!day.editor()->hasActiveFocus());

        QVERIFY(day.takePen());
        const qreal at = day.scrolled();
        app.backend.refreshToday(QDate(2026, 12, 23));
        QCOMPARE(day.shown(), QString("2026-12-22"));
        QVERIFY(day.editor()->hasActiveFocus());
        app.press(Qt::Key_End, Qt::ControlModifier);
        app.type(" snow.");
        QCOMPARE(day.written(), QString("Late snow."));
        QTest::qWait(250);
        QCOMPARE(day.scrolled(), at);
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-22"));
        // Once it is put down, the next midnight turns the page of today.
        app.press(Qt::Key_Escape);
        app.press(Qt::Key_T, Qt::ControlModifier);
        QCOMPARE(day.shown(), QString("2026-12-23"));
        app.backend.refreshToday(QDate(2026, 12, 24));
        QCOMPARE(day.shown(), QString("2026-12-24"));
        // The search keeps the keyboard, whichever page is turned to.
        app.press(Qt::Key_F, Qt::ControlModifier);
        app.type("sn");
        app.press(Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(day.shown(), QString("2026-12-23"));
        app.type("ow");
        QCOMPARE(app.backend.searchQuery(), QString("snow"));
        app.press(Qt::Key_Escape);
        app.press(Qt::Key_T, Qt::ControlModifier);
        // Closing The Day with the pen in hand puts it down as well.
        QVERIFY(day.takePen());
        app.press(Qt::Key_K, Qt::ControlModifier);
        app.backend.refreshToday(QDate(2026, 12, 25));
        QCOMPARE(day.shown(), QString("2026-12-25"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // What was written on The Day stands at the foot of the day's own page, on each
    // of its three tabs, and can be written on there.
    void theFastsWritingIsOnTheJournalsPage() {
        QTemporaryDir dir;
        const QString entries = dir.path() + "/entries/";
        QVERIFY(QDir().mkpath(entries));
        QVERIFY(write(entries + "2026-12-23.md", "By hand.\n\n## Through the Fast\nThe manger.\n"));
        QVERIFY(write(entries + "2026-10-01.md", "## Through the Fast\nOut of its season.\n"));
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        QVERIFY(app.resize({1000, 640}));
        const OpenDay day(app);
        auto *foot = app.find("throughTheFastEditor");
        QVERIFY(foot);
        const auto written = [foot] { return foot->property("text").toString(); };
        for (const int tab : {Qt::Key_3, Qt::Key_2, Qt::Key_1}) {
            app.press(tab, Qt::ControlModifier);
            QVERIFY(foot->isVisible());
        }
        QCOMPARE(written(), QString("The manger."));
        // It comes after the day's own questions and before what was added by hand.
        QVERIFY(QQuickTest::qWaitForPolish(app.window));
        QVERIFY(day.below("morningIntentionEditor") < day.below("throughTheFastEditor"));
        QVERIFY(day.below("throughTheFastEditor") < day.below("otherWriting"));

        // Written on in either place, it is the same.
        foot->forceActiveFocus();
        app.press(Qt::Key_End, Qt::ControlModifier);
        app.type(" Low.");
        QCOMPARE(app.backend.fastWriting(), QString("The manger. Low."));
        QCOMPARE(blankLines(app.find("throughTheFast")), QStringList());
        // Out of sight, the saying has no need to step back.
        QVERIFY(day.scrolled() > app.find("quoteCard")->height() && !app.find("quoteCard")->property("compact").toBool());
        app.picture("fast-foot");
        app.click(app.find("throughTheFastAction"));
        QCOMPARE(day.view(), QString("day"));
        QTRY_VERIFY(day.scrolled() > 200);
        QVERIFY(day.below("fastReadingEyebrow") > 27 && day.below("fastReadingEyebrow") < day.sheet->height() / 2);
        QCOMPARE(day.written(), QString("The manger. Low."));
        QVERIFY(day.takePen());
        app.press(Qt::Key_End, Qt::ControlModifier);
        app.type(" Warm.");
        app.press(Qt::Key_Escape);
        app.press(Qt::Key_Escape);
        QCOMPARE(day.view(), QString("journal"));
        QCOMPARE(written(), QString("The manger. Low. Warm."));

        // Where both are in view, the saying steps back for this writing as well.
        auto *saying = app.find("quoteCard");
        QVERIFY(app.resize({1000, 1600}));
        QVERIFY(QQuickTest::qWaitForPolish(app.window));
        foot->forceActiveFocus();
        QVERIFY(!saying->property("compact").toBool());
        app.press(Qt::Key_End, Qt::ControlModifier);
        app.type(" Bare.");
        QVERIFY(saying->property("compact").toBool());
        app.press(Qt::Key_Escape);
        QVERIFY(!saying->property("compact").toBool());
        QVERIFY(app.resize({1000, 640}));

        // Emptied, it stays under the pen, and goes with it.
        foot->forceActiveFocus();
        app.press(Qt::Key_A, Qt::ControlModifier);
        app.press(Qt::Key_Delete);
        QVERIFY(foot->isVisible() && app.backend.throughTheFast().isEmpty());
        app.type("Again.");
        QCOMPARE(app.backend.throughTheFast(), QString("Again."));
        app.press(Qt::Key_A, Qt::ControlModifier);
        app.type(" ");
        app.press(Qt::Key_Escape);
        QVERIFY(!foot->isVisible());
        QVERIFY(app.backend.saveNow());
        QVERIFY(!read(entries + "2026-12-23.md").contains("Fast"));

        // The search finds it there. On a day outside the fast it is shown all the
        // same, with no reading to lead to.
        app.press(Qt::Key_F, Qt::ControlModifier);
        app.type("season");
        QTRY_VERIFY(app.find("entry_2026-10-01"));
        app.click(app.find("entry_2026-10-01"));
        QCOMPARE(app.backend.currentDateIso(), QString("2026-10-01"));
        QTRY_VERIFY(foot->isVisible() && day.below("throughTheFastEditor") > 0
                    && day.below("throughTheFastEditor") < day.sheet->height() - foot->height());
        QCOMPARE(written(), QString("Out of its season."));
        QVERIFY(!app.find("throughTheFastAction")->isVisible());
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void theDayIsReadFromTheKeyboard() {
        QTemporaryDir dir;
        TestWindow app(dir.path(), QDate(2026, 12, 22));
        QVERIFY(app.isReady());
        QVERIFY(app.resize({1000, 600}));
        // What is typed after leaving the page doesn't end up on it.
        auto *editor = app.find("morningGratitudeEditor");
        app.press(Qt::Key_1, Qt::ControlModifier);
        editor->forceActiveFocus();
        app.type("Snow");
        app.press(Qt::Key_G, Qt::ControlModifier);
        app.type("fall x");
        QCOMPARE(editor->property("text").toString(), QStringLiteral("Snow"));

        auto *flick = app.find("mainFlick");
        const auto at = [&] { return flick->property("contentY").toReal(); };
        const auto bottom = [&] { return flick->property("contentHeight").toReal() - flick->height(); };
        app.press(Qt::Key_Home);
        QTRY_COMPARE(at(), 0.0);
        QTRY_VERIFY(bottom() > flick->height());
        app.press(Qt::Key_Space);
        QTRY_COMPARE(at(), flick->height() * 0.85);
        app.press(Qt::Key_Down);
        QTRY_VERIFY(at() > flick->height() * 0.85 + 40);
        app.press(Qt::Key_Space, Qt::ShiftModifier);
        app.press(Qt::Key_PageUp);
        QTRY_COMPARE(at(), 0.0);
        app.press(Qt::Key_End);
        QTRY_COMPARE(at(), bottom());
        // Another day begins at its top.
        app.press(Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(at(), 0.0);

        // The sidebar's search still takes a space.
        app.press(Qt::Key_F, Qt::ControlModifier);
        app.type("a b");
        QCOMPARE(app.find("searchField")->property("text").toString(), QStringLiteral("a b"));
        QCOMPARE(at(), 0.0);
        // Escape closes the search first, which then hears nothing more.
        app.press(Qt::Key_Escape);
        QCOMPARE(app.window->property("activeView").toString(), QStringLiteral("day"));
        app.type("x");
        QCOMPARE(app.find("searchField")->property("text").toString(), QString());

        // A verse can be marked and copied, from one passage at a time.
        auto *epistle = app.find("readingText_0"), *gospel = app.find("readingText_1");
        const auto selected = [](QQuickItem *words) { return words->property("selectedText").toString(); };
        QMetaObject::invokeMethod(epistle, "select", Q_ARG(int, 3), Q_ARG(int, 15));
        QCOMPARE(selected(epistle).size(), 12);
        const QString verse = selected(epistle);
        app.press(Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), verse);
        QMetaObject::invokeMethod(gospel, "select", Q_ARG(int, 4), Q_ARG(int, 9));
        QCOMPARE(selected(epistle), QString());
        app.press(Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), selected(gospel));

        app.press(Qt::Key_Escape);
        QCOMPARE(app.window->property("activeView").toString(), QStringLiteral("journal"));
        QCOMPARE(editor->property("text").toString(), QStringLiteral("Snow"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void sourcesOpenTheirPages() {
        Browser browser;
        QTemporaryDir dir;
        TestWindow app(dir.path(), QDate(2026, 7, 21));
        QVERIFY(app.isReady());

        // The line under a saying opens the page it stands on.
        auto *reference = app.find("quoteSourceLabel");
        QVERIFY(reference && reference->isVisible());
        QCOMPARE(reference->property("text").toString(), app.backend.quoteSource());
        app.click(item(reference, "words"));
        QCOMPARE(browser.pages, QList<QUrl>{QUrl(app.backend.quoteLink())});
        browser.pages.clear();
        // One of the user's own names its source, and has no page to open.
        app.backend.addCustomQuote(QStringLiteral("Refuse to hurry."), QStringLiteral("Fr. Nicholas"), QStringLiteral("Homily"));
        for (int i = 0; i < 5 && app.backend.quoteAuthor() != "Fr. Nicholas"; ++i)
            app.press(Qt::Key_R, Qt::ControlModifier);
        QCOMPARE(reference->property("text").toString(), QStringLiteral("Homily"));
        app.click(item(reference, "words"));
        QVERIFY(browser.pages.isEmpty());

        // The settings list every source, tall enough here to see them all.
        QVERIFY(app.resize({1140, 5900}));
        app.press(Qt::Key_Comma, Qt::ControlModifier);
        QVERIFY(!app.find("sourcesList"));
        auto *toggle = app.find("sourcesToggle");
        QVERIFY(toggle);
        QTRY_COMPARE(app.window->contentItem()->height(), 5900.0);
        app.click(toggle);
        QTRY_VERIFY(app.find("sourcesList"));
        app.picture("sources");
        int known = 0;
        for (const QVariantList &sources : {app.backend.quotedBooks(), QVariantList{app.backend.thoughtsBook()}, app.backend.iconSources()}) {
            for (const QVariant &value : sources) {
                const QVariantMap source = value.toMap();
                const QString author = source.value("author").toString();
                const QString name = (author.isEmpty() ? QString() : author + " · ") + source.value("title").toString();
                auto *row = app.find("source_" + name);
                QVERIFY2(row, qPrintable(name));
                app.click(item(row, "words"));
                QVERIFY2(browser.pages == QList<QUrl>{QUrl(source.value("link").toString())}, qPrintable(name));
                browser.pages.clear();
                ++known;
            }
        }
        // So do the Bibles, the calendars and the typeface, which the window lists itself.
        QList<QQuickItem *> rows;
        const std::function<void(QQuickItem *)> gather = [&](QQuickItem *within) {
            for (QQuickItem *child : within->childItems()) {
                if (child->objectName().startsWith("source_"))
                    rows << child;
                gather(child);
            }
        };
        gather(app.find("sourcesList"));
        QCOMPARE(rows.size(), known + 13);
        for (QQuickItem *row : std::as_const(rows)) {
            app.click(item(row, "words"));
            QVERIFY2(browser.pages.size() == 1 && browser.pages.first().scheme() == "https", qPrintable(row->objectName()));
            browser.pages.clear();
        }
        app.click(toggle);
        QTRY_VERIFY(!app.find("sourcesList"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // From the search to the words themselves, by hand and from the keyboard.
    void theSearchLeadsToThePassage() {
        QTemporaryDir dir;
        TestWindow app(dir.path(), QDate(2026, 12, 22));
        app.backend.confirmPractice(); // the banner would take some of the window
        QVERIFY(app.isReady());
        QVERIFY(app.resize({1000, 640}));
        QString pages;
        for (int i = 0; i < 40; ++i)
            pages += QString("The road was long and white, and we said little.\n\n");
        const auto writeOn = [&app](const QString &day, void (Backend::*answer)(const QString &), const QString &text) {
            app.backend.selectDate(day);
            (app.backend.*answer)(text);
            return app.backend.saveNow();
        };
        QVERIFY(writeOn("2026-12-10", &Backend::setReflectionBody, pages + "Then a lantern at the gate.\n\n" + pages));
        QVERIFY(writeOn("2026-12-11", &Backend::setEveningEntrusting, "The lantern, left burning."));
        QVERIFY(writeOn("2026-12-12", &Backend::setMorningGratitude, "Lantern light on the quay."));
        QVERIFY(writeOn("2026-12-12", &Backend::setEveningExamination, pages));
        app.press(Qt::Key_T, Qt::ControlModifier);
        app.press(Qt::Key_1, Qt::ControlModifier);

        auto *flick = app.find("mainFlick");
        const auto mode = [&app] { return app.window->property("mode").toInt(); };
        // Where a word stands in an editor, and whether that is in sight.
        const auto inSight = [&](const char *name, const QString &word) {
            auto *editor = app.find(name);
            QRectF place;
            QMetaObject::invokeMethod(editor, "positionToRectangle", Q_RETURN_ARG(QRectF, place),
                                      Q_ARG(int, int(editor->property("text").toString().indexOf(word))));
            const QRectF seen = editor->mapRectToItem(flick, place);
            return editor->isVisible() && seen.top() > 0 && seen.bottom() < flick->height();
        };

        app.press(Qt::Key_F, Qt::ControlModifier);
        app.type("LANTERN");
        QTRY_VERIFY(app.find("entry_2026-12-10"));
        QVERIFY(!app.find("entry_2026-12-22"));
        const auto passage = [&](const QString &day) { return item(app.find("entry_" + day), "passage"); };
        QTRY_VERIFY(passage("2026-12-10")->isVisible());
        QVERIFY(passage("2026-12-11")->property("text").toString().contains(">lantern</font></b>, left burning."));
        QVERIFY(passage("2026-12-10")->property("lineCount").toInt() > 1);
        QVERIFY(passage("2026-12-10")->height() > passage("2026-12-12")->height());
        app.picture("search");
        // A click opens the page they are on, however far down it they stand.
        app.click(app.find("entry_2026-12-10"));
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-10"));
        QCOMPARE(mode(), 2);
        QTRY_VERIFY(inSight("reflectionEditor", "lantern"));
        QVERIFY(flick->property("contentY").toReal() > 1000);
        app.picture("search-opened");
        // Words that are in sight from the top leave the page there.
        app.click(app.find("entry_2026-12-12"));
        QCOMPARE(mode(), 0);
        QTRY_VERIFY(inSight("morningGratitudeEditor", "Lantern"));
        QTRY_VERIFY(!app.window->property("onceLaidOut").value<QJSValue>().isCallable() && QQuickTest::qWaitForPolish(app.window));
        QCOMPARE(flick->property("contentY").toReal(), 0.0);

        // The same with the arrows and Enter, and the search keeps the keyboard.
        auto *search = app.find("searchField");
        search->forceActiveFocus();
        app.press(Qt::Key_Return);
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-12"));
        app.press(Qt::Key_Down);
        app.press(Qt::Key_Down);
        app.press(Qt::Key_Down);
        app.press(Qt::Key_Return);
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-10"));
        app.press(Qt::Key_Up);
        app.press(Qt::Key_Return);
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-11"));
        QCOMPARE(mode(), 1);
        QVERIFY(search->hasActiveFocus());
        app.press(Qt::Key_Backspace); // "lanter" finds the same days, from the first
        app.press(Qt::Key_Down);
        app.press(Qt::Key_Return);
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-12"));
        app.type("N");
        // Other words begin at the top of their list again, also over The Day,
        // whose page the arrows turn when nothing is being looked for.
        app.press(Qt::Key_G, Qt::ControlModifier);
        app.press(Qt::Key_F, Qt::ControlModifier);
        app.type(" quay");
        QCOMPARE(app.backend.searchQuery(), QString("LANTERN quay"));
        QTRY_VERIFY(!app.find("entry_2026-12-10"));
        app.press(Qt::Key_Down);
        QTest::qWait(250);
        QCOMPARE(flick->property("contentY").toReal(), 0.0);
        app.press(Qt::Key_Return);
        QCOMPARE(app.window->property("activeView").toString(), QString("journal"));
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-12"));
        QVERIFY(search->hasActiveFocus());

        // Without a search a day opens as it always has, on the page last read.
        app.press(Qt::Key_Escape);
        app.press(Qt::Key_2, Qt::ControlModifier);
        QVERIFY(app.resize({1000, 900}));
        QTRY_VERIFY(app.find("entry_2026-12-10"));
        app.click(app.find("entry_2026-12-10"));
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-10"));
        QCOMPARE(mode(), 1);
        QTest::qWait(50);
        QCOMPARE(flick->property("contentY").toReal(), 0.0);

        // Nothing that was found stands beside the covered confession.
        app.press(Qt::Key_F, Qt::ControlModifier);
        app.type("lantern");
        QCOMPARE(app.backend.entries().size(), 3);
        QVERIFY(app.find("navPatterns")->isVisible()); // there is room for both
        app.press(Qt::Key_K, Qt::ControlModifier);
        QVERIFY(!search->isVisible() && app.backend.searchQuery().isEmpty());
        app.press(Qt::Key_Escape);

        // From the drawer of a narrow window, which then hears no more keys. In
        // a short one the views make way for what was found.
        QVERIFY(app.find("navPatterns")->isVisible());
        QVERIFY(app.resize({app.window->minimumWidth(), 640}));
        QTRY_VERIFY(!app.find("historySidebar")->isVisible());
        app.press(Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(app.find("historySidebar")->isVisible() && !app.find("navPatterns")->isVisible());
        app.type("quay");
        QTRY_COMPARE(app.window->property("drawerSlide").toDouble(), 0.0);
        app.press(Qt::Key_Return);
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-12"));
        QTRY_VERIFY(!app.find("historySidebar")->isVisible());
        app.type("s");
        QCOMPARE(app.backend.searchQuery(), QString("quay"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // Looking back on Pascha, its earlier years are there under its name, and a
    // click opens one of them.
    void aFeastBringsItsEarlierYearsWithIt() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("entries"));
        QVERIFY(write(dir.path() + "/entries/2026-04-12.md", "## Morning\n\n### Gratitude\nThe whole church alight.\n"));
        QVERIFY(write(dir.path() + "/entries/2026-05-02.md", "## Morning\n\n### Gratitude\nLilac on the table.\n"));
        TestWindow app(dir.path(), QDate(2027, 5, 2));
        QVERIFY(app.isReady());
        app.press(Qt::Key_M, Qt::ControlModifier);
        QTRY_VERIFY(app.find("memory_2026-04-12") && app.find("memory_2026-05-02"));
        const auto told = [&app](const QString &day) { return item(app.find("memory_" + day), "memoryTold")->property("text").toString(); };
        QCOMPARE(told("2026-04-12"), QString("Holy Pascha \u00b7 Sunday, April 12, 2026"));
        QCOMPARE(told("2026-05-02"), QString("A year ago \u00b7 Saturday, May 2, 2026"));
        const auto isGold = [&app](const QString &day) { return item(app.find("memory_" + day), "memoryTold")->property("color") == app.window->property("goldLeaf"); };
        QVERIFY(isGold("2026-04-12") && !isGold("2026-05-02"));
        app.picture("on-this-day");
        QVERIFY(write(dir.path() + "/language", "de\n"));
        QTRY_COMPARE(told("2026-05-02"), QString("Zz Zz A year ago \u00b7 Samstag, 2. Mai 2026"));
        app.click(app.find("memory_2026-04-12"));
        QCOMPARE(app.window->property("activeView").toString(), QString("journal"));
        QCOMPARE(app.backend.currentDateIso(), QString("2026-04-12"));
        QCOMPARE(app.warnings, QStringList());
    }

    // The book is read down one page from its oldest day, and lies open where the
    // reader left it.
    void theBookIsReadLikeOne() {
        QTemporaryDir dir;
        QVERIFY(writeTheYear(dir.path()));
        TestWindow app(dir.path(), QDate(2026, 12, 21));
        QVERIFY(app.isReady());
        const OpenBook book(app);
        const auto view = [&] { return app.window->property("activeView").toString(); };
        const auto barTitle = [&] { return app.find("dateHeading")->property("text").toString(); };
        const auto enabled = [&](const char *button) { return app.find(button)->isVisible() && app.find(button)->isEnabled(); };

        // It opens on the last page written, and turns to the ones before it.
        app.press(Qt::Key_L, Qt::ControlModifier);
        QCOMPARE(view(), QString("book"));
        QTRY_VERIFY(book.words());
        QCOMPARE(barTitle(), QString("December 2026"));
        QVERIFY(!app.find("laterPage")->isVisible());
        QVERIFY(enabled("prevDayButton") && !enabled("nextDayButton"));
        app.press(Qt::Key_Left, Qt::AltModifier);
        app.press(Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(barTitle(), QString("October 2026"));
        QVERIFY(enabled("prevDayButton") && enabled("nextDayButton"));
        QVERIFY(book.isSettled());
        QCOMPARE(book.scrolled(), 0.0);
        QTRY_COMPARE(app.find("dateHeading")->opacity(), 0.0); // the page has it itself
        QCOMPARE(JournalBook::dayAt(book.shown(), 0), QString("2026-10-01"));
        app.picture("book-month");

        // It is read with the bare keys, also after a click in it, and the bar names
        // the page once it has scrolled.
        QTest::mouseClick(app.window, Qt::LeftButton, {}, book.words()->mapToScene(QPointF(20, 60)).toPoint());
        QCOMPARE(view(), QString("book"));
        QVERIFY(!book.words()->hasActiveFocus());
        app.press(Qt::Key_Space);
        QTRY_COMPARE(book.scrolled(), book.sheet->height() * 0.85);
        QTRY_COMPARE(app.find("dateHeading")->opacity(), 1.0);
        // Another page begins at its top, also when this one is still scrolling.
        app.press(Qt::Key_End);
        QTRY_VERIFY(book.scrolled() > book.sheet->height());
        app.press(Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(barTitle(), QString("September 2026"));
        QVERIFY(book.isSettled());
        QTest::qWait(300);
        QCOMPARE(book.scrolled(), 0.0);
        app.press(Qt::Key_Right, Qt::AltModifier);
        QVERIFY(book.isSettled());
        app.press(Qt::Key_End);
        QTRY_COMPARE(book.scrolled(), book.end());
        QCOMPARE(app.find("laterPage")->property("text").toString(), QString("Next: November 2026"));
        app.click(app.find("laterPage"));
        QCOMPARE(barTitle(), QString("November 2026"));
        QTRY_COMPARE(book.scrolled(), 0.0);

        // A day opens from its heading, and the book opens again on that day.
        app.click(app.find("span_year"));
        QVERIFY(app.find("span_year")->property("active").toBool() && !app.find("span_month")->property("active").toBool());
        QCOMPARE(barTitle(), QString("2026"));
        QVERIFY(!enabled("prevDayButton") && !enabled("nextDayButton"));
        QVERIFY(book.isSettled());
        QVERIFY(book.headed("2026-06-10") > 3000);
        // A day with nothing written gives way to the next, and to the last of all.
        QCOMPARE(JournalBook::beginningOf(book.shown(), "2026-11-15"), JournalBook::beginningOf(book.shown(), "2026-12-01"));
        QCOMPARE(JournalBook::dayAt(book.shown(), JournalBook::beginningOf(book.shown(), "2026-12-24")), QString("2026-12-20"));
        book.scrollBy(book.headed("2026-06-10") - 40);
        app.picture("book-year");
        const QPoint heading = book.sheet->mapToScene(QPointF(book.words()->mapToItem(book.sheet, QPointF(20, 0)).x(), book.sheet->height() / 3 + 48)).toPoint();
        QTest::mouseMove(app.window, heading);
        QTRY_COMPARE(app.window->cursor().shape(), Qt::PointingHandCursor);
        QTest::mouseMove(app.window, heading + QPoint(0, 60));
        QTRY_COMPARE(app.window->cursor().shape(), Qt::IBeamCursor);
        QTest::mouseClick(app.window, Qt::LeftButton, {}, heading);
        QCOMPARE(view(), QString("journal"));
        QCOMPARE(app.backend.currentDateIso(), QString("2026-06-10"));
        app.press(Qt::Key_L, Qt::ControlModifier);
        QTRY_VERIFY(book.words());
        QCOMPARE(barTitle(), QString("2026"));
        QTRY_VERIFY2(qAbs(book.headed("2026-06-10")) < 1, qPrintable(QString::number(book.headed("2026-06-10"))));

        // Left for another view, it opens exactly where it was, and without the
        // examinations that were asked for.
        book.scrollBy(777);
        app.press(Qt::Key_T, Qt::ControlModifier);
        QCOMPARE(view(), QString("journal"));
        app.press(Qt::Key_L, Qt::ControlModifier);
        QTRY_VERIFY(book.words());
        QTRY_VERIFY2(qAbs(book.headed("2026-06-10") + 777) < 1, qPrintable(QString::number(book.headed("2026-06-10"))));
        QVERIFY(!book.text().contains("I was sharp"));
        app.press(Qt::Key_Home);
        QTRY_COMPARE(book.scrolled(), 0.0);
        app.click(app.find("withExaminations"));
        QVERIFY(book.text().contains("I was sharp"));
        QVERIFY(book.isSettled());
        app.picture("book-examinations");
        book.scrollBy(1000);
        app.press(Qt::Key_2, Qt::ControlModifier);
        QCOMPARE(view(), QString("journal"));
        app.press(Qt::Key_L, Qt::ControlModifier);
        QTRY_VERIFY(book.words());
        QVERIFY(!book.text().contains("I was sharp"));
        QVERIFY(book.isSettled());
        QVERIFY(book.scrolled() > 500);
        // Another span is read from its beginning.
        app.press(Qt::Key_Home);
        QTRY_COMPARE(book.scrolled(), 0.0);
        app.click(app.find("span_month"));
        QCOMPARE(barTitle(), QString("January 2026"));
        QVERIFY(book.isSettled());
        QCOMPARE(book.scrolled(), 0.0);

        // The first day of a page and the last are as near the place of reading as
        // the page goes.
        QVERIFY(app.resize({1140, 1300}));
        QTRY_COMPARE(app.window->contentItem()->height(), 1300.0);
        for (const QString day : {"2026-10-01", "2026-10-31"}) {
            app.window->setProperty("activeView", "journal");
            app.backend.selectDate(day);
            app.press(Qt::Key_L, Qt::ControlModifier);
            QTRY_VERIFY(book.words());
            QCOMPARE(barTitle(), QString("October 2026"));
            QVERIFY(book.isSettled());
            QCOMPARE(book.scrolled(), day.endsWith("01") ? 0.0 : book.end());
        }
        QCOMPARE(app.warnings, QStringList());
    }

    // What is being read stays where it is when the page is made narrower, step by
    // step, and wider again.
    void theBookIsSavedFromItsPage() {
        QTemporaryDir dir;
        QVERIFY(writeTheYear(dir.path()));
        Browser viewer("file");
        TestWindow app(dir.path(), QDate(2026, 12, 21));
        app.backend.setConfessionNotes("To be told to the priest");
        FakePicker picker;
        app.backend.bookSaver()->setPicker(&picker);
        QVERIFY(app.isReady());
        const auto shows = [&](const char *name) { return app.find(name) && app.find(name)->isVisible(); };
        const QString file = dir.path() + "/book.pdf";

        // The key belongs to the book.
        app.press(Qt::Key_E, Qt::ControlModifier);
        QVERIFY(picker.asked.isEmpty());
        app.press(Qt::Key_L, Qt::ControlModifier);
        QTRY_VERIFY(shows("saveBook"));
        app.press(Qt::Key_E, Qt::ControlModifier);
        QCOMPARE(picker.asked.size(), 1);
        QVERIFY(!shows("bookSavedBanner") && !shows("bookProblemBanner"));
        emit picker.chosen(QUrl::fromLocalFile(file));
        QCOMPARE(app.find("saveBook")->property("text").toString(), QString("Saving\u2026"));
        QVERIFY(!app.find("saveBook")->isEnabled());
        QTRY_VERIFY(shows("bookSavedBanner"));
        QCOMPARE(app.find("saveBook")->property("text").toString(), QString("Save as PDF\u2026"));
        QCOMPARE(app.find("bookSavedBanner")->property("text").toString(), "Saved as " + file);
        app.picture("book-saved");
        // It holds what the page does, and never what is kept for confession.
        const QString words = Pdf(file).words();
        QVERIFY(words.contains("Sunday, December 20") && words.contains("Bread on the table"));
        QVERIFY(!words.contains("sharp") && !words.contains("priest"));
        app.click(app.find("openSavedBook"));
        QCOMPARE(viewer.pages, QList<QUrl>{QUrl::fromLocalFile(file)});
        app.click(app.find("closeSavedBook"));
        QVERIFY(!shows("bookSavedBanner"));

        // With the examinations on the page they are in the file.
        app.click(app.find("withExaminations"));
        app.click(app.find("saveBook"));
        QCOMPARE(picker.asked.size(), 2);
        emit picker.chosen(QUrl::fromLocalFile(file));
        QTRY_VERIFY(shows("bookSavedBanner"));
        const QString all = Pdf(file).words();
        QVERIFY(all.contains("I was sharp.") && !all.contains("priest"));
        // The word of it goes with the page.
        app.press(Qt::Key_Left, Qt::AltModifier);
        QVERIFY(!shows("bookSavedBanner"));
        app.press(Qt::Key_E, Qt::ControlModifier);
        emit picker.chosen(QUrl::fromLocalFile(dir.path() + "/nowhere/book.pdf"));
        QTRY_VERIFY(shows("bookProblemBanner"));
        QVERIFY(app.find("bookProblemBanner")->property("text").toString().startsWith("The book couldn't be saved: "));
        app.press(Qt::Key_L, Qt::ControlModifier);
        QVERIFY(!shows("bookProblemBanner"));
        app.press(Qt::Key_L, Qt::ControlModifier);
        QTRY_VERIFY(shows("saveBook"));
        QVERIFY(!shows("bookProblemBanner"));
        QCOMPARE(app.warnings, QStringList());
    }

    void theBookHoldsItsPlace() {
        QTemporaryDir dir;
        QVERIFY(writeTheYear(dir.path()));
        // Text so large that every width wraps its lines anew.
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/shell.toml", "[font]\nbase-size = 18\n"));
        TestWindow app(dir.path(), QDate(2026, 12, 21));
        QVERIFY(app.isReady());
        const OpenBook book(app);
        app.press(Qt::Key_L, Qt::ControlModifier);
        QTRY_VERIFY(book.words());
        app.click(app.find("span_year"));
        QVERIFY(book.isSettled());
        const int width = app.window->width();
        const auto resize = [&](int to) {
            return app.resize({to, app.window->height()}) && book.isSettled();
        };
        // Once on a heading, and once in the second line under it, whose words stand on
        // another at each width.
        for (const int below : {0, 160}) {
            const QString day = "2026-08-15";
            book.scrollBy(book.headed(day) + below);
            const int lines = book.words()->property("lineCount").toInt();
            for (int narrower = width - 40; narrower >= app.window->minimumWidth(); narrower -= 40) {
                QVERIFY(resize(narrower));
                QVERIFY2(qAbs(book.headed(day) + below) < (below ? 100 : 1), qPrintable(QStringLiteral("%1: %2").arg(narrower).arg(book.headed(day))));
            }
            QVERIFY(book.words()->property("lineCount").toInt() > lines);
            QVERIFY(resize(width));
            QVERIFY2(qAbs(book.headed(day) + below) < 1, qPrintable(QString::number(book.headed(day))));
        }

        // Another page begins at its top, also where that is above the place of
        // reading in a short window.
        QVERIFY(app.resize(app.window->minimumSize()));
        app.press(Qt::Key_Home);
        QTRY_COMPARE(book.scrolled(), 0.0);
        app.click(app.find("span_month"));
        QVERIFY(book.isSettled());
        QCOMPARE(book.scrolled(), 0.0);

        // In another language at once.
        QVERIFY(write(dir.path() + "/language", "de\n"));
        QTRY_VERIFY(book.text().contains("Samstag, 5. Dezember"));
        app.press(Qt::Key_Left, Qt::AltModifier);
        app.press(Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(app.find("bookHeader")->property("title").toString(), QString("Oktober 2026"));
        QCOMPARE(app.find("dateHeading")->property("text").toString(), QString("Oktober 2026"));
        QVERIFY(write(dir.path() + "/language", "en\n"));
        QTRY_COMPARE(app.find("bookHeader")->property("title").toString(), QString("October 2026"));
        QTRY_COMPARE(app.find("dateHeading")->property("text").toString(), QString("October 2026"));
        QCOMPARE(app.warnings, QStringList());
    }

    // Before anything is written, the book says so, and has nowhere to turn.
    void theEmptyBookSaysSo() {
        QTemporaryDir dir;
        TestWindow app(dir.path(), QDate(2026, 12, 21));
        QVERIFY(app.isReady());
        const auto title = [&app] { return app.find("bookHeader")->property("title").toString(); };
        app.press(Qt::Key_L, Qt::ControlModifier);
        QTRY_VERIFY(app.find("bookHeader"));
        QCOMPARE(title(), QString("Nothing is written yet."));
        QVERIFY(!app.find("saveBook")->isVisible());
        QVERIFY(!app.find("bookText")->isVisible() && !app.find("laterPage")->isVisible() && !app.find("prevDayButton")->isVisible());
        app.press(Qt::Key_Left, Qt::AltModifier);
        app.press(Qt::Key_Space);
        // June has no fast in it but the Apostles', which begins on the 8th in 2026.
        app.press(Qt::Key_Escape);
        app.backend.selectDate("2026-06-01");
        app.backend.setMorningGratitude("Strawberries.");
        QVERIFY(app.backend.saveNow());
        app.press(Qt::Key_L, Qt::ControlModifier);
        QTRY_VERIFY(app.find("bookHeader"));
        QCOMPARE(title(), QString("June 2026"));
        QVERIFY(app.find("bookText")->isVisible());
        app.click(app.find("span_fast"));
        QCOMPARE(title(), QString("Nothing is written in a fast yet."));
        QVERIFY(!app.find("bookText")->isVisible());
        app.picture("book-empty");
        QCOMPARE(app.warnings, QStringList());
    }

    void thoughtsAreMarkedOnThePage() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        const QString file = dir.path() + "/entries/2026-12-21.md";
        TestWindow app(dir.path(), today);
        QVERIFY(app.isReady());
        QVERIFY(app.resize({1140, 1000}));

        app.press(Qt::Key_1, Qt::ControlModifier);
        auto *morning = app.find("morningWatchfulness"), *evening = app.find("eveningExamination");
        QVERIFY(morning && evening && morning->isVisible());
        app.click(item(morning, "chip_vainglory"));
        QCOMPARE(app.backend.morningThoughts(), QStringList("vainglory"));
        QVERIFY(item(morning, "chip_vainglory")->property("active").toBool());
        app.press(Qt::Key_2, Qt::ControlModifier);
        QVERIFY(evening->isVisible());
        auto *anger = item(evening, "chip_anger");
        app.click(anger);
        app.click(item(evening, "chip_pride"));
        QVERIFY(anger->property("active").toBool() && !item(evening, "chip_vainglory")->property("active").toBool());
        QVERIFY(!item(morning, "chip_anger")->property("active").toBool());
        QVERIFY2(read(file).contains("\nmorning_thoughts: [vainglory]\nevening_thoughts: [anger, pride]\n"), read(file).constData());

        // Resting on one shows what Evagrius says of it.
        const auto words = [](QQuickItem *chip) { return chip->findChild<QObject *>("hoverWords"); };
        // The pointer stays on it while the page comes to rest.
        const auto opens = [&](QQuickItem *chip) {
            QTest::mouseMove(app.window, chip->mapToScene(QPointF(8, 8)).toPoint());
            return words(chip) && words(chip)->property("opened").toBool();
        };
        QVERIFY(!words(item(evening, "chip_acedia")));
        QTRY_VERIFY(opens(item(evening, "chip_acedia")));
        app.picture("hover-words");
        const Thoughts::Thought &acedia = Thoughts::all().at(5);
        QCOMPARE(words(item(evening, "chip_acedia"))->property("words").toString(), acedia.text);
        QCOMPARE(words(item(evening, "chip_acedia"))->property("reference").toString(), acedia.reference);
        // The states of the heart have none, and leaving takes them away.
        auto *peaceful = item(app.find("eveningStateSelector"), "chip_peaceful");
        QTest::mouseMove(app.window, peaceful->mapToScene(QPointF(8, 8)).toPoint());
        QTRY_VERIFY(!words(item(evening, "chip_acedia")));
        QTest::qWait(600);
        QVERIFY(!words(peaceful));

        // In the narrowest window they still fit, over the first chip and the last.
        QVERIFY(app.resize(app.window->minimumSize()));
        app.find("mainFlick")->setProperty("contentY", 260);
        for (const QString key : {"gluttony", "pride"}) {
            auto *chip = item(evening, "chip_" + key);
            QTRY_VERIFY(opens(chip));
            auto *shown = words(chip)->property("background").value<QQuickItem *>();
            const QRectF place = shown->mapRectToScene(QRectF(0, 0, shown->width(), shown->height()));
            QVERIFY(QRectF(QPointF(), app.window->size()).contains(place));
            QVERIFY(!place.contains(chip->mapToScene(QPointF(8, 8))));
            app.picture("hover-words-" + key);
        }
        QVERIFY(app.resize({1140, 1000}));

        // The list of days is in sight of anyone, so it tells of none, nor of
        // anything else that is kept for confession.
        app.backend.previousDay();
        app.backend.toggleEveningThought("lust");
        app.backend.setEveningExamination("Looked back.");
        app.backend.setMorningWatchfulness("The road past the inn.");
        QVERIFY(app.backend.saveNow());
        const auto listed = [&app] { return app.backend.entries().at(1).toMap(); };
        QCOMPARE(listed().value("dateIso").toString(), QString("2026-12-20"));
        QVERIFY(listed().value("states").toStringList().isEmpty() && listed().value("excerpt").toString().isEmpty());
        QVERIFY(listed().value("hasEvening").toBool());
        app.backend.setEveningEntrusting("Tomorrow is Yours.");
        QVERIFY(app.backend.saveNow());
        QCOMPARE(listed().value("excerpt").toString(), QString("Tomorrow is Yours."));

        // Another day shows its own, and each comes back with its day.
        QTRY_VERIFY(!anger->property("active").toBool());
        app.press(Qt::Key_T, Qt::ControlModifier);
        QTRY_VERIFY(anger->property("active").toBool());
        // Another click takes the mark away again.
        app.click(anger);
        QCOMPARE(app.backend.eveningThoughts(), QStringList("pride"));
        app.click(item(evening, "chip_pride"));
        QVERIFY2(!read(file).contains("evening_thoughts"), read(file).constData());
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void patternsTellWhenTheThoughtsCome() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        TestWindow app(dir.path(), today);
        QVERIFY(app.isReady());
        auto *told = app.find("thoughtRhythms");
        QVERIFY(told);
        const auto words = [&app] {
            return app.backend.thoughtPatterns().value("rhythms").toList().value(0).toMap().value("words").toString();
        };

        // Nothing is said, nor asked for, before anything is marked.
        app.backend.setMorningGratitude("Snow.");
        QVERIFY(app.backend.saveNow());
        app.press(Qt::Key_M, Qt::ControlModifier);
        QVERIFY(app.find("patternsView")->isVisible() && !told->isVisible());
        app.backend.toggleMorningThought("anger");
        QVERIFY(told->isVisible() && app.find("noRhythmYet")->isVisible());
        app.backend.toggleMorningThought("anger");
        QVERIFY(!told->isVisible());
        for (int daysAgo : {0, 1, 3}) {
            app.backend.selectDate(today.addDays(-daysAgo).toString(Qt::ISODate));
            app.backend.toggleEveningThought("anger");
            QVERIFY(told->isVisible());
            QCOMPARE(app.find("noRhythmYet")->isVisible(), daysAgo < 3);
        }
        QCOMPARE(words(), QString("Marked on 3 days."));
        app.picture("rhythms");

        // It keeps to the range that is chosen.
        app.backend.refreshToday(QDate(2027, 1, 18));
        QCOMPARE(app.backend.thoughtPatterns().value("rhythms").toList().size(), 0);
        QVERIFY(app.find("noRhythmYet")->isVisible());
        app.backend.setPatternsRange("month");
        QVERIFY(!told->isVisible());
        app.backend.setPatternsRange("all");
        QCOMPARE(words(), QString("Marked on 3 days."));
        QVERIFY(told->isVisible() && !app.find("noRhythmYet")->isVisible());

        // It follows the language, and so does the summary for confession.
        app.backend.setConfessionRange("all");
        QVERIFY(write(dir.path() + "/language", "de\n"));
        QTRY_COMPARE(words(), QString("Zz Marked on 3 days."));
        QVERIFY2(app.backend.formatConfessionSummary().contains("\nZz Recurring thoughts: Zz Anger (3)\n"),
                 qPrintable(app.backend.formatConfessionSummary()));
        QCOMPARE(app.find("chip_anger")->property("label").toString(), QString("Zz Anger"));
        QCOMPARE(app.find("chip_peaceful")->property("label").toString(), QString("Zz Peaceful"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void anEmptyJournalSaysWhatPatternsAreFor() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        TestWindow app(dir.path(), today);
        QVERIFY(app.isReady());
        app.press(Qt::Key_M, Qt::ControlModifier);
        auto *nothing = app.find("nothingToLookBackOn");
        auto *figures = app.find("patternFigures"), *states = app.find("patternStates");
        QVERIFY(nothing && figures && states);
        const QString first("Write for a few days and your patterns will appear here.");
        for (const QString range : {"month", "30d", "all"}) {
            app.backend.setPatternsRange(range);
            QVERIFY(nothing->isVisible() && !figures->isVisible() && !states->isVisible());
            QCOMPARE(nothing->property("text").toString(), first);
        }
        app.picture("patterns-empty");

        // A range with nothing in it is not an empty journal.
        app.backend.selectDate("2026-10-01");
        app.backend.setMorningGratitude("Rain.");
        QVERIFY(app.backend.saveNow());
        QVERIFY(!nothing->isVisible() && figures->isVisible() && states->isVisible());
        app.backend.setPatternsRange("month");
        QVERIFY(nothing->isVisible() && !figures->isVisible() && !states->isVisible());
        QVERIFY(nothing->property("text").toString().contains("All time"));
        app.picture("patterns-empty-month");
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void summarySharesOnlyTheWritingChosenForThisCopy() {
        QTemporaryDir dir;
        TestWindow app(dir.path(), QDate(2026, 12, 21));
        QVERIFY(app.isReady());
        QVERIFY(app.resize({1140, 1200}));
        app.backend.setConfessionNotes("Private scratchpad");
        app.backend.setEveningExamination("Private examination");
        app.backend.setMorningWatchfulness("Private morning");
        app.backend.toggleEveningThought("anger");
        app.backend.setIncludeMorningWatchfulness(true);
        QVERIFY(app.backend.saveNow());
        auto *clipboard = QGuiApplication::clipboard();
        QVERIFY(clipboard);
        QVERIFY(app.backend.copyConfessionSummary());
        const QString counts = clipboard->text();
        QVERIFY(counts.contains("Anger (1)"));
        QVERIFY(!counts.contains("Private"));
        QVERIFY(!counts.contains("### "));
        app.press(Qt::Key_K, Qt::ControlModifier);
        app.press(Qt::Key_Space);
        auto *open = app.find("openSummary"), *confirm = app.find("confirmSummary");
        auto *notes = app.find("includeSummaryNotes"), *days = app.find("includeSummaryDays");
        QVERIFY(open && confirm && notes && days);
        clipboard->setText("Unchanged");
        app.click(open);
        QVERIFY(confirm->isVisible());
        app.click(notes);
        app.click(days);
        QVERIFY(notes->property("checked").toBool() && days->property("checked").toBool());
        app.click(app.find("cancelSummary"));
        QCOMPARE(clipboard->text(), QString("Unchanged"));
        for (int choice : {3, 0, 1, 2}) {
            app.click(open);
            QVERIFY(confirm->isVisible());
            QVERIFY(!notes->property("checked").toBool() && !days->property("checked").toBool());
            if (choice & 1)
                app.click(notes);
            if (choice & 2)
                app.click(days);
            app.click(confirm);
            QVERIFY(!confirm->isVisible());
            const QString copied = clipboard->text();
            QVERIFY(copied.startsWith(counts));
            QCOMPARE(copied.contains("Private scratchpad"), bool(choice & 1));
            QCOMPARE(copied.contains("Private examination"), bool(choice & 2));
            QCOMPARE(copied.contains("Private morning"), bool(choice & 2));
        }
        app.click(open);
        app.click(notes);
        app.find("confessionView")->setProperty("covered", true);
        app.press(Qt::Key_Space);
        QVERIFY(open->isVisible() && !confirm->isVisible());
        app.click(open);
        QVERIFY(!notes->property("checked").toBool());
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void confessionNotesAreErasedOnlyWhenAsked() {
        QTemporaryDir dir;
        TestWindow app(dir.path(), QDate(2026, 12, 21));
        QVERIFY(app.isReady());
        QVERIFY(app.resize({1140, 1000}));
        app.backend.setConfessionNotes("A made-up note.");
        app.press(Qt::Key_K, Qt::ControlModifier);
        app.press(Qt::Key_Space);
        auto *mark = app.find("markConfessedButton"), *box = app.find("eraseNotesBox");
        QVERIFY(mark && box);
        const auto ticked = [box] { return box->property("checked").toBool(); };

        // Ticked and then called off, it isn't ticked the next time.
        app.click(mark);
        QVERIFY(box->isVisible() && !ticked());
        app.picture("confession-question");
        app.click(box);
        QVERIFY(ticked());
        app.click(app.find("cancelMark"));
        QVERIFY(!box->isVisible());
        QCOMPARE(app.backend.confessionNotes(), QString("A made-up note."));
        QVERIFY(app.backend.lastConfessionDate().isEmpty());
        app.click(mark);
        QVERIFY(box->isVisible() && !ticked());

        // Nor after the page was left with the question open.
        app.click(box);
        QVERIFY(ticked());
        app.press(Qt::Key_Escape);
        app.press(Qt::Key_K, Qt::ControlModifier);
        app.press(Qt::Key_Space);
        app.click(mark);
        QVERIFY(box->isVisible() && !ticked());

        app.click(app.find("confirmMark"));
        QCOMPARE(app.backend.lastConfessionDate(), QString("2026-12-21"));
        QCOMPARE(app.backend.confessionNotes(), QString("A made-up note."));

        app.click(mark);
        app.click(box);
        app.click(app.find("confirmMark"));
        QCOMPARE(app.backend.confessionNotes(), QString());
        app.click(mark);
        QVERIFY(!ticked());
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void settingsAskOrUndoBeforeAnythingIsLost() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/custom-quotes.md";
        const QByteArray sayings("- \"Begin again.\" \u2014 Fr. Thomas\n- \"Be still.\" \u2014 Anna\n- \"Hurry slowly.\" \u2014 Grandmother\n");
        QVERIFY(write(path, sayings));
        TestWindow app(dir.path(), QDate(2026, 12, 21));
        QVERIFY(app.isReady());
        QVERIFY(app.resize({1140, 1700}));
        app.backend.setCustomPrompt("eveningThanksgiving", "What was good?");
        app.press(Qt::Key_Comma, Qt::ControlModifier);

        // The user's own questions are replaced only once that is confirmed.
        auto *question = app.find("resetQuestion"), *reset = app.find("resetPrompts");
        QVERIFY(question && reset && !question->isVisible());
        app.click(reset);
        QVERIFY(question->isVisible() && !reset->isVisible() && app.backend.hasCustomPrompts());
        app.picture("reset-question");
        app.click(app.find("cancelReset"));
        QVERIFY(!question->isVisible() && reset->isVisible() && app.backend.hasCustomPrompts());
        app.click(reset);
        app.press(Qt::Key_Escape);
        app.press(Qt::Key_Comma, Qt::ControlModifier);
        QVERIFY(!question->isVisible() && app.backend.hasCustomPrompts());

        // Even the one still being written, which would be saved on leaving it.
        app.click(reset);
        auto *prompt = app.find("customPrompt_morningGratitude");
        prompt->forceActiveFocus();
        app.type("What is good");
        app.click(app.find("confirmReset"));
        QVERIFY(!app.backend.hasCustomPrompts() && !question->isVisible());
        QCOMPARE(prompt->property("text").toString(), QString());
        app.press(Qt::Key_Escape);
        QVERIFY(!app.backend.hasCustomPrompts());
        app.press(Qt::Key_Comma, Qt::ControlModifier);

        // A saying can be taken out without looking for the mark, and put back
        // from where it stood.
        const auto undo = [&app]() -> QQuickItem * {
            if (!QQuickTest::qWaitForPolish(app.window))
                return nullptr;
            QQuickItem *shown = nullptr;
            const std::function<void(QQuickItem *)> look = [&](QQuickItem *in) {
                if (in->isVisible() && in->objectName() == "undoRemove")
                    shown = in;
                for (QQuickItem *child : in->childItems())
                    look(child);
            };
            look(app.window->contentItem());
            return shown;
        };
        QVERIFY(!undo());
        for (int i = 0; i < 3; ++i) {
            auto *cross = app.find("removeQuote_" + QString::number(i));
            QVERIFY(cross && cross->isVisible());
            QCOMPARE(cross->opacity(), 1.0);
            const qreal stood = cross->mapToScene({}).y();
            app.click(cross);
            QCOMPARE(app.backend.customQuotes().size(), 2);
            auto *back = undo();
            QVERIFY(back);
            QVERIFY(qAbs(back->mapToScene({}).y() - stood) < 40);
            if (i == 1)
                app.picture("saying-removed");
            app.click(back);
            QCOMPARE(read(path), sayings);
            QVERIFY(!undo());
        }

        // Leaving the page ends it.
        app.click(app.find("removeQuote_1"));
        QVERIFY(undo());
        app.press(Qt::Key_Escape);
        app.press(Qt::Key_Comma, Qt::ControlModifier);
        QVERIFY(!undo());
        QCOMPARE(app.backend.customQuotes().size(), 2);
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // The way to the settings is named in full, in a longer language too.
    void settingsAreNamedInTheSidebar() {
        const QMap<QByteArray, QString> names = {{"en", "Rule & Settings"}, {"de", "Zz Rule & Settings"}};
        for (auto it = names.cbegin(); it != names.cend(); ++it) {
            QTemporaryDir dir;
            QVERIFY(write(dir.path() + "/language", it.key() + '\n'));
            TestWindow app(dir.path(), QDate(2026, 12, 21));
            QVERIFY(app.isReady());
            QVERIFY(app.resize({1140, 900}));
            bool named = false;
            for (QQuickItem *child : app.find("navSettings")->childItems())
                named = named || (child->property("text").toString() == it.value() && !child->property("truncated").toBool());
            QVERIFY2(named, qPrintable(it.value()));
            app.picture("sidebar-" + it.key());
            QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
        }
    }

    void confessionStaysCovered() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        {
            Backend earlier(dir.path() + "/entries", today);
            earlier.setEveningExamination("Spoke impatiently.");
            earlier.toggleEveningThought("anger");
            earlier.setConfessionNotes("Haste.");
            QVERIFY(earlier.settle());
        }
        TestWindow app(dir.path(), today);
        QVERIFY(app.isReady());
        auto *view = app.find("confessionView"), *page = app.find("confessionPage"), *cover = app.find("confessionCover"),
             *notes = app.find("confessionNotesEditor"), *gathered = app.find("gatheredExaminations");
        QVERIFY(view && page && cover && notes && gathered);

        // On arriving. What lies over the page gets the Space first.
        app.press(Qt::Key_K, Qt::ControlModifier);
        QVERIFY(view->isVisible() && cover->isVisible() && !page->isVisible());
        auto *help = app.window->findChild<QObject *>("help");
        app.press(Qt::Key_F1);
        QTRY_VERIFY(help->property("opened").toBool());
        app.press(Qt::Key_Space);
        QVERIFY(!page->isVisible());
        app.press(Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());
        app.press(Qt::Key_Space);
        QVERIFY(page->isVisible() && !cover->isVisible() && !gathered->isVisible());
        app.click(app.find("gatheredToggle"));
        QVERIFY(gathered->isVisible());
        QCOMPARE(app.find("thoughtsTally")->property("text").toString(), QString("Anger · 1"));
        app.picture("confession-gathered");

        // On leaving, so it is when coming back.
        app.press(Qt::Key_K, Qt::ControlModifier);
        app.press(Qt::Key_K, Qt::ControlModifier);
        QVERIFY(view->isVisible() && !page->isVisible());
        // A click anywhere on the page lifts it too.
        auto *flick = app.find("mainFlick");
        QTest::mouseClick(app.window, Qt::LeftButton, {}, flick->mapToScene(QPointF(flick->width() / 2, flick->height() - 40)).toPoint());
        QVERIFY(page->isVisible() && !gathered->isVisible());

        // Not while it is in use, however long that takes.
        view->setProperty("coverAfter", 60);
        notes->forceActiveFocus();
        notes->setProperty("cursorPosition", notes->property("text").toString().size());
        app.type(" And pride");
        QTest::qWait(200);
        QVERIFY(page->isVisible() && notes->hasActiveFocus());
        // But a while after turning to another window. The pen is put down, so
        // the Space that lifts the cover isn't written, nor anything before it.
        QWindow other;
        other.resize(200, 200);
        other.show();
        other.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&other));
        QTRY_VERIFY(!page->isVisible());
        app.window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(app.window));
        app.type("xyz");
        app.press(Qt::Key_Space);
        QVERIFY(page->isVisible());
        QCOMPARE(app.backend.confessionNotes(), QString("Haste. And pride"));
        QCOMPARE(notes->property("text").toString(), QString("Haste. And pride"));
        // Coming back in time leaves it open.
        view->setProperty("coverAfter", 400);
        other.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&other));
        app.window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(app.window));
        QTest::qWait(600);
        QVERIFY(page->isVisible());
        QVERIFY(app.backend.settle());
        QCOMPARE(read(dir.path() + "/confession-prep.md").trimmed(), QByteArray("Haste. And pride"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // Whatever is typed about a name is kept, however the field is left.
    void aNameIsOpenedAndWrittenOn() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        QVERIFY(write(path, "## For the Living\n- Nicholas\n- Anna — my sister\n\n## For the Departed\n- Maria\n"));
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        const OpenNames names(app);
        const auto saved = [&] { return QString::fromUtf8(read(path)); };
        app.press(Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(names.row("departed", 0));
        QCOMPARE(names.open(), QStringList());

        // A click opens it, ready to be written on, and Enter closes it.
        app.click(names.in("living", 0, "commemorationTitle"));
        QCOMPARE(names.open(), QStringList{"living 0"});
        QVERIFY(names.in("living", 0, "commemorationName")->hasActiveFocus());
        names.writeInstead("Nikolai");
        app.press(Qt::Key_Return);
        QCOMPARE(names.open(), QStringList());
        QVERIFY2(saved().contains("- Nikolai\n"), qPrintable(saved()));

        // Going on to another name keeps what was written about the first.
        app.click(names.in("living", 0, "commemorationTitle"));
        app.click(names.in("living", 0, "commemorationNote"));
        app.type("my brother");
        app.click(names.in("living", 1, "commemorationTitle"));
        QCOMPARE(names.open(), QStringList{"living 1"});
        QVERIFY2(saved().contains("- Nikolai — my brother\n"), qPrintable(saved()));

        // Escape closes the name and keeps it too, then leaves the page.
        app.click(names.in("living", 1, "commemorationNote"));
        names.writeInstead("my sister, in Boston");
        app.press(Qt::Key_Escape);
        QCOMPARE(names.open(), QStringList());
        QCOMPARE(app.window->property("activeView").toString(), QString("intercessions"));
        QVERIFY2(saved().contains("- Anna — my sister, in Boston\n"), qPrintable(saved()));
        app.press(Qt::Key_Escape);
        QCOMPARE(app.window->property("activeView").toString(), QString("journal"));

        // So does going to another page.
        app.press(Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(names.row("living", 1));
        app.click(names.in("living", 1, "commemorationTitle"));
        app.click(names.in("living", 1, "commemorationNote"));
        names.writeInstead("");
        app.press(Qt::Key_G, Qt::ControlModifier);
        QVERIFY2(saved().contains("- Anna\n"), qPrintable(saved()));
        app.press(Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(names.row("living", 1));
        QCOMPARE(names.open(), QStringList());

        // A name can't be emptied away: that is what Remove is for.
        app.click(names.in("living", 1, "commemorationTitle"));
        names.writeInstead("");
        app.press(Qt::Key_Return);
        QCOMPARE(names.in("living", 1, "commemorationTitle")->property("text").toString(), QString("Anna"));
        app.click(names.in("living", 1, "commemorationTitle"));
        names.writeInstead("");
        app.press(Qt::Key_Tab);
        QCOMPARE(names.text("living", 1, "commemorationName"), QString("Anna"));
        // The note is shown as it is saved, and can be taken away. Enter closes the
        // name from there too.
        for (const char *typed : {"  my   sister ", "my sister  "}) {
            names.writeInstead(typed);
            app.press(Qt::Key_Tab);
            QCOMPARE(names.text("living", 1, "commemorationNote"), QString("my sister"));
            app.press(Qt::Key_Backtab, Qt::ShiftModifier);
        }
        names.writeInstead("");
        app.press(Qt::Key_Return);
        QCOMPARE(names.open(), QStringList());
        QVERIFY2(saved().contains("- Anna\n"), qPrintable(saved()));
        app.click(names.in("living", 1, "commemorationTitle"));
        app.click(names.in("living", 1, "commemorationRemove"));
        QVERIFY2(!saved().contains("Anna"), qPrintable(saved()));
        QTRY_VERIFY(!names.row("living", 1));
        QCOMPARE(names.open(), QStringList());
        app.press(Qt::Key_Escape);
        QCOMPARE(app.window->property("activeView").toString(), QString("journal"));
        app.press(Qt::Key_P, Qt::ControlModifier);

        // What is being written goes with a name that is moved.
        app.click(names.in("living", 0, "commemorationTitle"));
        app.click(names.in("living", 0, "commemorationNote"));
        app.type(", in Aarhus");
        app.click(names.in("living", 0, "commemorationMove_in_need"));
        QTRY_VERIFY(names.row("in_need", 0));
        QVERIFY2(saved().contains("- Nikolai \u2014 my brother, in Aarhus\n"), qPrintable(saved()));
        QVERIFY(!names.row("living", 0));
        QCOMPARE(names.open(), QStringList());

        // And closing the window.
        app.click(names.in("in_need", 0, "commemorationTitle"));
        names.writeInstead("Klaus");
        app.press(Qt::Key_Q, Qt::ControlModifier);
        QVERIFY2(saved().contains("- Klaus — my brother, in Aarhus\n"), qPrintable(saved()));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void aNameDayIsTakenOrLookedFor() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        QVERIFY(write(path, "## For the Living\n- Anna\n- Zebulon\n- Nicholas [name day: 12-06]\n"));
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        const OpenNames names(app);
        const auto saved = [&] { return QString::fromUtf8(read(path)); };
        const auto next = [&](int index) { return names.in("living", index, "commemorationNext")->property("text").toString(); };
        app.press(Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(names.row("living", 2));

        // The page asks nothing until a name is pointed at. Then the usual day of
        // that name is a click away.
        auto *asks = names.in("living", 0, "commemorationAsks");
        QVERIFY(!asks->isVisible());
        QCOMPARE(next(2), QString("Mon, Dec 6"));
        names.hover(names.in("living", 0, "commemorationTitle"));
        QTRY_VERIFY(asks->isVisible());
        QCOMPARE(asks->property("text").toString(), QString("Name day December 9?"));
        QCOMPARE(QQmlProperty::read(asks, "ToolTip.text", QQmlEngine::contextForObject(asks)).toString(), QString("The Conception by St. Anna of the Most Holy Theotokos"));
        app.click(asks);
        QCOMPARE(names.open(), QStringList());
        QVERIFY2(saved().contains("- Anna [name day: 12-09]\n"), qPrintable(saved()));
        QTRY_COMPARE(next(0), QString("Thu, Dec 9"));
        QVERIFY(!asks->isVisible());

        // A name without a usual day opens to be asked, and is looked for by any
        // saint. Enter takes the first that is found, and says whose day it is.
        names.hover(names.in("living", 1, "commemorationTitle"));
        asks = names.in("living", 1, "commemorationAsks");
        QTRY_VERIFY(asks->isVisible());
        QCOMPARE(asks->property("text").toString(), QString("Name day?"));
        app.click(asks);
        QCOMPARE(names.open(), QStringList{"living 1"});
        auto *day = names.in("living", 1, "commemorationDay");
        QVERIFY(day->hasActiveFocus());
        auto *nothing = names.in("living", 1, "commemorationNoMatch");
        QVERIFY(!nothing->isVisible());
        app.type("zzz");
        QTRY_VERIFY(nothing->isVisible());
        app.picture("name-day-unknown");
        // What isn't found is neither saved nor swept away.
        app.press(Qt::Key_Return);
        QCOMPARE(day->property("text").toString(), QString("zzz"));
        QCOMPARE(names.open(), QStringList{"living 1"});
        QVERIFY2(saved().contains("- Zebulon\n"), qPrintable(saved()));
        app.click(names.in("living", 2, "commemorationTitle"));
        QCOMPARE(names.open(), QStringList{"living 1"});
        QVERIFY(day->hasActiveFocus());
        // Somebody else can be written down meanwhile.
        app.click(app.find("intercessionName_in_need"));
        app.type("Tabitha");
        app.press(Qt::Key_Return);
        QTRY_VERIFY(names.row("in_need", 0));
        QCOMPARE(names.open(), QStringList{"living 1"});
        QCOMPARE(day->property("text").toString(), QString("zzz"));
        app.click(day);
        names.writeInstead("basil");
        QTRY_VERIFY(names.in("living", 1, "nameDay_1"));
        QVERIFY(!nothing->isVisible());
        // The one that Enter takes stands out.
        QCOMPARE(item(names.in("living", 1, "nameDay_0"), "words")->property("color").value<QColor>(), app.theme.accent());
        QVERIFY(item(names.in("living", 1, "nameDay_1"), "words")->property("color").value<QColor>() != app.theme.accent());
        app.picture("name-day-found");
        app.press(Qt::Key_Return);
        QVERIFY2(saved().contains("- Zebulon [name day: 01-01]\n"), qPrintable(saved()));
        QCOMPARE(names.open(), QStringList{"living 1"});
        QCOMPARE(day->property("text").toString(), QString("January 1"));
        auto *whose = names.in("living", 1, "commemorationWhose");
        QVERIFY(whose->isVisible());
        QCOMPARE(whose->property("text").toString(), QString("Circumcision of the Lord \u00b7 Basil the Great, Archbishop of Caesarea in Cappadocia"));
        app.picture("name-day-taken");
        // The same day in other words is shown as it was. While something else is
        // typed, it doesn't stand under it whose day this one is.
        names.writeInstead("jan 1");
        QVERIFY(!whose->isVisible());
        app.press(Qt::Key_Return);
        QCOMPARE(day->property("text").toString(), QString("January 1"));
        QVERIFY(whose->isVisible());
        app.press(Qt::Key_Return);
        QCOMPARE(names.open(), QStringList());
        QCOMPARE(next(1), QString("Fri, Jan 1"));

        // A date is as good, and a click on what is found.
        app.click(names.in("living", 1, "commemorationTitle"));
        app.click(day = names.in("living", 1, "commemorationDay"));
        names.writeInstead("dec 4");
        app.click(names.in("living", 1, "commemorationDone"));
        QCOMPARE(names.open(), QStringList());
        QVERIFY(!names.hasKeyboard("living", 1, "nameResting"));
        QVERIFY2(saved().contains("- Zebulon [name day: 12-04]\n"), qPrintable(saved()));
        app.click(names.in("living", 1, "commemorationTitle"));
        app.click(day = names.in("living", 1, "commemorationDay"));
        names.writeInstead("nich");
        QTRY_VERIFY(names.in("living", 1, "nameDay_1"));
        const QString second = names.in("living", 1, "nameDay_1")->property("modelData").toMap().value("day").toString();
        app.click(names.in("living", 1, "nameDay_1"));
        QVERIFY2(saved().contains("- Zebulon [name day: " + second + "]\n"), qPrintable(saved()));
        // Then there is nothing more to choose, also when it is the day that was
        // there already.
        const QString chosen = day->property("text").toString();
        QVERIFY(!chosen.contains("nich"));
        QVERIFY(!day->hasActiveFocus());
        QTRY_VERIFY(!names.in("living", 1, "nameDay_0"));
        app.click(day);
        names.writeInstead("nich");
        QTRY_VERIFY(names.in("living", 1, "nameDay_1"));
        app.click(names.in("living", 1, "nameDay_1"));
        QCOMPARE(day->property("text").toString(), chosen);
        QTRY_VERIFY(!names.in("living", 1, "nameDay_0"));

        // Of several, none is taken for the user: the name stays open to choose.
        app.click(day = names.in("living", 1, "commemorationDay"));
        names.writeInstead("nich");
        app.click(names.in("living", 1, "commemorationDone"));
        QCOMPARE(names.open(), QStringList{"living 1"});
        QVERIFY(day->hasActiveFocus());
        QCOMPARE(day->property("text").toString(), QString("nich"));
        QTRY_VERIFY(names.in("living", 1, "nameDay_1"));
        QVERIFY2(saved().contains("- Zebulon [name day: " + second + "]\n"), qPrintable(saved()));
        // They wait there while something else is written.
        app.click(names.in("living", 1, "commemorationNote"));
        QTest::qWait(50);
        QVERIFY(names.in("living", 1, "nameDay_1"));
        app.click(day);

        // An empty field takes the day away.
        names.writeInstead("");
        app.press(Qt::Key_Return);
        QVERIFY2(saved().contains("- Zebulon\n"), qPrintable(saved()));
        app.press(Qt::Key_Return);

        // Whoever has a day is offered the other usual ones of that name.
        app.backend.intercessions()->rename(keyOf(*app.backend.intercessions(), "living", 1), "John");
        app.backend.intercessions()->setNameDay(keyOf(*app.backend.intercessions(), "living", 1), "06-24");
        app.click(names.in("living", 1, "commemorationTitle"));
        app.click(names.in("living", 1, "commemorationDay"));
        QTRY_VERIFY(names.in("living", 1, "nameDay_0"));
        for (int i = 0; names.in("living", 1, QString("nameDay_%1").arg(i)); ++i)
            QVERIFY(!item(names.in("living", 1, QString("nameDay_%1").arg(i)), "words")->property("text").toString().startsWith("June 24"));
        // Having the only one, nothing.
        app.press(Qt::Key_Escape);
        app.backend.intercessions()->rename(keyOf(*app.backend.intercessions(), "living", 1), "Zebulon");
        app.backend.intercessions()->setNameDay(keyOf(*app.backend.intercessions(), "living", 1), "Sunday of All Saints");
        app.click(names.in("living", 1, "commemorationTitle"));
        app.click(names.in("living", 1, "commemorationDay"));
        QTest::qWait(50);
        QVERIFY(!names.in("living", 1, "nameDay_0"));
        QVERIFY(!names.in("living", 1, "commemorationNoMatch")->isVisible());
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void theDayOfReposeIsAskedFor() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        QVERIFY(write(path, "## For the Living\n- Nicholas [name day: 12-06]\n- Maria — grandmother\n\n## For the Departed\n- Peter\n"));
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        const OpenNames names(app);
        const auto saved = [&] { return QString::fromUtf8(read(path)); };
        app.press(Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(names.row("living", 1));

        // Whoever is moved to the departed is asked for the day at once.
        app.click(names.in("living", 1, "commemorationTitle"));
        app.click(names.in("living", 1, "commemorationMove_departed"));
        QTRY_COMPARE(names.open(), QStringList{"departed 1"});
        QVERIFY2(saved().endsWith("- Peter\n- Maria — grandmother\n"), qPrintable(saved()));
        QCOMPARE(names.in("departed", 1, "commemorationTitle")->property("text").toString(), QString("Maria"));
        auto *day = names.in("departed", 1, "commemorationDay");
        auto *problem = names.in("departed", 1, "commemorationProblem");
        QVERIFY(day->hasActiveFocus());
        QVERIFY(!problem->isVisible());

        // A date that can't be read, or is still to come, stays there to be
        // corrected, and so does the row.
        app.type("the other day");
        app.press(Qt::Key_Return);
        QVERIFY(problem->isVisible());
        QCOMPARE(problem->property("text").toString(), QString("Write it as a date, such as February 3, 1987."));
        app.click(names.in("departed", 1, "commemorationDone"));
        QCOMPARE(names.open(), QStringList{"departed 1"});
        QCOMPARE(day->property("text").toString(), QString("the other day"));
        QVERIFY(day->hasActiveFocus());
        app.picture("repose-unread");
        names.writeInstead("1 may 2027");
        QVERIFY(!problem->isVisible());
        app.press(Qt::Key_Return);
        QCOMPARE(problem->property("text").toString(), QString("This day is still to come."));
        QVERIFY2(saved().endsWith("- Maria — grandmother\n"), qPrintable(saved()));

        // Once it is right the memorials to come stand beneath it, and it is said
        // when no service is held for one.
        QVERIFY(!names.in("departed", 1, "memorial_0"));
        names.writeInstead("nov 16");
        QTest::qWait(50);
        QVERIFY(!names.in("departed", 1, "nameDay_0"));
        app.press(Qt::Key_Return);
        QTRY_VERIFY(names.in("departed", 1, "memorial_1"));
        const auto memorial = [&](int index, const char *what) {
            auto *shown = item(names.in("departed", 1, QString("memorial_%1").arg(index)), what);
            return shown && shown->isVisible() ? shown->property("text").toString() : QString();
        };
        QCOMPARE(memorial(0, "memorialWords"), QString("40th day"));
        QCOMPARE(memorial(0, "memorialDate"), QString("Fri, Dec 25, 2026"));
        QCOMPARE(memorial(0, "memorialNote"), QString("No memorial service is held on this day. Ask your priest which day to keep instead."));
        QCOMPARE(memorial(1, "memorialNote"), QString());
        names.writeInstead("nov 14");
        app.press(Qt::Key_Return);
        QVERIFY2(saved().endsWith("- Maria — grandmother [reposed: 2026-11-14]\n"), qPrintable(saved()));
        QCOMPARE(day->property("text").toString(), QString("November 14, 2026"));
        QCOMPARE(names.open(), QStringList{"departed 1"});
        app.picture("repose-saved");
        app.press(Qt::Key_Return);
        QCOMPARE(names.open(), QStringList());
        auto *next = names.in("departed", 1, "commemorationNext");
        QCOMPARE(next->property("text").toString(), QString("40th day · today"));
        QCOMPARE(next->property("color").value<QColor>(), app.window->property("goldLeaf").value<QColor>());

        // Escape leaves a date that can't be read, and nothing of it is kept.
        app.click(names.in("departed", 1, "commemorationTitle"));
        app.click(names.in("departed", 1, "commemorationDay"));
        names.writeInstead("soon");
        app.press(Qt::Key_Escape);
        QCOMPARE(names.open(), QStringList());
        app.click(names.in("departed", 1, "commemorationTitle"));
        QCOMPARE(names.in("departed", 1, "commemorationDay")->property("text").toString(), QString("November 14, 2026"));
        QVERIFY(!names.in("departed", 1, "commemorationProblem")->isVisible());
        app.press(Qt::Key_Escape);

        // A day that was written in the file is left as it is until it is touched.
        QVERIFY(write(path, "## For the Departed\n- Peter [reposed: 2030-01-01]\n"));
        QTRY_VERIFY(!names.row("departed", 1));
        app.click(names.in("departed", 0, "commemorationTitle"));
        app.click(names.in("departed", 0, "commemorationDay"));
        QCOMPARE(names.text("departed", 0, "commemorationDay"), QString("January 1, 2030"));
        app.click(names.in("departed", 0, "commemorationDone"));
        QCOMPARE(names.open(), QStringList());
        QVERIFY2(saved().contains("- Peter [reposed: 2030-01-01]\n"), qPrintable(saved()));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void aNameIsAddedAndAsksForItsDay() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        const OpenNames names(app);
        const auto saved = [&] { return QString::fromUtf8(read(path)); };
        app.press(Qt::Key_P, Qt::ControlModifier);
        auto *name = app.find("intercessionName_living"), *note = app.find("intercessionNote_living");
        QTRY_VERIFY(name->isVisible());
        QVERIFY(!app.find("saturdayOfSouls")->isVisible()); // there is nobody to remember on it

        // Enter adds a name, from its note as well, and the next can be typed at once.
        app.click(name);
        app.type("Basil");
        app.press(Qt::Key_Tab);
        QVERIFY(note->hasActiveFocus());
        app.type("my godson");
        app.press(Qt::Key_Return);
        QVERIFY2(saved().contains("- Basil \u2014 my godson\n"), qPrintable(saved()));
        QVERIFY(name->hasActiveFocus());
        QCOMPARE(name->property("text").toString(), QString());
        QCOMPARE(note->property("text").toString(), QString());

        // The one just added asks for its day without being pointed at.
        QTRY_COMPARE(names.text("living", 0, "commemorationAsks"), QString("Name day January 1?"));
        app.type("Anna");
        app.press(Qt::Key_Return);
        QTRY_COMPARE(names.text("living", 1, "commemorationAsks"), QString("Name day December 9?"));
        QCOMPARE(names.text("living", 0, "commemorationAsks"), QString());
        // It has asked once another name is opened, or the page is left.
        app.click(names.in("living", 0, "commemorationTitle"));
        app.press(Qt::Key_Return);
        QCOMPARE(names.open(), QStringList());
        QCOMPARE(names.text("living", 1, "commemorationAsks"), QString());
        app.click(app.find("intercessionName_departed"));
        app.type("Peter");
        app.press(Qt::Key_Return);
        QTRY_COMPARE(names.text("departed", 0, "commemorationAsks"), QString("Date of repose?"));
        QVERIFY(app.find("saturdayOfSouls")->isVisible());
        app.press(Qt::Key_G, Qt::ControlModifier);
        app.press(Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(names.row("departed", 0) && names.row("departed", 0)->isVisible());
        QCOMPARE(names.text("departed", 0, "commemorationAsks"), QString());
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // Its dates and words change with the calendar and the desktop's language while
    // it is open.
    void thePageOfNamesFollowsTheSettings() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/intercessions.md", "## For the Living\n- Nicholas [name day: 12-06]\n"));
        QVERIFY(write(dir.path() + "/language", "en\n"));
        TestWindow app(dir.path(), QDate(2026, 12, 1));
        QVERIFY(app.isReady());
        const OpenNames names(app);
        app.press(Qt::Key_P, Qt::ControlModifier);
        QTRY_COMPARE(names.text("living", 0, "commemorationNext"), QString("Sun, Dec 6"));
        app.backend.setCalendarStyle("julian");
        QTRY_COMPARE(names.text("living", 0, "commemorationNext"), QString("Sat, Dec 19"));
        QVERIFY(write(dir.path() + "/language", "de\n"));
        QTRY_COMPARE(names.text("living", 0, "commemorationNext"), QString("Sa., 19. Dez."));
        app.click(names.in("living", 0, "commemorationTitle"));
        QCOMPARE(names.text("living", 0, "commemorationDayLabel"), QString("Zz Name day, on the Old Calendar"));
        app.backend.setCalendarStyle("revised");
        QCOMPARE(names.text("living", 0, "commemorationDayLabel"), QString("Zz Name day"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // In a small window with many names, the one being read or written on is in view.
    void theNameThatIsOpenIsInView() {
        QTemporaryDir dir;
        QByteArray list = "## For the Living\n";
        for (int i = 0; i < 24; ++i)
            list += "- Nicholas\n";
        QVERIFY(write(dir.path() + "/intercessions.md", list));
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        QVERIFY(app.resize({780, 560}));
        QTRY_COMPARE(app.window->contentItem()->height(), 560.0);
        const OpenNames names(app);
        app.press(Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(names.row("living", 23));
        auto *sheet = app.find("mainFlick");
        const auto inView = [&](int index) {
            const auto *row = names.row("living", index);
            const qreal top = row->mapToItem(sheet, QPointF()).y();
            return top >= 0 && top + row->height() <= sheet->height();
        };
        QVERIFY(!inView(20));
        for (int i = 0; i <= 20; ++i)
            app.press(Qt::Key_Tab);
        QVERIFY(names.hasKeyboard("living", 20, "nameResting"));
        QTRY_VERIFY(inView(20));
        const qreal resting = names.row("living", 20)->height();
        app.press(Qt::Key_Return);
        QTRY_VERIFY(names.row("living", 20)->height() > resting * 4);
        QTRY_VERIFY(inView(20));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void theNamesAreReachedFromTheKeyboard() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        QVERIFY(write(path, "## For the Living\n- Nicholas\n- Anna\n- Basil\n"));
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        const OpenNames names(app);
        app.press(Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(names.row("living", 2));

        // Tab goes from name to name, and Enter opens the one it is on.
        app.press(Qt::Key_Tab);
        QVERIFY(names.in("living", 0, "nameResting")->hasActiveFocus());
        QVERIFY(names.in("living", 0, "commemorationAsks")->isVisible());
        app.press(Qt::Key_Tab);
        QVERIFY(names.in("living", 1, "nameResting")->hasActiveFocus());
        // A mark in the margin shows where it is.
        QVERIFY(names.in("living", 1, "nameMark")->isVisible());
        QVERIFY(!names.in("living", 0, "nameMark")->isVisible());
        app.press(Qt::Key_Return);
        QCOMPARE(names.open(), QStringList{"living 1"});
        QVERIFY(names.in("living", 1, "nameMark")->isVisible());

        // Inside it Tab goes on through the fields and what can be done.
        for (const char *stop : {"commemorationName", "commemorationNote", "commemorationDay", "commemorationDone",
                                 "commemorationMove_in_need", "commemorationMove_departed", "commemorationRemove"}) {
            QVERIFY2(names.in("living", 1, stop)->hasActiveFocus(), stop);
            QCOMPARE(names.in("living", 1, "commemorationDone")->property("font").value<QFont>().underline(), stop == QByteArray("commemorationDone"));
            app.press(Qt::Key_Tab);
        }
        QVERIFY(names.in("living", 2, "nameResting")->hasActiveFocus());
        QCOMPARE(names.open(), QStringList{"living 1"});

        // Closed from the keyboard, it keeps its place there.
        app.press(Qt::Key_Return);
        QCOMPARE(names.open(), QStringList{"living 2"});
        app.type("a");
        app.press(Qt::Key_Return);
        QCOMPARE(names.open(), QStringList());
        QVERIFY(names.in("living", 2, "nameResting")->hasActiveFocus());
        app.press(Qt::Key_Backtab, Qt::ShiftModifier);
        QVERIFY(names.in("living", 1, "nameResting")->hasActiveFocus());
        app.press(Qt::Key_Space);
        app.press(Qt::Key_Escape);
        QCOMPARE(names.open(), QStringList());
        QVERIFY(names.in("living", 1, "nameResting")->hasActiveFocus());
        // Any of the keys that press a button does.
        for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space}) {
            app.press(key);
            QCOMPARE(names.open(), QStringList{"living 1"});
            for (int i = 0; i < 3; ++i)
                app.press(Qt::Key_Tab);
            QVERIFY(names.hasKeyboard("living", 1, "commemorationDone"));
            app.press(key);
            QCOMPARE(names.open(), QStringList());
            QVERIFY(names.hasKeyboard("living", 1, "nameResting"));
        }
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // It opens with what is said at each name, and ends with those who were forgotten.
    void thePageOfNamesLeadsToTheServiceBook() {
        Browser browser;
        QTemporaryDir dir;
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        QVERIFY(app.resize({1140, 1100}));
        QTRY_COMPARE(app.window->contentItem()->height(), 1100.0);
        app.press(Qt::Key_P, Qt::ControlModifier);

        const Intercessions *names = app.backend.intercessions();
        const auto shows = [&](const char *name, const QString &words) {
            auto *shown = app.find(name);
            return shown && shown->isVisible() && !words.isEmpty() && shown->property("text").toString() == words;
        };
        QTRY_VERIFY(app.find("namesHeader") && app.find("namesHeader")->isVisible());
        QCOMPARE(app.find("namesHeader")->property("title").toString(), names->atEachName().text);
        QVERIFY(shows("atEachNameSource", names->atEachName().reference));
        QVERIFY(shows("forTheForgotten", names->forTheForgotten().text));
        QVERIFY(shows("forTheForgottenSource", names->forTheForgotten().reference));

        app.click(item(app.find("atEachNameSource"), "words"));
        app.click(item(app.find("forTheForgottenSource"), "words"));
        QCOMPARE(browser.pages, (QList<QUrl>{QUrl(names->atEachName().link), QUrl(names->forTheForgotten().link)}));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // Another program may write the file, such as one that brings it from another
    // computer.
    void aNameBeingWrittenIsLeftAlone() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/intercessions.md";
        QVERIFY(write(path, "## For the Living\n- Nicholas\n- Anna\n"));
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        const OpenNames names(app);
        app.press(Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(names.row("living", 1));
        app.click(names.in("living", 1, "commemorationTitle"));
        app.click(names.in("living", 1, "commemorationNote"));
        app.type("my sis");
        QVERIFY(write(path, "## For the Living\n- Nicholas — my brother\n- Anna\n- Basil\n"));
        QTRY_VERIFY(names.row("living", 2));
        QVERIFY(names.in("living", 1, "commemorationNote")->hasActiveFocus());
        app.type("ter");
        app.press(Qt::Key_Return);
        QCOMPARE(read(path), QByteArray("## For the Living\n- Nicholas — my brother\n- Anna — my sister\n- Basil\n"));

        // The rows stand as the names do in the file, and it goes with its own.
        const auto shown = [&] {
            QStringList all;
            for (int i = 0; names.row("living", i); ++i)
                all << names.in("living", i, "commemorationTitle")->property("text").toString();
            return all.join(' ');
        };
        app.click(names.in("living", 2, "commemorationTitle"));
        app.click(names.in("living", 2, "commemorationNote"));
        app.type("in Athens");
        QVERIFY(write(path, "## For the Living\n- Zoe\n- Basil\n- Peter\n- Nicholas — my brother\n- Anna — my sister\n"));
        QTRY_COMPARE(shown(), QString("Zoe Basil Peter Nicholas Anna"));
        QCOMPARE(names.open(), QStringList{"living 1"});
        QCOMPARE(names.text("living", 1, "commemorationNote"), QString("in Athens"));
        app.press(Qt::Key_Return);
        QVERIFY(read(path).contains("- Zoe\n- Basil — in Athens\n- Peter\n"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void theNamesComeUpOnTheirDays() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/intercessions.md",
                      "## For the Living\n- Nicholas [name day: 12-06]\n\n## For the Departed\n- Maria [reposed: 2026-11-16]\n"));
        TestWindow app(dir.path(), QDate(2026, 12, 6));
        QVERIFY(app.isReady());
        QVERIFY(app.resize({1000, 640}));

        // On the journal's page, in a line that opens the names.
        auto *line = app.find("rememberedLabel");
        QVERIFY(line->isVisible());
        QCOMPARE(line->property("text").toString(), QString("Name day: Nicholas"));
        app.click(item(line, "words"));
        QCOMPARE(app.window->property("activeView").toString(), QString("intercessions"));
        app.press(Qt::Key_Escape);
        app.backend.previousDay();
        QVERIFY(!line->isVisible());
        app.backend.nextDay();

        // And on The Day, which stays where it was read when a name changes.
        app.press(Qt::Key_G, Qt::ControlModifier);
        QTRY_VERIFY(app.find("dayRemembered_0"));
        QCOMPARE(app.find("dayRemembered_0")->property("text").toString(), QString("Name day: Nicholas"));
        QVERIFY(!app.find("dayRememberedNote")->isVisible());
        auto *flick = app.find("mainFlick");
        app.press(Qt::Key_Down);
        QTRY_VERIFY(flick->property("contentY").toReal() > 0);
        QTest::qWait(300);
        const qreal there = flick->property("contentY").toReal();
        app.backend.intercessions()->rename(keyOf(*app.backend.intercessions(), "living", 0), "Klaus");
        QTRY_COMPARE(app.find("dayRemembered_0")->property("text").toString(), QString("Name day: Klaus"));
        QTest::qWait(300);
        QCOMPARE(flick->property("contentY").toReal(), there);
        app.backend.churchDay()->show("2026-12-25");
        QTRY_COMPARE(app.find("dayRemembered_0")->property("text").toString(), QString("Memorial: Maria (40th day)"));
        QTRY_VERIFY(app.find("dayRememberedNote")->isVisible());
        app.picture("day-memorial-feast");
        app.backend.churchDay()->show("2026-12-26");
        QTRY_VERIFY(!app.find("dayRemembered")->isVisible());
        app.backend.churchDay()->show("2026-12-25");
        QTRY_VERIFY(app.find("dayRemembered_0"));
        app.click(item(app.find("dayRemembered_0"), "words"));
        QCOMPARE(app.window->property("activeView").toString(), QString("intercessions"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // Each page is begun without the mouse: Tab takes up the pen at its first
    // question, and Escape puts it down.
    void tabTakesUpThePen() {
        QTemporaryDir dir;
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        const QMap<int, QString> first = {
            {Qt::Key_1, "morningGratitudeEditor"},
            {Qt::Key_2, "eveningThanksgivingEditor"},
            {Qt::Key_3, "reflectionEditor"},
        };
        for (auto page = first.cbegin(); page != first.cend(); ++page) {
            app.press(page.key(), Qt::ControlModifier);
            app.press(Qt::Key_Tab);
            QVERIFY2(app.find(page.value())->hasActiveFocus(), qPrintable(page.value()));
            app.type("Snow.");
            QCOMPARE(app.find(page.value())->property("text").toString(), QString("Snow."));
            app.press(Qt::Key_Escape);
            QVERIFY(!app.find(page.value())->hasActiveFocus());
        }
        // The list of keys says so.
        app.press(Qt::Key_F1);
        auto *help = app.window->findChild<QObject *>("help");
        QTRY_VERIFY(help->property("opened").toBool());
        QVERIFY(item(help->property("contentItem").value<QQuickItem *>(), "shortcut_Tab"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // A morning is written, a page is changed and an earlier day is opened, and
    // the mouse is never touched.
    void theJournalIsKeptWithoutAMouse() {
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.path() + "/entries"));
        QVERIFY(write(dir.path() + "/entries/2026-12-20.md", "## Morning\n\n### Gratitude\nThe first snow.\n"));
        QVERIFY(write(dir.path() + "/entries/2026-12-18.md", "## Morning\n\n### Gratitude\nBread.\n"));
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        app.backend.confirmPractice();
        QVERIFY(app.isReady());
        QVERIFY(app.resize({1200, 900}));
        const auto on = [&app] { return app.window->activeFocusItem(); };
        const auto named = [&] { return on() ? QAccessible::queryAccessibleInterface(on())->text(QAccessible::Name) : QString(); };
        const auto role = [&] { return QAccessible::queryAccessibleInterface(on())->role(); };
        const auto outlined = [&] { return item(on(), "keyboardOutline") && item(on(), "keyboardOutline")->isVisible(); };
        // Tab until the keyboard is on something of that name.
        const auto reach = [&](const QString &name, int key = Qt::Key_Tab) {
            for (int i = 0; i < 60; ++i) {
                app.press(key, key == Qt::Key_Backtab ? Qt::ShiftModifier : Qt::NoModifier);
                if (named() == name)
                    return true;
            }
            return false;
        };

        // The first question, and back from it the state of the heart. In the
        // evening the app opens on the evening.
        app.press(Qt::Key_1, Qt::ControlModifier);
        app.press(Qt::Key_Tab);
        QVERIFY(app.find("morningGratitudeEditor")->hasActiveFocus());
        QVERIFY(named().startsWith("What gift from God"));
        app.type("Snow.");
        app.press(Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(role(), QAccessible::CheckBox);
        QVERIFY(outlined());
        app.picture("keyboard-chip");
        const QString heart = named();
        app.press(Qt::Key_Right);
        QVERIFY(named() != heart);
        QVERIFY(!QAccessible::queryAccessibleInterface(on())->state().checked);
        app.press(Qt::Key_Space);
        QCOMPARE(app.backend.morningStates().size(), 1);
        QVERIFY(QAccessible::queryAccessibleInterface(on())->state().checked);
        QVERIFY(outlined());

        // The headings above, as one stop, with the arrows between them.
        app.press(Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(role(), QAccessible::PageTab);
        app.press(Qt::Key_Right);
        app.press(Qt::Key_Return);
        QCOMPARE(app.window->property("mode").toInt(), 1);
        QVERIFY(outlined());
        app.picture("keyboard-tab");

        // The month in the sidebar: a day the journal is saved under the hand of.
        QVERIFY(reach("Previous month", Qt::Key_Backtab));
        app.press(Qt::Key_Tab);
        app.press(Qt::Key_Tab);
        QVERIFY2(named().contains("December 23"), qPrintable(named()));
        QVERIFY(app.backend.saveNow());
        QTRY_VERIFY(named().contains("Recorded reflection"));
        app.press(Qt::Key_Up);
        QVERIFY(named().contains("December 16"));
        app.press(Qt::Key_Right);
        app.press(Qt::Key_Right);
        QVERIFY(named().contains("December 18"));
        app.picture("keyboard-month");
        app.press(Qt::Key_Return);
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-18"));
        QVERIFY(app.find("mainFlick")->hasActiveFocus());

        // The list of days: the arrows go along it and Enter opens one.
        auto *list = app.find("historyList");
        for (int i = 0; i < 60 && !list->hasActiveFocus(); ++i)
            app.press(Qt::Key_Backtab, Qt::ShiftModifier);
        QVERIFY(list->hasActiveFocus());
        QCOMPARE(list->property("currentIndex").toInt(), 0);
        app.press(Qt::Key_Down);
        app.picture("keyboard-history");
        app.press(Qt::Key_Return);
        QCOMPARE(app.backend.currentDateIso(), QString("2026-12-20"));
        QCOMPARE(list->property("currentIndex").toInt(), -1);

        // The views are one stop too, with the settings last. Then home again.
        app.press(Qt::Key_1, Qt::ControlModifier);
        QVERIFY(reach("Journal", Qt::Key_Backtab));
        for (int i = 0; i < 6; ++i)
            app.press(Qt::Key_Down);
        QCOMPARE(named(), QString("Rule & Settings"));
        QVERIFY(outlined());
        app.press(Qt::Key_Space);
        QCOMPARE(app.window->property("activeView").toString(), QString("settings"));
        app.press(Qt::Key_Tab);
        QVERIFY2(on()->isVisible() && on() != app.find("mainFlick"), qPrintable(named()));
        QCOMPARE(role(), QAccessible::RadioButton);
        app.press(Qt::Key_Escape);
        QCOMPARE(app.window->property("activeView").toString(), QString("journal"));
        app.press(Qt::Key_Tab);
        QVERIFY(app.find("morningGratitudeEditor")->hasActiveFocus());
        QVERIFY(read(dir.path() + "/entries/2026-12-23.md").contains("Snow."));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    // A click leaves no outline behind, and what can't be pressed is passed over.
    void theOutlineBelongsToTheKeyboard() {
        QTemporaryDir dir;
        TestWindow app(dir.path(), QDate(2026, 12, 23));
        QVERIFY(app.isReady());
        app.click(app.find("tabEvening"));
        QCOMPARE(app.window->property("mode").toInt(), 1);
        QVERIFY(app.find("mainFlick")->hasActiveFocus());
        // The days to come can't be written on.
        auto *day = item(app.find("day_24"), "keyboardOutline")->parentItem();
        QVERIFY(day->isEnabled());
        QVERIFY(!item(app.find("day_25"), "keyboardOutline")->parentItem()->isEnabled());
        day->forceActiveFocus(Qt::TabFocusReason);
        app.press(Qt::Key_Right);
        QVERIFY(day->hasActiveFocus());
        // The heading's own buttons say what they do.
        for (const char *name : {"sidebarButton", "prevDayButton", "nextDayButton", "helpButton"})
            QVERIFY2(!QAccessible::queryAccessibleInterface(app.find(name))->text(QAccessible::Name).isEmpty(), name);
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void windowLoadsAnswersKeyboardAndPersistsJournal() {
        QTemporaryDir dir;
        const QDate today(2026, 12, 21);
        TestWindow app(dir.path(), today);
        QVERIFY(app.isReady());
        auto *window = app.window;
        Backend &backend = app.backend;

        // Verify the real Orthodox icon image loaded cleanly.
        auto *dailyIcon = item(window->contentItem(), "dailyIconImage");
        QVERIFY(dailyIcon);
        QCOMPARE(dailyIcon->property("status").toInt(), 1); // Image.Ready

        // Switch through Morning, Evening, and Reflection via Ctrl+1/2/3.
        QTest::keyClick(window, Qt::Key_1, Qt::ControlModifier);
        QCOMPARE(window->property("mode").toInt(), 0);
        QTest::keyClick(window, Qt::Key_2, Qt::ControlModifier);
        QCOMPARE(window->property("mode").toInt(), 1);
        QTest::keyClick(window, Qt::Key_3, Qt::ControlModifier);
        QCOMPARE(window->property("mode").toInt(), 2);
        QTest::keyClick(window, Qt::Key_1, Qt::ControlModifier);

        // Type into Morning Gratitude and persist via Ctrl+S.
        auto *editor = item(window->contentItem(), "morningGratitudeEditor");
        QVERIFY(editor);
        editor->forceActiveFocus();
        app.type("Thankful for stillness");
        // The saying steps back while writing, and returns when Escape puts the pen down.
        auto *saying = item(window->contentItem(), "quoteCard");
        QVERIFY(saying);
        QVERIFY(saying->property("compact").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(!editor->hasActiveFocus());
        QVERIFY(!saying->property("compact").toBool());
        QCOMPARE(window->property("serifFont").toString(), QString("EB Garamond"));
        QTest::keyClick(window, Qt::Key_S, Qt::ControlModifier);
        QCOMPARE(backend.morningGratitude(), QString("Thankful for stillness"));
        QVERIFY(QFileInfo::exists(dir.path() + "/entries/2026-12-21.md"));

        // Navigate to previous day and back to today; verify text reloads cleanly.
        QTest::keyClick(window, Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(backend.currentDate(), today.addDays(-1));
        QCOMPARE(editor->property("text").toString(), QString());
        QTest::keyClick(window, Qt::Key_T, Qt::ControlModifier);
        QCOMPARE(backend.currentDate(), today);
        QCOMPARE(editor->property("text").toString(), QString("Thankful for stillness"));

        // Open and close the Icon Contemplation lightbox via Ctrl+I and Escape.
        auto *lightbox = window->findChild<QObject *>("iconLightbox");
        QVERIFY(lightbox);
        QTest::keyClick(window, Qt::Key_I, Qt::ControlModifier);
        QTRY_VERIFY(lightbox->property("opened").toBool());
        // Space moves on to another icon, and it fills most of the window.
        const QString firstIcon = backend.iconKey();
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(backend.iconKey() != firstIcon);
        auto *contemplated = item(lightbox->property("contentItem").value<QQuickItem *>(), "contemplatedIcon");
        QVERIFY(contemplated);
        QVERIFY(contemplated->height() > window->height() * 0.7);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!lightbox->property("visible").toBool());

        // Switch through secondary sanctuary views (Intercessions, Confession, Patterns, Settings) and back with Esc.
        QTest::keyClick(window, Qt::Key_P, Qt::ControlModifier);
        QCOMPARE(window->property("activeView").toString(), QStringLiteral("intercessions"));
        QTest::keyClick(window, Qt::Key_K, Qt::ControlModifier);
        QCOMPARE(window->property("activeView").toString(), QStringLiteral("confession"));
        QTest::keyClick(window, Qt::Key_M, Qt::ControlModifier);
        QCOMPARE(window->property("activeView").toString(), QStringLiteral("patterns"));
        QTest::keyClick(window, Qt::Key_Comma, Qt::ControlModifier);
        QCOMPARE(window->property("activeView").toString(), QStringLiteral("settings"));
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(window->property("activeView").toString(), QStringLiteral("journal"));

        // Open and close keyboard shortcuts overlay via F1 and Escape.
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        // The weekday letters stand over their days.
        for (int column : {0, 3, 6}) {
            auto *weekday = item(window->contentItem(), QString("weekday_%1").arg(column));
            auto *day = item(window->contentItem(), QString("day_%1").arg(column));
            QVERIFY(weekday && day);
            QCOMPARE(weekday->mapToScene(QPointF(weekday->width() / 2, 0)).x(),
                     day->mapToScene(QPointF(day->width() / 2, 0)).x());
        }

        // Closing the search lets every day back into the list.
        auto *search = item(window->contentItem(), "searchField");
        QVERIFY(search);
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QVERIFY(search->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Z);
        backend.setStateFilter("heavy");
        QCOMPARE(backend.entries().size(), 0);
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(!search->isVisible());
        QCOMPARE(backend.entries().size(), 1);

        // A name and its note go into the commemoration book from the keyboard.
        QTest::keyClick(window, Qt::Key_P, Qt::ControlModifier);
        auto *name = item(window->contentItem(), "intercessionName_departed");
        auto *note = item(window->contentItem(), "intercessionNote_departed");
        QVERIFY(name && note && !note->isVisible());
        name->forceActiveFocus();
        app.type("Nicholas");
        QVERIFY(note->isVisible());
        note->forceActiveFocus();
        app.type("grandfather");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend.intercessions()->departed().size(), 1);
        QCOMPARE(backend.intercessions()->departed().first().toMap().value("note").toString(), QString("grandfather"));
        QVERIFY(app.find("nameRow_departed_0"));

        // Past examinations stay folded until asked for, and fold on leaving.
        QTest::keyClick(window, Qt::Key_K, Qt::ControlModifier);
        auto *gathered = item(window->contentItem(), "gatheredExaminations");
        auto *toggle = item(window->contentItem(), "gatheredToggle");
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(gathered && toggle && toggle->isVisible() && !gathered->isVisible());
        app.click(toggle);
        QVERIFY(gathered->isVisible());
        QTest::keyClick(window, Qt::Key_Escape);
        QTest::keyClick(window, Qt::Key_K, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(toggle->isVisible() && !gathered->isVisible());

        // Resetting the prompts also clears a field the user has typed in.
        QTest::keyClick(window, Qt::Key_Comma, Qt::ControlModifier);
        auto *prompt = item(window->contentItem(), "customPrompt_morningGratitude");
        QVERIFY(prompt);
        prompt->forceActiveFocus();
        app.type("What is good");
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(backend.hasCustomPrompts());
        prompt->setFocus(false);
        window->contentItem()->forceActiveFocus();
        backend.resetCustomPrompts();
        QCOMPARE(prompt->property("text").toString(), QString());
        QTest::keyClick(window, Qt::Key_Escape);

        // In the narrowest window every view is still reachable, from a drawer.
        auto *sidebar = item(window->contentItem(), "historySidebar");
        QVERIFY(sidebar && sidebar->isVisible());
        QVERIFY(app.resize({window->minimumWidth(), 800}));
        QTRY_VERIFY(!sidebar->isVisible());
        // The longest date leaves the way to the next day clear.
        backend.selectDate(QStringLiteral("2026-09-23"));
        auto *next = app.find("nextDayButton"), *back = app.find("todayButton");
        QVERIFY(back->isVisible());
        QTRY_VERIFY(next->mapToScene({next->width(), 0}).x() <= back->mapToScene({}).x());
        backend.goToToday();
        for (const QString name : {"Day", "Intercessions", "Confession", "Patterns", "Settings", "Journal"}) {
            QTest::keyClick(window, Qt::Key_B, Qt::ControlModifier);
            QVERIFY(sidebar->isVisible());
            QTRY_COMPARE(window->property("drawerSlide").toDouble(), 0.0);
            auto *nav = item(window->contentItem(), "nav" + name);
            QVERIFY(nav);
            QTest::mouseClick(window, Qt::LeftButton, {}, nav->mapToScene(QPointF(20, nav->height() / 2)).toPoint());
            QCOMPARE(window->property("activeView").toString(), name.toLower());
            QTRY_VERIFY(!sidebar->isVisible());
        }
        QTest::keyClick(window, Qt::Key_B, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!sidebar->isVisible());

        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }
};

QTEST_MAIN(NepsisTests)
#include "nepsis_tests.moc"
