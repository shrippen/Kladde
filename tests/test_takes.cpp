#include "appfixture.h"
#include "moments.h"

using kladde::DoseState;

// What HealthLog has recorded of one medication, corrected and removed (LF-51).
class TestTakes : public QObject
{
    Q_OBJECT

    const QString m_path = QStringLiteral("/api/medications/a/intake");
    const QString m_event = QStringLiteral("/api/medications/a/intake/e1");
    // Planned at 08:00, taken at 08:20, now it is noon.
    const QDateTime m_dose{QDate(2001, 3, 5), QTime(8, 0)};
    const QDateTime m_taken = m_dose.addSecs(20 * 60);
    const QDateTime m_noon = m_dose.addSecs(4 * 3600);

    static QJsonObject event(const QString &id, const QDateTime &slot, const QDateTime &taken)
    {
        return {{QStringLiteral("id"), id}, {QStringLiteral("scheduledFor"), kladde::utc(slot)},
                {QStringLiteral("takenAt"), taken.isValid() ? QJsonValue(kladde::utc(taken)) : QJsonValue()}, {QStringLiteral("skipped"), !taken.isValid()}};
    }

    static ApiReply events(const QJsonArray &list, int total = 0)
    {
        return answer({{QStringLiteral("events"), list}, {QStringLiteral("meta"), QJsonObject{{QStringLiteral("total"), std::max(total, int(list.size()))}}}});
    }

    void start(Fixture &f, const QJsonArray &list) const
    {
        f.takes.setClock([this] { return m_noon; });
        f.medications.setClock([this] { return m_noon; });
        f.signIn();
        f.name(QStringLiteral("anna"));
        f.takes.open(QStringLiteral("a"), QStringLiteral("Ramipril 5 mg"));
        f.next("GET", m_path).done(events(list));
    }

    // The page Medication's own answers, the dose taken.
    void loadPlan(Fixture &f, const QJsonArray &others = {}) const
    {
        const QJsonObject slot{{QStringLiteral("slotInstant"), kladde::utc(m_dose)}, {QStringLiteral("state"), QStringLiteral("taken")}, {QStringLiteral("takenAt"), kladde::utc(m_taken)},
                               {QStringLiteral("dueAt"), kladde::utc(m_dose.addSecs(-3600))}, {QStringLiteral("overdueSince"), kladde::utc(m_dose.addSecs(3600))},
                               {QStringLiteral("missedAfter"), kladde::utc(m_dose.addSecs(6 * 3600))}};
        QJsonArray planned{slot};
        for (const QJsonValue &other : others) {
            planned.append(other);
        }
        f.next("GET", QStringLiteral("/api/medications/resolved-slots")).done(answer({{QStringLiteral("from"), kladde::utc(m_dose.addDays(-2))}, {QStringLiteral("to"), kladde::utc(m_dose.addDays(8))},
            {QStringLiteral("medications"), QJsonArray{QJsonObject{{QStringLiteral("medicationId"), QStringLiteral("a")}, {QStringLiteral("slots"), planned}}}}}));
        ApiReply list;
        list.status = 200;
        list.root = {{QStringLiteral("data"), QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("name"), QStringLiteral("Ramipril")}, {QStringLiteral("lastTakenAt"), kladde::utc(m_taken)}}}}};
        f.next("GET", QStringLiteral("/api/medications/compliance"));
        f.next("GET", QStringLiteral("/api/medications")).done(list);
    }

    static QVariantMap row(const Fixture &f, int i = 0) { return f.takes.rows().value(i).toMap(); }
    static QVariantMap dose(const Fixture &f) { return f.medications.today().value(0).toMap(); }

