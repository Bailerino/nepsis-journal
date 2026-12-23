#include "backend.h"

#include "dates.h"
#include "memories.h"
#include "search.h"
#include "throughthefast.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QFuture>
#include <QHash>
#include <QJsonObject>
#include <QLocale>
#include <QPromise>
#include <QSet>
#include <QThreadPool>
#include <QTime>
#include <algorithm>

namespace {

bool isUnsettledState(const QString &s) {
    return s == QStringLiteral("distracted")
        || s == QStringLiteral("restless")
        || s == QStringLiteral("heavy");
}

bool sameSayings(const QVector<PatristicQuote> &a, const QVector<PatristicQuote> &b) {
    return std::equal(a.cbegin(), a.cend(), b.cbegin(), b.cend(), [](const PatristicQuote &x, const PatristicQuote &y) {
        return x.text == y.text && x.author == y.author && x.source == y.source;
    });
}

bool isPeacefulState(const QString &s) {
    return s == QStringLiteral("peaceful")
        || s == QStringLiteral("grateful")
        || s == QStringLiteral("watchful")
        || s == QStringLiteral("hopeful");
}

JournalStore opened(const QString &directory) {
    const JournalStore store(directory);
    store.bringBackMisplaced();
    return store;
}

} // namespace

Backend::Backend(const QString &storageDirectory, const QDate &today, QObject *parent)
    : QObject(parent)
    , m_store(opened(storageDirectory)) // before the files beside it are read
    , m_customQuoteStore(metadataPath(QStringLiteral("custom-quotes.md")))
    , m_settings(metadataPath(QStringLiteral("nepsis.json")))
    , m_notes(metadataPath(QStringLiteral("confession-prep.md")))
    , m_backups(m_store.metadataDirectory(), m_store.directory(), this)
    , m_reminders({}, {}, {}, this)
    , m_today(today.isValid() ? today : QDate::currentDate())
    , m_fixedToday(today.isValid())
    , m_intercessions(metadataPath(QStringLiteral("intercessions.md")), metadataPath(QStringLiteral("commemorations.md")), m_today, this)
    , m_churchDay(m_today, &m_intercessions, this)
    , m_book([this](const QDate &since) { return daysSince(since); }, this) {
    connect(&m_reminders, &ReminderManager::statusChanged, this, &Backend::remindersChanged);
    connect(&m_intercessions, &Intercessions::changed, this, &Backend::rememberedChanged);
    connect(this, &Backend::liturgicalChanged, this, &Backend::rememberedChanged);
    connect(&m_churchDay, &ChurchDay::changed, this, &Backend::fastWritingChanged);
    connect(this, &Backend::entryChanged, this, &Backend::fastWritingChanged);
    connect(this, &Backend::historyChanged, this, &Backend::fastWritingChanged);
    connect(&m_intercessions, &Intercessions::loaded, this, [this](const QString &problem) {
        report(m_intercessions.filePath(), false, problem);
        watchFiles();
    });
    connect(&m_intercessions, &Intercessions::failed, this, [this](const QString &problem) {
        reportFailure(m_intercessions.filePath(), problem);
    });

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(600);
    connect(&m_saveTimer, &QTimer::timeout, this, &Backend::saveNow);

    m_confessionNotesTimer.setSingleShot(true);
    m_confessionNotesTimer.setInterval(600);
    connect(&m_confessionNotesTimer, &QTimer::timeout, this, &Backend::saveConfessionNotes);

    m_watchDebounce.setSingleShot(true);
    m_watchDebounce.setInterval(250);
    connect(&m_watchDebounce, &QTimer::timeout, this, &Backend::readChanges);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_watchDebounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_watchDebounce.start(); });

    // Watching folders doesn't show every change: some editors write a file in
    // place. What was missed is found when the user comes back to the window.
    if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        connect(app, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state != Qt::ApplicationActive)
                return;
            if (m_saveStatus == QStringLiteral("error"))
                saveNow();
            m_watchDebounce.start();
        });
    }

    loadSettings();
    report(m_notes.path(), false, m_notes.problem());
    m_intercessions.load();
    loadSayings();
    applyChanges(m_store.changesSince({}, m_calendarStyle));
    findWaitingDays();
    loadDate(m_today);

    if (!m_fixedToday) {
        m_clockTimer.setInterval(30000);
        connect(&m_clockTimer, &QTimer::timeout, this, [this] { refreshToday(QDate::currentDate()); });
        m_clockTimer.start();
    }
}

int Backend::defaultMode() const {
    return QTime::currentTime().hour() >= 17 ? 1 : 0;
}

QString Backend::iconPath() const {
    return Patristics::iconByKey(m_entry.iconKey).resourcePath;
}

QString Backend::iconTitle() const {
    return Patristics::inWords(Patristics::iconByKey(m_entry.iconKey).title);
}

QString Backend::iconProvenance() const {
    return Patristics::inWords(Patristics::iconByKey(m_entry.iconKey).provenance);
}

QVariantList Backend::quotedBooks() const {
    // A book that only the fasts are read from comes after the others of its Father.
    QStringList keys = Sayings::books();
    for (const QString &key : ThroughTheFast::books()) {
        if (keys.contains(key))
            continue;
        const auto beside = std::find_if(keys.crbegin(), keys.crend(), [&key](const QString &other) {
            return Library::book(other).author == Library::book(key).author;
        });
        keys.insert(beside == keys.crend() ? keys.size() : keys.crend() - beside, key);
    }
    QVariantList list;
    for (const QString &key : std::as_const(keys)) {
        const QuotedBook &book = Library::book(key);
        list.append(QVariantMap{
            {QStringLiteral("title"), book.title},
            {QStringLiteral("author"), book.author},
            {QStringLiteral("translation"), book.translation},
            {QStringLiteral("series"), book.series},
            {QStringLiteral("published"), book.published},
            {QStringLiteral("year"), book.year},
            {QStringLiteral("link"), book.link},
        });
    }
    return list;
}

QString Backend::fastReadingFrom() const {
    const auto reading = ThroughTheFast::reading(m_liturgical);
    return reading ? reading->from : QString();
}

QVariantMap Backend::thoughtsBook() const {
    const QuotedBook &book = Thoughts::book();
    return {
        {QStringLiteral("title"), book.title},
        {QStringLiteral("author"), book.author},
        {QStringLiteral("translation"), book.translation},
        {QStringLiteral("link"), book.link},
    };
}

QVariantList Backend::iconSources() const {
    QVariantList list;
    for (const SacredIcon &icon : Patristics::sacredIcons()) {
        list.append(QVariantMap{
            {QStringLiteral("title"), Patristics::inWords(icon.title)},
            {QStringLiteral("provenance"), Patristics::inWords(icon.provenance)},
            {QStringLiteral("link"), icon.link},
        });
    }
    return list;
}

QVariantList Backend::heartStates() const {
    QVariantList list;
    for (const QString &key : Patristics::canonicalStates())
        list << QVariantMap{{QStringLiteral("key"), key}, {QStringLiteral("label"), Patristics::stateName(key)}};
    return list;
}

