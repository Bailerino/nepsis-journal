#include "intercessions.h"

#include "dates.h"

#include <QLocale>

#include <algorithm>

namespace {

const QString Living = QStringLiteral("living");
const QString InNeed = QStringLiteral("in_need");
const QString Departed = QStringLiteral("departed");

bool isList(const QString &list) {
    return list == Living || list == InNeed || list == Departed;
}

QVariantMap toMap(const NameDay &day, const QString &words, const QString &whose) {
    return {{QStringLiteral("day"), day.text()}, {QStringLiteral("words"), words}, {QStringLiteral("whose"), whose}};
}

} // namespace

Intercessions::Intercessions(const QString &filePath, const QString &legacyPath, const QDate &today, QObject *parent)
    : QObject(parent)
    , m_store(filePath, legacyPath)
    , m_today(today) {}

void Intercessions::load() {
    QString problem;
    const PomyanikData data = m_store.load(&problem);
    emit loaded(problem);
    QVector<Name> fresh;
    const auto take = [&fresh](const QString &list, const QVector<CommemorationEntry> &entries) {
        for (int i = 0; i < entries.size(); ++i)
            fresh.append({list, i, entries[i], 0});
    };
    take(Living, data.living);
    take(InNeed, data.inNeed);
    take(Departed, data.departed);
    if (std::equal(fresh.cbegin(), fresh.cend(), m_names.cbegin(), m_names.cend(),
                   [](const Name &a, const Name &b) { return a.list == b.list && a.entry == b.entry; }))
        return;
    keepKeys(fresh);
    m_names = fresh;
    emit changed();
}

// The file knows no keys, so each is found again by what it says: first in the same
// place, then in the same list, then by the name alone, and last in another list.
// When one line of a list is left over on both sides, it is that one's name that
// was corrected.
void Intercessions::keepKeys(QVector<Name> &fresh) {
    QVector<Name> before = m_names;
    const auto keep = [&](const auto &isSame) {
        for (Name &name : fresh) {
            const auto was = std::find_if(before.begin(), before.end(), [&](const Name &old) { return isSame(old, name); });
            if (name.key == 0 && was != before.end()) {
                name.key = was->key;
                before.erase(was);
            }
        }
    };
    const auto isLast = [&](const QString &list) {
        const auto left = [&](const QVector<Name> &names, bool keyless) {
            return std::count_if(names.begin(), names.end(), [&](const Name &name) { return name.list == list && (name.key == 0) == keyless; });
        };
        return left(before, false) == 1 && left(fresh, true) == 1;
    };
    keep([](const Name &old, const Name &name) { return old.list == name.list && old.entry == name.entry && old.place == name.place; });
    keep([](const Name &old, const Name &name) { return old.list == name.list && old.entry == name.entry; });
    keep([](const Name &old, const Name &name) { return old.list == name.list && old.entry.name == name.entry.name; });
    keep([](const Name &old, const Name &name) { return old.entry == name.entry; });
    keep([&](const Name &old, const Name &name) { return old.list == name.list && isLast(name.list); });
    for (Name &name : fresh) {
        if (name.key == 0)
            name.key = ++m_lastKey;
    }
}

void Intercessions::setToday(const QDate &today) {
    if (today == m_today)
        return;
    m_today = today;
    emit changed();
}

void Intercessions::setPractice(CalendarStyle style, Archdiocese archdiocese) {
    if (style == m_style && archdiocese == m_archdiocese)
        return;
    m_style = style;
    m_archdiocese = archdiocese;
    emit changed();
}

// Its date in the Church's calendar, which on the Old one isn't the desktop's.
QString Intercessions::inWords(const NameDay &day) const {
    const bool dated = m_style == CalendarStyle::OldCalendar && !day.isMoveable();
    return dated ? tr("%1 on the Old Calendar").arg(day.inWords()) : day.inWords();
}

QVariantList Intercessions::living() const {
    return withNameDays(Living);
}

QVariantList Intercessions::inNeed() const {
    return withNameDays(InNeed);
}

