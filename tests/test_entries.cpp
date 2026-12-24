#include "appfixture.h"

#include "readings.h"

// Looking at, changing and deleting what HealthLog has (LF-60).
class TestEntries : public QObject
{
    Q_OBJECT

    QTemporaryDir m_settings;

    static QJsonObject row(const QString &id, double value, const QString &at, const QString &source = QStringLiteral("MANUAL"),
                           const QString &notes = {})
    {
        return {{QStringLiteral("id"), id}, {QStringLiteral("value"), value}, {QStringLiteral("measuredAt"), at},
                {QStringLiteral("source"), source}, {QStringLiteral("notes"), notes.isEmpty() ? QJsonValue() : QJsonValue(notes)}};
    }
    static ApiReply list(const QJsonArray &rows, int total = -1)
    {
        return answer({{QStringLiteral("measurements"), rows},
                       {QStringLiteral("meta"), QJsonObject{{QStringLiteral("total"), total < 0 ? int(rows.size()) : total}}}});
    }
    // "72.5 by hand", one per row; "+" where it waits.
    static QStringList shown(const Fixture &f)
    {
        QStringList out;
        for (const QVariant &v : f.entries.rows()) {
            const QVariantMap m = v.toMap();
            out << m.value(QStringLiteral("text")).toString() + QLatin1Char(' ') + m.value(QStringLiteral("source")).toString()
                    + (m.value(QStringLiteral("waits")).toBool() ? QStringLiteral(" +") : QString());
        }
        return out;
    }
    // It may have done it all the same.
    static ApiReply overloaded() { return {.status = 502, .root = {{QStringLiteral("error"), QStringLiteral("no")}}}; }
    static QJsonObject bodyOf(const Call &call) { return QJsonDocument::fromJson(call.body).object(); }

    static QString part(const char *type) { return QStringLiteral("/api/measurements?type=") + QLatin1String(type) + QLatin1Char('&'); }
    static inline const auto Weights = QStringLiteral("/api/measurements?type=WEIGHT&");
    static inline const auto Morning = QStringLiteral("2001-03-05T06:30:00.000Z");
    static inline const auto Earlier = QStringLiteral("2001-03-04T06:30:00.000Z");

    // Signed in, two weights on screen: 72.5 by hand and 73 of the Withings scale.
    static void openWeights(Fixture &f)
    {
        f.signIn();
        f.name(QStringLiteral("weber"));
        f.entries.open(EntryKind::Weight);
        f.next("GET", Weights).done(list({row(QStringLiteral("a"), 72.5, Morning), row(QStringLiteral("b"), 73, Earlier, QStringLiteral("WITHINGS"))}));
    }

private Q_SLOTS:
    // Blood pressure is changed with a call for each value: a later change waits for all of them.
    void aLaterChangeWaitsForEveryCall()
    {
        Fixture f;
        f.signIn();
        f.name(QStringLiteral("anna"));
        const auto put = [](const char *path, int v) { return kladde::OutboxCall{kladde::OutboxCall::Verb::Put, QLatin1String(path), QJsonObject{{QStringLiteral("v"), v}}}; };
        f.outbox.add({put("/sys", 120), put("/dia", 70)}, {});
        f.outbox.add({put("/dia", 80), put("/pulse", 60)}, {});
        f.outbox.add({put("/pulse", 65)}, {});
        f.next("PUT", QStringLiteral("/sys")).done(answer({}, 503));
        QStringList order;
        while (!f.outbox.items().isEmpty()) {
            f.outbox.flush();
            const Call call = f.next("PUT", QStringLiteral("/"));
            order << call.path + QString::fromUtf8(call.body);
            call.done(answer({}));
            QVERIFY(order.size() < 6);
        }
        QCOMPARE(order, QStringList({QStringLiteral("/sys{\"v\":120}"), QStringLiteral("/dia{\"v\":70}"), QStringLiteral("/dia{\"v\":80}"),
                                     QStringLiteral("/pulse{\"v\":60}"), QStringLiteral("/pulse{\"v\":65}")}));
    }

