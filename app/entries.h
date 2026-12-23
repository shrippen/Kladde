#pragma once

#include "accountunits.h"
#include "cache.h"
#include "pending.h"
#include "readings.h"

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

#include <optional>

// What HealthLog has of one kind, entry by entry, the newest first, to look at, change and
// delete (Lastenheft LF-60). Changes and deletions go through the queue and show at once.
//
//   first page: kept answer, then HealthLog's ─┐
//   the queue: changed, deleted, new ──────────┴─► rows
class Entries : public QObject
{
    Q_OBJECT
    Q_PROPERTY(kladde::EntryKind kind READ kind NOTIFY kindChanged)
    // id (empty: not in HealthLog yet), text ("128/82"), at, note, source, waits,
    // fields (field -> text for the form), ours (its value may be changed),
    // timeStays (its time may not).
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // Older ones than these.
    Q_PROPERTY(bool more READ more NOTIFY changed)
    // The last one deleted here, as text; empty: nothing to bring back.
    Q_PROPERTY(QString deleted READ deleted NOTIFY changed)
public:
    Entries(kladde::Session *session, kladde::Cache *cache, const AccountUnits *units, kladde::Outbox *outbox, QObject *parent = nullptr);

    kladde::EntryKind kind() const { return m_kind; }
    QVariantList rows() const;
    bool loading() const { return m_loading; }
    QString error() const;
    bool more() const { return m_loaded < m_total; }
    QString deleted() const;

    // A metric of the history has single entries here.
    Q_INVOKABLE bool lists(const QString &metric) const;
    Q_INVOKABLE kladde::EntryKind kindOf(const QString &metric) const;

    Q_INVOKABLE void open(kladde::EntryKind kind);
    Q_INVOKABLE void reload();
    Q_INVOKABLE void loadMore();
    // Both false: it is no longer among the rows; the page says so.
    Q_INVOKABLE bool change(const QString &id, const QVariantMap &values, const QDateTime &at, const QString &note);
    // The fields of an entry changed to `values` that are out of range or missing.
    Q_INVOKABLE QStringList invalidFields(const QString &id, const QVariantMap &values) const;
    Q_INVOKABLE bool remove(const QString &id);
    Q_INVOKABLE void restore();

Q_SIGNALS:
    void kindChanged();
    void changed();

private:
    static constexpr int PageSize = 50;
    // The most HealthLog gives of every kind in one answer.
    static constexpr int MostRows = 500;

    // The answers a page is made of: a blood pressure takes three or more.
    struct Page {
        int offset = 0;
        QHash<QString, QJsonArray> rows; // field -> rows
        int total = 0;
        quint64 asked = 0;
        QDateTime keptAt;
        QList<kladde::RestQuery> rest; // still to ask
        QJsonArray part; // of the first of them
    };
    struct Row {
        kladde::Reading reading;
        bool waits = false;
    };

    void clear();
    void fetch(int offset, int limit = PageSize);
    void take(Page page, const kladde::Cache::Answer &answer);
    void askRest(const Page &page);
    void takeRest(Page page, const kladde::ApiReply &reply);
    void finish(const Page &page);
    void fail(const kladde::ApiReply &reply);
    void sent(const kladde::OutboxItem &item);
    QList<Row> current() const;
    std::optional<kladde::Reading> find(const QString &id) const;
    // The fields of the form as HealthLog keeps them.
    QHash<QString, double> typedValues(const kladde::Reading &before, const QVariantMap &values) const;
    void queue(Entered::What what, const kladde::Reading &reading, const QDateTime &was, const QList<kladde::OutboxCall> &calls);

    kladde::Session *m_session;
    kladde::Cache *m_cache;
    const AccountUnits *m_units;
    kladde::Outbox *m_outbox;
    Pending m_pending;
    kladde::EntryKind m_kind = kladde::EntryKind::Weight;
    QList<kladde::Reading> m_readings;
    int m_loaded = 0; // rows asked for so far
    int m_total = 0;
    quint64 m_asked = 0; // for the first page
    QDateTime m_keptAt; // valid: what is shown is an earlier answer
    bool m_isOpen = false;
    bool m_loading = false;
    int m_request = 0;
    QString m_error;
    std::optional<kladde::Reading> m_deleted;
};