QVariantList Backend::eightThoughts() const {
    QVariantList list;
    for (const Thoughts::Thought &thought : Thoughts::all()) {
        list << QVariantMap{
            {QStringLiteral("key"), thought.key},
            {QStringLiteral("label"), Thoughts::name(thought.key)},
            {QStringLiteral("words"), thought.text},
            {QStringLiteral("reference"), thought.reference},
        };
    }
    return list;
}

QVariantList Backend::entries() const {
    const Search search(m_searchQuery);
    const int page = QStringList{QStringLiteral("morning"), QStringLiteral("evening"), QStringLiteral("reflection")}.indexOf(m_historyFilter);
    // The days found by their saying alone come after those found by what the
    // user wrote, which a common word would otherwise drown.
    QVariantList written, bySaying;

    for (const auto &item : m_allEntries) {
        if ((page == 0 && !item.hasMorning()) || (page == 1 && !item.hasEvening()) || (page == 2 && !item.hasReflection()))
            continue;

        QStringList combinedStates = item.morningStates;
        for (const QString &s : item.eveningStates) {
            if (!combinedStates.contains(s))
                combinedStates << s;
        }

        if (!m_stateFilter.isEmpty() && !combinedStates.contains(m_stateFilter))
            continue;

        std::optional<Search::Found> found;
        if (!search.isEmpty() && !(found = search.in(item, m_calendarStyle, page)))
            continue;

        QVariantMap map;
        map.insert(QStringLiteral("dateIso"), item.date.toString(Qt::ISODate));
        map.insert(QStringLiteral("date"), item.date);
        map.insert(QStringLiteral("isToday"), item.date == m_today);
        map.insert(QStringLiteral("hasMorning"), item.hasMorning());
        map.insert(QStringLiteral("hasEvening"), item.hasEvening());
        map.insert(QStringLiteral("hasReflection"), item.hasReflection());
        map.insert(QStringLiteral("states"), combinedStates);
        map.insert(QStringLiteral("excerpt"), item.excerpt());
        map.insert(QStringLiteral("iconPath"), Patristics::iconByKey(item.iconKey).resourcePath);
        if (found) {
            map.insert(QStringLiteral("passage"), found->passage);
            map.insert(QStringLiteral("page"), found->page);
            map.insert(QStringLiteral("answer"), found->answer);
            map.insert(QStringLiteral("at"), found->at);
            if (found->inSaying && bySaying.isEmpty())
                map.insert(QStringLiteral("opensSayings"), true);
        }
        (found && found->inSaying ? bySaying : written).append(map);
    }

    return written + bySaying;
}

bool Backend::hasCustomPrompts() const {
    for (auto it = m_customPrompts.constBegin(); it != m_customPrompts.constEnd(); ++it) {
        if (!it.value().toString().trimmed().isEmpty())
            return true;
    }
    return false;
}

QVariantList Backend::customQuotes() const {
    QVariantList out;
    out.reserve(m_customQuotes.size());
    for (const auto &q : m_customQuotes) {
        QVariantMap map;
        map.insert(QStringLiteral("id"), q.id);
        map.insert(QStringLiteral("text"), q.text);
        map.insert(QStringLiteral("author"), q.author);
        map.insert(QStringLiteral("source"), q.source);
        out.append(map);
    }
    return out;
}

QSpan<const JournalEntry> Backend::daysSince(const QDate &start) const {
    // A file made by hand may be of a day to come.
    const auto first = std::partition_point(m_allEntries.cbegin(), m_allEntries.cend(),
                                            [this](const JournalEntry &day) { return day.date > m_today; });
    const auto last = std::partition_point(first, m_allEntries.cend(),
                                           [&start](const JournalEntry &day) { return !start.isValid() || day.date >= start; });
    return {first, last};
}

QDate Backend::confessionWindowStart() const {
    if (m_confessionRange == QStringLiteral("all"))
        return QDate();
    if (m_confessionRange == QStringLiteral("30d"))
        return m_today.addDays(-29);
    if (m_confessionRange == QStringLiteral("90d"))
        return m_today.addDays(-89);
    // "since_last"
    if (m_lastConfessionDate.isValid())
        return m_lastConfessionDate.addDays(1);
    return m_today.addDays(-29);
}

QVariantList Backend::confessionItems() const {
    QVariantList result;

    for (const JournalEntry &item : daysSince(confessionWindowStart())) {
        const QString exam = item.eveningExamination.trimmed();
        const QString watch = m_includeMorningWatchfulness ? item.morningWatchfulness.trimmed() : QString();
        QStringList thoughts;
        for (const QString &key : Thoughts::on(item, m_includeMorningWatchfulness))
            thoughts << Thoughts::name(key);
        if (exam.isEmpty() && watch.isEmpty() && thoughts.isEmpty())
            continue;

        QStringList combinedStates = item.eveningStates;
        for (const QString &s : item.morningStates) {
            if (!combinedStates.contains(s))
                combinedStates << s;
        }

        QVariantMap map;
        map.insert(QStringLiteral("dateIso"), item.date.toString(Qt::ISODate));
        map.insert(QStringLiteral("date"), item.date);
        map.insert(QStringLiteral("examination"), exam);
        map.insert(QStringLiteral("watchfulness"), watch);
        map.insert(QStringLiteral("thoughts"), thoughts);
        map.insert(QStringLiteral("states"), combinedStates);
        result.append(map);
    }

    return result;
}

QVariantList Backend::confessionStateCounts() const {
    QHash<QString, int> counts;

    for (const JournalEntry &item : daysSince(confessionWindowStart())) {
        for (const QString &s : item.morningStates)
            counts[s] += 1;
        for (const QString &s : item.eveningStates)
            counts[s] += 1;
    }

    QVector<QPair<QString, int>> sorted;
    for (auto it = counts.constBegin(); it != counts.constEnd(); ++it)
        sorted.append({it.key(), it.value()});
    std::sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) {
        if (a.second != b.second)
            return a.second > b.second;
        return a.first < b.first;
    });

    QVariantList out;
    for (const auto &pair : sorted) {
        QVariantMap map;
        map.insert(QStringLiteral("stateKey"), pair.first);
        map.insert(QStringLiteral("count"), pair.second);
        out.append(map);
    }
    return out;
}

QVariantList Backend::confessionThoughtCounts() const {
    QVariantList list;
    for (const Thoughts::Count &count : Thoughts::count(daysSince(confessionWindowStart()), m_includeMorningWatchfulness))
        list << QVariantMap{{QStringLiteral("label"), Thoughts::name(count.key)}, {QStringLiteral("count"), count.days}};
    return list;
}

QDate Backend::patternsWindowStart() const {
    if (m_patternsRange == QStringLiteral("month"))
        return QDate(m_today.year(), m_today.month(), 1);
    if (m_patternsRange == QStringLiteral("30d"))
        return m_today.addDays(-29);
    return QDate();
}

QVariantMap Backend::thoughtPatterns() const {
    const QSpan<const JournalEntry> days = daysSince(patternsWindowStart());
    QVariantList rhythms;
    for (const Thoughts::Rhythm &rhythm : Thoughts::rhythms(days, m_calendarStyle, m_archdiocese)) {
        rhythms << QVariantMap{{QStringLiteral("name"), Thoughts::name(rhythm.key)},
                               {QStringLiteral("words"), Thoughts::inWords(rhythm)}};
    }
    return {
        {QStringLiteral("marked"), !Thoughts::count(days, true).isEmpty()},
        {QStringLiteral("rhythms"), rhythms},
    };
}