    void initTestCase()
    {
        QLocale::setDefault(QLocale::c());
        QCoreApplication::setOrganizationName(QStringLiteral("kladde-test"));
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_settings.path());
    }

    void aBloodPressureIsOneReading()
    {
        const auto readings = kladde::parseReadings(EntryKind::BloodPressure, {
            {QStringLiteral("systolic"), {row(QStringLiteral("s1"), 128, Morning), row(QStringLiteral("s2"), 130, Earlier), row(QStringLiteral("s3"), 120, QStringLiteral("2001-03-03T06:30:00.000Z"))}},
            {QStringLiteral("diastolic"), {row(QStringLiteral("d1"), 82, Morning), row(QStringLiteral("d2"), 85, Earlier)}},
            {QStringLiteral("pulse"), {row(QStringLiteral("p1"), 64, Morning), row(QStringLiteral("p2"), 99, Earlier, QStringLiteral("WITHINGS"))}}});
        // The third has no other half; the second's pulse is another device's.
        QCOMPARE(readings.size(), 2);
        QCOMPARE(readings[0].values, (QHash<QString, double>{{QStringLiteral("systolic"), 128}, {QStringLiteral("diastolic"), 82}, {QStringLiteral("pulse"), 64}}));
        QVERIFY(!readings[1].values.contains(QStringLiteral("pulse")));
        QCOMPARE(readings[0].id(), QStringLiteral("s1"));

        // Another diastolic value: that row alone. The pulse emptied: its row goes.
        kladde::Reading after = readings[0];
        after.values[QStringLiteral("diastolic")] = 80;
        after.values.remove(QStringLiteral("pulse"));
        const auto calls = kladde::changeCalls(readings[0], after);
        QCOMPARE(calls.size(), 2);
        QCOMPARE(calls[0].path, QStringLiteral("/api/measurements/d1"));
        QCOMPARE(calls[0].body.toObject(), (QJsonObject{{QStringLiteral("value"), 80}}));
        QCOMPARE(calls[1].verb, kladde::OutboxCall::Verb::Delete);
        QCOMPARE(calls[1].path, QStringLiteral("/api/measurements/p1"));
        QVERIFY(kladde::changeCalls(after, after).isEmpty());
    }

    void aMoodIsReadAndChanged()
    {
        const QJsonObject mood{{QStringLiteral("id"), QStringLiteral("m")}, {QStringLiteral("mood"), QStringLiteral("GUT")},
                               {QStringLiteral("moodLoggedAt"), Morning}, {QStringLiteral("note"), QStringLiteral("sun")}};
        const auto readings = kladde::parseReadings(EntryKind::Mood, {{QStringLiteral("value"), {mood}}});
        QCOMPARE(readings.value(0).values.value(QStringLiteral("value")), 4.0);
        kladde::Reading after = readings[0];
        after.values[QStringLiteral("value")] = 2;
        after.note.clear();
        const auto calls = kladde::changeCalls(readings[0], after);
        QCOMPARE(calls.value(0).path, QStringLiteral("/api/mood-entries/m"));
        QCOMPARE(calls.value(0).body.toObject(), (QJsonObject{{QStringLiteral("mood"), QStringLiteral("SCHLECHT")}, {QStringLiteral("note"), QJsonValue()}}));
    }

    void aChangeShowsAtOnceAndGoesOut()
    {
        Fixture f;
        openWeights(f);
        QCOMPARE(shown(f), (QStringList{QStringLiteral("72.5 by hand"), QStringLiteral("73 Withings")}));

        const QVariantMap first = f.entries.rows().value(0).toMap();
        f.entries.change(QStringLiteral("a"), {{QStringLiteral("value"), QStringLiteral("71,5")}}, first.value(QStringLiteral("at")).toDateTime(), QStringLiteral("late"));
        QCOMPARE(shown(f).constFirst(), QStringLiteral("71.5 by hand +"));
        const Call put = f.next("PUT", QStringLiteral("/api/measurements/a"));
        QCOMPARE(bodyOf(put), (QJsonObject{{QStringLiteral("value"), 71.5}, {QStringLiteral("notes"), QStringLiteral("late")}}));
        put.done(answer({}));

        // Sent, and asked for again: still the new value until the answer has it.
        QCOMPARE(shown(f).constFirst(), QStringLiteral("71.5 by hand"));
        f.next("GET", Weights).done(list({row(QStringLiteral("a"), 71.5, Morning, QStringLiteral("MANUAL"), QStringLiteral("late"))}));
        QCOMPARE(shown(f), QStringList{QStringLiteral("71.5 by hand")});
    }

    // HealthLog keeps a connected service's number; time and note may be changed.
    void aServicesValueStays()
    {
        Fixture f;
        openWeights(f);
        const QVariantMap scale = f.entries.rows().value(1).toMap();
        QVERIFY(!scale.value(QStringLiteral("ours")).toBool());
        f.entries.change(QStringLiteral("b"), {{QStringLiteral("value"), QStringLiteral("60")}}, scale.value(QStringLiteral("at")).toDateTime(), QStringLiteral("shoes"));
        QCOMPARE(bodyOf(f.next("PUT", QStringLiteral("/api/measurements/b"))), (QJsonObject{{QStringLiteral("notes"), QStringLiteral("shoes")}}));
        QCOMPARE(shown(f).value(1), QStringLiteral("73 Withings +"));
    }

    void aDeletionCanBeUndone()
    {
        Fixture f;
        openWeights(f);
        f.entries.remove(QStringLiteral("a"));
        QCOMPARE(shown(f), QStringList{QStringLiteral("73 Withings")});
        QCOMPARE(f.entries.deleted(), QStringLiteral("72.5"));
        f.next("DELETE", QStringLiteral("/api/measurements/a")).done(answer({}));
        f.next("GET", Weights).done(list({row(QStringLiteral("b"), 73, Earlier, QStringLiteral("WITHINGS"))}));

        // It went out: HealthLog brings it back.
        f.entries.restore();
        QVERIFY(f.entries.deleted().isEmpty());
        const Call back = f.next("POST", QStringLiteral("/api/measurements/restore"));
        QCOMPARE(bodyOf(back), (QJsonObject{{QStringLiteral("ids"), QJsonArray{QStringLiteral("a")}}}));
        back.done(answer({}));
        f.next("GET", Weights).done(list({row(QStringLiteral("a"), 72.5, Morning), row(QStringLiteral("b"), 73, Earlier, QStringLiteral("WITHINGS"))}));
        QCOMPARE(shown(f).size(), 2);
    }

    // Undone before it could go out: nothing goes out.
    void aWaitingDeletionIsTakenBack()
    {
        Fixture f;
        f.signIn(); // nobody said who this is: the queue waits
        f.entries.open(EntryKind::Weight);
        f.next("GET", Weights).done(list({row(QStringLiteral("a"), 72.5, Morning)}));
        f.entries.remove(QStringLiteral("a"));
        QVERIFY(shown(f).isEmpty());
        f.entries.restore();
        QCOMPARE(shown(f), QStringList{QStringLiteral("72.5 by hand")});
        QVERIFY(f.outbox.items().isEmpty());
    }

    // HealthLog gives a new value of the same moment the id of the deleted one: a deletion sent
    // once more after it would take the right value.
    void theRightValueWaitsForTheDeletion()
    {
        Fixture f;
        openWeights(f);
        f.entries.remove(QStringLiteral("a"));
        const QDateTime morning = QDateTime::fromString(Morning, Qt::ISODateWithMs);
        f.entry.save(EntryKind::Weight, {{QStringLiteral("value"), 72}}, morning, {});
        f.entry.save(EntryKind::Weight, {{QStringLiteral("value"), 71}}, morning.addSecs(3600), {});
        f.next("DELETE", QStringLiteral("/api/measurements/a")).done(overloaded());

        // The one of another moment does not wait.
        const Call other = f.next("POST", QStringLiteral("/api/measurements"));
        QCOMPARE(bodyOf(other).value(QStringLiteral("value")).toDouble(), 71.0);
        other.done(answer({{QStringLiteral("id"), QStringLiteral("c")}}, 201));

        f.outbox.flush();
        f.next("DELETE", QStringLiteral("/api/measurements/a")).done(answer({}));
        QCOMPARE(bodyOf(f.next("POST", QStringLiteral("/api/measurements"))).value(QStringLiteral("value")).toDouble(), 72.0);
    }

    // The same for its undoing.
    void theUndoingWaitsForTheDeletion()
    {
        Fixture f;
        openWeights(f);
        f.entries.remove(QStringLiteral("a"));
        f.next("DELETE", QStringLiteral("/api/measurements/a")).done(overloaded());
        f.entries.restore();
        f.next("DELETE", QStringLiteral("/api/measurements/a")).done(overloaded());
        QVERIFY(std::none_of(f.calls.begin(), f.calls.end(), [](const Call &c) { return c.verb == "POST"; }));
        f.outbox.flush();
        f.next("DELETE", QStringLiteral("/api/measurements/a")).done(answer({}));
        f.next("POST", QStringLiteral("/api/measurements/restore")).done(answer({}));
        QVERIFY(f.outbox.items().isEmpty());
    }

    // And deleted again after the undoing.
    void theSecondDeletionWaitsForTheUndoing()
    {
        Fixture f;
        openWeights(f);
        f.entries.remove(QStringLiteral("a"));
        f.next("DELETE", QStringLiteral("/api/measurements/a")).done(answer({}));
        f.entries.restore();
        f.next("POST", QStringLiteral("/api/measurements/restore")).done(overloaded());
        QVERIFY(f.entries.remove(QStringLiteral("a")));
        f.next("POST", QStringLiteral("/api/measurements/restore")).done(overloaded());
        QVERIFY(std::none_of(f.calls.begin(), f.calls.end(), [](const Call &c) { return c.verb == "DELETE"; }));
        f.outbox.flush();
        f.next("POST", QStringLiteral("/api/measurements/restore")).done(answer({}));
        f.next("DELETE", QStringLiteral("/api/measurements/a")).done(answer({}));
        QVERIFY(f.outbox.items().isEmpty());
    }

    // Deleted on the web meanwhile: that is what was asked for.
    void whatIsGoneAlreadyIsDeleted()
    {
        Fixture f;
        openWeights(f);
        f.entries.remove(QStringLiteral("a"));
        ApiReply gone;
        gone.status = 404;
        gone.root = {{QStringLiteral("data"), QJsonValue()}, {QStringLiteral("error"), QStringLiteral("not found")}};
        f.next("DELETE", QStringLiteral("/api/measurements/a")).done(gone);
        QVERIFY(f.outbox.items().isEmpty());
    }

    void olderOnesComeByPage()
    {
        Fixture f;
        f.signIn();
        f.entries.open(EntryKind::Weight);
        f.next("GET", Weights).done(list({row(QStringLiteral("a"), 72.5, Morning)}, 2));
        QVERIFY(f.entries.more());
        f.entries.loadMore();
        const Call older = f.next("GET", Weights);
        QVERIFY(older.path.contains(QLatin1String("offset=1")));
        // Without a connection what is there stays.
        older.done(answer({}, 500));
        QVERIFY(!f.entries.error().isEmpty());
        QCOMPARE(shown(f).size(), 1);
        f.entries.loadMore();
        f.next("GET", Weights).done(list({row(QStringLiteral("b"), 73, Earlier)}, 2));
        QCOMPARE(shown(f).size(), 2);
        QVERIFY(!f.entries.more());
        QVERIFY(f.entries.error().isEmpty());
    }

    // What was sent asks again for all that is on screen, not for the first page alone.
    void olderOnesStayAfterAChange()
    {
        Fixture f;
        f.signIn();
        f.name(QStringLiteral("weber"));
        f.entries.open(EntryKind::Weight);
        QJsonArray first;
        for (int i = 0; i < 50; ++i) {
            first << row(QStringLiteral("a%1").arg(i), 70, Morning);
        }
        f.next("GET", Weights).done(list(first, 51));
        f.entries.loadMore();
        f.next("GET", Weights).done(list({row(QStringLiteral("b"), 73, Earlier)}, 51));
        f.entries.change(QStringLiteral("a0"), {{QStringLiteral("value"), 71}}, QDateTime::fromString(Morning, Qt::ISODateWithMs), {});
        f.next("PUT", QStringLiteral("/api/measurements/a0")).done(answer({}));
        const Call again = f.next("GET", Weights);
        QVERIFY2(again.path.contains(QLatin1String("limit=51&")), qPrintable(again.path));
        first << row(QStringLiteral("b"), 73, Earlier);
        again.done(list(first, 51));
        QCOMPARE(shown(f).size(), 51);
        // Kept for a start without a connection: this list, not the one before the change.
        Entries later(&f.session, &f.cache, &f.units, &f.outbox);
        later.open(EntryKind::Weight);
        QCOMPARE(later.rows().size(), 51);
        f.entries.remove(QStringLiteral("b"));
        QCOMPARE(f.outbox.items().size(), 1);

        // Gone meanwhile: said, not swallowed.
        QVERIFY(!f.entries.remove(QStringLiteral("nobody")));
    }

    // Deleted twice (the first answer got lost), HealthLog keeps its rows apart: all are named.
    void aBloodPressureComesBackWhole()
    {
        const auto readings = kladde::parseReadings(EntryKind::BloodPressure, {
            {QStringLiteral("systolic"), {row(QStringLiteral("s"), 128, Morning)}}, {QStringLiteral("diastolic"), {row(QStringLiteral("d"), 82, Morning)}},
            {QStringLiteral("pulse"), {row(QStringLiteral("p"), 64, Morning)}}});
        QCOMPARE(kladde::restoreCalls(readings[0]).value(0).body.toObject(),
                 (QJsonObject{{QStringLiteral("ids"), QJsonArray{QStringLiteral("s"), QStringLiteral("d"), QStringLiteral("p")}}}));
    }

    // The pulse taken out before stays out.
    void whatWasTakenOutStaysOut()
    {
        Fixture f;
        f.signIn();
        f.name(QStringLiteral("weber"));
        f.entries.open(EntryKind::BloodPressure);
        f.next("GET", part("BLOOD_PRESSURE_SYS")).done(list({row(QStringLiteral("s"), 128, Morning)}));
        f.next("GET", part("BLOOD_PRESSURE_DIA")).done(list({row(QStringLiteral("d"), 82, Morning)}));
        f.next("GET", part("PULSE")).done(list({row(QStringLiteral("p"), 64, Morning)}));
        f.entries.change(QStringLiteral("s"), {{QStringLiteral("systolic"), 128}, {QStringLiteral("diastolic"), 82}}, QDateTime::fromString(Morning, Qt::ISODateWithMs), {});
        f.entries.remove(QStringLiteral("s"));
        f.next("DELETE", QStringLiteral("/api/measurements/p")).done(answer({}));
        f.next("DELETE", QStringLiteral("/api/measurements/s")).done(answer({}));
        f.entries.restore();
        QCOMPARE(bodyOf(f.next("POST", QStringLiteral("/api/measurements/restore"))), (QJsonObject{{QStringLiteral("ids"), QJsonArray{QStringLiteral("s"), QStringLiteral("d")}}}));
    }

    // What the phone syncs has no pulse here and keeps its time: a mean of the heart rate at the
    // same moment, of the same source, is not the cuff's.
    void thePhonesPressureKeepsItsTime()
    {
        const auto phone = QStringLiteral("APPLE_HEALTH");
        QJsonObject mean = row(QStringLiteral("mean"), 71, Earlier);
        mean.insert(QStringLiteral("externalId"), QStringLiteral("stats:HKQuantityTypeIdentifierHeartRate:1"));
        const auto readings = kladde::parseReadings(EntryKind::BloodPressure, {
            {QStringLiteral("systolic"), {row(QStringLiteral("s"), 128, Morning, phone), row(QStringLiteral("s2"), 130, Earlier)}},
            {QStringLiteral("diastolic"), {row(QStringLiteral("d"), 82, Morning, phone), row(QStringLiteral("d2"), 85, Earlier)}},
            {QStringLiteral("pulse"), {row(QStringLiteral("p"), 64, Morning, phone), mean}}});
        QVERIFY(!readings[0].values.contains(QStringLiteral("pulse")));
        QVERIFY(!readings[1].values.contains(QStringLiteral("pulse")));

        Fixture f;
        f.signIn();
        f.name(QStringLiteral("weber"));
        f.entries.open(EntryKind::BloodPressure);
        f.next("GET", part("BLOOD_PRESSURE_SYS")).done(list({row(QStringLiteral("s"), 128, Morning, phone)}));
        f.next("GET", part("BLOOD_PRESSURE_DIA")).done(list({row(QStringLiteral("d"), 82, Morning, phone)}));
        QVERIFY(std::none_of(f.calls.begin(), f.calls.end(), [](const Call &c) { return c.path.contains(QLatin1String("type=PULSE")); }));
        QVERIFY(f.entries.rows().value(0).toMap().value(QStringLiteral("timeStays")).toBool());

        const QDateTime later = QDateTime::fromString(Morning, Qt::ISODateWithMs).addSecs(3600);
        QVERIFY(f.entries.change(QStringLiteral("s"), {{QStringLiteral("systolic"), 126}, {QStringLiteral("diastolic"), 82}}, later, {}));
        QCOMPARE(bodyOf(f.next("PUT", QStringLiteral("/api/measurements/s"))), (QJsonObject{{QStringLiteral("value"), 126}}));
    }

    // Every source of the page is asked for its own pulses, until HealthLog has no more: a moved
    // pressure takes its pulse along.
    void everyPulseIsFound()
    {
        Fixture f;
        f.signIn();
        f.name(QStringLiteral("weber"));
        f.entries.open(EntryKind::BloodPressure);
        f.next("GET", part("BLOOD_PRESSURE_SYS")).done(list({row(QStringLiteral("s1"), 128, Morning), row(QStringLiteral("s2"), 130, Earlier)}));
        f.next("GET", part("BLOOD_PRESSURE_DIA")).done(list({row(QStringLiteral("d1"), 82, Morning), row(QStringLiteral("d2"), 85, Earlier)}));
        const Call newer = f.next("GET", part("PULSE"));
        QVERIFY2(newer.path.contains(QLatin1String("&sourceEq=MANUAL")), qPrintable(newer.path));
        newer.done(list({row(QStringLiteral("p1"), 64, Morning)}, 2));
        const Call older = f.next("GET", part("PULSE"));
        QVERIFY2(older.path.contains(QLatin1String("offset=1&")), qPrintable(older.path));
        older.done(list({row(QStringLiteral("p2"), 66, Earlier)}, 2));

        const QDateTime later = QDateTime::fromString(Earlier, Qt::ISODateWithMs).addSecs(3600);
        f.entries.change(QStringLiteral("s2"), {{QStringLiteral("systolic"), 130}, {QStringLiteral("diastolic"), 85}, {QStringLiteral("pulse"), 66}}, later, {});
        f.next("PUT", QStringLiteral("/api/measurements/s2")).done(answer({}));
        f.next("PUT", QStringLiteral("/api/measurements/d2")).done(answer({}));
        f.next("PUT", QStringLiteral("/api/measurements/p2"));
    }

    // Sent, then loaded again as a long list: opened once more it is there once.
    void aLongListKnowsWhatWasSent()
    {
        Fixture f;
        f.signIn();
        f.name(QStringLiteral("weber"));
        f.entries.open(EntryKind::Weight);
        QJsonArray all;
        for (int i = 0; i < 51; ++i) {
            all << row(QStringLiteral("a%1").arg(i), 70, Earlier);
        }
        f.next("GET", Weights).done(list(QJsonArray::fromVariantList(all.toVariantList().first(50)), 51));
        f.entries.loadMore();
        f.next("GET", Weights).done(list({all.last()}, 51));
        f.entry.save(EntryKind::Weight, {{QStringLiteral("value"), QStringLiteral("71")}}, QDateTime::fromString(Morning, Qt::ISODateWithMs), {});
        f.next("POST", QStringLiteral("/api/measurements")).done(answer({}));
        all.prepend(row(QStringLiteral("new"), 71, Morning));
        f.next("GET", Weights).done(list(all, 52));
        QCOMPARE(shown(f).size(), 52);
        f.entries.open(EntryKind::Weight);
        QCOMPARE(shown(f).filter(QStringLiteral("71 ")).size(), 1);
    }

    // HealthLog keeps glucose without a context apart: a note does not give it one.
    void aNoteGivesNoContext()
    {
        Fixture f;
        f.signIn();
        f.name(QStringLiteral("weber"));
        f.entries.open(EntryKind::Glucose);
        f.next("GET", QStringLiteral("/api/measurements?type=BLOOD_GLUCOSE&")).done(list({row(QStringLiteral("g"), 95, Morning, QStringLiteral("APPLE_HEALTH"))}));
        f.entries.change(QStringLiteral("g"), {{QStringLiteral("value"), QStringLiteral("95")}}, QDateTime::fromString(Morning, Qt::ISODateWithMs), QStringLiteral("x"));
        QCOMPARE(bodyOf(f.next("PUT", QStringLiteral("/api/measurements/g"))), (QJsonObject{{QStringLiteral("notes"), QStringLiteral("x")}}));
    }

    // Changed, then deleted: neither home nor the day means of a long history keep it.
    void whatIsDeletedWaitsNowhere()
    {
        Fixture f;
        const QDateTime at = QDateTime::currentDateTimeUtc();
        const QString today = at.toString(Qt::ISODateWithMs);
        f.signIn();
        f.history.setDays(182);
        f.history.setKind(QStringLiteral("pulse"));
        const QJsonArray means{QJsonObject{{QStringLiteral("at"), at.addSecs(-60).toString(Qt::ISODateWithMs)}, {QStringLiteral("value"), 64}}};
        Call series = f.next("GET", QStringLiteral("/api/measurements/series"));
        while (!series.path.contains(QLatin1String("pulse")) || !series.path.contains(QLatin1String("182"))) {
            series = f.next("GET", QStringLiteral("/api/measurements/series"));
        }
        series.done(answer({{QStringLiteral("points"), means}}));
        f.dashboard.reload();
        f.next("GET", QStringLiteral("/api/dashboard/summary")).done(answer({{QStringLiteral("metrics"), QJsonArray{}}}));
        f.entries.open(EntryKind::Pulse);
        f.next("GET", QStringLiteral("/api/measurements?type=PULSE&")).done(list({row(QStringLiteral("p"), 64, today)}));

        f.entries.change(QStringLiteral("p"), {{QStringLiteral("value"), 70}}, at, {});
        QCOMPARE(f.history.series().value(0).toList(), QVariantList({64.0}));
        QCOMPARE(f.history.waiting(), 1);
        QCOMPARE(f.tiles(), QStringList{QStringLiteral("pulse")});
        f.entries.remove(QStringLiteral("p"));
        QVERIFY(f.tiles().isEmpty());
    }

    // The first page with all three parts of the blood pressure, and a change of two of them
    // that waits, are there in the next start.
    void withoutAConnectionTheLastPageIsThere()
    {
        MemorySecretStore secrets;
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("cache"));
        const QString queue = dir.filePath(QStringLiteral("outbox"));
        {
            Fixture f(&secrets, file, queue);
            f.signIn();
            f.name(QStringLiteral("weber"));
            f.entries.open(EntryKind::BloodPressure);
            f.next("GET", part("BLOOD_PRESSURE_SYS")).done(list({row(QStringLiteral("s"), 128, Morning)}));
            const Call other = f.next("GET", part("BLOOD_PRESSURE_DIA"));
            QVERIFY(other.path.contains(QLatin1String("from=2001-03-05T06:30:00.000Z&to=2001-03-05T06:30:00.000Z")));
            other.done(list({row(QStringLiteral("d"), 82, Morning)}));
            f.next("GET", part("PULSE")).done(list({}));
            QCOMPARE(shown(f), QStringList{QStringLiteral("128/82 by hand")});
            f.entries.change(QStringLiteral("s"), {{QStringLiteral("systolic"), 126}, {QStringLiteral("diastolic"), 81}}, QDateTime::fromString(Morning, Qt::ISODateWithMs), {});
        }
        Fixture f(&secrets, file, queue);
        f.session.restore();
        f.entries.open(EntryKind::BloodPressure);
        QCOMPARE(shown(f), QStringList{QStringLiteral("126/81 by hand +")});

        // One after the other, each once.
        f.next("POST", QStringLiteral("/api/auth/refresh")).done(tokens());
        f.name(QStringLiteral("weber"));
        const Call first = f.next("PUT", QStringLiteral("/api/measurements/s"));
        QVERIFY(std::none_of(f.calls.begin(), f.calls.end(), [](const Call &c) { return c.verb == "PUT"; }));
        first.done(answer({}));
        f.next("PUT", QStringLiteral("/api/measurements/d")).done(answer({}));
        QVERIFY(f.outbox.items().isEmpty());
    }

    // The line of the history follows.
    void theHistoryFollows()
    {
        Fixture f;
        const auto ago = [](int days) { return QDateTime::currentDateTimeUtc().addDays(-days).toString(Qt::ISODateWithMs); };
        const QString today = ago(0);
        const QString before = ago(1);
        f.signIn();
        f.history.setKind(QStringLiteral("weight"));
        f.next("GET", QStringLiteral("/api/measurements/series")).done(answer({{QStringLiteral("points"), QJsonArray{
            QJsonObject{{QStringLiteral("at"), before}, {QStringLiteral("value"), 73}}, QJsonObject{{QStringLiteral("at"), today}, {QStringLiteral("value"), 72}}}}}));
        f.entries.open(EntryKind::Weight);
        f.next("GET", Weights).done(list({row(QStringLiteral("a"), 72, today), row(QStringLiteral("b"), 73, before)}));
        f.entries.change(QStringLiteral("a"), {{QStringLiteral("value"), 71}}, QDateTime::fromString(today, Qt::ISODateWithMs), {});
        QCOMPARE(f.history.series().value(0).toList(), QVariantList({73.0, 71.0}));
        QCOMPARE(f.history.waiting(), 1);
        f.entries.remove(QStringLiteral("b"));
        QCOMPARE(f.history.series().value(0).toList(), QVariantList({71.0}));
    }

    // 82.4 kg reads 181.7 lb, which alone would come back as 82.42.
    void anotherUnitDoesNotMoveTheValue()
    {
        Fixture f;
        f.signIn();
        f.next("GET", SystemPath).done(answer({{QStringLiteral("unitPreference"), QStringLiteral("imperial")}}));
        f.name(QStringLiteral("weber"));
        f.entries.open(EntryKind::Weight);
        f.next("GET", Weights).done(list({row(QStringLiteral("a"), 82.4, Morning)}));
        const QVariantMap fields = f.entries.rows().constFirst().toMap().value(QStringLiteral("fields")).toMap();
        QCOMPARE(fields.value(QStringLiteral("value")).toString(), QStringLiteral("181.7"));

        f.entries.change(QStringLiteral("a"), fields, {}, QStringLiteral("after breakfast"));
        const Call note = f.next("PUT", QStringLiteral("/api/measurements/a"));
        QVERIFY(!bodyOf(note).contains(QLatin1String("value")) || bodyOf(note).value(QLatin1String("value")).toDouble() == 82.4);
        note.done(answer({}));

        f.entries.change(QStringLiteral("a"), {{QStringLiteral("value"), QStringLiteral("180")}}, {}, {});
        QCOMPARE(bodyOf(f.next("PUT", QStringLiteral("/api/measurements/a"))).value(QLatin1String("value")).toDouble(), 81.65);
    }

    // 40 cm, the least HealthLog takes, stand as 15.7 in, which are 39.88 cm.
    void aValueAtTheLimitStaysValid()
    {
        const auto value = QStringLiteral("value");
        Fixture f;
        f.signIn();
        f.next("GET", SystemPath).done(answer({{QStringLiteral("unitPreference"), QStringLiteral("imperial")}}));
        f.name(QStringLiteral("weber"));
        f.entries.open(EntryKind::Waist);
        f.next("GET", QStringLiteral("/api/measurements?")).done(list({row(QStringLiteral("a"), 40, Morning)}));
        const QVariantMap fields = f.entries.rows().constFirst().toMap().value(QStringLiteral("fields")).toMap();
        QCOMPARE(fields.value(value).toString(), QStringLiteral("15.7"));

        QCOMPARE(f.entries.invalidFields(QStringLiteral("a"), fields), QStringList());
        QCOMPARE(f.entries.invalidFields(QStringLiteral("a"), {{value, QStringLiteral("15.6")}}), QStringList(value));
        QVERIFY(f.entries.change(QStringLiteral("a"), fields, {}, QStringLiteral("after breakfast")));
    }

    void theHistoryKnowsWhatHasEntries()
    {
        const Fixture f;
        QVERIFY(f.entries.lists(QStringLiteral("glucose")));
        QCOMPARE(f.entries.kindOf(QStringLiteral("glucose")), EntryKind::Glucose);
        QVERIFY(!f.entries.lists(QStringLiteral("sleep")));
        QVERIFY(!f.entries.lists(QStringLiteral("recovery")));
    }
};

QTEST_GUILESS_MAIN(TestEntries)
#include "test_entries.moc"
