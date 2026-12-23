#include "newmedication.h"

#include <QJsonArray>
#include <QJsonDocument>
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
        m.times = {QTime(20, 0), QTime(8, 0)};
        m.firstDay = QDate(2001, 3, 5);
        return m;
    }

private Q_SLOTS:
    // Each rhythm as HealthLog's own form sends it.
    void everyRhythmHasItsPlan_data()
    {
        QTest::addColumn<Rhythm>("rhythm");
        QTest::addColumn<int>("everyWeeks");
        QTest::addColumn<QByteArray>("plan");

        const QByteArray two = R"("windowStart": "08:00", "windowEnd": "20:00", "timesOfDay": ["08:00", "20:00"])";
        QTest::newRow("daily") << Rhythm::Daily << 1 << QByteArray("{" + two + R"(, "rrule": "FREQ=DAILY"})");
        QTest::newRow("weekly") << Rhythm::Weekly << 1
                                << QByteArray("{" + two + R"(, "rrule": "FREQ=WEEKLY;BYDAY=MO,SU", "daysOfWeek": [1, 0], "intervalWeeks": 1})");
        // The older form of it ends at four.
        QTest::newRow("every six weeks") << Rhythm::Weekly << 6
                                         << QByteArray("{" + two + R"(, "rrule": "FREQ=WEEKLY;INTERVAL=6;BYDAY=MO,SU", "daysOfWeek": [1, 0], "intervalWeeks": 4})");
        QTest::newRow("cyclic") << Rhythm::Cyclic << 1
                                << QByteArray("{" + two + R"(, "rrule": "FREQ=DAILY", "scheduleType": "CYCLIC", "cyclicOnWeeks": 3, "cyclicOffWeeks": 1})");
        // HealthLog takes one time with it.
        QTest::newRow("spaced") << Rhythm::Spaced << 1
                                << QByteArray(R"({"windowStart": "20:00", "windowEnd": "21:00", "timesOfDay": ["20:00"], "rollingIntervalDays": 10})");
    }
    void everyRhythmHasItsPlan()
    {
        QFETCH(Rhythm, rhythm);
        QFETCH(int, everyWeeks);
        QFETCH(QByteArray, plan);
        NewMedication m = plain();
        m.rhythm = rhythm;
        m.days = {7, 1};
        m.everyWeeks = everyWeeks;
        m.spacing = 10;
        m.weeksOn = 3;
        QCOMPARE(m.fault(), Fault::None);
        QCOMPARE(m.body(), QJsonObject({{QStringLiteral("name"), QStringLiteral("Metformin")}, {QStringLiteral("dose"), QStringLiteral("500 mg")},
                                        {QStringLiteral("startsOn"), QStringLiteral("2001-03-05")},
                                        {QStringLiteral("schedules"), QJsonArray{QJsonDocument::fromJson(plan).object()}}}));
    }

    // It has no plan, and HealthLog refuses one with it.
    void asNeededHasNoPlan()
    {
        NewMedication m = plain();
        m.rhythm = Rhythm::AsNeeded;
        m.times.clear();
        m.lastDay = QDate(2001, 3, 9);
        QCOMPARE(m.fault(), Fault::None);
        const OutboxCall call = addMedicationCall(m);
        QCOMPARE(call.verb, OutboxCall::Verb::Post);
        QCOMPARE(call.path, QStringLiteral("/api/medications"));
        QCOMPARE(call.body.toObject(), QJsonObject({{QStringLiteral("name"), QStringLiteral("Metformin")}, {QStringLiteral("dose"), QStringLiteral("500 mg")},
                                                    {QStringLiteral("startsOn"), QStringLiteral("2001-03-05")}, {QStringLiteral("endsOn"), QStringLiteral("2001-03-09")},
                                                    {QStringLiteral("asNeeded"), true}}));
    }

    void whatHealthLogWouldRefuseIsNamed()
    {
        NewMedication m = plain();
        m.rhythm = Rhythm::Weekly;
        QCOMPARE(m.fault(), Fault::NoDay);
        m = plain();
        m.times << QTime();
        QCOMPARE(m.fault(), Fault::NoTime);
        m.times.clear();
        QCOMPARE(m.fault(), Fault::NoTime);
        m = plain();
        m.times << QTime(8, 0);
        QCOMPARE(m.fault(), Fault::TimeTwice);
        // Spaced, only the first is there to see.
        m.times << QTime();
        m.rhythm = Rhythm::Spaced;
        QCOMPARE(m.fault(), Fault::None);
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