QVariantMap Backend::thoughtsSaying() const {
    const PatristicQuote saying = Thoughts::saying();
    return {
        {QStringLiteral("text"), saying.text},
        {QStringLiteral("author"), saying.author},
        {QStringLiteral("source"), saying.source},
        {QStringLiteral("link"), saying.link},
    };
}

QVariantMap Backend::patternsData() const {
    int daysPracticed = 0;
    int morningCount = 0;
    int eveningCount = 0;
    int reflectionCount = 0;
    int totalWords = 0;
    int unsettledDays = 0;
    int settledByEvening = 0;
    QHash<QString, int> stateMap;
    for (const QString &s : Patristics::canonicalStates())
        stateMap.insert(s, 0);

    for (const JournalEntry &item : daysSince(patternsWindowStart())) {
        ++daysPracticed;
        if (item.hasMorning())
            ++morningCount;
        if (item.hasEvening())
            ++eveningCount;
        if (item.hasReflection())
            ++reflectionCount;
        totalWords += item.wordCount();

        for (const QString &s : item.morningStates)
            stateMap[s] += 1;
        for (const QString &s : item.eveningStates)
            stateMap[s] += 1;

        const bool beganUnsettled = std::any_of(item.morningStates.cbegin(), item.morningStates.cend(), isUnsettledState);
        if (beganUnsettled && !item.eveningStates.isEmpty()) {
            ++unsettledDays;
            const bool endedPeaceful = std::any_of(item.eveningStates.cbegin(), item.eveningStates.cend(), isPeacefulState);
            if (endedPeaceful)
                ++settledByEvening;
        }
    }

    int maxStateCount = 0;
    for (auto it = stateMap.constBegin(); it != stateMap.constEnd(); ++it)
        maxStateCount = std::max(maxStateCount, it.value());

    QVariantList stateCounts;
    for (const QString &s : Patristics::canonicalStates()) {
        QVariantMap row;
        row.insert(QStringLiteral("stateKey"), s);
        row.insert(QStringLiteral("count"), stateMap.value(s));
        row.insert(QStringLiteral("ratio"), maxStateCount > 0 ? static_cast<double>(stateMap.value(s)) / maxStateCount : 0.0);
        stateCounts.append(row);
    }

    QVariantMap out;
    out.insert(QStringLiteral("daysPracticed"), daysPracticed);
    out.insert(QStringLiteral("morningCount"), morningCount);
    out.insert(QStringLiteral("eveningCount"), eveningCount);
    out.insert(QStringLiteral("reflectionCount"), reflectionCount);
    out.insert(QStringLiteral("totalWords"), totalWords);
    out.insert(QStringLiteral("averageWords"), daysPracticed > 0 ? totalWords / daysPracticed : 0);
    out.insert(QStringLiteral("currentStreak"), m_streakDays);
    out.insert(QStringLiteral("longestStreak"), m_longestStreakDays);
    out.insert(QStringLiteral("stateCounts"), stateCounts);
    out.insert(QStringLiteral("unsettledDays"), unsettledDays);
    out.insert(QStringLiteral("settledByEvening"), settledByEvening);
    return out;
}

QVariantList Backend::memories() const {
    QVariantList list;
    for (const Memories::Memory &memory : Memories::on(m_today, daysSince({}), m_calendarStyle)) {
        list << QVariantMap{{QStringLiteral("why"), memory.why},
                            {QStringLiteral("inChurchYear"), memory.inChurchYear},
                            {QStringLiteral("date"), memory.day.date},
                            {QStringLiteral("dateIso"), memory.day.date.toString(Qt::ISODate)},
                            {QStringLiteral("excerpt"), memory.day.excerpt()},
                            {QStringLiteral("iconPath"), Patristics::iconByKey(memory.day.iconKey).resourcePath}};
    }
    return list;
}

void Backend::selectDate(const QString &isoDate) {
    const QDate target = QDate::fromString(isoDate, Qt::ISODate);
    if (!target.isValid() || target > m_today || target == m_entry.date)
        return;
    if (leaveDay())
        loadDate(target);
}

void Backend::previousDay() {
    if (leaveDay())
        loadDate(m_entry.date.addDays(-1));
}

void Backend::nextDay() {
    if (canGoNext() && leaveDay())
        loadDate(m_entry.date.addDays(1));
}

void Backend::goToToday() {
    if (m_entry.date != m_today && leaveDay())
        loadDate(m_today);
}

// A page that couldn't be saved stays open, since leaving it would lose it.
bool Backend::leaveDay() {
    return saveNow() || (m_externalConflict && m_saveStatus == QStringLiteral("waiting"));
}

void Backend::refreshToday(const QDate &now) {
    if (!now.isValid() || now == m_today)
        return;
    const bool wasViewingOldToday = (m_entry.date == m_today);
    m_today = now;
    m_intercessions.setToday(now);
    m_churchDay.setToday(now);
    emit todayChanged();
    historyHasChanged();
    if (m_backsUp)
        m_backups.makeIfDue(QDateTime::currentDateTime());

    if (wasViewingOldToday && !m_dirty && !m_entry.hasContent()) {
        loadDate(m_today);
    } else {
        emit entryChanged();
    }
}

void Backend::setCalendarStyle(const QString &styleKey) {
    const CalendarStyle next = Liturgical::calendarStyleFromKey(styleKey);
    if (m_calendarStyle == next)
        return confirmPractice();
    m_practiceConfirmed = true;
    m_calendarStyle = next;
    saveSettings();
    updateLiturgical();

    // If current day has no saved content yet, refresh its season-aware default quote/icon.
    if (!m_entry.hasContent() && !m_store.exists(m_entry.date)) {
        m_entry = m_store.load(m_entry.date, m_calendarStyle);
        m_savedEntry = m_entry.toMarkdown();
        emit entryChanged();
    }
    emit settingsChanged();
    emit historyChanged();
    emit patternsChanged();
}

void Backend::toggleCalendarStyle() {
    setCalendarStyle(m_calendarStyle == CalendarStyle::RevisedJulian
                         ? QStringLiteral("julian")
                         : QStringLiteral("revised_julian"));
}

void Backend::setArchdiocese(const QString &key) {
    const Archdiocese next = ChurchYear::archdioceseFromKey(key);
    if (m_archdiocese == next)
        return confirmPractice();
    m_practiceConfirmed = true;
    m_archdiocese = next;
    saveSettings();
    updateLiturgical();
    emit settingsChanged();
    emit patternsChanged();
}

// The calendar and the fasts are the user's: the window needn't ask again.
void Backend::confirmPractice() {
    if (m_practiceConfirmed)
        return;
    m_practiceConfirmed = true;
    saveSettings();
    emit settingsChanged();
}

void Backend::setShowStreaks(bool show) {
    if (m_showStreaks == show)
        return;
    m_showStreaks = show;
    saveSettings();
    emit settingsChanged();
}

