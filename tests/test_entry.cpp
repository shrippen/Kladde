#include "api.h"
#include "entry.h"
#include "modules.h"
#include "secretstore.h"

#include <QCoreApplication>
#include <QSignalSpy>
#include <QTest>

namespace {

QVariantMap value(const char *text)
{
    return {{QStringLiteral("value"), QString::fromLatin1(text)}};
}

} // namespace

// EntryKind must mean the same kind in the core (validation and ranges come from there).
class TestEntry : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void invalidByKind()
    {
        kladde::MemorySecretStore secrets;
        kladde::Session session(&secrets);
        Modules modules(&session);
        kladde::Outbox outbox(&session, &secrets, {});
        Entry entry(&outbox, &modules);
        const QStringList bad{QStringLiteral("value")};

        // 100 fits weight and pulse, 3 fits body fat and mood (see kladde::entryFields).
        QCOMPARE(entry.invalidFields(kladde::EntryKind::Weight, value("100")), QStringList());
        QCOMPARE(entry.invalidFields(kladde::EntryKind::Weight, value("3")), bad);
        QCOMPARE(entry.invalidFields(kladde::EntryKind::Pulse, value("100")), QStringList());
        QCOMPARE(entry.invalidFields(kladde::EntryKind::Pulse, value("3")), bad);
        QCOMPARE(entry.invalidFields(kladde::EntryKind::BodyFat, value("3")), QStringList());
        QCOMPARE(entry.invalidFields(kladde::EntryKind::BodyFat, value("100")), bad);
        QCOMPARE(entry.invalidFields(kladde::EntryKind::Mood, value("3")), QStringList());
        QCOMPARE(entry.invalidFields(kladde::EntryKind::Mood, value("100")), bad);
        QCOMPARE(entry.invalidFields(kladde::EntryKind::BloodPressure, {}),
                 (QStringList{QStringLiteral("systolic"), QStringLiteral("diastolic")}));
    }

    void aSavedEntryIsListedUntilItArrived()
    {
        kladde::MemorySecretStore secrets;
        kladde::Session session(&secrets);
        Modules modules(&session);
        kladde::Outbox outbox(&session, &secrets, {});
        Entry entry(&outbox, &modules);
        QSignalSpy saved(&entry, &Entry::saved);

        // Out of range: not taken over.
        entry.save(kladde::EntryKind::Weight, value("3"), QDateTime::currentDateTime(), {});
        QCOMPARE(saved.size(), 0);

        const QDateTime at(QDate(2001, 3, 4), QTime(7, 30));
        entry.save(kladde::EntryKind::BloodPressure,
                   {{QStringLiteral("systolic"), QStringLiteral("128")}, {QStringLiteral("diastolic"), QStringLiteral("82")}}, at, {});
        QCOMPARE(saved.size(), 1);
        QCOMPARE(entry.open().size(), 1);
        const QVariantMap item = entry.open().constFirst().toMap();
        QCOMPARE(item.value(QStringLiteral("kind")).toInt(), int(kladde::EntryKind::BloodPressure));
        QCOMPARE(item.value(QStringLiteral("value")).toString(), QStringLiteral("128/82"));
        QCOMPARE(item.value(QStringLiteral("at")).toDateTime(), at);
        QCOMPARE(item.value(QStringLiteral("state")).toInt(), int(Entry::Waiting));
        QVERIFY(item.value(QStringLiteral("certain")).toBool());
        QCOMPARE(entry.waiting(), 1);
        QCOMPARE(entry.refused(), 0);

        entry.discard(item.value(QStringLiteral("id")).toString());
        QCOMPARE(entry.waiting(), 0);
    }

    void rangeByKind()
    {
        kladde::MemorySecretStore secrets;
        kladde::Session session(&secrets);
        Modules modules(&session);
        kladde::Outbox outbox(&session, &secrets, {});
        Entry entry(&outbox, &modules);
        const QLocale locale;
        const QString value = QStringLiteral("value");

        QCOMPARE(entry.range(kladde::EntryKind::Weight, value),
                 QStringLiteral("%1 – %2").arg(locale.toString(20.0), locale.toString(350.0)));
        QCOMPARE(entry.range(kladde::EntryKind::BodyFat, value),
                 QStringLiteral("%1 – %2").arg(locale.toString(2.0), locale.toString(70.0)));
        QCOMPARE(entry.range(kladde::EntryKind::Mood, value),
                 QStringLiteral("%1 – %2").arg(locale.toString(1.0), locale.toString(5.0)));
        QCOMPARE(entry.range(kladde::EntryKind::BloodPressure, QStringLiteral("systolic")),
                 QStringLiteral("%1 – %2").arg(locale.toString(60.0), locale.toString(260.0)));
    }
};

QTEST_MAIN(TestEntry)
#include "test_entry.moc"
