#pragma once

#include "cache.h"
#include "pending.h"
#include "sideeffect.h"

#include <QObject>
#include <QVariantList>

#include <functional>

// The side effects noted for one medication (Lastenheft LF-56). What the user notes or deletes
// goes through the queue and shows at once.
class SideEffects : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString medication READ medication NOTIFY opened)
    // The latest first: id (empty: not in HealthLog yet), symptom and severity in words, when,
    // note, waits.
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    // Those to choose from: value (kladde::Symptom), text.
    Q_PROPERTY(QVariantList symptoms READ symptoms CONSTANT)
    // The words for 1 to 5; [0] stands for none.
    Q_PROPERTY(QStringList severities READ severities CONSTANT)
    Q_PROPERTY(int atOnce READ atOnce CONSTANT)
    Q_PROPERTY(int longestNote READ longestNote CONSTANT)
    // As many as HealthLog gives at once (atOnce): there may be older ones.
    Q_PROPERTY(bool full READ full NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    SideEffects(kladde::Session *session, kladde::Cache *cache, kladde::Outbox *outbox, QObject *parent = nullptr);

    QString medication() const { return m_medication; }
    QVariantList rows() const;
    static QVariantList symptoms();
    static QStringList severities();
    static int longestNote() { return kladde::LongestEffectNote; }
    bool full() const { return m_effects.size() >= AtOnce; }
    static int atOnce() { return AtOnce; }
    bool loading() const { return m_loading; }
    QString error() const;

    Q_INVOKABLE void open(const QString &medication, const QString &name);
    // Why it cannot be noted; empty: it can. `severity`: 0 for none chosen.
    Q_INVOKABLE QString fault(kladde::Symptom symptom, int severity, const QDateTime &at, const QString &note) const;
    // Both false: nothing was done.
    Q_INVOKABLE bool add(kladde::Symptom symptom, int severity, const QDateTime &at, const QString &note);
    Q_INVOKABLE bool remove(const QString &id);

    void setClock(const std::function<QDateTime()> &clock) { m_clock = clock; }

Q_SIGNALS:
    void opened();
    void changed();

private:
    static constexpr int AtOnce = 200;

    void clear();
    void fetch();
    void take(const kladde::Cache::Answer &answer);
    QList<kladde::SideEffect> current() const;
    void queue(const kladde::SideEffectChange &change);

    kladde::Cache *m_cache;
    kladde::Outbox *m_outbox;
    Pending m_pending;
    std::function<QDateTime()> m_clock = [] { return QDateTime::currentDateTime(); };
    QString m_medication;
    QString m_name;
    QList<kladde::SideEffect> m_effects;
    quint64 m_asked = 0;
    QDateTime m_keptAt; // valid: what is shown is an earlier answer
    bool m_loading = false;
    int m_request = 0;
    QString m_error;
};
