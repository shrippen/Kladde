#include "demomedication.h"

#include <algorithm>

namespace {

const auto Removed = QStringLiteral("removed"); // in m_recorded: the dose is open again
constexpr int LowStockDays = 7; // HealthLog's default mark for "order soon"

QString iso(const QDateTime &t)
{
    return t.isValid() ? t.toUTC().toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'")) : QString();
}

QJsonValue orNull(const QString &text)
{
    return text.isEmpty() ? QJsonValue() : QJsonValue(text);
}

bool isOpen(const QJsonObject &slot)
{
    const QString state = slot.value(QLatin1String("state")).toString();
    return state == QLatin1String("upcoming") || state == QLatin1String("due") || state == QLatin1String("overdue");
}

} // namespace

DemoMedication::DemoMedication(const QJsonArray &list, const When &when)
    : m_list(list)
    , m_when(when)
{
}

QJsonValue DemoMedication::answer(const QByteArray &verb, const QString &route, const QJsonObject &request)
{
    if (route.contains(QLatin1String("/inventory"))) {
        return supply(verb, route, request);
    }
    if (route.contains(QLatin1String("/side-effects"))) {
        return effects(verb, route, request);
    }
    if (verb == "POST" && route.count(QLatin1Char('/')) == 2) { // /api/medications
        const QJsonObject added{{QStringLiteral("id"), QStringLiteral("added-%1").arg(m_list.size())}, {QStringLiteral("name"), request.value(QLatin1String("name"))},
                                {QStringLiteral("amount"), request.value(QLatin1String("dose"))}, {QStringLiteral("as_needed"), request.value(QLatin1String("asNeeded"))}};
        m_list << added;
        return added;
    }
    if (verb == "POST") { // /api/medications/{id}/intake
        const QString slot = request.value(QLatin1String("scheduledFor")).toString(request.value(QLatin1String("forceSlotInstant")).toString());
        QJsonObject &kept = m_recorded[route.section(QLatin1Char('/'), 3, 3) + slot];
        // As needed there is no slot: the latest one counts.
        if (!slot.isEmpty() || kept.value(QLatin1String("takenAt")).toString() < request.value(QLatin1String("takenAt")).toString()) {
            kept = request;
        }
        return request;
    }
    if (verb == "PUT" && route.count(QLatin1Char('/')) == 3) { // /api/medications/{id}
        QJsonObject &changed = m_changed[route.section(QLatin1Char('/'), 3)];
        for (auto it = request.begin(); it != request.end(); ++it) {
            changed.insert(it.key(), it.value());
        }
        return request;
    }
    if (verb == "PUT" || verb == "DELETE") { // …/intake/{medication and slot, see takes()}
        m_recorded.insert(route.section(QLatin1Char('/'), 5), verb == "PUT" ? request : QJsonObject{{Removed, true}});
        return request;
    }
    return look(route);
}

QJsonValue DemoMedication::look(const QString &route) const
{
    if (route.endsWith(QLatin1String("/dose-history"))) {
        return history(route.section(QLatin1Char('/'), 3, 3));
    }
    if (route.endsWith(QLatin1String("/resolved-slots"))) {
        return doses();
    }
    if (route.endsWith(QLatin1String("/intake"))) {
        return takes(route.section(QLatin1Char('/'), 3, 3));
    }
    return route.endsWith(QLatin1String("/compliance")) ? compliance() : list();
}

QString DemoMedication::moment(const QJsonValue &text) const
{
    return text.isString() ? iso(m_when(text.toString())) : QString();
}

QJsonObject DemoMedication::slot(const QString &id, const QJsonObject &dose) const
{
    const QString at = moment(dose.value(QLatin1String("at")));
    QString state = dose.value(QLatin1String("state")).toString();
    QString taken = moment(dose.value(QLatin1String("taken")));
    const auto recorded = m_recorded.constFind(id + at);
    if (recorded != m_recorded.cend()) {
        taken = recorded->value(QLatin1String("takenAt")).toString();
        state = !taken.isEmpty() ? QStringLiteral("taken") : recorded->contains(Removed) ? QStringLiteral("due") : QStringLiteral("skipped");
    }
    // Due since midnight: it can be recorded at any hour the demo runs.
    const QString dueAt = state == QLatin1String("due") ? iso(m_when(dose.value(QLatin1String("at")).toString()).date().startOfDay()) : QString();
    return {{QStringLiteral("slotInstant"), at}, {QStringLiteral("state"), state}, {QStringLiteral("dueAt"), orNull(dueAt)}, {QStringLiteral("takenAt"), orNull(taken)}};
}

QString DemoMedication::lastTaken(const QJsonObject &medication) const
{
    const QString id = medication.value(QLatin1String("id")).toString();
    // The moments sort as text.
    QString last = std::max(moment(medication.value(QLatin1String("last"))), m_recorded.value(id).value(QLatin1String("takenAt")).toString());
    const QJsonArray today = medication.value(QLatin1String("today")).toArray();
    for (const QJsonValue &dose : today) {
        last = std::max(last, slot(id, dose.toObject()).value(QLatin1String("takenAt")).toString());
    }
    return last;
}