private Q_SLOTS:
    void whatIsRecordedIsListed()
    {
        Fixture f;
        QJsonObject other = event(QStringLiteral("e3"), m_dose.addDays(-2), m_dose.addDays(-2));
        other.insert(QStringLiteral("doseTaken"), QStringLiteral("10 mg"));
        other.insert(QStringLiteral("autoRecorded"), true);
        start(f, {event(QStringLiteral("e1"), m_dose, m_taken), event(QStringLiteral("e2"), m_dose.addDays(-1), {}), other});
        QCOMPARE(f.takes.rows().size(), 3);
        QCOMPARE(row(f).value(QStringLiteral("when")).toString(), Moments::near(m_taken, m_noon));
        QCOMPARE(row(f).value(QStringLiteral("planned")).toString(), Moments::near(m_dose, m_noon));
        QVERIFY(row(f, 1).value(QStringLiteral("skipped")).toBool());
        // The time too, however long ago.
        const QLocale locale;
        QCOMPARE(row(f, 2).value(QStringLiteral("when")).toString(), locale.toString(m_dose.addDays(-2), QLocale::ShortFormat));
        QCOMPARE(row(f, 2).value(QStringLiteral("amount")).toString(), QStringLiteral("10 mg"));
        QVERIFY(row(f, 2).value(QStringLiteral("automatic")).toBool());
        QVERIFY(!f.takes.more());
    }

    // Corrected: at once in the list, in today's doses and as the last one; HealthLog has the last word.
    void aCorrectionCountsAtOnce()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e1"), m_dose, m_taken)});
        loadPlan(f);
        const QDateTime at = m_dose.addSecs(-10 * 60);
        QVERIFY(f.takes.change(QStringLiteral("e1"), at));
        QCOMPARE(f.takes.rows().size(), 1);
        QCOMPARE(row(f).value(QStringLiteral("when")).toString(), Moments::near(at, m_noon));
        QVERIFY(row(f).value(QStringLiteral("waits")).toBool());
        QCOMPARE(dose(f).value(QStringLiteral("state")).toInt(), int(DoseState::Unsure));
        QCOMPARE(f.medications.list().value(0).toMap().value(QStringLiteral("last")).toString(), Moments::near(at, m_noon));
        // It can get another id there: not to be changed again before HealthLog's answer.
        QVERIFY(!f.takes.change(QStringLiteral("e1"), m_dose));
        QVERIFY(row(f).value(QStringLiteral("id")).toString().isEmpty());
        QCOMPARE(f.entry.open().constFirst().toMap().value(QStringLiteral("what")).toInt(), int(Entry::Change));

        const Call sent = f.next("PUT", m_event);
        const QJsonObject body = QJsonDocument::fromJson(sent.body).object();
        QCOMPARE(body.value(QStringLiteral("takenAt")).toString(), kladde::utc(at));
        QCOMPARE(body.value(QStringLiteral("skipped")), QJsonValue(false));
        sent.done(answer({}));
        QVERIFY(!row(f).value(QStringLiteral("waits")).toBool());
        QVERIFY(row(f).value(QStringLiteral("id")).toString().isEmpty());
        f.next("GET", m_path).done(events({event(QStringLiteral("e9"), m_dose, at)}));
        QCOMPARE(row(f).value(QStringLiteral("id")).toString(), QStringLiteral("e9"));
    }

    // Taken yesterday instead: today's dose is open, as HealthLog will say too.
    void aCorrectionToAnotherDayOpensTheDose()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e1"), m_dose, m_taken)});
        loadPlan(f);
        QVERIFY(f.takes.change(QStringLiteral("e1"), m_taken.addDays(-1)));
        QCOMPARE(dose(f).value(QStringLiteral("state")).toInt(), int(DoseState::Overdue));
        QVERIFY(dose(f).value(QStringLiteral("open")).toBool());
        QCOMPARE(row(f).value(QStringLiteral("planned")).toString(), QString());
    }

    // Which dose it is then, HealthLog has yet to say: not open to be taken again.
    void aCorrectedDoseIsNotOpen()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e1"), m_dose, m_taken)});
        loadPlan(f); // the window opens an hour before the dose
        QVERIFY(f.takes.change(QStringLiteral("e1"), m_dose.addSecs(-90 * 60)));
        QCOMPARE(dose(f).value(QStringLiteral("state")).toInt(), int(DoseState::Unsure));
        QVERIFY(!dose(f).value(QStringLiteral("open")).toBool());
        QVERIFY(f.medications.due().isEmpty());
        f.medications.take(QStringLiteral("a"), kladde::utc(m_dose));
        QCOMPARE(f.entry.open().size(), 1);
    }

    // Of two plans: the weekly dose of two days ago counts for days, and HealthLog names no plan.
    void aCorrectedDoseOfTwoPlansIsNotOpen()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e1"), m_dose, m_taken)});
        const QDateTime weekly = m_dose.addDays(-2);
        loadPlan(f, {QJsonObject{{QStringLiteral("slotInstant"), kladde::utc(weekly)}, {QStringLiteral("state"), QStringLiteral("taken")}, {QStringLiteral("takenAt"), kladde::utc(weekly)},
                                 {QStringLiteral("dueAt"), kladde::utc(weekly.addSecs(-3600))}, {QStringLiteral("overdueSince"), kladde::utc(weekly.addSecs(3600))},
                                 {QStringLiteral("missedAfter"), kladde::utc(weekly.addDays(5))}}});
        QVERIFY(f.takes.change(QStringLiteral("e1"), m_dose.addSecs(-90 * 60)));
        const QVariantList today = f.medications.today();
        QVERIFY(!today.isEmpty());
        for (const QVariant &one : today) {
            QVERIFY(!one.toMap().value(QStringLiteral("open")).toBool());
        }
    }

    // It may land on another one's dose, and there replace it: that one waits for the answer too.
    void nothingElseChangesUntilTheAnswer()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e2"), m_dose.addSecs(3 * 3600), m_dose.addSecs(3 * 3600)), event(QStringLiteral("e1"), m_dose, {})});
        loadPlan(f);
        QVERIFY(f.takes.change(QStringLiteral("e2"), m_dose.addSecs(600)));
        QVERIFY(!f.takes.remove(QStringLiteral("e1")));
        QVERIFY(!f.takes.change(QStringLiteral("e1"), m_dose));
        QCOMPARE(dose(f).value(QStringLiteral("state")).toInt(), int(DoseState::Unsure));
        for (int i = 0; i < 2; ++i) {
            QVERIFY(row(f, i).value(QStringLiteral("id")).toString().isEmpty());
        }

        f.next("PUT", QStringLiteral("/api/medications/a/intake/e2")).done(answer({}));
        f.next("GET", m_path).done(events({event(QStringLiteral("e1"), m_dose, m_dose.addSecs(600))}));
        QVERIFY(f.takes.remove(QStringLiteral("e1")));
    }

    // Its answer was lost, and the list too: what it replaced must not go before HealthLog is asked.
    void aLostCorrectionHoldsTheOthers()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e2"), m_dose.addSecs(3 * 3600), m_dose.addSecs(3 * 3600)), event(QStringLiteral("e1"), m_dose, {})});
        QVERIFY(f.takes.change(QStringLiteral("e2"), m_dose.addSecs(600)));
        const QString path = QStringLiteral("/api/medications/a/intake/e2");
        f.next("PUT", path).done(ApiReply());
        f.outbox.flush();
        ApiReply gone;
        gone.status = 404;
        gone.root = {{QStringLiteral("data"), QJsonValue()}, {QStringLiteral("error"), QStringLiteral("Intake not found")}};
        f.next("PUT", path).done(gone);
        f.next("GET", m_path).done(ApiReply());
        QVERIFY(f.takes.unsure());
        QVERIFY(!f.takes.remove(QStringLiteral("e1")));

        // Opened again, still without a connection.
        f.takes.open(QStringLiteral("a"), QStringLiteral("Ramipril 5 mg"));
        const Call asked = f.next("GET", m_path);
        QVERIFY(f.takes.unsure());
        asked.done(events({event(QStringLiteral("e1"), m_dose, m_dose.addSecs(600))}));
        QVERIFY(!f.takes.unsure());
        QVERIFY(f.takes.remove(QStringLiteral("e1")));
    }

    // "Try again" while the correction waits: it goes too, not only the list.
    void tryingAgainSendsWhatWaits()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e1"), m_dose, m_taken)});
        QVERIFY(f.takes.change(QStringLiteral("e1"), m_dose.addSecs(600)));
        f.next("PUT", m_event).done(ApiReply());
        QVERIFY(f.takes.unsure());
        f.takes.reload();
        f.next("PUT", m_event).done(answer({}));
        QVERIFY(f.outbox.items().isEmpty());
    }

    // Taken back after its answer was lost: HealthLog may have it all the same.
    void aLostCorrectionTakenBackHoldsTheOthers()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e2"), m_dose.addSecs(3 * 3600), m_dose.addSecs(3 * 3600)), event(QStringLiteral("e1"), m_dose, {})});
        QVERIFY(f.takes.change(QStringLiteral("e2"), m_dose.addSecs(600)));
        f.next("PUT", QStringLiteral("/api/medications/a/intake/e2")).done(ApiReply());
        f.outbox.discard(f.outbox.items().constFirst().id);
        QVERIFY(f.takes.unsure());
        QVERIFY(!f.takes.remove(QStringLiteral("e1")));
        f.next("GET", m_path).done(events({event(QStringLiteral("e1"), m_dose, m_dose.addSecs(600))}));
        QVERIFY(!f.takes.unsure());

        // Never sent: nothing to ask.
        QVERIFY(f.takes.change(QStringLiteral("e1"), m_dose.addSecs(1200)));
        f.outbox.discard(f.outbox.items().constFirst().id);
        QVERIFY(!f.takes.loading());
    }

    // Taken hours before and pinned to its dose: it stays there, here and in HealthLog.
    void anEarlyTakeStaysPinned()
    {
        Fixture f;
        const QDateTime early = m_dose.addSecs(-150 * 60);
        QJsonObject pinned = event(QStringLiteral("e1"), m_dose, early);
        pinned.insert(QStringLiteral("attributionSource"), QStringLiteral("USER_PIN"));
        start(f, {pinned, event(QStringLiteral("e2"), m_dose.addDays(-1), {})});
        loadPlan(f);
        QVERIFY(f.takes.change(QStringLiteral("e1"), early.addSecs(-600)));
        QCOMPARE(dose(f).value(QStringLiteral("state")).toInt(), int(DoseState::Taken));
        QCOMPARE(row(f).value(QStringLiteral("planned")).toString(), Moments::near(m_dose, m_noon));
        const QJsonObject body = QJsonDocument::fromJson(f.next("PUT", m_event).body).object();
        QCOMPARE(body.value(QStringLiteral("forceSlotInstant")).toString(), kladde::utc(m_dose));
        // Nothing is unsure: the others can be changed.
        QVERIFY(f.takes.remove(QStringLiteral("e2")));
    }

    // One left out keeps its dose when it turns out taken.
    void aSkippedDoseIsTakenAfterAll()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e1"), m_dose, {})});
        loadPlan(f);
        QVERIFY(f.takes.keepsDose(QStringLiteral("e1"), m_dose.addSecs(2 * 3600)));
        QVERIFY(!f.takes.keepsDose(QStringLiteral("e1"), m_dose.addSecs(-3600)));
        QVERIFY(f.takes.change(QStringLiteral("e1"), m_dose.addSecs(2 * 3600)));
        QCOMPARE(dose(f).value(QStringLiteral("state")).toInt(), int(DoseState::Taken));
        QVERIFY(!QJsonDocument::fromJson(f.next("PUT", m_event).body).object().contains(QStringLiteral("forceSlotInstant")));
    }

    // It arrived, its answer did not: under the new id HealthLog has it, the old one is gone.
    void aCorrectionWhoseAnswerWasLostIsLookedUp()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e1"), m_dose, m_taken)});
        QVERIFY(f.takes.change(QStringLiteral("e1"), m_dose));
        f.next("PUT", m_event).done(ApiReply());
        f.outbox.flush();
        ApiReply gone;
        gone.status = 404;
        gone.root = {{QStringLiteral("data"), QJsonValue()}, {QStringLiteral("error"), QStringLiteral("Intake not found")}};
        f.next("PUT", m_event).done(gone);
        f.next("GET", m_path).done(events({event(QStringLiteral("e9"), m_dose, m_dose)}));
        QCOMPARE(row(f).value(QStringLiteral("id")).toString(), QStringLiteral("e9"));
        QCOMPARE(f.entry.open().constFirst().toMap().value(QStringLiteral("note")).toString(),
                 QStringLiteral("HealthLog may have it already: look at the recorded doses, then discard this."));
    }

    // Removed: the dose is open again and can be recorded anew.
    void aRemovedDoseIsOpenAgain()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e1"), m_dose, m_taken)});
        loadPlan(f);
        QCOMPARE(dose(f).value(QStringLiteral("state")).toInt(), int(DoseState::Taken));
        QVERIFY(f.takes.remove(QStringLiteral("e1")));
        QVERIFY(f.takes.rows().isEmpty());
        QCOMPARE(dose(f).value(QStringLiteral("state")).toInt(), int(DoseState::Overdue));
        QVERIFY(dose(f).value(QStringLiteral("open")).toBool());
        QCOMPARE(f.medications.list().value(0).toMap().value(QStringLiteral("last")).toString(), QString());

        f.medications.take(QStringLiteral("a"), kladde::utc(m_dose));
        QCOMPARE(dose(f).value(QStringLiteral("state")).toInt(), int(DoseState::Taken));
        QCOMPARE(f.takes.rows().size(), 1);
        // In this order, or the new one would go.
        f.next("DELETE", m_event).done(answer({}));
        f.next("POST", m_path).done(answer({}, 201));
    }

    // A refusal leaves it as HealthLog has it.
    void aRefusedCorrectionIsTakenBack()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e1"), m_dose, m_taken)});
        QVERIFY(f.takes.change(QStringLiteral("e1"), m_dose));
        ApiReply no;
        no.status = 404;
        no.root = {{QStringLiteral("data"), QJsonValue()}, {QStringLiteral("error"), QStringLiteral("Intake not found")}};
        f.next("PUT", m_event).done(no);
        QCOMPARE(row(f).value(QStringLiteral("when")).toString(), Moments::near(m_taken, m_noon));
        QCOMPARE(row(f).value(QStringLiteral("id")).toString(), QStringLiteral("e1"));
        QCOMPARE(f.entry.open().constFirst().toMap().value(QStringLiteral("note")).toString(), QStringLiteral("The entry is no longer in HealthLog."));
    }

    // As needed it is planned for no time, before and after.
    void oneAsNeededHasNoPlannedTime()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e1"), m_taken, m_taken)});
        QCOMPARE(row(f).value(QStringLiteral("planned")).toString(), QString());
        QVERIFY(f.takes.change(QStringLiteral("e1"), m_dose));
        QCOMPARE(row(f).value(QStringLiteral("planned")).toString(), QString());
    }

    void aTimeToComeIsRefused()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e1"), m_dose, m_taken)});
        QVERIFY(!f.takes.change(QStringLiteral("e1"), m_noon.addSecs(60)));
        QVERIFY(!f.takes.change(QStringLiteral("e2"), m_dose));
        QVERIFY(f.entry.open().isEmpty());
    }

    void olderOnesComeOnRequest()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e1"), m_dose, m_taken)});
        f.takes.open(QStringLiteral("a"), QStringLiteral("Ramipril 5 mg"));
        f.next("GET", m_path).done(events({event(QStringLiteral("e1"), m_dose, m_taken)}, 60));
        QVERIFY(f.takes.more());
        f.takes.loadMore();
        const Call second = f.next("GET", m_path);
        QCOMPARE(second.path, kladde::takesPath(QStringLiteral("a"), 100));
        second.done(events({event(QStringLiteral("e1"), m_dose, m_taken), event(QStringLiteral("e2"), m_dose.addDays(-1), m_dose.addDays(-1))}, 60));
        QCOMPARE(f.takes.rows().size(), 2);
        QVERIFY(!f.takes.more());
    }

    // Without a connection the older ones can be asked for again.
    void olderOnesCanBeAskedForAgain()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e1"), m_dose, m_taken)});
        f.takes.open(QStringLiteral("a"), QStringLiteral("Ramipril 5 mg"));
        f.next("GET", m_path).done(events({event(QStringLiteral("e1"), m_dose, m_taken)}, 60));
        f.takes.loadMore();
        f.next("GET", m_path).done(ApiReply());
        QVERIFY(f.takes.more());

        // Nor does the answer to a correction take the wish away.
        QVERIFY(f.takes.change(QStringLiteral("e1"), m_dose));
        f.takes.loadMore();
        f.next("GET", m_path);
        f.next("PUT", m_event).done(answer({}));
        f.next("GET", m_path).done(events({event(QStringLiteral("e1"), m_dose, m_dose)}, 60));
        QVERIFY(!f.takes.more());
    }

    void signingOutLeavesNothing()
    {
        Fixture f;
        start(f, {event(QStringLiteral("e1"), m_dose, m_taken)});
        f.session.logout();
        QVERIFY(f.takes.rows().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestTakes)
#include "test_takes.moc"
