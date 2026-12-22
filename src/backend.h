#pragma once

#include "customquotes.h"
#include "journalstore.h"
#include "liturgical.h"
#include "pomyanik.h"
#include "reminders.h"

#include <QByteArray>
#include <QDate>
#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class Backend : public QObject {
    Q_OBJECT

    Q_PROPERTY(QDate currentDate READ currentDate NOTIFY entryChanged)
    Q_PROPERTY(QString currentDateIso READ currentDateIso NOTIFY entryChanged)
    Q_PROPERTY(QDate todayDate READ todayDate NOTIFY todayChanged)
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

    Q_PROPERTY(QString calendarStyle READ calendarStyle WRITE setCalendarStyle NOTIFY liturgicalChanged)
    Q_PROPERTY(QString liturgicalSummary READ liturgicalSummary NOTIFY liturgicalChanged)
    Q_PROPERTY(QString liturgicalFeast READ liturgicalFeast NOTIFY liturgicalChanged)
    Q_PROPERTY(QString liturgicalSeason READ liturgicalSeason NOTIFY liturgicalChanged)
    Q_PROPERTY(QString liturgicalFasting READ liturgicalFasting NOTIFY liturgicalChanged)
    Q_PROPERTY(bool isLiturgicalFast READ isLiturgicalFast NOTIFY liturgicalChanged)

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
    Q_PROPERTY(bool externalConflict READ externalConflict NOTIFY externalConflictChanged)

    Q_PROPERTY(QVariantList entries READ entries NOTIFY historyChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY historyChanged)
    Q_PROPERTY(QString historyFilter READ historyFilter WRITE setHistoryFilter NOTIFY historyChanged)
    Q_PROPERTY(QString stateFilter READ stateFilter WRITE setStateFilter NOTIFY historyChanged)
    Q_PROPERTY(bool miniCalendarExpanded READ miniCalendarExpanded WRITE setMiniCalendarExpanded NOTIFY settingsChanged)
    Q_PROPERTY(int streakDays READ streakDays NOTIFY historyChanged)
    Q_PROPERTY(int longestStreakDays READ longestStreakDays NOTIFY historyChanged)
    Q_PROPERTY(int totalEntries READ totalEntries NOTIFY historyChanged)
    Q_PROPERTY(QString storagePath READ storagePath CONSTANT)

    // Intercessions (formerly Pomyanik)
    Q_PROPERTY(QVariantList livingList READ livingList NOTIFY pomyanikChanged)
    Q_PROPERTY(QVariantList inNeedList READ inNeedList NOTIFY pomyanikChanged)
    Q_PROPERTY(QVariantList departedList READ departedList NOTIFY pomyanikChanged)
    Q_PROPERTY(int totalCommemorations READ totalCommemorations NOTIFY pomyanikChanged)

    // Custom Prompts, Sayings & Opt-In Reminders
    Q_PROPERTY(QVariantMap customPrompts READ customPrompts NOTIFY settingsChanged)
    Q_PROPERTY(bool hasCustomPrompts READ hasCustomPrompts NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList customQuotes READ customQuotes NOTIFY customQuotesChanged)
    Q_PROPERTY(bool morningReminderEnabled READ morningReminderEnabled NOTIFY remindersChanged)
    Q_PROPERTY(QString morningReminderTime READ morningReminderTime NOTIFY remindersChanged)
    Q_PROPERTY(bool eveningReminderEnabled READ eveningReminderEnabled NOTIFY remindersChanged)
    Q_PROPERTY(QString eveningReminderTime READ eveningReminderTime NOTIFY remindersChanged)
    Q_PROPERTY(QString reminderError READ reminderError NOTIFY remindersChanged)

    // Confession Preparation
    Q_PROPERTY(QString lastConfessionDate READ lastConfessionDate NOTIFY confessionChanged)
    Q_PROPERTY(QString confessionRange READ confessionRange WRITE setConfessionRange NOTIFY confessionChanged)
    Q_PROPERTY(bool includeMorningWatchfulness READ includeMorningWatchfulness WRITE setIncludeMorningWatchfulness NOTIFY confessionChanged)
    Q_PROPERTY(QString confessionNotes READ confessionNotes WRITE setConfessionNotes NOTIFY confessionNotesChanged)
    Q_PROPERTY(QVariantList confessionItems READ confessionItems NOTIFY confessionChanged)
    Q_PROPERTY(QVariantList confessionStateCounts READ confessionStateCounts NOTIFY confessionChanged)

    // Looking Back Patterns
    Q_PROPERTY(QString patternsRange READ patternsRange WRITE setPatternsRange NOTIFY patternsChanged)
    Q_PROPERTY(QVariantMap patternsData READ patternsData NOTIFY patternsChanged)

