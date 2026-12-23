#pragma once

#include "api.h"

#include <QJsonObject>
#include <QList>
#include <QTime>

#include <optional>

namespace kladde {

// When a medication is taken (Lastenheft LF-54). When a dose is due HealthLog works out from it,
// in the time zone of its profile.
struct Plan {
    enum class Fault { None, NoDay, NoTime, TimeTwice };

    Rhythm rhythm = Rhythm::Daily;
    QList<int> days; // Weekly: Qt::DayOfWeek
    int everyWeeks = 1; // Weekly: 2 is every other one, counted from the first day
    int spacing = 1; // Spaced: days from one take to the next
    int weeksOn = 1; // Cyclic: that many weeks with doses, from the first day ...
    int weeksOff = 1; // ... then that many without
    QList<QTime> times; // Spaced: the first alone counts
    // As HealthLog has it: what Kladde's form does not show (a dose of its own, the windows, how
    // long it reminds) goes back with it, for HealthLog writes the whole plan anew.
    QJsonObject kept;

    // Of a medication as HealthLog lists it. None: more than one plan, or a rule (monthly, with an
    // end) that Kladde's form cannot hold; it would be lost.
    static std::optional<Plan> of(const QJsonObject &medication);
    // Why HealthLog would refuse it.
    Fault fault() const;
    // "asNeeded" and "schedules", both, so that it also replaces another one.
    QJsonObject body() const;
};

bool operator==(const Plan &a, const Plan &b);

} // namespace kladde
