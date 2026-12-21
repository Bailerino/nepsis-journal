#include "backend.h"
#include "patristics.h"

#include <QLocale>
#include <QTime>
#include <QVariantMap>
#include <algorithm>

Backend::Backend(const QString &storageDirectory, const QDate &today, QObject *parent)
    : QObject(parent)
    , m_store(storageDirectory)
    , m_today(today.isValid() ? today : QDate::currentDate()) {
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(600);
    connect(&m_saveTimer, &QTimer::timeout, this, &Backend::saveNow);

    m_allEntries = m_store.loadAll();
    m_streakDays = JournalStore::calculateStreak(m_allEntries, m_today);
    loadDate(m_today);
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

        QStringList combinedStates = item.morningStates;
        for (const QString &s : item.eveningStates) {
            if (!combinedStates.contains(s))
                combinedStates << s;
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

void Backend::cycleQuote() {
    const PatristicQuote next = Patristics::nextQuote(m_entry.quoteId);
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
        && filter != QStringLiteral("evening"))
        return;
    if (m_historyFilter == filter)
        return;
    m_historyFilter = filter;
    emit historyChanged();
}

bool Backend::saveNow() {
    m_saveTimer.stop();
    QString error;
    if (!m_store.save(m_entry, &error)) {
        setSaveState(QStringLiteral("error"), error);
        return false;
    }
    m_dirty = false;
    updateHistoryCache();
    setSaveState(m_entry.hasContent() ? QStringLiteral("saved") : QString());
    return true;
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
    m_entry = m_store.load(date);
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
    emit historyChanged();
}

void Backend::setSaveState(const QString &status, const QString &error) {
    if (m_saveStatus == status && m_errorMessage == error)
        return;
    m_saveStatus = status;
    m_errorMessage = error;
    emit saveStatusChanged();
}
