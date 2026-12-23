#include "medication.h"

#include <QJsonDocument>
#include <QTest>

using namespace kladde;

class TestMedication : public QObject
{
    Q_OBJECT

    static QJsonDocument json(const char *text) { return QJsonDocument::fromJson(text); }
    static QDateTime at(const QString &time) { return QDateTime::fromString(QStringLiteral("2001-03-05T%1:00.000Z").arg(time), Qt::ISODateWithMs); }

    // Planned at 08:00 UTC, on time from 07:00 to 09:00, missed after 12:00.
    static Dose dose(DoseState state)
    {
        Dose d;
        d.medication = QStringLiteral("a");
        d.at = at(QStringLiteral("08:00"));
        d.dueAt = at(QStringLiteral("07:00"));
        d.overdueSince = at(QStringLiteral("09:00"));
        d.missedAfter = at(QStringLiteral("12:00"));
        d.state = state;
        return d;
    }

private Q_SLOTS:
    // The rules of HealthLog (attribution.ts, existing-row-slot.ts).
    void aCorrectedTakeFindsItsDose_data()
    {
        QTest::addColumn<QString>("taken");
        QTest::addColumn<QString>("own");
        QTest::addColumn<bool>("wasTaken");
        QTest::addColumn<QString>("expected"); // empty: none of the plan
        QTest::newRow("in its window") << "07:30" << "08:00" << true << "08:00";
        QTest::newRow("an hour before it") << "06:00" << "08:00" << true << "08:00";
        QTest::newRow("earlier still") << "05:59" << "08:00" << true << "";
        QTest::newRow("late") << "10:30" << "08:00" << true << "08:00";
        QTest::newRow("on the edge of two: the later") << "11:00" << "08:00" << true << "12:00";
        QTest::newRow("not before the end of the one before") << "16:30" << "12:00" << true << "12:00";
        QTest::newRow("after that one: early for the next") << "17:30" << "12:00" << true << "19:00";
        QTest::newRow("in no window: its own") << "23:00" << "19:00" << true << "19:00";
        QTest::newRow("was skipped: its own first") << "12:30" << "08:00" << false << "08:00";
        QTest::newRow("was skipped, taken early") << "06:30" << "08:00" << false << "08:00";
        QTest::newRow("five minutes ahead: its own") << "13:55" << "14:00" << false << "14:00";
        QTest::newRow("another medication's window") << "03:00" << "08:00" << true << "";
    }

    void aCorrectedTakeFindsItsDose()
    {
        QFETCH(QString, taken);
        QFETCH(QString, own);
        QFETCH(bool, wasTaken);
        QFETCH(QString, expected);
        const auto at = [](const QString &clock) {
            return clock.isEmpty() ? QDateTime() : QDateTime(QDate(2001, 3, 5), QTime::fromString(clock, QStringLiteral("HH:mm")), QTimeZone::UTC);
        };
        const auto dose = [&at](const char *medication, const char *slot, const char *due, const char *overdue, const char *missed) {
            Dose d;
            d.medication = QLatin1String(medication);
            d.at = at(QLatin1String(slot));
            d.dueAt = at(QLatin1String(due));
            d.overdueSince = at(QLatin1String(overdue));
            d.missedAfter = at(QLatin1String(missed));
            return d;
        };
        const QList<Dose> plan{dose("a", "08:00", "07:00", "09:00", "11:00"), dose("a", "12:00", "11:00", "13:00", "17:00"),
                               dose("a", "19:00", "18:00", "20:00", "22:00"), dose("b", "03:00", "02:00", "04:00", "05:00")};
        Intake change;
        change.medication = QStringLiteral("a");
        change.slot = at(own);
        change.at = at(taken);
        QCOMPARE(slotAfterChange(change, wasTaken, plan), at(expected));
    }

