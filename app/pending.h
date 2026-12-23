#pragma once

#include "api.h"
#include "cache.h"
#include "outbox.h"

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
    static Entered fromJson(const QJsonObject &about);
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

    explicit Pending(const kladde::Outbox *outbox)
        : m_outbox(outbox)
    {
    }

    // What an answer asked for at the moment `asked` (Cache) cannot know, in the order it was
    // done. Not what HealthLog refused, nor another account's.
    QList<Item> items(quint64 asked) const;
    // The values of these, new or changed, oldest first.
    QList<Value> values(quint64 asked) const;
    void sent(const kladde::OutboxItem &item) { m_sent << Sent{item, kladde::Cache::moment()}; }
    // Another user.
    void clear() { m_sent.clear(); }

private:
    struct Sent {
        kladde::OutboxItem item;
        quint64 at;
    };

    const kladde::Outbox *m_outbox;
    QList<Sent> m_sent;
};
