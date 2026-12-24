#include "reminder.h"

#include <QJsonObject>

#include <algorithm>

namespace kladde {

namespace {

QDateTime moment(const QJsonValue &v)
{
    return QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
}

} // namespace

std::optional<EntryKind> Reminder::kind() const
{
    const QList<EntryKind> all = entryKinds();
    const auto it = std::find_if(all.begin(), all.end(), [this](EntryKind k) { return !type.isEmpty() && storedFields(k).value(0).type == type; });
    return it == all.end() ? std::nullopt : std::optional(*it);
}

bool Reminder::isQuestionnaire() const
{
    return type.endsWith(QLatin1String("_SCORE"));
}

QString remindersPath()
{
    return QStringLiteral("/api/measurement-reminders");
}

QList<Reminder> parseReminders(const QJsonArray &data)
{
    QList<Reminder> out;
    for (const QJsonValue &r : data) {
        const QDateTime dueAt = moment(r[QLatin1String("nextDueAt")]);
        if (!dueAt.isValid() || !r[QLatin1String("enabled")].toBool()) {
            continue;
        }
        out << Reminder{r[QLatin1String("id")].toString(), r[QLatin1String("label")].toString(), r[QLatin1String("measurementType")].toString(), dueAt,
                        moment(r[QLatin1String("lastSatisfiedAt")])};
    }
    return out;
}

OutboxCall reminderCall(const ReminderChange &change)
{
    // HealthLog dates it to its arrival and takes it twice: "done" said in the evening and sent
    // the next morning would do the next one too.
    const QString path = remindersPath() + QLatin1Char('/') + change.reminder;
    switch (change.what) {
    case ReminderChange::What::Done:
        return {OutboxCall::Verb::Post, path + QStringLiteral("/complete"), {}, OutboxCall::Known::Shortly};
    case ReminderChange::What::Skipped:
        return {OutboxCall::Verb::Post, path + QStringLiteral("/skip"), {}, OutboxCall::Known::Shortly};
    case ReminderChange::What::Later:
        break;
    }
    return {OutboxCall::Verb::Post, path + QStringLiteral("/snooze"), QJsonObject{{QStringLiteral("until"), change.until.toString(Qt::ISODate)}}, OutboxCall::Known::Shortly};
}

} // namespace kladde
