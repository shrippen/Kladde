#include "appfixture.h"

// What was entered and HealthLog does not have yet, on home and in the history (LF-25).
class TestPending : public QObject
{
    Q_OBJECT

    QTemporaryDir m_settings;

private Q_SLOTS:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("kladde-test"));
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_settings.path());
    }

    // What waits stands where it will stand once HealthLog has it.
    void whatWaitsIsShownAlready()
    {
        Fixture f;
        const QDateTime now = QDateTime::currentDateTime();
        const auto summary = QStringLiteral("/api/dashboard/summary");
        const auto series = QStringLiteral("/api/measurements/series");
        const auto weights = [&](double kilos, int hoursAgo) {
            return answer({{QStringLiteral("metrics"), QJsonArray{
                QJsonObject{{QStringLiteral("kind"), QStringLiteral("weight")}, {QStringLiteral("latestValue"), kilos},
                            {QStringLiteral("updatedAt"), now.addSecs(-3600 * hoursAgo).toUTC().toString(Qt::ISODateWithMs)}}}}});
        };
        const auto line = [&](const QList<double> &kilos) {
            QJsonArray points;
            for (double k : kilos) {
                points << QJsonObject{{QStringLiteral("at"), now.addDays(-3).toUTC().toString(Qt::ISODateWithMs)}, {QStringLiteral("value"), k}};
            }
            return answer({{QStringLiteral("unit"), QStringLiteral("kg")}, {QStringLiteral("points"), points},
                           {QStringLiteral("stats"), QJsonObject{{QStringLiteral("count"), points.size()}, {QStringLiteral("mean"), 72},
                                                                 {QStringLiteral("min"), 72}, {QStringLiteral("max"), 72}}}});
        };
        const auto tile = [&](const QString &kind) {
            for (const QVariant &t : f.dashboard.metrics()) {
                const QVariantMap m = t.toMap();
                if (m.value(QStringLiteral("kind")).toString() == kind) {
                    return m.value(QStringLiteral("value")).toString() + QLatin1Char(' ') + m.value(QStringLiteral("unit")).toString()
                        + (m.value(QStringLiteral("when")).toString().endsWith(QLatin1String(", waiting")) ? QStringLiteral(" waiting") : QString());
                }
            }
            return QStringLiteral("none");
        };
        const auto chart = [&f] {
            QStringList out;
            for (const QVariant &v : f.history.series().value(0).toList()) {
                out << v.toString();
            }
            return QStringLiteral("%1 | %2 waiting, mean %3").arg(out.join(QLatin1Char(' '))).arg(f.history.waiting()).arg(f.history.mean());
        };
        const auto enter = [&](EntryKind kind, const QVariantMap &values, int hoursAgo) {
            f.entry.save(kind, values, now.addSecs(-3600 * hoursAgo), {});
        };

        f.signIn();
        f.history.setKind(QStringLiteral("weight"));
        enter(EntryKind::Weight, {{QStringLiteral("value"), 71}}, 2);
        QCOMPARE(tile(QStringLiteral("weight")), QStringLiteral("none"));
        f.dashboard.reload();
        f.next("GET", summary).done(weights(72, 24));
        f.next("GET", series).done(line({72}));
        QCOMPARE(tile(QStringLiteral("weight")), QStringLiteral("71 kg waiting"));
        QCOMPARE(chart(), QStringLiteral("72 71 | 1 waiting, mean 72"));

        // An older one stands in the line alone, one beyond the range nowhere.
        enter(EntryKind::Weight, {{QStringLiteral("value"), 75}}, 24 * 5);
        enter(EntryKind::Weight, {{QStringLiteral("value"), 80}}, 24 * 60);
        QCOMPARE(tile(QStringLiteral("weight")), QStringLiteral("71 kg waiting"));
        QCOMPARE(chart(), QStringLiteral("75 72 71 | 2 waiting, mean 72"));

        // A metric HealthLog has nothing of yet; the pulse comes with the blood pressure.
        enter(EntryKind::BloodPressure, {{QStringLiteral("systolic"), 128}, {QStringLiteral("diastolic"), 82}, {QStringLiteral("pulse"), 64}}, 1);
        QCOMPARE(tile(QStringLiteral("bloodPressure")), QStringLiteral("128/82 mmHg waiting"));
        QCOMPARE(tile(QStringLiteral("pulse")), QStringLiteral("64 bpm waiting"));

        // Taken back: gone.
        f.entry.discard(f.entry.open().constFirst().toMap().value(QStringLiteral("id")).toString());
        QCOMPARE(tile(QStringLiteral("weight")), QStringLiteral("72 kg"));
        QCOMPARE(chart(), QStringLiteral("75 72 | 1 waiting, mean 72"));
    }

    // Anna's entry waits, her sign-in ended, Ben is signed in: without a connection nobody has
    // said yet who he is, but it is not her.
    void whatWaitsForAnotherAccountIsNotShown()
    {
        MemorySecretStore secrets;
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("cache"));
        const QString queue = dir.filePath(QStringLiteral("outbox"));
        const auto summary = QStringLiteral("/api/dashboard/summary");
        const ApiReply weight = answer({{QStringLiteral("metrics"), QJsonArray{
            QJsonObject{{QStringLiteral("kind"), QStringLiteral("weight")}, {QStringLiteral("latestValue"), 90}}}}});
        const auto shown = [](const Fixture &f) { return f.dashboard.metrics().value(0).toMap().value(QStringLiteral("value")).toString(); };
        {
            Fixture anna(&secrets, file, queue);
            anna.signIn();
            anna.dashboard.reload();
            anna.next("GET", summary).done(weight);
            anna.name(QStringLiteral("anna"));
            anna.entry.save(EntryKind::Weight, {{QStringLiteral("value"), 71}}, QDateTime::currentDateTime(), {});
            QCOMPARE(shown(anna), QStringLiteral("71"));
        }
        {
            Fixture ben(&secrets, file, queue);
            ben.signIn();
            ben.dashboard.reload();
            ben.next("GET", summary).done(weight);
        }
        Fixture ben(&secrets, file, queue);
        ben.session.restore();
        ben.dashboard.reload();
        QCOMPARE(ben.entry.open().size(), 1);
        QCOMPARE(shown(ben), QStringLiteral("90"));
    }

    // The same in the history, also of a metric that was not on screen when it was sent.
    void whatWasSentStaysInTheHistory()
    {
        Fixture f;
        const auto series = QStringLiteral("/api/measurements/series");
        const QDateTime now = QDateTime::currentDateTime();
        const auto line = [&now](const QList<double> &kilos) {
            QJsonArray points;
            for (double k : kilos) {
                points << QJsonObject{{QStringLiteral("at"), now.addDays(-3).toUTC().toString(Qt::ISODateWithMs)}, {QStringLiteral("value"), k}};
            }
            return answer({{QStringLiteral("points"), points}});
        };
        const auto chart = [&f] {
            QStringList out;
            for (const QVariant &v : f.history.series().value(0).toList()) {
                out << v.toString();
            }
            return out.join(QLatin1Char(' '));
        };
        f.signIn();
        f.name(QStringLiteral("weber"));
        f.history.setKind(QStringLiteral("weight"));
        f.next("GET", series).done(line({72}));
        f.history.setKind(QStringLiteral("steps"));
        f.next("GET", series).done(line({}));

        f.entry.save(EntryKind::Weight, {{QStringLiteral("value"), 71}}, now, {});
        f.next("POST", QStringLiteral("/api/measurements")).done(answer({}));
        f.history.setDays(7);
        f.next("GET", series).done(line({}));
        f.history.setDays(30);
        f.history.setKind(QStringLiteral("weight"));
        QCOMPARE(chart(), QStringLiteral("72 71"));
        f.history.reload();
        f.next("GET", series);
        f.next("GET", series).done(line({72, 71}));
        QCOMPARE(chart(), QStringLiteral("72 71"));
    }

    // Sent, but the yes got lost: HealthLog has it and the queue too.
    void whatHealthLogHasStandsOnce()
    {
        Fixture f;
        const QDateTime at = QDateTime::currentDateTime().addSecs(-60);
        f.signIn();
        f.history.setKind(QStringLiteral("weight"));
        f.entry.save(EntryKind::Weight, {{QStringLiteral("value"), 71}}, at, {});
        f.next("GET", QStringLiteral("/api/measurements/series")).done(answer({{QStringLiteral("points"), QJsonArray{
            QJsonObject{{QStringLiteral("at"), at.toUTC().toString(Qt::ISODateWithMs)}, {QStringLiteral("value"), 71}}}}}));
        QCOMPARE(f.history.series().value(0).toList().size(), 1);
        QCOMPARE(f.history.waiting(), 0);
    }

    // HealthLog gives the series in the account's unit; what waits was typed in mg/dL.
    void whatWaitsTakesTheUnitOfTheLine()
    {
        Fixture f;
        f.signIn();
        f.history.setKind(QStringLiteral("glucose"));
        f.next("GET", QStringLiteral("/api/measurements/series")).done(answer({
            {QStringLiteral("unit"), QStringLiteral("mmol/L")},
            {QStringLiteral("points"), QJsonArray{QJsonObject{
                {QStringLiteral("at"), QDateTime::currentDateTimeUtc().addDays(-1).toString(Qt::ISODateWithMs)}, {QStringLiteral("value"), 5.5}}}}}));
        f.entry.save(EntryKind::Glucose, {{QStringLiteral("value"), 95}, {QStringLiteral("context"), 2}}, QDateTime::currentDateTime(), {});
        QCOMPARE(f.history.series().value(0).toList(), QVariantList({5.5, 5.3}));
    }

    // The account's target or the clinical limit, one colour with the line it is for.
    void theHistoryHasHealthLogsLimits()
    {
        Fixture f;
        const auto limit = [](double value, const char *of, const char *label) {
            return QJsonObject{{QStringLiteral("value"), value}, {QStringLiteral("kind"), QStringLiteral("upper")},
                               {QStringLiteral("appliesTo"), QLatin1String(of)}, {QStringLiteral("label"), QLatin1String(label)}};
        };
        f.signIn();
        f.history.setKind(QStringLiteral("bloodPressure"));
        f.next("GET", QStringLiteral("/api/measurements/series")).done(answer({
            {QStringLiteral("unit"), QStringLiteral("mmHg")},
            {QStringLiteral("points"), QJsonArray{QJsonObject{{QStringLiteral("at"), QDateTime::currentDateTimeUtc().addDays(-1).toString(Qt::ISODateWithMs)},
                                                              {QStringLiteral("value"), 128}, {QStringLiteral("secondary"), 82}}}},
            {QStringLiteral("referenceLines"), QJsonArray{limit(140, "value", "Systolic limit"), limit(90, "secondary", "Diastolic limit")}}}));
        QStringList out;
        for (const QVariant &v : f.history.limits()) {
            const QVariantMap m = v.toMap();
            out << QStringLiteral("%1 %2 %3").arg(m.value(QStringLiteral("value")).toDouble()).arg(m.value(QStringLiteral("series")).toInt()).arg(m.value(QStringLiteral("label")).toString());
        }
        QCOMPARE(out, QStringList({QStringLiteral("140 0 Systolic limit"), QStringLiteral("90 1 Diastolic limit")}));

        f.session.logout();
        QVERIFY(f.history.limits().isEmpty());
    }

    // HealthLog gives the mood as one mean per day, all days, on a path of its own.
    void theMoodHasAHistory()
    {
        Fixture f;
        const auto analytics = QStringLiteral("/api/mood/analytics");
        const QDate today = QDate::currentDate();
        const auto days = [&today](const QList<QPair<int, double>> &scores) {
            QJsonArray entries;
            for (const auto &[back, score] : scores) {
                entries << QJsonObject{{QStringLiteral("date"), today.addDays(-back).toString(Qt::ISODate)},
                                       {QStringLiteral("score"), score}, {QStringLiteral("samples"), 1}};
            }
            return answer({{QStringLiteral("entries"), entries}});
        };
        const auto chart = [&f] {
            QStringList out;
            for (const QVariant &v : f.history.series().value(0).toList()) {
                out << v.toString();
            }
            return QStringLiteral("%1 | %2 of %3 waiting").arg(out.join(QLatin1Char(' '))).arg(f.history.waiting()).arg(f.history.count());
        };
        f.signIn();
        f.name(QStringLiteral("weber"));
        f.history.setKind(QStringLiteral("mood"));
        QCOMPARE(f.history.kind(), QStringLiteral("mood"));
        const Call first = f.next("GET", analytics);
        QCOMPARE(first.path, analytics);
        first.done(days({{100, 1}, {1, 3}}));
        QCOMPARE(chart(), QStringLiteral("3 | 0 of 1 waiting"));

        // Waits, then sent: shown until an answer asked for after that, which has it in the day's mean.
        f.entry.save(EntryKind::Mood, {{QStringLiteral("value"), 5}}, QDateTime::currentDateTime(), {});
        QCOMPARE(chart(), QStringLiteral("3 5 | 1 of 2 waiting"));
        f.next("POST", QStringLiteral("/api/mood-entries")).done(answer({}));
        QCOMPARE(chart(), QStringLiteral("3 5 | 1 of 2 waiting"));
        f.next("GET", analytics).done(days({{100, 1}, {1, 3}, {0, 5}}));
        QCOMPARE(chart(), QStringLiteral("3 5 | 0 of 2 waiting"));

        // A longer range takes the older days from the same answer.
        f.history.setDays(182);
        f.next("GET", analytics).done(days({{100, 1}, {1, 3}, {0, 5}}));
        QCOMPARE(chart(), QStringLiteral("1 3 5 | 0 of 3 waiting"));
    }

    // A day's mean stands at 00:00, and so may one of its entries: that one gone, the day stays.
    void aDayOutlivesItsMidnightEntry()
    {
        Fixture f;
        const QDateTime midnight = QDate::currentDate().addDays(-1).startOfDay();
        f.signIn();
        f.history.setKind(QStringLiteral("mood"));
        f.next("GET", QStringLiteral("/api/mood/analytics")).done(answer({{QStringLiteral("entries"), QJsonArray{
            QJsonObject{{QStringLiteral("date"), midnight.date().toString(Qt::ISODate)}, {QStringLiteral("score"), 3}, {QStringLiteral("samples"), 2}}}}}));

        const Entered gone{EntryKind::Mood, {{QStringLiteral("value"), 5}}, midnight, Entered::What::Deletion, QStringLiteral("m1"), midnight, {}};
        f.outbox.add({{kladde::OutboxCall::Verb::Delete, QStringLiteral("/api/mood-entries/m1"), {}}}, gone.toJson());
        QCOMPARE(f.history.series().value(0).toList(), QVariantList({3.0}));
        QCOMPARE(f.history.waiting(), 1);
    }

    // Entered here and not in the days HealthLog gave: its own point goes with it.
    void anEntryOfItsOwnGoesWithItsDeletion()
    {
        Fixture f;
        f.signIn();
        f.name(QStringLiteral("weber"));
        f.history.setKind(QStringLiteral("mood"));
        f.next("GET", QStringLiteral("/api/mood/analytics")).done(answer({{QStringLiteral("entries"), QJsonArray()}}));
        const QDateTime at = QDateTime::fromMSecsSinceEpoch(QDateTime::currentMSecsSinceEpoch());
        f.entry.save(EntryKind::Mood, {{QStringLiteral("value"), 5}}, at, {});
        QCOMPARE(f.history.series().value(0).toList(), QVariantList({5.0}));

        const Entered gone{EntryKind::Mood, {{QStringLiteral("value"), 5}}, at, Entered::What::Deletion, QStringLiteral("m1"), at, {}};
        f.outbox.add({{kladde::OutboxCall::Verb::Delete, QStringLiteral("/api/mood-entries/m1"), {}}}, gone.toJson());
        QCOMPARE(f.history.series().value(0).toList(), QVariantList());
    }

    // HealthLog's line has whole numbers in mg/dL: 95.5 whose yes got lost is its 96.
    void aRoundedGlucoseIsKnown()
    {
        Fixture f;
        const QDateTime at = QDateTime::currentDateTimeUtc();
        f.signIn();
        f.history.setKind(QStringLiteral("glucose"));
        f.next("GET", QStringLiteral("/api/measurements/series")).done(answer({
            {QStringLiteral("unit"), QStringLiteral("mg/dL")},
            {QStringLiteral("points"), QJsonArray{QJsonObject{{QStringLiteral("at"), at.toString(Qt::ISODateWithMs)}, {QStringLiteral("value"), 96}}}}}));
        f.entry.save(EntryKind::Glucose, {{QStringLiteral("value"), 95.5}, {QStringLiteral("context"), 2}}, at, {});
        QCOMPARE(f.history.series().value(0).toList(), QVariantList({96.0}));
    }

    // HealthLog has no card for it: a tile would vanish once the value is sent.
    void aKindWithoutACardGetsNoTile()
    {
        Fixture f;
        f.signIn();
        f.dashboard.reload();
        f.next("GET", QStringLiteral("/api/dashboard/summary")).done(answer({{QStringLiteral("metrics"), QJsonArray()}}));
        f.entry.save(EntryKind::GripStrength, {{QStringLiteral("value"), 40}}, QDateTime::currentDateTime(), {});
        f.entry.save(EntryKind::BoneMass, {{QStringLiteral("value"), 3}}, QDateTime::currentDateTime(), {});
        QCOMPARE(f.tiles(), QStringList{QStringLiteral("boneMass")});
    }

    // Its answer got lost, then it was taken back: neither while that waits nor after.
    void whatIsTakenBackIsNotShown()
    {
        Fixture f;
        const auto entries = QStringLiteral("/api/measurements");
        const auto summary = QStringLiteral("/api/dashboard/summary");
        const auto weight = [&f] { return f.dashboard.metrics().value(0).toMap().value(QStringLiteral("value")).toString(); };
        const auto done = answer({{QStringLiteral("metrics"), QJsonArray{
            QJsonObject{{QStringLiteral("kind"), QStringLiteral("weight")}, {QStringLiteral("latestValue"), 72},
                        {QStringLiteral("updatedAt"), QStringLiteral("2001-03-05T12:00:00Z")}}}}});
        f.signIn();
        f.dashboard.reload();
        f.next("GET", summary).done(done);
        f.name(QStringLiteral("weber"));
        f.entry.save(EntryKind::Weight, {{QStringLiteral("value"), 171}}, QDateTime::currentDateTime(), {});
        f.next("POST", entries).done(ApiReply());
        QCOMPARE(weight(), QStringLiteral("171"));

        f.entry.discard(f.entry.open().constFirst().toMap().value(QStringLiteral("id")).toString());
        QCOMPARE(weight(), QStringLiteral("72"));
        QVERIFY(f.entry.open().constFirst().toMap().value(QStringLiteral("takingBack")).toBool());
        f.next("POST", entries).done(answer({{QStringLiteral("id"), QStringLiteral("m1")}}, 201));
        f.next("DELETE", QStringLiteral("/api/measurements/m1")).done(answer({}));
        QVERIFY(f.entry.open().isEmpty());
        QCOMPARE(weight(), QStringLiteral("72"));
    }

    // Between HealthLog's yes and its next answer the value does not jump back.
    void whatWasSentStaysUntilTheAnswer()
    {
        Fixture f;
        const auto summary = QStringLiteral("/api/dashboard/summary");
        const auto weight = [&f] { return f.dashboard.metrics().value(0).toMap().value(QStringLiteral("value")).toString(); };
        const auto weights = [](double kilos) {
            return answer({{QStringLiteral("metrics"), QJsonArray{
                QJsonObject{{QStringLiteral("kind"), QStringLiteral("weight")}, {QStringLiteral("latestValue"), kilos},
                            {QStringLiteral("updatedAt"), QStringLiteral("2001-03-05T12:00:00Z")}}}}});
        };
        f.signIn();
        f.dashboard.reload();
        f.next("GET", summary).done(weights(72));
        f.name(QStringLiteral("weber"));
        f.entry.save(EntryKind::Weight, {{QStringLiteral("value"), 71}}, QDateTime::currentDateTime(), {});
        const Call post = f.next("POST", QStringLiteral("/api/measurements"));
        QCOMPARE(post.path, QStringLiteral("/api/measurements"));
        post.done(answer({}));
        QCOMPARE(f.entry.waiting(), 0);
        QCOMPARE(weight(), QStringLiteral("71"));

        f.next("GET", summary).done(weights(71.5));
        QCOMPARE(weight(), QLocale().toString(71.5));
    }
};

QTEST_GUILESS_MAIN(TestPending)
#include "test_pending.moc"
