#include "appfixture.h"

// The measurements and check-ups that are due (LF-40).
class TestReminders : public QObject
{
    Q_OBJECT

    const QString m_path = QStringLiteral("/api/measurement-reminders");
    QDateTime m_now;

    QJsonObject reminder(const char *id, const QJsonValue &type, int hours, int doneDaysAgo = 7) const
    {
        return {{QStringLiteral("id"), QLatin1String(id)}, {QStringLiteral("label"), QLatin1String("kladde-test-") + QLatin1String(id)}, {QStringLiteral("measurementType"), type},
                {QStringLiteral("nextDueAt"), kladde::utc(m_now.addSecs(hours * 3600))}, {QStringLiteral("lastSatisfiedAt"), kladde::utc(m_now.addDays(-doneDaysAgo))},
                {QStringLiteral("enabled"), true}};
    }

    static ApiReply list(const QJsonArray &all)
    {
        ApiReply r;
        r.status = 200;
        r.root = {{QStringLiteral("data"), all}};
        return r;
    }

    void start(Fixture &f, const QJsonArray &all)
    {
        f.reminders.setClock([this] { return m_now; });
        f.outbox.setClock([this] { return m_now.toUTC(); });
        f.signIn();
        f.name(QStringLiteral("anna"));
        f.next("GET", m_path).done(list(all));
    }

    static QStringList due(const Fixture &f)
    {
        QStringList out;
        for (const QVariant &row : f.reminders.due()) {
            out << row.toMap().value(QStringLiteral("id")).toString();
        }
        return out;
    }

private Q_SLOTS:
    void init() { m_now = QDateTime(QDate(2001, 3, 5), QTime(12, 0)); }

    void onlyWhatIsDueShows()
    {
        Fixture f;
        start(f, {reminder("a", QStringLiteral("WEIGHT"), -28), reminder("b", {}, -1), reminder("c", {}, 1), reminder("d", QStringLiteral("GAD7_SCORE"), -1)});
        QCOMPARE(due(f), QStringList({QStringLiteral("a"), QStringLiteral("b")}));
        const QVariantMap a = f.reminders.due().constFirst().toMap();
        QCOMPARE(a.value(QStringLiteral("label")).toString(), QStringLiteral("kladde-test-a"));
        QVERIFY(a.value(QStringLiteral("when")).toString().startsWith(QStringLiteral("yesterday")));
        QCOMPARE(a.value(QStringLiteral("kind")).toInt(), int(EntryKind::Weight));
        QCOMPARE(f.reminders.due().constLast().toMap().value(QStringLiteral("kind")).toInt(), -1);
        m_now = m_now.addSecs(3600);
        QCOMPARE(due(f).size(), 3);
    }

    void aModuleSwitchedOffTakesItsRemindersAlong()
    {
        Fixture f;
        start(f, {reminder("a", QStringLiteral("BLOOD_GLUCOSE"), -1)});
        QCOMPARE(due(f).size(), 1);
        f.modules.turnOff(Module::Glucose);
        f.next("PATCH", ModulesPath).done(moduleMap({{QStringLiteral("glucose"), false}}));
        QVERIFY(due(f).isEmpty());
    }

    void doneCountsAtOnce()
    {
        Fixture f;
        start(f, {reminder("a", {}, -1), reminder("b", {}, -1)});
        f.reminders.done(QStringLiteral("a"));
        QCOMPARE(due(f), QStringList{QStringLiteral("b")});
        const QVariantMap open = f.entry.open().constFirst().toMap();
        QCOMPARE(open.value(QStringLiteral("medication")).toString(), QStringLiteral("kladde-test-a"));
        QCOMPARE(open.value(QStringLiteral("change")).toString(), QStringLiteral("done"));

        f.next("POST", m_path + QStringLiteral("/a/complete")).done(answer({}));
        QCOMPARE(due(f), QStringList{QStringLiteral("b")});
        f.next("GET", m_path).done(list({reminder("b", {}, -1), reminder("a", {}, 7 * 24)}));
        QCOMPARE(due(f), QStringList{QStringLiteral("b")});
        // Twice: it is no longer there.
        f.reminders.done(QStringLiteral("a"));
        QVERIFY(f.outbox.items().isEmpty());
    }

    void laterIsADay()
    {
        Fixture f;
        start(f, {reminder("a", {}, -1)});
        f.reminders.later(QStringLiteral("a"), 1);
        const Call call = f.next("POST", m_path + QStringLiteral("/a/snooze"));
        QCOMPARE(call.body, QByteArray(R"({"until":"2001-03-06"})"));
    }

    // Refused: it is due as before.
    void aNoBringsItBack()
    {
        Fixture f;
        start(f, {reminder("a", {}, -1)});
        f.reminders.skip(QStringLiteral("a"));
        QVERIFY(due(f).isEmpty());
        f.next("POST", m_path + QStringLiteral("/a/skip")).done({.status = 404, .root = {{QStringLiteral("error"), QStringLiteral("no")}}});
        QCOMPARE(due(f), QStringList{QStringLiteral("a")});
        QCOMPARE(f.entry.open().constFirst().toMap().value(QStringLiteral("note")).toString(), QStringLiteral("The reminder is no longer in HealthLog."));
    }

