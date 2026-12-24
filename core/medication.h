#pragma once

#include "api.h"
#include "outbox.h"
#include "plan.h"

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
    bool paused = false; // not when it is over
    bool ended = false; // its course, or the single dose is taken
    QDate firstDay; // of its course; invalid: taken since it was added
    QDate lastDay; // invalid: no end
    bool once = false; // a single dose: its day is HealthLog's
    bool tracked = true; // HealthLog keeps its doses; else it is a record only
    bool hasOwnDoses = false; // a time of its plan has a dose of its own
    std::optional<double> perDose; // units one dose takes from the supply; none: not the same at all times
    bool asNeeded = false; // no plan: it has no doses
    bool takesIntake = false; // HealthLog takes a dose of it today
    // Due some days after the last take: HealthLog's daily plan does not hold its open dose.
    bool spaced = false;
    std::optional<Plan> plan; // none: only HealthLog can change it
    QDateTime lastTakenAt;
    QDateTime nextDueAt;
    std::optional<int> dosesLeft;
    std::optional<int> daysLeft;
    // HealthLog's own mark for "order soon".
    bool runsLow = false;
};

// GET /api/medications: active ones first, else in HealthLog's order.
QList<Medication> parseMedications(const QJsonArray &data);

// What the user changes of a medication (LF-54); only what is set goes to HealthLog.
struct MedicationChange {
    enum class Run { Paused, Resumed };
    enum class Fault { None, NameMissing, DoseMissing, Plan, EndsBeforeStart };

    QString medication; // its id
    std::optional<QString> name;
    std::optional<QString> dose;
    std::optional<Run> run;
    std::optional<QDate> lastDay; // of the plan, that day counts; invalid: no end any more
    std::optional<kladde::Plan> plan; // in place of its plan; the days before keep the one they had

    static MedicationChange fromBody(const QString &medication, const QJsonObject &body);
    QJsonObject body() const;
    // Without what is so already.
    MedicationChange against(const Medication &medication) const;
    // Why HealthLog would refuse it.
    Fault fault(const Medication &medication) const;
};

OutboxCall changeMedicationCall(const MedicationChange &change);
// The medications with what the user changed, and as they stand on this day.
QList<Medication> withChanges(QList<Medication> list, const QList<MedicationChange> &changes, const QDate &today);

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

// A dose of this day, or of another one that is open, waits or was taken today.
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
    bool kept = false; // a correction that stays with this dose (keepsDose)
};

// Its request. `key` is one of its own: HealthLog keeps it with the dose, so one sent twice,
// even days later, counts once.
OutboxCall intakeCall(const Intake &intake, const QString &key);

// A dose HealthLog has as taken or skipped.
struct Take {
    QString id;
    QDateTime slot; // the time planned; of one as needed the time taken
    QDateTime takenAt; // invalid: skipped
    QString amount = {}; // if another than the medication's
    bool automatic = false; // recorded by HealthLog itself, the medication is set so
    bool pinned = false; // to its dose, by the user: HealthLog keeps it there whatever the time
};

// GET /api/medications/{id}/intake: these alone, the newest first, and how many there are.
QString takesPath(const QString &medication, int limit);
QList<Take> parseTakes(const QJsonObject &data);
int takesTotal(const QJsonObject &data);

// Whether it is certain that it stays with its dose when taken at this time: one that was skipped,
// unless the dose is later, and one pinned to it because it was taken early, if it still is.
bool keepsDose(const Take &take, const QDateTime &at);
// Taken at this time. Else HealthLog looks again which dose of the plan it is, and may give it a
// new id.
OutboxCall changeTakeCall(const QString &medication, const Take &take, const QDateTime &at);
// What a correction makes of a dose of the plan until HealthLog's answer. Which one it is then
// cannot be told here (HealthLog names no plan of a dose), only which ones it could be: from an
// hour before the window until it is missed. Open: its own one, when the new time is before that.
enum class Corrected { Untouched, Unsure, Open };
Corrected corrected(const Dose &dose, const Intake &change);
OutboxCall removeTakeCall(const QString &medication, const QString &id);

// The last time a clock showed this, up to now: "22:10", said at 00:30, was yesterday.
QDateTime lastTimeAt(const QTime &clock, const QDateTime &now);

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

// One dose of a month as HealthLog accounts for it (Lastenheft LF-56): planned, whatever became of
// it, or beside the plan.
struct PastDose {
    QString id; // of what is recorded; empty: nothing is
    QDateTime at; // the time planned, else when taken
    bool planned = true;
    DoseState state = DoseState::Upcoming;
    QDateTime takenAt; // invalid: not taken
    bool late = false; // taken after its time; HealthLog says so of one long before it too
    bool waits = false; // said here, not in HealthLog yet

    QDate day() const { return at.toLocalTime().date(); }
};

// GET /api/medications/{id}/dose-history for the month this day is in, by the time here.
QString doseHistoryPath(const QString &medication, const QDate &day);
QList<PastDose> parseDoseHistory(const QJsonObject &data);
// The planned doses one taken at this time could be: the one before and the one after, as far as
// HealthLog's windows reach at most. It names none for a month.
QList<qsizetype> dosesAround(const QList<PastDose> &doses, const QDateTime &time);

} // namespace kladde
