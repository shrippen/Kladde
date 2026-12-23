#include "medication.h"

#include <algorithm>
#include <cstdlib>

namespace kladde {

namespace {

constexpr qint64 AheadSeconds = 6 * 3600;
// HealthLog: a take this long before the window is still of that dose (EARLY_GRACE_MS) ...
constexpr qint64 EarlySeconds = 3600;
// ... and one this long before its own dose keeps it (TAKEN_SLOT_FORWARD_GRACE_MS).
constexpr qint64 OwnAheadSeconds = 5 * 60;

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

// none: no dose Kladde knows the state of
std::optional<Dose> doseOf(const QJsonObject &o, const QString &medication)
{
    const std::optional<DoseState> state = stateOf(o.value(QLatin1String("state")).toString());
    Dose d;
    d.at = moment(o.value(QLatin1String("slotInstant")));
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
        // HealthLog leaves `active` on when a course ends.
        m.active = o.value(QLatin1String("active")).toBool(true) && o.value(QLatin1String("courseStatus")) != QLatin1String("ENDED");
        m.asNeeded = o.value(QLatin1String("asNeeded")).toBool();
        m.takesIntake = o.value(QLatin1String("intakeActionable")).toBool();
        const QJsonArray schedules = o.value(QLatin1String("schedules")).toArray();
        m.spaced = std::any_of(schedules.begin(), schedules.end(), [](const QJsonValue &s) { return s[QLatin1String("rollingIntervalDays")].isDouble(); });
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
            const auto d = doseOf(slot.toObject(), medication.value(QLatin1String("medicationId")).toString());
            if (d) {
                out << *d;
            }
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Dose &a, const Dose &b) { return a.at < b.at; });
    return plan;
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
    const bool open = state == DoseState::Due || state == DoseState::Overdue;
    const bool taken = dose.takenAt.isValid() && daysAgo(dose.takenAt, now) == 0;
    return daysAgo(dose.at, now) == 0 || open || taken || dose.waits;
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

QString takesPath(const QString &medication, int limit)
{
    return QStringLiteral("/api/medications/%1/intake?status=completed&limit=%2").arg(medication).arg(limit);
}

QList<Take> parseTakes(const QJsonObject &data)
{
    QList<Take> out;
    for (const QJsonValue &v : data.value(QLatin1String("events")).toArray()) {
        const QJsonObject o = v.toObject();
        Take t;
        t.id = o.value(QLatin1String("id")).toString();
        t.slot = moment(o.value(QLatin1String("scheduledFor")));
        if (!o.value(QLatin1String("skipped")).toBool()) {
            t.takenAt = moment(o.value(QLatin1String("takenAt")));
        }
        t.amount = o.value(QLatin1String("doseTaken")).toString();
        t.automatic = o.value(QLatin1String("autoRecorded")).toBool();
        if (!t.id.isEmpty() && t.slot.isValid()) {
            out << t;
        }
    }
    return out;
}

int takesTotal(const QJsonObject &data)
{
    return data.value(QLatin1String("meta")).toObject().value(QLatin1String("total")).toInt();
}

OutboxCall changeTakeCall(const QString &medication, const QString &id, const QDateTime &at)
{
    const QJsonObject body{{QStringLiteral("takenAt"), utc(at)}, {QStringLiteral("skipped"), false}};
    return {OutboxCall::Verb::Put, QStringLiteral("/api/medications/%1/intake/%2").arg(medication, id), body};
}

// From when on a take is of this dose: early, but not while the one before still counts.
static QDateTime countsFrom(const Dose &dose, const QList<Dose> &doses)
{
    QDateTime from = dose.dueAt.addSecs(-EarlySeconds);
    for (const Dose &d : doses) {
        if (d.medication == dose.medication && d.at < dose.at && d.missedAfter > from) {
            from = d.missedAfter;
        }
    }
    return std::min(from, dose.dueAt);
}

// The dose whose time this is. Two can meet at a moment: on time goes before late, then the nearer.
static QDateTime slotAt(const QString &medication, const QDateTime &taken, const QList<Dose> &doses)
{
    using Rank = std::pair<bool, qint64>; // late, how far from the time planned
    std::optional<Rank> best;
    QDateTime slot;
    for (const Dose &d : doses) {
        const bool known = d.medication == medication && d.dueAt.isValid() && d.overdueSince.isValid() && d.missedAfter.isValid();
        if (!known || taken > d.missedAfter || taken < countsFrom(d, doses)) {
            continue;
        }
        const Rank rank{taken > d.overdueSince, std::abs(taken.secsTo(d.at))};
        if (!best || rank < *best) {
            best = rank;
            slot = d.at;
        }
    }
    return slot;
}

QDateTime slotAfterChange(const Intake &change, bool wasTaken, const QList<Dose> &doses)
{
    const QDateTime own = change.slot <= change.at.addSecs(OwnAheadSeconds) ? change.slot : QDateTime();
    if (!wasTaken && own.isValid()) {
        return own;
    }
    const QDateTime slot = slotAt(change.medication, change.at, doses);
    return slot.isValid() ? slot : own;
}

OutboxCall removeTakeCall(const QString &medication, const QString &id)
{
    return {OutboxCall::Verb::Delete, QStringLiteral("/api/medications/%1/intake/%2").arg(medication, id), {}};
}

QDateTime lastTimeAt(const QTime &clock, const QDateTime &now)
{
    const QDateTime today(now.date(), clock);
    return today <= now ? today : QDateTime(now.date().addDays(-1), clock);
}

bool isOutside(const Medication &medication, const QList<Dose> &doses, const QDateTime &now)
{
    const QDateTime &next = medication.nextDueAt;
    if (!medication.active || !next.isValid() || daysAgo(next, now) < 0) {
        return false;
    }
    return std::none_of(doses.begin(), doses.end(), [&](const Dose &d) { return d.medication == medication.id && d.at == next; });
}

QDateTime nextDose(const Medication &medication, const QList<Dose> &doses, const QDateTime &now)
{
    if (!medication.active) {
        return {};
    }
    QDateTime open;
    QDateTime named = medication.nextDueAt;
    for (const Dose &d : doses) {
        if (d.medication != medication.id) {
            continue;
        }
        if (d.at == medication.nextDueAt) {
            named = {};
        }
        if (!open.isValid() && isOpen(stateAt(d, now))) {
            open = d.at;
        }
    }
    if (!named.isValid() || !open.isValid()) {
        return named.isValid() ? named : open;
    }
    return std::min(named, open);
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
