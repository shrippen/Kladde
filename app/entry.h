#pragma once

#include "accountunits.h"
#include "api.h"
#include "cache.h"
#include "outbox.h"

#include <QDateTime>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>

class Modules;

// A manual entry (Lastenheft LF-30, LF-33): weight, blood pressure (with pulse), pulse,
// body fat or mood, checked against plausible ranges before anything is sent.
//
// It counts at once: save() hands it to the queue (kladde::Outbox, LF-25), which sends it
// when the server answers. One POST per entry: blood pressure goes as one array (systolic,
// diastolic, pulse), so it is saved whole or not at all.
class Entry : public QObject
{
    Q_OBJECT
    // The kinds offered, last used first: not those of a module that is off in HealthLog (LF-07).
    Q_PROPERTY(QList<kladde::EntryKind> kinds READ kinds NOTIFY kindsChanged)
    // The unit each kind is typed and shown in, by its number: that of the account ("lb").
    Q_PROPERTY(QVariantMap units READ units NOTIFY unitsChanged)
    // What is not in HealthLog yet, oldest first: id, kind, value ("128/82"), at, state
    // (Entry::State), what (Entry::What), note (why it is still here), certain (surely not in HealthLog).
    // A dose has its name in `dose` ("Ramipril 5 mg") and `skipped`, instead of kind and value.
    Q_PROPERTY(QVariantList open READ open NOTIFY openChanged)
    // Of these: held up and going by itself; and those the user has to decide about.
    Q_PROPERTY(int waiting READ waiting NOTIFY openChanged)
    Q_PROPERTY(int refused READ refused NOTIFY openChanged)
    // Never sent: of another account or an earlier sign-in, the user decides.
    Q_PROPERTY(int undecided READ undecided NOTIFY openChanged)
    // What is wrong with the queue itself; empty when it is fine. A loss stays until the queue
    // can be read again or the user deletes it.
    Q_PROPERTY(QString warning READ warning NOTIFY openChanged)
    Q_PROPERTY(bool lost READ lost NOTIFY openChanged)
    // Entries lie here that cannot be read right now; signing out would delete them.
    Q_PROPERTY(bool locked READ locked NOTIFY openChanged)
public:
    enum State { Sending, Waiting, Refused, Foreign, Unassigned, Unsure, Old };
    Q_ENUM(State)
    // Done with an entry; as Entered::What.
    enum What { New, Change, Deletion, Restoration };
    Q_ENUM(What)

    Entry(kladde::Outbox *outbox, const Modules *modules, const AccountUnits *units, kladde::Cache *cache, QObject *parent = nullptr);

    QList<kladde::EntryKind> kinds() const;
    QVariantMap units() const;
    QVariantList open() const;
    int waiting() const;
    int refused() const;
    int undecided() const;
    QString warning() const;
    bool lost() const { return m_outbox->lost(); }
    bool locked() const { return m_outbox->locked(); }

    // The names of the fields to type: value, or systolic, diastolic and pulse. A mood has none.
    Q_INVOKABLE QStringList typedFields(kladde::EntryKind kind) const;
    // The field names (value, systolic, diastolic, pulse) that are missing or out of range.
    Q_INVOKABLE QStringList invalidFields(kladde::EntryKind kind, const QVariantMap &values) const;
    Q_INVOKABLE QString metric(kladde::EntryKind kind) const { return kladde::metricOf(kind); }
    // "20 – 350", for the field's hint.
    Q_INVOKABLE QString range(kladde::EntryKind kind, const QString &field) const;
    Q_INVOKABLE void save(kladde::EntryKind kind, const QVariantMap &values, const QDateTime &at, const QString &note);

    // Typed texts as numbers, with either decimal mark; what is none is left out.
    static QHash<QString, double> numbers(const QVariantMap &values);

    // Takes one back that is not in HealthLog yet.
    Q_INVOKABLE void discard(const QString &id);
    // Sends a refused one once more, an unassigned one to the account signed in.
    Q_INVOKABLE void retry(const QString &id);
    Q_INVOKABLE void discardLost() { m_outbox->discardLost(); }

Q_SIGNALS:
    void kindsChanged();
    void openChanged();
    void unitsChanged();
    // Taken over: the form can be emptied.
    void saved();

private:
    int count(QList<State> states) const;
    // What was typed, as HealthLog keeps it.
    QHash<QString, double> stored(kladde::EntryKind kind, const QVariantMap &values) const;
    // Smaller: used later. All never used share the last place.
    qsizetype rank(kladde::EntryKind kind) const;
    void recall();
    void remember(kladde::EntryKind kind);

    kladde::Outbox *m_outbox;
    const Modules *m_modules;
    const AccountUnits *m_units;
    // What someone logs is about their health: sealed, gone with the sign-in.
    kladde::Cache *m_cache;
    QStringList m_recent; // names of kinds, the last used first
};
