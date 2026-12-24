#include "appfixture.h"

// The history of one metric over a range (LF-31).
class TestHistory : public QObject
{
    Q_OBJECT

    static inline const auto Series = QStringLiteral("/api/measurements/series?");
    // Waits for the question; the ones before it may still be open.
    static Call asked(Fixture &f, const char *kind, int days)
    {
        const QString path = Series + QStringLiteral("kind=%1&days=%2").arg(QLatin1String(kind)).arg(days);
        const Call call = f.next("GET", path);
        [&] { QCOMPARE(call.path, path); }();
        return call;
    }

private Q_SLOTS:
    void fromADayToAll()
    {
        Fixture f;
        f.signIn();
        f.history.setKind(QStringLiteral("weight"));
        QCOMPARE(f.history.ranges().constFirst(), 1);
        for (const int days : f.history.ranges()) {
            f.history.setDays(days);
            asked(f, "weight", days);
        }
        f.history.setDays(5000);
        QCOMPARE(f.history.days(), f.history.ranges().constLast());
    }

    // Steps come by the day: their shortest range is a week.
    void aDayValueHasNoDay()
    {
        Fixture f;
        f.signIn();
        f.history.setKind(QStringLiteral("pulse"));
        f.history.setDays(1);
        f.history.setKind(QStringLiteral("steps"));
        QCOMPARE(f.history.days(), 7);
        asked(f, "steps", 7);
        f.history.setDays(1);
        QCOMPARE(f.history.days(), 7);
    }

    // Two years of days: one point a month. A year stays as it is.
    void allIsDrawnByTheMonth()
    {
        QJsonArray points;
        const QDate first(2001, 1, 1);
        for (int day = 0; day < 730; ++day) {
            points << QJsonObject{{QStringLiteral("at"), kladde::utc(first.addDays(day).startOfDay().addSecs(8 * 3600))},
                                  {QStringLiteral("value"), 100 + day % 7}, {QStringLiteral("secondary"), 70 + day % 7}};
        }
        const auto pressure = [&points] { return answer({{QStringLiteral("kind"), QStringLiteral("bloodPressure")}, {QStringLiteral("points"), points}}); };
        Fixture f;
        f.signIn();
        f.history.setKind(QStringLiteral("bloodPressure"));
        f.history.setDays(365);
        asked(f, "bloodPressure", 365).done(pressure());
        QVERIFY(!f.history.monthly());
        QCOMPARE(f.history.count(), 730);

        f.history.setDays(3650);
        asked(f, "bloodPressure", 3650).done(pressure());
        QVERIFY(f.history.monthly());
        QCOMPARE(f.history.count(), 24);
        QCOMPARE(f.history.series().value(0).toList().value(1).toDouble(), 103.0);
        QCOMPARE(f.history.series().value(1).toList().value(1).toDouble(), 73.0);
        QCOMPARE(f.history.labels().value(1), QStringLiteral("1.2.01"));
    }

    // As in the shorter ranges, blood pressure without its second value does not count.
    void aHalfPressureIsNotDrawn()
    {
        Fixture f;
        f.signIn();
        f.history.setKind(QStringLiteral("bloodPressure"));
        f.history.setDays(3650);
        QJsonArray points;
        for (int day = 0; day < 800; ++day) {
            QJsonObject p{{QStringLiteral("at"), kladde::utc(QDateTime(QDate(2001, 1, 1).addDays(day), QTime(12, 0)))}, {QStringLiteral("value"), day % 2 ? 180 : 120}};
            if (day % 2 == 0) {
                p.insert(QStringLiteral("secondary"), 80);
            }
            points << p;
        }
        asked(f, "bloodPressure", 3650).done(answer({{QStringLiteral("kind"), QStringLiteral("bloodPressure")}, {QStringLiteral("points"), points}}));
        QVERIFY(f.history.monthly());
        QCOMPARE(f.history.series().value(0).toList().value(1).toDouble(), 120.0);
    }

    // The last 24 hours cross midnight: its labels name day and time.
    void aDayNamesTheTime()
    {
        Fixture f;
        f.signIn();
        f.history.setKind(QStringLiteral("pulse"));
        f.history.setDays(1);
        const QDateTime at = QDateTime::currentDateTime().addSecs(-3600);
        asked(f, "pulse", 1).done(answer({{QStringLiteral("kind"), QStringLiteral("pulse")}, {QStringLiteral("unit"), QStringLiteral("bpm")},
                                           {QStringLiteral("points"), QJsonArray{QJsonObject{{QStringLiteral("at"), kladde::utc(at)}, {QStringLiteral("value"), 60}}}}}));
        QCOMPARE(f.history.labels().size(), 1);
        QVERIFY2(f.history.labels().constFirst().contains(QLocale().toString(at.time(), QLocale::ShortFormat)), qPrintable(f.history.labels().constFirst()));
    }
};

QTEST_GUILESS_MAIN(TestHistory)
#include "test_history.moc"
