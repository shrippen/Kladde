#include "dashboard.h"

#include "api.h"
#include "errors.h"
#include "modules.h"

#include <QJsonObject>

using kladde::ApiReply;

// Coming back within this time asks for nothing new.
static constexpr int FreshSecs = 5 * 60;

// "today 07:30", "yesterday 21:10", else the date; a day's total without the hour.
QString Dashboard::when(const QString &kind, const QDateTime &at) const
{
    if (!at.isValid()) {
        return {};
    }
    const QLocale locale;
    const QString time = locale.toString(at.toLocalTime().time(), QLocale::ShortFormat);
    const qint64 days = kladde::daysAgo(at, m_clock());
    const bool whole = kladde::isDayValue(kind);
    if (days == 0) {
        return whole ? tr("today") : tr("today %1").arg(time);
    }
    if (days == 1) {
        return whole ? tr("yesterday") : tr("yesterday %1").arg(time);
    }
    return locale.toString(at.toLocalTime().date(), QLocale::ShortFormat);
}

// HealthLog compares month with month where it can; else the direction is that of the line.
QString Dashboard::trendText(const kladde::Metric &metric)
{
    if (metric.trend == QLatin1String("up")) {
        return metric.trendOfMonth ? tr("higher than last month") : tr("rising");
    }
    if (metric.trend == QLatin1String("down")) {
        return metric.trendOfMonth ? tr("lower than last month") : tr("falling");
    }
    if (metric.trend == QLatin1String("flat")) {
        return metric.trendOfMonth ? tr("as last month") : tr("steady");
    }
    return {};
}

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
        m_loadedAt = {};
        m_error.clear();
        m_loading = false;
        Q_EMIT changed();
    });
}

QVariantList Dashboard::metrics() const
{
    QVariantList out;
    for (const QVariant &entry : m_metrics) {
        QVariantMap tile = entry.toMap();
        const QString kind = tile.value(QStringLiteral("kind")).toString();
        if (!m_modules->shows(kind)) {
            continue;
        }
        // Named when read: "today" ends at midnight.
        tile.insert(QStringLiteral("when"), when(kind, tile.take(QStringLiteral("updatedAt")).toDateTime()));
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

Dashboard::Resume Dashboard::resume()
{
    const QDateTime now = m_clock();
    // Not loaded without an error: signed out, or the page has yet to ask for the first time.
    const bool old = m_loadedAt.isValid() && (m_loadedAt.secsTo(now) >= FreshSecs || kladde::daysAgo(m_loadedAt, now) > 0);
    if (!old && m_error.isEmpty()) {
        return Resume::AsIs;
    }
    reload();
    return Resume::Asked;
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
        m_loadedAt = m_clock();
        m_metrics.clear();
        for (const kladde::Metric &m : kladde::parseDashboard(r.data().toObject())) {
            if (!m.latest)
                continue; // never measured: no empty tiles
            QVariantList spark;
            for (double v : m.sparkline)
                spark << v;
            m_metrics << QVariantMap{
                {QStringLiteral("kind"), m.kind},
                {QStringLiteral("value"), kladde::formatValue(m.kind, *m.latest, m.secondary)},
                {QStringLiteral("unit"), m.unit},
                {QStringLiteral("trend"), trendText(m)},
                {QStringLiteral("sparkline"), spark},
                {QStringLiteral("scaleMin"), kladde::scaleMin(m.kind, m.sparkline)},
                {QStringLiteral("updatedAt"), m.updatedAt},
            };
        }
        Q_EMIT changed();
    });
}
