#pragma once

#include "cache.h"
#include "medication.h"
#include "pending.h"

#include <QHash>
#include <QObject>
#include <QVariantList>

#include <functional>
#include <optional>

// What HealthLog has recorded of one medication, dose by dose, the newest first, to correct or
// remove (Lastenheft LF-51). Both go through the queue and show at once.
class Takes : public QObject
{
    Q_OBJECT
    // Its name with the amount, "Ramipril 5 mg".
    Q_PROPERTY(QString name READ name NOTIFY opened)
    Q_PROPERTY(QString medication READ medication NOTIFY opened)
    // id (empty: not to be changed now, something of it or a correction waits), when ("today 08:05"),
    // at (when taken, else when planned), planned ("today 08:00", empty: as needed), skipped,
    // amount (if another than usual), automatic (HealthLog recorded it by itself), waits.
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // HealthLog has yet to say to which dose a correction belongs: until then no other one can be changed.
    Q_PROPERTY(bool unsure READ unsure NOTIFY changed)
    // Older ones than these.
    Q_PROPERTY(bool more READ more NOTIFY changed)
public:
    Takes(kladde::Session *session, kladde::Cache *cache, kladde::Outbox *outbox, QObject *parent = nullptr);

    QString name() const { return m_name; }
    QString medication() const { return m_medication; }
    QVariantList rows() const;
    bool loading() const { return m_loading; }
    bool unsure() const;
    QString error() const;
    bool more() const { return m_total > m_limit && m_limit < MostRows; }

    Q_INVOKABLE void open(const QString &medication, const QString &name);
    // Sends what waits, and asks for the list again.
    Q_INVOKABLE void reload();
    Q_INVOKABLE void loadMore();
    // A dose can have been taken then: not after now.
    Q_INVOKABLE bool isPast(const QDateTime &at) const;
    // Whether it surely stays with its planned dose then.
    Q_INVOKABLE bool keepsDose(const QString &id, const QDateTime &at) const;
    // Taken at this time, also if it was skipped. Both false: nothing was done, it is not to be changed (any more).
    Q_INVOKABLE bool change(const QString &id, const QDateTime &at);
    Q_INVOKABLE bool remove(const QString &id);

    void setClock(const std::function<QDateTime()> &clock) { m_clock = clock; }

Q_SIGNALS:
    void opened();
    void changed();

private:
    static constexpr int PageSize = 50;
    // The most HealthLog gives in one answer.
    static constexpr int MostRows = 500;

    struct Row {
        kladde::Take take;
        bool waits = false;
        bool settled = true; // nothing of it is on its way
    };

    void clear();
    void fetch(int limit);
    void take(const kladde::Cache::Answer &answer, int limit);
    QList<Row> current() const;
    std::optional<kladde::Take> find(const QString &id) const;
    void queue(Entered::What what, const kladde::Take &before, const kladde::Intake &after, const kladde::OutboxCall &call);

    kladde::Session *m_session;
    kladde::Cache *m_cache;
    kladde::Outbox *m_outbox;
    Pending m_pending;
    std::function<QDateTime()> m_clock = [] { return QDateTime::currentDateTime(); };
    QString m_medication;
    QString m_name;
    QList<kladde::Take> m_takes;
    int m_limit = PageSize;
    int m_wanted = 0; // the limit asked for, while loading
    int m_total = 0;
    quint64 m_asked = 0;
    // When a correction was refused or taken back that HealthLog may have from an earlier try, by medication: its
    // list has to be asked for after that.
    QHash<QString, quint64> m_lost;
    QDateTime m_keptAt; // valid: what is shown is an earlier answer
    bool m_loading = false;
    int m_request = 0;
    QString m_error;
};
