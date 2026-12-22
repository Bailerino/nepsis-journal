#pragma once

#include "liturgical.h"

#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

struct SacredIcon {
    QString key;
    QString resourcePath;
    QString title;
    QString provenance;
};

struct PatristicQuote {
    int id = 0;
    QString text;
    QString author;
    QString source;
    QString iconKey;
};

namespace Patristics {

const QVector<SacredIcon> &sacredIcons();
SacredIcon iconByKey(const QString &key);
SacredIcon nextIcon(const QString &currentKey);

const QVector<PatristicQuote> &quotes();
PatristicQuote quoteById(int id);
PatristicQuote quoteForDate(const QDate &date);
PatristicQuote quoteForDate(const QDate &date, const LiturgicalDay &liturgical);
PatristicQuote nextQuote(int currentId);

const QStringList &reflectionPrompts();
QString promptForDate(const QDate &date);
QString nextPrompt(const QString &currentPrompt);
// A question in the desktop's language. One that isn't the app's own, kept in
// a day's file, comes back as it is.
QString promptInWords(const QString &prompt);

const QStringList &canonicalStates();

} // namespace Patristics
