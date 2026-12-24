#include "reminder.h"

#include <QJsonObject>
#include <QTest>

using namespace kladde;
using What = ReminderChange::What;

class TestReminder : public QObject
{
    Q_OBJECT

    static QJsonObject one(const QJsonValue &type, const QJsonValue &due, bool enabled = true)
    {
        return {{QStringLiteral("id"), QStringLiteral("r1")}, {QStringLiteral("label"), QStringLiteral("kladde-test-label")}, {QStringLiteral("measurementType"), type},
                {QStringLiteral("nextDueAt"), due}, {QStringLiteral("lastSatisfiedAt"), QJsonValue()}, {QStringLiteral("enabled"), enabled}};
    }

private Q_SLOTS:
    void theListIsRead()
    {
        const QString due = QStringLiteral("2001-03-05T08:00:00.000Z");
        const QList<Reminder> all = parseReminders({one(QStringLiteral("BLOOD_PRESSURE_SYS"), due), one(QJsonValue(), due), one(QStringLiteral("PHQ9_SCORE"), due),
                                                    one(QStringLiteral("PULSE"), due), one(QStringLiteral("WEIGHT"), due, false), one(QStringLiteral("WEIGHT"), QJsonValue())});
        QCOMPARE(all.size(), 4); // not the one switched off, nor the one with no next time
        QCOMPARE(all[0].label, QStringLiteral("kladde-test-label"));
        QCOMPARE(all[0].dueAt, QDateTime(QDate(2001, 3, 5), QTime(8, 0), QTimeZone::UTC));
        QVERIFY(!all[0].doneAt.isValid());
        QCOMPARE(all[0].kind(), EntryKind::BloodPressure);
        QVERIFY(!all[1].kind());
        QVERIFY(!all[1].isQuestionnaire());
        QVERIFY(all[2].isQuestionnaire());
        QCOMPARE(all[3].kind(), EntryKind::Pulse);
    }

    void theCalls()
    {
        const OutboxCall done = reminderCall({QStringLiteral("r1"), What::Done, {}});
        QCOMPARE(done.path, QStringLiteral("/api/measurement-reminders/r1/complete"));
        QCOMPARE(done.known, OutboxCall::Known::HalfADay);
        QCOMPARE(reminderCall({QStringLiteral("r1"), What::Skipped, {}}).path, QStringLiteral("/api/measurement-reminders/r1/skip"));
        const OutboxCall later = reminderCall({QStringLiteral("r1"), What::Later, QDate(2001, 3, 6)});
        QCOMPARE(later.path, QStringLiteral("/api/measurement-reminders/r1/snooze"));
        QCOMPARE(later.body.toObject(), QJsonObject({{QStringLiteral("until"), QStringLiteral("2001-03-06")}}));
    }
};

QTEST_GUILESS_MAIN(TestReminder)
#include "test_reminder.moc"
