#include "appfixture.h"

using kladde::PackKind;
using kladde::PackState;

// The supply of one medication, pack by pack (LF-55).
class TestPacks : public QObject
{
    Q_OBJECT

    const QString m_path = QStringLiteral("/api/medications/a/inventory");
    const QString m_pack = QStringLiteral("/api/medications/a/inventory/p1");

    static QJsonObject pack(const QString &id, double left, const QString &state = QStringLiteral("IN_USE"))
    {
        return {{QStringLiteral("id"), id}, {QStringLiteral("containerType"), QStringLiteral("BLISTER")}, {QStringLiteral("state"), state},
                {QStringLiteral("unitsTotal"), 30}, {QStringLiteral("unitsRemaining"), left}};
    }

    static ApiReply packs(const QJsonArray &items) { return answer({{QStringLiteral("items"), items}}); }

    void start(Fixture &f, const QJsonArray &items) const
    {
        f.signIn();
        f.name(QStringLiteral("anna"));
        f.packs.open(QStringLiteral("a"), QStringLiteral("Ramipril 5 mg"));
        f.next("GET", m_path).done(packs(items));
    }

    static QVariantMap row(const Fixture &f, int i = 0) { return f.packs.rows().value(i).toMap(); }

private Q_SLOTS:
    // Counted at once, by HealthLog's answer in the end; the medications are asked for anew.
    void aNewPackCountsAtOnce()
    {
        Fixture f;
        start(f, {pack(QStringLiteral("p1"), 4)});
        QCOMPARE(f.packs.left(), QStringLiteral("4"));
        QVERIFY(f.packs.add(PackKind::Bottle, QStringLiteral(" 30 "), QDate(2002, 6, 1).startOfDay()));
        QCOMPARE(f.packs.left(), QStringLiteral("34"));
        QCOMPARE(row(f, 1).value(QStringLiteral("kind")).toInt(), int(PackKind::Bottle));
        QVERIFY(row(f, 1).value(QStringLiteral("waits")).toBool());
        QVERIFY(row(f, 1).value(QStringLiteral("id")).toString().isEmpty());
        QCOMPARE(row(f, 1).value(QStringLiteral("until")).toString(), QLocale().toString(QDate(2002, 6, 1), QLocale::ShortFormat));
        const QVariantMap open = f.entry.open().constFirst().toMap();
        QCOMPARE(open.value(QStringLiteral("medication")).toString(), QStringLiteral("Ramipril 5 mg"));
        QCOMPARE(open.value(QStringLiteral("change")).toString(), QStringLiteral("new pack of 30"));

        f.calls.removeIf([](const Call &c) { return c.verb == "GET"; });
        f.next("POST", m_path).done(answer({}, 201));
        QCOMPARE(f.packs.rows().size(), 2);
        QVERIFY(!row(f, 1).value(QStringLiteral("waits")).toBool());
        f.next("GET", QStringLiteral("/api/medications/resolved-slots"));
        f.next("GET", m_path).done(packs({pack(QStringLiteral("p1"), 4), pack(QStringLiteral("p2"), 30, QStringLiteral("ACTIVE"))}));
        QCOMPARE(f.packs.rows().size(), 2);
        QCOMPARE(row(f, 1).value(QStringLiteral("id")).toString(), QStringLiteral("p2"));
    }

    void aPackIsCountedAnewAndDeleted()
    {
        Fixture f;
        start(f, {pack(QStringLiteral("p1"), 4)});
        QVERIFY(f.packs.count(QStringLiteral("p1"), QStringLiteral("2,5")));
        QCOMPARE(row(f).value(QStringLiteral("left")).toString(), QLocale().toString(2.5));
        const Call sent = f.next("PATCH", m_pack);
        QCOMPARE(QJsonDocument::fromJson(sent.body).object(), QJsonObject({{QStringLiteral("unitsRemaining"), 2.5}}));
        // The deletion waits for the count before it.
        QVERIFY(f.packs.remove(QStringLiteral("p1")));
        QVERIFY(f.packs.rows().isEmpty());
        QVERIFY(!f.packs.count(QStringLiteral("p1"), QStringLiteral("3")));
        sent.done(answer({}));
        f.next("DELETE", m_pack).done(answer({}));
        QVERIFY(f.packs.rows().isEmpty());
    }

