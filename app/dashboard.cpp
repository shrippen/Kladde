#include "dashboard.h"

#include "api.h"
#include "errors.h"
#include "modules.h"

#include <QJsonObject>

using kladde::ApiReply;

Dashboard::Dashboard(kladde::Session *session, const Modules *modules, const kladde::Outbox *outbox, QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_modules(modules)
{
    connect(modules, &Modules::changed, this, &Dashboard::changed);
    // HealthLog leaves out the tiles of a module that is off. Also while loading: that answer
    // may be from before.
    connect(modules, &Modules::turnedOn, this, &Dashboard::fetch);
    connect(outbox, &kladde::Outbox::sent, this, &Dashboard::fetch);

    // Signed out or in again: nothing of the last user stays on screen, and an answer still
    // under way for them is dropped.
    connect(session, &kladde::Session::generationChanged, this, [this] {
        ++m_request;
        m_metrics.clear();
        m_error.clear();
        m_loading = false;
        Q_EMIT changed();
    });
}

QVariantList Dashboard::metrics() const
{
    QVariantList out;
    for (const QVariant &tile : m_metrics) {
        if (m_modules->shows(tile.toMap().value(QStringLiteral("kind")).toString()))
            out << tile;
    }
    return out;
}

void Dashboard::reload()
{
    if (!m_loading) {
        fetch();
    }
}

void Dashboard::fetch()
{
    m_loading = true;
    Q_EMIT changed();
    m_session->get(QStringLiteral("/api/dashboard/summary"), [this, request = ++m_request](const ApiReply &r) {
        if (request != m_request)
            return;
        m_loading = false;
        if (!r.ok()) {
            m_error = Errors::describe(r);
            Q_EMIT changed();
            return;
        }
        m_error.clear();
        m_metrics.clear();
        for (const kladde::Metric &m : kladde::parseDashboard(r.data().toObject())) {
            if (!m.latest)
                continue; // never measured: no empty tiles
            QVariantList spark;
            for (double v : m.sparkline)
                spark << v;
            const int trend = m.trend == QLatin1String("up") ? 1 : m.trend == QLatin1String("down") ? -1 : 0;
            const int good = kladde::goodDirection(m.kind, trend, m.sentiment);
            m_metrics << QVariantMap{
                {QStringLiteral("kind"), m.kind},
                {QStringLiteral("value"), kladde::formatValue(m.kind, *m.latest, m.secondary)},
                {QStringLiteral("unit"), m.unit},
                {QStringLiteral("trend"), trend},
                {QStringLiteral("good"), good},
                {QStringLiteral("sparkline"), spark},
                {QStringLiteral("updatedAt"), m.updatedAt},
            };
        }
        Q_EMIT changed();
    });
}
