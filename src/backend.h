#pragma once

#include "backups.h"
#include "booksaver.h"
#include "churchday.h"
#include "churchyear.h"
#include "customquotes.h"
#include "intercessions.h"
#include "journalbook.h"
#include "journalstore.h"
#include "liturgical.h"
#include "notesfile.h"
#include "patristics.h"
#include "reminders.h"
#include "sayings.h"
#include "settingsfile.h"
#include "textfile.h"
#include "thoughts.h"

#include <QDate>
#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QMap>
#include <QObject>
#include <QSpan>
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
    // The page the saying stands on. Empty for one the user added, or one
    // saved with its day by an older version.
    Q_PROPERTY(QString quoteLink READ quoteLink NOTIFY entryChanged)

    // The icon's words are in the desktop's language: read
    // translator.language beside them.
    Q_PROPERTY(QString iconKey READ iconKey NOTIFY entryChanged)
    Q_PROPERTY(QString iconPath READ iconPath NOTIFY entryChanged)
    Q_PROPERTY(QString iconTitle READ iconTitle NOTIFY entryChanged)
    Q_PROPERTY(QString iconProvenance READ iconProvenance NOTIFY entryChanged)

    Q_PROPERTY(QString calendarStyle READ calendarStyle WRITE setCalendarStyle NOTIFY liturgicalChanged)
    Q_PROPERTY(QString archdiocese READ archdiocese WRITE setArchdiocese NOTIFY liturgicalChanged)
    // The day's feast or season with its fast, and what that fast allows and
    // why. In the desktop's language: read translator.language beside them.
    Q_PROPERTY(QString liturgicalSummary READ liturgicalSummary NOTIFY liturgicalChanged)
    Q_PROPERTY(QString fastNote READ fastNote NOTIFY liturgicalChanged)
    // The passages read that day, by name, and the page that has them in full.
    Q_PROPERTY(QString appointedReadings READ appointedReadings NOTIFY liturgicalChanged)
    // Which of the Fathers is read on a day of the fast. Empty on any other.
    Q_PROPERTY(QString fastReadingFrom READ fastReadingFrom NOTIFY liturgicalChanged)
    // Whom the user prays for on it: "Name day: Nicholas and Anna".
    Q_PROPERTY(QString remembered READ remembered NOTIFY rememberedChanged)
    Q_PROPERTY(ChurchDay *churchDay READ churchDay CONSTANT)
    Q_PROPERTY(JournalBook *book READ book CONSTANT)
    Q_PROPERTY(BookSaver *bookSaver READ bookSaver CONSTANT)

    // The chips a day is marked with, each { key, label }, and a thought with
    // the words and the reference it is described by.
    Q_PROPERTY(QVariantList heartStates READ heartStates CONSTANT)
    Q_PROPERTY(QVariantList eightThoughts READ eightThoughts CONSTANT)

    Q_PROPERTY(QStringList morningStates READ morningStates NOTIFY entryChanged)
    Q_PROPERTY(QStringList eveningStates READ eveningStates NOTIFY entryChanged)
    Q_PROPERTY(QStringList morningThoughts READ morningThoughts NOTIFY entryChanged)
    Q_PROPERTY(QStringList eveningThoughts READ eveningThoughts NOTIFY entryChanged)

    Q_PROPERTY(QString morningGratitude READ morningGratitude WRITE setMorningGratitude NOTIFY entryChanged)
    Q_PROPERTY(QString morningWatchfulness READ morningWatchfulness WRITE setMorningWatchfulness NOTIFY entryChanged)
    Q_PROPERTY(QString morningIntention READ morningIntention WRITE setMorningIntention NOTIFY entryChanged)

    Q_PROPERTY(QString eveningThanksgiving READ eveningThanksgiving WRITE setEveningThanksgiving NOTIFY entryChanged)
    Q_PROPERTY(QString eveningExamination READ eveningExamination WRITE setEveningExamination NOTIFY entryChanged)
    Q_PROPERTY(QString eveningEntrusting READ eveningEntrusting WRITE setEveningEntrusting NOTIFY entryChanged)

    Q_PROPERTY(QString throughTheFast READ throughTheFast WRITE setThroughTheFast NOTIFY entryChanged)
    // The same of the day that The Day shows, whichever one the journal is open on.
    Q_PROPERTY(QString fastWriting READ fastWriting NOTIFY fastWritingChanged)

    Q_PROPERTY(QString reflectionPrompt READ reflectionPrompt NOTIFY entryChanged)
    Q_PROPERTY(QString reflectionBody READ reflectionBody WRITE setReflectionBody NOTIFY entryChanged)

    Q_PROPERTY(bool hasMorning READ hasMorning NOTIFY entryChanged)
    Q_PROPERTY(bool hasEvening READ hasEvening NOTIFY entryChanged)
    Q_PROPERTY(bool hasReflection READ hasReflection NOTIFY entryChanged)
    Q_PROPERTY(int wordCount READ wordCount NOTIFY entryChanged)

    Q_PROPERTY(QString saveStatus READ saveStatus NOTIFY saveStatusChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY saveStatusChanged)
    Q_PROPERTY(bool externalConflict READ externalConflict NOTIFY externalConflictChanged)
    // Why the open day's file can't be read. The page takes no writing then.
    Q_PROPERTY(QString fileProblem READ fileProblem NOTIFY entryChanged)
    // What stands in the day's file outside the app's own headings.
    Q_PROPERTY(QString otherText READ otherText NOTIFY entryChanged)
    // Files beside the days that couldn't be read or saved, in words.
    Q_PROPERTY(QString notice READ notice NOTIFY noticeChanged)
    // Another day that has two versions and waits for the user to choose.
    Q_PROPERTY(QDate waitingDay READ waitingDay NOTIFY noticeChanged)
    Q_PROPERTY(Backups *backups READ backups CONSTANT)

    Q_PROPERTY(QVariantList entries READ entries NOTIFY historyChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY historyChanged)
    Q_PROPERTY(QString historyFilter READ historyFilter WRITE setHistoryFilter NOTIFY historyChanged)
    Q_PROPERTY(QString stateFilter READ stateFilter WRITE setStateFilter NOTIFY historyChanged)
    Q_PROPERTY(bool miniCalendarExpanded READ miniCalendarExpanded WRITE setMiniCalendarExpanded NOTIFY settingsChanged)
    // Whether the user has seen which calendar and fasts are shown, and kept or
    // changed them.
    Q_PROPERTY(bool practiceConfirmed READ practiceConfirmed NOTIFY settingsChanged)
    Q_PROPERTY(bool showStreaks READ showStreaks WRITE setShowStreaks NOTIFY settingsChanged)
    Q_PROPERTY(int streakDays READ streakDays NOTIFY historyChanged)
    Q_PROPERTY(int longestStreakDays READ longestStreakDays NOTIFY historyChanged)
    Q_PROPERTY(int totalEntries READ totalEntries NOTIFY historyChanged)
    Q_PROPERTY(QString storagePath READ storagePath CONSTANT)

    Q_PROPERTY(Intercessions *intercessions READ intercessions CONSTANT)

    // Custom Prompts, Sayings & Opt-In Reminders
    Q_PROPERTY(QVariantMap customPrompts READ customPrompts NOTIFY settingsChanged)
    Q_PROPERTY(bool hasCustomPrompts READ hasCustomPrompts NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList customQuotes READ customQuotes NOTIFY customQuotesChanged)
    // The saying last removed, with its `text` and the `index` it had, while it
    // can still be put back. Empty when there is none.
    Q_PROPERTY(QVariantMap removedQuote READ removedQuote NOTIFY removedQuoteChanged)
    Q_PROPERTY(bool morningReminderEnabled READ morningReminderEnabled NOTIFY remindersChanged)
    Q_PROPERTY(QString morningReminderTime READ morningReminderTime NOTIFY remindersChanged)
    Q_PROPERTY(bool eveningReminderEnabled READ eveningReminderEnabled NOTIFY remindersChanged)
    Q_PROPERTY(QString eveningReminderTime READ eveningReminderTime NOTIFY remindersChanged)
    Q_PROPERTY(QString reminderError READ reminderError NOTIFY remindersChanged)

    // Where the sayings, the readings for the fasts, the words on the thoughts and
    // the icons come from.
    Q_PROPERTY(QVariantList quotedBooks READ quotedBooks CONSTANT)
    Q_PROPERTY(QVariantMap thoughtsBook READ thoughtsBook CONSTANT)
    Q_PROPERTY(QVariantList iconSources READ iconSources CONSTANT)

    // Confession Preparation
    Q_PROPERTY(QString lastConfessionDate READ lastConfessionDate NOTIFY confessionChanged)
    Q_PROPERTY(QString confessionRange READ confessionRange WRITE setConfessionRange NOTIFY confessionChanged)
    Q_PROPERTY(bool includeMorningWatchfulness READ includeMorningWatchfulness WRITE setIncludeMorningWatchfulness NOTIFY confessionChanged)
    Q_PROPERTY(QString confessionNotes READ confessionNotes WRITE setConfessionNotes NOTIFY confessionNotesChanged)
    Q_PROPERTY(bool confessionNotesLocked READ confessionNotesLocked NOTIFY confessionNotesChanged)
    Q_PROPERTY(QVariantList confessionItems READ confessionItems NOTIFY confessionChanged)
    Q_PROPERTY(QVariantList confessionStateCounts READ confessionStateCounts NOTIFY confessionChanged)
    Q_PROPERTY(QVariantList confessionThoughtCounts READ confessionThoughtCounts NOTIFY confessionChanged)

    // Looking Back Patterns
    Q_PROPERTY(QString patternsRange READ patternsRange WRITE setPatternsRange NOTIFY patternsChanged)
    Q_PROPERTY(QVariantMap patternsData READ patternsData NOTIFY patternsChanged)
    Q_PROPERTY(QVariantList memories READ memories NOTIFY patternsChanged)
    // { marked, rhythms }: whether any thought was marked in the range, and the
    // { name, words } of each that has come often enough to say when.
    Q_PROPERTY(QVariantMap thoughtPatterns READ thoughtPatterns NOTIFY patternsChanged)
    Q_PROPERTY(QVariantMap thoughtsSaying READ thoughtsSaying CONSTANT)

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
    QString quoteLink() const { return Sayings::linkFor(m_entry.quoteId, m_entry.quoteText); }

    QString iconKey() const { return m_entry.iconKey; }
    QString iconPath() const;
    QString iconTitle() const;
    QString iconProvenance() const;

    QString calendarStyle() const { return Liturgical::calendarStyleKey(m_calendarStyle); }
    QString archdiocese() const { return ChurchYear::archdioceseKey(m_archdiocese); }
    QString liturgicalSummary() const { return summaryOf(m_liturgical); }
    QString fastNote() const;
    QString appointedReadings() const { return ChurchDay::readingsInShort(m_liturgical, m_calendarStyle, m_archdiocese); }
    QString fastReadingFrom() const;
    QString remembered() const { return m_intercessions.rememberedOn(m_liturgical).lines.join(QStringLiteral("  ·  ")); }
    ChurchDay *churchDay() { return &m_churchDay; }
    Intercessions *intercessions() { return &m_intercessions; }
    JournalBook *book() { return &m_book; }
    BookSaver *bookSaver() { return &m_bookSaver; }

    QVariantList heartStates() const;
    QVariantList eightThoughts() const;
    QStringList morningStates() const { return m_entry.morningStates; }
    QStringList eveningStates() const { return m_entry.eveningStates; }
    QStringList morningThoughts() const { return m_entry.morningThoughts; }
    QStringList eveningThoughts() const { return m_entry.eveningThoughts; }

    QString morningGratitude() const { return m_entry.morningGratitude; }
    QString morningWatchfulness() const { return m_entry.morningWatchfulness; }
    QString morningIntention() const { return m_entry.morningIntention; }
    QString eveningThanksgiving() const { return m_entry.eveningThanksgiving; }
    QString eveningExamination() const { return m_entry.eveningExamination; }
    QString eveningEntrusting() const { return m_entry.eveningEntrusting; }
    QString throughTheFast() const { return m_entry.throughTheFast; }
    QString fastWriting() const;
    QString reflectionPrompt() const { return Patristics::inWords(m_entry.reflectionPrompt); }
    QString reflectionBody() const { return m_entry.reflectionBody; }

    bool hasMorning() const { return m_entry.hasMorning(); }
    bool hasEvening() const { return m_entry.hasEvening(); }
    bool hasReflection() const { return m_entry.hasReflection(); }
    int wordCount() const { return m_entry.wordCount(); }

    QString saveStatus() const { return m_saveStatus; }
    QString errorMessage() const { return m_errorMessage; }
    bool externalConflict() const { return m_externalConflict; }
    QString fileProblem() const { return m_entry.fileProblem; }
    QString otherText() const { return m_entry.otherText(); }
    QString notice() const;
    QDate waitingDay() const;
    Backups *backups() { return &m_backups; }

    QVariantList entries() const;
    QString searchQuery() const { return m_searchQuery; }
    QString historyFilter() const { return m_historyFilter; }
    QString stateFilter() const { return m_stateFilter; }
    bool miniCalendarExpanded() const { return m_miniCalendarExpanded; }
    bool practiceConfirmed() const { return m_practiceConfirmed; }
    bool showStreaks() const { return m_showStreaks; }
    int streakDays() const { return m_streakDays; }
    int longestStreakDays() const { return m_longestStreakDays; }
    int totalEntries() const { return m_allEntries.size(); }
    QString storagePath() const { return m_store.directory(); }

    QVariantMap customPrompts() const { return m_customPrompts; }
    bool hasCustomPrompts() const;
    QVariantList customQuotes() const;
    QVariantMap removedQuote() const;
    bool morningReminderEnabled() const { return m_morningReminderEnabled; }
    QString morningReminderTime() const { return m_morningReminderTime; }
    bool eveningReminderEnabled() const { return m_eveningReminderEnabled; }
    QString eveningReminderTime() const { return m_eveningReminderTime; }
    QString reminderError() const { return m_reminders.errorMessage(); }

    QVariantList quotedBooks() const;
    QVariantMap thoughtsBook() const;
    QVariantList iconSources() const;

    QString lastConfessionDate() const { return m_lastConfessionDate.isValid() ? m_lastConfessionDate.toString(Qt::ISODate) : QString(); }
    QString confessionRange() const { return m_confessionRange; }
    bool includeMorningWatchfulness() const { return m_includeMorningWatchfulness; }
    QString confessionNotes() const { return m_notes.text(); }
    bool confessionNotesLocked() const { return !m_notes.problem().isEmpty(); }
    QVariantList confessionItems() const;
    QVariantList confessionStateCounts() const;
    QVariantList confessionThoughtCounts() const;

    QString patternsRange() const { return m_patternsRange; }
    QVariantMap patternsData() const;
    QVariantList memories() const;
    QVariantMap thoughtPatterns() const;
    QVariantMap thoughtsSaying() const;

    Q_INVOKABLE void selectDate(const QString &isoDate);
    Q_INVOKABLE void previousDay();
    Q_INVOKABLE void nextDay();
    Q_INVOKABLE void goToToday();
    Q_INVOKABLE void refreshToday(const QDate &now = QDate::currentDate());

    Q_INVOKABLE void setCalendarStyle(const QString &styleKey);
    Q_INVOKABLE void toggleCalendarStyle();
    Q_INVOKABLE void setArchdiocese(const QString &key);
    Q_INVOKABLE void confirmPractice();
    Q_INVOKABLE void setShowStreaks(bool show);

    Q_INVOKABLE void cycleQuote();
    Q_INVOKABLE void cycleIcon();
    Q_INVOKABLE void cycleReflectionPrompt();

    Q_INVOKABLE void toggleMorningState(const QString &stateKey);
    Q_INVOKABLE void toggleEveningState(const QString &stateKey);
    Q_INVOKABLE void toggleMorningThought(const QString &key);
    Q_INVOKABLE void toggleEveningThought(const QString &key);

    Q_INVOKABLE void setMorningGratitude(const QString &text);
    Q_INVOKABLE void setMorningWatchfulness(const QString &text);
    Q_INVOKABLE void setMorningIntention(const QString &text);
    Q_INVOKABLE void setEveningThanksgiving(const QString &text);
    Q_INVOKABLE void setEveningExamination(const QString &text);
    Q_INVOKABLE void setEveningEntrusting(const QString &text);
    Q_INVOKABLE void setThroughTheFast(const QString &text);
    // Writes on the day that The Day shows, and opens it for that. False when the
    // words couldn't be kept there, or when what stands there is no longer what
    // was shown: fastWriting then has what does.
    Q_INVOKABLE bool writeThroughTheFast(const QString &text);
    Q_INVOKABLE void setReflectionBody(const QString &text);

    Q_INVOKABLE void setSearchQuery(const QString &query);
    Q_INVOKABLE void setHistoryFilter(const QString &filter);
    Q_INVOKABLE void setStateFilter(const QString &stateKey);
    Q_INVOKABLE void setMiniCalendarExpanded(bool expanded);

    // Saves what is unsaved. False when it couldn't, or when the file changed
    // on disk in the meantime and the user has yet to choose.
    Q_INVOKABLE bool saveNow();
    // Makes it safe to leave: everything is saved, or set aside while the
    // user has yet to choose. False when neither worked.
    Q_INVOKABLE bool settle();
    // The two answers to a file that changed on disk. The version not chosen
    // is kept in backups/replaced.
    Q_INVOKABLE void reloadFromDisk();
    Q_INVOKABLE void dismissExternalConflict();
    Q_INVOKABLE void openWaitingDay();
    Q_INVOKABLE bool copyWriting() const;
    Q_INVOKABLE void dismissNotice();

    // Saves after a pause in the typing, and at the latest this long after the
    // first unsaved word, for someone who never pauses.
    void setSavePace(int pauseMs, int atMostMs);

    // Weekly copies from now on. Not for a folder that was opened only to
    // look at one of its files, which shouldn't gain a folder of copies.
    void startBackups();
    Q_INVOKABLE void backUpNow();
    Q_INVOKABLE void restoreBackup(const QString &name);

    // Mini calendar helpers
    Q_INVOKABLE QStringList calendarWeekdayHeaders() const;
    Q_INVOKABLE QVariantList calendarMonthDays(int year, int month) const;
    Q_INVOKABLE QString formatMonthYear(int year, int month) const;

    // Custom Prompts, Sayings & Reminders actions
    Q_INVOKABLE void setCustomPrompt(const QString &key, const QString &text);
    Q_INVOKABLE void resetCustomPrompts();
    Q_INVOKABLE void addCustomQuote(const QString &text, const QString &author, const QString &source = {});
    Q_INVOKABLE void removeCustomQuote(int index);
    // Puts back the saying last removed, then the one before it, and so on.
    Q_INVOKABLE void restoreCustomQuote();
    Q_INVOKABLE void forgetRemovedQuotes();
    Q_INVOKABLE bool setReminders(bool morningEnabled, const QString &morningTime,
                                  bool eveningEnabled, const QString &eveningTime);
    Q_INVOKABLE void testReminder(const QString &period);

    // Confession Prep actions
    Q_INVOKABLE void setConfessionRange(const QString &range);
    Q_INVOKABLE void setIncludeMorningWatchfulness(bool include);
    Q_INVOKABLE void setConfessionNotes(const QString &notes);
    Q_INVOKABLE QString formatConfessionSummary(bool includeNotes = false, bool includeDays = false) const;
    Q_INVOKABLE bool copyConfessionSummary(bool includeNotes = false, bool includeDays = false) const;
    // The notes are in no backup, so they are erased only when that is asked.
    Q_INVOKABLE void markConfessedToday(bool clearNotes = false);

    // Patterns actions
    Q_INVOKABLE void setPatternsRange(const QString &range);

    Q_INVOKABLE QString formatLongDate(const QDate &date) const;
    Q_INVOKABLE QString formatShortDate(const QDate &date, bool withYear = false) const;

