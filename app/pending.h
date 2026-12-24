#pragma once

#include "api.h"
#include "cache.h"
#include "medication.h"
#include "outbox.h"
#include "pack.h"
#include "reminder.h"
#include "sideeffect.h"

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>

#include <optional>

// What the queue keeps of an entry to show it:
//   {"kind": "Weight", "values": {"value": 72.4}, "at": "2001-03-05T06:30:00.000Z"}
// and of a change or deletion of one HealthLog has: "what", its "id" there, "was" (its time
// before) and the whole "note".
struct Entered {
    enum class What { New, Change, Deletion, Restoration };

    kladde::EntryKind kind{};
    QHash<QString, double> values;
    QDateTime at;
    What what = What::New;
    QString id;
    QDateTime was;
    QString note;

    // "Weight", as the queue and the settings write it.
    static QString nameOf(kladde::EntryKind kind);
    // None: the queue holds something else, a dose, a medication, a pack or a side effect.
    static std::optional<Entered> fromJson(const QJsonObject &about);
    QJsonObject toJson() const;
};

// What the queue keeps of a dose (Lastenheft LF-51):
//   {"medication": "clx…", "name": "Ramipril 5 mg", "slot": "2001-03-05T07:00:00.000Z", "at": …}
// without "slot" when taken as needed, with "skipped" when left out. A correction or removal of
// one HealthLog has: "what", its "id" there and "was" (when it was taken before), as Entered;
// "kept" when the correction stays with the dose.
struct EnteredDose {
    kladde::Intake intake;
    QString name;
    Entered::What what = Entered::What::New;
    QString id = {};
    QDateTime was = {};

    // Corrected, and only HealthLog knows which dose of the plan it is then.
    bool unsure() const { return what == Entered::What::Change && !intake.kept; }

    static std::optional<EnteredDose> fromJson(const QJsonObject &about);
    QJsonObject toJson() const;
};

// What the queue keeps of a change to a medication (Lastenheft LF-54):
//   {"changed": "clx…", "name": "Ramipril", "body": {"dose": "10 mg"}, "at": …}
// and of a new one: "changed" is empty, HealthLog has yet to give it an id.
struct EnteredMedication {
    kladde::MedicationChange change;
    QString name; // before it
    QDateTime at;

    bool isNew() const { return change.medication.isEmpty(); }

    static std::optional<EnteredMedication> fromJson(const QJsonObject &about);
    QJsonObject toJson() const;
};

// What the queue keeps of a pack (Lastenheft LF-55):
//   {"supply": "clx…", "name": "Ramipril 5 mg", "kind": "BLISTER", "units": 30, "until": "2002-06-01", "at": …}
// Counted anew or deleted: "what" and the pack's "id".
struct EnteredPack {
    kladde::PackChange change;
    QString name; // of the medication
    QDateTime at;

    static std::optional<EnteredPack> fromJson(const QJsonObject &about);
    QJsonObject toJson() const;
};

// What the queue keeps of a side effect (Lastenheft LF-56):
//   {"sideEffect": "clx…", "name": "Ramipril 5 mg", "symptom": "NAUSEA", "severity": 2, "at": …, "note": …}
// Deleted: "what" and its "id".
struct EnteredSideEffect {
    kladde::SideEffectChange change;
    QString name; // of the medication

    static std::optional<EnteredSideEffect> fromJson(const QJsonObject &about);
    QJsonObject toJson() const;
};

// What the queue keeps of a reminder (Lastenheft LF-40):
//   {"reminder": "clx…", "name": "Dentist", "what": "later", "until": "2001-03-06", "at": …}
struct EnteredReminder {
    kladde::ReminderChange change;
    QString name; // its label
    QDateTime at;

    static std::optional<EnteredReminder> fromJson(const QJsonObject &about);
    QJsonObject toJson() const;
};

// What was entered and HealthLog's values on screen do not know yet.
//
//   entered ─► waits in the queue ─► in HealthLog ─► in its next answer
//      └──────────────── held here ─────────────────────┘
class Pending
{
public:
    enum class State { Waits, Sent };

    struct Item {
        Entered entered;
        State state = State::Waits;
    };

    struct Value {
        kladde::MetricValue metric;
        QDateTime at;
        State state = State::Waits;
        QString id; // as Entered has it
    };

    struct Dose {
        EnteredDose entered;
        State state = State::Waits;
    };

    struct Medication {
        EnteredMedication entered;
        State state = State::Waits;
    };

    struct Pack {
        EnteredPack entered;
        State state = State::Waits;
    };

    struct SideEffect {
        EnteredSideEffect entered;
        State state = State::Waits;
    };

    explicit Pending(const kladde::Outbox *outbox)
        : m_outbox(outbox)
    {
    }

    // What an answer asked for at the moment `asked` (Cache) cannot know, in the order it was
    // done. Not what HealthLog refused, nor another account's.
    QList<Item> items(quint64 asked) const;
    // The values of these, new or changed, oldest first.
    QList<Value> values(quint64 asked) const;
    // The doses among them.
    QList<Dose> doses(quint64 asked) const;
    // The changes to medications among them.
    QList<Medication> medications(quint64 asked) const;
    // What is said of packs among them.
    QList<Pack> packs(quint64 asked) const;
    // The side effects among them.
    QList<SideEffect> sideEffects(quint64 asked) const;
    // What was said of reminders among them.
    QList<kladde::ReminderChange> reminders(quint64 asked) const;
    void sent(const kladde::OutboxItem &item)
    {
        if (!item.takingBack) {
            m_sent << Sent{item, kladde::Cache::moment()};
        }
    }
    // Another user.
    void clear() { m_sent.clear(); }

private:
    struct Sent {
        kladde::OutboxItem item;
        quint64 at;
    };

    struct About {
        QJsonObject about;
        State state;
    };

    QList<About> abouts(quint64 asked) const;

    const kladde::Outbox *m_outbox;
    QList<Sent> m_sent;
};