QVariantList Intercessions::withNameDays(const QString &list) const {
    QVariantList names;
    for (const Name &name : m_names) {
        if (name.list != list)
            continue;
        const CommemorationEntry &entry = name.entry;
        QVariantMap map{{QStringLiteral("key"), name.key}, {QStringLiteral("name"), entry.name}, {QStringLiteral("note"), entry.note}};
        if (entry.nameDay.isValid()) {
            const QDate next = entry.nameDay.next(m_today, m_style);
            map.insert(QStringLiteral("nameDay"), entry.nameDay.inWords());
            map.insert(QStringLiteral("whose"), entry.nameDay.whose(entry.name));
            map.insert(QStringLiteral("next"), next == m_today ? tr("Name day today") : Dates::inShort(next, false));
            map.insert(QStringLiteral("isToday"), next == m_today);
        } else if (const auto days = Remembrance::nameDays(entry.name); !days.isEmpty()) {
            map.insert(QStringLiteral("suggested"), toMap(days.first().day, inWords(days.first().day), days.first().whose));
        }
        names << map;
    }
    return names;
}

QVariantList Intercessions::departed() const {
    QVariantList names;
    for (const Name &name : m_names) {
        if (name.list != Departed)
            continue;
        const CommemorationEntry &entry = name.entry;
        QVariantMap map{{QStringLiteral("key"), name.key}, {QStringLiteral("name"), entry.name}, {QStringLiteral("note"), entry.note}};
        const QList<Remembrance::Memorial> coming = Remembrance::memorials(entry.reposed, m_today);
        if (!coming.isEmpty()) {
            const Remembrance::Memorial &next = coming.first();
            const bool isToday = next.date == m_today;
            map.insert(QStringLiteral("reposed"), Dates::withoutWeekday(entry.reposed));
            map.insert(QStringLiteral("next"), tr("%1 · %2").arg(next.inWords(), isToday ? tr("today") : Dates::inShort(next.date, false)));
            map.insert(QStringLiteral("isToday"), isToday);
        }
        QVariantList memorials;
        for (const Remembrance::Memorial &memorial : coming) {
            memorials << QVariantMap{
                {QStringLiteral("words"), memorial.inWords()},
                {QStringLiteral("date"), Dates::inShort(memorial.date, true)},
                {QStringLiteral("served"), Remembrance::hasMemorialServices(Liturgical::dayInfo(memorial.date, m_style), m_archdiocese)},
            };
        }
        map.insert(QStringLiteral("memorials"), memorials);
        names << map;
    }
    return names;
}

QString Intercessions::saturdayOfSouls() const {
    const QDate day = Remembrance::nextSaturdayOfSouls(m_today, m_archdiocese);
    return day == m_today ? tr("today") : Dates::inShort(day, false);
}

QString Intercessions::dateExample() const {
    return Dates::withoutWeekday(QDate(1987, 2, 3));
}

Passage Intercessions::atEachName() const {
    static const Passage prayer = Library::passage(Library::dataFile(QStringLiteral("prayers.json"))[QLatin1String("each-name")]);
    return prayer;
}

Passage Intercessions::forTheForgotten() const {
    static const Passage prayer = Library::passage(Library::dataFile(QStringLiteral("prayers.json"))[QLatin1String("the-forgotten")]);
    return prayer;
}

Intercessions::Remembered Intercessions::rememberedOn(const LiturgicalDay &day) const {
    QStringList named, reposed;
    bool hasDeparted = false;
    for (const Name &name : m_names) {
        if (name.list != Departed) {
            if (name.entry.nameDay.next(day.date, m_style) == day.date)
                named << name.entry.name;
            continue;
        }
        hasDeparted = true;
        for (const Remembrance::Memorial &memorial : Remembrance::memorials(name.entry.reposed, day.date)) {
            if (memorial.date == day.date)
                reposed << QStringLiteral("%1 (%2)").arg(name.entry.name, memorial.inWords());
        }
    }

    Remembered remembered;
    if (!named.isEmpty())
        remembered.lines << tr("Name day: %1").arg(QLocale().createSeparatedList(named));
    if (!reposed.isEmpty())
        remembered.lines << tr("Memorial: %1").arg(QLocale().createSeparatedList(reposed));
    if (hasDeparted && Remembrance::isSaturdayOfSouls(day, m_archdiocese))
        remembered.lines << tr("Remember the departed by name");
    if (!reposed.isEmpty() && !Remembrance::hasMemorialServices(day, m_archdiocese))
        remembered.note = tr("No memorial service is held on this day. Ask your priest which day to keep instead.");
    return remembered;
}

