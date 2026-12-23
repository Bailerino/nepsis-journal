#pragma once

#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

struct SacredIcon {
    QString key;
    QString resourcePath;
    const char *title;      // these two in English: show them with inWords()
    const char *provenance;
    QString link; // the photograph it was made from, on Wikimedia Commons
};

namespace Patristics {

// The app's own words in the desktop's language. Any others, such as a
// question of the user's kept in a day's file, come back as they are.
QString inWords(const QString &english);

const QVector<SacredIcon> &sacredIcons();
SacredIcon iconByKey(const QString &key);
SacredIcon nextIcon(const QString &currentKey);

const QStringList &reflectionPrompts();
QString promptForDate(const QDate &date);
QString nextPrompt(const QString &currentPrompt);

// How a heart may be, by the words a day's file has for it.
const QStringList &canonicalStates();
// In the desktop's language. A word of the user's own comes back as it is.
QString stateName(const QString &key);

} // namespace Patristics
