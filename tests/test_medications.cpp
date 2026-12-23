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
        const QJsonObject dose{{QStringLiteral("slotInstant"), kladde::utc(slot)}, {QStringLiteral("state"), slot > m_dose ? QStringLiteral("upcoming") : QStringLiteral("overdue")},
                               {QStringLiteral("dueAt"), kladde::utc(slot.addSecs(-3600))}};
        f.next("GET", m_slots).done(answer({{QStringLiteral("from"), kladde::utc(m_dose.addDays(-2))}, {QStringLiteral("to"), kladde::utc(m_dose.addDays(8))},
            {QStringLiteral("medications"), QJsonArray{QJsonObject{{QStringLiteral("medicationId"), QStringLiteral("a")}, {QStringLiteral("slots"), QJsonArray{dose}}}}}}));
        f.next("GET", m_list).done(list({medication}));
        f.next("GET", m_compliance).done(list({}));
    }
    const QJsonObject m_daily{{QStringLiteral("schedules"), QJsonArray{QJsonObject{{QStringLiteral("rrule"), QStringLiteral("FREQ=DAILY")},
                                                                                   {QStringLiteral("timesOfDay"), QJsonArray{QStringLiteral("08:00")}}}}}};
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

    // Skipped the day before, it stands there as long as it waits.
    void aSkippedDoseStaysWhileItWaits()
    {
        Fixture f;
        f.medications.setClock([this] { return m_dose.addSecs(-3600); });
        f.signIn();
        f.name(QStringLiteral("anna"));
        load(f);
        f.medications.skip(QStringLiteral("a"), kladde::utc(m_dose));
        f.medications.setClock([this] { return m_dose.addDays(-1); });
        QCOMPARE(f.medications.today().size(), 1);
        QCOMPARE(stateOf(f), int(DoseState::Skipped));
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

    // LF-54: paused, it asks for nothing at once; taken back, it does again.
    void aPausedMedicationAsksForNothing()
    {
        Fixture f;
        f.medications.setClock([this] { return m_dose; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        load(f);
        QCOMPARE(f.medications.due().size(), 1);
        const auto row = [&f] { return f.medications.list().value(0).toMap(); };

        f.medications.pause(QStringLiteral("a"));
        QVERIFY(f.medications.due().isEmpty());
        QVERIFY(row().value(QStringLiteral("paused")).toBool() && row().value(QStringLiteral("waits")).toBool());
        // Said twice: once is enough.
        f.medications.pause(QStringLiteral("a"));
        QCOMPARE(f.outbox.items().size(), 1);
        const QVariantMap open = f.entry.open().value(0).toMap();
        QCOMPARE(open.value(QStringLiteral("medication")).toString(), QStringLiteral("Ramipril"));
        QCOMPARE(open.value(QStringLiteral("change")).toString(), QStringLiteral("pause"));

        const Call put = f.next("PUT", QStringLiteral("/api/medications/a"));
        QCOMPARE(QJsonDocument::fromJson(put.body).object(), QJsonObject({{QStringLiteral("active"), false}}));
        put.done(answer({}));
        // In HealthLog, its next answer still to come.
        QVERIFY(row().value(QStringLiteral("paused")).toBool() && !row().value(QStringLiteral("waits")).toBool());
        load(f);
        QVERIFY(!row().value(QStringLiteral("paused")).toBool());

        f.medications.pause(QStringLiteral("a"));
        f.next("PUT", QStringLiteral("/api/medications/a")).done(ApiReply());
        f.outbox.discard(f.outbox.items().constFirst().id);
        QCOMPARE(f.medications.due().size(), 1);
    }

    // The first one meets a server error and is sent again later: the last word stays the last.
    void theLastChangeWins()
    {
        Fixture f;
        f.medications.setClock([this] { return m_dose; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        load(f);
        const QString path = QStringLiteral("/api/medications/a");
        f.medications.pause(QStringLiteral("a"));
        const Call first = f.next("PUT", path);
        f.medications.resume(QStringLiteral("a"));
        first.done(answer({}, 503));
        f.outbox.flush();
        const Call again = f.next("PUT", path);
        QCOMPARE(QJsonDocument::fromJson(again.body).object(), QJsonObject({{QStringLiteral("active"), false}}));
        again.done(answer({}));
        const Call last = f.next("PUT", path);
        QCOMPARE(QJsonDocument::fromJson(last.body).object(), QJsonObject({{QStringLiteral("active"), true}}));
        last.done(answer({}));
        QVERIFY(f.outbox.items().isEmpty());
    }

    // As needed and resumed: it can be recorded at once, if HealthLog tracks it at all.
    void resumedItCanBeTakenAtOnce_data()
    {
        QTest::addColumn<bool>("tracked");
        QTest::newRow("tracked") << true;
        QTest::newRow("kept as a record") << false;
    }
    void resumedItCanBeTakenAtOnce()
    {
        QFETCH(bool, tracked);
        Fixture f;
        f.medications.setClock([this] { return m_dose; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        loadOne(f, {{QStringLiteral("active"), false}, {QStringLiteral("asNeeded"), true}, {QStringLiteral("intakeActionable"), false}, {QStringLiteral("trackIntake"), tracked}}, m_dose);
        f.medications.resume(QStringLiteral("a"));
        QCOMPARE(f.medications.list().value(0).toMap().value(QStringLiteral("takable")).toBool(), tracked);
    }

    // LF-54: another plan. From then on its doses are not known until HealthLog has worked them out.
    void anotherPlanTakesItsDosesAway()
    {
        Fixture f;
        QDateTime now = m_dose.addSecs(-3600);
        f.medications.setClock([&now] { return now; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        const QJsonObject schedule{{QStringLiteral("windowStart"), QStringLiteral("08:00")}, {QStringLiteral("windowEnd"), QStringLiteral("09:00")},
                                   {QStringLiteral("timesOfDay"), QJsonArray{QStringLiteral("08:00")}}, {QStringLiteral("rrule"), QStringLiteral("FREQ=DAILY")}, {QStringLiteral("dose"), QStringLiteral("5 mg")}};
        const QJsonObject about{{QStringLiteral("nextDueAt"), kladde::utc(m_dose)}, {QStringLiteral("schedules"), QJsonArray{schedule}}};
        loadOne(f, about, m_dose);
        const QString id = QStringLiteral("a");
        const auto row = [&f] { return f.medications.list().value(0).toMap(); };
        QVERIFY(f.medications.known());
        const auto edits = [&row](const QVariantMap &plan) { return QVariantMap{{QStringLiteral("plan"), plan}, {QStringLiteral("planWas"), row().value(QStringLiteral("plan"))}}; };
        QVariantMap plan = row().value(QStringLiteral("plan")).toMap();
        QCOMPARE(plan.value(QStringLiteral("times")).toStringList(), QStringList{QStringLiteral("08:00")});
        QVERIFY(f.medications.edit(id, edits(plan))); // the same
        QVERIFY(f.outbox.items().isEmpty());

        plan.insert(QStringLiteral("rhythm"), int(kladde::Rhythm::Weekly));
        QVERIFY(!f.medications.edit(id, edits(plan)));
        QVERIFY(!f.medications.editFault(id, edits(plan)).isEmpty());
        plan.insert(QStringLiteral("days"), QVariantList{1});
        QVERIFY(f.medications.edit(id, edits(plan)));
        QCOMPARE(f.entry.open().value(0).toMap().value(QStringLiteral("change")).toString(), QStringLiteral("new plan"));
        QVERIFY(f.medications.today().isEmpty() && f.medications.due().isEmpty());
        QVERIFY(!f.medications.known());
        QCOMPARE(row().value(QStringLiteral("next")).toString(), QString());
        QCOMPARE(row().value(QStringLiteral("plan")).toMap().value(QStringLiteral("rhythm")).toInt(), int(kladde::Rhythm::Weekly));

        const Call put = f.next("PUT", QStringLiteral("/api/medications/a"));
        const QJsonObject body = QJsonDocument::fromJson(put.body).object();
        QCOMPARE(body.value(QStringLiteral("schedules"))[0][QLatin1String("dose")].toString(), QStringLiteral("5 mg"));
        QCOMPARE(body.keys(), (QStringList{QStringLiteral("asNeeded"), QStringLiteral("schedules")}));
        put.done(answer({}));
        QVERIFY(!f.medications.known());
        loadOne(f, about, m_dose);
        QVERIFY(f.medications.known());
        QCOMPARE(f.medications.today().size(), 1);

        // The dose that was due before it stays due.
        now = m_dose.addSecs(600);
        QVERIFY(f.medications.edit(id, edits(plan)));
        QCOMPARE(f.medications.due().size(), 1);
    }

    // With these plans today's doses are without the medication, also without one of the plan
    // before: an open one is dealt with first.
    void anOpenDoseComesBeforeAPlanWithoutDoses_data()
    {
        QTest::addColumn<kladde::Rhythm>("rhythm");
        QTest::newRow("spaced") << kladde::Rhythm::Spaced;
        QTest::newRow("as needed") << kladde::Rhythm::AsNeeded;
    }
    void anOpenDoseComesBeforeAPlanWithoutDoses()
    {
        QFETCH(kladde::Rhythm, rhythm);
        Fixture f;
        QDateTime now = m_dose.addSecs(600);
        f.medications.setClock([&now] { return now; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        const QString id = QStringLiteral("a");
        // Without today's doses it cannot be told whether one is open.
        f.next("GET", m_slots).done(answer({}, 500));
        f.next("GET", m_list).done(list({QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("name"), QStringLiteral("Weekly")}, {QStringLiteral("schedules"), m_daily.value(QStringLiteral("schedules"))}}}));
        f.next("GET", m_compliance).done(list({}));
        const QVariant was = f.medications.list().value(0).toMap().value(QStringLiteral("plan"));
        QVariantMap plan = was.toMap();
        plan.insert(QStringLiteral("rhythm"), int(rhythm));
        const QVariantMap edits{{QStringLiteral("plan"), plan}, {QStringLiteral("planWas"), was}};
        QVERIFY(!f.medications.edit(id, edits));
        f.medications.reload();
        loadOne(f, m_daily, m_dose);

        QVERIFY(!f.medications.edit(id, edits));
        // Due, its time still to come: the change may arrive after it.
        now = m_dose.addSecs(-600);
        QVERIFY(!f.medications.edit(id, edits));
        QVERIFY(f.medications.editFault(id, edits).contains(QLocale().toString(m_dose.time(), QLocale::ShortFormat)));
        f.medications.skip(id, kladde::utc(m_dose));
        QVERIFY(f.medications.edit(id, edits));
        QCOMPARE(f.outbox.items().size(), 2);
    }

    // LF-27: the form was open while the plan changed elsewhere.
    void aPlanChangedElsewhereIsNotWrittenOver()
    {
        const QString id = QStringLiteral("a");
        QJsonObject later = m_daily.value(QStringLiteral("schedules"))[0].toObject();
        later.insert(QStringLiteral("timesOfDay"), QJsonArray{QStringLiteral("09:00")});
        const QJsonArray two{later, later};
        for (const QJsonArray &schedules : {QJsonArray{later}, two}) {
            Fixture f;
            f.medications.setClock([this] { return m_dose; });
            f.signIn();
            f.name(QStringLiteral("anna"));
            loadOne(f, m_daily, m_dose);
            const QVariant was = f.medications.list().value(0).toMap().value(QStringLiteral("plan"));
            QVariantMap plan = was.toMap();
            plan.insert(QStringLiteral("times"), QStringList{QStringLiteral("08:00"), QStringLiteral("20:00")});
            const QVariantMap edits{{QStringLiteral("plan"), plan}, {QStringLiteral("planWas"), was}};
            QCOMPARE(f.medications.editFault(id, edits), QString());
            f.medications.reload();
            loadOne(f, {{QStringLiteral("schedules"), schedules}}, m_dose);
            QVERIFY(!f.medications.edit(id, edits));
            QVERIFY(!f.medications.editFault(id, edits).isEmpty());
        }
    }

    // A plan Kladde cannot hold, a single dose or a record: nothing to change here.
    void aPlanItCannotHoldIsNotOffered()
    {
        const QJsonObject daily{{QStringLiteral("timesOfDay"), QJsonArray{QStringLiteral("08:00")}}, {QStringLiteral("rrule"), QStringLiteral("FREQ=DAILY")}};
        const QList<QJsonObject> all{{{QStringLiteral("schedules"), QJsonArray{daily, daily}}},
                                     {{QStringLiteral("schedules"), QJsonArray{daily}}, {QStringLiteral("oneShot"), true}},
                                     {{QStringLiteral("schedules"), QJsonArray{daily}}, {QStringLiteral("trackIntake"), false}}};
        for (const QJsonObject &medication : all) {
            Fixture f;
            f.medications.setClock([this] { return m_dose; });
            f.signIn();
            f.name(QStringLiteral("anna"));
            loadOne(f, medication, m_dose);
            QVERIFY(!f.medications.list().value(0).toMap().value(QStringLiteral("plan")).isValid());
        }
    }

    // A new one waits under its name until HealthLog lists it; sent twice, it is there once.
    void aNewOneIsAddedOnce()
    {
        Fixture f;
        f.medications.setClock([this] { return m_dose; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        load(f);
        QVariantMap form{{QStringLiteral("name"), QStringLiteral(" Metformin ")}, {QStringLiteral("rhythm"), int(kladde::Rhythm::Daily)},
                         {QStringLiteral("times"), QStringList{QStringLiteral("08:00")}}, {QStringLiteral("firstDay"), QDate(2001, 3, 5).startOfDay()}};
        QVERIFY(!f.medications.add(form));
        QCOMPARE(f.medications.addFault(form), QStringLiteral("The dose is missing."));
        QVERIFY(f.outbox.items().isEmpty());

        form.insert(QStringLiteral("amount"), QStringLiteral("500 mg"));
        const qsizetype known = f.medications.list().size();
        QVERIFY(f.medications.add(form));
        QCOMPARE(f.medications.added(), QStringList{QStringLiteral("Metformin")});
        QCOMPARE(f.medications.list().size(), known);
        const Call first = f.next("POST", QStringLiteral("/api/medications"));
        QCOMPARE(QJsonDocument::fromJson(first.body).object().value(QLatin1String("name")).toString(), QStringLiteral("Metformin"));
        const QByteArray key = f.outbox.items().constFirst().id;
        first.done(answer({}, 503));
        f.outbox.flush();
        QCOMPARE(f.outbox.items().constFirst().id, key);
        f.next("POST", QStringLiteral("/api/medications")).done(answer({}, 201));
        QVERIFY(f.outbox.items().isEmpty());
        QCOMPARE(f.medications.added(), QStringList{QStringLiteral("Metformin")});
        f.next("GET", QStringLiteral("/api/medications")).done(answer({}));
        QVERIFY(f.medications.added().isEmpty());
    }

    // HealthLog forgets the key after a day: from then on a second try would add it twice.
    void aLostAnswerOfYesterdayIsAskedAbout()
    {
        Fixture f;
        QDateTime now = m_dose;
        f.outbox.setClock([&now] { return now; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        load(f);
        const QString path = QStringLiteral("/api/medications");
        QVERIFY(f.medications.add({{QStringLiteral("name"), QStringLiteral("Metformin")}, {QStringLiteral("amount"), QStringLiteral("500 mg")},
                                   {QStringLiteral("rhythm"), int(kladde::Rhythm::AsNeeded)}, {QStringLiteral("firstDay"), QDate(2001, 3, 5).startOfDay()}}));
        const auto state = [&f] { return f.outbox.items().value(0).state; };
        f.next("POST", path).done(answer({}, 504));
        now = now.addSecs(22 * 3600);
        f.outbox.flush();
        f.next("POST", path).done(answer({}, 504));
        QCOMPARE(state(), kladde::OutboxItem::State::Waiting);

        now = now.addSecs(2 * 3600); // since the first try
        QSignalSpy told(&f.outbox, &kladde::Outbox::changed);
        f.outbox.resume();
        QCOMPARE(told.size(), 1);
        QVERIFY(std::none_of(f.calls.begin(), f.calls.end(), [](const Call &c) { return c.verb == "POST"; }));
        QCOMPARE(state(), kladde::OutboxItem::State::Unsure);
        QVERIFY(f.medications.added().isEmpty());

        // The user looked: it is not there.
        f.outbox.retry(f.outbox.items().constFirst().id);
        f.next("POST", path).done(answer({}, 201));
        QVERIFY(f.outbox.items().isEmpty());
    }

    // One discarded and the next one unsure: as many as before, and still to be told.
    void theNextLostAnswerIsAskedAboutToo()
    {
        Fixture f;
        QDateTime now = m_dose;
        f.outbox.setClock([&now] { return now; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        load(f);
        const QString path = QStringLiteral("/api/medications");
        const auto add = [&f](const char *name) {
            return f.medications.add({{QStringLiteral("name"), QLatin1String(name)}, {QStringLiteral("amount"), QStringLiteral("5 mg")},
                                      {QStringLiteral("rhythm"), int(kladde::Rhythm::AsNeeded)}, {QStringLiteral("firstDay"), QDate(2001, 3, 5).startOfDay()}});
        };
        QVERIFY(add("A"));
        f.next("POST", path).done(answer({}, 504));
        now = now.addSecs(12 * 3600);
        QVERIFY(add("B"));
        f.next("POST", path).done(answer({}, 504)); // A once more
        f.next("POST", path).done(answer({}, 504));
        now = now.addSecs(12 * 3600);
        f.outbox.resume();
        f.next("POST", path).done(answer({}, 504));
        f.outbox.discard(f.outbox.items().constFirst().id);

        now = now.addSecs(12 * 3600);
        QSignalSpy told(&f.outbox, &kladde::Outbox::changed);
        f.outbox.resume();
        QCOMPARE(f.outbox.items().constFirst().state, kladde::OutboxItem::State::Unsure);
        QCOMPARE(told.size(), 1);
    }

    // What the form holds goes in one call; a form without a change saves nothing.
    void aMedicationIsEdited()
    {
        Fixture f;
        f.medications.setClock([this] { return m_dose; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        load(f);
        const QString id = QStringLiteral("a");
        const auto with = [](const QString &key, const QVariant &value) { return QVariantMap{{key, value}}; };
        QVERIFY(f.medications.edit(id, {}));
        QVERIFY(f.medications.edit(id, with(QStringLiteral("name"), QStringLiteral(" Ramipril "))));
        QVERIFY(!f.medications.edit(id, with(QStringLiteral("amount"), QStringLiteral(" "))));
        QVERIFY(!f.medications.editFault(id, with(QStringLiteral("amount"), QStringLiteral(" "))).isEmpty());
        QVERIFY(!f.medications.edit(QStringLiteral("z"), with(QStringLiteral("name"), QStringLiteral("Z"))));
        QVERIFY(f.outbox.items().isEmpty());

        const QDateTime yesterday = m_dose.date().addDays(-1).startOfDay();
        QVERIFY(f.medications.edit(id, {{QStringLiteral("amount"), QStringLiteral("10 mg")}, {QStringLiteral("lastDay"), yesterday}}));
        const QVariantMap row = f.medications.list().value(0).toMap();
        QCOMPARE(row.value(QStringLiteral("amount")).toString(), QStringLiteral("10 mg"));
        QCOMPARE(row.value(QStringLiteral("lastDay")).toDateTime(), yesterday);
        QVERIFY(!row.value(QStringLiteral("active")).toBool());
        QVERIFY(f.medications.today().isEmpty());
        QCOMPARE(QJsonDocument::fromJson(f.next("PUT", QStringLiteral("/api/medications/a")).body).object(),
                 QJsonObject({{QStringLiteral("dose"), QStringLiteral("10 mg")}, {QStringLiteral("endsOn"), QStringLiteral("2001-03-04")}}));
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
