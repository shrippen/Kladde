#pragma once

#include "api.h"
#include "outbox.h"

#include <QDate>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QTime>

namespace kladde {

// A medication the user adds (Lastenheft LF-54), with one plan. When a dose is due HealthLog
// works out from it, in the time zone of its profile.
struct NewMedication {
    enum class Fault { None, NameMissing, DoseMissing, NoDay, NoTime, TimeTwice, FirstDayMissing, EndsBeforeStart };

    QString name;
    QString dose; // "5 mg"
    Rhythm rhythm = Rhythm::Daily;
    QList<int> days; // Weekly: Qt::DayOfWeek
    int everyWeeks = 1; // Weekly: 2 is every other one, counted from the first day
    int spacing = 1; // Spaced: days from one take to the next
    int weeksOn = 1; // Cyclic: that many weeks with doses, from the first day ...
    int weeksOff = 1; // ... then that many without
    QList<QTime> times; // Spaced: the first alone counts
    QDate firstDay;
    QDate lastDay; // invalid: no end

    // Why HealthLog would refuse it.
    Fault fault() const;
    QJsonObject body() const;
};

// HealthLog knows it again only by the queue's key, for a day.
OutboxCall addMedicationCall(const NewMedication &medication);

} // namespace kladde