public:
    explicit Backend(const QString &storageDirectory = JournalStore::defaultDirectory(),
                     const QDate &today = QDate(),
                     QObject *parent = nullptr);

    QDate currentDate() const { return m_entry.date; }
    QString currentDateIso() const { return m_entry.date.toString(Qt::ISODate); }
    QDate todayDate() const { return m_today; }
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

    QString calendarStyle() const { return Liturgical::calendarStyleKey(m_calendarStyle); }
    QString liturgicalSummary() const { return m_liturgical.summaryLine(); }
    QString liturgicalFeast() const { return m_liturgical.feastName; }
    QString liturgicalSeason() const { return m_liturgical.seasonName; }
    QString liturgicalFasting() const { return m_liturgical.fastingLabel; }
    bool isLiturgicalFast() const { return m_liturgical.isFastDay; }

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
    bool externalConflict() const { return m_externalConflict; }

    QVariantList entries() const;
    QString searchQuery() const { return m_searchQuery; }
    QString historyFilter() const { return m_historyFilter; }
    QString stateFilter() const { return m_stateFilter; }
    bool miniCalendarExpanded() const { return m_miniCalendarExpanded; }
    int streakDays() const { return m_streakDays; }
    int longestStreakDays() const { return m_longestStreakDays; }
    int totalEntries() const { return m_allEntries.size(); }
    QString storagePath() const { return m_store.directory(); }

    QVariantList livingList() const;
    QVariantList inNeedList() const;
    QVariantList departedList() const;
    int totalCommemorations() const { return m_pomyanik.totalCount(); }

    QVariantMap customPrompts() const { return m_customPrompts; }
    bool hasCustomPrompts() const;
    QVariantList customQuotes() const;
    bool morningReminderEnabled() const { return m_morningReminderEnabled; }
    QString morningReminderTime() const { return m_morningReminderTime; }
    bool eveningReminderEnabled() const { return m_eveningReminderEnabled; }
    QString eveningReminderTime() const { return m_eveningReminderTime; }
    QString reminderError() const { return m_reminders.errorMessage(); }

    QString lastConfessionDate() const { return m_lastConfessionDate.isValid() ? m_lastConfessionDate.toString(Qt::ISODate) : QString(); }
    QString confessionRange() const { return m_confessionRange; }
    bool includeMorningWatchfulness() const { return m_includeMorningWatchfulness; }
    QString confessionNotes() const { return m_confessionNotes; }
    QVariantList confessionItems() const;
    QVariantList confessionStateCounts() const;

    QString patternsRange() const { return m_patternsRange; }
    QVariantMap patternsData() const;

    Q_INVOKABLE void selectDate(const QString &isoDate);
    Q_INVOKABLE void previousDay();
    Q_INVOKABLE void nextDay();
    Q_INVOKABLE void goToToday();
    Q_INVOKABLE void refreshToday(const QDate &now = QDate::currentDate());

    Q_INVOKABLE void setCalendarStyle(const QString &styleKey);
    Q_INVOKABLE void toggleCalendarStyle();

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
    Q_INVOKABLE void setStateFilter(const QString &stateKey);
    Q_INVOKABLE void setMiniCalendarExpanded(bool expanded);

    Q_INVOKABLE bool saveNow();
    Q_INVOKABLE void reloadFromDisk();
    Q_INVOKABLE void dismissExternalConflict();

    // Mini calendar helpers
    Q_INVOKABLE QStringList calendarWeekdayHeaders() const;
    Q_INVOKABLE QVariantList calendarMonthDays(int year, int month) const;
    Q_INVOKABLE QString formatMonthYear(int year, int month) const;

    // Intercessions actions
    Q_INVOKABLE void addCommemoration(const QString &category, const QString &name, const QString &note = {});
    Q_INVOKABLE void removeCommemoration(const QString &category, int index);
    Q_INVOKABLE void moveCommemoration(const QString &fromCategory, int index, const QString &toCategory);

    // Custom Prompts, Sayings & Reminders actions
    Q_INVOKABLE void setCustomPrompt(const QString &key, const QString &text);
    Q_INVOKABLE void resetCustomPrompts();
    Q_INVOKABLE void addCustomQuote(const QString &text, const QString &author, const QString &source = {});
    Q_INVOKABLE void removeCustomQuote(int index);
    Q_INVOKABLE bool setReminders(bool morningEnabled, const QString &morningTime,
                                  bool eveningEnabled, const QString &eveningTime);
    Q_INVOKABLE void testReminder(const QString &period);

    // Confession Prep actions
    Q_INVOKABLE void setConfessionRange(const QString &range);
    Q_INVOKABLE void setIncludeMorningWatchfulness(bool include);
    Q_INVOKABLE void setConfessionNotes(const QString &notes);
    Q_INVOKABLE QString formatConfessionSummary() const;
    Q_INVOKABLE bool copyConfessionSummary() const;
    Q_INVOKABLE void markConfessedToday(bool clearNotes = true);

    // Patterns actions
    Q_INVOKABLE void setPatternsRange(const QString &range);

    Q_INVOKABLE QString formatLongDate(const QDate &date) const;
    Q_INVOKABLE QString formatShortDate(const QDate &date) const;

