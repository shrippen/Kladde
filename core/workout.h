#pragma once

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace kladde {

// A training as HealthLog lists it (Lastenheft LF-43); of twins from two sources only one.
struct Workout {
    QString id;
    QString sport; // "running"
    QDateTime at;
    int seconds = 0;
    std::optional<double> metres;
    std::optional<double> kcal;
    std::optional<int> meanPulse;
    std::optional<int> highPulse;
};

// GET /api/workouts, the newest first.
QString workoutsPath(int limit, int offset);
// Those of the month that starts with this day; in local time, no month has more than HealthLog gives at once.
QString workoutMonthPath(const QDate &first);
QList<Workout> parseWorkouts(const QJsonObject &data);
int workoutsTotal(const QJsonObject &data);

// How long the heart beat in a range of pulse, from 1 (easy) to 5.
struct PulseZone {
    int zone = 0;
    std::optional<int> low; // none: from the start
    std::optional<int> high; // none: open
    int seconds = 0;
};

struct WorkoutDetail {
    Workout workout;
    std::optional<double> climb; // metres
    std::optional<int> steps;
    std::optional<int> pause; // seconds
    // The mean pulse every `step` seconds from the start on, for a line of even steps: where
    // nothing was measured (`pulseGaps`) the line goes straight on. Empty: HealthLog has too little.
    QList<double> pulse;
    bool pulseGaps = false;
    int step = 0;
    QList<PulseZone> zones;
};

// GET /api/workouts/{id}, without the single samples. Its route comes along and is not read.
QString workoutPath(const QString &id);
WorkoutDetail parseWorkoutDetail(const QJsonObject &data);

} // namespace kladde
