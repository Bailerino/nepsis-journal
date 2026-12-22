#include "reminders.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

bool writeAtomicFile(const QString &path, const QByteArray &bytes, QString *error) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        if (error)
            *error = QStringLiteral("Could not create systemd user directory.");
        return false;
    }
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

} // namespace

ReminderManager::ReminderManager(const QString &systemdDirectory,
                                 const QString &systemctlPath,
                                 const QString &notifySendPath,
                                 QObject *parent)
    : QObject(parent)
    , m_systemdDir(systemdDirectory.isEmpty() ? defaultSystemdDirectory() : systemdDirectory)
    , m_systemctl(systemctlPath.isEmpty() ? QStringLiteral("systemctl") : systemctlPath)
    , m_notifySend(notifySendPath.isEmpty() ? QStringLiteral("notify-send") : notifySendPath) {
    connect(&m_process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
        const CommandStep finished = m_queue.isEmpty() ? CommandStep{} : m_queue.takeFirst();
        if (!finished.ignoreFailure && (status != QProcess::NormalExit || exitCode != 0)) {
            const QString err = QString::fromUtf8(m_process.readAllStandardError()).trimmed();
            setError(err.isEmpty()
                         ? QStringLiteral("Could not update systemd user timer.")
                         : err);
        }
        m_running = false;
        runNextCommand();
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        const CommandStep failed = m_queue.isEmpty() ? CommandStep{} : m_queue.takeFirst();
        if (!failed.ignoreFailure)
            setError(m_process.errorString());
        m_running = false;
        runNextCommand();
    });
}

ReminderManager::~ReminderManager() {
    m_queue.clear();
    m_process.disconnect(this);
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
}

QString ReminderManager::defaultSystemdDirectory() {
    const QString env = qEnvironmentVariable("NEPSIS_SYSTEMD_DIR");
    if (!env.isEmpty())
        return env;
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
         + QStringLiteral("/systemd/user");
}

bool ReminderManager::isValidTime(const QString &hhmm) {
    static const QRegularExpression re(QStringLiteral("^([01]\\d|2[0-3]):([0-5]\\d)$"));
    return re.match(hhmm.trimmed()).hasMatch();
}

bool ReminderManager::apply(bool morningEnabled, const QString &morningTime,
                            bool eveningEnabled, const QString &eveningTime) {
    setError({});

    if (morningEnabled && !isValidTime(morningTime)) {
        setError(QStringLiteral("Morning reminder time must use 24-hour HH:MM format (e.g. 07:30)."));
        return false;
    }
    if (eveningEnabled && !isValidTime(eveningTime)) {
        setError(QStringLiteral("Evening reminder time must use 24-hour HH:MM format (e.g. 21:00)."));
        return false;
    }

    const QString morningTimerPath = m_systemdDir + QStringLiteral("/nepsis-morning.timer");
    const QString eveningTimerPath = m_systemdDir + QStringLiteral("/nepsis-evening.timer");
    const bool morningExisted = QFileInfo::exists(morningTimerPath);
    const bool eveningExisted = QFileInfo::exists(eveningTimerPath);

    QString writeErr;
    if (morningEnabled) {
        if (!writeUnits(QStringLiteral("morning"), morningTime.trimmed(), &writeErr)) {
            setError(writeErr);
            return false;
        }
    } else if (morningExisted) {
        enqueueCommand(m_systemctl, {QStringLiteral("--user"), QStringLiteral("disable"),
                                     QStringLiteral("--now"), QStringLiteral("nepsis-morning.timer")},
                       true);
        removeUnits(QStringLiteral("morning"));
    }

    if (eveningEnabled) {
        if (!writeUnits(QStringLiteral("evening"), eveningTime.trimmed(), &writeErr)) {
            setError(writeErr);
            return false;
        }
    } else if (eveningExisted) {
        enqueueCommand(m_systemctl, {QStringLiteral("--user"), QStringLiteral("disable"),
                                     QStringLiteral("--now"), QStringLiteral("nepsis-evening.timer")},
                       true);
        removeUnits(QStringLiteral("evening"));
    }

    if (morningEnabled || eveningEnabled || morningExisted || eveningExisted) {
        enqueueCommand(m_systemctl, {QStringLiteral("--user"), QStringLiteral("daemon-reload")}, false);
        if (morningEnabled) {
            enqueueCommand(m_systemctl, {QStringLiteral("--user"), QStringLiteral("enable"),
                                         QStringLiteral("--now"), QStringLiteral("nepsis-morning.timer")},
                           false);
        }
        if (eveningEnabled) {
            enqueueCommand(m_systemctl, {QStringLiteral("--user"), QStringLiteral("enable"),
                                         QStringLiteral("--now"), QStringLiteral("nepsis-evening.timer")},
                           false);
        }
    }
    return true;
}

