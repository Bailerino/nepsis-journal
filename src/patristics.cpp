#include "patristics.h"

#include <QCoreApplication>

namespace Patristics {

QString inWords(const QString &english) {
    return QCoreApplication::translate("Patristics", english.toUtf8().constData());
}

const QVector<SacredIcon> &sacredIcons() {
    const auto icon = [](const char *key, const char *title, const char *provenance, const char *photograph) {
        return SacredIcon{QString::fromLatin1(key), QStringLiteral("qrc:/icons/%1.jpg").arg(QLatin1String(key)), title,
                          provenance,
                          QStringLiteral("https://commons.wikimedia.org/wiki/File:") + QLatin1String(photograph)};
    };
    static const QVector<SacredIcon> icons = {
        icon("pantocrator", QT_TR_NOOP("Christ Pantocrator"),
             QT_TR_NOOP("6th c. encaustic icon · St. Catherine's Monastery, Mount Sinai"),
             "Spas_vsederzhitel_sinay.jpg"),
        icon("trinity", QT_TR_NOOP("The Holy Trinity"),
             QT_TR_NOOP("St. Andrei Rublev, early 15th c. · Trinity Lavra of St. Sergius, Sergiyev Posad"),
             "Angelsatmamre-trinity-rublev-1410.jpg"),
        icon("vladimirskaya", QT_TR_NOOP("Theotokos of Vladimir"),
             QT_TR_NOOP("12th c. icon from Constantinople · Cathedral of Christ the Saviour, Moscow"),
             "Vladimirskaja_ikona_Bo%C5%BEiej_Materi.jpg"),
        icon("ladder", QT_TR_NOOP("The Ladder of Divine Ascent"),
             QT_TR_NOOP("12th c. icon · St. Catherine's Monastery, Mount Sinai"),
             "The_Ladder_of_Divine_Ascent-Sinai.jpg"),
        icon("chrysostom", QT_TR_NOOP("St. John Chrysostom"),
             QT_TR_NOOP("Late 9th c. mosaic · Hagia Sophia, Constantinople"),
             "Johnchrysostom.jpg"),
        icon("basil", QT_TR_NOOP("St. Basil the Great"),
             QT_TR_NOOP("11th c. mosaic · Saint Sophia Cathedral, Kyiv"),
             "Basil_of_Caesarea.jpg"),
        icon("climacus", QT_TR_NOOP("St. John Climacus"),
             QT_TR_NOOP("13th c. Novgorod icon, with St. George and St. Blaise · Russian Museum, St. Petersburg"),
             "%C5%9Awi%C4%99ci_Jan_Klimak,_Jerzy_Zwyci%C4%99ski_i_B%C5%82a%C5%BCej._Nowogrodzka_Szko%C5%82a_Malarstwa_Ikonowego,_XIII_wiek.jpg"),
        icon("palamas", QT_TR_NOOP("St. Gregory Palamas"),
             QT_TR_NOOP("14th c. fresco · Vatopedi Monastery, Mount Athos"),
             "Grigorij_Palama.JPG"),
    };
    return icons;
}

SacredIcon iconByKey(const QString &key) {
    const auto &icons = sacredIcons();
    for (const auto &icon : icons) {
        if (icon.key == key)
            return icon;
    }
    return icons.first();
}

SacredIcon nextIcon(const QString &currentKey) {
    const auto &icons = sacredIcons();
    for (int i = 0; i < icons.size(); ++i) {
        if (icons[i].key == currentKey)
            return icons[(i + 1) % icons.size()];
    }
    return icons.first();
}

// In English, as a day's file keeps its question; marked for the catalogs.
const QStringList &reflectionPrompts() {
    static const QStringList prompts = {
        QT_TR_NOOP("Where did you sense inner stillness today, even for a brief moment?"),
        QT_TR_NOOP("What recurring thought keeps pulling your attention away from the present hour?"),
        QT_TR_NOOP("Who in your life could use quiet patience or unspoken prayer today?"),
        QT_TR_NOOP("If you practiced fasting of the tongue today, what words would you leave unsaid?"),
        QT_TR_NOOP("What small, ordinary duty in front of you can be offered to God with care?"),
        QT_TR_NOOP("Where is pride subtly disguising itself as frustration or urgency?"),
        QT_TR_NOOP("What memory or blessing from this week fills your heart with quiet gratitude?"),
        QT_TR_NOOP("When you felt hurried or anxious today, what helped bring your mind back to your heart?"),
        QT_TR_NOOP("Is there someone you are still holding a quiet resentment toward—and what would mercy look like?"),
        QT_TR_NOOP("How can you make a small sanctuary of silence in your schedule tomorrow?"),
        QT_TR_NOOP("What did today's Patristic saying reveal about a habit you are trying to heal?"),
        QT_TR_NOOP("Where did you choose comfort or distraction over watchfulness today?"),
        QT_TR_NOOP("What fear are you carrying that you have not yet placed into God's hands?"),
        QT_TR_NOOP("Recall a moment of beauty you noticed today—light, a voice, a kindness, creation."),
        QT_TR_NOOP("How did you treat the people closest to you when you were tired?"),
        QT_TR_NOOP("What does 'beginning again today' mean for your spiritual rule right now?"),
        QT_TR_NOOP("Which sense—sight, speech, or consumption of news—needs gentler guarding this week?"),
        QT_TR_NOOP("Write a short, honest prayer in your own words for someone who is struggling."),
        QT_TR_NOOP("Where did you notice humility or grace in another person today?"),
        QT_TR_NOOP("What unnecessary burden are you trying to control that belongs to God alone?"),
        QT_TR_NOOP("How does your inner state right now compare with how you felt this morning?"),
        QT_TR_NOOP("What is one concrete act of hidden kindness you can offer tomorrow?"),
        QT_TR_NOOP("If your heart were a quiet cell today, what would you clear out to restore peace?"),
        QT_TR_NOOP("End the day in thanksgiving: name three quiet mercies that might easily go unnoticed."),
    };
    return prompts;
}

QString promptForDate(const QDate &date) {
    const auto &prompts = reflectionPrompts();
    const qint64 jd = date.isValid() ? date.toJulianDay() : QDate::currentDate().toJulianDay();
    const int idx = static_cast<int>(qAbs(jd + 7) % prompts.size());
    return prompts[idx];
}

QString nextPrompt(const QString &currentPrompt) {
    const auto &prompts = reflectionPrompts();
    const int idx = prompts.indexOf(currentPrompt);
    return prompts[(idx + 1) % prompts.size()];
}

namespace {

struct State {
    const char *key;
    const char *name;
};

const State states[] = {
    {"peaceful", QT_TR_NOOP("Peaceful")},     {"grateful", QT_TR_NOOP("Grateful")},
    {"watchful", QT_TR_NOOP("Watchful")},     {"hopeful", QT_TR_NOOP("Hopeful")},
    {"distracted", QT_TR_NOOP("Distracted")}, {"restless", QT_TR_NOOP("Restless")},
    {"heavy", QT_TR_NOOP("Heavy")},
};

} // namespace

const QStringList &canonicalStates() {
    static const QStringList keys = [] {
        QStringList all;
        for (const State &state : states)
            all << QString::fromLatin1(state.key);
        return all;
    }();
    return keys;
}

QString stateName(const QString &key) {
    for (const State &state : states) {
        if (key == QLatin1String(state.key))
            return inWords(QString::fromLatin1(state.name));
    }
    return key;
}

} // namespace Patristics
