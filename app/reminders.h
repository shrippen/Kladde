#pragma once

#include "cache.h"
#include "pending.h"
#include "reminder.h"

#include <QObject>
#include <QTimer>
#include <QVariantList>

#include <functional>

class Modules;

// The measurements and check-ups that are due (Lastenheft LF-40). What the user says of one goes
// through the queue and counts at once; a value entered for it does it too.
class Reminders : public QObject
{
    Q_OBJECT
    // The most urgent first: id, label, when ("yesterday 08:00"), kind (EntryKind; -1: nothing to enter).
    Q_PROPERTY(QVariantList due READ due NOTIFY changed)
    // Else nothing in `due` may not mean nothing is due.
    Q_PROPERTY(bool known READ known NOTIFY changed)
    // How old it is when HealthLog could not be asked just now, e.g. "yesterday 08:00"; else empty.
    Q_PROPERTY(QString asOf READ asOf NOTIFY changed)
public:
    Reminders(kladde::Session *session, kladde::Cache *cache, const Modules *modules, kladde::Outbox *outbox, QObject *parent = nullptr);

    QVariantList due() const;
    bool known() const { return !m_failed || m_loadedAt.isValid(); }
    QString asOf() const;
    // The last question got no answer.
    bool failed() const { return m_failed; }

    Q_INVOKABLE void reload();
    Q_INVOKABLE void done(const QString &id) { say({id, kladde::ReminderChange::What::Done, {}}); }
    Q_INVOKABLE void skip(const QString &id) { say({id, kladde::ReminderChange::What::Skipped, {}}); }
    // Due again in so many days, from today.
    Q_INVOKABLE void later(const QString &id, int days);

    void setClock(const std::function<QDateTime()> &clock) { m_clock = clock; }

Q_SIGNALS:
    void changed();

private:
    void clear();
    void take(const kladde::Cache::Answer &answer);
    void say(const kladde::ReminderChange &change);
    // The clock alone makes one due.
    void tick();
    QList<kladde::Reminder> current() const;

    kladde::Cache *m_cache;
    const Modules *m_modules;
    kladde::Outbox *m_outbox;
    Pending m_pending;
    std::function<QDateTime()> m_clock = [] { return QDateTime::currentDateTime(); };
    QList<kladde::Reminder> m_all;
    quint64 m_asked = 0; // which moment they know (Cache::moment)
    // The same for values, which HealthLog matches some seconds after they came: an answer asked
    // for sooner may not know the last one.
    quint64 m_matched = 0;
    QDateTime m_valueSent; // the last one
    QDateTime m_loadedAt; // when HealthLog said so; invalid: never
    bool m_failed = false;
    int m_request = 0; // the newest; an answer to an older one is dropped
    QTimer m_minute;
    QVariantList m_lastTick;
};
