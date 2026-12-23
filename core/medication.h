#pragma once

#include "api.h"
#include "outbox.h"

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
    bool takesIntake = false; // HealthLog takes a dose of it today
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
    bool waits = false; // said here, not in HealthLog yet
    // Missed, but the plan goes on from the next take: it can still be taken.
    bool awaited = false;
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

// GET /api/medications/compliance: of each medication the dose now open, or the next one. The
// plan leaves out a dose that depends on the last one taken, and one late for more than two days.
// Paused medications have one too.
QList<Dose> parseCurrentDoses(const QJsonArray &data);

// Both, by time; a dose in both is the plan's.
QList<Dose> joined(const QList<Dose> &plan, const QList<Dose> &current);

// An answer of a while ago moves on with the clock; what is taken, skipped or missed stays.
DoseState stateAt(const Dose &dose, const QDateTime &now);

// A dose of this day, or of another one that is open, awaited or was taken today.
bool standsToday(const Dose &dose, const QDateTime &now);

// Taken or skipped can still be said of it: open or missed, and now belongs to it.
bool canRecord(const Dose &dose, const QDateTime &now);

// A take at this moment can be of this dose: from when it is due on, or before that not earlier
// than the six hours within which HealthLog counts an early take for a dose.
bool belongsTo(const Dose &dose, const QDateTime &taken);

// One dose the user says something about (Lastenheft LF-51).
struct Intake {
    enum class What { Taken, Skipped };

    QString medication; // its id
    QDateTime slot; // the dose of the plan; invalid: taken as needed
    QDateTime dueAt; // of that dose
    QDateTime at; // when it was taken
    What what = What::Taken;
};

// Its request. `key` is one of its own: HealthLog keeps it with the dose, so one sent twice,
// even days later, counts once.
OutboxCall intakeCall(const Intake &intake, const QString &key);

// The last time a clock showed this, up to now: "22:10", said at 00:30, was yesterday.
QDateTime lastTimeAt(const QTime &clock, const QDateTime &now);

// The next dose of a medication: the first still open (it may be late), else the one the list
// names, unless that has gone by; invalid where neither is known.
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
