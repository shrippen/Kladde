#pragma once

#include "api.h"
#include "outbox.h"

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>

#include <optional>

// What the queue keeps of an entry to show it:
//   {"kind": "Weight", "values": {"value": 72.4}, "at": "2001-03-05T06:30:00.000Z"}
struct Entered {
    kladde::EntryKind kind{};
    QHash<QString, double> values;
    QDateTime at;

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

    struct Value {
        kladde::MetricValue metric;
        QDateTime at;
        State state = State::Waits;
    };

    explicit Pending(const kladde::Outbox *outbox)
        : m_outbox(outbox)
    {
    }

    // Oldest first. Not what HealthLog refused, nor another account's.
    QList<Value> values() const;
    // In HealthLog, while the values on screen are older.
    void sent(const kladde::OutboxItem &item) { m_sent << item; }
    // Those on screen are new.
    void answered() { m_sent.clear(); }

private:
    const kladde::Outbox *m_outbox;
    QList<kladde::OutboxItem> m_sent;
};
