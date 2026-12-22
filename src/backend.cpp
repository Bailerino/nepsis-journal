#include "backend.h"
#include "patristics.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSaveFile>
#include <QTime>
#include <algorithm>

namespace {

QVariantList toCommemorationVariantList(const QVector<CommemorationEntry> &list) {
    QVariantList out;
    out.reserve(list.size());
    for (const auto &item : list) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), item.name);
        map.insert(QStringLiteral("note"), item.note);
        out.append(map);
    }
    return out;
}

bool isUnsettledState(const QString &s) {
    return s == QStringLiteral("distracted")
        || s == QStringLiteral("restless")
        || s == QStringLiteral("heavy");
}

bool isPeacefulState(const QString &s) {
    return s == QStringLiteral("peaceful")
        || s == QStringLiteral("grateful")
        || s == QStringLiteral("watchful")
        || s == QStringLiteral("hopeful");
}

} // namespace

Backend::Backend(const QString &storageDirectory, const QDate &today, QObject *parent)
    : QObject(parent)
    , m_store(storageDirectory)
    , m_pomyanikStore(m_store.metadataDirectory() + QStringLiteral("/intercessions.md"))
    , m_customQuoteStore(m_store.metadataDirectory() + QStringLiteral("/custom-quotes.md"))
    , m_reminders({}, {}, {}, this)
    , m_today(today.isValid() ? today : QDate::currentDate())
    , m_fixedToday(today.isValid()) {
    connect(&m_reminders, &ReminderManager::statusChanged, this, &Backend::remindersChanged);

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(600);
    connect(&m_saveTimer, &QTimer::timeout, this, &Backend::saveNow);

    m_confessionNotesTimer.setSingleShot(true);
    m_confessionNotesTimer.setInterval(600);
    connect(&m_confessionNotesTimer, &QTimer::timeout, this, &Backend::saveConfessionNotesNow);

    m_watchDebounce.setSingleShot(true);
    m_watchDebounce.setInterval(250);
    connect(&m_watchDebounce, &QTimer::timeout, this, &Backend::handleExternalFileChange);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_watchDebounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_watchDebounce.start(); });

    loadSettings();
    loadConfessionNotes();
    if (QFileInfo::exists(m_pomyanikStore.filePath())) {
        m_pomyanik = m_pomyanikStore.load();
    } else {
        const QString legacyPath = m_store.metadataDirectory() + QStringLiteral("/commemorations.md");
        if (QFileInfo::exists(legacyPath))
            m_pomyanik = PomyanikStore(legacyPath).load();
    }
    m_customQuotes = m_customQuoteStore.load();
    m_allEntries = m_store.loadAll(m_calendarStyle);
    m_streakDays = JournalStore::calculateStreak(m_allEntries, m_today);
    m_longestStreakDays = JournalStore::calculateLongestStreak(m_allEntries);
    loadDate(m_today);
    setupFileWatchers();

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
    return Patristics::iconByKey(m_entry.iconKey).title;
}

QString Backend::iconProvenance() const {
    return Patristics::iconByKey(m_entry.iconKey).provenance;
}

QVariantList Backend::entries() const {
    const QString needle = m_searchQuery.trimmed().toLower();
    QVariantList result;

    for (const auto &item : m_allEntries) {
        if (m_historyFilter == QStringLiteral("morning") && !item.hasMorning())
            continue;
        if (m_historyFilter == QStringLiteral("evening") && !item.hasEvening())
            continue;
        if (m_historyFilter == QStringLiteral("reflection") && !item.hasReflection())
            continue;

        QStringList combinedStates = item.morningStates;
        for (const QString &s : item.eveningStates) {
            if (!combinedStates.contains(s))
                combinedStates << s;
        }

        if (!m_stateFilter.isEmpty() && !combinedStates.contains(m_stateFilter))
            continue;

        if (!needle.isEmpty()) {
            const QString haystack = QStringList{
                item.date.toString(Qt::ISODate),
                item.quoteAuthor,
                item.quoteText,
                item.morningStates.join(' '),
                item.eveningStates.join(' '),
                item.morningGratitude,
                item.morningWatchfulness,
                item.morningIntention,
                item.eveningThanksgiving,
                item.eveningExamination,
                item.eveningEntrusting,
                item.reflectionBody,
            }.join(' ').toLower();
            if (!haystack.contains(needle))
                continue;
        }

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
        result.append(map);
    }

    return result;
}

