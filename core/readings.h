#pragma once

#include "api.h"
#include "outbox.h"

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace kladde {

// One entry as HealthLog has it (Lastenheft LF-60). A blood pressure is up to three rows there:
// systolic, diastolic and the pulse the cuff took, of one source at one moment.
struct Reading {
    EntryKind kind{};
    QHash<QString, QString> ids; // field -> HealthLog's id of its row
    QHash<QString, double> values; // as typed: sleep in hours
    QDateTime at;
    QString note;
    QString source; // "MANUAL"

    // The row that stands for all of them.
    QString id() const;
    // A connected service's number is its own: HealthLog takes another time or note, no value.
    bool valueIsOurs() const;
};

// Whether HealthLog lists single entries of the kind; of sleep it only gives whole nights.
bool isListed(EntryKind kind);

// GET /api/measurements or /api/mood-entries, the newest first. `field` as in storedFields.
struct ListQuery {
    int limit = 0;
    int offset = 0;
    QDateTime from; // with `to`; invalid: from the start
    QDateTime to;
};
QString listPath(EntryKind kind, const QString &field, const ListQuery &query);

// The rows of such an answer ("measurements" or "entries").
QJsonArray listRows(EntryKind kind, const QJsonObject &data);
int listTotal(const QJsonObject &data);

// field -> its rows; a blood pressure without its other half is left out.
QList<Reading> parseReadings(EntryKind kind, const QHash<QString, QJsonArray> &rows);

// What it takes to turn one into the other; empty when nothing differs.
QList<OutboxCall> changeCalls(const Reading &before, const Reading &after);
// HealthLog deletes the other rows of a blood pressure with its systolic one. It brings back
// only those deleted at the same moment, and a deletion sent twice moves one of them: all are named.
QList<OutboxCall> removeCalls(const Reading &reading);
QList<OutboxCall> restoreCalls(const Reading &reading);

} // namespace kladde
