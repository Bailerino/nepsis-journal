#pragma once

#include "churchyear.h"
#include "intercessions.h"
#include "liturgical.h"

#include <QDate>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

// One day of the Church's year, for the page that shows it whole: what is kept,
// who is remembered, what may be eaten, and what is read. It has a date of its
// own, so looking up next month's feast leaves the journal's page where it was.
class ChurchDay : public QObject {
    Q_OBJECT

    Q_PROPERTY(QDate date READ date NOTIFY changed)
    Q_PROPERTY(QString dateIso READ dateIso NOTIFY changed)
    Q_PROPERTY(bool isToday READ isToday NOTIFY changed)
    // False for a day that is still to come, which has no page in the journal.
    Q_PROPERTY(bool canWrite READ canWrite NOTIFY changed)
    // Everything on the page. In the desktop's language: read
    // translator.language beside it.
    //   eyebrow      the season, the feast nearby and the tone
    //   title        what the day is named for: a feast, a Sunday, or a saint
    //   others       the other names of the day, a list
    //   churchDate   its date on the Old Calendar, or empty on the New
    //   fast, fastNote, isFast
    //   remembered, rememberedNote
    //                whom the user prays for on this day, a list of lines
    //   readings     a list of {kind, reference, text, translation}
    //   throughTheFast
    //                what the Fathers say on a day of the fast, {eyebrow, from,
    //                text, reference, link}
    Q_PROPERTY(QVariantMap page READ page NOTIFY changed)
    // While it is written on, midnight doesn't turn it.
    Q_PROPERTY(bool held READ isHeld WRITE setHeld)

public:
    explicit ChurchDay(const QDate &today, const Intercessions *names = nullptr, QObject *parent = nullptr);

    QDate date() const { return m_date; }
    QString dateIso() const { return m_date.toString(Qt::ISODate); }
    bool isToday() const { return m_date == m_today; }
    bool canWrite() const { return m_date <= m_today; }
    QVariantMap page() const;

    Q_INVOKABLE void show(const QString &isoDate);
    Q_INVOKABLE void step(int days);
    Q_INVOKABLE void showToday();

    // Midnight turns the page with it, if it showed the day that is over and
    // isn't being written on.
    void setToday(const QDate &today);
    bool isHeld() const { return m_held; }
    void setHeld(bool held) { m_held = held; }
    void setPractice(CalendarStyle style, Archdiocese archdiocese);

    // The passages read on a day: "Hebrews 10:1–18  ·  Mark 10:11–16".
    static QString readingsInShort(const LiturgicalDay &day, CalendarStyle style, Archdiocese archdiocese);
    // The feasts a day keeps, as the archdiocese has them.
    static QStringList feasts(const LiturgicalDay &day, Archdiocese archdiocese);
    // Whom the Church remembers, by the date in its own calendar.
    static QStringList saints(const LiturgicalDay &day, Archdiocese archdiocese);
    // What a Sunday is called after its Gospel, "10th Sunday of Luke", or empty.
    static QString sundayName(const LiturgicalDay &day, const QList<Reading> &readings, Archdiocese archdiocese);

signals:
    void changed();
    void turned(); // to another day

private:
    void setDate(const QDate &date);

    const Intercessions *m_names;
    QDate m_today;
    QDate m_date;
    bool m_held = false;
    CalendarStyle m_style = CalendarStyle::RevisedJulian;
    Archdiocese m_archdiocese = Archdiocese::Antiochian;
};
