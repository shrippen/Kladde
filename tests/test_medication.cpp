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
        const QList<Dose> today = dosesOfToday({of(5, DoseState::Overdue), of(3, DoseState::Taken), of(2, DoseState::Overdue), of(-8, DoseState::Upcoming), of(-24, DoseState::Upcoming)}, now);
        QCOMPARE(today.size(), 2);
        QCOMPARE(today[0].at, now.addSecs(-2 * 3600));
        QCOMPARE(today[1].at, now.addSecs(8 * 3600));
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
