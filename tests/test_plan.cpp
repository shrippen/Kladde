#include "plan.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

using namespace kladde;
using Fault = Plan::Fault;

class TestPlan : public QObject
{
    Q_OBJECT

    static QJsonObject json(const QByteArray &text) { return QJsonDocument::fromJson(text).object(); }
    static QJsonObject with(const QJsonObject &schedule) { return {{QStringLiteral("asNeeded"), false}, {QStringLiteral("schedules"), QJsonArray{schedule}}}; }
    static Plan plain()
    {
        Plan p;
        p.times = {QTime(20, 0), QTime(8, 0)};
        return p;
    }

private Q_SLOTS:
    // Each rhythm as HealthLog takes it, and read again.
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
        Plan p = plain();
        p.rhythm = rhythm;
        p.days = {7, 1};
        p.everyWeeks = everyWeeks;
        p.spacing = 10;
        p.weeksOn = 3;
        QCOMPARE(p.fault(), Fault::None);
        QCOMPARE(p.body(), with(json(plan)));
        const std::optional<Plan> read = Plan::of(p.body());
        QVERIFY(read && *read == p);
        QCOMPARE(read->rhythm, rhythm);
    }

    void asNeededHasNone()
    {
        Plan p = plain();
        p.rhythm = Rhythm::AsNeeded;
        p.times.clear();
        QCOMPARE(p.fault(), Fault::None);
        QCOMPARE(p.body(), QJsonObject({{QStringLiteral("asNeeded"), true}, {QStringLiteral("schedules"), QJsonArray()}}));
        QVERIFY(Plan::of(p.body()) == p);
    }

    // HealthLog writes the whole plan anew: what the form does not show must not get lost.
    void theRestGoesBackAsItWas()
    {
        const QJsonObject had = json(R"({"id": "s1", "windowStart": "07:00", "windowEnd": "22:00", "timesOfDay": ["08:00", "20:00"], "rrule": "FREQ=DAILY",
            "label": "Morning", "dose": "10 mg", "unitsPerDose": 0.5, "reminderGraceMinutes": 90, "daysOfWeek": null, "rollingIntervalDays": null,
            "scheduleType": "SCHEDULED", "cyclicOnWeeks": null, "cyclicOffWeeks": null,
            "doseWindows": [{"timeOfDay": "08:00", "start": "07:30", "end": "09:00"}, {"timeOfDay": "20:00", "start": "19:00", "end": "21:00"}]})");
        std::optional<Plan> p = Plan::of(with(had));
        QVERIFY(p);
        QCOMPARE(p->body(), with(json(R"({"windowStart": "07:00", "windowEnd": "22:00", "timesOfDay": ["08:00", "20:00"], "rrule": "FREQ=DAILY",
            "label": "Morning", "dose": "10 mg", "unitsPerDose": 0.5, "reminderGraceMinutes": 90,
            "doseWindows": [{"timeOfDay": "08:00", "start": "07:30", "end": "09:00"}, {"timeOfDay": "20:00", "start": "19:00", "end": "21:00"}]})")));
        // The windows of a time go with it.
        p->times = {QTime(8, 0), QTime(21, 0)};
        QCOMPARE(p->body(), with(json(R"({"windowStart": "08:00", "windowEnd": "21:00", "timesOfDay": ["08:00", "21:00"], "rrule": "FREQ=DAILY",
            "label": "Morning", "dose": "10 mg", "unitsPerDose": 0.5, "reminderGraceMinutes": 90,
            "doseWindows": [{"timeOfDay": "08:00", "start": "07:30", "end": "09:00"}]})")));
    }

    // Of before HealthLog had rules and lists of times.
    void anOldPlanIsRead()
    {
        std::optional<Plan> p = Plan::of(with(json(R"({"windowStart": "08:00", "windowEnd": "09:00", "timesOfDay": [], "daysOfWeek": null, "rrule": null})")));
        QVERIFY(p);
        QCOMPARE(p->rhythm, Rhythm::Daily);
        QCOMPARE(p->times, QList<QTime>{QTime(8, 0)});
        p = Plan::of(with(json(R"({"windowStart": "08:00", "windowEnd": "09:00", "timesOfDay": ["08:00"], "daysOfWeek": "0,3"})")));
        QVERIFY(p);
        QCOMPARE(p->rhythm, Rhythm::Weekly);
        QCOMPARE(p->days, (QList<int>{7, 3}));
    }

    void whatTheFormCannotHoldIsLeft_data()
    {
        QTest::addColumn<QByteArray>("plan");
        QTest::newRow("monthly") << QByteArray(R"("rrule": "FREQ=MONTHLY;BYMONTHDAY=1")");
        QTest::newRow("every other day") << QByteArray(R"("rrule": "FREQ=DAILY;INTERVAL=2")");
        QTest::newRow("every sixty weeks") << QByteArray(R"("rrule": "FREQ=WEEKLY;INTERVAL=60;BYDAY=MO")");
        QTest::newRow("a number of times") << QByteArray(R"("rrule": "FREQ=WEEKLY;BYDAY=MO;COUNT=4")");
        QTest::newRow("weekly without a day") << QByteArray(R"("rrule": "FREQ=WEEKLY")");
        QTest::newRow("cyclic on weekdays") << QByteArray(R"("rrule": "FREQ=WEEKLY;BYDAY=MO", "scheduleType": "CYCLIC", "cyclicOnWeeks": 3, "cyclicOffWeeks": 1)");
        QTest::newRow("cyclic without a pause") << QByteArray(R"("rrule": "FREQ=DAILY", "scheduleType": "CYCLIC", "cyclicOnWeeks": 3, "cyclicOffWeeks": 0)");
        QTest::newRow("as needed with a plan") << QByteArray(R"("scheduleType": "PRN")");
        QTest::newRow("every other week, the old way") << QByteArray(R"("daysOfWeek": "i2;1")");
        QTest::newRow("no time to remind") << QByteArray(R"("rrule": "FREQ=DAILY", "reminderGraceMinutes": 0)");
    }
    void whatTheFormCannotHoldIsLeft()
    {
        QFETCH(QByteArray, plan);
        QVERIFY(!Plan::of(with(json(R"({"windowStart": "08:00", "windowEnd": "09:00", "timesOfDay": ["08:00"], )" + plan + "}"))));
    }
    void moreThanOneIsLeft()
    {
        const QJsonObject one = plain().body().value(QStringLiteral("schedules"))[0].toObject();
        QVERIFY(Plan::of({{QStringLiteral("schedules"), QJsonArray{one}}}));
        QVERIFY(!Plan::of({{QStringLiteral("schedules"), QJsonArray{one, one}}}));
        QVERIFY(!Plan::of({}));
    }

    void whatHealthLogWouldRefuseIsNamed()
    {
        Plan p = plain();
        p.rhythm = Rhythm::Weekly;
        QCOMPARE(p.fault(), Fault::NoDay);
        p = plain();
        p.times << QTime();
        QCOMPARE(p.fault(), Fault::NoTime);
        p.times.clear();
        QCOMPARE(p.fault(), Fault::NoTime);
        p = plain();
        p.times << QTime(8, 0);
        QCOMPARE(p.fault(), Fault::TimeTwice);
        // Spaced, only the first is there to see.
        p.times << QTime();
        p.rhythm = Rhythm::Spaced;
        QCOMPARE(p.fault(), Fault::None);
    }
};

QTEST_GUILESS_MAIN(TestPlan)
#include "test_plan.moc"