    // HealthLog counts from the moment it arrives, the next time would be done too: later the
    // user decides.
    void laterItIsAskedFor()
    {
        Fixture f;
        start(f, {reminder("a", {}, -1)});
        f.reminders.done(QStringLiteral("a"));
        ApiReply offline;
        offline.neverSent = true;
        f.next("POST", m_path + QStringLiteral("/a/complete")).done(offline);
        m_now = m_now.addSecs(9 * 60);
        f.outbox.flush();
        f.next("POST", m_path + QStringLiteral("/a/complete")).done(offline);
        QVERIFY(due(f).isEmpty());
        m_now = m_now.addSecs(2 * 60);
        QCOMPARE(f.entry.open().constFirst().toMap().value(QStringLiteral("state")).toInt(), int(Entry::Old));
        QCOMPARE(due(f), QStringList{QStringLiteral("a")});

        // Said anew, that counts and what waited goes.
        f.reminders.done(QStringLiteral("a"));
        QCOMPARE(f.outbox.items().size(), 1);
        QVERIFY(due(f).isEmpty());
        f.next("POST", m_path + QStringLiteral("/a/complete")).done(answer({}));
        QVERIFY(f.outbox.items().isEmpty());
    }

    // Deleted on the web: asked for anew, it no longer shows.
    void whatIsGoneThereGoes()
    {
        Fixture f;
        start(f, {reminder("a", {}, -1)});
        f.reminders.done(QStringLiteral("a"));
        f.next("POST", m_path + QStringLiteral("/a/complete")).done({.status = 404, .root = {{QStringLiteral("error"), QStringLiteral("no")}}});
        f.next("GET", m_path).done(list({}));
        QVERIFY(due(f).isEmpty());
    }

    // HealthLog matches a value seconds after it came: a list in between still names it.
    void aValueNotYetMatchedStaysDone()
    {
        Fixture f;
        const QJsonObject weight = reminder("a", QStringLiteral("WEIGHT"), -1);
        start(f, {weight, reminder("b", {}, -1)});
        f.entry.save(EntryKind::Weight, {{QStringLiteral("value"), 72}}, m_now, {});
        f.next("POST", QStringLiteral("/api/measurements")).done(answer({}, 201));
        f.reminders.done(QStringLiteral("b"));
        f.next("POST", m_path + QStringLiteral("/b/complete")).done(answer({}));
        f.next("GET", m_path).done(list({weight}));
        QVERIFY(due(f).isEmpty());

        // The next time it is due again.
        m_now = m_now.addDays(7);
        f.reminders.reload();
        f.next("GET", m_path).done(list({reminder("a", QStringLiteral("WEIGHT"), -1)}));
        QCOMPARE(due(f), QStringList{QStringLiteral("a")});
    }

    // The list kept from that moment still names it, whenever it is shown again.
    void theKeptListDoesNotKnowTheValueEither()
    {
        Fixture f;
        const QJsonObject weight = reminder("a", QStringLiteral("WEIGHT"), -1);
        start(f, {weight, reminder("b", {}, -1)});
        f.entry.save(EntryKind::Weight, {{QStringLiteral("value"), 72}}, m_now, {});
        f.next("POST", QStringLiteral("/api/measurements")).done(answer({}, 201));
        f.reminders.done(QStringLiteral("b"));
        f.next("POST", m_path + QStringLiteral("/b/complete")).done(answer({}));
        f.next("GET", m_path).done(list({weight}));

        m_now = m_now.addSecs(600);
        f.reminders.reload();
        QCOMPARE(due(f), QStringList());
        f.next("GET", m_path).done(ApiReply());
        QCOMPARE(due(f), QStringList());

        // HealthLog's own answer decides.
        f.reminders.reload();
        f.next("GET", m_path).done(list({weight}));
        QCOMPARE(due(f), QStringList{QStringLiteral("a")});
    }

    // "Done" is no mood of 0, neither on Home nor in the history.
    void doneIsNoValue()
    {
        Fixture f;
        start(f, {reminder("a", {}, -1)});
        f.dashboard.reload();
        f.next("GET", QStringLiteral("/api/dashboard/summary")).done(answer({{QStringLiteral("metrics"), QJsonArray()}}));
        f.history.setKind(QStringLiteral("mood"));
        f.reminders.done(QStringLiteral("a"));
        QCOMPARE(f.tiles(), QStringList());
        QCOMPARE(f.history.waiting(), 0);
        f.next("POST", m_path + QStringLiteral("/a/complete")).done(answer({}));
        QCOMPARE(f.tiles(), QStringList());
    }

