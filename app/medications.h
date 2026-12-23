#pragma once

#include "cache.h"
#include "medication.h"
#include "session.h"

#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantList>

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
class Medications : public QObject
{
    Q_OBJECT
    // Today's doses by time: time ("08:00"), day ("yesterday 21:00", empty for today), name,
    // amount, state (kladde::DoseState), taken ("today 08:05"), late.
    Q_PROPERTY(QVariantList today READ today NOTIFY changed)
    // The medications with a dose for today or before that `today` does not have (kladde::isOutside).
    Q_PROPERTY(QStringList outside READ outside NOTIFY changed)
    // name, amount, active, asNeeded, next, last, week, month (percent, -1: none),
    // days, doses (left, -1: not counted), low.
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
    // Whether `today` is all of HealthLog's plan for today: an old answer ends some days ahead, a failed one says nothing.
    Q_PROPERTY(bool known READ known NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // HealthLog's module is on.
    Q_PROPERTY(bool available READ available NOTIFY changed)
public:
    Medications(kladde::Session *session, kladde::Cache *cache, const Modules *modules, QObject *parent = nullptr);

    QVariantList today() const;
    QStringList outside() const;
    QVariantList list() const;
    bool loading() const { return m_open > 0; }
    QString error() const;
    bool available() const;
    bool known() const;

    Q_INVOKABLE void reload();

    void setClock(const std::function<QDateTime()> &clock) { m_clock = clock; }

Q_SIGNALS:
    void changed();

private:
    using Take = std::function<void(const QJsonValue &)>;
    void ask(const QString &path, const Take &take);
    // Those of the daily plan that ask to be taken.
    QList<kladde::Dose> doses() const;
    const kladde::Medication *find(const QString &id) const;

    kladde::Cache *m_cache;
    const Modules *m_modules;
    std::function<QDateTime()> m_clock = [] { return QDateTime::currentDateTime(); };
    QList<kladde::Medication> m_list;
    kladde::DosePlan m_plan;
    QHash<QString, kladde::Adherence> m_adherence;
    QDateTime m_loadedAt; // of the oldest answer shown
    QString m_error;
    int m_open = 0; // calls under way
    int m_request = 0; // the newest round; an answer to an older one is dropped
    QTimer m_minute;
};
