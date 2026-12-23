#pragma once

#include "cache.h"
#include "medication.h"
#include "newmedication.h"
#include "pending.h"
#include "session.h"

#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

class Modules;

// The account's medications and today's doses (Lastenheft LF-50), from three calls that are
// kept for a start without a connection:
//
//   /api/medications ──────────── name, dose, last, next, supply ─┐
//   …/resolved-slots ──────────── the doses around today ─────────┼─► today, list
//   …/compliance ──────────────── how much of it was taken ───────┘
//
// What HealthLog said a while ago moves on with the clock: a dose falls due without a new answer.
// What the user says of a dose or changes of a medication (LF-54) goes to the queue
// (kladde::Outbox) and counts here at once.
class Medications : public QObject
{
    Q_OBJECT
    // Today's doses by time: time ("08:00"), day ("yesterday 21:00", empty for today), name,
    // amount, state (kladde::DoseState), taken ("today 08:05"), late, waits (not in HealthLog
    // yet), open (can be recorded); id and slot name it for take() and skip().
    Q_PROPERTY(QVariantList today READ today NOTIFY changed)
    // Of these the ones to deal with: due, late or missed.
    Q_PROPERTY(QVariantList due READ due NOTIFY changed)
    // The medications with a dose for today or before that `today` does not have (kladde::isOutside).
    Q_PROPERTY(QStringList outside READ outside NOTIFY changed)
    // id, name, amount, active, paused, ended (its course is over), once (a single dose), lastDay
    // (undefined: no end), ownDoses (a time of its plan has its own), until (the same as text), waits (a change is not in HealthLog yet), asNeeded, takable (a dose as needed can be recorded), next,
    // last, plan (rhythm, days …, as add() takes it; undefined: only HealthLog can change it), since (its first day as text), week, month (percent, -1: none), days, doses (left, -1: not counted), low.
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
    // The names of the new ones that are not in `list` yet.
    Q_PROPERTY(QStringList added READ added NOTIFY changed)
    // Whether `today` is all of HealthLog's plan for today: an old answer ends some days ahead, a failed one says nothing.
    Q_PROPERTY(bool known READ known NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // HealthLog's module is on.
    Q_PROPERTY(bool available READ available NOTIFY changed)
public:
    Medications(kladde::Session *session, kladde::Cache *cache, const Modules *modules, kladde::Outbox *outbox, QObject *parent = nullptr);

    QVariantList today() const;
    QVariantList due() const;
    QStringList outside() const;
    QVariantList list() const;
    QStringList added() const;
    bool loading() const { return m_open > 0; }
    QString error() const;
    bool available() const;
    bool known() const;

    Q_INVOKABLE void reload();
    // Taken now, or at the last time the clock showed this. `slot` as in `today`; empty: as needed.
    Q_INVOKABLE void take(const QString &id, const QString &slot);
    Q_INVOKABLE void takeAt(const QString &id, const QString &slot, int hour, int minute);
    // What takeAt() would say, "yesterday 22:10"; empty: the time does not belong to the dose.
    Q_INVOKABLE QString takenAs(const QString &id, const QString &slot, int hour, int minute) const;
    Q_INVOKABLE void skip(const QString &id, const QString &slot);

    // What a form holds of it: name, amount, lastDay (null: no end), plan and planWas (as in
    // `list`, now and when the form was opened); what is missing stays as it is.
    // False: not like this (editFault). Nothing changed is fine, and sends nothing.
    Q_INVOKABLE bool edit(const QString &id, const QVariantMap &edits);
    // Why not, for the reader; empty: nothing is wrong.
    Q_INVOKABLE QString editFault(const QString &id, const QVariantMap &edits) const;
    // Paused: no dose is due and none is missed until it goes on.
    Q_INVOKABLE void pause(const QString &id);
    Q_INVOKABLE void resume(const QString &id);

    // A new one, as its form holds it: name, amount, rhythm (kladde::Rhythm), days (1: Monday),
    // everyWeeks, spacing, weeksOn, weeksOff, times ("08:00"), firstDay, lastDay (null: no end).
    // False: not like this (addFault).
    Q_INVOKABLE bool add(const QVariantMap &entered);
    Q_INVOKABLE QString addFault(const QVariantMap &entered) const;

    void setClock(const std::function<QDateTime()> &clock) { m_clock = clock; }

Q_SIGNALS:
    void changed();
    void ticked(); // every minute, also when nothing changed

private:
    using Take = std::function<void(const kladde::Cache::Answer &)>;
    void ask(const QString &path, const Take &take);
    void tick();
    void record(const std::optional<kladde::Intake> &intake);
    void change(const kladde::MedicationChange &wanted);
    static kladde::NewMedication newOf(const QVariantMap &entered);
    kladde::MedicationChange wanted(const QString &id, const QVariantMap &edits) const;
    // Why it cannot have this plan now; empty: it can.
    QString replanFault(const kladde::Medication &medication, const QVariantMap &edits) const;
    // When the user gave it another plan; invalid: its doses are HealthLog's.
    QDateTime replannedAt(const QString &id) const;
    // m_list anew, from the answer and what the user changed; settle() tells the page too.
    void applyChanges();
    void settle();
    // Those of the daily plan that ask to be taken, with what HealthLog does not know yet.
    QList<kladde::Dose> doses() const;
    QList<kladde::Dose> withPending() const;
    QDateTime lastOf(const kladde::Medication &medication) const;
    const kladde::Medication *find(const QString &id) const;
    // none: not to be said (no such dose, dealt with, or a time that does not belong to it)
    std::optional<kladde::Intake> intakeOf(const QString &id, const QString &slot, kladde::Intake::What what, const QDateTime &at) const;

    kladde::Cache *m_cache;
    const Modules *m_modules;
    kladde::Outbox *m_outbox;
    Pending m_pending;
    std::function<QDateTime()> m_clock = [] { return QDateTime::currentDateTime(); };
    QList<kladde::Medication> m_answered; // the list as HealthLog said it
    QList<kladde::Medication> m_list; // with what the user changed, as of today
    kladde::DosePlan m_plan;
    // Which moment they know (Cache::moment).
    quint64 m_listAsked = 0;
    quint64 m_dosesAsked = 0;
    QHash<QString, kladde::Adherence> m_adherence;
    QDateTime m_loadedAt; // of the oldest answer shown
    QString m_error;
    int m_open = 0; // calls under way
    int m_request = 0; // the newest round; an answer to an older one is dropped
    QTimer m_minute;
    QVariantList m_lastTick; // what stood here at the last one
};