void Backend::cycleQuote() {
    const QVector<PatristicQuote> round = Sayings::roundFor(m_entry.date, m_calendarStyle, m_customQuotes);
    if (round.isEmpty())
        return;
    const auto shown = std::find_if(round.cbegin(), round.cend(), [this](const PatristicQuote &quote) {
        return quote.id == m_entry.quoteId && quote.text == m_entry.quoteText;
    });
    // A saying the app no longer has isn't in the round, which then starts at
    // its beginning.
    const bool more = shown != round.cend() && std::next(shown) != round.cend();
    m_entry.setQuote(more ? *std::next(shown) : round.first());
    emit entryChanged();
    if (m_entry.hasContent())
        scheduleSave();
}

void Backend::cycleIcon() {
    const SacredIcon next = Patristics::nextIcon(m_entry.iconKey);
    m_entry.iconKey = next.key;
    emit entryChanged();
    if (m_entry.hasContent())
        scheduleSave();
}

void Backend::cycleReflectionPrompt() {
    m_entry.reflectionPrompt = Patristics::nextPrompt(m_entry.reflectionPrompt);
    emit entryChanged();
    if (m_entry.hasContent())
        scheduleSave();
}

void Backend::toggleMorningState(const QString &stateKey) { toggleChip(&JournalEntry::morningStates, Patristics::canonicalStates(), stateKey); }
void Backend::toggleEveningState(const QString &stateKey) { toggleChip(&JournalEntry::eveningStates, Patristics::canonicalStates(), stateKey); }
void Backend::toggleMorningThought(const QString &key) { toggleChip(&JournalEntry::morningThoughts, Thoughts::keys(), key); }
void Backend::toggleEveningThought(const QString &key) { toggleChip(&JournalEntry::eveningThoughts, Thoughts::keys(), key); }

void Backend::toggleChip(QStringList JournalEntry::*marked, const QStringList &chips, const QString &key) {
    if (!m_entry.fileProblem.isEmpty() || !chips.contains(key))
        return;
    if ((m_entry.*marked).removeAll(key) == 0)
        (m_entry.*marked).append(key);
    emit entryChanged();
    scheduleSave();
    saveNow();
}

void Backend::setMorningGratitude(const QString &text) { setAnswer(&JournalEntry::morningGratitude, text); }
void Backend::setMorningWatchfulness(const QString &text) { setAnswer(&JournalEntry::morningWatchfulness, text); }
void Backend::setMorningIntention(const QString &text) { setAnswer(&JournalEntry::morningIntention, text); }
void Backend::setEveningThanksgiving(const QString &text) { setAnswer(&JournalEntry::eveningThanksgiving, text); }
void Backend::setEveningExamination(const QString &text) { setAnswer(&JournalEntry::eveningExamination, text); }
void Backend::setEveningEntrusting(const QString &text) { setAnswer(&JournalEntry::eveningEntrusting, text); }
void Backend::setThroughTheFast(const QString &text) { setAnswer(&JournalEntry::throughTheFast, text); }
void Backend::setReflectionBody(const QString &text) { setAnswer(&JournalEntry::reflectionBody, text); }

// A day whose file can't be read takes no writing: it couldn't be saved
// without destroying what is in the file.
void Backend::setAnswer(QString JournalEntry::*answer, const QString &text) {
    if (!m_entry.fileProblem.isEmpty() || m_entry.*answer == text)
        return;
    m_entry.*answer = text;
    emit entryChanged();
    scheduleSave();
}

QString Backend::fastWriting() const {
    const QDate day = m_churchDay.date();
    if (day == m_entry.date)
        return m_entry.throughTheFast;
    const auto written = std::find_if(m_allEntries.cbegin(), m_allEntries.cend(),
                                      [&day](const JournalEntry &entry) { return entry.date == day; });
    return written == m_allEntries.cend() ? QString() : written->throughTheFast;
}

bool Backend::writeThroughTheFast(const QString &text) {
    const QString shown = fastWriting();
    selectDate(m_churchDay.dateIso());
    if (m_entry.date != m_churchDay.date() || !m_entry.fileProblem.isEmpty() || m_entry.throughTheFast != shown)
        return false;
    setThroughTheFast(text);
    return true;
}

void Backend::setSearchQuery(const QString &query) {
    if (m_searchQuery == query)
        return;
    m_searchQuery = query;
    emit historyChanged();
}

void Backend::setHistoryFilter(const QString &filter) {
    if (filter != QStringLiteral("all")
        && filter != QStringLiteral("morning")
        && filter != QStringLiteral("evening")
        && filter != QStringLiteral("reflection"))
        return;
    if (m_historyFilter == filter)
        return;
    m_historyFilter = filter;
    emit historyChanged();
}

void Backend::setStateFilter(const QString &stateKey) {
    if (!stateKey.isEmpty() && !Patristics::canonicalStates().contains(stateKey))
        return;
    if (m_stateFilter == stateKey)
        return;
    m_stateFilter = stateKey;
    emit historyChanged();
}

void Backend::setMiniCalendarExpanded(bool expanded) {
    if (m_miniCalendarExpanded == expanded)
        return;
    m_miniCalendarExpanded = expanded;
    saveSettings();
    emit settingsChanged();
}

bool Backend::unsaved() const {
    return m_dirty && m_entry.toMarkdown() != m_savedEntry;
}

void Backend::setSavePace(int pauseMs, int atMostMs) {
    m_saveTimer.setInterval(pauseMs);
    m_saveAtMost = atMostMs;
}

void Backend::scheduleSave() {
    if (!m_dirty)
        m_unsavedSince.start();
    m_dirty = true;
    if (!m_externalConflict)
        setSaveState(QStringLiteral("saving"));
    // Every key puts the save off, so someone who never pauses would never be
    // saved. The first unsaved word waits only so long.
    const int left = int(std::max<qint64>(0, m_saveAtMost - m_unsavedSince.elapsed()));
    if (!m_saveTimer.isActive() || m_saveTimer.remainingTime() < left)
        m_saveTimer.start(std::min(m_saveTimer.interval(), left));
}

bool Backend::saveNow() {
    m_saveTimer.stop();
    if (m_confessionNotesTimer.isActive())
        saveConfessionNotes();

    if (!unsaved()) {
        m_dirty = false;
        setSaveState(m_entry.hasContent() ? QStringLiteral("saved") : QString());
        return true;
    }
    // The watcher tells of a change a moment later, so the file is looked at
    // again right before it is written over.
    if (!m_externalConflict && !TextFile::read(m_store.filePathForDate(m_entry.date)).sameOnDisk(m_onDisk))
        setExternalConflict(true);
    if (m_externalConflict) {
        setAside();
        return false;
    }
    return writeEntry();
}

bool Backend::settle() {
    const bool notesSaved = saveConfessionNotes();
    return leaveDay() && notesSaved;
}

bool Backend::writeEntry() {
    QString error;
    if (!m_store.save(m_entry, &error)) {
        m_unsavedSince.start();
        setSaveState(QStringLiteral("error"), error);
        return false;
    }
    m_onDisk = JournalStore::fileFor(m_entry);
    m_savedEntry = m_entry.toMarkdown();
    m_dirty = false;
    forgetSetAside();
    watchFiles();
    replaceEntry(m_entry);
    setSaveState(m_entry.hasContent() ? QStringLiteral("saved") : QString());
    return true;
}