const Intercessions::Name *Intercessions::find(int key) const {
    const auto found = std::find_if(m_names.cbegin(), m_names.cend(), [key](const Name &name) { return name.key == key; });
    return found == m_names.cend() ? nullptr : &*found;
}

void Intercessions::finish(bool done, const QString &problem) {
    load();
    if (!done)
        emit failed(problem);
}

int Intercessions::add(const QString &list, const QString &name, const QString &note) {
    const CommemorationEntry entry{name.simplified(), note.simplified()};
    if (entry.name.isEmpty() || !isList(list))
        return 0;
    const int last = m_lastKey;
    QString problem;
    const bool done = m_store.add(list, entry, &problem);
    finish(done, problem);
    const auto added = std::find_if(m_names.crbegin(), m_names.crend(), [&](const Name &name) { return name.list == list && name.key > last; });
    return added == m_names.crend() ? 0 : added->key;
}

void Intercessions::move(int key, const QString &list) {
    const Name *there = find(key);
    if (!there || there->list == list || !isList(list))
        return;
    QString problem;
    const bool done = m_store.move(there->list, there->place, there->entry, list, &problem);
    finish(done, problem);
}

void Intercessions::remove(int key) {
    const Name *there = find(key);
    if (!there)
        return;
    QString problem;
    const bool done = m_store.remove(there->list, there->place, there->entry, &problem);
    finish(done, problem);
}

void Intercessions::change(int key, const CommemorationEntry &entry) {
    const Name *there = find(key);
    if (!there)
        return;
    QString problem;
    const bool done = m_store.change(there->list, there->place, there->entry, entry, &problem);
    finish(done, problem);
}

// The space between the words is left as it was typed in the file.
void Intercessions::rename(int key, const QString &name) {
    const Name *there = find(key);
    if (!there || name.simplified().isEmpty() || name.simplified() == there->entry.name.simplified())
        return;
    CommemorationEntry entry = there->entry;
    entry.name = name.simplified();
    change(key, entry);
}

void Intercessions::setNote(int key, const QString &note) {
    const Name *there = find(key);
    if (!there || note.simplified() == there->entry.note.simplified())
        return;
    CommemorationEntry entry = there->entry;
    entry.note = note.simplified();
    change(key, entry);
}

void Intercessions::setNameDay(int key, const QString &day) {
    const Name *there = find(key);
    const NameDay nameDay = NameDay::fromText(day);
    if (!there || (!day.isEmpty() && !nameDay.isValid()))
        return;
    CommemorationEntry entry = there->entry;
    entry.nameDay = nameDay;
    change(key, entry);
}

QString Intercessions::setRepose(int key, const QString &typed) {
    const Name *there = find(key);
    if (!there)
        return {};
    const bool cleared = typed.trimmed().isEmpty();
    const QDate day = Dates::past(typed, m_today);
    if (!cleared && !day.isValid())
        return tr("Write it as a date, such as %1.").arg(dateExample());
    if (day > m_today)
        return tr("This day is still to come.");
    CommemorationEntry entry = there->entry;
    entry.reposed = day;
    change(key, entry);
    return {};
}

QVariantList Intercessions::nameDaysFor(const QString &typed, const QString &name) const {
    QVariantList list;
    for (const Remembrance::Suggestion &suggestion : Remembrance::matching(typed, name))
        list << toMap(suggestion.day, suggestion.day.inWords(), suggestion.whose);
    return list;
}