QVariantList Backend::livingList() const { return toCommemorationVariantList(m_pomyanik.living); }
QVariantList Backend::inNeedList() const { return toCommemorationVariantList(m_pomyanik.inNeed); }
QVariantList Backend::departedList() const { return toCommemorationVariantList(m_pomyanik.departed); }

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
    const QDate start = confessionWindowStart();
    QVariantList result;

    for (const auto &item : m_allEntries) {
        if (item.date > m_today)
            continue;
        if (start.isValid() && item.date < start)
            continue;

        const QString exam = item.eveningExamination.trimmed();
        const QString watch = m_includeMorningWatchfulness ? item.morningWatchfulness.trimmed() : QString();
        if (exam.isEmpty() && watch.isEmpty())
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
        map.insert(QStringLiteral("states"), combinedStates);
        result.append(map);
    }

    return result;
}

QVariantList Backend::confessionStateCounts() const {
    const QDate start = confessionWindowStart();
    QHash<QString, int> counts;

    for (const auto &item : m_allEntries) {
        if (item.date > m_today)
            continue;
        if (start.isValid() && item.date < start)
            continue;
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

QVariantMap Backend::patternsData() const {
    QDate start;
    if (m_patternsRange == QStringLiteral("month"))
        start = QDate(m_today.year(), m_today.month(), 1);
    else if (m_patternsRange == QStringLiteral("30d"))
        start = m_today.addDays(-29);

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

    for (const auto &item : m_allEntries) {
        if (item.date > m_today)
            continue;
        if (start.isValid() && item.date < start)
            continue;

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

    // "On This Day" / Earlier memories (1 month, 3 months, 1 year ago).
    QHash<QDate, const JournalEntry *> byDate;
    for (const auto &item : m_allEntries)
        byDate.insert(item.date, &item);

    const QVector<QPair<QString, QDate>> checkpoints = {
        {QStringLiteral("One month ago"), m_today.addMonths(-1)},
        {QStringLiteral("Three months ago"), m_today.addMonths(-3)},
        {QStringLiteral("One year ago"), m_today.addYears(-1)},
    };
    QVariantList memories;
    for (const auto &cp : checkpoints) {
        if (const JournalEntry *found = byDate.value(cp.second, nullptr)) {
            QVariantMap mem;
            mem.insert(QStringLiteral("horizon"), cp.first);
            mem.insert(QStringLiteral("dateIso"), found->date.toString(Qt::ISODate));
            mem.insert(QStringLiteral("date"), found->date);
            mem.insert(QStringLiteral("excerpt"), found->excerpt());
            mem.insert(QStringLiteral("iconPath"), Patristics::iconByKey(found->iconKey).resourcePath);
            memories.append(mem);
        }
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
    out.insert(QStringLiteral("memories"), memories);
    return out;
}

void Backend::selectDate(const QString &isoDate) {
    const QDate target = QDate::fromString(isoDate, Qt::ISODate);
    if (!target.isValid() || target > m_today || target == m_entry.date)
        return;
    if (m_dirty)
        saveNow();
    loadDate(target);
}

void Backend::previousDay() {
    if (m_dirty)
        saveNow();
    loadDate(m_entry.date.addDays(-1));
}

void Backend::nextDay() {
    if (!canGoNext())
        return;
    if (m_dirty)
        saveNow();
    loadDate(m_entry.date.addDays(1));
}

void Backend::goToToday() {
    if (m_entry.date == m_today)
        return;
    if (m_dirty)
        saveNow();
    loadDate(m_today);
}

void Backend::refreshToday(const QDate &now) {
    if (!now.isValid() || now == m_today)
        return;
    const bool wasViewingOldToday = (m_entry.date == m_today);
    m_today = now;
    m_streakDays = JournalStore::calculateStreak(m_allEntries, m_today);
    emit todayChanged();
    emit historyChanged();
    emit confessionChanged();
    emit patternsChanged();

    if (wasViewingOldToday && !m_dirty && !m_entry.hasContent()) {
        loadDate(m_today);
    } else {
        emit entryChanged();
    }
}

void Backend::setCalendarStyle(const QString &styleKey) {
    const CalendarStyle next = Liturgical::calendarStyleFromKey(styleKey);
    if (m_calendarStyle == next)
        return;
    m_calendarStyle = next;
    saveSettings();
    updateLiturgical();

    // If current day has no saved content yet, refresh its season-aware default quote/icon.
    if (!m_entry.hasContent() && !m_store.exists(m_entry.date)) {
        m_entry = m_store.load(m_entry.date, m_calendarStyle);
        emit entryChanged();
    }
    emit historyChanged();
}

void Backend::toggleCalendarStyle() {
    setCalendarStyle(m_calendarStyle == CalendarStyle::RevisedJulian
                         ? QStringLiteral("julian")
                         : QStringLiteral("revised_julian"));
}

void Backend::cycleQuote() {
    QVector<PatristicQuote> pool = Patristics::quotes();
    for (const auto &q : m_customQuotes)
        pool.append(q);
    if (pool.isEmpty())
        return;

    int currentIdx = -1;
    for (int i = 0; i < pool.size(); ++i) {
        if (pool[i].id == m_entry.quoteId && pool[i].text == m_entry.quoteText) {
            currentIdx = i;
            break;
        }
    }
    const PatristicQuote &next = pool[(currentIdx + 1) % pool.size()];
    m_entry.quoteId = next.id;
    m_entry.quoteText = next.text;
    m_entry.quoteAuthor = next.author;
    m_entry.quoteSource = next.source;
    m_entry.iconKey = next.iconKey;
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

void Backend::toggleMorningState(const QString &stateKey) {
    if (!Patristics::canonicalStates().contains(stateKey))
        return;
    if (m_entry.morningStates.contains(stateKey))
        m_entry.morningStates.removeAll(stateKey);
    else
        m_entry.morningStates.append(stateKey);
    emit entryChanged();
    saveNow();
}

void Backend::toggleEveningState(const QString &stateKey) {
    if (!Patristics::canonicalStates().contains(stateKey))
        return;
    if (m_entry.eveningStates.contains(stateKey))
        m_entry.eveningStates.removeAll(stateKey);
    else
        m_entry.eveningStates.append(stateKey);
    emit entryChanged();
    saveNow();
}

void Backend::setMorningGratitude(const QString &text) {
    if (m_entry.morningGratitude == text)
        return;
    m_entry.morningGratitude = text;
    emit entryChanged();
    scheduleSave();
}

void Backend::setMorningWatchfulness(const QString &text) {
    if (m_entry.morningWatchfulness == text)
        return;
    m_entry.morningWatchfulness = text;
    emit entryChanged();
    scheduleSave();
}

void Backend::setMorningIntention(const QString &text) {
    if (m_entry.morningIntention == text)
        return;
    m_entry.morningIntention = text;
    emit entryChanged();
    scheduleSave();
}

void Backend::setEveningThanksgiving(const QString &text) {
    if (m_entry.eveningThanksgiving == text)
        return;
    m_entry.eveningThanksgiving = text;
    emit entryChanged();
    scheduleSave();
}

void Backend::setEveningExamination(const QString &text) {
    if (m_entry.eveningExamination == text)
        return;
    m_entry.eveningExamination = text;
    emit entryChanged();
    scheduleSave();
}

void Backend::setEveningEntrusting(const QString &text) {
    if (m_entry.eveningEntrusting == text)
        return;
    m_entry.eveningEntrusting = text;
    emit entryChanged();
    scheduleSave();
}

void Backend::setReflectionBody(const QString &text) {
    if (m_entry.reflectionBody == text)
        return;
    m_entry.reflectionBody = text;
    emit entryChanged();
    scheduleSave();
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

bool Backend::saveNow() {
    m_saveTimer.stop();
    if (m_confessionNotesTimer.isActive())
        saveConfessionNotesNow();

    QString error;
    if (!m_store.save(m_entry, &error)) {
        setSaveState(QStringLiteral("error"), error);
        return false;
    }
    m_dirty = false;
    m_lastKnownDiskBytes = currentFileBytesOnDisk(m_entry.date);
    if (m_externalConflict) {
        m_externalConflict = false;
        emit externalConflictChanged();
    }
    setupFileWatchers();
    updateHistoryCache();
    setSaveState(m_entry.hasContent() ? QStringLiteral("saved") : QString());
    return true;
}

void Backend::reloadFromDisk() {
    m_externalConflict = false;
    emit externalConflictChanged();
    loadDate(m_entry.date);
    m_allEntries = m_store.loadAll(m_calendarStyle);
    m_streakDays = JournalStore::calculateStreak(m_allEntries, m_today);
    m_longestStreakDays = JournalStore::calculateLongestStreak(m_allEntries);
    emit historyChanged();
    emit confessionChanged();
    emit patternsChanged();
}

void Backend::dismissExternalConflict() {
    if (!m_externalConflict)
        return;
    m_externalConflict = false;
    emit externalConflictChanged();
    saveNow();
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
        cell.insert(QStringLiteral("isSelected"), d == m_entry.date);
        cell.insert(QStringLiteral("isFuture"), d > m_today);
        cell.insert(QStringLiteral("hasMorning"), entry && entry->hasMorning());
        cell.insert(QStringLiteral("hasEvening"), entry && entry->hasEvening());
        cell.insert(QStringLiteral("hasReflection"), entry && entry->hasReflection());
        cell.insert(QStringLiteral("isFastDay"), lit.isFastDay);
        cell.insert(QStringLiteral("isGreatFeast"), lit.isGreatFeast);
        cell.insert(QStringLiteral("tooltip"), lit.summaryLine());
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

QVector<CommemorationEntry> *Backend::pomyanikListFor(const QString &category) {
    if (category == QStringLiteral("living"))
        return &m_pomyanik.living;
    if (category == QStringLiteral("in_need"))
        return &m_pomyanik.inNeed;
    if (category == QStringLiteral("departed"))
        return &m_pomyanik.departed;
    return nullptr;
}

void Backend::addCommemoration(const QString &category, const QString &name, const QString &note) {
    auto *list = pomyanikListFor(category);
    const QString cleanedName = name.simplified();
    if (!list || cleanedName.isEmpty())
        return;
    list->append({cleanedName, note.simplified()});
    m_pomyanikStore.save(m_pomyanik);
    setupFileWatchers();
    emit pomyanikChanged();
}

void Backend::removeCommemoration(const QString &category, int index) {
    auto *list = pomyanikListFor(category);
    if (!list || index < 0 || index >= list->size())
        return;
    list->removeAt(index);
    m_pomyanikStore.save(m_pomyanik);
    emit pomyanikChanged();
}

void Backend::moveCommemoration(const QString &fromCategory, int index, const QString &toCategory) {
    auto *src = pomyanikListFor(fromCategory);
    auto *dst = pomyanikListFor(toCategory);
    if (!src || !dst || src == dst || index < 0 || index >= src->size())
        return;
    const CommemorationEntry item = src->takeAt(index);
    dst->append(item);
    m_pomyanikStore.save(m_pomyanik);
    emit pomyanikChanged();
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
    const QString cleanedText = text.simplified();
    if (cleanedText.isEmpty())
        return;
    PatristicQuote quote;
    quote.id = CustomQuoteStore::BaseQuoteId + m_customQuotes.size();
    quote.text = cleanedText;
    quote.author = author.simplified().isEmpty() ? QStringLiteral("Personal Note") : author.simplified();
    quote.source = source.simplified();
    quote.iconKey = QStringLiteral("pantocrator");
    m_customQuotes.append(quote);
    m_customQuoteStore.save(m_customQuotes);
    setupFileWatchers();
    emit customQuotesChanged();
}

void Backend::removeCustomQuote(int index) {
    if (index < 0 || index >= m_customQuotes.size())
        return;
    m_customQuotes.removeAt(index);
    for (int i = 0; i < m_customQuotes.size(); ++i)
        m_customQuotes[i].id = CustomQuoteStore::BaseQuoteId + i;
    m_customQuoteStore.save(m_customQuotes);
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
    if (m_confessionNotes == notes)
        return;
    m_confessionNotes = notes;
    emit confessionNotesChanged();
    m_confessionNotesTimer.start();
}

QString Backend::formatConfessionSummary() const {
    QString out;
    out += QStringLiteral("# Confession Preparation\n");
    const QDate start = confessionWindowStart();
    if (start.isValid())
        out += QStringLiteral("Window: %1 to %2\n\n")
                   .arg(start.toString(Qt::ISODate), m_today.toString(Qt::ISODate));
    else
        out += QStringLiteral("Window: All entries through %1\n\n").arg(m_today.toString(Qt::ISODate));

    const QVariantList states = confessionStateCounts();
    if (!states.isEmpty()) {
        QStringList parts;
        for (const QVariant &v : states) {
            const QVariantMap m = v.toMap();
            parts << QStringLiteral("%1 (%2)")
                         .arg(m.value(QStringLiteral("stateKey")).toString())
                         .arg(m.value(QStringLiteral("count")).toInt());
        }
        out += QStringLiteral("Recurring states: ") + parts.join(QStringLiteral(", ")) + QStringLiteral("\n\n");
    }

    if (!m_confessionNotes.trimmed().isEmpty()) {
        out += QStringLiteral("## Personal Notes\n")
            + m_confessionNotes.trimmed()
            + QStringLiteral("\n\n");
    }

    const QVariantList items = confessionItems();
    if (!items.isEmpty()) {
        out += QStringLiteral("## Examination of Conscience\n\n");
        for (const QVariant &v : items) {
            const QVariantMap m = v.toMap();
            out += QStringLiteral("### %1\n").arg(m.value(QStringLiteral("dateIso")).toString());
            const QString exam = m.value(QStringLiteral("examination")).toString();
            const QString watch = m.value(QStringLiteral("watchfulness")).toString();
            if (!exam.isEmpty())
                out += exam + QStringLiteral("\n");
            if (!watch.isEmpty())
                out += QStringLiteral("Watchfulness: ") + watch + QStringLiteral("\n");
            out += QStringLiteral("\n");
        }
    }
    return out.trimmed() + QStringLiteral("\n");
}

bool Backend::copyConfessionSummary() const {
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(formatConfessionSummary());
        return true;
    }
    return false;
}

void Backend::markConfessedToday(bool clearNotes) {
    m_lastConfessionDate = m_today;
    m_confessionRange = QStringLiteral("since_last");
    saveSettings();
    if (clearNotes && !m_confessionNotes.isEmpty()) {
        m_confessionNotes.clear();
        m_confessionNotesTimer.stop();
        saveConfessionNotesNow();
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
    if (!date.isValid())
        return {};
    return QLocale().toString(date, QLocale::LongFormat);
}

QString Backend::formatShortDate(const QDate &date) const {
    if (!date.isValid())
        return {};
    return QLocale().toString(date, QStringLiteral("ddd, MMM d"));
}

void Backend::loadDate(const QDate &date) {
    m_saveTimer.stop();
    m_dirty = false;
    if (m_externalConflict) {
        m_externalConflict = false;
        emit externalConflictChanged();
    }
    m_entry = m_store.load(date, m_calendarStyle);
    m_lastKnownDiskBytes = currentFileBytesOnDisk(date);
    updateLiturgical();
    setSaveState(m_entry.hasContent() ? QStringLiteral("saved") : QString());
    emit entryChanged();
    emit entryReloaded();
}

void Backend::scheduleSave() {
    m_dirty = true;
    setSaveState(QStringLiteral("saving"));
    m_saveTimer.start();
}

void Backend::updateHistoryCache() {
    auto it = std::find_if(m_allEntries.begin(), m_allEntries.end(), [&](const JournalEntry &e) {
        return e.date == m_entry.date;
    });
    if (m_entry.hasContent()) {
        if (it != m_allEntries.end()) {
            *it = m_entry;
        } else {
            m_allEntries.append(m_entry);
            std::sort(m_allEntries.begin(), m_allEntries.end(),
                      [](const JournalEntry &a, const JournalEntry &b) {
                          return a.date > b.date;
                      });
        }
    } else if (it != m_allEntries.end()) {
        m_allEntries.erase(it);
    }

    m_streakDays = JournalStore::calculateStreak(m_allEntries, m_today);
    m_longestStreakDays = JournalStore::calculateLongestStreak(m_allEntries);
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
    emit liturgicalChanged();
}

QString Backend::settingsFilePath() const {
    return m_store.metadataDirectory() + QStringLiteral("/nepsis.json");
}

QString Backend::confessionNotesFilePath() const {
    return m_store.metadataDirectory() + QStringLiteral("/confession-prep.md");
}

void Backend::loadSettings() {
    QFile file(settingsFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject obj = QJsonDocument::fromJson(file.readAll()).object();
    if (obj.contains(QStringLiteral("calendarStyle")))
        m_calendarStyle = Liturgical::calendarStyleFromKey(obj.value(QStringLiteral("calendarStyle")).toString());
    if (obj.contains(QStringLiteral("lastConfessionDate"))) {
        const QDate parsed = QDate::fromString(obj.value(QStringLiteral("lastConfessionDate")).toString(), Qt::ISODate);
        if (parsed.isValid())
            m_lastConfessionDate = parsed;
    }
    if (obj.contains(QStringLiteral("miniCalendarExpanded")))
        m_miniCalendarExpanded = obj.value(QStringLiteral("miniCalendarExpanded")).toBool(true);
    if (obj.value(QStringLiteral("customPrompts")).isObject()) {
        const QJsonObject prompts = obj.value(QStringLiteral("customPrompts")).toObject();
        m_customPrompts.clear();
        for (auto it = prompts.constBegin(); it != prompts.constEnd(); ++it) {
            const QString val = it.value().toString().trimmed();
            if (!val.isEmpty())
                m_customPrompts.insert(it.key(), val);
        }
    }
    if (obj.value(QStringLiteral("reminders")).isObject()) {
        const QJsonObject rem = obj.value(QStringLiteral("reminders")).toObject();
        m_morningReminderEnabled = rem.value(QStringLiteral("morningEnabled")).toBool(false);
        const QString mTime = rem.value(QStringLiteral("morningTime")).toString();
        if (ReminderManager::isValidTime(mTime))
            m_morningReminderTime = mTime;
        m_eveningReminderEnabled = rem.value(QStringLiteral("eveningEnabled")).toBool(false);
        const QString eTime = rem.value(QStringLiteral("eveningTime")).toString();
        if (ReminderManager::isValidTime(eTime))
            m_eveningReminderTime = eTime;
    }
}

void Backend::saveSettings() const {
    const QString path = settingsFilePath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return;
    QJsonObject obj;
    obj.insert(QStringLiteral("calendarStyle"), Liturgical::calendarStyleKey(m_calendarStyle));
    if (m_lastConfessionDate.isValid())
        obj.insert(QStringLiteral("lastConfessionDate"), m_lastConfessionDate.toString(Qt::ISODate));
    obj.insert(QStringLiteral("miniCalendarExpanded"), m_miniCalendarExpanded);
    if (!m_customPrompts.isEmpty()) {
        QJsonObject prompts;
        for (auto it = m_customPrompts.constBegin(); it != m_customPrompts.constEnd(); ++it)
            prompts.insert(it.key(), it.value().toString());
        obj.insert(QStringLiteral("customPrompts"), prompts);
    }
    QJsonObject rem;
    rem.insert(QStringLiteral("morningEnabled"), m_morningReminderEnabled);
    rem.insert(QStringLiteral("morningTime"), m_morningReminderTime);
    rem.insert(QStringLiteral("eveningEnabled"), m_eveningReminderEnabled);
    rem.insert(QStringLiteral("eveningTime"), m_eveningReminderTime);
    obj.insert(QStringLiteral("reminders"), rem);

    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
        file.commit();
    }
}

void Backend::loadConfessionNotes() {
    QFile file(confessionNotesFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return;
    m_confessionNotes = QString::fromUtf8(file.readAll());
}

bool Backend::saveConfessionNotesNow() {
    m_confessionNotesTimer.stop();
    const QString path = confessionNotesFilePath();
    if (m_confessionNotes.trimmed().isEmpty()) {
        if (QFileInfo::exists(path))
            QFile::remove(path);
        return true;
    }
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QByteArray bytes = m_confessionNotes.toUtf8();
    return file.write(bytes) == bytes.size() && file.commit();
}

void Backend::setupFileWatchers() {
    const QString dir = m_store.directory();
    if (QFileInfo::exists(dir) && !m_watcher.directories().contains(dir))
        m_watcher.addPath(dir);

    const QString metaDir = m_store.metadataDirectory();
    if (QFileInfo::exists(metaDir) && !m_watcher.directories().contains(metaDir))
        m_watcher.addPath(metaDir);

    const QString pomFile = m_pomyanikStore.filePath();
    if (QFileInfo::exists(pomFile) && !m_watcher.files().contains(pomFile))
        m_watcher.addPath(pomFile);

    const QString quotesFile = m_customQuoteStore.filePath();
    if (QFileInfo::exists(quotesFile) && !m_watcher.files().contains(quotesFile))
        m_watcher.addPath(quotesFile);
}

QByteArray Backend::currentFileBytesOnDisk(const QDate &date) const {
    QFile file(m_store.filePathForDate(date));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

void Backend::handleExternalFileChange() {
    setupFileWatchers();

    // Refresh Intercessions & Custom Sayings if modified externally.
    if (QFileInfo::exists(m_pomyanikStore.filePath())) {
        const PomyanikData freshPom = m_pomyanikStore.load();
        if (freshPom.toMarkdown() != m_pomyanik.toMarkdown()) {
            m_pomyanik = freshPom;
            emit pomyanikChanged();
        }
    }
    const QVector<PatristicQuote> freshQuotes = m_customQuoteStore.load();
    if (CustomQuoteStore::toMarkdown(freshQuotes) != CustomQuoteStore::toMarkdown(m_customQuotes)) {
        m_customQuotes = freshQuotes;
        emit customQuotesChanged();
    }

    // Refresh entries list & streaks.
    m_allEntries = m_store.loadAll(m_calendarStyle);
    m_streakDays = JournalStore::calculateStreak(m_allEntries, m_today);
    m_longestStreakDays = JournalStore::calculateLongestStreak(m_allEntries);
    emit historyChanged();
    emit confessionChanged();
    emit patternsChanged();

    // Check if the currently viewed day changed on disk compared to our last snapshot.
    const QByteArray diskBytes = currentFileBytesOnDisk(m_entry.date);
    if (diskBytes == m_lastKnownDiskBytes)
        return;

    if (!m_dirty) {
        m_lastKnownDiskBytes = diskBytes;
        m_entry = m_store.load(m_entry.date, m_calendarStyle);
        setSaveState(m_entry.hasContent() ? QStringLiteral("saved") : QString());
        emit entryChanged();
        emit entryReloaded();
    } else if (!m_externalConflict) {
        m_externalConflict = true;
        emit externalConflictChanged();
    }
}