    void theListHasActiveOnesFirst()
    {
        const QList<Medication> list = parseMedications(json(R"([
            {"id": "a", "name": "Old", "dose": "1", "active": false},
            {"id": "b", "name": "Ramipril", "dose": "5 mg", "active": true, "asNeeded": false,
             "lastTakenAt": "2001-03-05T07:05:00.000Z", "nextDueAt": "2001-03-06T07:00:00.000Z",
             "stockDosesRemaining": 9, "runwayDays": 9, "lowStockTriggerDays": 10},
            {"id": "c", "name": "Ibuprofen", "dose": "400 mg", "active": true, "asNeeded": true,
             "lastTakenAt": null, "nextDueAt": null, "stockDosesRemaining": null, "runwayDays": null},
            {"id": "", "name": "nothing"}])").array());
        QCOMPARE(list.size(), 3);
        QCOMPARE(list[0].name, QStringLiteral("Ramipril"));
        QCOMPARE(list[0].lastTakenAt, QDateTime::fromString(QStringLiteral("2001-03-05T07:05:00.000Z"), Qt::ISODateWithMs));
        QCOMPARE(list[0].daysLeft, 9);
        QVERIFY(list[0].runsLow);
        QVERIFY(list[1].asNeeded);
        QVERIFY(!list[1].nextDueAt.isValid());
        QVERIFY(!list[1].daysLeft);
        QVERIFY(!list[1].runsLow);
        QVERIFY(!list[2].active);
    }

