#include "syncbridge.h"

#include "errors.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

// How often the status is read again while a sync runs.
constexpr int WatchMs = 2000;

// The days are tapped up one by one; asking opens the queue's database.
constexpr int DaysStandMs = 500;

// appsJson's key per kind (KladdeSync's Ranked.key).
const QHash<SyncBridge::Ranked, QString> RankedKeys = {
    {SyncBridge::Ranked::Sleep, QStringLiteral("sleep")},
    {SyncBridge::Ranked::Workouts, QStringLiteral("workouts")},
    {SyncBridge::Ranked::Readings, QStringLiteral("readings")},
};

} // namespace

// What every platform shares; the platform side is in syncbridge_android.cpp (JNI into
// de.arianw.kladde.sync.KladdeSync) and syncbridge_none.cpp.

SyncBridge::SyncBridge(QObject *parent)
    : QObject(parent)
{
    m_watch.setSingleShot(true);
    m_watch.setInterval(WatchMs);
    connect(&m_watch, &QTimer::timeout, this, &SyncBridge::refresh);
    m_again.setSingleShot(true);
    m_again.setInterval(DaysStandMs);
    connect(&m_again, &QTimer::timeout, this, &SyncBridge::readAgain);
    platformInit();
}

#ifdef KLADDE_DEMO
void SyncBridge::showDemo(const QDateTime &lastRun, const QDateTime &lastSuccess, int uploaded, int pending, const QByteArray &apps,
                          const QByteArray &settings)
{
    applyLimits(settings);
    const QJsonObject values = QJsonDocument::fromJson(settings).object();
    m_interval = values.value(QLatin1String("interval")).toObject().value(QLatin1String("value")).toInt();
    m_backfill = values.value(QLatin1String("backfill")).toObject().value(QLatin1String("value")).toInt();

    m_demo = true;
    m_configured = true;
    m_permitted = true;
    m_complete = true;
    m_notifies = true;
    m_lastRun = lastRun;
    m_lastSuccess = lastSuccess;
    m_uploaded = uploaded;
    m_pending = pending;
    applyApps(apps);
    Q_EMIT changed();
}
#endif

void SyncBridge::setIntervalMinutes(int minutes)
{
    minutes = std::clamp(minutes, m_intervalLimits.min, m_intervalLimits.max);
    if (minutes == m_interval)
        return;
    m_interval = minutes;
    if (!m_demo)
        storeInterval();
    Q_EMIT changed();
}

void SyncBridge::setBackfillDays(int days)
{
    days = std::clamp(days, m_backfillLimits.min, m_backfillLimits.max);
    if (days == m_backfill)
        return;
    m_backfill = days;
    if (!m_demo)
        storeBackfill();
    Q_EMIT changed();
}

void SyncBridge::syncNow()
{
    if (m_again.isActive()) {
        m_again.stop();
        readAgain();
    }
    startSync();
    refresh();
}

void SyncBridge::readBack(int days)
{
    if (days == m_backfill) {
        return;
    }
    setBackfillDays(days);
    m_again.start();
}

void SyncBridge::applyStatus(const QByteArray &status, const QByteArray &permissions)
{
    const QJsonObject s = QJsonDocument::fromJson(status).object();
    const QJsonObject p = QJsonDocument::fromJson(permissions).object();
    m_lastRun = QDateTime::fromString(s.value(QLatin1String("lastRun")).toString(), Qt::ISODateWithMs);
    m_lastSuccess = QDateTime::fromString(s.value(QLatin1String("lastSuccess")).toString(), Qt::ISODateWithMs);
    m_lastError = Errors::describeSync(s.value(QLatin1String("lastError")).toString());
    m_uploaded = s.value(QLatin1String("uploaded")).toInt();
    m_pending = s.value(QLatin1String("pending")).toInt();
    m_running = s.value(QLatin1String("running")).toBool();
    applyKinds(s.value(QLatin1String("kinds")).toArray());
    m_notifies = p.value(QLatin1String("notifications")).toBool();
    // The required kinds or nothing; an optional kind left out is read once allowed.
    m_permitted = p.value(QLatin1String("available")).toBool()
        && p.value(QLatin1String("missing")).toArray().isEmpty();
    m_complete = m_permitted && p.value(QLatin1String("optional")).toArray().isEmpty();

    // Allowed more or less (back from Health Connect's screen): other apps to order. The
    // first status after the start only notes it; More reads the apps when shown.
    QStringList granted;
    for (const QJsonValue &g : p.value(QLatin1String("granted")).toArray()) {
        granted << g.toString();
    }
    const bool grantsChanged = m_granted && *m_granted != granted;
    m_granted = granted;
    if (grantsChanged) {
        loadApps();
    }

    // The background job writes its status into its own database and tells no one: while it
    // runs, read again until it is done.
    if (m_running) {
        m_watch.start();
    }
    Q_EMIT changed();
    Q_EMIT refreshed(s.contains(QLatin1String("pending")) ? Queue::Read : Queue::Unreadable);
}

void SyncBridge::applyKinds(const QJsonArray &kinds)
{
    m_silent.clear();
    m_kinds.clear();
    for (const QJsonValue &k : kinds) {
        QVariantMap kind = k.toObject().toVariantMap();
        const auto seen = QStringLiteral("lastSeen");
        kind[seen] = QDateTime::fromString(kind.value(seen).toString(), Qt::ISODateWithMs);
        kind[QStringLiteral("error")] = Errors::describeSync(kind.value(QStringLiteral("error")).toString());
        if (kind.value(QStringLiteral("silent")).toBool()) {
            m_silent << kind.value(QStringLiteral("kind")).toString();
        }
        m_kinds << kind;
    }
}

QString SyncBridge::keyOf(Ranked kind)
{
    return RankedKeys.value(kind);
}

void SyncBridge::moveApp(Ranked kind, int from, int to)
{
    QVariantList apps = m_apps.value(kind);
    if (from < 0 || from >= apps.size() || to < 0 || to >= apps.size() || from == to) {
        return;
    }
    apps.move(from, to);
    m_apps[kind] = apps;

    QStringList order;
    for (const QVariant &a : apps) {
        order << a.toMap().value(QStringLiteral("app")).toString();
    }
    storeOrder(kind, order);
    Q_EMIT appsChanged();
}

void SyncBridge::applyApps(const QByteArray &apps)
{
    // {"sleep": [{"app": "coredevices.coreapp", "label": "Pebble"}, …], "workouts": […], "readings": […]}
    const QJsonObject o = QJsonDocument::fromJson(apps).object();
    m_apps.clear();
    for (const Ranked kind : RankedKeys.keys()) {
        m_apps[kind] = o.value(keyOf(kind)).toArray().toVariantList();
    }
    Q_EMIT appsChanged();
}

void SyncBridge::applyLimits(const QByteArray &limits)
{
    // {"interval": {"min": 15, "max": 1440, "step": 15}, "backfill": {"min": 1, "max": 365}}
    const QJsonObject o = QJsonDocument::fromJson(limits).object();
    const auto read = [&o](QLatin1String key, Limits &into) {
        const QJsonObject l = o.value(key).toObject();
        into.min = l.value(QLatin1String("min")).toInt(into.min);
        into.max = l.value(QLatin1String("max")).toInt(into.max);
        into.step = l.value(QLatin1String("step")).toInt(into.step);
    };
    read(QLatin1String("interval"), m_intervalLimits);
    read(QLatin1String("backfill"), m_backfillLimits);
}
