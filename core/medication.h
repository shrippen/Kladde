#pragma once

#include "api.h"

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace kladde {

// A medication as HealthLog lists it (Lastenheft LF-50). Its plan stays there: the doses come
// worked out, and Kladde computes no due time.
struct Medication {
    QString id;
    QString name;
    QString dose; // "5 mg"
    bool active = true; // false when paused, or its course has ended
    bool asNeeded = false; // no plan: it has no doses
    // Due some days after the last take: HealthLog's daily plan does not hold its open dose.
    bool spaced = false;
    QDateTime lastTakenAt;
    QDateTime nextDueAt;
    std::optional<int> dosesLeft;
    std::optional<int> daysLeft;
    // HealthLog's own mark for "order soon".
    bool runsLow = false;
};

// GET /api/medications: active ones first, else in HealthLog's order.
QList<Medication> parseMedications(const QJsonArray &data);

// One dose of the plan, with the three moments HealthLog gives it:
//
//        dueAt ─── on time ─── overdueSince ─── late, still counts ─── missedAfter
//   Upcoming │       Due            │              Overdue                 │ Missed
struct Dose {
    QString medication; // its id
    QDateTime at; // the time planned
    QDateTime dueAt;
    QDateTime overdueSince;
    QDateTime missedAfter;
    QDateTime takenAt;
    bool takenLate = false;
    DoseState state = DoseState::Upcoming; // as HealthLog answered; stateAt() for now
};

// GET /api/medications/resolved-slots: the doses by time, and from when to when HealthLog looked.
struct DosePlan {
    QList<Dose> doses;
    QDateTime from;
    QDateTime to;

    // Whether it holds all of this day: without it, no dose does not mean none planned.
    bool covers(const QDate &day) const;
};
DosePlan parseDoses(const QJsonObject &data);

// An answer of a while ago moves on with the clock; what is taken, skipped or missed stays.
DoseState stateAt(const Dose &dose, const QDateTime &now);

// The doses of this day, and those of earlier ones that are still open.
QList<Dose> dosesOfToday(const QList<Dose> &doses, const QDateTime &now);

// Whether HealthLog names a dose for today or before that is not among these: one that depends on
// the last take, or late for longer than the daily plan reaches back.
bool isOutside(const Medication &medication, const QList<Dose> &doses, const QDateTime &now);

// The next dose of a medication: the one the list names (it may be late), unless `doses` have it
// as dealt with; then their first still open. Invalid where neither is known.
QDateTime nextDose(const Medication &medication, const QList<Dose> &doses, const QDateTime &now);

// How much of the plan was taken, in percent; none where nothing was taken or missed (all
// skipped: HealthLog sends 100 then).
struct Adherence {
    std::optional<int> week;
    std::optional<int> month;
};

// GET /api/medications/compliance, by the medication's id.
QHash<QString, Adherence> parseAdherence(const QJsonArray &data);

} // namespace kladde
