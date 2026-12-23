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
    bool active = true;
    bool asNeeded = false; // no plan: it has no doses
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

// GET /api/medications/resolved-slots, by time.
QList<Dose> parseDoses(const QJsonObject &data);

// An answer of a while ago moves on with the clock; what is taken, skipped or missed stays.
DoseState stateAt(const Dose &dose, const QDateTime &now);

// The doses of this day, and those of earlier ones that can still be taken.
QList<Dose> dosesOfToday(const QList<Dose> &doses, const QDateTime &now);

// How much of the plan was taken, in percent; none without a dose expected.
struct Adherence {
    std::optional<int> week;
    std::optional<int> month;
};

// GET /api/medications/compliance, by the medication's id.
QHash<QString, Adherence> parseAdherence(const QJsonArray &data);

} // namespace kladde
