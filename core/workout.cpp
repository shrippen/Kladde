#include "workout.h"

#include "api.h"

namespace kladde {

namespace {

// The most HealthLog gives in one answer.
constexpr int MostRows = 200;

std::optional<double> number(const QJsonValue &v)
{
    return v.isDouble() ? std::optional(v.toDouble()) : std::nullopt;
}

std::optional<int> whole(const QJsonValue &v)
{
    return v.isDouble() ? std::optional(v.toInt()) : std::nullopt;
}

Workout parseWorkout(const QJsonValue &w)
{
    return {w[QLatin1String("id")].toString(),
            w[QLatin1String("sportType")].toString(),
            QDateTime::fromString(w[QLatin1String("startedAt")].toString(), Qt::ISODateWithMs),
            w[QLatin1String("durationSec")].toInt(),
            number(w[QLatin1String("distanceM")]),
            number(w[QLatin1String("activeEnergyKcal")]),
            whole(w[QLatin1String("avgHr")]),
            whole(w[QLatin1String("maxHr")])};
}

// One value a step from the start on, no number (NaN) where nothing was measured:
//   60 s: 90, 120 s: 100, 240 s: 120  ─►  NaN, 90, 100, NaN, 120
QList<double> evenPulse(const QJsonArray &points, int step)
{
    QList<double> out;
    for (const QJsonValue &p : points) {
        const qsizetype at = p[QLatin1String("tSec")].toInt() / step;
        if (at < out.size()) {
            continue;
        }
        out.resize(at, qQNaN());
        out << p[QLatin1String("mean")].toDouble();
    }
    return out;
}

} // namespace

QString workoutsPath(int limit, int offset)
{
    return QStringLiteral("/api/workouts?limit=%1&offset=%2").arg(limit).arg(offset);
}

QString workoutMonthPath(const QDate &first)
{
    return QStringLiteral("/api/workouts?limit=%1&offset=0&since=%2&until=%3").arg(MostRows).arg(utc(first.startOfDay()), utc(first.addMonths(1).startOfDay().addMSecs(-1)));
}

QList<Workout> parseWorkouts(const QJsonObject &data)
{
    QList<Workout> out;
    const QJsonArray all = data.value(QLatin1String("workouts")).toArray();
    for (const QJsonValue &w : all) {
        const Workout workout = parseWorkout(w);
        if (!workout.id.isEmpty() && workout.at.isValid()) {
            out << workout;
        }
    }
    return out;
}

int workoutsTotal(const QJsonObject &data)
{
    return data.value(QLatin1String("meta"))[QLatin1String("total")].toInt();
}

QString workoutPath(const QString &id)
{
    return QStringLiteral("/api/workouts/%1?compact=1").arg(id);
}

WorkoutDetail parseWorkoutDetail(const QJsonObject &data)
{
    WorkoutDetail out;
    out.workout = parseWorkout(data);
    out.climb = number(data.value(QLatin1String("elevationM")));
    out.steps = whole(data.value(QLatin1String("stepCount")));
    out.pause = whole(data.value(QLatin1String("pauseDurationSec")));

    const QJsonValue curve = data.value(QLatin1String("hrSeries"));
    out.step = curve[QLatin1String("bucketSec")].toInt();
    if (out.step > 0) {
        out.pulse = evenPulse(curve[QLatin1String("points")].toArray(), out.step);
    }
    const QJsonArray zones = data.value(QLatin1String("zones"))[QLatin1String("zones")].toArray();
    for (const QJsonValue &z : zones) {
        out.zones << PulseZone{z[QLatin1String("zone")].toInt(), whole(z[QLatin1String("lowBpm")]), whole(z[QLatin1String("highBpm")]), z[QLatin1String("seconds")].toInt()};
    }
    return out;
}

} // namespace kladde