QString DemoMedication::nextDue(const QJsonObject &medication) const
{
    const QJsonArray today = medication.value(QLatin1String("today")).toArray();
    for (const QJsonValue &dose : today) {
        const QJsonObject s = slot(medication.value(QLatin1String("id")).toString(), dose.toObject());
        if (isOpen(s)) {
            return s.value(QLatin1String("slotInstant")).toString();
        }
    }
    return moment(medication.value(QLatin1String("next")));
}

// Every day at the times of today's doses.
QJsonArray DemoMedication::schedules(const QJsonObject &medication) const
{
    QJsonArray times;
    const QJsonArray today = medication.value(QLatin1String("today")).toArray();
    for (const QJsonValue &dose : today) {
        times << m_when(dose[QLatin1String("at")].toString()).time().toString(QStringLiteral("HH:mm"));
    }
    return times.isEmpty() ? QJsonArray() : QJsonArray{QJsonObject{{QStringLiteral("timesOfDay"), times}, {QStringLiteral("rrule"), QStringLiteral("FREQ=DAILY")}}};
}

QJsonArray DemoMedication::list() const
{
    QJsonArray out;
    for (const QJsonValue &v : m_list) {
        const QJsonObject m = v.toObject();
        QJsonObject row{
            {QStringLiteral("id"), m.value(QLatin1String("id"))},
            {QStringLiteral("name"), m.value(QLatin1String("name"))},
            {QStringLiteral("dose"), m.value(QLatin1String("amount"))},
            {QStringLiteral("active"), true},
            {QStringLiteral("asNeeded"), m.value(QLatin1String("as_needed")).toBool()},
            {QStringLiteral("intakeActionable"), true},
            {QStringLiteral("schedules"), schedules(m)},
            {QStringLiteral("lastTakenAt"), orNull(lastTaken(m))},
            {QStringLiteral("nextDueAt"), orNull(nextDue(m))},
            {QStringLiteral("stockDosesRemaining"), m.value(QLatin1String("doses_left"))},
            {QStringLiteral("runwayDays"), m.value(QLatin1String("days_left"))},
            {QStringLiteral("lowStockTriggerDays"), m.value(QLatin1String("low")).toBool() ? QJsonValue(LowStockDays) : QJsonValue()},
        };
        const QJsonObject changed = m_changed.value(row.value(QLatin1String("id")).toString());
        for (auto it = changed.begin(); it != changed.end(); ++it) {
            row.insert(it.key(), it.value());
        }
        out << row;
    }
    return out;
}

QJsonObject DemoMedication::doses() const
{
    QJsonArray medications;
    for (const QJsonValue &m : m_list) {
        const QJsonArray today = m[QLatin1String("today")].toArray();
        QJsonArray slotsOfDay;
        for (const QJsonValue &dose : today) {
            slotsOfDay << slot(m[QLatin1String("id")].toString(), dose.toObject());
        }
        medications << QJsonObject{{QStringLiteral("medicationId"), m[QLatin1String("id")]}, {QStringLiteral("slots"), slotsOfDay}};
    }
    const QDate day = m_when(QStringLiteral("@date+0 12:00")).date();
    return {{QStringLiteral("from"), iso(day.startOfDay())}, {QStringLiteral("to"), iso(day.addDays(1).startOfDay())}, {QStringLiteral("medications"), medications}};
}

// Today's alone: the world has no doses of the days before.
QJsonObject DemoMedication::takes(const QString &id) const
{
    QJsonArray events;
    for (const QJsonValue &m : m_list) {
        const QJsonArray today = m[QLatin1String("id")] == id ? m[QLatin1String("today")].toArray() : QJsonArray();
        for (const QJsonValue &dose : today) {
            const QJsonObject s = slot(id, dose.toObject());
            const QJsonValue at = s.value(QLatin1String("slotInstant"));
            const bool skipped = s.value(QLatin1String("state")) == QLatin1String("skipped");
            if (skipped || s.value(QLatin1String("takenAt")).isString()) {
                events << QJsonObject{{QStringLiteral("id"), id + at.toString()}, {QStringLiteral("scheduledFor"), at},
                                      {QStringLiteral("takenAt"), s.value(QLatin1String("takenAt"))}, {QStringLiteral("skipped"), skipped}};
            }
        }
    }
    return {{QStringLiteral("events"), events}, {QStringLiteral("meta"), QJsonObject{{QStringLiteral("total"), events.size()}}}};
}

