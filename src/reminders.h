#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

// Manages opt-in Morning & Evening desktop reminders using standard Linux
// systemd --user timers and notify-send, without blocking the GUI thread.
class ReminderManager : public QObject {
    Q_OBJECT

public:
    explicit ReminderManager(const QString &systemdDirectory = {},
                             const QString &systemctlPath = {},
                             const QString &notifySendPath = {},
                             QObject *parent = nullptr);
    ~ReminderManager() override;

    static QString defaultSystemdDirectory();
    static bool isValidTime(const QString &hhmm);

    QString systemdDirectory() const { return m_systemdDir; }
    QString errorMessage() const { return m_errorMessage; }

    bool apply(bool morningEnabled, const QString &morningTime,
               bool eveningEnabled, const QString &eveningTime);
    void sendTestNotification(const QString &period);

signals:
    void statusChanged();

private:
    struct CommandStep {
        QString program;
        QStringList args;
        bool ignoreFailure = false;
    };

    bool writeUnits(const QString &period, const QString &hhmm, QString *error) const;
    void removeUnits(const QString &period) const;
    void enqueueCommand(const QString &program, const QStringList &args, bool ignoreFailure = false);
    void runNextCommand();
    void setError(const QString &error);

    QString m_systemdDir;
    QString m_systemctl;
    QString m_notifySend;
    QString m_errorMessage;
    QProcess m_process;
    QList<CommandStep> m_queue;
    bool m_running = false;
};