void ReminderManager::sendTestNotification(const QString &period) {
    setError({});
    const bool isEvening = (period == QStringLiteral("evening"));
    const QString title = isEvening
        ? QStringLiteral("Nepsis · Evening Watchfulness")
        : QStringLiteral("Nepsis · Morning Watchfulness");
    const QString body = isEvening
        ? QStringLiteral("Examine the day gently and entrust the night to Christ.")
        : QStringLiteral("Offer the first-fruits of this day in quiet gratitude.");
    enqueueCommand(m_notifySend,
                   {QStringLiteral("-a"), QStringLiteral("Nepsis"),
                    QStringLiteral("-i"), QStringLiteral("nepsis"),
                    title, body},
                   false);
}

bool ReminderManager::writeUnits(const QString &period, const QString &hhmm, QString *error) const {
    const bool isEvening = (period == QStringLiteral("evening"));
    const QString title = isEvening
        ? QStringLiteral("Nepsis · Evening Watchfulness")
        : QStringLiteral("Nepsis · Morning Watchfulness");
    const QString body = isEvening
        ? QStringLiteral("Examine the day gently and entrust the night to Christ.")
        : QStringLiteral("Offer the first-fruits of this day in quiet gratitude.");

    const QString notifyExec = QStandardPaths::findExecutable(m_notifySend);
    const QString notifyBin = notifyExec.isEmpty() ? m_notifySend : notifyExec;

    const QString serviceContent = QStringLiteral(
        "[Unit]\n"
        "Description=Nepsis %1 Watchfulness Reminder\n\n"
        "[Service]\n"
        "Type=oneshot\n"
        "ExecStart=%2 -a Nepsis -i nepsis \"%3\" \"%4\"\n")
        .arg(isEvening ? QStringLiteral("Evening") : QStringLiteral("Morning"),
             notifyBin, title, body);

    const QString timerContent = QStringLiteral(
        "[Unit]\n"
        "Description=Daily Nepsis %1 Watchfulness Reminder\n\n"
        "[Timer]\n"
        "OnCalendar=*-*-* %2:00\n"
        "Persistent=false\n"
        "Unit=nepsis-%3.service\n\n"
        "[Install]\n"
        "WantedBy=timers.target\n")
        .arg(isEvening ? QStringLiteral("Evening") : QStringLiteral("Morning"),
             hhmm, period);

    const QString servicePath = m_systemdDir + QStringLiteral("/nepsis-") + period + QStringLiteral(".service");
    const QString timerPath = m_systemdDir + QStringLiteral("/nepsis-") + period + QStringLiteral(".timer");
    return writeAtomicFile(servicePath, serviceContent.toUtf8(), error)
        && writeAtomicFile(timerPath, timerContent.toUtf8(), error);
}

void ReminderManager::removeUnits(const QString &period) const {
    QFile::remove(m_systemdDir + QStringLiteral("/nepsis-") + period + QStringLiteral(".timer"));
    QFile::remove(m_systemdDir + QStringLiteral("/nepsis-") + period + QStringLiteral(".service"));
}

void ReminderManager::enqueueCommand(const QString &program, const QStringList &args, bool ignoreFailure) {
    m_queue.append({program, args, ignoreFailure});
    runNextCommand();
}

void ReminderManager::runNextCommand() {
    if (m_running || m_queue.isEmpty() || m_process.state() != QProcess::NotRunning)
        return;
    m_running = true;
    const CommandStep &next = m_queue.constFirst();
    m_process.start(next.program, next.args);
}

void ReminderManager::setError(const QString &error) {
    if (m_errorMessage == error)
        return;
    m_errorMessage = error;
    emit statusChanged();
}
