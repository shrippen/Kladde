#pragma once

#include "cache.h"
#include "pack.h"
#include "pending.h"

#include <QObject>
#include <QVariantList>

#include <functional>

// The supply of one medication, pack by pack (Lastenheft LF-55). What the user adds, counts anew
// or deletes goes through the queue and shows at once; a dose is taken off by HealthLog.
class Packs : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString medication READ medication NOTIFY opened)
    // id (empty: not in HealthLog yet), kind, state, left and size ("19", empty: unknown), until
    // (the day it expires, empty: unknown), over (that day has come), waits.
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    // The units left in all of them, "49"; empty: unknown.
    Q_PROPERTY(QString left READ left NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    Packs(kladde::Session *session, kladde::Cache *cache, kladde::Outbox *outbox, QObject *parent = nullptr);

    QString medication() const { return m_medication; }
    QVariantList rows() const;
    QString left() const;
    bool loading() const { return m_loading; }
    QString error() const;

    Q_INVOKABLE void open(const QString &medication, const QString &name);
    // Why a new pack of so many, as typed, cannot be; empty: it can.
    Q_INVOKABLE QString addFault(const QString &units) const;
    // `until`: a date or null. Both false: nothing was done.
    Q_INVOKABLE bool add(kladde::PackKind kind, const QString &units, const QVariant &until);
    // The same for so many left in this one.
    Q_INVOKABLE QString countFault(const QString &id, const QString &units) const;
    Q_INVOKABLE bool count(const QString &id, const QString &units);
    Q_INVOKABLE bool remove(const QString &id);

    void setClock(const std::function<QDateTime()> &clock) { m_clock = clock; }

Q_SIGNALS:
    void opened();
    void changed();

private:
    void clear();
    void fetch();
    void take(const kladde::Cache::Answer &answer);
    QList<kladde::Pack> current() const;
    std::optional<kladde::Pack> find(const QString &id) const;
    QString faultOf(const kladde::PackChange &change, const std::optional<double> &size) const;
    void queue(const kladde::PackChange &change);

    kladde::Cache *m_cache;
    kladde::Outbox *m_outbox;
    Pending m_pending;
    std::function<QDateTime()> m_clock = [] { return QDateTime::currentDateTime(); };
    QString m_medication;
    QString m_name;
    QList<kladde::Pack> m_packs;
    bool m_known = false; // an answer is there
    quint64 m_asked = 0;
    QDateTime m_keptAt; // valid: what is shown is an earlier answer
    bool m_loading = false;
    int m_request = 0;
    QString m_error;
};
