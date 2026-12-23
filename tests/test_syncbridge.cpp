#include "syncbridge.h"
#include "syncbridge_fake.h"

#include <QTest>
#include <QTimeZone>

// The status the app shows follows a sync under way to its end, without the page being
// opened again (seen on the phone, 1.11.2026: "Health Connect: …Exception" from the run
// before the permissions stayed on screen after the next run had uploaded 3487 entries).
class TestSyncBridge : public QObject
{
    Q_OBJECT

    static constexpr auto Permitted = R"({"available": true, "missing": []})";
    static constexpr auto Running = R"({"running": true, "lastError": "HealthConnectException"})";
    static constexpr auto Done = R"({"running": false, "lastError": null, "uploaded": 3487})";
    static constexpr int Uploaded = 3487;

private Q_SLOTS:
    void init()
    {
        FakeSync::refreshes = 0;
        FakeSync::syncs = 0;
        FakeSync::permissions = Permitted;
    }

    void aRunningSyncIsWatchedUntilItEnds()
    {
        FakeSync::status = Running;
        SyncBridge sync;
        sync.refresh();
        QVERIFY(sync.property("running").toBool());
        QCOMPARE(sync.lastError(), QStringLiteral("HealthConnectException"));

        FakeSync::status = Done;
        QTRY_COMPARE(sync.uploaded(), Uploaded);
        QVERIFY(!sync.property("running").toBool());
        QVERIFY(sync.lastError().isEmpty());

        // Done: no more asking.
        const int asked = FakeSync::refreshes;
        QTest::qWait(3000);
        QCOMPARE(FakeSync::refreshes, asked);
    }

