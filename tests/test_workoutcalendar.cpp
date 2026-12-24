#include "appfixture.h"

// The trainings of a month by day (LF-43).
class TestWorkoutCalendar : public QObject
{
    Q_OBJECT

    static QDateTime at(int day, int hour, int month = 3) { return {QDate(2001, month, day), QTime(hour, 0)}; }
    static QJsonObject workout(const char *id, const QDateTime &at)
    {
        return {{QStringLiteral("id"), QLatin1String(id)}, {QStringLiteral("sportType"), QStringLiteral("running")},
                {QStringLiteral("startedAt"), kladde::utc(at)}, {QStringLiteral("durationSec"), 2700}};
    }
    static ApiReply list(const QJsonArray &all) { return answer({{QStringLiteral("workouts"), all}}); }
    static void start(Fixture &f)
    {
        f.signIn();
        f.workoutCalendar.setClock([] { return at(15, 12); });
        f.workouts.setClock([] { return at(15, 12); });
        f.workoutCalendar.open();
    }
    static QStringList ids(const Fixture &f)
    {
        QStringList out;
        for (const QVariant &row : f.workoutCalendar.rows()) {
            out << row.toMap().value(QStringLiteral("id")).toString();
        }
        return out;
    }

private Q_SLOTS:
    void eachDayCountsItsTrainings()
    {
        Fixture f;
        start(f);
        QCOMPARE(f.workoutCalendar.day(), 15);
        f.next("GET", kladde::workoutMonthPath(QDate(2001, 3, 1)))
            .done(list({workout("c", at(15, 18)), workout("b", at(15, 7)), workout("a", at(1, 0)), workout("x", at(28, 23, 2))}));
        QCOMPARE(f.workoutCalendar.counts().size(), 2);
        QCOMPARE(f.workoutCalendar.counts().value(QStringLiteral("15")).toInt(), 2);
        QCOMPARE(ids(f), QStringList({QStringLiteral("b"), QStringLiteral("c")}));
        f.workoutCalendar.choose(1);
        QCOMPARE(ids(f), QStringList{QStringLiteral("a")});

        // One that is not in the list of the newest opens all the same.
        f.workoutCalendar.show(QStringLiteral("a"));
        QCOMPARE(f.workouts.chosen().value(QStringLiteral("id")).toString(), QStringLiteral("a"));
        f.next("GET", QStringLiteral("/api/workouts/a"));
    }

    void monthsArePaged()
    {
        Fixture f;
        start(f);
        const Call march = f.next("GET", kladde::workoutMonthPath(QDate(2001, 3, 1)));
        QVERIFY(!f.workoutCalendar.hasNext());
        f.workoutCalendar.previous();
        QCOMPARE(f.workoutCalendar.month(), 2);
        QCOMPARE(f.workoutCalendar.day(), 0);
        march.done(list({workout("a", at(1, 8))})); // too late
        QVERIFY(f.workoutCalendar.counts().isEmpty());
        QVERIFY(f.workoutCalendar.loading());
        f.next("GET", kladde::workoutMonthPath(QDate(2001, 2, 1))).done(ApiReply());
        QVERIFY(!f.workoutCalendar.loading());
        QVERIFY(!f.workoutCalendar.error().isEmpty());
        f.workoutCalendar.next();
        QCOMPARE(f.workoutCalendar.day(), 15);
    }
};

QTEST_GUILESS_MAIN(TestWorkoutCalendar)
#include "test_workoutcalendar.moc"