    // HealthLog takes doses off by itself or from elsewhere: a count that waited would undo that.
    void anOldCountAsksFirst()
    {
        Fixture f;
        QDateTime now = QDateTime::currentDateTimeUtc();
        f.outbox.setClock([&now] { return now; });
        start(f, {pack(QStringLiteral("p1"), 12)});
        ApiReply offline;
        offline.neverSent = true;
        QVERIFY(f.packs.count(QStringLiteral("p1"), QStringLiteral("10")));
        f.next("PATCH", m_pack).done(offline);
        const auto sends = [&f] { return std::any_of(f.calls.begin(), f.calls.end(), [](const Call &c) { return c.verb == "PATCH"; }); };
        now = now.addSecs(9 * 60);
        f.outbox.flush();
        f.next("PATCH", m_pack).done(offline);
        now = now.addSecs(2 * 60);
        f.outbox.flush();
        QVERIFY(!sends());
        QCOMPARE(f.entry.open().constFirst().toMap().value(QStringLiteral("state")).toInt(), int(Entry::Old));
        QCOMPARE(f.entry.undecided(), 1);
        QCOMPARE(f.packs.left(), QStringLiteral("12"));

        // Counted again: the old one is gone and does not hold it up.
        QVERIFY(f.packs.count(QStringLiteral("p1"), QStringLiteral("9")));
        QCOMPARE(f.outbox.items().size(), 1);
        QCOMPARE(QJsonDocument::fromJson(f.next("PATCH", m_pack).body).object().value(QStringLiteral("unitsRemaining")).toInt(), 9);
    }

    // Being sent when the pack was deleted, and never answered: once old, it does not hold that up.
    void anOldCountHoldsNothingUp()
    {
        Fixture f;
        QDateTime now = QDateTime::currentDateTimeUtc();
        f.outbox.setClock([&now] { return now; });
        start(f, {pack(QStringLiteral("p1"), 12)});
        QVERIFY(f.packs.count(QStringLiteral("p1"), QStringLiteral("10")));
        const Call sent = f.next("PATCH", m_pack);
        QVERIFY(f.packs.remove(QStringLiteral("p1")));
        ApiReply offline;
        offline.neverSent = true;
        sent.done(offline);
        now = now.addSecs(11 * 60);
        f.outbox.flush();
        const auto deletes = [&f] { return std::any_of(f.calls.begin(), f.calls.end(), [](const Call &c) { return c.verb == "DELETE"; }); };
        QTRY_VERIFY(deletes());
    }

    // The deletion taken back: the count before it still stands.
    void aDeletionTakenBackKeepsTheCount()
    {
        Fixture f;
        start(f, {pack(QStringLiteral("p1"), 12)});
        ApiReply offline;
        offline.neverSent = true;
        QVERIFY(f.packs.count(QStringLiteral("p1"), QStringLiteral("10")));
        f.next("PATCH", m_pack).done(offline);
        QVERIFY(f.packs.remove(QStringLiteral("p1")));
        f.entry.discard(f.entry.open().constLast().toMap().value(QStringLiteral("id")).toString());
        QCOMPARE(f.packs.left(), QStringLiteral("10"));
    }

