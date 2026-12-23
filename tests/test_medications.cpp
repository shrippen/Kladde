#include "appfixture.h"
#include "moments.h"

#include <QSignalSpy>

using kladde::DoseState;

// The page Medication's model.
class TestMedications : public QObject
{
    Q_OBJECT

    const QString m_list = QStringLiteral("/api/medications");
    const QString m_slots = QStringLiteral("/api/medications/resolved-slots");
    const QString m_compliance = QStringLiteral("/api/medications/compliance");
    // Planned at 08:00 local time, on time until 09:00.
    const QDateTime m_dose{QDate(2001, 3, 5), QTime(8, 0)};

    static ApiReply list(const QJsonArray &data)
    {
        ApiReply r;
        r.status = 200;
        r.root = {{QStringLiteral("data"), data}};
        return r;
    }

    static ApiReply ramipril()
    {
        return list({QJsonObject{{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("name"), QStringLiteral("Ramipril")},
                                 {QStringLiteral("dose"), QStringLiteral("5 mg")}, {QStringLiteral("active"), true}, {QStringLiteral("runwayDays"), 12}}});
    }

    ApiReply morning() const
    {
        const QJsonObject slot{{QStringLiteral("slotInstant"), kladde::utc(m_dose)}, {QStringLiteral("state"), QStringLiteral("upcoming")},
                               {QStringLiteral("dueAt"), kladde::utc(m_dose.addSecs(-3600))}, {QStringLiteral("overdueSince"), kladde::utc(m_dose.addSecs(3600))},
                               {QStringLiteral("missedAfter"), kladde::utc(m_dose.addSecs(4 * 3600))}};
        return answer({{QStringLiteral("from"), kladde::utc(m_dose.addDays(-2))}, {QStringLiteral("to"), kladde::utc(m_dose.addDays(8))},
                       {QStringLiteral("medications"), QJsonArray{QJsonObject{{QStringLiteral("medicationId"), QStringLiteral("a")}, {QStringLiteral("slots"), QJsonArray{slot}}}}}});
    }

    // All three calls; the list's path is the start of the others'.
    void load(Fixture &f) const
    {
        f.next("GET", m_slots).done(morning());
        f.next("GET", m_compliance).done(list({}));
        f.next("GET", m_list).done(ramipril());
    }

    static int stateOf(const Fixture &f) { return f.medications.today().value(0).toMap().value(QStringLiteral("state")).toInt(); }