    // Nor does it hold back what HealthLog says of a value entered long before.
    void doneIsNoLateValue()
    {
        Fixture f;
        start(f, {reminder("b", {}, -1)});
        f.entry.save(EntryKind::Weight, {{QStringLiteral("value"), 72}}, m_now, {});
        f.next("POST", QStringLiteral("/api/measurements")).done(answer({}, 201));
        m_now = m_now.addSecs(7 * 3600);
        f.reminders.done(QStringLiteral("b"));
        f.next("POST", m_path + QStringLiteral("/b/complete")).done(answer({}));
        QJsonObject fresh = reminder("a", QStringLiteral("WEIGHT"), 0);
        fresh.insert(QStringLiteral("lastSatisfiedAt"), QJsonValue());
        f.next("GET", m_path).done(list({fresh}));
        QCOMPARE(due(f), QStringList{QStringLiteral("a")});
    }

    // Nor does a value that was taken back and goes only to be deleted there.
    void takenBackIsNoLateValue()
    {
        Fixture f;
        start(f, {});
        f.entry.save(EntryKind::Weight, {{QStringLiteral("value"), 72}}, m_now, {});
        f.next("POST", QStringLiteral("/api/measurements")).done(answer({}, 201));
        m_now = m_now.addSecs(7 * 3600);
        f.entry.save(EntryKind::Pulse, {{QStringLiteral("value"), 60}}, m_now, {});
        f.next("POST", QStringLiteral("/api/measurements")).done(ApiReply());
        f.entry.discard(f.entry.open().constFirst().toMap().value(QStringLiteral("id")).toString());
        f.outbox.flush();
        f.next("POST", QStringLiteral("/api/measurements")).done(answer({{QStringLiteral("id"), QStringLiteral("p")}}, 201));
        f.next("DELETE", QStringLiteral("/api/measurements/p")).done(answer({}));
        QVERIFY(f.outbox.items().isEmpty());

        QJsonObject fresh = reminder("a", QStringLiteral("WEIGHT"), 0);
        fresh.insert(QStringLiteral("lastSatisfiedAt"), QJsonValue());
        f.reminders.reload();
        f.next("GET", m_path).done(list({fresh}));
        QCOMPARE(due(f), QStringList{QStringLiteral("a")});
    }

    // Set up on the web after the value of the morning, it asks for the next one.
    void aValueFromBeforeTheReminderDoesNotCount()
    {
        Fixture f;
        start(f, {});
        f.entry.save(EntryKind::BloodPressure, {{QStringLiteral("systolic"), 120}, {QStringLiteral("diastolic"), 80}}, m_now, {});
        f.next("POST", QStringLiteral("/api/measurements")).done(answer({}, 201));
        m_now = m_now.addSecs(7 * 3600);
        QJsonObject fresh = reminder("a", QStringLiteral("BLOOD_PRESSURE_SYS"), 0);
        fresh.insert(QStringLiteral("lastSatisfiedAt"), QJsonValue());
        f.reminders.reload();
        f.next("GET", m_path).done(list({fresh}));
        QCOMPARE(due(f), QStringList{QStringLiteral("a")});
    }

    void thePulseOfABloodPressureCounts()
    {
        Fixture f;
        start(f, {reminder("a", QStringLiteral("PULSE"), -1), reminder("b", QStringLiteral("BLOOD_PRESSURE_SYS"), -1)});
        f.entry.save(EntryKind::BloodPressure, {{QStringLiteral("systolic"), 120}, {QStringLiteral("diastolic"), 80}}, m_now, {});
        QCOMPARE(due(f), QStringList{QStringLiteral("a")});
        f.entry.save(EntryKind::BloodPressure, {{QStringLiteral("systolic"), 120}, {QStringLiteral("diastolic"), 80}, {QStringLiteral("pulse"), 60}}, m_now, {});
        QVERIFY(due(f).isEmpty());
    }

    // A value of its kind does it, HealthLog works that out by itself; not one from before the last time.
    void aValueDoesIt()
    {
        Fixture f;
        start(f, {reminder("a", QStringLiteral("WEIGHT"), -1), reminder("b", QStringLiteral("PULSE"), -1)});
        f.entry.save(EntryKind::Weight, {{QStringLiteral("value"), 72}}, m_now.addDays(-8), {});
        QCOMPARE(due(f).size(), 2);
        f.entry.save(EntryKind::Weight, {{QStringLiteral("value"), 72}}, m_now, {});
        QCOMPARE(due(f), QStringList{QStringLiteral("b")});
    }

    void notAskedIsSaid()
    {
        Fixture f;
        f.signIn();
        QVERIFY(f.reminders.known());
        f.next("GET", m_path).done(ApiReply());
        QVERIFY(!f.reminders.known());
        f.reminders.reload();
        f.next("GET", m_path).done(list({}));
        QVERIFY(f.reminders.known());
        QVERIFY(f.reminders.asOf().isEmpty());

        // Nothing due is an answer too; without a newer one its age is said.
        f.reminders.reload();
        f.next("GET", m_path).done(ApiReply());
        QVERIFY(f.reminders.known());
        QVERIFY(f.reminders.failed());
        QVERIFY(!f.reminders.asOf().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestReminders)
#include "test_reminders.moc"