    void eachKindSaysHowItStands()
    {
        FakeSync::status = R"({"kinds": [
            {"kind": "steps", "lastSeen": "2001-03-05T06:30:00Z", "waiting": 0, "error": null, "silent": true},
            {"kind": "bloodPressure", "lastSeen": null, "waiting": 2, "error": "HTTP 422", "silent": false}]})";
        FakeSync::permissions = R"({"available": true, "missing": [], "notifications": true})";
        SyncBridge sync;
        sync.refresh();
        QVERIFY(sync.notifies());
        QCOMPARE(sync.silentKinds(), QStringList{QStringLiteral("steps")});
        const QVariantMap steps = sync.kinds().value(0).toMap();
        QCOMPARE(steps.value(QStringLiteral("lastSeen")).toDateTime(), QDateTime(QDate(2001, 3, 5), QTime(6, 30), QTimeZone::utc()));
        QVERIFY(steps.value(QStringLiteral("error")).toString().isEmpty());
        const QVariantMap pressure = sync.kinds().value(1).toMap();
        QVERIFY(!pressure.value(QStringLiteral("lastSeen")).toDateTime().isValid());
        QCOMPARE(pressure.value(QStringLiteral("waiting")).toInt(), 2);
        QCOMPARE(pressure.value(QStringLiteral("error")).toString(), QStringLiteral("HTTP 422"));
    }

    // The days chosen after the sign-in come late: a run since then read back the usual ones.
    void otherDaysReadEverythingAgain()
    {
        FakeSync::readAgains = 0;
        FakeSync::syncs = 0;
        SyncBridge sync;
        sync.readBack(sync.backfillDays());
        QCOMPARE(FakeSync::readAgains, 0);

        // Tapped up day by day: the queue's database is asked once, when it is over.
        for (int days = 31; days <= 90; ++days) {
            sync.readBack(days);
        }
        QCOMPARE(sync.backfillDays(), 90);
        QCOMPARE(FakeSync::readAgains, 0);
        QTRY_COMPARE(FakeSync::readAgains, 1);
        QCOMPARE(FakeSync::syncs, 0); // the page starts it, or the next run in the background

        // Or before the run that is asked for.
        sync.readBack(7);
        sync.syncNow();
        QCOMPARE(FakeSync::readAgains, 2);
        QCOMPARE(FakeSync::syncs, 1);
        QTest::qWait(700);
        QCOMPARE(FakeSync::readAgains, 2);
    }

    void syncNowShowsTheRun()
    {
        FakeSync::status = Running;
        SyncBridge sync;
        sync.syncNow();
        QCOMPARE(FakeSync::syncs, 1);
        QVERIFY(FakeSync::refreshes > 0);
        QTRY_VERIFY(sync.property("running").toBool());

        FakeSync::status = Done;
        QTRY_COMPARE(sync.uploaded(), Uploaded);
    }

    void anOptionalKindLeftOutStillSyncs()
    {
        // Weight not allowed: the watch's data still goes, the app offers the rest.
        FakeSync::status = Done;
        FakeSync::permissions = R"({"available": true, "missing": [], "optional": ["android.permission.health.READ_WEIGHT"]})";
        SyncBridge sync;
        sync.refresh();
        QVERIFY(sync.property("permitted").toBool());
        QVERIFY(!sync.property("complete").toBool());

        FakeSync::permissions = Permitted;
        sync.refresh();
        QVERIFY(sync.property("complete").toBool());
    }

    void theFirstStatusReadsNoApps()
    {
        // Each start read every app's sessions of the backfill window, More opened or not
        // (review of #17): the first status only notes what is granted.
        FakeSync::status = Done;
        FakeSync::permissions = R"({"available": true, "missing": [], "granted": ["READ_SLEEP"]})";
        const int loads = FakeSync::appLoads;
        SyncBridge sync;
        sync.refresh();
        QCOMPARE(FakeSync::appLoads, loads);
    }

    void aNewPermissionReadsTheAppsAgain()
    {
        // Only "Training" allowed of the optional kinds: neither permitted nor complete
        // changes, the training apps must still show (review of #17).
        FakeSync::status = Done;
        FakeSync::permissions = R"({"available": true, "missing": [], "granted": ["READ_SLEEP"], "optional": ["READ_EXERCISE", "READ_WEIGHT"]})";
        SyncBridge sync;
        sync.refresh();
        const int loads = FakeSync::appLoads;

        FakeSync::permissions = R"({"available": true, "missing": [], "granted": ["READ_EXERCISE", "READ_SLEEP"], "optional": ["READ_WEIGHT"]})";
        sync.refresh();
        QCOMPARE(FakeSync::appLoads, loads + 1);

        // The same again: nothing new to read.
        sync.refresh();
        QCOMPARE(FakeSync::appLoads, loads + 1);
    }

    void aMovedAppIsStoredInItsOrder()
    {
        FakeSync::apps = R"({"sleep": [{"app": "coredevices.coreapp", "label": "Pebble"},
                                       {"app": "com.urbandroid.sleep", "label": "Sleep"}],
                             "workouts": [{"app": "com.freeletics.lite", "label": "Freeletics"}],
                             "readings": [{"app": "com.example.scale", "label": "Scale"}]})";
        SyncBridge sync;
        sync.loadApps();
        QCOMPARE(sync.sleepApps().size(), 2);
        QCOMPARE(sync.workoutApps().size(), 1);
        QCOMPARE(sync.readingApps().size(), 1);

        sync.moveApp(SyncBridge::Ranked::Sleep, 1, 0);
        QCOMPARE(FakeSync::orders.value(QStringLiteral("sleep")),
                 QStringList({QStringLiteral("com.urbandroid.sleep"), QStringLiteral("coredevices.coreapp")}));
        QCOMPARE(sync.sleepApps().first().toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Sleep"));

        // Past the end: nothing moves, nothing stored.
        sync.moveApp(SyncBridge::Ranked::Workouts, 0, 1);
        QVERIFY(!FakeSync::orders.contains(QStringLiteral("workouts")));
    }
};

QTEST_GUILESS_MAIN(TestSyncBridge)
#include "test_syncbridge.moc"
