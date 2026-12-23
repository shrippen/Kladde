#include "medication.h"

#include <algorithm>

namespace kladde {

namespace {

constexpr qint64 AheadSeconds = 6 * 3600;
// HealthLog: a take this long before the window is still of that dose (EARLY_GRACE_MS) ...
constexpr qint64 EarlySeconds = 3600;
// ... and one this long before its own dose keeps it (TAKEN_SLOT_FORWARD_GRACE_MS).
constexpr qint64 OwnAheadSeconds = 5 * 60;

// Of a medication, read and sent.
const auto Name = QStringLiteral("name");
const auto DoseText = QStringLiteral("dose");
const auto Active = QStringLiteral("active");
const auto StartsOn = QStringLiteral("startsOn");
const auto EndsOn = QStringLiteral("endsOn");
const auto Schedules = QStringLiteral("schedules");
const auto UnitsPerDose = QStringLiteral("unitsPerDose");

// "2001-03-05", or a moment on it.
QDate day(const QJsonValue &v)
{
    return QDate::fromString(v.toString().left(10), Qt::ISODate);
}

void activeFirst(QList<Medication> &list)
{
    std::stable_partition(list.begin(), list.end(), [](const Medication &m) { return m.active; });
}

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
    d.takenLate = o.value(QLatin1String("takenLate")).toBool() && d.takenAt > d.at;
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
        const bool off = !o.value(Active).toBool(true);
        m.once = o.value(QLatin1String("oneShot")).toBool();
        // A single dose it switches off itself once that is taken.
        const bool done = m.once && o.value(QLatin1String("lastTakenAt")).isString();
        m.ended = o.value(QLatin1String("courseStatus")) == QLatin1String("ENDED") || (off && done);
        m.paused = off && !m.ended;
        m.active = !m.paused && !m.ended;
        m.tracked = o.value(QLatin1String("trackIntake")).toBool(true);
        m.firstDay = day(o.value(StartsOn));
        m.lastDay = day(o.value(EndsOn));
        m.asNeeded = o.value(QLatin1String("asNeeded")).toBool();
        m.takesIntake = o.value(QLatin1String("intakeActionable")).toBool();
        const QJsonArray schedules = o.value(Schedules).toArray();
        m.spaced = std::any_of(schedules.begin(), schedules.end(), [](const QJsonValue &s) { return s[QLatin1String("rollingIntervalDays")].isDouble(); });
        m.hasOwnDoses = std::any_of(schedules.begin(), schedules.end(), [](const QJsonValue &s) { return !s[DoseText].toString().isEmpty(); });
        const bool sameUnits = std::none_of(schedules.begin(), schedules.end(), [](const QJsonValue &s) { return s[UnitsPerDose].isDouble(); });
        if (sameUnits && o.value(UnitsPerDose).isDouble()) {
            m.perDose = o.value(UnitsPerDose).toDouble();
        }
        // A record keeps its plan, a single dose has its day alone.
        m.plan = m.tracked && !m.once ? Plan::of(o) : std::nullopt;
        m.lastTakenAt = moment(o.value(QLatin1String("lastTakenAt")));
        m.nextDueAt = moment(o.value(QLatin1String("nextDueAt")));
        m.dosesLeft = whole(o.value(QLatin1String("stockDosesRemaining")));
        m.daysLeft = whole(o.value(QLatin1String("runwayDays")));
        const std::optional<int> trigger = whole(o.value(QLatin1String("lowStockTriggerDays")));
        m.runsLow = trigger && m.daysLeft && *m.daysLeft <= *trigger;
        out << m;
    }
    activeFirst(out);
    return out;
}

MedicationChange MedicationChange::fromBody(const QString &medication, const QJsonObject &body)
{
    MedicationChange out;
    out.medication = medication;
    if (body.contains(Name)) {
        out.name = body.value(Name).toString();
    }
    if (body.contains(DoseText)) {
        out.dose = body.value(DoseText).toString();
    }
    if (body.contains(Active)) {
        out.run = body.value(Active).toBool() ? Run::Resumed : Run::Paused;
    }
    if (body.contains(EndsOn)) {
        out.lastDay = day(body.value(EndsOn));
    }
    if (body.contains(Schedules)) {
        out.plan = kladde::Plan::of(body);
    }
    return out;
}

