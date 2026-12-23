#include "dashboard.h"

#include "api.h"
#include "errors.h"
#include "modules.h"

#include <QJsonObject>

#include <algorithm>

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

Dashboard::Dashboard(kladde::Session *session, kladde::Cache *cache, const Modules *modules, const AccountUnits *units, const kladde::Outbox *outbox, QObject *parent)
    : QObject(parent)
    , m_cache(cache)
    , m_modules(modules)
    , m_units(units)
    , m_pending(outbox)
{
    connect(modules, &Modules::changed, this, &Dashboard::changed);
    // HealthLog leaves out the tiles of a module that is off. Also while loading: that answer
    // may be from before.
    connect(modules, &Modules::turnedOn, this, &Dashboard::fetch);
    connect(units, &AccountUnits::changed, this, [this] {
        take();
        Q_EMIT changed();
    });
    connect(outbox, &kladde::Outbox::changed, this, &Dashboard::changed);
    connect(outbox, &kladde::Outbox::sent, this, [this](const kladde::OutboxItem &item) {
        m_pending.sent(item);
        fetch();
    });

    // Signed out or in again: nothing of the last user stays on screen, and an answer still
    // under way for them is dropped.
    connect(session, &kladde::Session::generationChanged, this, [this] {
        ++m_request;
        m_pending.clear();
        m_answer = {};
        m_metrics.clear();
        m_loadedAt = {};
        m_error.clear();
        m_loading = false;
        Q_EMIT changed();
    });
}

// A newer value than HealthLog's takes the place of the figure; the line stays that of
// HealthLog's days.
void Dashboard::show(const Pending::Value &entered, QVariantList &tiles) const
{
    const auto &[kind, value, secondary] = entered.metric;
    const kladde::Scale scale = kladde::scaleOf(kladde::unitOf(kind), m_units->current());
    auto it = std::find_if(tiles.begin(), tiles.end(), [&kind](const QVariant &t) {
        return t.toMap().value(QStringLiteral("kind")).toString() == kind;
    });
    if (it == tiles.end()) {
        if (!kladde::isOnHome(kind)) {
            return; // it would be gone again once sent
        }
        tiles << QVariantMap{{QStringLiteral("kind"), kind},
                             {QStringLiteral("unit"), scale.unit},
                             {QStringLiteral("trend"), QString()},
                             {QStringLiteral("sparkline"), QVariantList()},
                             {QStringLiteral("scaleMin"), 0.0}};
        it = std::prev(tiles.end());
    }

    QVariantMap tile = it->toMap();
    const QDateTime shown = tile.value(QStringLiteral("updatedAt")).toDateTime();
    if (shown.isValid() && entered.at < shown) {
        return;
    }
    tile.insert(QStringLiteral("value"), kladde::formatValue(kind, scale.shown(value), secondary));
    tile.insert(QStringLiteral("updatedAt"), entered.at);
    tile.insert(QStringLiteral("waits"), entered.state == Pending::State::Waits);
    *it = tile;
}

QVariantList Dashboard::metrics() const
{
    QVariantList tiles = m_metrics;
    // Before HealthLog has said anything, one value alone would pass for all there is.
    if (m_loadedAt.isValid()) {
        const QList<Pending::Value> pending = m_pending.values(m_asked);
        for (const Pending::Value &entered : pending) {
            show(entered, tiles);
        }
    }

    QVariantList out;
    for (const QVariant &entry : std::as_const(tiles)) {
        QVariantMap tile = entry.toMap();
        const QString kind = tile.value(QStringLiteral("kind")).toString();
        if (!m_modules->shows(kind)) {
            continue;
        }
        // Named when read: "today" ends at midnight.
        const QString at = when(kind, tile.take(QStringLiteral("updatedAt")).toDateTime());
        //: %1: "today 07:30"
        tile.insert(QStringLiteral("when"), tile.take(QStringLiteral("waits")).toBool() ? tr("%1, waiting").arg(at) : at);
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
    m_cache->get(QStringLiteral("/api/dashboard/summary"), [this, request = ++m_request](const kladde::Cache::Answer &a) {
        if (request != m_request) {
            return;
        }
        const bool kept = a.keptAt.isValid();
        if (!kept) {
            m_loading = false;
            m_error = a.reply.ok() ? QString() : Errors::describe(a.reply);
        }
        if (a.reply.ok()) {
            m_asked = a.asked;
            m_loadedAt = kept ? a.keptAt : m_clock();
            m_answer = kladde::parseDashboard(a.reply.data().toObject());
            take();
        }
        Q_EMIT changed();
    });
}

QString Dashboard::error() const
{
    return m_error.isEmpty() || !m_loadedAt.isValid() ? m_error : Errors::describeKept(m_error, m_loadedAt);
}

void Dashboard::take()
{
    m_metrics.clear();
    for (const kladde::Metric &m : std::as_const(m_answer)) {
        if (!m.latest)
            continue; // never measured: no empty tiles
        const kladde::Scale scale = kladde::scaleOf(m.unit, m_units->current());
        QList<double> line;
        QVariantList spark;
        for (double v : m.sparkline) {
            line << scale.shown(v);
            spark << line.constLast();
        }
        m_metrics << QVariantMap{
            {QStringLiteral("kind"), m.kind},
            {QStringLiteral("value"), kladde::formatValue(m.kind, scale.shown(*m.latest), m.secondary)},
            {QStringLiteral("unit"), scale.unit},
            {QStringLiteral("trend"), trendText(m)},
            {QStringLiteral("sparkline"), spark},
            {QStringLiteral("scaleMin"), kladde::scaleMin(m.kind, line)},
            {QStringLiteral("updatedAt"), m.updatedAt},
        };
    }
}