void Backend::reloadFromDisk() {
    QString problem;
    if (unsaved()
        && !m_backups.store().keepReplaced(m_entry.date, m_entry.toMarkdown().toUtf8(), QDateTime::currentDateTime(), &problem)) {
        setSaveState(QStringLiteral("error"), problem);
        return;
    }
    forgetSetAside();
    m_stamps.remove(m_entry.date);
    loadDate(m_entry.date);
    refreshEntries();
}

void Backend::dismissExternalConflict() {
    if (!m_externalConflict)
        return;
    const TextFile theirs = TextFile::read(m_store.filePathForDate(m_entry.date));
    QString problem = theirs.bytes.isEmpty() ? theirs.problem : QString();
    if (problem.isEmpty() && theirs.state != TextFile::Missing)
        m_backups.store().keepReplaced(m_entry.date, theirs.bytes, QDateTime::currentDateTime(), &problem);
    if (!problem.isEmpty()) {
        setSaveState(QStringLiteral("error"), problem);
        return;
    }
    m_onDisk = theirs;
    setExternalConflict(false);
    writeEntry();
}

void Backend::setExternalConflict(bool conflict) {
    if (m_externalConflict == conflict)
        return;
    m_externalConflict = conflict;
    emit externalConflictChanged();
}

QString Backend::setAsidePath(const QDate &date) const {
    return metadataPath(QStringLiteral("unsaved/")) + date.toString(Qt::ISODate) + QStringLiteral(".md");
}

bool Backend::setAside() {
    const QByteArray ours = m_entry.toMarkdown().toUtf8();
    const QString path = setAsidePath(m_entry.date);
    QString problem;
    if (TextFile::read(path).bytes != ours && !TextFile::write(path, ours, &problem)) {
        setSaveState(QStringLiteral("error"), problem);
        return false;
    }
    setSaveState(QStringLiteral("waiting"));
    findWaitingDays();
    return true;
}

// Opens the version set aside, with the question it was waiting for. While the
// day's file can't be read there is nothing to choose between yet.
bool Backend::resumeSetAside() {
    if (!m_waitingDays.contains(m_entry.date) || !m_entry.fileProblem.isEmpty())
        return false;
    const TextFile aside = TextFile::read(setAsidePath(m_entry.date));
    if (aside.state != TextFile::Readable)
        return false;
    const JournalEntry ours = JournalStore::entryIn(aside, m_entry.date, m_calendarStyle);
    if (ours.toMarkdown() == m_savedEntry) {
        forgetSetAside();
        return false;
    }
    m_entry = ours;
    m_dirty = true;
    m_unsavedSince.start();
    return true;
}

void Backend::forgetSetAside() {
    if (!m_waitingDays.contains(m_entry.date))
        return;
    QFile::remove(setAsidePath(m_entry.date));
    QDir().rmdir(metadataPath(QStringLiteral("unsaved"))); // only when it is empty
    findWaitingDays();
}

void Backend::findWaitingDays() {
    QList<QDate> days;
    const QDir folder(metadataPath(QStringLiteral("unsaved")));
    for (const QString &name : folder.entryList({QStringLiteral("*.md")}, QDir::Files, QDir::Name)) {
        if (const QDate day = JournalStore::dayOf(name); day.isValid())
            days.append(day);
    }
    if (days == m_waitingDays)
        return;
    m_waitingDays = days;
    emit noticeChanged();
}

QDate Backend::waitingDay() const {
    for (const QDate &day : m_waitingDays) {
        if (day != m_entry.date)
            return day;
    }
    return {};
}

void Backend::openWaitingDay() {
    if (const QDate day = waitingDay(); day.isValid())
        selectDate(day.toString(Qt::ISODate));
}

bool Backend::copyWriting() const {
    QClipboard *clipboard = QGuiApplication::clipboard();
    if (clipboard)
        clipboard->setText(m_entry.toMarkdown());
    return clipboard != nullptr;
}

QString Backend::notice() const {
    QStringList lines;
    for (auto it = m_problems.cbegin(); it != m_problems.cend(); ++it) {
        if (it->dismissed)
            continue;
        const QString name = QFileInfo(it.key()).fileName();
        lines << (it->saving ? tr("%1 couldn't be saved: %2").arg(name, it->why)
                             : tr("%1 can't be read, so Nepsis is leaving it alone: %2").arg(name, it->why));
    }
    return lines.join('\n');
}

void Backend::dismissNotice() {
    for (Problem &problem : m_problems)
        problem.dismissed = true;
    emit noticeChanged();
}

// Without a reason, there is no longer a problem. One the user has dismissed
// stays dismissed while it is still the same.
void Backend::report(const QString &path, bool saving, const QString &why) {
    const auto known = m_problems.constFind(path);
    if (why.isEmpty()) {
        if (known == m_problems.cend())
            return;
        m_problems.remove(path);
    } else {
        if (known != m_problems.cend() && known->saving == saving && known->why == why)
            return;
        m_problems.insert(path, {saving, why, false});
    }
    emit noticeChanged();
}

// The user asked for a change and it didn't happen, so say why, even when it
// was said before. That the file can't be read says more than the failed save.
void Backend::reportFailure(const QString &path, const QString &why) {
    if (m_problems.contains(path))
        m_problems[path].dismissed = false;
    else if (!why.isEmpty())
        m_problems.insert(path, {true, why, false});
    emit noticeChanged();
}

void Backend::startBackups() {
    m_backsUp = true;
    m_backups.makeIfDue(QDateTime::currentDateTime());
}

void Backend::backUpNow() {
    if (settle())
        m_backups.makeNow(QDateTime::currentDateTime());
}

void Backend::restoreBackup(const QString &name) {
    if (m_backups.busy() || !settle())
        return;
    // Noted now, since the watcher may read the older settings back before the
    // copy is all in place.
    const QDate confessed = m_lastConfessionDate;
    const auto reminders = [this] {
        return QVariantList{m_morningReminderEnabled, m_morningReminderTime, m_eveningReminderEnabled, m_eveningReminderTime};
    };
    connect(&m_backups, &Backups::restored, this, [this, confessed, reminders, before = reminders()] {
        readChanges();
        forgetRemovedQuotes(); // the copy may have brought them back already
        // Older settings don't undo a confession, and the timers follow them.
        if (confessed.isValid() && !(m_lastConfessionDate >= confessed)) {
            m_lastConfessionDate = confessed;
            saveSettings();
            emit confessionChanged();
        }
        if (reminders() != before)
            setReminders(m_morningReminderEnabled, m_morningReminderTime, m_eveningReminderEnabled, m_eveningReminderTime);
    }, Qt::SingleShotConnection);
    m_backups.restore(name, QDateTime::currentDateTime());
}

QStringList Backend::calendarWeekdayHeaders() const {
    const QLocale loc;
    const Qt::DayOfWeek first = loc.firstDayOfWeek();
    QStringList headers;
    headers.reserve(7);
    for (int i = 0; i < 7; ++i) {
        const int dayNum = ((static_cast<int>(first) - 1 + i) % 7) + 1;
        const QString name = loc.dayName(dayNum, QLocale::NarrowFormat);
        headers << (name.isEmpty() ? loc.dayName(dayNum, QLocale::ShortFormat).left(1) : name);
    }
    return headers;
}

