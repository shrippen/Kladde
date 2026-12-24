#include "sideeffect.h"

#include <QJsonArray>
#include <QTest>

using namespace kladde;
using What = SideEffectChange::What;
using Fault = SideEffectChange::Fault;

class TestSideEffect : public QObject
{
    Q_OBJECT

    const QDateTime m_at{QDate(2001, 3, 5), QTime(8, 0), QTimeZone::UTC};

private Q_SLOTS:
    void everySymptomHasItsName()
    {
        const QList<Symptom> all = symptoms();
        QCOMPARE(all.size(), 22);
        for (const Symptom s : all) {
            QVERIFY(!nameOf(s).isEmpty());
            QCOMPARE(symptomOf(nameOf(s)), s);
        }
        QCOMPARE(symptomOf(QStringLiteral("NEW_ONE")), Symptom::OtherSymptom);
    }

    void theListIsRead()
    {
        const QJsonObject item{{QStringLiteral("id"), QStringLiteral("e1")}, {QStringLiteral("entry"), QStringLiteral("HEADACHE")}, {QStringLiteral("severity"), 3},
                               {QStringLiteral("occurredAt"), QStringLiteral("2001-03-05T08:00:00.000Z")}, {QStringLiteral("notes"), QJsonValue()}};
        const QList<SideEffect> effects = parseSideEffects({{QStringLiteral("items"), QJsonArray{item}}});
        QCOMPARE(effects.size(), 1);
        QCOMPARE(effects[0].symptom, Symptom::Headache);
        QCOMPARE(effects[0].severity, 3);
        QCOMPARE(effects[0].at, m_at);
        QVERIFY(effects[0].note.isEmpty());
    }

    void eachChangeHasItsCall()
    {
        OutboxCall call = sideEffectCall({QStringLiteral("m"), What::New, {{}, Symptom::Nausea, 2, m_at, QStringLiteral("after lunch")}});
        QCOMPARE(call.verb, OutboxCall::Verb::Post);
        QCOMPARE(call.known, OutboxCall::Known::ForADay);
        QCOMPARE(call.undo, OutboxCall::Undo::ById);
        QCOMPARE(call.path, QStringLiteral("/api/medications/m/side-effects"));
        QCOMPARE(call.body.toObject(), QJsonObject({{QStringLiteral("entry"), QStringLiteral("NAUSEA")}, {QStringLiteral("severity"), 2},
                                                    {QStringLiteral("occurredAt"), utc(m_at)}, {QStringLiteral("notes"), QStringLiteral("after lunch")}}));
        call = sideEffectCall({QStringLiteral("m"), What::Deletion, {QStringLiteral("e1"), {}, 0, {}, {}}});
        QCOMPARE(call.verb, OutboxCall::Verb::Delete);
        QCOMPARE(call.path, QStringLiteral("/api/medications/m/side-effects/e1"));
    }

    void whatHealthLogWouldRefuseIsNamed()
    {
        SideEffectChange c{QStringLiteral("m"), What::New, {{}, Symptom::OtherSymptom, 1, m_at, {}}};
        QCOMPARE(c.fault(), Fault::Symptom);
        c.effect.symptom = Symptom::Nausea;
        QCOMPARE(c.fault(), Fault::None);
        c.effect.severity = 0;
        QCOMPARE(c.fault(), Fault::Severity);
        c.effect.severity = 6;
        QCOMPARE(c.fault(), Fault::Severity);
        c.effect.severity = 5;
        c.effect.note = QString(280, QLatin1Char('x'));
        QCOMPARE(c.fault(), Fault::None);
        c.effect.note += QLatin1Char('x');
        QCOMPARE(c.fault(), Fault::Note);
    }

    void aNewOneStandsByItsTime()
    {
        const QList<SideEffect> effects{{QStringLiteral("e2"), Symptom::Nausea, 1, m_at.addDays(1), {}}, {QStringLiteral("e1"), Symptom::Nausea, 1, m_at.addDays(-1), {}}};
        QList<SideEffect> now = withSideEffectChange(effects, {QStringLiteral("m"), What::New, {{}, Symptom::Headache, 4, m_at, {}}}, true);
        QCOMPARE(now.size(), 3);
        QCOMPARE(now[1].symptom, Symptom::Headache);
        QVERIFY(now[1].waits);
        now = withSideEffectChange(effects, {QStringLiteral("m"), What::Deletion, effects[0]}, true);
        QCOMPARE(now.size(), 1);
        QCOMPARE(now[0].id, QStringLiteral("e1"));
    }
};

QTEST_GUILESS_MAIN(TestSideEffect)
#include "test_sideeffect.moc"
