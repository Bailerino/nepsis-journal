#include "patristics.h"

#include <QCoreApplication>

namespace Patristics {

const QVector<SacredIcon> &sacredIcons() {
    static const QVector<SacredIcon> icons = {
        {
            QStringLiteral("pantocrator"),
            QStringLiteral("qrc:/icons/pantocrator.jpg"),
            QStringLiteral("Christ Pantocrator"),
            QStringLiteral("6th c. encaustic icon · St. Catherine's Monastery, Mount Sinai")
        },
        {
            QStringLiteral("trinity"),
            QStringLiteral("qrc:/icons/trinity.jpg"),
            QStringLiteral("The Holy Trinity"),
            QStringLiteral("St. Andrei Rublev, c. 1410 · Tretyakov Gallery")
        },
        {
            QStringLiteral("vladimirskaya"),
            QStringLiteral("qrc:/icons/vladimirskaya.jpg"),
            QStringLiteral("Theotokos of Vladimir"),
            QStringLiteral("12th c. Byzantine icon · Constantinople")
        },
        {
            QStringLiteral("ladder"),
            QStringLiteral("qrc:/icons/ladder.jpg"),
            QStringLiteral("The Ladder of Divine Ascent"),
            QStringLiteral("12th c. icon · St. Catherine's Monastery, Mount Sinai")
        },
        {
            QStringLiteral("chrysostom"),
            QStringLiteral("qrc:/icons/chrysostom.jpg"),
            QStringLiteral("St. John Chrysostom"),
            QStringLiteral("9th–10th c. Byzantine mosaic · Hagia Sophia, Constantinople")
        },
        {
            QStringLiteral("basil"),
            QStringLiteral("qrc:/icons/basil.jpg"),
            QStringLiteral("St. Basil the Great"),
            QStringLiteral("11th c. Byzantine mosaic · Saint Sophia Cathedral, Kyiv")
        },
        {
            QStringLiteral("climacus"),
            QStringLiteral("qrc:/icons/climacus.jpg"),
            QStringLiteral("St. John Climacus"),
            QStringLiteral("13th c. Novgorod icon, with St. George and St. Blaise · State Russian Museum")
        },
        {
            QStringLiteral("palamas"),
            QStringLiteral("qrc:/icons/palamas.jpg"),
            QStringLiteral("St. Gregory Palamas"),
            QStringLiteral("14th c. fresco · Vatopedi Monastery, Mount Athos")
        },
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

const QVector<PatristicQuote> &quotes() {
    static const QVector<PatristicQuote> list = {
        {0, QStringLiteral("Acquire a peaceful spirit, and around you thousands will be saved."),
            QStringLiteral("St. Seraphim of Sarov"), QStringLiteral("Spiritual Instructions"), QStringLiteral("pantocrator")},
        {1, QStringLiteral("Watchfulness is a spiritual method which, if sedulously practiced over a long period, completely frees us with God's help from impassioned thoughts, impassioned words and evil actions."),
            QStringLiteral("St. Hesychios the Priest"), QStringLiteral("The Philokalia, Vol. 1"), QStringLiteral("palamas")},
        {2, QStringLiteral("Be at peace with your own soul; then heaven and earth will be at peace with you."),
            QStringLiteral("St. Isaac the Syrian"), QStringLiteral("Ascetical Homilies"), QStringLiteral("trinity")},
        {3, QStringLiteral("Let us not merely look at what we lack, but give thanks for all that we have received, for a grateful heart is the dwelling place of grace."),
            QStringLiteral("St. John Chrysostom"), QStringLiteral("Homilies on Gratitude"), QStringLiteral("chrysostom")},
        {4, QStringLiteral("Silence is the mystery of the age to come, whereas words are instruments of this world."),
            QStringLiteral("St. Isaac the Syrian"), QStringLiteral("Ascetical Homilies"), QStringLiteral("pantocrator")},
        {5, QStringLiteral("Our life and our death is with our neighbor. If we gain our brother, we have gained God; but if we scandalize our brother, we have sinned against Christ."),
            QStringLiteral("Abba Anthony the Great"), QStringLiteral("Sayings of the Desert Fathers"), QStringLiteral("trinity")},
        {6, QStringLiteral("The beginning of wisdom is the stillness of the heart; when the mind rests in God, the passions lose their power."),
            QStringLiteral("St. Basil the Great"), QStringLiteral("Ascetical Works"), QStringLiteral("basil")},
        {7, QStringLiteral("Do not be surprised that you fall every day; do not give up, but stand your ground courageously."),
            QStringLiteral("St. John Climacus"), QStringLiteral("The Ladder of Divine Ascent"), QStringLiteral("ladder")},
        {8, QStringLiteral("Humility is the only virtue that no demon can imitate."),
            QStringLiteral("St. John Climacus"), QStringLiteral("The Ladder of Divine Ascent"), QStringLiteral("climacus")},
        {9, QStringLiteral("Stand at the door of your heart and watch every thought that seeks to enter, asking whether it belongs to Christ or to the adversary."),
            QStringLiteral("St. Hesychios the Priest"), QStringLiteral("On Watchfulness and Holiness"), QStringLiteral("palamas")},
        {10, QStringLiteral("Keep your mind in hell, and despair not."),
            QStringLiteral("St. Silouan the Athonite"), QStringLiteral("Writings"), QStringLiteral("pantocrator")},
        {11, QStringLiteral("The soul cannot know peace unless it prays for its enemies and loves all creation with a compassionate heart."),
            QStringLiteral("St. Silouan the Athonite"), QStringLiteral("Writings"), QStringLiteral("vladimirskaya")},
        {12, QStringLiteral("Let your prayer be simple and attentive: stand before God with the mind in the heart, and let nothing distract you from His presence."),
            QStringLiteral("St. Theophan the Recluse"), QStringLiteral("The Art of Prayer"), QStringLiteral("palamas")},
        {13, QStringLiteral("When you rise in the morning, offer the first-fruits of your thoughts to God before the cares of the day rush in."),
            QStringLiteral("St. Basil the Great"), QStringLiteral("Letters"), QStringLiteral("basil")},
        {14, QStringLiteral("No one can heal another's wounds with harshness; gentleness and patience open the door that anger bolts shut."),
            QStringLiteral("St. John Chrysostom"), QStringLiteral("Homilies on Matthew"), QStringLiteral("chrysostom")},
        {15, QStringLiteral("A single word spoken with humility and love outweighs a thousand arguments won in pride."),
            QStringLiteral("St. Paisios of Mount Athos"), QStringLiteral("Spiritual Counsels"), QStringLiteral("vladimirskaya")},
        {16, QStringLiteral("Do not fight darkness directly; open the window to the light of Christ, and the darkness will vanish of itself."),
            QStringLiteral("St. Porphyrios of Kafsokalivia"), QStringLiteral("Wounded by Love"), QStringLiteral("pantocrator")},
        {17, QStringLiteral("To be watchful means to notice the very first stirring of anger, vanity, or gloom, and to turn it at once into prayer."),
            QStringLiteral("St. Maximus the Confessor"), QStringLiteral("Four Hundred Texts on Love"), QStringLiteral("palamas")},
        {18, QStringLiteral("He who truly loves God cannot help but love every human being as himself, even when grieved by their faults."),
            QStringLiteral("St. Maximus the Confessor"), QStringLiteral("Four Hundred Texts on Love"), QStringLiteral("trinity")},
        {19, QStringLiteral("Examine your conscience each evening as a faithful steward: give thanks for every good deed as God's gift, and ask mercy for every failing."),
            QStringLiteral("St. John Chrysostom"), QStringLiteral("Homilies on Repentance"), QStringLiteral("chrysostom")},
        {20, QStringLiteral("Grant me to see my own faults and not to judge my brother."),
            QStringLiteral("St. Ephraim the Syrian"), QStringLiteral("Lenten Prayer"), QStringLiteral("pantocrator")},
        {21, QStringLiteral("Do not put off repentance until tomorrow, for today is the day given to us for turning back to peace."),
            QStringLiteral("St. Ephraim the Syrian"), QStringLiteral("Spiritual Psalter"), QStringLiteral("climacus")},
        {22, QStringLiteral("Remember that God asks not for grand achievements, but for a faithful, attentive heart in the small duties of this hour."),
            QStringLiteral("St. Dorotheus of Gaza"), QStringLiteral("Discourses and Sayings"), QStringLiteral("vladimirskaya")},
        {23, QStringLiteral("If someone speaks harshly to you, pause before replying; a moment of silence guards the heart better than a wall of stone."),
            QStringLiteral("Abba Poemen"), QStringLiteral("Sayings of the Desert Fathers"), QStringLiteral("ladder")},
        {24, QStringLiteral("Teach your mouth to speak what is in your heart, and guard your heart so that what is within is worthy of Christ."),
            QStringLiteral("Abba Poemen"), QStringLiteral("Sayings of the Desert Fathers"), QStringLiteral("climacus")},
        {25, QStringLiteral("The closer we draw to God, the closer we draw to one another; the closer we draw to one another, the closer we draw to God."),
            QStringLiteral("St. Dorotheus of Gaza"), QStringLiteral("Discourses and Sayings"), QStringLiteral("trinity")},
        {26, QStringLiteral("When we guard our senses and quiet our thoughts, the grace given at baptism begins to shine unmistakably within the soul."),
            QStringLiteral("St. Gregory Palamas"), QStringLiteral("Triads in Defense of the Holy Hesychasts"), QStringLiteral("palamas")},
        {27, QStringLiteral("Do not measure your spiritual life by sudden bursts of fervor, but by quiet constancy in prayer, patience, and kindness."),
            QStringLiteral("St. John Climacus"), QStringLiteral("The Ladder of Divine Ascent"), QStringLiteral("ladder")},
        {28, QStringLiteral("Go, sit in your cell, and your cell will teach you everything."),
            QStringLiteral("Abba Moses the Black"), QStringLiteral("Sayings of the Desert Fathers"), QStringLiteral("pantocrator")},
        {29, QStringLiteral("A single short prayer spoken from a broken and attentive heart reaches heaven faster than long words uttered in distraction."),
            QStringLiteral("St. Mark the Ascetic"), QStringLiteral("The Philokalia, Vol. 1"), QStringLiteral("climacus")},
        {30, QStringLiteral("When anxiety knocks at your door, remember how many times God has already carried you through what once seemed impossible."),
            QStringLiteral("St. Paisios of Mount Athos"), QStringLiteral("Spiritual Counsels"), QStringLiteral("vladimirskaya")},
        {31, QStringLiteral("True fasting is the estrangement from evil, temperance of the tongue, abstinence from anger, and the quiet ordering of desire."),
            QStringLiteral("St. Basil the Great"), QStringLiteral("On Fasting"), QStringLiteral("basil")},
        {32, QStringLiteral("In the beginning, stillness requires struggle; yet to those who persevere, it becomes an unspoken joy."),
            QStringLiteral("Amma Syncletica"), QStringLiteral("Sayings of the Desert Mothers"), QStringLiteral("trinity")},
        {33, QStringLiteral("Seek not to be understood first, nor to be praised; seek only that Christ may dwell peacefully within your heart."),
            QStringLiteral("St. Diadochos of Photiki"), QStringLiteral("The Philokalia, Vol. 1"), QStringLiteral("palamas")},
        {34, QStringLiteral("The name of Jesus, held gently in the heart, calms the storm of scattered thoughts like oil poured upon troubled waters."),
            QStringLiteral("St. John Climacus"), QStringLiteral("The Ladder of Divine Ascent"), QStringLiteral("pantocrator")},
        {35, QStringLiteral("Blessed is the one who begins each morning as though it were the very first day of his conversion."),
            QStringLiteral("Abba Anthony the Great"), QStringLiteral("Sayings of the Desert Fathers"), QStringLiteral("ladder")},
    };
    return list;
}

PatristicQuote quoteById(int id) {
    const auto &list = quotes();
    if (id >= 0 && id < list.size())
        return list[id];
    return list.first();
}

PatristicQuote quoteForDate(const QDate &date) {
    const auto &list = quotes();
    const qint64 jd = date.isValid() ? date.toJulianDay() : QDate::currentDate().toJulianDay();
    const int idx = static_cast<int>(qAbs(jd) % list.size());
    return list[idx];
}

PatristicQuote quoteForDate(const QDate &date, const LiturgicalDay &liturgical) {
    const auto &list = quotes();
    const qint64 jd = date.isValid() ? date.toJulianDay() : QDate::currentDate().toJulianDay();

    // Pair signature feasts and seasons with matching Patristic quotes & icons.
    if (liturgical.pascha == -35 && liturgical.suggestedIconKey == QStringLiteral("palamas"))
        return quoteById(26); // St. Gregory Palamas
    if (liturgical.pascha == -21 && liturgical.suggestedIconKey == QStringLiteral("ladder"))
        return quoteById(7); // St. John Climacus + Ladder icon
    if (liturgical.pascha == 49)
        return quoteById(25); // St. Dorotheus + Trinity icon

    if (!liturgical.suggestedIconKey.isEmpty()) {
        QVector<int> matching;
        for (int i = 0; i < list.size(); ++i) {
            if (list[i].iconKey == liturgical.suggestedIconKey)
                matching.append(i);
        }
        if (!matching.isEmpty()) {
            const int pick = matching[static_cast<int>(qAbs(jd) % matching.size())];
            return list[pick];
        }
    }

    // During Great Lent or Holy Week, favor repentance, stillness, and fasting sayings.
    if (liturgical.season == Season::GreatLent || liturgical.season == Season::HolyWeek) {
        static const QVector<int> lentIds = {1, 7, 8, 9, 17, 19, 20, 21, 27, 29, 31};
        const int pick = lentIds[static_cast<int>(qAbs(jd) % lentIds.size())];
        return quoteById(pick);
    }

    return quoteForDate(date);
}

PatristicQuote nextQuote(int currentId) {
    const auto &list = quotes();
    if (list.isEmpty())
        return {};
    const int next = (currentId + 1) % list.size();
    return list[next < 0 ? 0 : next];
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

QString promptInWords(const QString &prompt) {
    return QCoreApplication::translate("Patristics", prompt.toUtf8().constData());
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

const QStringList &canonicalStates() {
    static const QStringList states = {
        QStringLiteral("peaceful"),
        QStringLiteral("grateful"),
        QStringLiteral("watchful"),
        QStringLiteral("hopeful"),
        QStringLiteral("distracted"),
        QStringLiteral("restless"),
        QStringLiteral("heavy"),
    };
    return states;
}

} // namespace Patristics
