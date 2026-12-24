#pragma once

#include "accountunits.h"
#include "api.h"
#include "cache.h"
#include "pending.h"
#include "session.h"

#include <QObject>
#include <QStringList>
#include <QVariantList>

class Modules;

// The history of one metric over a range (Lastenheft LF-31), from
// GET /api/measurements/series (the mood: GET /api/mood/analytics), shaped for KanteLineChart: `series` holds one list of
// values per line (blood pressure: systolic and diastolic), `labels` the dates.
class History : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList kinds READ kinds NOTIFY kindsChanged)
    Q_PROPERTY(QString kind READ kind WRITE setKind NOTIFY kindChanged)
    Q_PROPERTY(int days READ days WRITE setDays NOTIFY kindChanged)
    // The days to choose from for the metric: 1 are the last 24 hours, the last is all there is.
    Q_PROPERTY(QList<int> ranges READ ranges NOTIFY kindChanged)
    Q_PROPERTY(QVariantList series READ series NOTIFY changed)
    Q_PROPERTY(QStringList labels READ labels NOTIFY changed)
    // Each point is the mean of a month: all there is, and that is long.
    Q_PROPERTY(bool monthly READ monthly NOTIFY changed)
    // The target range or limits HealthLog gives for the metric, for KanteLineChart
    // (thresholds): value, label, series (the line it is for).
    Q_PROPERTY(QVariantList limits READ limits NOTIFY changed)
    Q_PROPERTY(QString unit READ unit NOTIFY changed)
    Q_PROPERTY(double minValue READ minValue NOTIFY changed)
    Q_PROPERTY(QString mean READ mean NOTIFY changed)
    Q_PROPERTY(QString low READ low NOTIFY changed)
    Q_PROPERTY(QString high READ high NOTIFY changed)
    Q_PROPERTY(QString change READ change NOTIFY changed)
    Q_PROPERTY(int changeTrend READ changeTrend NOTIFY changed)
    Q_PROPERTY(int changeGood READ changeGood NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(QString asOf READ asOf NOTIFY changed)
    // Entries in the line that HealthLog's figures do not count yet.
    Q_PROPERTY(int waiting READ waiting NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    History(kladde::Session *session, kladde::Cache *cache, const Modules *modules, const AccountUnits *units, const kladde::Outbox *outbox, QObject *parent = nullptr);

    QStringList kinds() const;
    QString kind() const { return m_kind; }
    void setKind(const QString &kind);
    int days() const { return m_days; }
    void setDays(int days);
    QList<int> ranges() const;

    QVariantList series() const { return m_series; }
    QStringList labels() const { return m_labels; }
    bool monthly() const { return m_monthly; }
    QVariantList limits() const { return m_limits; }
    QString unit() const { return m_unit; }
    double minValue() const { return m_min; }
    QString mean() const { return m_mean; }
    QString low() const { return m_low; }
    QString high() const { return m_high; }
    QString change() const { return m_change; }
    int changeTrend() const { return m_changeTrend; }
    int changeGood() const { return m_changeGood; }
    int count() const { return m_count; }
    int waiting() const { return m_waiting; }
    bool loading() const { return m_loading; }
    // "As of …" while the values shown are those of an earlier answer; empty where error() says it.
    QString asOf() const;
    // Values of an earlier time stay, and it says of which.
    QString error() const;

    Q_INVOKABLE void reload();

Q_SIGNALS:
    void kindsChanged();
    void kindChanged();
    void changed();

private:
    void clear();
    void sent(const kladde::OutboxItem &item);
    void show();
    // HealthLog's points with what waits; and how many of them HealthLog does not count.
    struct Line {
        QList<kladde::SeriesPoint> points;
        int waiting = 0;
    };
    Line line() const;

    kladde::Cache *m_cache;
    const Modules *m_modules;
    const AccountUnits *m_units;
    QString m_kind = QStringLiteral("steps");
    int m_days = 30;
    int m_request = 0;
    quint64 m_asked = 0; // for what is shown
    bool m_kept = false; // of an earlier answer
    QDateTime m_loadedAt; // when the server sent what is shown; invalid: nothing of this range
    kladde::Series m_answer; // HealthLog's own
    Pending m_pending;
    QVariantList m_series;
    QStringList m_labels;
    bool m_monthly = false;
    QVariantList m_limits;
    QString m_unit;
    double m_min = 0;
    QString m_mean;
    QString m_low;
    QString m_high;
    QString m_change;
    int m_changeTrend = 0;
    int m_changeGood = 0;
    int m_count = 0;
    int m_waiting = 0;
    bool m_loading = false;
    QString m_error;
};