QJsonObject MedicationChange::body() const
{
    QJsonObject out = plan ? plan->body() : QJsonObject();
    if (name) {
        out.insert(Name, *name);
    }
    if (dose) {
        out.insert(DoseText, *dose);
    }
    if (run) {
        out.insert(Active, *run == Run::Resumed);
    }
    if (lastDay) {
        out.insert(EndsOn, lastDay->isValid() ? QJsonValue(lastDay->toString(Qt::ISODate)) : QJsonValue());
    }
    return out;
}

MedicationChange MedicationChange::against(const Medication &medication) const
{
    MedicationChange out = *this;
    if (name == medication.name) {
        out.name.reset();
    }
    if (dose == medication.dose) {
        out.dose.reset();
    }
    if (run == (medication.paused ? Run::Paused : Run::Resumed)) {
        out.run.reset();
    }
    if (lastDay == medication.lastDay) {
        out.lastDay.reset();
    }
    if (plan == medication.plan) {
        out.plan.reset();
    }
    return out;
}

MedicationChange::Fault MedicationChange::fault(const Medication &medication) const
{
    if (name && name->isEmpty()) {
        return Fault::NameMissing;
    }
    if (dose && dose->isEmpty()) {
        return Fault::DoseMissing;
    }
    if (plan && plan->fault() != kladde::Plan::Fault::None) {
        return Fault::Plan;
    }
    if (lastDay && lastDay->isValid() && medication.firstDay.isValid() && *lastDay < medication.firstDay) {
        return Fault::EndsBeforeStart;
    }
    return Fault::None;
}

OutboxCall changeMedicationCall(const MedicationChange &change)
{
    return {OutboxCall::Verb::Put, QStringLiteral("/api/medications/%1").arg(change.medication), change.body()};
}

static void apply(const MedicationChange &c, Medication &m, const QDate &today)
{
    m.name = c.name.value_or(m.name);
    m.dose = c.dose.value_or(m.dose);
    m.paused = c.run ? *c.run == MedicationChange::Run::Paused : m.paused;
    // For the paused one HealthLog said no.
    m.takesIntake = c.run == MedicationChange::Run::Resumed ? m.tracked && (!m.firstDay.isValid() || m.firstDay <= today) : m.takesIntake;
    m.lastDay = c.lastDay.value_or(m.lastDay);
    if (c.plan) {
        m.plan = c.plan;
        m.asNeeded = c.plan->rhythm == Rhythm::AsNeeded;
        m.spaced = c.plan->rhythm == Rhythm::Spaced;
        m.nextDueAt = {}; // only HealthLog knows it now
    }
}