    // The answers to a medication taken every seven days, last at 20:00 instead of 08:00.
    void loadWeekly(Fixture &f, bool active, const char *state, const QDateTime &next) const
    {
        const QDateTime at = m_dose.addSecs(12 * 3600);
        f.next("GET", m_slots).done(answer({{QStringLiteral("from"), kladde::utc(m_dose.addDays(-2))}, {QStringLiteral("to"), kladde::utc(m_dose.addDays(8))}}));
        f.next("GET", m_list).done(list({QJsonObject{{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("name"), QStringLiteral("Weekly")},
                                                     {QStringLiteral("active"), active}, {QStringLiteral("nextDueAt"), next.isValid() ? QJsonValue(kladde::utc(next)) : QJsonValue()}}}));
        f.next("GET", m_compliance).done(list({QJsonObject{{QStringLiteral("medicationId"), QStringLiteral("a")}, {QStringLiteral("applicable"), true},
            {QStringLiteral("complianceDisplay"), QJsonObject{{QStringLiteral("currentDose"), QJsonObject{
                {QStringLiteral("targetAt"), kladde::utc(at)}, {QStringLiteral("state"), QLatin1String(state)}, {QStringLiteral("dueAt"), kladde::utc(at)},
                {QStringLiteral("overdueSince"), kladde::utc(at.addSecs(3600))}, {QStringLiteral("missedAfter"), kladde::utc(at.addDays(4))},
                {QStringLiteral("lateTakeCounts"), true}}}}}}}));
    }
    static QString nextOf(const Fixture &f) { return f.medications.list().value(0).toMap().value(QStringLiteral("next")).toString(); }

private Q_SLOTS:
    void aDoseFallsDueWithoutANewAnswer()
    {
        Fixture f;
        QDateTime now = m_dose.addSecs(-2 * 3600);
        f.medications.setClock([&now] { return now; });
        f.signIn();
        QVERIFY(f.medications.loading());
        load(f);
        QVERIFY(!f.medications.loading());
        QCOMPARE(f.medications.list().value(0).toMap().value(QStringLiteral("days")).toInt(), 12);
        QCOMPARE(f.medications.today().size(), 1);
        QCOMPARE(f.medications.today().value(0).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Ramipril"));
        QCOMPARE(stateOf(f), int(DoseState::Upcoming));
        now = m_dose;
        QCOMPARE(stateOf(f), int(DoseState::Due));
        now = m_dose.addSecs(2 * 3600);
        QCOMPARE(stateOf(f), int(DoseState::Overdue));
    }

    // "No dose today" is only said when HealthLog's answer reaches over the whole day.
    void whatIsNotKnownIsNotSaid()
    {
        Fixture f;
        QDateTime now = m_dose;
        f.medications.setClock([&now] { return now; });
        f.signIn();
        QVERIFY(!f.medications.known());
        load(f);
        QVERIFY(f.medications.known());
        now = m_dose.addDays(7);
        QVERIFY(f.medications.known());
        now = m_dose.addDays(8);
        QVERIFY(!f.medications.known());
    }

    // The next dose HealthLog named goes by, and the one after it is the next.
    void theNextDoseMovesWithTheClock()
    {
        Fixture f;
        QDateTime now = m_dose.addSecs(-2 * 3600);
        f.medications.setClock([&now] { return now; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        const auto slot = [](const QDateTime &at) {
            return QJsonObject{{QStringLiteral("slotInstant"), kladde::utc(at)}, {QStringLiteral("state"), QStringLiteral("upcoming")},
                               {QStringLiteral("dueAt"), kladde::utc(at)}, {QStringLiteral("overdueSince"), kladde::utc(at.addSecs(3600))},
                               {QStringLiteral("missedAfter"), kladde::utc(at.addSecs(4 * 3600))}};
        };
        f.next("GET", m_slots).done(answer({{QStringLiteral("medications"), QJsonArray{QJsonObject{
            {QStringLiteral("medicationId"), QStringLiteral("a")}, {QStringLiteral("slots"), QJsonArray{slot(m_dose), slot(m_dose.addDays(1))}}}}}}));
        f.next("GET", m_compliance).done(list({}));
        f.next("GET", m_list).done(list({QJsonObject{{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("name"), QStringLiteral("Ramipril")},
                                                     {QStringLiteral("nextDueAt"), kladde::utc(m_dose)}}}));
        const auto next = [&f] { return f.medications.list().value(0).toMap().value(QStringLiteral("next")).toString(); };
        const QString eight = QLocale().toString(QTime(8, 0), QLocale::ShortFormat);
        QCOMPARE(next(), QStringLiteral("today %1").arg(eight));
        now = m_dose.addSecs(6 * 3600); // missed
        QCOMPARE(next(), QStringLiteral("tomorrow %1").arg(eight));
        now = m_dose.addDays(10);
        QCOMPARE(next(), QString());

        // Taken two hours early.
        now = m_dose.addSecs(-2 * 3600);
        f.medications.take(QStringLiteral("a"), kladde::utc(m_dose));
        QCOMPARE(next(), QStringLiteral("tomorrow %1").arg(eight));
    }

    // A dose some days after the last one taken, and last Monday's: resolved-slots names neither.
    void anOpenDoseOutsideThePlanStandsToday_data()
    {
        QTest::addColumn<int>("daysAgo");
        QTest::newRow("every seven days") << 0;
        QTest::newRow("on Mondays") << 3;
    }
    void anOpenDoseOutsideThePlanStandsToday()
    {
        QFETCH(int, daysAgo);
        Fixture f;
        QDateTime now = m_dose.addSecs(4 * 3600);
        const QDateTime at = m_dose.addDays(-daysAgo);
        f.medications.setClock([&now] { return now; });
        f.signIn();
        f.next("GET", m_slots).done(answer({{QStringLiteral("from"), kladde::utc(m_dose.addDays(-2))}, {QStringLiteral("to"), kladde::utc(m_dose.addDays(8))}}));
        f.next("GET", m_list).done(list({QJsonObject{{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("name"), QStringLiteral("Weekly")},
                                                     {QStringLiteral("nextDueAt"), kladde::utc(at)}}}));
        // Without this answer it is not known.
        QVERIFY(!f.medications.known());
        f.next("GET", m_compliance).done(list({QJsonObject{{QStringLiteral("medicationId"), QStringLiteral("a")}, {QStringLiteral("applicable"), true},
            {QStringLiteral("complianceDisplay"), QJsonObject{{QStringLiteral("currentDose"), QJsonObject{
                {QStringLiteral("targetAt"), kladde::utc(at)}, {QStringLiteral("state"), QStringLiteral("overdue")}, {QStringLiteral("dueAt"), kladde::utc(at)},
                {QStringLiteral("overdueSince"), kladde::utc(at.addSecs(3600))}, {QStringLiteral("missedAfter"), kladde::utc(at.addDays(4))}}}}}}}));
        QVERIFY(f.medications.known());
        QCOMPARE(f.medications.today().size(), 1);
        QCOMPARE(stateOf(f), int(DoseState::Overdue));
        QCOMPARE(f.medications.list().value(0).toMap().value(QStringLiteral("next")).toString(), Moments::near(at, now));
    }

    // The compliance answer names a dose for a paused medication too.
    void aPausedMedicationHasNoDoses()
    {
        Fixture f;
        f.medications.setClock([this] { return m_dose.addSecs(14 * 3600); });
        f.signIn();
        loadWeekly(f, false, "overdue", {});
        QVERIFY(f.medications.today().isEmpty());
        QCOMPARE(nextOf(f), QString());
    }

    // The list names the time planned, the dose stands at the last take's: one time is shown.
    void theNextDoseIsTheOneOpen()
    {
        Fixture f;
        QDateTime now = m_dose.addSecs(14 * 3600);
        f.medications.setClock([&now] { return now; });
        f.signIn();
        loadWeekly(f, true, "overdue", m_dose);
        QCOMPARE(nextOf(f), Moments::near(m_dose.addSecs(12 * 3600), now));
        now = m_dose.addDays(10);
        QCOMPARE(nextOf(f), QString());
    }

    // Its plan waits for the next take: HealthLog takes it still, days later.
    void aMissedDoseThePlanWaitsForStays()
    {
        Fixture f;
        f.medications.setClock([this] { return m_dose.addDays(6); });
        f.signIn();
        loadWeekly(f, true, "missed", {});
        QCOMPARE(f.medications.today().size(), 1);
        QCOMPARE(stateOf(f), int(DoseState::Missed));
    }

    // A dose of a medication the list does not have yet.
    void aDoseWithoutANameIsNotHidden()
    {
        Fixture f;
        f.medications.setClock([this] { return m_dose; });
        f.signIn();
        f.next("GET", m_slots).done(morning());
        f.next("GET", m_compliance).done(list({}));
        f.next("GET", m_list).done(list({}));
        QVERIFY(!f.medications.known());
    }

    // LF-26: the plan is there without a connection, and says of when it is.
    void thePlanIsThereWithoutAConnection()
    {
        QTemporaryDir dir;
        MemorySecretStore disk;
        const QString file = dir.filePath(QStringLiteral("cache"));
        const QDateTime now = m_dose;
        {
            Fixture f(&disk, file);
            f.signIn();
            load(f);
        }
        Fixture f(&disk, file);
        f.medications.setClock([now] { return now; });
        f.session.restore();
        QTRY_COMPARE(f.medications.today().size(), 1);
        // Everything waits for the session to be renewed, and there is no connection.
        f.next("POST", QStringLiteral("/api/auth/refresh")).done(ApiReply());
        QCOMPARE(f.medications.today().size(), 1);
        QVERIFY(!f.medications.error().isEmpty());
        QVERIFY(!f.medications.loading());
    }

    // LF-51: said at once, sent by the queue, and still there while HealthLog's older answer stands.
    void aTakenDoseCountsAtOnce()
    {
        Fixture f;
        f.medications.setClock([this] { return m_dose.addSecs(300); });
        f.signIn();
        f.name(QStringLiteral("anna"));
        load(f);
        const auto row = [&f] { return f.medications.today().value(0).toMap(); };
        QVERIFY(row().value(QStringLiteral("open")).toBool());

        const QString slot = row().value(QStringLiteral("slot")).toString();
        f.medications.take(QStringLiteral("a"), slot);
        f.medications.take(QStringLiteral("a"), slot); // tapped twice
        QCOMPARE(stateOf(f), int(DoseState::Taken));
        QVERIFY(row().value(QStringLiteral("waits")).toBool());
        QVERIFY(!row().value(QStringLiteral("open")).toBool());
        QCOMPARE(f.entry.open().size(), 1);
        QCOMPARE(f.entry.open().constFirst().toMap().value(QStringLiteral("dose")).toString(), QStringLiteral("Ramipril 5 mg"));

        const Call sent = f.next("POST", QStringLiteral("/api/medications/a/intake"));
        QCOMPARE(QJsonDocument::fromJson(sent.body).object().value(QStringLiteral("scheduledFor")).toString(), slot);
        f.calls.clear();
        sent.done(answer({}, 201));
        QVERIFY(f.entry.open().isEmpty());
        // Taken, though the new answer is still on its way; the values are not asked for again.
        QCOMPARE(stateOf(f), int(DoseState::Taken));
        QVERIFY(!row().value(QStringLiteral("waits")).toBool());
        f.next("GET", m_slots).done(morning());
        QVERIFY(std::none_of(f.calls.begin(), f.calls.end(), [](const Call &c) { return c.path.startsWith(QLatin1String("/api/dashboard")); }));
        // HealthLog's own word from now on.
        QCOMPARE(stateOf(f), int(DoseState::Due));
    }

    // What HealthLog does not take is not taken: the dose is open again, the queue says why.
    void aRefusedDoseIsOpenAgain()
    {
        Fixture f;
        f.medications.setClock([this] { return m_dose; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        load(f);
        f.medications.skip(QStringLiteral("a"), kladde::utc(m_dose));
        QCOMPARE(stateOf(f), int(DoseState::Skipped));
        ApiReply no;
        no.status = 422;
        no.root = {{QStringLiteral("data"), QJsonValue()}, {QStringLiteral("error"), QStringLiteral("not a slot")}};
        f.next("POST", QStringLiteral("/api/medications/a/intake")).done(no);
        QCOMPARE(stateOf(f), int(DoseState::Due));
        QCOMPARE(f.entry.refused(), 1);
    }

    // A time after now is yesterday's; it must still belong to the dose.
    void aTimeFarFromTheDoseIsRefused()
    {
        Fixture f;
        QDateTime now = m_dose.addSecs(-600);
        f.medications.setClock([&now] { return now; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        load(f);
        const QString slot = kladde::utc(m_dose);
        f.medications.takeAt(QStringLiteral("a"), slot, 8, 0);
        QCOMPARE(stateOf(f), int(DoseState::Due));
        QCOMPARE(f.medications.takenAs(QStringLiteral("a"), slot, 8, 0), QString());
        QCOMPARE(f.medications.takenAs(QStringLiteral("a"), slot, 7, 0), Moments::near(m_dose.addSecs(-3600), now));

        // Past midnight the evening before still does.
        now = QDateTime(m_dose.date(), QTime(0, 30));
        const QDateTime evening(m_dose.date().addDays(-1), QTime(22, 10));
        QCOMPARE(f.medications.takenAs(QStringLiteral("a"), {}, 22, 10), Moments::near(evening, now));
    }

    // A weekly dose is due a day ahead: from then on a take is its own.
    void aDoseDueTheDayBeforeIsRecorded()
    {
        Fixture f;
        QDateTime now = m_dose.addSecs(-20 * 3600);
        f.medications.setClock([&now] { return now; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        f.next("GET", m_list).done(ramipril());
        f.next("GET", m_slots).done(answer({{QStringLiteral("medications"), QJsonArray{QJsonObject{{QStringLiteral("medicationId"), QStringLiteral("a")},
            {QStringLiteral("slots"), QJsonArray{QJsonObject{{QStringLiteral("slotInstant"), kladde::utc(m_dose)}, {QStringLiteral("state"), QStringLiteral("due")},
                {QStringLiteral("dueAt"), kladde::utc(m_dose.addDays(-1))}, {QStringLiteral("overdueSince"), kladde::utc(m_dose.addDays(1))},
                {QStringLiteral("missedAfter"), kladde::utc(m_dose.addDays(3))}}}}}}}}));
        QVERIFY(f.medications.today().value(0).toMap().value(QStringLiteral("open")).toBool());
        const QString slot = kladde::utc(m_dose);
        now = m_dose.addSecs(3600);
        QVERIFY(!f.medications.takenAs(QStringLiteral("a"), slot, 20, 0).isEmpty());
        now = m_dose.addSecs(-20 * 3600);
        f.medications.take(QStringLiteral("a"), slot);
        QCOMPARE(stateOf(f), int(DoseState::Taken));
        const QJsonObject body = QJsonDocument::fromJson(f.next("POST", QStringLiteral("/api/medications/a/intake")).body).object();
        QCOMPARE(body.value(QStringLiteral("scheduledFor")).toString(), slot);
    }

    void aDoseAsNeededIsTheLastOne()
    {
        Fixture f;
        f.medications.setClock([this] { return m_dose; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        load(f);
        f.medications.takeAt(QStringLiteral("a"), {}, 7, 15);
        QCOMPARE(f.medications.list().value(0).toMap().value(QStringLiteral("last")).toString(),
                 QStringLiteral("today %1").arg(QLocale().toString(QTime(7, 15), QLocale::ShortFormat)));
        QCOMPARE(stateOf(f), int(DoseState::Due));
        const QJsonObject body = QJsonDocument::fromJson(f.next("POST", QStringLiteral("/api/medications/a/intake")).body).object();
        QCOMPARE(body.value(QStringLiteral("takenAt")).toString(), kladde::utc(m_dose.addSecs(-45 * 60)));
        QVERIFY(!body.contains(QStringLiteral("scheduledFor")));
    }

    void withoutTheModuleNothingIsAskedFor()
    {
        Fixture f;
        f.signIn();
        load(f);
        f.next("GET", ModulesPath).done(moduleMap({{QStringLiteral("medications"), false}}));
        QVERIFY(!f.medications.available());
        f.calls.clear();
        f.medications.reload();
        QTest::qWait(50);
        QVERIFY(f.calls.isEmpty());

        f.modules.turnOn(Module::Medications);
        f.next("PATCH", ModulesPath).done(moduleMap({{QStringLiteral("medications"), true}}));
        QVERIFY(f.medications.available());
        QVERIFY(f.medications.loading());
    }

    void signingOutLeavesNothing()
    {
        Fixture f;
        f.signIn();
        load(f);
        QVERIFY(!f.medications.list().isEmpty());
        f.session.logout();
        QVERIFY(f.medications.list().isEmpty());
        QVERIFY(f.medications.today().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestMedications)
#include "test_medications.moc"
