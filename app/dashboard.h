#pragma once

#include "accountunits.h"
#include "api.h"
#include "cache.h"
#include "pending.h"
#include "outbox.h"
#include "session.h"

#include <QDateTime>
#include <QObject>
#include <QVariantList>

#include <functional>

class Modules;

// Home (Lastenheft LF-30): the latest value of every metric with its last seven days,
// from GET /api/dashboard/summary. A tile is a map: kind, value (formatted), unit, trend
// ("lower than last month", empty: unknown), sparkline, scaleMin (where its
// scale starts), when ("today 07:30").
// A metric whose module is off has no tile.
class Dashboard : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList metrics READ metrics NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    Dashboard(kladde::Session *session, kladde::Cache *cache, const Modules *modules, const AccountUnits *units, const kladde::Outbox *outbox, QObject *parent = nullptr);

    QVariantList metrics() const;
    bool loading() const { return m_loading; }
    // Values of an earlier time stay, and it says of which.
    QString error() const;

    Q_INVOKABLE void reload();
    // Without a card nothing is known of the last value.
    Q_INVOKABLE bool covers(const QString &kind) const { return kladde::isOnHome(kind); }
    // The app is opened again: asks for the values unless just loaded; the days are named anew.
    enum class Resume { AsIs, Asked };
    Resume resume();

    // The time as the test has it.
    void setClock(std::function<QDateTime()> clock) { m_clock = std::move(clock); }

Q_SIGNALS:
    void changed();

private:
    void fetch();
    QString when(const QString &kind, const QDateTime &at) const;
    static QString trendText(const kladde::Metric &metric);

    void take();

    void show(const Pending::Value &entered, QVariantList &tiles) const;

    kladde::Cache *m_cache;
    const Modules *m_modules;
    const AccountUnits *m_units;
    QList<kladde::Metric> m_answer; // all the server sent
    QVariantList m_metrics; // of it, what is shown
    quint64 m_asked = 0; // for them
    QDateTime m_loadedAt; // when the server sent them; invalid: nothing loaded
    std::function<QDateTime()> m_clock = [] { return QDateTime::currentDateTime(); };
    Pending m_pending;
    int m_request = 0; // the newest call; an answer to an older one is dropped
    bool m_loading = false;
    QString m_error;
};
