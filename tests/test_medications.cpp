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

    // The answers to a medication with these fields and one dose in the plan.
    void loadOne(Fixture &f, QJsonObject medication, const QDateTime &slot) const
    {
        medication.insert(QStringLiteral("id"), QStringLiteral("a"));
        medication.insert(QStringLiteral("name"), QStringLiteral("Weekly"));
        const QJsonObject dose{{QStringLiteral("slotInstant"), kladde::utc(slot)}, {QStringLiteral("state"), slot > m_dose ? QStringLiteral("upcoming") : QStringLiteral("overdue")}};
        f.next("GET", m_slots).done(answer({{QStringLiteral("from"), kladde::utc(m_dose.addDays(-2))}, {QStringLiteral("to"), kladde::utc(m_dose.addDays(8))},
            {QStringLiteral("medications"), QJsonArray{QJsonObject{{QStringLiteral("medicationId"), QStringLiteral("a")}, {QStringLiteral("slots"), QJsonArray{dose}}}}}}));
        f.next("GET", m_list).done(list({medication}));
        f.next("GET", m_compliance).done(list({}));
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

    // A dose some days after the last take, and last Monday's: the daily plan has neither.
    void aDoseOutsideThePlanIsNamed_data()
    {
        QTest::addColumn<QDateTime>("due");
        QTest::addColumn<QJsonArray>("schedules");
        QTest::addColumn<bool>("outside");
        const QJsonArray spaced{QJsonObject{{QStringLiteral("rollingIntervalDays"), 7}}};
        const QJsonArray mondays{QJsonObject{{QStringLiteral("rollingIntervalDays"), QJsonValue()}}};
        QTest::newRow("every seven days") << m_dose << spaced << true;
        QTest::newRow("every seven days, tomorrow") << m_dose.addDays(1) << spaced << false;
        QTest::newRow("on Mondays, three days late") << m_dose.addDays(-3) << mondays << true;
    }
    void aDoseOutsideThePlanIsNamed()
    {
        QFETCH(QDateTime, due);
        QFETCH(QJsonArray, schedules);
        Fixture f;
        const QDateTime now = m_dose.addSecs(4 * 3600);
        f.medications.setClock([now] { return now; });
        f.signIn();
        loadOne(f, {{QStringLiteral("nextDueAt"), kladde::utc(due)}, {QStringLiteral("schedules"), schedules}}, m_dose.addDays(4));
        QVERIFY(f.medications.known());
        QVERIFY(f.medications.today().isEmpty());
        QTEST(!f.medications.outside().isEmpty(), "outside");
        QCOMPARE(nextOf(f), Moments::near(due, now));
    }

    // HealthLog can still name a dose of these; and of a spaced one, which it does not take by that name.
    void whatIsNotToBeTakenIsNotAskedFor_data()
    {
        QTest::addColumn<QJsonObject>("medication");
        QTest::newRow("paused") << QJsonObject{{QStringLiteral("active"), false}};
        QTest::newRow("course over") << QJsonObject{{QStringLiteral("active"), true}, {QStringLiteral("courseStatus"), QStringLiteral("ENDED")}};
        QTest::newRow("spaced") << QJsonObject{{QStringLiteral("schedules"), QJsonArray{QJsonObject{{QStringLiteral("rollingIntervalDays"), 1}}}}};
    }
    void whatIsNotToBeTakenIsNotAskedFor()
    {
        QFETCH(QJsonObject, medication);
        Fixture f;
        f.medications.setClock([this] { return m_dose.addSecs(4 * 3600); });
        f.signIn();
        loadOne(f, medication, m_dose);
        QVERIFY(f.medications.today().isEmpty());
        QVERIFY(f.medications.outside().isEmpty());
        QCOMPARE(nextOf(f), QString());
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
