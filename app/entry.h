#pragma once

#include "api.h"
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
    // The kinds offered: not those of a module that is off in HealthLog (LF-07).
    Q_PROPERTY(QList<kladde::EntryKind> kinds READ kinds NOTIFY kindsChanged)
    // What is not in HealthLog yet, oldest first: id, kind, value ("128/82"), at, state
    // (Entry::State), note (why it is still here), certain (surely not in HealthLog).
    Q_PROPERTY(QVariantList open READ open NOTIFY openChanged)
    // Of these: held up and going by itself; and those the user has to decide about.
    Q_PROPERTY(int waiting READ waiting NOTIFY openChanged)
    Q_PROPERTY(int refused READ refused NOTIFY openChanged)
    // What is wrong with the queue itself; empty when it is fine.
    Q_PROPERTY(QString warning READ warning NOTIFY openChanged)
public:
    enum State { Sending, Waiting, Refused, Foreign };
    Q_ENUM(State)

    Entry(kladde::Outbox *outbox, const Modules *modules, QObject *parent = nullptr);

    QList<kladde::EntryKind> kinds() const;
    QVariantList open() const;
    int waiting() const;
    int refused() const;
    QString warning() const;

    // The field names (value, systolic, diastolic, pulse) that are missing or out of range.
    Q_INVOKABLE QStringList invalidFields(kladde::EntryKind kind, const QVariantMap &values) const;
    // "20 – 350", for the field's hint.
    Q_INVOKABLE QString range(kladde::EntryKind kind, const QString &field) const;
    Q_INVOKABLE void save(kladde::EntryKind kind, const QVariantMap &values, const QDateTime &at, const QString &note);

    // Takes one back that is not in HealthLog yet.
    Q_INVOKABLE void discard(const QString &id);
    // Sends a refused one once more.
    Q_INVOKABLE void retry(const QString &id);

Q_SIGNALS:
    void kindsChanged();
    void openChanged();
    // Taken over: the form can be emptied.
    void saved();

private:
    int count(QList<State> states) const;

    kladde::Outbox *m_outbox;
    const Modules *m_modules;
};
