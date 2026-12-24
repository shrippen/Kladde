#pragma once

#include "cache.h"
#include "medication.h"
#include "monthpage.h"
#include "pending.h"

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

// The doses of one medication, a month at a time (Lastenheft LF-56). What the user says of a dose
// elsewhere shows here at once.
class DoseCalendar : public QObject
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
    // Not beyond this month.
    Q_PROPERTY(bool hasNext READ hasNext NOTIFY changed)
    // By day of the month: how its doses stand (kladde::DoseState), each once, the worst first. A
    // dose taken late is Overdue here, one still open is left out.
    Q_PROPERTY(QVariantMap marks READ marks NOTIFY changed)
    // The doses of the day chosen: time, planned, state, taken ("today 08:05", empty: not), late, waits.
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    DoseCalendar(kladde::Session *session, kladde::Cache *cache, kladde::Outbox *outbox, QObject *parent = nullptr);

    int year() const { return m_page.year(); }
    int month() const { return m_page.month(); }
    QString title() const { return m_page.title(); }
    int day() const { return m_day; }
    int today() const { return m_page.dayOf(m_clock().date()); }
    bool hasNext() const { return m_page.hasNext(m_clock().date()); }
    QVariantMap marks() const;
    QVariantList rows() const;
    bool loading() const { return m_loading; }
    QString error() const;

    // This month, today chosen.
    Q_INVOKABLE void open(const QString &medication);
    Q_INVOKABLE void choose(int day);
    Q_INVOKABLE void previous();
    Q_INVOKABLE void next();

    void setClock(const std::function<QDateTime()> &clock) { m_clock = clock; }

Q_SIGNALS:
    void changed();

private:
    void clear();
    void show(const MonthPage &page);
    void fetch();
    void take(const kladde::Cache::Answer &answer);
    QList<kladde::PastDose> current() const;

    kladde::Cache *m_cache;
    Pending m_pending;
    std::function<QDateTime()> m_clock = [] { return QDateTime::currentDateTime(); };
    QString m_medication;
    MonthPage m_page;
    int m_day = 0;
    QList<kladde::PastDose> m_doses;
    quint64 m_asked = 0;
    QDateTime m_keptAt; // valid: what is shown is an earlier answer
    bool m_loading = false;
    int m_request = 0;
    QString m_error;
};
