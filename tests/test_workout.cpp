#include "workout.h"

#include <QJsonDocument>
#include <QTest>
#include <QTimeZone>
#include <QUrlQuery>

#include <cmath>

using namespace kladde;

class TestWorkout : public QObject
{
    Q_OBJECT

    static QJsonObject read(const char *json) { return QJsonDocument::fromJson(json).object(); }

private Q_SLOTS:
    // From the first moment of the month to its last, in local time; HealthLog counts both in.
    void aMonth()
    {
        const QUrlQuery query(QUrl(workoutMonthPath(QDate(2001, 2, 1))));
        const auto at = [&query](const QString &name) { return QDateTime::fromString(query.queryItemValue(name), Qt::ISODateWithMs).toLocalTime(); };
        QCOMPARE(at(QStringLiteral("since")), QDateTime(QDate(2001, 2, 1), QTime(0, 0)));
        QCOMPARE(at(QStringLiteral("until")), QDateTime(QDate(2001, 2, 28), QTime(23, 59, 59, 999)));
    }

    void theList()
    {
        const QJsonObject data = read(R"({"workouts": [
            {"id": "w1", "sportType": "running", "startedAt": "2001-03-05T06:30:00.000Z", "durationSec": 2700,
             "distanceM": 7500, "activeEnergyKcal": 420.4, "avgHr": 142, "maxHr": 171},
            {"id": "w2", "sportType": "yoga", "startedAt": "2001-03-04T18:00:00.000Z", "durationSec": 1800,
             "distanceM": null, "activeEnergyKcal": null, "avgHr": null, "maxHr": null},
            {"id": "w3", "sportType": "yoga", "startedAt": null, "durationSec": null}], "meta": {"total": 71}})");
        const QList<Workout> all = parseWorkouts(data);
        QCOMPARE(all.size(), 2); // one without a time has no place
        QCOMPARE(all[0].sport, QStringLiteral("running"));
        QCOMPARE(all[0].at, QDateTime(QDate(2001, 3, 5), QTime(6, 30), QTimeZone::UTC));
        QCOMPARE(all[0].seconds, 2700);
        QCOMPARE(all[0].metres, std::optional(7500.0));
        QCOMPARE(all[0].highPulse, std::optional(171));
        QVERIFY(!all[1].metres && !all[1].kcal && !all[1].meanPulse);
        QCOMPARE(workoutsTotal(data), 71);
        QCOMPARE(workoutsPath(50, 100), QStringLiteral("/api/workouts?limit=50&offset=100"));
    }

    void oneOfThem()
    {
        const WorkoutDetail w = parseWorkoutDetail(read(R"({"id": "w1", "sportType": "running", "startedAt": "2001-03-05T06:30:00.000Z",
            "durationSec": 240, "elevationM": 31.5, "stepCount": 900, "pauseDurationSec": null,
            "hrSeries": {"bucketSec": 60, "points": [{"tSec": 60, "mean": 90}, {"tSec": 120, "mean": 100}, {"tSec": 180, "mean": 110},
                {"tSec": 300, "mean": 130}, {"tSec": 600, "mean": 140}]},
            "zones": {"zones": [{"zone": 1, "lowBpm": 95, "highBpm": 113, "seconds": 120}, {"zone": 2, "lowBpm": 114, "highBpm": null, "seconds": 60}]}})"));
        QCOMPARE(w.workout.id, QStringLiteral("w1"));
        QCOMPARE(w.climb, std::optional(31.5));
        QCOMPARE(w.steps, std::optional(900));
        QVERIFY(!w.pause);
        // From the start on; a single step without a value lies on the line, a longer gap stays open.
        QCOMPARE(w.pulse.size(), 11);
        QCOMPARE(w.pulse.sliced(1, 5), QList<double>({90, 100, 110, 120, 130}));
        QCOMPARE(w.pulse[10], 140.0);
        for (const int gap : {0, 6, 7, 8, 9}) {
            QVERIFY(qIsNaN(w.pulse[gap]));
        }
        QCOMPARE(w.step, 60);
        QCOMPARE(w.zones.size(), 2);
        QCOMPARE(w.zones[0].high, std::optional(113));
        QVERIFY(!w.zones[1].high);
        QCOMPARE(workoutPath(QStringLiteral("w1")), QStringLiteral("/api/workouts/w1?compact=1"));
    }

    // A watch that writes a value a minute; HealthLog answers 45 minutes in steps of 12 s.
    void aValueAMinuteIsOneLine()
    {
        QJsonArray points;
        for (int minute = 0; minute < 45; ++minute) {
            points << QJsonObject{{QStringLiteral("tSec"), minute * 60}, {QStringLiteral("mean"), 100 + minute}};
        }
        const QJsonObject series{{QStringLiteral("bucketSec"), 12}, {QStringLiteral("points"), points}};
        const WorkoutDetail w = parseWorkoutDetail({{QStringLiteral("hrSeries"), series}});
        QCOMPARE(w.pulse.size(), 221);
        QVERIFY(std::none_of(w.pulse.begin(), w.pulse.end(), [](double value) { return qIsNaN(value); }));
    }

    // 32 minutes come in steps of 8 s: two values are 7 or 8 steps apart, 15 where one is missing.
    void aMissingMinuteIsBridgedInWholeBeats()
    {
        QJsonArray points;
        for (const int minute : {0, 1, 2, 3, 5, 6}) {
            points << QJsonObject{{QStringLiteral("tSec"), minute * 60 / 8 * 8}, {QStringLiteral("mean"), 100 + minute}};
        }
        const QJsonObject series{{QStringLiteral("bucketSec"), 8}, {QStringLiteral("points"), points}};
        const WorkoutDetail w = parseWorkoutDetail({{QStringLiteral("hrSeries"), series}});
        for (const double value : w.pulse) {
            QCOMPARE(value, std::round(value)); // a NaN is not equal either
        }
    }

    void withoutAPulse()
    {
        const WorkoutDetail w = parseWorkoutDetail(read(R"({"id": "w1", "startedAt": "2001-03-05T06:30:00.000Z", "hrSeries": null, "zones": null})"));
        QVERIFY(w.pulse.isEmpty());
        QVERIFY(w.zones.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestWorkout)
#include "test_workout.moc"
