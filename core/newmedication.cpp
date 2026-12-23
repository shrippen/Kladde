#include "newmedication.h"

namespace kladde {

NewMedication::Fault NewMedication::fault() const
{
    if (name.isEmpty()) {
        return Fault::NameMissing;
    }
    if (dose.isEmpty()) {
        return Fault::DoseMissing;
    }
    if (plan.fault() != kladde::Plan::Fault::None) {
        return Fault::Plan;
    }
    if (!firstDay.isValid()) {
        return Fault::FirstDayMissing;
    }
    if (lastDay.isValid() && lastDay < firstDay) {
        return Fault::EndsBeforeStart;
    }
    return Fault::None;
}

QJsonObject NewMedication::body() const
{
    QJsonObject out = plan.body();
    out.insert(QStringLiteral("name"), name);
    out.insert(QStringLiteral("dose"), dose);
    out.insert(QStringLiteral("startsOn"), firstDay.toString(Qt::ISODate));
    if (lastDay.isValid()) {
        out.insert(QStringLiteral("endsOn"), lastDay.toString(Qt::ISODate));
    }
    return out;
}

OutboxCall addMedicationCall(const NewMedication &medication)
{
    return {OutboxCall::Verb::Post, QStringLiteral("/api/medications"), medication.body(), OutboxCall::Known::ForADay};
}

} // namespace kladde
