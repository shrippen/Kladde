#include "syncbridge.h"
#include "syncbridge_fake.h"

// SyncBridge's platform side for tests: available like on Android, records instead of JNI.

void SyncBridge::platformInit()
{
    applyLimits(FakeSync::limits);
}

bool SyncBridge::available() const
{
    return true;
}

QString SyncBridge::reason() const
{
    return {};
}

void SyncBridge::storeInterval()
{
}

void SyncBridge::storeBackfill()
{
}

void SyncBridge::configure(const QString &server, const QString &deviceId, Start start)
{
    if (start == Start::Fresh) {
        ++FakeSync::queueDrops;
    }
    FakeSync::server = server;
    FakeSync::device = deviceId;
    m_configured = true;
    Q_EMIT changed();
}

void SyncBridge::forget()
{
    ++FakeSync::forgets;
    FakeSync::server.clear();
    FakeSync::device.clear();
    m_configured = false;
    Q_EMIT changed();
}

void SyncBridge::requestPermissions()
{
}

void SyncBridge::requestNotifications()
{
}

void SyncBridge::startSync()
{
    ++FakeSync::syncs;
}

void SyncBridge::readAgain()
{
    ++FakeSync::readAgains;
}

void SyncBridge::resync()
{
}

void SyncBridge::refresh()
{
    ++FakeSync::refreshes;
    applyStatus(FakeSync::status, FakeSync::permissions);
}

void SyncBridge::loadApps()
{
    ++FakeSync::appLoads;
    applyApps(FakeSync::apps);
}

void SyncBridge::storeOrder(Ranked kind, const QStringList &apps)
{
    FakeSync::orders[keyOf(kind)] = apps;
}
