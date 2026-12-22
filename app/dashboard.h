#pragma once

#include "api.h"
#include "outbox.h"
#include "session.h"

#include <QDateTime>
#include <QObject>
#include <QVariantList>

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
    Dashboard(kladde::Session *session, const Modules *modules, const kladde::Outbox *outbox, QObject *parent = nullptr);

    QVariantList metrics() const;
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }

    Q_INVOKABLE void reload();

Q_SIGNALS:
    void changed();

private:
    void fetch();
    static QString when(const QDateTime &at);
    static QString trendText(const kladde::Metric &metric);

    kladde::Session *m_session;
    const Modules *m_modules;
    QVariantList m_metrics; // all the server sent
    int m_request = 0; // the newest call; an answer to an older one is dropped
    bool m_loading = false;
    QString m_error;
};
