#pragma once

#include "journalstore.h"

#include <QDate>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

class Backend : public QObject {
    Q_OBJECT

    Q_PROPERTY(QDate currentDate READ currentDate NOTIFY entryChanged)
    Q_PROPERTY(QString currentDateIso READ currentDateIso NOTIFY entryChanged)
    Q_PROPERTY(bool isToday READ isToday NOTIFY entryChanged)
    Q_PROPERTY(bool canGoNext READ canGoNext NOTIFY entryChanged)
    Q_PROPERTY(int defaultMode READ defaultMode CONSTANT)

    Q_PROPERTY(QString quoteText READ quoteText NOTIFY entryChanged)
    Q_PROPERTY(QString quoteAuthor READ quoteAuthor NOTIFY entryChanged)
    Q_PROPERTY(QString quoteSource READ quoteSource NOTIFY entryChanged)

    Q_PROPERTY(QString iconKey READ iconKey NOTIFY entryChanged)
    Q_PROPERTY(QString iconPath READ iconPath NOTIFY entryChanged)
    Q_PROPERTY(QString iconTitle READ iconTitle NOTIFY entryChanged)
    Q_PROPERTY(QString iconProvenance READ iconProvenance NOTIFY entryChanged)

    Q_PROPERTY(QStringList morningStates READ morningStates NOTIFY entryChanged)
    Q_PROPERTY(QStringList eveningStates READ eveningStates NOTIFY entryChanged)

    Q_PROPERTY(QString morningGratitude READ morningGratitude WRITE setMorningGratitude NOTIFY entryChanged)
    Q_PROPERTY(QString morningWatchfulness READ morningWatchfulness WRITE setMorningWatchfulness NOTIFY entryChanged)
    Q_PROPERTY(QString morningIntention READ morningIntention WRITE setMorningIntention NOTIFY entryChanged)

    Q_PROPERTY(QString eveningThanksgiving READ eveningThanksgiving WRITE setEveningThanksgiving NOTIFY entryChanged)
    Q_PROPERTY(QString eveningExamination READ eveningExamination WRITE setEveningExamination NOTIFY entryChanged)
    Q_PROPERTY(QString eveningEntrusting READ eveningEntrusting WRITE setEveningEntrusting NOTIFY entryChanged)

    Q_PROPERTY(QString reflectionPrompt READ reflectionPrompt NOTIFY entryChanged)
    Q_PROPERTY(QString reflectionBody READ reflectionBody WRITE setReflectionBody NOTIFY entryChanged)

    Q_PROPERTY(bool hasMorning READ hasMorning NOTIFY entryChanged)
    Q_PROPERTY(bool hasEvening READ hasEvening NOTIFY entryChanged)
    Q_PROPERTY(bool hasReflection READ hasReflection NOTIFY entryChanged)
    Q_PROPERTY(int wordCount READ wordCount NOTIFY entryChanged)

    Q_PROPERTY(QString saveStatus READ saveStatus NOTIFY saveStatusChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY saveStatusChanged)

    Q_PROPERTY(QVariantList entries READ entries NOTIFY historyChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY historyChanged)
    Q_PROPERTY(QString historyFilter READ historyFilter WRITE setHistoryFilter NOTIFY historyChanged)
    Q_PROPERTY(int streakDays READ streakDays NOTIFY historyChanged)
    Q_PROPERTY(int totalEntries READ totalEntries NOTIFY historyChanged)
    Q_PROPERTY(QString storagePath READ storagePath CONSTANT)

public:
    explicit Backend(const QString &storageDirectory = JournalStore::defaultDirectory(),
                     const QDate &today = QDate::currentDate(),
                     QObject *parent = nullptr);

    QDate currentDate() const { return m_entry.date; }
    QString currentDateIso() const { return m_entry.date.toString(Qt::ISODate); }
    bool isToday() const { return m_entry.date == m_today; }
    bool canGoNext() const { return m_entry.date < m_today; }
    int defaultMode() const;

    QString quoteText() const { return m_entry.quoteText; }
    QString quoteAuthor() const { return m_entry.quoteAuthor; }
    QString quoteSource() const { return m_entry.quoteSource; }

    QString iconKey() const { return m_entry.iconKey; }
    QString iconPath() const;
    QString iconTitle() const;
    QString iconProvenance() const;

    QStringList morningStates() const { return m_entry.morningStates; }
    QStringList eveningStates() const { return m_entry.eveningStates; }

    QString morningGratitude() const { return m_entry.morningGratitude; }
    QString morningWatchfulness() const { return m_entry.morningWatchfulness; }
    QString morningIntention() const { return m_entry.morningIntention; }
    QString eveningThanksgiving() const { return m_entry.eveningThanksgiving; }
    QString eveningExamination() const { return m_entry.eveningExamination; }
    QString eveningEntrusting() const { return m_entry.eveningEntrusting; }
    QString reflectionPrompt() const { return m_entry.reflectionPrompt; }
    QString reflectionBody() const { return m_entry.reflectionBody; }

    bool hasMorning() const { return m_entry.hasMorning(); }
    bool hasEvening() const { return m_entry.hasEvening(); }
    bool hasReflection() const { return m_entry.hasReflection(); }
    int wordCount() const { return m_entry.wordCount(); }

    QString saveStatus() const { return m_saveStatus; }
    QString errorMessage() const { return m_errorMessage; }

    QVariantList entries() const;
    QString searchQuery() const { return m_searchQuery; }
    QString historyFilter() const { return m_historyFilter; }
    int streakDays() const { return m_streakDays; }
    int totalEntries() const { return m_allEntries.size(); }
    QString storagePath() const { return m_store.directory(); }

    Q_INVOKABLE void selectDate(const QString &isoDate);
    Q_INVOKABLE void previousDay();
    Q_INVOKABLE void nextDay();
    Q_INVOKABLE void goToToday();

    Q_INVOKABLE void cycleQuote();
    Q_INVOKABLE void cycleIcon();
    Q_INVOKABLE void cycleReflectionPrompt();

    Q_INVOKABLE void toggleMorningState(const QString &stateKey);
    Q_INVOKABLE void toggleEveningState(const QString &stateKey);

    Q_INVOKABLE void setMorningGratitude(const QString &text);
    Q_INVOKABLE void setMorningWatchfulness(const QString &text);
    Q_INVOKABLE void setMorningIntention(const QString &text);
    Q_INVOKABLE void setEveningThanksgiving(const QString &text);
    Q_INVOKABLE void setEveningExamination(const QString &text);
    Q_INVOKABLE void setEveningEntrusting(const QString &text);
    Q_INVOKABLE void setReflectionBody(const QString &text);

    Q_INVOKABLE void setSearchQuery(const QString &query);
    Q_INVOKABLE void setHistoryFilter(const QString &filter);
    Q_INVOKABLE bool saveNow();

    Q_INVOKABLE QString formatLongDate(const QDate &date) const;
    Q_INVOKABLE QString formatShortDate(const QDate &date) const;

signals:
    void entryChanged();
    void entryReloaded();
    void saveStatusChanged();
    void historyChanged();

private:
    void loadDate(const QDate &date);
    void scheduleSave();
    void updateHistoryCache();
    void setSaveState(const QString &status, const QString &error = {});

    JournalStore m_store;
    QDate m_today;
    JournalEntry m_entry;
    QVector<JournalEntry> m_allEntries;
    QString m_searchQuery;
    QString m_historyFilter = QStringLiteral("all");
    int m_streakDays = 0;
    bool m_dirty = false;
    QString m_saveStatus;
    QString m_errorMessage;
    QTimer m_saveTimer;
};
