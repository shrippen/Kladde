#pragma once

#include "outbox.h"
#include "plan.h"

#include <QDate>
#include <QJsonObject>
#include <QString>

namespace kladde {

// A medication the user adds (Lastenheft LF-54), with one plan.
struct NewMedication {
    enum class Fault { None, NameMissing, DoseMissing, Plan, FirstDayMissing, EndsBeforeStart };

    QString name;
    QString dose; // "5 mg"
    kladde::Plan plan;
    QDate firstDay;
    QDate lastDay; // invalid: no end

    // Why HealthLog would refuse it; of its plan: Plan::fault().
    Fault fault() const;
    QJsonObject body() const;
};

// HealthLog knows it again only by the queue's key, for a day.
OutboxCall addMedicationCall(const NewMedication &medication);

} // namespace kladde
