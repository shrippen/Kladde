#include "newmedication.h"

#include <QJsonArray>
#include <QTest>

using namespace kladde;
using Fault = NewMedication::Fault;

class TestNewMedication : public QObject
{
    Q_OBJECT

    static NewMedication plain()
    {
        NewMedication m;
        m.name = QStringLiteral("Metformin");
        m.dose = QStringLiteral("500 mg");
        m.plan.times = {QTime(20, 0), QTime(8, 0)};
        m.firstDay = QDate(2001, 3, 5);
        return m;
    }

private Q_SLOTS:
    // It has no plan, and HealthLog refuses one with it.
    void asNeededHasNoPlan()
    {
        NewMedication m = plain();
        m.plan.rhythm = Rhythm::AsNeeded;
        m.plan.times.clear();
        m.lastDay = QDate(2001, 3, 9);
        QCOMPARE(m.fault(), Fault::None);
        const OutboxCall call = addMedicationCall(m);
        QCOMPARE(call.verb, OutboxCall::Verb::Post);
        QCOMPARE(call.path, QStringLiteral("/api/medications"));
        QCOMPARE(call.body.toObject(), QJsonObject({{QStringLiteral("name"), QStringLiteral("Metformin")}, {QStringLiteral("dose"), QStringLiteral("500 mg")},
                                                    {QStringLiteral("startsOn"), QStringLiteral("2001-03-05")}, {QStringLiteral("endsOn"), QStringLiteral("2001-03-09")},
                                                    {QStringLiteral("asNeeded"), true}, {QStringLiteral("schedules"), QJsonArray()}}));
    }

    void whatHealthLogWouldRefuseIsNamed()
    {
        NewMedication m = plain();
        m.plan.rhythm = Rhythm::Weekly;
        QCOMPARE(m.fault(), Fault::Plan);
        m = plain();
        m.lastDay = m.firstDay;
        QCOMPARE(m.fault(), Fault::None);
        m.lastDay = m.firstDay.addDays(-1);
        QCOMPARE(m.fault(), Fault::EndsBeforeStart);
        m.firstDay = {};
        QCOMPARE(m.fault(), Fault::FirstDayMissing);
        m = plain();
        m.dose.clear();
        QCOMPARE(m.fault(), Fault::DoseMissing);
        m.name.clear();
        QCOMPARE(m.fault(), Fault::NameMissing);
    }
};

QTEST_GUILESS_MAIN(TestNewMedication)
#include "test_newmedication.moc"