signals:
    void entryChanged();
    void entryReloaded();
    void todayChanged();
    void liturgicalChanged();
    void saveStatusChanged();
    void externalConflictChanged();
    void historyChanged();
    void settingsChanged();
    void pomyanikChanged();
    void customQuotesChanged();
    void remindersChanged();
    void confessionChanged();
    void confessionNotesChanged();
    void patternsChanged();

private:
    void loadDate(const QDate &date);
    void scheduleSave();
    void updateHistoryCache();
    void setSaveState(const QString &status, const QString &error = {});
    void updateLiturgical();

    QString settingsFilePath() const;
    QString confessionNotesFilePath() const;
    void loadSettings();
    void saveSettings() const;
    void loadConfessionNotes();
    bool saveConfessionNotesNow();

    void setupFileWatchers();
    void handleExternalFileChange();
    QByteArray currentFileBytesOnDisk(const QDate &date) const;
    QDate confessionWindowStart() const;
    QVector<CommemorationEntry> *pomyanikListFor(const QString &category);

    JournalStore m_store;
    PomyanikStore m_pomyanikStore;
    CustomQuoteStore m_customQuoteStore;
    ReminderManager m_reminders;
    QDate m_today;
    bool m_fixedToday = false;
    CalendarStyle m_calendarStyle = CalendarStyle::RevisedJulian;
    LiturgicalDay m_liturgical;
    JournalEntry m_entry;
    QVector<JournalEntry> m_allEntries;
    PomyanikData m_pomyanik;
    QVector<PatristicQuote> m_customQuotes;
    QVariantMap m_customPrompts;

    bool m_morningReminderEnabled = false;
    QString m_morningReminderTime = QStringLiteral("07:30");
    bool m_eveningReminderEnabled = false;
    QString m_eveningReminderTime = QStringLiteral("21:00");

    QString m_searchQuery;
    QString m_historyFilter = QStringLiteral("all");
    QString m_stateFilter;
    bool m_miniCalendarExpanded = true;

    QDate m_lastConfessionDate;
    QString m_confessionRange = QStringLiteral("since_last");
    bool m_includeMorningWatchfulness = false;
    QString m_confessionNotes;
    QTimer m_confessionNotesTimer;

    QString m_patternsRange = QStringLiteral("30d");

    int m_streakDays = 0;
    int m_longestStreakDays = 0;
    bool m_dirty = false;
    bool m_externalConflict = false;
    QByteArray m_lastKnownDiskBytes;
    QString m_saveStatus;
    QString m_errorMessage;
    QTimer m_saveTimer;
    QTimer m_clockTimer;
    QFileSystemWatcher m_watcher;
    QTimer m_watchDebounce;
};