QVariantList Backend::calendarMonthDays(int year, int month) const {
    QVariantList cells;
    const QDate firstOfMonth(year, month, 1);
    if (!firstOfMonth.isValid())
        return cells;

    QHash<QDate, const JournalEntry *> byDate;
    for (const auto &entry : m_allEntries)
        byDate.insert(entry.date, &entry);

    const int firstDow = static_cast<int>(QLocale().firstDayOfWeek()); // 1..7
    const int offset = (firstOfMonth.dayOfWeek() - firstDow + 7) % 7;
    const QDate gridStart = firstOfMonth.addDays(-offset);

    cells.reserve(42);
    for (int i = 0; i < 42; ++i) {
        const QDate d = gridStart.addDays(i);
        const JournalEntry *entry = byDate.value(d, nullptr);
        const LiturgicalDay lit = Liturgical::dayInfo(d, m_calendarStyle);

        QVariantMap cell;
        cell.insert(QStringLiteral("dateIso"), d.toString(Qt::ISODate));
        cell.insert(QStringLiteral("day"), d.day());
        cell.insert(QStringLiteral("inMonth"), d.month() == month);
        cell.insert(QStringLiteral("isToday"), d == m_today);
        cell.insert(QStringLiteral("isFuture"), d > m_today);
        cell.insert(QStringLiteral("written"), entry != nullptr);
        cell.insert(QStringLiteral("hasMorning"), entry && entry->hasMorning());
        cell.insert(QStringLiteral("hasEvening"), entry && entry->hasEvening());
        cell.insert(QStringLiteral("hasReflection"), entry && entry->hasReflection());
        cell.insert(QStringLiteral("isGreatFeast"), lit.isGreatFeast);
        cell.insert(QStringLiteral("tooltip"), summaryOf(lit));
        cells.append(cell);
    }
    return cells;
}

QString Backend::formatMonthYear(int year, int month) const {
    const QDate d(year, month, 1);
    if (!d.isValid())
        return {};
    return QLocale().toString(d, QStringLiteral("MMM yyyy"));
}

void Backend::setCustomPrompt(const QString &key, const QString &text) {
    static const QStringList allowed = {
        QStringLiteral("morningGratitude"),
        QStringLiteral("morningWatchfulness"),
        QStringLiteral("morningIntention"),
        QStringLiteral("eveningThanksgiving"),
        QStringLiteral("eveningExamination"),
        QStringLiteral("eveningEntrusting"),
    };
    if (!allowed.contains(key))
        return;
    const QString cleaned = text.trimmed();
    if (cleaned.isEmpty()) {
        if (!m_customPrompts.contains(key))
            return;
        m_customPrompts.remove(key);
    } else {
        if (m_customPrompts.value(key).toString() == cleaned)
            return;
        m_customPrompts.insert(key, cleaned);
    }
    saveSettings();
    emit settingsChanged();
}

void Backend::resetCustomPrompts() {
    if (m_customPrompts.isEmpty())
        return;
    m_customPrompts.clear();
    saveSettings();
    emit settingsChanged();
}

void Backend::addCustomQuote(const QString &text, const QString &author, const QString &source) {
    PatristicQuote quote;
    quote.text = text.simplified();
    quote.author = author.simplified();
    quote.source = source.simplified();
    if (quote.text.isEmpty())
        return;
    QString problem;
    const bool added = m_customQuoteStore.add(quote, &problem);
    loadSayings();
    if (!added)
        reportFailure(m_customQuoteStore.filePath(), problem);
}

void Backend::removeCustomQuote(int index) {
    if (index < 0 || index >= m_customQuotes.size())
        return;
    QString problem;
    RemovedQuote quote{m_customQuotes.at(index).text, index, {}};
    const bool removed = m_customQuoteStore.remove(index, m_customQuotes.at(index), &problem, &quote.from);
    loadSayings();
    if (!removed) {
        reportFailure(m_customQuoteStore.filePath(), problem);
        return;
    }
    m_removedQuotes.append(quote);
    emit removedQuoteChanged();
}

QVariantMap Backend::removedQuote() const {
    if (m_removedQuotes.isEmpty())
        return {};
    return {{QStringLiteral("text"), m_removedQuotes.last().text},
            {QStringLiteral("index"), m_removedQuotes.last().index}};
}

void Backend::restoreCustomQuote() {
    if (m_removedQuotes.isEmpty())
        return;
    QString problem;
    const bool restored = m_customQuoteStore.putBack(m_removedQuotes.last().from, &problem);
    loadSayings();
    if (!restored) {
        reportFailure(m_customQuoteStore.filePath(), problem);
        return;
    }
    m_removedQuotes.removeLast();
    emit removedQuoteChanged();
}

void Backend::forgetRemovedQuotes() {
    if (m_removedQuotes.isEmpty())
        return;
    m_removedQuotes.clear();
    emit removedQuoteChanged();
}

void Backend::loadSayings() {
    QString problem;
    const QVector<PatristicQuote> fresh = m_customQuoteStore.load(&problem);
    report(m_customQuoteStore.filePath(), false, problem);
    watchFiles();
    if (sameSayings(fresh, m_customQuotes))
        return;
    m_customQuotes = fresh;
    emit customQuotesChanged();
}

bool Backend::setReminders(bool morningEnabled, const QString &morningTime,
                           bool eveningEnabled, const QString &eveningTime) {
    const QString mTime = morningTime.trimmed().isEmpty() ? QStringLiteral("07:30") : morningTime.trimmed();
    const QString eTime = eveningTime.trimmed().isEmpty() ? QStringLiteral("21:00") : eveningTime.trimmed();
    if (!m_reminders.apply(morningEnabled, mTime, eveningEnabled, eTime)) {
        emit remindersChanged();
        return false;
    }
    m_morningReminderEnabled = morningEnabled;
    m_morningReminderTime = mTime;
    m_eveningReminderEnabled = eveningEnabled;
    m_eveningReminderTime = eTime;
    saveSettings();
    emit remindersChanged();
    return true;
}

void Backend::testReminder(const QString &period) {
    m_reminders.sendTestNotification(period);
}

void Backend::setConfessionRange(const QString &range) {
    if (range != QStringLiteral("since_last")
        && range != QStringLiteral("30d")
        && range != QStringLiteral("90d")
        && range != QStringLiteral("all"))
        return;
    if (m_confessionRange == range)
        return;
    m_confessionRange = range;
    emit confessionChanged();
}

void Backend::setIncludeMorningWatchfulness(bool include) {
    if (m_includeMorningWatchfulness == include)
        return;
    m_includeMorningWatchfulness = include;
    emit confessionChanged();
}

void Backend::setConfessionNotes(const QString &notes) {
    if (!m_notes.setText(notes))
        return;
    emit confessionNotesChanged();
    m_confessionNotesTimer.start();
}

