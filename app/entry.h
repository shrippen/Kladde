#pragma once

#include "api.h"
#include "session.h"

#include <QDateTime>
#include <QObject>
#include <QVariantMap>

class Modules;

// A manual entry (Lastenheft LF-33): weight, blood pressure (with pulse), pulse,
// body fat or mood, checked against plausible ranges before anything is sent.
//
// One POST per entry: blood pressure goes as one array (systolic, diastolic, pulse), so it
// is saved whole or not at all. Its Idempotency-Key is kept until the entry is saved: "save"
// again after a lost answer is a replay, nothing doubles.
class Entry : public QObject
{
    Q_OBJECT
    // What can be logged: every kind whose module is on.
    Q_PROPERTY(QList<kladde::EntryKind> kinds READ kinds NOTIFY kindsChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    Entry(kladde::Session *session, const Modules *modules, QObject *parent = nullptr);

    QList<kladde::EntryKind> kinds() const;
    bool busy() const { return m_busy; }
    QString error() const { return m_error; }

    // The field names (value, systolic, diastolic, pulse) that are missing or out of range.
    Q_INVOKABLE QStringList invalidFields(kladde::EntryKind kind, const QVariantMap &values) const;
    // "20 – 350", for the field's hint.
    Q_INVOKABLE QString range(kladde::EntryKind kind, const QString &field) const;
    Q_INVOKABLE void save(kladde::EntryKind kind, const QVariantMap &values, const QDateTime &at, const QString &note);
    // A new entry: forget the keys of the last one.
    Q_INVOKABLE void reset();

Q_SIGNALS:
    void kindsChanged();
    void changed();
    void saved();

private:
    void send();

    kladde::Session *m_session;
    const Modules *m_modules;
    bool m_busy = false;
    QString m_error;
    QByteArray m_signature; // what the keys belong to
    QString m_path;
    QJsonValue m_body;
    QByteArray m_key;
};
