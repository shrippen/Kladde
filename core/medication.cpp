#include "medication.h"

#include <algorithm>

namespace kladde {

namespace {

constexpr qint64 AheadSeconds = 6 * 3600;

QDateTime moment(const QJsonValue &v)
{
    return QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
}

std::optional<int> whole(const QJsonValue &v)
{
    return v.isDouble() ? std::optional(v.toInt()) : std::nullopt;
}

std::optional<DoseState> stateOf(const QString &name)
{
    static const QHash<QString, DoseState> states{
        {QStringLiteral("upcoming"), DoseState::Upcoming}, {QStringLiteral("due"), DoseState::Due},
        {QStringLiteral("overdue"), DoseState::Overdue},   {QStringLiteral("taken"), DoseState::Taken},
        {QStringLiteral("skipped"), DoseState::Skipped},   {QStringLiteral("missed"), DoseState::Missed},
    };
    const auto it = states.constFind(name);
    return it == states.cend() ? std::nullopt : std::optional(*it);
}

bool isOpen(DoseState state)
{
    return state == DoseState::Upcoming || state == DoseState::Due || state == DoseState::Overdue;
}

// `time` is the field with the time planned; none: no dose Kladde knows the state of.
std::optional<Dose> doseOf(const QJsonObject &o, const QString &medication, QLatin1String time)
{
    const std::optional<DoseState> state = stateOf(o.value(QLatin1String("state")).toString());
    Dose d;
    d.at = moment(o.value(time));
    if (!state || !d.at.isValid()) {
        return std::nullopt;
    }
    d.medication = medication;
    d.dueAt = moment(o.value(QLatin1String("dueAt")));
    d.overdueSince = moment(o.value(QLatin1String("overdueSince")));
    d.missedAfter = moment(o.value(QLatin1String("missedAfter")));
    d.takenAt = moment(o.value(QLatin1String("takenAt")));
    d.takenLate = o.value(QLatin1String("takenLate")).toBool();
    d.state = *state;
    return d;
}

void sortByTime(QList<Dose> &doses)
{
    std::stable_sort(doses.begin(), doses.end(), [](const Dose &a, const Dose &b) { return a.at < b.at; });
}

std::optional<int> rateOf(const QJsonValue &period)
{
    const QJsonObject o = period.toObject();
    const int counted = o.value(QLatin1String("taken")).toInt() + o.value(QLatin1String("missed")).toInt();
    return counted > 0 ? whole(o.value(QLatin1String("rate"))) : std::nullopt;
}

} // namespace

QList<Medication> parseMedications(const QJsonArray &data)
{
    QList<Medication> out;
    for (const QJsonValue &v : data) {
        const QJsonObject o = v.toObject();
        Medication m;
        m.id = o.value(QLatin1String("id")).toString();
        m.name = o.value(QLatin1String("name")).toString();
        if (m.id.isEmpty() || m.name.isEmpty()) {
            continue;
        }
        m.dose = o.value(QLatin1String("dose")).toString();
        m.active = o.value(QLatin1String("active")).toBool(true);
        m.asNeeded = o.value(QLatin1String("asNeeded")).toBool();
        m.takesIntake = o.value(QLatin1String("intakeActionable")).toBool();
        m.lastTakenAt = moment(o.value(QLatin1String("lastTakenAt")));
        m.nextDueAt = moment(o.value(QLatin1String("nextDueAt")));
        m.dosesLeft = whole(o.value(QLatin1String("stockDosesRemaining")));
        m.daysLeft = whole(o.value(QLatin1String("runwayDays")));
        const std::optional<int> trigger = whole(o.value(QLatin1String("lowStockTriggerDays")));
        m.runsLow = trigger && m.daysLeft && *m.daysLeft <= *trigger;
        out << m;
    }
    std::stable_partition(out.begin(), out.end(), [](const Medication &m) { return m.active; });
    return out;
}

bool DosePlan::covers(const QDate &day) const
{
    return from.isValid() && to.isValid() && from <= day.startOfDay() && to >= day.endOfDay();
}

DosePlan parseDoses(const QJsonObject &data)
{
    DosePlan plan{{}, moment(data.value(QLatin1String("from"))), moment(data.value(QLatin1String("to")))};
    QList<Dose> &out = plan.doses;
    for (const QJsonValue &v : data.value(QLatin1String("medications")).toArray()) {
        const QJsonObject medication = v.toObject();
        for (const QJsonValue &slot : medication.value(QLatin1String("slots")).toArray()) {
            const auto d = doseOf(slot.toObject(), medication.value(QLatin1String("medicationId")).toString(), QLatin1String("slotInstant"));
            if (d) {
                out << *d;
            }
        }
    }
    sortByTime(out);
    return plan;
}

QList<Dose> parseCurrentDoses(const QJsonArray &data)
{
    QList<Dose> out;
    for (const QJsonValue &v : data) {
        const QJsonObject current = v[QLatin1String("complianceDisplay")][QLatin1String("currentDose")].toObject();
        auto d = doseOf(current, v[QLatin1String("medicationId")].toString(), QLatin1String("targetAt"));
        if (d) {
            d->awaited = d->state == DoseState::Missed && current.value(QLatin1String("lateTakeCounts")).toBool();
            out << *d;
        }
    }
    return out;
}

QList<Dose> joined(const QList<Dose> &plan, const QList<Dose> &current)
{
    QList<Dose> out = plan;
    for (const Dose &c : current) {
        const bool planned = std::any_of(plan.begin(), plan.end(), [&c](const Dose &d) { return d.medication == c.medication && d.at == c.at; });
        if (!planned) {
            out << c;
        }
    }
    sortByTime(out);
    return out;
}

DoseState stateAt(const Dose &dose, const QDateTime &now)
{
    const bool timed = dose.dueAt.isValid() && dose.overdueSince.isValid() && dose.missedAfter.isValid();
    if (!isOpen(dose.state) || !timed) {
        return dose.state;
    }
    if (now < dose.dueAt) {
        return DoseState::Upcoming;
    }
    if (now <= dose.overdueSince) {
        return DoseState::Due;
    }
    return now <= dose.missedAfter ? DoseState::Overdue : DoseState::Missed;
}

bool standsToday(const Dose &dose, const QDateTime &now)
{
    const DoseState state = stateAt(dose, now);
    const bool open = state == DoseState::Due || state == DoseState::Overdue || dose.awaited;
    const bool taken = dose.takenAt.isValid() && daysAgo(dose.takenAt, now) == 0;
    return daysAgo(dose.at, now) == 0 || open || taken;
}

bool canRecord(const Dose &dose, const QDateTime &now)
{
    const DoseState state = stateAt(dose, now);
    if (state == DoseState::Taken || state == DoseState::Skipped) {
        return false;
    }
    return belongsTo(dose, now);
}

bool belongsTo(const Dose &dose, const QDateTime &taken)
{
    const bool due = dose.dueAt.isValid() && taken >= dose.dueAt;
    return due || taken.secsTo(dose.at) <= AheadSeconds;
}

OutboxCall intakeCall(const Intake &intake, const QString &key)
{
    QJsonObject body{{QStringLiteral("idempotencyKey"), key}};
    if (intake.what == Intake::What::Skipped) {
        body.insert(QStringLiteral("scheduledFor"), utc(intake.slot));
        body.insert(QStringLiteral("skipped"), true);
    } else {
        body.insert(QStringLiteral("takenAt"), utc(intake.at));
        // Before its window HealthLog counts a take for a dose only if it is pinned to it.
        const bool early = intake.at < intake.slot && intake.at < intake.dueAt;
        if (intake.slot.isValid()) {
            body.insert(early ? QStringLiteral("forceSlotInstant") : QStringLiteral("scheduledFor"), utc(intake.slot));
        }
    }
    return {OutboxCall::Verb::Post, QStringLiteral("/api/medications/%1/intake").arg(intake.medication), body};
}

QDateTime lastTimeAt(const QTime &clock, const QDateTime &now)
{
    const QDateTime today(now.date(), clock);
    return today <= now ? today : QDateTime(now.date().addDays(-1), clock);
}

QDateTime nextDose(const Medication &medication, const QList<Dose> &doses, const QDateTime &now)
{
    bool over = false;
    bool known = false;
    for (const Dose &d : doses) {
        if (d.medication != medication.id) {
            continue;
        }
        if (isOpen(stateAt(d, now))) {
            return d.at;
        }
        known = true;
        over = over || d.at == medication.nextDueAt;
    }
    // Past, and no other answer knows the medication: late, not gone.
    const bool gone = over || (known && medication.nextDueAt < now);
    return gone ? QDateTime() : medication.nextDueAt;
}

QHash<QString, Adherence> parseAdherence(const QJsonArray &data)
{
    QHash<QString, Adherence> out;
    for (const QJsonValue &v : data) {
        const QJsonObject o = v.toObject();
        // Without a plan HealthLog sends zeros that mean nothing.
        if (!o.value(QLatin1String("applicable")).toBool()) {
            continue;
        }
        out.insert(o.value(QLatin1String("medicationId")).toString(),
                   {rateOf(o.value(QLatin1String("compliance7"))), rateOf(o.value(QLatin1String("compliance30")))});
    }
    return out;
}

} // namespace kladde