    void dosesStandByTime()
    {
        const QList<Dose> doses = parseDoses(json(R"({"medications": [
            {"medicationId": "a", "slots": [{"slotInstant": "2001-03-05T18:00:00.000Z", "state": "upcoming"}]},
            {"medicationId": "b", "slots": [
                {"slotInstant": "2001-03-05T08:00:00.000Z", "state": "taken", "takenLate": true, "takenAt": "2001-03-05T10:00:00.000Z"},
                {"slotInstant": "2001-03-05T12:00:00.000Z", "state": "something new"}]}]})").object()).doses;
        QCOMPARE(doses.size(), 2);
        QCOMPARE(doses[0].medication, QStringLiteral("b"));
        QCOMPARE(doses[0].state, DoseState::Taken);
        QVERIFY(doses[0].takenLate);
        QVERIFY(doses[0].takenAt.isValid());
        QCOMPARE(doses[1].medication, QStringLiteral("a"));
    }

    void anOpenDoseMovesWithTheClock_data()
    {
        QTest::addColumn<DoseState>("answered");
        QTest::addColumn<QString>("now");
        QTest::addColumn<DoseState>("state");
        QTest::newRow("before") << DoseState::Upcoming << "06:59" << DoseState::Upcoming;
        QTest::newRow("due") << DoseState::Upcoming << "07:00" << DoseState::Due;
        QTest::newRow("still on time") << DoseState::Due << "09:00" << DoseState::Due;
        QTest::newRow("late") << DoseState::Due << "09:01" << DoseState::Overdue;
        QTest::newRow("last minute") << DoseState::Overdue << "12:00" << DoseState::Overdue;
        QTest::newRow("missed") << DoseState::Upcoming << "12:01" << DoseState::Missed;
        QTest::newRow("taken stays") << DoseState::Taken << "12:01" << DoseState::Taken;
        QTest::newRow("skipped stays") << DoseState::Skipped << "08:00" << DoseState::Skipped;
        QTest::newRow("closed by HealthLog") << DoseState::Missed << "08:00" << DoseState::Missed;
    }
    void anOpenDoseMovesWithTheClock()
    {
        QFETCH(DoseState, answered);
        QFETCH(QString, now);
        QTEST(stateAt(dose(answered), at(now)), "state");
    }

    // Yesterday's evening dose may still count past midnight; what is over from then does not stand here.
    void todayKeepsWhatIsStillOpen()
    {
        const QDateTime now(QDate(2001, 3, 6), QTime(0, 30));
        const auto of = [&now](int hoursAgo, DoseState state) {
            Dose d;
            d.at = now.addSecs(-hoursAgo * 3600);
            d.dueAt = d.at;
            d.overdueSince = d.at.addSecs(3600);
            d.missedAfter = d.at.addSecs(4 * 3600);
            d.state = state;
            return d;
        };
        QVERIFY(!standsToday(of(5, DoseState::Overdue), now)); // missed by now
        QVERIFY(!standsToday(of(3, DoseState::Taken), now));
        QVERIFY(standsToday(of(2, DoseState::Overdue), now));
        QVERIFY(standsToday(of(-8, DoseState::Upcoming), now));
        QVERIFY(!standsToday(of(-24, DoseState::Upcoming), now));
    }

    void whatCanStillBeRecorded()
    {
        QVERIFY(canRecord(dose(DoseState::Upcoming), at(QStringLiteral("02:00"))));
        QVERIFY(!canRecord(dose(DoseState::Upcoming), at(QStringLiteral("01:59"))));
        QVERIFY(canRecord(dose(DoseState::Missed), at(QStringLiteral("20:00"))));
        QVERIFY(!canRecord(dose(DoseState::Taken), at(QStringLiteral("08:00"))));
        QVERIFY(!canRecord(dose(DoseState::Skipped), at(QStringLiteral("08:00"))));
    }

    void anIntakeNamesItsDose_data()
    {
        QTest::addColumn<bool>("planned");
        QTest::addColumn<bool>("skipped");
        QTest::addColumn<QString>("time");
        QTest::addColumn<QString>("body");
        const auto row = [](const char *name) -> QTestData & { return QTest::newRow(name); };
        row("late") << true << false << "10:00" << R"({"idempotencyKey":"k","scheduledFor":"2001-03-05T08:00:00.000Z","takenAt":"2001-03-05T10:00:00.000Z"})";
        row("in its window") << true << false << "07:00" << R"({"idempotencyKey":"k","scheduledFor":"2001-03-05T08:00:00.000Z","takenAt":"2001-03-05T07:00:00.000Z"})";
        row("before its window") << true << false << "06:59" << R"({"forceSlotInstant":"2001-03-05T08:00:00.000Z","idempotencyKey":"k","takenAt":"2001-03-05T06:59:00.000Z"})";
        row("skipped") << true << true << "06:00" << R"({"idempotencyKey":"k","scheduledFor":"2001-03-05T08:00:00.000Z","skipped":true})";
        row("as needed") << false << false << "10:00" << R"({"idempotencyKey":"k","takenAt":"2001-03-05T10:00:00.000Z"})";
    }
    void anIntakeNamesItsDose()
    {
        QFETCH(bool, planned);
        QFETCH(bool, skipped);
        QFETCH(QString, time);
        const Dose d = planned ? dose(DoseState::Due) : Dose();
        const OutboxCall call = intakeCall({QStringLiteral("a"), d.at, d.dueAt, at(time), skipped ? Intake::What::Skipped : Intake::What::Taken}, QStringLiteral("k"));
        QCOMPARE(call.path, QStringLiteral("/api/medications/a/intake"));
        QTEST(QString::fromUtf8(QJsonDocument(call.body.toObject()).toJson(QJsonDocument::Compact)), "body");
    }

    void aTimeNotYetReachedWasYesterday()
    {
        const QDateTime now(QDate(2001, 3, 6), QTime(0, 30));
        QCOMPARE(lastTimeAt(QTime(0, 30), now), now);
        QCOMPARE(lastTimeAt(QTime(22, 10), now), QDateTime(QDate(2001, 3, 5), QTime(22, 10)));
    }

    void adherenceNeedsAPlan()
    {
        const auto taken = parseAdherence(json(R"([
            {"medicationId": "a", "applicable": true, "compliance7": {"taken": 0, "missed": 0, "rate": 0}, "compliance30": {"totalExpected": 20, "taken": 19, "missed": 1, "rate": 95}},
            {"medicationId": "b", "applicable": false, "compliance7": {"taken": 0, "missed": 7, "rate": 0}},
            {"medicationId": "c", "applicable": true, "compliance7": {"totalExpected": 7, "taken": 0, "skipped": 7, "missed": 0, "rate": 100}}])").array());
        QCOMPARE(taken.size(), 2);
        // All skipped: HealthLog's 100 stands for nothing taken.
        QVERIFY(!taken[QStringLiteral("c")].week);
        QVERIFY(!taken[QStringLiteral("a")].week);
        QCOMPARE(taken[QStringLiteral("a")].month, 95);
    }
};

QTEST_GUILESS_MAIN(TestMedication)
#include "test_medication.moc"
