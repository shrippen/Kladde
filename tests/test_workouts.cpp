#include "appfixture.h"

// The trainings and one of them (LF-43).
class TestWorkouts : public QObject
{
    Q_OBJECT

    static inline const auto First = QStringLiteral("/api/workouts?limit=50&offset=0");
    static inline const auto Second = QStringLiteral("/api/workouts?limit=50&offset=50");

    static QJsonObject workout(const char *id, const char *sport = "running")
    {
        return {{QStringLiteral("id"), QLatin1String(id)}, {QStringLiteral("sportType"), QLatin1String(sport)},
                {QStringLiteral("startedAt"), kladde::utc(QDateTime(QDate(2001, 3, 5), QTime(6, 30)))}, {QStringLiteral("durationSec"), 3900},
                {QStringLiteral("distanceM"), 7500}, {QStringLiteral("activeEnergyKcal"), 420}, {QStringLiteral("avgHr"), 142}, {QStringLiteral("maxHr"), 171}};
    }
    static ApiReply list(const QJsonArray &all, int total)
    {
        return answer({{QStringLiteral("workouts"), all}, {QStringLiteral("meta"), QJsonObject{{QStringLiteral("total"), total}}}});
    }
    static QStringList ids(const Fixture &f)
    {
        QStringList out;
        for (const QVariant &row : f.workouts.rows()) {
            out << row.toMap().value(QStringLiteral("id")).toString();
        }
        return out;
    }
    static void start(Fixture &f)
    {
        QLocale::setDefault(QLocale::c());
        f.workouts.setClock([] { return QDateTime(QDate(2001, 3, 5), QTime(12, 0)); });
        f.signIn();
        f.workouts.reload();
    }

private Q_SLOTS:
    void theNewestThenOlderOnes()
    {
        Fixture f;
        start(f);
        QVERIFY(f.workouts.loading());
        f.next("GET", First).done(list({workout("a"), workout("b")}, 60));
        QCOMPARE(ids(f), QStringList({QStringLiteral("a"), QStringLiteral("b")}));
        const QVariantMap row = f.workouts.rows().constFirst().toMap();
        QCOMPARE(row.value(QStringLiteral("when")).toString(), QStringLiteral("today 06:30"));
        QCOMPARE(row.value(QStringLiteral("about")).toString(), QStringLiteral("1 h 5 min · 7.50 km · 420 kcal"));

        // One more came meanwhile: the last of the first page comes again, once is enough.
        QVERIFY(f.workouts.more());
        f.workouts.loadMore();
        f.next("GET", Second).done(list({workout("b"), workout("c")}, 61));
        QCOMPARE(ids(f), QStringList({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}));
        QVERIFY(!f.workouts.more());
    }

    void withoutAConnectionTheListStays()
    {
        Fixture f;
        start(f);
        f.next("GET", First).done(list({workout("a")}, 60));
        f.workouts.loadMore();
        f.next("GET", Second).done(ApiReply());
        QCOMPARE(ids(f).size(), 1);
        QVERIFY(!f.workouts.error().isEmpty());
        QVERIFY(f.workouts.more());
        f.workouts.reload();
        f.next("GET", First).done(ApiReply());
        QCOMPARE(ids(f).size(), 1);
        QVERIFY(!f.workouts.error().isEmpty());
    }

    void oneWithItsPulse()
    {
        Fixture f;
        start(f);
        f.next("GET", First).done(list({workout("a")}, 1));
        f.workouts.choose(QStringLiteral("a"));
        // What the list says shows at once.
        QCOMPARE(f.workouts.chosen().value(QStringLiteral("sport")).toString(), QStringLiteral("running"));
        QCOMPARE(f.workouts.figures().size(), 5);
        QVERIFY(f.workouts.chosenLoading());

        QJsonObject detail = workout("a");
        const auto point = [](int at, int mean) { return QJsonObject{{QStringLiteral("tSec"), at}, {QStringLiteral("mean"), mean}}; };
        detail.insert(QStringLiteral("hrSeries"), QJsonObject{{QStringLiteral("bucketSec"), 1800}, {QStringLiteral("points"), QJsonArray{point(0, 95), point(1800, 140), point(3600, 150)}}});
        detail.insert(QStringLiteral("zones"), QJsonObject{{QStringLiteral("zones"), QJsonArray{QJsonObject{{QStringLiteral("zone"), 2}, {QStringLiteral("lowBpm"), 114}, {QStringLiteral("highBpm"), 132}, {QStringLiteral("seconds"), 600}}}}});
        f.next("GET", QStringLiteral("/api/workouts/a?compact=1")).done(answer(detail));
        QVERIFY(!f.workouts.chosenLoading());
        QCOMPARE(f.workouts.pulse().size(), 3);
        QCOMPARE(f.workouts.times(), QStringList({QStringLiteral("0:00"), QStringLiteral("30:00"), QStringLiteral("1:00:00")}));
        QVERIFY(!f.workouts.pulseGaps());
        QCOMPARE(f.workouts.pulseFloor(), 85.0);
        const QVariantMap zone = f.workouts.zones().constFirst().toMap();
        QCOMPARE(zone.value(QStringLiteral("range")).toString(), QStringLiteral("114 – 132 bpm"));
        QCOMPARE(zone.value(QStringLiteral("time")).toString(), QStringLiteral("10 min"));

        f.workouts.close();
        QVERIFY(f.workouts.chosen().value(QStringLiteral("id")).toString().isEmpty());
        QVERIFY(f.workouts.figures().isEmpty());
    }

    // Closed or another one opened: a late answer changes nothing.
    void aLateAnswerIsDropped()
    {
        Fixture f;
        start(f);
        f.next("GET", First).done(list({workout("a"), workout("b", "yoga")}, 2));
        f.workouts.choose(QStringLiteral("a"));
        const Call late = f.next("GET", QStringLiteral("/api/workouts/a"));
        f.workouts.choose(QStringLiteral("b"));
        late.done(answer(workout("a")));
        QCOMPARE(f.workouts.chosen().value(QStringLiteral("id")).toString(), QStringLiteral("b"));
        f.next("GET", QStringLiteral("/api/workouts/b")).done(ApiReply());
        QVERIFY(!f.workouts.chosenError().isEmpty());
        QCOMPARE(f.workouts.figures().size(), 5);
    }

    void inTheUnitsOfTheAccount()
    {
        Fixture f;
        start(f);
        f.next("GET", First).done(list({workout("a")}, 1));
        f.next("GET", QStringLiteral("/api/auth/me/unit-preference")).done(answer({{QStringLiteral("unitPreference"), QStringLiteral("imperial")}}));
        QVERIFY(f.workouts.rows().constFirst().toMap().value(QStringLiteral("about")).toString().contains(QStringLiteral("4.66 mi")));
        f.workouts.choose(QStringLiteral("a"));
        QJsonObject detail = workout("a");
        detail.insert(QStringLiteral("elevationM"), 100);
        f.next("GET", QStringLiteral("/api/workouts/a")).done(answer(detail));
        QCOMPARE(f.workouts.figures().value(2).toMap().value(QStringLiteral("value")).toString(), QStringLiteral("328 ft"));
    }

    void theModuleSwitchedOff()
    {
        Fixture f;
        start(f);
        QVERIFY(f.workouts.available());
        f.modules.turnOff(Module::Workouts);
        f.next("PATCH", ModulesPath).done(moduleMap({{QStringLiteral("workouts"), false}}));
        QVERIFY(!f.workouts.available());
    }
};

QTEST_GUILESS_MAIN(TestWorkouts)
#include "test_workouts.moc"