signals:
    void entryChanged();
    void entryReloaded();
    void fastWritingChanged();
    void noticeChanged();
    void todayChanged();
    void liturgicalChanged();
    void rememberedChanged();
    void saveStatusChanged();
    void externalConflictChanged();
    void historyChanged();
    void settingsChanged();
    void customQuotesChanged();
    void removedQuoteChanged();
    void remindersChanged();
    void confessionChanged();
    void confessionNotesChanged();
    void patternsChanged();

private:
    void loadDate(const QDate &date);
    bool leaveDay();
    void setAnswer(QString JournalEntry::*answer, const QString &text);
    void toggleChip(QStringList JournalEntry::*marked, const QStringList &chips, const QString &key);

    bool unsaved() const;
    void scheduleSave();
    bool writeEntry();
    void setSaveState(const QString &status, const QString &error = {});
    void setExternalConflict(bool conflict);

    // The writing of a day whose file changed on disk, until the user chooses.
    QString setAsidePath(const QDate &date) const;
    bool setAside();
    bool resumeSetAside();
    void forgetSetAside();
    void findWaitingDays();

    void watchFiles();
    void readChanges();
    void refreshEntries();
    void applyChanges(const JournalChanges &changes);
    void replaceEntry(const JournalEntry &entry);
    void historyHasChanged();
    void updateLiturgical();
    QString summaryOf(const LiturgicalDay &day) const;

    QString metadataPath(const QString &fileName) const;
    void loadSettings();
    void saveSettings();
    void loadSayings();
    void refreshConfessionNotes();
    bool saveConfessionNotes();
    void report(const QString &path, bool saving, const QString &why);
    void reportFailure(const QString &path, const QString &why);

    // The written days from this one to today, the latest first. From the very
    // first when there is no date.
    QSpan<const JournalEntry> daysSince(const QDate &start) const;
    QDate confessionWindowStart() const;
    QDate patternsWindowStart() const;

    JournalStore m_store;
    CustomQuoteStore m_customQuoteStore;
    SettingsFile m_settings;
    NotesFile m_notes;
    Backups m_backups;
    bool m_backsUp = false;
    ReminderManager m_reminders;
    QDate m_today;
    bool m_fixedToday = false;
    CalendarStyle m_calendarStyle = CalendarStyle::RevisedJulian;
    Archdiocese m_archdiocese = Archdiocese::Antiochian;
    LiturgicalDay m_liturgical;
    Intercessions m_intercessions;
    ChurchDay m_churchDay;
    JournalBook m_book;
    BookSaver m_bookSaver{m_book};
    JournalEntry m_entry;
    QVector<JournalEntry> m_allEntries;
    JournalStamps m_stamps;
    int m_entriesVersion = 0; // counts our own changes to m_allEntries
    bool m_refreshing = false;
    bool m_refreshAgain = false;
    QVector<PatristicQuote> m_customQuotes;
    struct RemovedQuote {
        QString text;
        int index = 0;
        CustomQuoteStore::Removed from;
    };
    QVector<RemovedQuote> m_removedQuotes; // the last one last
    QVariantMap m_customPrompts;

    bool m_morningReminderEnabled = false;
    QString m_morningReminderTime = QStringLiteral("07:30");
    bool m_eveningReminderEnabled = false;
    QString m_eveningReminderTime = QStringLiteral("21:00");

    QString m_searchQuery;
    QString m_historyFilter = QStringLiteral("all");
    QString m_stateFilter;
    bool m_miniCalendarExpanded = true;
    bool m_practiceConfirmed = false;
    bool m_showStreaks = false;

    QDate m_lastConfessionDate;
    QString m_confessionRange = QStringLiteral("since_last");
    bool m_includeMorningWatchfulness = false;
    QTimer m_confessionNotesTimer;

    QString m_patternsRange = QStringLiteral("30d");

    int m_streakDays = 0;
    int m_longestStreakDays = 0;
    TextFile m_onDisk;     // the open day's file as last read or saved
    QString m_savedEntry;  // the entry in it, to tell what is unsaved
    bool m_dirty = false;
    bool m_externalConflict = false;
    QList<QDate> m_waitingDays;
    QElapsedTimer m_unsavedSince;
    int m_saveAtMost = 5000;
    struct Problem {
        bool saving = false;
        QString why;
        bool dismissed = false;
    };
    QMap<QString, Problem> m_problems; // by path
    QString m_saveStatus;
    QString m_errorMessage;
    QTimer m_saveTimer;
    QTimer m_clockTimer;
    QFileSystemWatcher m_watcher;
    QTimer m_watchDebounce;
};