    // The user says it still holds: it goes.
    void anOldCountCanBeSent()
    {
        Fixture f;
        QDateTime now = QDateTime::currentDateTimeUtc();
        f.outbox.setClock([&now] { return now; });
        start(f, {pack(QStringLiteral("p1"), 12)});
        QVERIFY(f.packs.count(QStringLiteral("p1"), QStringLiteral("10")));
        ApiReply offline;
        offline.neverSent = true;
        f.next("PATCH", m_pack).done(offline);
        now = now.addSecs(3600);
        f.outbox.flush();
        f.entry.retry(f.entry.open().constFirst().toMap().value(QStringLiteral("id")).toString());
        f.next("PATCH", m_pack).done(answer({}));
        QVERIFY(f.outbox.items().isEmpty());
    }

    // HealthLog goes on counting one that was never opened: the row says its day is over.
    void aPackPastItsDayIsNamed()
    {
        Fixture f;
        f.packs.setClock([] { return QDateTime(QDate(2001, 3, 5), QTime(12, 0)); });
        QJsonObject over = pack(QStringLiteral("p1"), 30, QStringLiteral("ACTIVE"));
        over.insert(QStringLiteral("expiresAt"), kladde::utc(QDate(2001, 3, 5).startOfDay()));
        QJsonObject good = pack(QStringLiteral("p2"), 30, QStringLiteral("ACTIVE"));
        good.insert(QStringLiteral("expiresAt"), kladde::utc(QDate(2001, 3, 6).startOfDay()));
        start(f, {over, good});
        QVERIFY(row(f).value(QStringLiteral("over")).toBool());
        QVERIFY(!row(f, 1).value(QStringLiteral("over")).toBool());
        QCOMPARE(f.packs.left(), QStringLiteral("60"));
    }

    void whatCannotBeIsNotSaved()
    {
        Fixture f;
        start(f, {pack(QStringLiteral("p1"), 4)});
        for (const char *text : {"", "ten", "0", "1001"}) {
            QVERIFY(!f.packs.addFault(QLatin1String(text)).isEmpty());
            QVERIFY(!f.packs.add(PackKind::Blister, QLatin1String(text), {}));
        }
        QVERIFY(f.packs.countFault(QStringLiteral("p1"), QStringLiteral("0")).isEmpty());
        QVERIFY(!f.packs.countFault(QStringLiteral("p1"), QStringLiteral("31")).isEmpty());
        QVERIFY(!f.packs.countFault(QStringLiteral("gone"), QStringLiteral("3")).isEmpty());
        QVERIFY(f.outbox.items().isEmpty());
    }

    // HealthLog takes a dose off the open pack: the list is asked for again.
    void aDoseSentAsksAgain()
    {
        Fixture f;
        start(f, {pack(QStringLiteral("p1"), 4)});
        const kladde::Intake intake{QStringLiteral("a"), {}, {}, QDateTime(QDate(2001, 3, 5), QTime(8, 0)), kladde::Intake::What::Taken};
        f.outbox.add({kladde::intakeCall(intake, QStringLiteral("k"))}, EnteredDose{intake, QStringLiteral("Ramipril 5 mg")}.toJson());
        f.next("POST", QStringLiteral("/api/medications/a/intake")).done(answer({}));
        f.next("GET", m_path).done(packs({pack(QStringLiteral("p1"), 3)}));
        QCOMPARE(f.packs.left(), QStringLiteral("3"));
    }

    // Without an answer nothing is said of what is left; another user sees nothing of it.
    void nothingIsMadeUp()
    {
        Fixture f;
        f.signIn();
        f.name(QStringLiteral("anna"));
        f.packs.open(QStringLiteral("a"), QStringLiteral("Ramipril 5 mg"));
        QVERIFY(f.packs.left().isEmpty());
        f.next("GET", m_path).done(answer({}, 500));
        QVERIFY(!f.packs.error().isEmpty());
        QVERIFY(!f.packs.loading());
        f.packs.open(QStringLiteral("a"), QStringLiteral("Ramipril 5 mg"));
        f.next("GET", m_path).done(packs({pack(QStringLiteral("p1"), 4)}));
        QCOMPARE(f.packs.rows().size(), 1);
        f.session.logout();
        QVERIFY(f.packs.rows().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPacks)
#include "test_packs.moc"
