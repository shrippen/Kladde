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
    // Which dose a corrected one is then, only HealthLog knows: it names no plan of a dose. What it
    // could be is unsure; its own is open where HealthLog cannot keep it (attribution.ts).
    void aCorrectionLeavesDosesUnsure_data()
    {
        QTest::addColumn<QString>("taken");
        QTest::addColumn<QString>("own");
        QTest::addColumn<QString>("unsure"); // the times planned
        QTest::addColumn<QString>("open");
        QTest::newRow("minutes") << "08:10" << "08:00" << "08:00" << "";
        QTest::newRow("an hour before the window") << "06:00" << "08:00" << "08:00" << "";
        QTest::newRow("earlier still") << "05:59" << "08:00" << "" << "08:00";
        QTest::newRow("late, and early for the next") << "10:30" << "08:00" << "08:00 12:00" << "";
        QTest::newRow("another dose's time") << "19:00" << "08:00" << "08:00 19:00" << "";
        QTest::newRow("before its own, in another's") << "14:00" << "19:00" << "12:00" << "19:00";
    }

    void aCorrectionLeavesDosesUnsure()
    {
        QFETCH(QString, taken);
        QFETCH(QString, own);
        QFETCH(QString, unsure);
        QFETCH(QString, open);
        const auto planned = [](const char *medication, const char *slot, const char *due, const char *missed) {
            Dose d;
            d.medication = QLatin1String(medication);
            d.at = at(QLatin1String(slot));
            d.dueAt = at(QLatin1String(due));
            d.overdueSince = d.at;
            d.missedAfter = at(QLatin1String(missed));
            return d;
        };
        const QList<Dose> plan{planned("a", "08:00", "07:00", "11:00"), planned("a", "12:00", "11:00", "17:00"), planned("a", "19:00", "18:00", "22:00"), planned("b", "08:01", "02:00", "23:00")};
        Intake change;
        change.medication = QStringLiteral("a");
        change.slot = at(own);
        change.at = at(taken);
        const auto those = [&](Corrected as) {
            QStringList out;
            for (const Dose &d : plan) {
                if (corrected(d, change) == as) {
                    out << d.at.toString(QStringLiteral("HH:mm"));
                }
            }
            return out.join(QLatin1Char(' '));
        };
        QCOMPARE(those(Corrected::Unsure), unsure);
        QCOMPARE(those(Corrected::Open), open);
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

    // How much a dose takes off is named only where it is the same at all times.
    void whatADoseTakesOff()
    {
        const QList<Medication> list = parseMedications(json(R"([
            {"id": "a", "name": "A", "unitsPerDose": 1.5, "schedules": [{"unitsPerDose": null}]},
            {"id": "b", "name": "B", "unitsPerDose": 1, "schedules": [{"unitsPerDose": null}, {"unitsPerDose": 2}]},
            {"id": "c", "name": "C"}])").array());
        QCOMPARE(list.size(), 3);
        QCOMPARE(list[0].perDose, std::optional(1.5));
        QVERIFY(!list[1].perDose);
        QVERIFY(!list[2].perDose);
    }

    void aMonthOfDosesIsRead()
    {
        QCOMPARE(doseHistoryPath(QStringLiteral("m"), QDate(2001, 2, 17)),
                 QStringLiteral("/api/medications/m/dose-history?from=%1&to=%2").arg(utc(QDate(2001, 2, 1).startOfDay()), utc(QDate(2001, 2, 28).endOfDay())));
        const QList<PastDose> doses = parseDoseHistory(json(R"({"rows": [
            {"kind": "slot", "at": "2001-02-05T08:00:00.000Z", "state": "taken", "takenLate": true, "intake": {"id": "i1", "takenAt": "2001-02-05T10:00:00.000Z"}},
            {"kind": "slot", "at": "2001-02-06T08:00:00.000Z", "state": "missed", "takenLate": false, "intake": null},
            {"kind": "ad_hoc", "at": "2001-02-07T09:00:00.000Z", "state": null, "takenLate": false, "intake": {"id": "i2", "takenAt": "2001-02-07T09:00:00.000Z"}},
            {"kind": "ad_hoc", "at": "2001-02-08T09:00:00.000Z", "state": null, "takenLate": false, "intake": {"id": "i3", "takenAt": null, "skipped": true, "autoMissed": false}},
            {"kind": "ad_hoc", "at": "2001-02-09T09:00:00.000Z", "state": null, "takenLate": false, "intake": {"id": "i4", "takenAt": null, "skipped": false, "autoMissed": true}},
            {"kind": "slot", "at": "2001-02-10T08:00:00.000Z", "state": "taken", "takenLate": true, "intake": {"id": "i5", "takenAt": "2001-02-10T05:00:00.000Z"}}]})").object());
        QCOMPARE(doses.size(), 6);
        QCOMPARE(doses[0].id, QStringLiteral("i1"));
        QVERIFY(doses[0].late && doses[0].planned && doses[0].takenAt.isValid());
        QCOMPARE(doses[1].state, DoseState::Missed);
        QVERIFY(doses[1].id.isEmpty() && !doses[1].takenAt.isValid());
        QVERIFY(!doses[2].planned);
        QCOMPARE(doses[2].state, DoseState::Taken);
        QCOMPARE(doses[3].state, DoseState::Skipped);
        QCOMPARE(doses[4].state, DoseState::Missed);
        QVERIFY(!doses[5].late); // before its time: HealthLog says late of that too
    }

    void aTimeReachesTheDosesAroundIt_data()
    {
        QTest::addColumn<QStringList>("planned");
        QTest::addColumn<QString>("time");
        QTest::addColumn<QList<qsizetype>>("could");
        const QStringList daily{QStringLiteral("05T08:00"), QStringLiteral("05T20:00"), QStringLiteral("06T08:00")};
        const QStringList weekly{QStringLiteral("01T08:00"), QStringLiteral("08T08:00")};
        QTest::newRow("daily, between two") << daily << "05T19:00" << QList<qsizetype>{0, 1};
        QTest::newRow("daily, not the next day's") << daily << "05T21:00" << QList<qsizetype>{1};
        QTest::newRow("daily, past midnight") << daily << "06T02:59" << QList<qsizetype>{1, 2};
        QTest::newRow("daily, over") << daily << "07T03:01" << QList<qsizetype>{};
        QTest::newRow("weekly, a day early") << weekly << "07T07:00" << QList<qsizetype>{0, 1};
        QTest::newRow("weekly, earlier") << weekly << "07T06:59" << QList<qsizetype>{0};
        QTest::newRow("weekly, late") << weekly << "14T08:00" << QList<qsizetype>{1};
        QTest::newRow("weekly, over") << weekly << "14T08:01" << QList<qsizetype>{};
        QTest::newRow("a single one") << QStringList{QStringLiteral("08T20:00")} << "08T00:00" << QList<qsizetype>{0};
    }
    void aTimeReachesTheDosesAroundIt()
    {
        QFETCH(QStringList, planned);
        QFETCH(QString, time);
        const auto when = [](const QString &t) { return QDateTime::fromString(QStringLiteral("2001-03-%1").arg(t), Qt::ISODate); };
        QList<PastDose> doses;
        for (const QString &t : planned) {
            doses << PastDose{{}, when(t)};
        }
        doses << PastDose{{}, when(time), false}; // beside the plan: never one of them
        QTEST(dosesAround(doses, when(time)), "could");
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

    // HealthLog says late of a dose taken long before its time too.
    void anEarlyDoseIsNotLate()
    {
        const QList<Dose> doses = parseDoses(json(R"({"medications": [{"medicationId": "b", "slots": [
            {"slotInstant": "2001-03-05T08:00:00.000Z", "state": "taken", "takenLate": true, "takenAt": "2001-03-05T05:00:00.000Z"}]}]})").object()).doses;
        QCOMPARE(doses.size(), 1);
        QVERIFY(!doses[0].takenLate);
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

    // LF-54: only what differs is sent, and HealthLog's words are read again from the queue.
    void aChangeSendsWhatDiffers()
    {
        using Change = MedicationChange;
        const auto listed = [](const QByteArray &more) {
            return parseMedications(QJsonDocument::fromJson(R"([{"id": "a", "name": "Ramipril", "dose": "5 mg", "startsOn": "2001-03-01")" + more + "}]").array()).value(0);
        };
        const Medication m = listed("");
        const QDate last(2001, 3, 9);
        Change wanted{QStringLiteral("a"), QStringLiteral("Ramipril"), QStringLiteral("10 mg"), Change::Run::Resumed, last};
        QCOMPARE(wanted.against(m).body(), QJsonObject({{QStringLiteral("dose"), QStringLiteral("10 mg")}, {QStringLiteral("endsOn"), QStringLiteral("2001-03-09")}}));
        const OutboxCall call = changeMedicationCall(wanted.against(m));
        QCOMPARE(call.verb, OutboxCall::Verb::Put);
        QCOMPARE(call.path, QStringLiteral("/api/medications/a"));
        QCOMPARE(Change::fromBody(QStringLiteral("a"), wanted.body()).body(), wanted.body());

        // No end any more is something else than nothing said of it.
        wanted = {QStringLiteral("a"), {}, {}, {}, QDate()};
        QVERIFY(wanted.against(m).body().isEmpty());
        const QJsonObject open = wanted.against(listed(R"(, "endsOn": "2001-03-09")")).body();
        QVERIFY(open.value(QStringLiteral("endsOn")).isNull() && open.contains(QStringLiteral("endsOn")));
        QVERIFY(Change::fromBody(QStringLiteral("a"), open).lastDay == QDate());

        QCOMPARE((Change{QStringLiteral("a"), QString(), {}, {}, {}}).fault(m), Change::Fault::NameMissing);
        QCOMPARE((Change{QStringLiteral("a"), {}, QString(), {}, {}}).fault(m), Change::Fault::DoseMissing);
        QCOMPARE((Change{QStringLiteral("a"), {}, {}, {}, m.firstDay}).fault(m), Change::Fault::None);
        QCOMPARE((Change{QStringLiteral("a"), {}, {}, {}, m.firstDay.addDays(-1)}).fault(m), Change::Fault::EndsBeforeStart);
    }

    // Switched off is paused only while there is something left to take.
    void whatIsOverIsNotPaused_data()
    {
        QTest::addColumn<QByteArray>("more");
        QTest::addColumn<bool>("paused");
        QTest::newRow("paused") << QByteArray(R"("courseStatus": "CURRENT")") << true;
        QTest::newRow("single dose, taken today") << QByteArray(R"("courseStatus": "CURRENT", "oneShot": true, "lastTakenAt": "2001-03-05T07:00:00.000Z")") << false;
        QTest::newRow("single dose, not taken yet") << QByteArray(R"("courseStatus": "UPCOMING", "oneShot": true, "lastTakenAt": null)") << true;
        QTest::newRow("single dose, taken before") << QByteArray(R"("courseStatus": "ENDED", "oneShot": true)") << false;
        QTest::newRow("paused, then over") << QByteArray(R"("courseStatus": "ENDED")") << false;
        QTest::newRow("over since the answer") << QByteArray(R"("courseStatus": "CURRENT", "endsOn": "2001-03-04")") << false;
    }
    void whatIsOverIsNotPaused()
    {
        QFETCH(QByteArray, more);
        QFETCH(bool, paused);
        const QList<Medication> list = parseMedications(QJsonDocument::fromJson(R"([{"id": "a", "name": "M", "active": false, )" + more + "}]").array());
        const Medication m = withChanges(list, {}, QDate(2001, 3, 5)).value(0);
        QVERIFY(!m.active);
        QCOMPARE(m.paused, paused);
        QCOMPARE(m.ended, !paused);
    }

    // The last day still counts, the day after does not.
    void aMedicationEndsAfterItsLastDay()
    {
        const QDate last(2001, 3, 5);
        Medication m;
        m.id = QStringLiteral("a");
        m.takesIntake = true;
        m.nextDueAt = last.addDays(1).startOfDay();
        Medication other;
        other.id = QStringLiteral("b");
        const MedicationChange change{QStringLiteral("a"), {}, {}, {}, last};
        const Medication on = withChanges({m, other}, {change}, last).value(0);
        QVERIFY(on.active && on.takesIntake);
        QVERIFY(!on.nextDueAt.isValid());
        // Those still taken stand first.
        const QList<Medication> after = withChanges({m, other}, {change}, last.addDays(1));
        QCOMPARE(after.value(0).id, QStringLiteral("b"));
        QVERIFY(!after.value(1).active && !after.value(1).takesIntake);
    }
};

QTEST_GUILESS_MAIN(TestMedication)
#include "test_medication.moc"
