#include "workout.h"

#include "api.h"

#include <algorithm>
#include <cmath>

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

// How many steps lie between two values as a rule (the median): HealthLog's steps are often
// shorter than the watch's, e.g. 12 s for a value a minute: 5.
qsizetype usualDistance(const QList<qsizetype> &places)
{
    QList<qsizetype> distances;
    for (qsizetype i = 1; i < places.size(); ++i) {
        distances << places[i] - places[i - 1];
    }
    std::sort(distances.begin(), distances.end());
    return distances.isEmpty() ? 1 : distances[(distances.size() - 1) / 2];
}

// One value a step from the start on. Up to about twice the usual distance between two values
// the steps lie on the line; a longer gap was not measured and holds no number (NaN):
//   60 s: 90, 120 s: 100, 180 s: 110, 300 s: 130, 600 s: 140
//   ─►  NaN, 90, 100, 110, 120, 130, NaN, NaN, NaN, NaN, 140
QList<double> evenPulse(const QJsonArray &points, int step)
{
    QList<qsizetype> places;
    QList<double> values;
    for (const QJsonValue &p : points) {
        const qsizetype place = p[QLatin1String("tSec")].toInt() / step;
        if (places.isEmpty() || place > places.constLast()) {
            places << place;
            values << p[QLatin1String("mean")].toDouble();
        }
    }

    // One more: a minute in steps of 8 s is 7 or 8 of them.
    const qsizetype longest = 2 * usualDistance(places) + 1;
    QList<double> out;
    for (qsizetype i = 0; i < places.size(); ++i) {
        const qsizetype distance = places[i] + 1 - out.size();
        const bool measured = i > 0 && distance <= longest;
        const double before = measured ? values[i - 1] : qQNaN();
        for (qsizetype k = 1; k < distance; ++k) {
            // Whole beats: the chart reads them out.
            out << std::round(before + (values[i] - before) * double(k) / double(distance));
        }
        out << values[i];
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