QList<Medication> withChanges(QList<Medication> list, const QList<MedicationChange> &changes, const QDate &today)
{
    for (Medication &m : list) {
        for (const MedicationChange &c : changes) {
            if (c.medication != m.id) {
                continue;
            }
            apply(c, m, today);
        }
        m.ended = m.ended || (m.lastDay.isValid() && m.lastDay < today);
        m.paused = m.paused && !m.ended;
        m.active = !m.paused && !m.ended;
        m.takesIntake = m.takesIntake && m.active;
        if (m.lastDay.isValid() && m.nextDueAt.toLocalTime().date() > m.lastDay) {
            m.nextDueAt = {};
        }
    }
    activeFirst(list);
    return list;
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
    if (state == DoseState::Taken || state == DoseState::Skipped || state == DoseState::Unsure) {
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
        t.pinned = o.value(QLatin1String("attributionSource")) == QLatin1String("USER_PIN");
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

bool keepsDose(const Take &take, const QDateTime &at)
{
    if (!take.takenAt.isValid()) {
        return take.slot <= at.addSecs(OwnAheadSeconds);
    }
    return take.pinned && take.takenAt < take.slot && at < take.slot && at.secsTo(take.slot) <= AheadSeconds;
}

OutboxCall changeTakeCall(const QString &medication, const Take &take, const QDateTime &at)
{
    QJsonObject body{{QStringLiteral("takenAt"), utc(at)}, {QStringLiteral("skipped"), false}};
    // Without it HealthLog would take the pin off.
    if (take.takenAt.isValid() && keepsDose(take, at)) {
        body.insert(QStringLiteral("forceSlotInstant"), utc(take.slot));
    }
    return {OutboxCall::Verb::Put, QStringLiteral("/api/medications/%1/intake/%2").arg(medication, take.id), body};
}

Corrected corrected(const Dose &dose, const Intake &change)
{
    if (dose.medication != change.medication) {
        return Corrected::Untouched;
    }
    const QDateTime from = dose.dueAt.addSecs(-EarlySeconds);
    if (dose.at == change.slot) {
        const bool passed = from.isValid() && change.at < from && change.at.addSecs(OwnAheadSeconds) < dose.at;
        return passed ? Corrected::Open : Corrected::Unsure;
    }
    const bool within = from.isValid() && dose.missedAfter.isValid() && change.at >= from && change.at <= dose.missedAfter;
    return within ? Corrected::Unsure : Corrected::Untouched;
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

// Beside the plan HealthLog names no state. Most were taken; skipped or missed is one whose dose
// left the plan.
static DoseState stateBeside(const QJsonValue &intake)
{
    if (intake[QLatin1String("skipped")].toBool()) {
        return DoseState::Skipped;
    }
    return intake[QLatin1String("autoMissed")].toBool() ? DoseState::Missed : DoseState::Taken;
}

// How far apart the doses of a plan are, by the two closest. HealthLog's windows are hours long
// below 36 hours, days long from there on.
enum class Pace { Daily, Sparse };

static Pace paceOf(QList<QDateTime> times)
{
    constexpr qint64 SparseSeconds = 36 * 3600;
    std::sort(times.begin(), times.end());
    const auto close = [](const QDateTime &a, const QDateTime &b) { return a != b && a.secsTo(b) < SparseSeconds; };
    return std::adjacent_find(times.begin(), times.end(), close) == times.end() ? Pace::Sparse : Pace::Daily;
}

// Whether a dose planned at `at` can hold one taken at `time`. A window the user set may span the
// whole day of the dose; without one it is an hour around it, or a day.
//
//   daily    1 h early ├─ day of the dose ─┤ 3 h late
//   sparse   1 h early ├─ 1 day ─ at ─ 1 day ─┤ 4 days late
static bool reaches(const QDateTime &at, Pace pace, const QDateTime &time)
{
    constexpr qint64 Hour = 3600;
    if (pace == Pace::Sparse) {
        return time >= at.addDays(-1).addSecs(-EarlySeconds) && time <= at.addDays(6);
    }
    const QDate day = at.toLocalTime().date();
    const QDateTime from = std::min(day.startOfDay(), at.addSecs(-Hour));
    const QDateTime to = std::max(day.addDays(1).startOfDay(), at.addSecs(Hour));
    return time >= from.addSecs(-EarlySeconds) && time <= to.addSecs(3 * Hour);
}

QList<qsizetype> dosesAround(const QList<PastDose> &doses, const QDateTime &time)
{
    QList<QDateTime> times;
    qsizetype before = -1;
    qsizetype after = -1;
    for (qsizetype i = 0; i < doses.size(); ++i) {
        const QDateTime &at = doses[i].at;
        if (!doses[i].planned) {
            continue;
        }
        times << at;
        if (at <= time && (before < 0 || at > doses[before].at)) {
            before = i;
        }
        if (at > time && (after < 0 || at < doses[after].at)) {
            after = i;
        }
    }

    const Pace pace = paceOf(times);
    QList<qsizetype> out;
    for (const qsizetype i : {before, after}) {
        if (i >= 0 && reaches(doses[i].at, pace, time)) {
            out << i;
        }
    }
    return out;
}

QString doseHistoryPath(const QString &medication, const QDate &day)
{
    const QDate first(day.year(), day.month(), 1);
    const QDateTime last = first.addMonths(1).startOfDay().addMSecs(-1);
    return QStringLiteral("/api/medications/%1/dose-history?from=%2&to=%3").arg(medication, utc(first.startOfDay()), utc(last));
}

QList<PastDose> parseDoseHistory(const QJsonObject &data)
{
    QList<PastDose> out;
    const QJsonArray rows = data.value(QLatin1String("rows")).toArray();
    for (const QJsonValue &row : rows) {
        const QJsonValue intake = row[QLatin1String("intake")];
        PastDose d;
        d.id = intake[QLatin1String("id")].toString();
        d.at = moment(row[QLatin1String("at")]);
        d.planned = row[QLatin1String("kind")] == QLatin1String("slot");
        d.state = d.planned ? stateOf(row[QLatin1String("state")].toString()).value_or(DoseState::Upcoming) : stateBeside(intake);
        d.takenAt = moment(intake[QLatin1String("takenAt")]);
        d.late = row[QLatin1String("takenLate")].toBool() && d.takenAt > d.at;
        out << d;
    }
    return out;
}

} // namespace kladde
