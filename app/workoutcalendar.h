#pragma once

#include "cache.h"
#include "monthpage.h"
#include "workout.h"

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

class Workouts;

// The trainings of a month by day (Lastenheft LF-43).
class WorkoutCalendar : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int year READ year NOTIFY changed)
    Q_PROPERTY(int month READ month NOTIFY changed)
    // "March 2001"
    Q_PROPERTY(QString title READ title NOTIFY changed)
    // The day chosen; 0: none.
    Q_PROPERTY(int day READ day NOTIFY changed)
    // The day of the month it is today; 0: another month.
    Q_PROPERTY(int today READ today NOTIFY changed)
    Q_PROPERTY(bool hasNext READ hasNext NOTIFY changed)
    // By day of the month: how many trainings.
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY changed)
    // Those of the day chosen, the first one first, as in Workouts::rows.
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    WorkoutCalendar(kladde::Session *session, kladde::Cache *cache, Workouts *workouts, QObject *parent = nullptr);

    int year() const { return m_page.year(); }
    int month() const { return m_page.month(); }
    QString title() const { return m_page.title(); }
    int day() const { return m_day; }
    int today() const { return m_page.dayOf(m_clock().date()); }
    bool hasNext() const { return m_page.hasNext(m_clock().date()); }
    QVariantMap counts() const;
    QVariantList rows() const;
    bool loading() const { return m_loading; }
    QString error() const;

    // This month, today chosen.
    Q_INVOKABLE void open();
    Q_INVOKABLE void choose(int day);
    Q_INVOKABLE void previous();
    Q_INVOKABLE void next();
    // Opens one of the rows.
    Q_INVOKABLE void show(const QString &id);

    void setClock(const std::function<QDateTime()> &clock) { m_clock = clock; }

Q_SIGNALS:
    void changed();

private:
    void clear();
    void turnTo(const MonthPage &page);
    void take(const kladde::Cache::Answer &answer);

    kladde::Cache *m_cache;
    Workouts *m_workouts;
    std::function<QDateTime()> m_clock = [] { return QDateTime::currentDateTime(); };
    MonthPage m_page;
    int m_day = 0;
    QList<kladde::Workout> m_all; // of the month, the newest first
    QDateTime m_keptAt; // valid: what is shown is an earlier answer
    bool m_loading = false;
    int m_request = 0; // the newest; an answer to an older one is dropped
    QString m_error;
};
