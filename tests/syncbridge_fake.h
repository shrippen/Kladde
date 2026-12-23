#pragma once

#include <QByteArray>
#include <QHash>
#include <QStringList>
#include <QString>

// What the app asked of the background sync (tests/syncbridge_fake.cpp, the platform side
// of SyncBridge in tests): the sync is available and remembers the last configuration.
namespace FakeSync {

inline int forgets = 0;
inline QString server;
inline QString device;
// What KladdeSync's statusJson and permissionsJson answer; refresh() reads them.
inline QByteArray status;
inline QByteArray permissions;
// What limitsJson answers, not the module's numbers: the app has none of its own.
inline QByteArray limits = R"({"interval": {"min": 20, "max": 200, "step": 20}, "backfill": {"min": 2, "max": 90}})";
inline int refreshes = 0;
inline int syncs = 0;
inline int readAgains = 0;
// Queues of an earlier session dropped at configure (a fresh sign-in).
inline int queueDrops = 0;
// What appsJson answers, and the orders stored per kind ("sleep" → app ids).
inline QByteArray apps;
inline int appLoads = 0;
inline QHash<QString, QStringList> orders;

} // namespace FakeSync
