#pragma once

#include "churchyear.h"
#include "library.h"
#include "liturgical.h"
#include "pomyanik.h"

#include <QDate>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// The names one prays for, and the days on which each is remembered: the living
// and those in need on their name days, the departed on their memorials. The lists
// are "living", "in_need" and "departed".
//
// A name is spoken of by its key, which stays the same for as long as Nepsis runs:
// also when it is corrected, goes to another list, or stands elsewhere in the file
// because another program has written there. A key whose name is gone does nothing.
class Intercessions : public QObject {
    Q_OBJECT

    // In the desktop's language: read translator.language beside them.
    //   key, name, note
    //   next, isToday    when they are remembered next: "Mon, Dec 6", or for the
    //                    departed "40th day · Wed, Dec 23"
    // The living and those in need:
    //   nameDay, whose   "December 6", by the Church's calendar, and whose day it is
    //   suggested        while they have none, the usual one for that name, if any:
    //                    {day, words, whose}
    // The departed:
    //   reposed          "November 14, 2026"
    //   memorials        those to come: {words, date, served}, the last one false when
    //                    no memorial service is held that day
    Q_PROPERTY(QVariantList living READ living NOTIFY changed)
    Q_PROPERTY(QVariantList inNeed READ inNeed NOTIFY changed)
    Q_PROPERTY(QVariantList departed READ departed NOTIFY changed)
    // When all the departed are remembered next: "Sat, Mar 6".
    Q_PROPERTY(QString saturdayOfSouls READ saturdayOfSouls NOTIFY changed)
    // How a date of repose can be written.
    Q_PROPERTY(QString dateExample READ dateExample NOTIFY changed)
    // What the priest says at each name, which the name itself completes, and what is
    // said for whoever was forgotten.
    Q_PROPERTY(Passage atEachName READ atEachName CONSTANT)
    Q_PROPERTY(Passage forTheForgotten READ forTheForgotten CONSTANT)

public:
    // The older file is read until the new one exists.
    Intercessions(const QString &filePath, const QString &legacyPath, const QDate &today, QObject *parent = nullptr);

    QString filePath() const { return m_store.filePath(); }

    QVariantList living() const;
    QVariantList inNeed() const;
    QVariantList departed() const;
    QString saturdayOfSouls() const;
    QString dateExample() const;
    Passage atEachName() const;
    Passage forTheForgotten() const;

    // Shows what the file holds now, whoever changed it.
    void load();
    void setToday(const QDate &today);
    void setPractice(CalendarStyle style, Archdiocese archdiocese);

    // Who is remembered on a day, for the journal and The Day.
    struct Remembered {
        QStringList lines; // "Name day: Nicholas and Anna"
        QString note;      // when a memorial falls on a day that has no service for it
    };
    Remembered rememberedOn(const LiturgicalDay &day) const;

    // Returns the new name's key, or 0 when it wasn't added.
    Q_INVOKABLE int add(const QString &list, const QString &name, const QString &note = {});
    Q_INVOKABLE void move(int key, const QString &list);
    Q_INVOKABLE void remove(int key);

    Q_INVOKABLE void rename(int key, const QString &name);
    Q_INVOKABLE void setNote(int key, const QString &note);
    // A day as nameDaysFor() gives it, or nothing to take it away.
    Q_INVOKABLE void setNameDay(int key, const QString &day);
    // A date as it is typed, or nothing to take it away. Returns what is wrong
    // with it, or nothing when it is saved.
    Q_INVOKABLE QString setRepose(int key, const QString &typed);

    // The days that answer to what is typed, each {day, words, whose}.
    Q_INVOKABLE QVariantList nameDaysFor(const QString &typed, const QString &name) const;

signals:
    void changed();
    // The file was looked at. The reason why it can't be read, or nothing.
    void loaded(const QString &problem);
    // A change that was asked for isn't in the file, with the reason when known.
    void failed(const QString &problem);

private:
    struct Name {
        QString list;
        int place; // in its list
        CommemorationEntry entry;
        int key;
    };
    void keepKeys(QVector<Name> &fresh);
    const Name *find(int key) const;
    void change(int key, const CommemorationEntry &entry);
    void finish(bool done, const QString &problem);

    QVariantList withNameDays(const QString &list) const;
    QString inWords(const NameDay &day) const;

    PomyanikStore m_store;
    QVector<Name> m_names; // one list after the other
    int m_lastKey = 0;
    QDate m_today;
    CalendarStyle m_style = CalendarStyle::RevisedJulian;
    Archdiocese m_archdiocese = Archdiocese::Antiochian;
};
