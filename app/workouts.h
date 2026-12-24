#pragma once

#include "cache.h"
#include "workout.h"

#include <QObject>
#include <QStringList>
#include <QVariantList>

#include <functional>
#include <optional>

class AccountUnits;
class Modules;

// The trainings HealthLog has, the newest first, and one of them with its pulse (Lastenheft LF-43).
class Workouts : public QObject
{
    Q_OBJECT
    // HealthLog's module is on.
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    // id, sport ("running"), when ("today 08:05"), about ("45 min · 7.5 km · 420 kcal").
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    // Older ones than these.
    Q_PROPERTY(bool more READ more NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

    // The one opened: id (empty: none), sport, when.
    Q_PROPERTY(QVariantMap chosen READ chosen NOTIFY chosenChanged)
    // Its figures, those HealthLog has: label, value.
    Q_PROPERTY(QVariantList figures READ figures NOTIFY chosenChanged)
    // Its mean pulse in even steps, for KanteLineChart, and the time since the start of each.
    Q_PROPERTY(QVariantList pulse READ pulse NOTIFY chosenChanged)
    // Not measured throughout.
    Q_PROPERTY(bool pulseGaps READ pulseGaps NOTIFY chosenChanged)
    Q_PROPERTY(double pulseFloor READ pulseFloor NOTIFY chosenChanged)
    Q_PROPERTY(QStringList times READ times NOTIFY chosenChanged)
    // zone (1 to 5), range ("118 – 137 bpm"), time.
    Q_PROPERTY(QVariantList zones READ zones NOTIFY chosenChanged)
    Q_PROPERTY(bool chosenLoading READ chosenLoading NOTIFY chosenChanged)
    Q_PROPERTY(QString chosenError READ chosenError NOTIFY chosenChanged)
public:
    Workouts(kladde::Session *session, kladde::Cache *cache, const Modules *modules, const AccountUnits *units, QObject *parent = nullptr);

    bool available() const;
    QVariantList rows() const;
    bool more() const { return m_total > m_next; }
    bool loading() const { return m_loading; }
    QString error() const;

    QVariantMap chosen() const;
    QVariantList figures() const;
    QVariantList pulse() const;
    bool pulseGaps() const { return m_chosen && m_chosen->pulseGaps; }
    double pulseFloor() const;
    QStringList times() const;
    QVariantList zones() const;
    bool chosenLoading() const { return m_chosenLoading; }
    QString chosenError() const { return m_chosenError; }

    Q_INVOKABLE void reload();
    Q_INVOKABLE void loadMore();
    Q_INVOKABLE void choose(const QString &id);
    // Opens this one.
    void show(const kladde::Workout &workout);
    // As one of `rows`.
    QVariantMap row(const kladde::Workout &workout) const;
    Q_INVOKABLE void close();

    void setClock(const std::function<QDateTime()> &clock) { m_clock = clock; }

Q_SIGNALS:
    void availableChanged();
    void changed();
    void chosenChanged();

private:
    void clear();
    void takeFirst(const kladde::Cache::Answer &answer);
    void takeMore(const kladde::ApiReply &reply);
    void takeChosen(const kladde::ApiReply &reply);
    QString distance(double metres) const;
    QString climb(double metres) const;

    kladde::Session *m_session;
    kladde::Cache *m_cache;
    const Modules *m_modules;
    const AccountUnits *m_units;
    std::function<QDateTime()> m_clock = [] { return QDateTime::currentDateTime(); };
    QList<kladde::Workout> m_all;
    int m_next = 0; // how many HealthLog has been asked for
    int m_total = 0;
    QDateTime m_keptAt; // valid: what is shown is an earlier answer
    bool m_loading = false;
    QString m_error;
    int m_request = 0; // the newest; an answer to an older one is dropped

    std::optional<kladde::WorkoutDetail> m_chosen; // as in the list until its own answer comes
    bool m_chosenLoading = false;
    QString m_chosenError;
    int m_chosenRequest = 0;
};
