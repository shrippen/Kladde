#include "appfixture.h"

using kladde::Symptom;

// The side effects noted for one medication (LF-56).
class TestSideEffects : public QObject
{
    Q_OBJECT

    const QString m_path = QStringLiteral("/api/medications/a/side-effects");
    const QDateTime m_now{QDate(2001, 3, 5), QTime(12, 0)};

    QJsonObject effect(const QString &id, const QString &entry) const
    {
        return {{QStringLiteral("id"), id}, {QStringLiteral("entry"), entry}, {QStringLiteral("severity"), 1},
                {QStringLiteral("occurredAt"), kladde::utc(m_now.addDays(-1))}, {QStringLiteral("notes"), QStringLiteral("kladde-test-note")}};
    }

    void start(Fixture &f, const QJsonArray &items) const
    {
        f.signIn();
        f.name(QStringLiteral("anna"));
        f.sideEffects.setClock([this] { return m_now; });
        f.sideEffects.open(QStringLiteral("a"), QStringLiteral("Ramipril 5 mg"));
        f.next("GET", m_path).done(answer({{QStringLiteral("items"), items}}));
    }

    static QVariantMap row(const Fixture &f, int i = 0) { return f.sideEffects.rows().value(i).toMap(); }

private Q_SLOTS:
    void aNewOneShowsAtOnce()
    {
        Fixture f;
        start(f, {effect(QStringLiteral("e1"), QStringLiteral("HEADACHE"))});
        QCOMPARE(row(f).value(QStringLiteral("symptom")).toString(), QStringLiteral("Headache"));
        QCOMPARE(row(f).value(QStringLiteral("severity")).toString(), QStringLiteral("mild"));
        QCOMPARE(row(f).value(QStringLiteral("note")).toString(), QStringLiteral("kladde-test-note"));

        QVERIFY(f.sideEffects.add(Symptom::Nausea, 2, m_now.addSecs(-3600), QStringLiteral(" after lunch ")));
        QCOMPARE(row(f).value(QStringLiteral("symptom")).toString(), QStringLiteral("Nausea"));
        QCOMPARE(row(f).value(QStringLiteral("note")).toString(), QStringLiteral("after lunch"));
        QVERIFY(row(f).value(QStringLiteral("waits")).toBool());
        QVERIFY(row(f).value(QStringLiteral("id")).toString().isEmpty());
        const QVariantMap open = f.entry.open().constFirst().toMap();
        QCOMPARE(open.value(QStringLiteral("medication")).toString(), QStringLiteral("Ramipril 5 mg"));
        QCOMPARE(open.value(QStringLiteral("change")).toString(), QStringLiteral("side effect: Nausea, medium"));
        QCOMPARE(open.value(QStringLiteral("at")).toDateTime(), m_now.addSecs(-3600));

        f.next("POST", m_path).done(answer({}, 201));
        QVERIFY(!row(f).value(QStringLiteral("waits")).toBool());
        f.next("GET", m_path).done(answer({{QStringLiteral("items"), QJsonArray{effect(QStringLiteral("e2"), QStringLiteral("NAUSEA")), effect(QStringLiteral("e1"), QStringLiteral("HEADACHE"))}}}));
        QCOMPARE(f.sideEffects.rows().size(), 2);
        QCOMPARE(row(f).value(QStringLiteral("id")).toString(), QStringLiteral("e2"));
    }

    void oneIsDeleted()
    {
        Fixture f;
        start(f, {effect(QStringLiteral("e1"), QStringLiteral("HEADACHE"))});
        QVERIFY(!f.sideEffects.remove(QStringLiteral("e9")));
        QVERIFY(f.sideEffects.remove(QStringLiteral("e1")));
        QVERIFY(f.sideEffects.rows().isEmpty());
        QCOMPARE(f.entry.open().constFirst().toMap().value(QStringLiteral("change")).toString(), QStringLiteral("delete the side effect: Headache"));
        // Taken back: it is there again.
        ApiReply offline;
        offline.neverSent = true;
        f.next("DELETE", m_path + QStringLiteral("/e1")).done(offline);
        f.entry.discard(f.entry.open().constFirst().toMap().value(QStringLiteral("id")).toString());
        QCOMPARE(f.sideEffects.rows().size(), 1);
    }

    void whatCannotBeIsNotSaved()
    {
        Fixture f;
        start(f, {});
        QVERIFY(!f.sideEffects.add(Symptom::OtherSymptom, 1, m_now, {}));
        QVERIFY(!f.sideEffects.add(Symptom::Nausea, 0, m_now, {}));
        QVERIFY(!f.sideEffects.add(Symptom::Nausea, 1, m_now.addSecs(60), {}));
        QVERIFY(!f.sideEffects.add(Symptom::Nausea, 1, {}, {}));
        QVERIFY(f.outbox.items().isEmpty());
    }

    // Also in an answer kept for a start without a connection.
    void aFullListIsSaid()
    {
        Fixture f;
        start(f, {effect(QStringLiteral("e1"), QStringLiteral("HEADACHE"))});
        QVERIFY(!f.sideEffects.full());
        QJsonArray many;
        for (int i = 0; i < 200; ++i) {
            many << effect(QStringLiteral("e%1").arg(i), QStringLiteral("HEADACHE"));
        }
        f.sideEffects.open(QStringLiteral("a"), {});
        f.next("GET", m_path).done(answer({{QStringLiteral("items"), many}}));
        QVERIFY(f.sideEffects.full());
        f.sideEffects.open(QStringLiteral("a"), {});
        QCOMPARE(f.sideEffects.rows().size(), 200);
        QVERIFY(f.sideEffects.full());
    }

    // Another medication chosen, or another user: nothing of the one before.
    void anotherMedicationStartsEmpty()
    {
        Fixture f;
        start(f, {effect(QStringLiteral("e1"), QStringLiteral("HEADACHE"))});
        QVERIFY(f.sideEffects.add(Symptom::Nausea, 2, m_now, {}));
        f.sideEffects.open(QStringLiteral("b"), {});
        QVERIFY(f.sideEffects.rows().isEmpty());
        f.session.logout();
        QVERIFY(f.sideEffects.medication().isEmpty());
    }

    void everyWordIsThere()
    {
        QCOMPARE(SideEffects::severities().size(), 6);
        QSet<QString> words;
        for (const QVariant &s : SideEffects::symptoms()) {
            words << s.toMap().value(QStringLiteral("text")).toString();
        }
        QCOMPARE(words.size(), 22);
        QVERIFY(!words.contains(QString()));
    }
};

QTEST_GUILESS_MAIN(TestSideEffects)
#include "test_sideeffects.moc"
