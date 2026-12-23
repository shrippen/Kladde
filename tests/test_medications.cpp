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
