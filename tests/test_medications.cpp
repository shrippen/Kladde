#include "appfixture.h"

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
        return answer({{QStringLiteral("medications"), QJsonArray{QJsonObject{{QStringLiteral("medicationId"), QStringLiteral("a")}, {QStringLiteral("slots"), QJsonArray{slot}}}}}});
    }

    // All three calls; the list's path is the start of the others'.
    void load(Fixture &f) const
    {
        f.next("GET", m_slots).done(morning());
        f.next("GET", m_compliance).done(list({}));
        f.next("GET", m_list).done(ramipril());
    }

    static int stateOf(const Fixture &f) { return f.medications.today().value(0).toMap().value(QStringLiteral("state")).toInt(); }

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
