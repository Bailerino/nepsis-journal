// nepsis — Orthodox daily journal of watchfulness and reflection.

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDate>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "journalstore.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("nepsis");
    app.setApplicationVersion("0.3.0");

    // Matches the window to nepsis.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("nepsis");
    app.setWindowIcon(QIcon::fromTheme("nepsis", QIcon(":/nepsis.svg")));

    QCommandLineParser parser;
    parser.setApplicationDescription("Nepsis — Orthodox daily journal of watchfulness and reflection");
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption dateOpt(QStringList{"d", "date"}, "Open journal on a specific date (YYYY-MM-DD).", "date");
    QCommandLineOption modeOpt(
        QStringList{"m", "mode"},
        "Initial mode or view (morning, evening, reflection, intercessions, confession, patterns, settings).",
        "mode");
    parser.addOption(dateOpt);
    parser.addOption(modeOpt);
    parser.addPositionalArgument("file", "Optional YYYY-MM-DD.md journal file to open.", "[file]");
    parser.process(app);

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    const QString envDir = qEnvironmentVariable("NEPSIS_DATA_DIR");
    QString storageDir = envDir.isEmpty() ? JournalStore::defaultDirectory() : envDir;
    QString initialDateIso = parser.value(dateOpt).trimmed();

    // Support `nepsis /path/to/YYYY-MM-DD.md` (matching `Exec=nepsis %f` in nepsis.desktop).
    const QStringList positional = parser.positionalArguments();
    if (!positional.isEmpty()) {
        const QFileInfo info(positional.first());
        static const QRegularExpression dateFileRe(QStringLiteral("^(\\d{4}-\\d{2}-\\d{2})\\.md$"));
        const auto match = dateFileRe.match(info.fileName());
        if (match.hasMatch()) {
            if (initialDateIso.isEmpty())
                initialDateIso = match.captured(1);
            if (envDir.isEmpty() && info.exists())
                storageDir = info.absolutePath();
        }
    }

    Backend backend(storageDir);
    if (!initialDateIso.isEmpty())
        backend.selectDate(initialDateIso);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &backend, &Backend::saveNow);

    QString initialView = QStringLiteral("journal");
    int initialMode = backend.defaultMode();
    const QString modeArg = parser.value(modeOpt).trimmed().toLower();
    if (modeArg == QStringLiteral("morning")) {
        initialMode = 0;
    } else if (modeArg == QStringLiteral("evening")) {
        initialMode = 1;
    } else if (modeArg == QStringLiteral("reflection")) {
        initialMode = 2;
    } else if (modeArg == QStringLiteral("intercessions")
               || modeArg == QStringLiteral("pomyanik")) {
        initialView = QStringLiteral("intercessions");
    } else if (modeArg == QStringLiteral("settings")
               || modeArg == QStringLiteral("rule")) {
        initialView = QStringLiteral("settings");
    } else if (modeArg == QStringLiteral("confession")
               || modeArg == QStringLiteral("patterns")) {
        initialView = modeArg;
    }

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("initialView", initialView);
    engine.rootContext()->setContextProperty("initialMode", initialMode);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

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