// In the desktop's language, like the page it is copied from.
QString Backend::formatConfessionSummary(bool includeNotes, bool includeDays) const {
    const QString today = m_today.toString(Qt::ISODate);
    const QDate start = confessionWindowStart();
    QStringList out;
    out << QStringLiteral("# ") + tr("Confession Preparation") + QLatin1Char('\n')
            + (start.isValid() ? tr("Window: %1 to %2").arg(start.toString(Qt::ISODate), today)
                               : tr("Window: All entries through %1").arg(today));

    QStringList states;
    for (const QVariant &v : confessionStateCounts()) {
        const QVariantMap state = v.toMap();
        states << QStringLiteral("%1 (%2)").arg(Patristics::stateName(state.value(QStringLiteral("stateKey")).toString()),
                                                state.value(QStringLiteral("count")).toString());
    }
    if (!states.isEmpty())
        out << tr("Recurring states: %1").arg(states.join(QStringLiteral(", ")));

    QStringList thoughts;
    for (const QVariant &v : confessionThoughtCounts()) {
        const QVariantMap thought = v.toMap();
        thoughts << QStringLiteral("%1 (%2)").arg(thought.value(QStringLiteral("label")).toString(),
                                                  thought.value(QStringLiteral("count")).toString());
    }
    if (!thoughts.isEmpty())
        out << tr("Recurring thoughts: %1").arg(thoughts.join(QStringLiteral(", ")));

    if (includeNotes && !m_notes.text().trimmed().isEmpty())
        out << QStringLiteral("## ") + tr("Personal Notes") + QLatin1Char('\n') + m_notes.text().trimmed();

    const QVariantList items = includeDays ? confessionItems() : QVariantList{};
    if (!items.isEmpty())
        out << QStringLiteral("## ") + tr("Examination of Conscience");
    for (const QVariant &v : items) {
        const QVariantMap item = v.toMap();
        const QStringList came = item.value(QStringLiteral("thoughts")).toStringList();
        const QString exam = item.value(QStringLiteral("examination")).toString();
        const QString watch = item.value(QStringLiteral("watchfulness")).toString();
        QStringList day{QStringLiteral("### ") + item.value(QStringLiteral("dateIso")).toString()};
        if (!came.isEmpty())
            day << tr("Thoughts: %1").arg(came.join(QStringLiteral(", ")));
        if (!exam.isEmpty())
            day << exam;
        if (!watch.isEmpty())
            day << tr("Watchfulness: %1").arg(watch);
        out << day.join(QLatin1Char('\n'));
    }
    return out.join(QStringLiteral("\n\n")) + QLatin1Char('\n');
}

bool Backend::copyConfessionSummary(bool includeNotes, bool includeDays) const {
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(formatConfessionSummary(includeNotes, includeDays));
        return true;
    }
    return false;
}

void Backend::markConfessedToday(bool clearNotes) {
    m_lastConfessionDate = m_today;
    m_confessionRange = QStringLiteral("since_last");
    saveSettings();
    if (clearNotes && m_notes.setText(QString())) {
        saveConfessionNotes();
        emit confessionNotesChanged();
    }
    emit confessionChanged();
}

void Backend::setPatternsRange(const QString &range) {
    if (range != QStringLiteral("month")
        && range != QStringLiteral("30d")
        && range != QStringLiteral("all"))
        return;
    if (m_patternsRange == range)
        return;
    m_patternsRange = range;
    emit patternsChanged();
}

QString Backend::formatLongDate(const QDate &date) const {
    return date.isValid() ? Dates::inFull(date) : QString();
}

QString Backend::formatShortDate(const QDate &date, bool withYear) const {
    return date.isValid() ? Dates::inShort(date, withYear) : QString();
}

void Backend::loadDate(const QDate &date) {
    // The book opens on an earlier day that was looked at. Going back to today
    // leaves it where it was.
    if (date != m_entry.date && date != m_today)
        m_book.turnTo(date);
    m_saveTimer.stop();
    m_dirty = false;
    m_onDisk = TextFile::read(m_store.filePathForDate(date));
    m_entry = JournalStore::entryIn(m_onDisk, date, m_calendarStyle);
    m_savedEntry = m_entry.toMarkdown();
    const bool waiting = resumeSetAside();
    setExternalConflict(waiting);
    setSaveState(waiting ? QStringLiteral("waiting") : m_entry.hasContent() ? QStringLiteral("saved") : QString());
    watchFiles();
    updateLiturgical();
    emit entryChanged();
    emit entryReloaded();
    emit noticeChanged(); // the day waiting for an answer may be this one
}

void Backend::replaceEntry(const JournalEntry &entry) {
    ++m_entriesVersion;
    m_allEntries.removeIf([&](const JournalEntry &old) { return old.date == entry.date; });
    if (entry.hasContent()) {
        const auto newer = [](const JournalEntry &a, const JournalEntry &b) { return a.date > b.date; };
        m_allEntries.insert(std::lower_bound(m_allEntries.begin(), m_allEntries.end(), entry, newer), entry);
    }
    if (m_onDisk.state == TextFile::Missing)
        m_stamps.remove(entry.date);
    else
        m_stamps.insert(entry.date, m_store.stamp(entry.date));
    historyHasChanged();
}

// Looks for changes to the days without holding up the window. Reading a
// journal of many years takes a while, so only what changed is read.
void Backend::refreshEntries() {
    if (m_refreshing) {
        m_refreshAgain = true;
        return;
    }
    m_refreshing = true;
    QPromise<JournalChanges> promise;
    promise.future().then(this, [this, version = m_entriesVersion](const JournalChanges &changes) {
        m_refreshing = false;
        // A day saved in the meantime may have been read before it was.
        const bool stale = version != m_entriesVersion;
        if (!stale)
            applyChanges(changes);
        if (stale || std::exchange(m_refreshAgain, false))
            refreshEntries();
    });
    QThreadPool::globalInstance()->start(
        [promise = std::move(promise), store = m_store, known = m_stamps, style = m_calendarStyle]() mutable {
            promise.start();
            promise.addResult(store.changesSince(known, style));
            promise.finish();
        });
}

void Backend::applyChanges(const JournalChanges &changes) {
    QSet<QDate> reread;
    for (const JournalEntry &entry : changes.entries)
        reread.insert(entry.date);
    const auto removed = m_allEntries.removeIf([&](const JournalEntry &old) {
        return reread.contains(old.date) || !changes.stamps.contains(old.date);
    });
    m_stamps = changes.stamps;
    if (removed == 0 && reread.isEmpty())
        return;
    for (const JournalEntry &entry : changes.entries) {
        if (entry.hasContent())
            m_allEntries.append(entry);
    }
    std::sort(m_allEntries.begin(), m_allEntries.end(),
              [](const JournalEntry &a, const JournalEntry &b) { return a.date > b.date; });
    historyHasChanged();
}

void Backend::historyHasChanged() {
    m_streakDays = JournalStore::calculateStreak(m_allEntries, m_today);
    m_longestStreakDays = JournalStore::calculateLongestStreak(m_allEntries);
    m_book.journalChanged();
    emit historyChanged();
    emit confessionChanged();
    emit patternsChanged();
}

void Backend::setSaveState(const QString &status, const QString &error) {
    if (m_saveStatus == status && m_errorMessage == error)
        return;
    m_saveStatus = status;
    m_errorMessage = error;
    emit saveStatusChanged();
}

