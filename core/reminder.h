#pragma once

#include "api.h"
#include "outbox.h"

#include <QDate>
#include <QDateTime>
#include <QJsonArray>
#include <QList>
#include <QString>

#include <optional>

namespace kladde {

// A measurement or check-up HealthLog reminds of ("weigh in every 7 days", "dentist"; Lastenheft
// LF-40). When it is due HealthLog works out, Kladde computes none.
struct Reminder {
    QString id;
    QString label;
    QString type; // "WEIGHT": a value of it does it; empty: only the user says so
    QDateTime dueAt;
    QDateTime doneAt; // the last time; invalid: never

    // What can be entered for it in Kladde.
    std::optional<EntryKind> kind() const;
    // Done only by answering its questions, in HealthLog.
    bool isQuestionnaire() const;
};

// GET /api/measurement-reminders: the most urgent first. Those switched off or without a next
// time are left out.
QString remindersPath();
QList<Reminder> parseReminders(const QJsonArray &data);

// What the user says of one that is due.
struct ReminderChange {
    enum class What { Done, Skipped, Later };

    QString reminder; // its id
    What what = What::Done;
    QDate until; // Later: it is due again on this day
};

OutboxCall reminderCall(const ReminderChange &change);

} // namespace kladde