// Today's alone, as takes().
QJsonObject DemoMedication::history(const QString &id) const
{
    QJsonArray rows;
    for (const QJsonValue &m : m_list) {
        const QJsonArray today = m[QLatin1String("id")] == id ? m[QLatin1String("today")].toArray() : QJsonArray();
        for (const QJsonValue &dose : today) {
            const QJsonObject s = slot(id, dose.toObject());
            const QJsonValue at = s.value(QLatin1String("slotInstant"));
            rows << QJsonObject{{QStringLiteral("kind"), QStringLiteral("slot")}, {QStringLiteral("at"), at}, {QStringLiteral("state"), s.value(QLatin1String("state"))},
                                {QStringLiteral("takenLate"), s.value(QLatin1String("takenLate"))},
                                {QStringLiteral("intake"), QJsonObject{{QStringLiteral("id"), id + at.toString()}, {QStringLiteral("takenAt"), s.value(QLatin1String("takenAt"))}}}};
        }
    }
    return {{QStringLiteral("rows"), rows}};
}

// One open pack with what the world says is left, and what is done to the packs in the demo.
QJsonValue DemoMedication::supply(const QByteArray &verb, const QString &route, const QJsonObject &request)
{
    const QString id = route.section(QLatin1Char('/'), 3, 3);
    const QString pack = route.section(QLatin1Char('/'), 5);
    if (!m_packs.contains(id)) {
        QJsonArray &packs = m_packs[id];
        for (const QJsonValue &m : m_list) {
            const QJsonValue left = m[QLatin1String("doses_left")].isDouble() ? m[QLatin1String("doses_left")] : m[QLatin1String("days_left")];
            if (m[QLatin1String("id")] == id && left.isDouble()) {
                packs << QJsonObject{{QStringLiteral("id"), QStringLiteral("pack-0")}, {QStringLiteral("containerType"), QStringLiteral("BLISTER")},
                                     {QStringLiteral("state"), QStringLiteral("IN_USE")}, {QStringLiteral("unitsRemaining"), left}};
            }
        }
    }

    QJsonArray &packs = m_packs[id];
    if (verb == "POST") {
        packs << QJsonObject{{QStringLiteral("id"), QStringLiteral("pack-%1").arg(packs.size())}, {QStringLiteral("containerType"), request.value(QLatin1String("containerType"))},
                             {QStringLiteral("state"), QStringLiteral("ACTIVE")}, {QStringLiteral("unitsTotal"), request.value(QLatin1String("unitsTotal"))},
                             {QStringLiteral("unitsRemaining"), request.value(QLatin1String("unitsTotal"))}, {QStringLiteral("expiresAt"), request.value(QLatin1String("printedExpiry"))}};
    }
    for (qsizetype i = packs.size() - 1; i >= 0 && !pack.isEmpty(); --i) {
        QJsonObject changed = packs.at(i).toObject();
        if (changed.value(QLatin1String("id")) != pack) {
            continue;
        }
        if (verb == "DELETE") {
            packs.removeAt(i);
            continue;
        }
        changed.insert(QStringLiteral("unitsRemaining"), request.value(QLatin1String("unitsRemaining")));
        packs.replace(i, changed);
    }
    return QJsonObject{{QStringLiteral("items"), packs}};
}

// None to begin with; those noted in the demo, the latest first.
QJsonValue DemoMedication::effects(const QByteArray &verb, const QString &route, const QJsonObject &request)
{
    QJsonArray &effects = m_effects[route.section(QLatin1Char('/'), 3, 3)];
    if (verb == "POST") {
        QJsonObject added = request;
        added.insert(QStringLiteral("id"), QStringLiteral("effect-%1").arg(++m_effectsNoted));
        qsizetype place = 0;
        while (place < effects.size() && effects.at(place)[QLatin1String("occurredAt")].toString() > added.value(QLatin1String("occurredAt")).toString()) {
            ++place;
        }
        effects.insert(place, added);
    }
    for (qsizetype i = effects.size() - 1; i >= 0 && verb == "DELETE"; --i) {
        if (effects.at(i)[QLatin1String("id")] == route.section(QLatin1Char('/'), 5)) {
            effects.removeAt(i);
        }
    }
    return QJsonObject{{QStringLiteral("items"), effects}};
}

QJsonArray DemoMedication::compliance() const
{
    const auto period = [](const QJsonValue &rate) {
        return QJsonObject{{QStringLiteral("taken"), rate}, {QStringLiteral("missed"), 100 - rate.toInt()}, {QStringLiteral("rate"), rate}};
    };
    QJsonArray out;
    for (const QJsonValue &m : m_list) {
        if (m[QLatin1String("as_needed")].toBool()) {
            continue;
        }
        out << QJsonObject{{QStringLiteral("medicationId"), m[QLatin1String("id")]},
                           {QStringLiteral("applicable"), true},
                           {QStringLiteral("compliance7"), period(m[QLatin1String("week")])},
                           {QStringLiteral("compliance30"), period(m[QLatin1String("month")])}};
    }
    return out;
}