void Backend::updateLiturgical() {
    m_liturgical = Liturgical::dayInfo(m_entry.date, m_calendarStyle);
    m_intercessions.setPractice(m_calendarStyle, m_archdiocese);
    m_churchDay.setPractice(m_calendarStyle, m_archdiocese);
    m_book.setCalendar(m_calendarStyle);
    emit liturgicalChanged();
}

QString Backend::summaryOf(const LiturgicalDay &day) const {
    QStringList parts = ChurchDay::feasts(day, m_archdiocese);
    if (parts.isEmpty())
        parts << day.seasonName();
    // The fast's few words stay together when a narrow window breaks the line.
    if (const auto fast = ChurchYear::fast(day, m_calendarStyle, m_archdiocese))
        parts << ChurchYear::label(day, *fast).replace(' ', QChar(QChar::Nbsp));
    parts.removeAll(QString());
    return parts.join(QStringLiteral("  ·  "));
}

QString Backend::fastNote() const {
    const auto fast = ChurchYear::fast(m_liturgical, m_calendarStyle, m_archdiocese);
    if (!fast || ChurchYear::label(m_liturgical, *fast).isEmpty())
        return {};
    const QString reason = ChurchYear::reason(m_liturgical, *fast);
    return *fast == Fast::None ? reason : ChurchYear::allowance(*fast) + ' ' + reason;
}

QString Backend::metadataPath(const QString &fileName) const {
    return m_store.metadataDirectory() + '/' + fileName;
}

// Reads the settings, at the start and when another hand changed them. A file
// that can't be understood changes nothing.
void Backend::loadSettings() {
    const QJsonObject saved = m_settings.load();
    report(m_settings.path(), false, m_settings.problem());
    if (!m_settings.problem().isEmpty())
        return;

    m_calendarStyle = Liturgical::calendarStyleFromKey(saved.value(QStringLiteral("calendarStyle")).toString());
    m_archdiocese = ChurchYear::archdioceseFromKey(saved.value(QStringLiteral("archdiocese")).toString());
    m_practiceConfirmed = saved.value(QStringLiteral("practiceConfirmed")).toBool(false);
    m_showStreaks = saved.value(QStringLiteral("showStreaks")).toBool(false);
    m_lastConfessionDate = QDate::fromString(saved.value(QStringLiteral("lastConfessionDate")).toString(), Qt::ISODate);
    m_miniCalendarExpanded = saved.value(QStringLiteral("miniCalendarExpanded")).toBool(true);
    m_customPrompts.clear();
    const QJsonObject prompts = saved.value(QStringLiteral("customPrompts")).toObject();
    for (auto it = prompts.constBegin(); it != prompts.constEnd(); ++it) {
        const QString prompt = it.value().toString().trimmed();
        if (!prompt.isEmpty())
            m_customPrompts.insert(it.key(), prompt);
    }
    const QJsonObject reminders = saved.value(QStringLiteral("reminders")).toObject();
    m_morningReminderEnabled = reminders.value(QStringLiteral("morningEnabled")).toBool(false);
    m_eveningReminderEnabled = reminders.value(QStringLiteral("eveningEnabled")).toBool(false);
    if (const QString time = reminders.value(QStringLiteral("morningTime")).toString(); ReminderManager::isValidTime(time))
        m_morningReminderTime = time;
    if (const QString time = reminders.value(QStringLiteral("eveningTime")).toString(); ReminderManager::isValidTime(time))
        m_eveningReminderTime = time;

    if (m_entry.date.isValid())
        updateLiturgical();
    emit settingsChanged();
    emit remindersChanged();
    emit confessionChanged();
}

void Backend::saveSettings() {
    QString problem;
    const bool saved = m_settings.save([this](QJsonObject &settings) {
        settings.insert(QStringLiteral("calendarStyle"), Liturgical::calendarStyleKey(m_calendarStyle));
        settings.insert(QStringLiteral("archdiocese"), ChurchYear::archdioceseKey(m_archdiocese));
        if (m_practiceConfirmed)
            settings.insert(QStringLiteral("practiceConfirmed"), true);
        settings.insert(QStringLiteral("showStreaks"), m_showStreaks);
        if (m_lastConfessionDate.isValid())
            settings.insert(QStringLiteral("lastConfessionDate"), m_lastConfessionDate.toString(Qt::ISODate));
        settings.insert(QStringLiteral("miniCalendarExpanded"), m_miniCalendarExpanded);
        if (m_customPrompts.isEmpty())
            settings.remove(QStringLiteral("customPrompts"));
        else
            settings.insert(QStringLiteral("customPrompts"), QJsonObject::fromVariantMap(m_customPrompts));
        QJsonObject reminders = settings.value(QStringLiteral("reminders")).toObject();
        reminders.insert(QStringLiteral("morningEnabled"), m_morningReminderEnabled);
        reminders.insert(QStringLiteral("morningTime"), m_morningReminderTime);
        reminders.insert(QStringLiteral("eveningEnabled"), m_eveningReminderEnabled);
        reminders.insert(QStringLiteral("eveningTime"), m_eveningReminderTime);
        settings.insert(QStringLiteral("reminders"), reminders);
    }, &problem);
    report(m_settings.path(), false, m_settings.problem());
    if (!saved)
        reportFailure(m_settings.path(), problem);
    watchFiles();
}

void Backend::refreshConfessionNotes() {
    const bool wasLocked = confessionNotesLocked();
    const bool changed = m_notes.refresh();
    report(m_notes.path(), false, m_notes.problem());
    if (changed || confessionNotesLocked() != wasLocked)
        emit confessionNotesChanged();
}

bool Backend::saveConfessionNotes() {
    m_confessionNotesTimer.stop();
    const QString before = m_notes.text();
    QString problem;
    const bool saved = m_notes.save(&problem);
    report(m_notes.path(), false, m_notes.problem());
    if (!saved)
        reportFailure(m_notes.path(), problem);
    if (m_notes.text() != before) // joined with what another hand wrote
        emit confessionNotesChanged();
    watchFiles();
    return saved;
}

void Backend::watchFiles() {
    QStringList wanted = {
        m_store.directory(),
        m_store.metadataDirectory(),
        m_store.filePathForDate(m_entry.date),
        m_intercessions.filePath(),
        m_customQuoteStore.filePath(),
        m_settings.path(),
        m_notes.path(),
    };
    wanted.removeDuplicates();
    // A file that is replaced drops out of the watcher, so this runs again
    // after every save and every change.
    const QStringList watched = m_watcher.directories() + m_watcher.files();
    for (const QString &path : watched) {
        if (!wanted.contains(path))
            m_watcher.removePath(path);
    }
    for (const QString &path : std::as_const(wanted)) {
        if (!watched.contains(path) && QFileInfo::exists(path))
            m_watcher.addPath(path);
    }
}

void Backend::readChanges() {
    if (m_settings.changedOnDisk())
        loadSettings();
    m_intercessions.load();
    loadSayings();
    refreshConfessionNotes();

    if (!TextFile::read(m_store.filePathForDate(m_entry.date)).sameOnDisk(m_onDisk)) {
        m_stamps.remove(m_entry.date); // so that the list of days reads it again too
        if (!unsaved()) {
            loadDate(m_entry.date);
        } else if (!m_externalConflict) {
            setExternalConflict(true);
            setAside();
        }
    }
    watchFiles();
    refreshEntries();
}
