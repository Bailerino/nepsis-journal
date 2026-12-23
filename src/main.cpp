// nepsis — Orthodox daily journal of watchfulness and reflection.

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDate>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonObject>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSocketNotifier>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <csignal>
#include <sys/socket.h>
#include <unistd.h>

#include "backend.h"
#include "journalstore.h"
#include "singleinstance.h"
#include "theme.h"
#include "today.h"
#include "translator.h"

namespace {

int quitSignal[2] = {-1, -1};

// Logging out, `pkill nepsis` and Ctrl+C in a terminal quit the way closing
// the window does, so what was typed a moment ago is still saved. A signal
// handler may do almost nothing, so it only wakes the event loop.
void quitOnSignals(QGuiApplication *app) {
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, quitSignal) != 0)
        return;
    auto *notifier = new QSocketNotifier(quitSignal[1], QSocketNotifier::Read, app);
    QObject::connect(notifier, &QSocketNotifier::activated, app, &QCoreApplication::quit);
    struct sigaction action = {};
    action.sa_handler = [](int) {
        const char byte = 0;
        [[maybe_unused]] const auto written = ::write(quitSignal[0], &byte, 1);
    };
    action.sa_flags = SA_RESTART;
    for (const int number : {SIGTERM, SIGINT, SIGHUP})
        ::sigaction(number, &action, nullptr);
}

bool isAsked(int argc, char *argv[], std::initializer_list<const char *> options) {
    return std::any_of(argv + 1, argv + argc, [options](const char *argument) {
        return std::any_of(options.begin(), options.end(), [argument](const char *option) { return qstrcmp(argument, option) == 0; });
    });
}

} // namespace

int main(int argc, char *argv[]) {
    // What only prints has to work over ssh and under a timer too. Without a
    // display a QGuiApplication ends the program as it is made, so this can't
    // wait for the parser.
    const bool today = isAsked(argc, argv, {"today"});
    if (today || isAsked(argc, argv, {"-h", "--help", "--help-all", "-v", "--version"}))
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("nepsis");
    app.setApplicationVersion("0.4.0");

    // Matches the window to nepsis.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("nepsis");
    app.setWindowIcon(QIcon::fromTheme("nepsis", QIcon(":/nepsis.svg")));

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    const QString envDir = qEnvironmentVariable("NEPSIS_DATA_DIR");
    QString storageDir = envDir.isEmpty() ? JournalStore::defaultDirectory() : envDir;
    if (today)
        return Today::run(app.arguments(), storageDir);

    QCommandLineParser parser;
    parser.setApplicationDescription("Nepsis — Orthodox daily journal of watchfulness and reflection\n\n"
                                     "nepsis today tells the day's feast, fast and readings in the terminal.");
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption dateOpt(QStringList{"d", "date"}, "Open journal on a specific date (YYYY-MM-DD).", "date");
    QCommandLineOption modeOpt(
        QStringList{"m", "mode"},
        "Initial mode or view (morning, evening, reflection, day, book, intercessions, confession, patterns, settings).",
        "mode");
    parser.addOption(dateOpt);
    parser.addOption(modeOpt);
    parser.addPositionalArgument("file", "Optional YYYY-MM-DD.md journal file to open.", "[file]");
    parser.process(app);

    QQuickStyle::setStyle("Material");
    Theme theme;
    QString initialDateIso = parser.value(dateOpt).trimmed();

    // Support `nepsis /path/to/YYYY-MM-DD.md` (matching `Exec=nepsis %f` in nepsis.desktop).
    bool openedOneFile = false;
    const QStringList positional = parser.positionalArguments();
    if (!positional.isEmpty()) {
        const QFileInfo info(positional.first());
        static const QRegularExpression dateFileRe(QStringLiteral("^(\\d{4}-\\d{2}-\\d{2})\\.md$"));
        const auto match = dateFileRe.match(info.fileName());
        if (match.hasMatch()) {
            if (initialDateIso.isEmpty())
                initialDateIso = match.captured(1);
            if (envDir.isEmpty() && info.exists()) {
                openedOneFile = info.absolutePath() != QFileInfo(storageDir).absoluteFilePath();
                storageDir = info.absolutePath();
            }
        }
    }

    // What was asked for, if anything: a view, or one of the journal's pages.
    QString view;
    int mode = -1;
    const QString modeArg = parser.value(modeOpt).trimmed().toLower();
    if (modeArg == QStringLiteral("morning")) {
        mode = 0;
    } else if (modeArg == QStringLiteral("evening")) {
        mode = 1;
    } else if (modeArg == QStringLiteral("reflection")) {
        mode = 2;
    } else if (modeArg == QStringLiteral("intercessions")
               || modeArg == QStringLiteral("pomyanik")) {
        view = QStringLiteral("intercessions");
    } else if (modeArg == QStringLiteral("settings")
               || modeArg == QStringLiteral("rule")) {
        view = QStringLiteral("settings");
    } else if (modeArg == QStringLiteral("day")
               || modeArg == QStringLiteral("book")
               || modeArg == QStringLiteral("confession")
               || modeArg == QStringLiteral("patterns")) {
        view = modeArg;
    }
    if (view.isEmpty() && (mode != -1 || !initialDateIso.isEmpty()))
        view = QStringLiteral("journal");

    // A picture of the window is taken beside the one that may be open.
    const bool onlyDrawing = qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT");
    SingleInstance instance(storageDir);
    if (!onlyDrawing
        && !instance.claim({
            {QStringLiteral("date"), initialDateIso},
            {QStringLiteral("view"), view},
            {QStringLiteral("mode"), mode},
            {QStringLiteral("activationToken"), qEnvironmentVariable("XDG_ACTIVATION_TOKEN")},
        }))
        return 0;

    Backend backend(storageDir);
    if (view == QStringLiteral("day"))
        backend.churchDay()->show(initialDateIso);
    else if (!initialDateIso.isEmpty())
        backend.selectDate(initialDateIso);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &backend, &Backend::settle);
    quitOnSignals(&app);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("initialView", view.isEmpty() ? QStringLiteral("journal") : view);
    engine.rootContext()->setContextProperty("initialMode", mode == -1 ? backend.defaultMode() : mode);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    QObject::connect(&instance, &SingleInstance::requested, &app, [&engine](const QJsonObject &request) {
        // The compositor lets a window come forward only with the token the
        // launcher gave to the Nepsis that was started second.
        qputenv("XDG_ACTIVATION_TOKEN", request.value(QStringLiteral("activationToken")).toString().toUtf8());
        QMetaObject::invokeMethod(engine.rootObjects().constFirst(), "openRequest",
                                  Q_ARG(QVariant, request.toVariantMap()));
    });
    // After the window is up, so copying never holds it back.
    if (!openedOneFile && !onlyDrawing)
        QTimer::singleShot(3000, &backend, &Backend::startBackups);

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
