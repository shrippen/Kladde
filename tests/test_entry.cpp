#include "api.h"
#include "entry.h"
#include "modules.h"
#include "secretstore.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace {

QVariantMap value(const char *text)
{
    return {{QStringLiteral("value"), QString::fromLatin1(text)}};
}

} // namespace

// A keychain that gives nothing and takes nothing.
class ShutSecretStore : public kladde::MemorySecretStore
{
public:
    void read(const QString &, ReadDone done) override { done(answer, {}); }
    void write(const QString &, const QString &, Done done) override { done(false); }
    kladde::SecretRead answer = kladde::SecretRead::NoAnswer;
};

// EntryKind must mean the same kind in the core (validation and ranges come from there).
class TestEntry : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void onlyWhatIsTypedIsATypedField()
    {
        kladde::MemorySecretStore secrets;
        kladde::Session session(&secrets);
        session.setTransport([](const QByteArray &, const QString &, const QByteArray &, kladde::Session::Callback) {});
        kladde::Cache cache(&session, &secrets, {});
        Modules modules(&session, &cache);
        AccountUnits units(&session, &cache);
        kladde::Outbox outbox(&session, &secrets, {});
        const Entry entry(&outbox, &modules, &units, &cache);
        using K = kladde::EntryKind;
        const QString value = QStringLiteral("value");
        QCOMPARE(entry.typedFields(K::Weight), QStringList(value));
        QCOMPARE(entry.typedFields(K::Glucose), QStringList(value)); // the context is chosen
        QCOMPARE(entry.typedFields(K::Mood), QStringList());
        QCOMPARE(entry.typedFields(K::BloodPressure), QStringList({QStringLiteral("systolic"), QStringLiteral("diastolic"), QStringLiteral("pulse")}));
    }

    void theLastUsedKindComesFirst()
    {
        kladde::MemorySecretStore secrets;
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("cache"));
        kladde::Session session(&secrets);
        session.setTransport([](const QByteArray &, const QString &, const QByteArray &, kladde::Session::Callback) {});
        using K = kladde::EntryKind;
        {
            kladde::Cache cache(&session, &secrets, file);
            Modules modules(&session, &cache);
            AccountUnits units(&session, &cache);
            kladde::Outbox outbox(&session, &secrets, {});
            Entry entry(&outbox, &modules, &units, &cache);
            QCOMPARE(entry.kinds().constFirst(), K::Weight);
            entry.save(K::Pain, {{QStringLiteral("value"), 3}}, QDateTime::currentDateTime(), {});
            entry.save(K::Pulse, {{QStringLiteral("value"), 60}}, QDateTime::currentDateTime(), {});
        }
        kladde::Cache cache(&session, &secrets, file);
        Modules modules(&session, &cache);
        AccountUnits units(&session, &cache);
        kladde::Outbox outbox(&session, &secrets, {});
        const Entry next(&outbox, &modules, &units, &cache);
        QCOMPARE(next.kinds().first(4), (QList<K>{K::Pulse, K::Pain, K::Weight, K::BloodPressure}));

        // The next user starts with the usual order.
        session.logout();
        QCOMPARE(next.kinds().constFirst(), K::Weight);
    }

    void invalidByKind()
    {
        kladde::MemorySecretStore secrets;
        kladde::Session session(&secrets);
        kladde::Cache cache(&session, &secrets, {});
        Modules modules(&session, &cache);
        AccountUnits units(&session, &cache);
        kladde::Outbox outbox(&session, &secrets, {});
        Entry entry(&outbox, &modules, &units, &cache);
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

    void anEntryOnlyInMemoryIsAlwaysSaid()
    {
        // The queue of an earlier start, its key kept back or not to be had: neither message
        // may hide that the new entry goes when Kladde closes.
        for (const kladde::SecretRead answer : {kladde::SecretRead::NoAnswer, kladde::SecretRead::Missing}) {
            QTemporaryDir dir;
            QFile file(dir.filePath(QStringLiteral("outbox")));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("some-key\nsealed");
            file.close();
            ShutSecretStore secrets;
            secrets.answer = answer;
            kladde::Session session(&secrets);
            kladde::Cache cache(&session, &secrets, {});
            Modules modules(&session, &cache);
            AccountUnits units(&session, &cache);
            kladde::Outbox outbox(&session, &secrets, file.fileName());
            Entry entry(&outbox, &modules, &units, &cache);
            entry.save(kladde::EntryKind::Weight, value("72.5"), QDateTime::currentDateTime(), {});
            QVERIFY(!outbox.kept());
            const QString said = entry.warning();
            QVERIFY2(said.contains(QLatin1String("lost when Kladde closes")), qPrintable(said));
            QVERIFY2(said.contains(QLatin1String("earlier start")), qPrintable(said));
            QVERIFY2(!said.contains(QLatin1String("Nothing is lost")), qPrintable(said));
        }
    }

    void aSavedEntryIsListedUntilItArrived()
    {
        kladde::MemorySecretStore secrets;
        kladde::Session session(&secrets);
        kladde::Cache cache(&session, &secrets, {});
        Modules modules(&session, &cache);
        AccountUnits units(&session, &cache);
        kladde::Outbox outbox(&session, &secrets, {});
        Entry entry(&outbox, &modules, &units, &cache);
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

    // One the user no longer wants: no advice to enter it at another minute.
    void aTakenMinuteOfAMoodTakenBack()
    {
        kladde::MemorySecretStore secrets;
        kladde::Session session(&secrets);
        kladde::ApiReply next; // lost at first
        session.setTransport([&next](const QByteArray &, const QString &path, const QByteArray &, kladde::Session::Callback done) {
            kladde::ApiReply in;
            in.status = 200;
            in.root = {{QStringLiteral("data"), QJsonObject{{QStringLiteral("token"), QStringLiteral("a")}, {QStringLiteral("refreshToken"), QStringLiteral("r")},
                                                            {QStringLiteral("user"), QJsonObject{{QStringLiteral("id"), QStringLiteral("u1")}}}}}};
            done(path == QLatin1String("/api/auth/login") ? in : next);
        });
        session.setServer(QUrl(QStringLiteral("https://hl.example")));
        kladde::Cache cache(&session, &secrets, {});
        Modules modules(&session, &cache);
        AccountUnits units(&session, &cache);
        kladde::Outbox outbox(&session, &secrets, {});
        Entry entry(&outbox, &modules, &units, &cache);
        session.login(QStringLiteral("weber"), QStringLiteral("x"));
        QTRY_COMPARE(session.state(), kladde::Session::State::SignedIn);

        entry.save(kladde::EntryKind::Mood, {{QStringLiteral("value"), 3}}, QDateTime(QDate(2001, 3, 4), QTime(7, 30)), {});
        const auto row = [&entry] { return entry.open().value(0).toMap(); };
        QTRY_VERIFY(row().value(QStringLiteral("undoneThere")).toBool());
        next.status = 409;
        next.root = {{QStringLiteral("error"), QStringLiteral("taken")},
                     {QStringLiteral("meta"), QJsonObject{{QStringLiteral("errorCode"), QStringLiteral("mood.duplicate_timestamp")}}}};
        entry.discard(row().value(QStringLiteral("id")).toString());
        outbox.flush();
        QTRY_COMPARE(row().value(QStringLiteral("state")).toInt(), int(Entry::Refused));
        const QString note = row().value(QStringLiteral("note")).toString();
        QVERIFY2(note.contains(QStringLiteral("maybe this very one")), qPrintable(note));
        QVERIFY2(!note.contains(QStringLiteral("another minute")), qPrintable(note));
    }

    void rangeByKind()
    {
        kladde::MemorySecretStore secrets;
        kladde::Session session(&secrets);
        kladde::Cache cache(&session, &secrets, {});
        Modules modules(&session, &cache);
        AccountUnits units(&session, &cache);
        kladde::Outbox outbox(&session, &secrets, {});
        Entry entry(&outbox, &modules, &units, &cache);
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
