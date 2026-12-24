#include "demobackend.h"

#include <QJsonArray>
#include <QTest>

// The demo's HealthLog (screenshots only) must say what the real one would for the same numbers.
class TestDemo : public QObject
{
    Q_OBJECT

private:
    // The card of one kind in a world with this under `health`.
    static QJsonObject card(const QJsonObject &health, const QString &kind)
    {
        DemoBackend demo({{QStringLiteral("health"), health}});
        QJsonObject found;
        demo.answer("GET", QStringLiteral("/api/dashboard/summary"), {}, [&](const kladde::ApiReply &reply) {
            for (const QJsonValue &v : reply.data().toObject().value(QLatin1String("metrics")).toArray()) {
                if (v.toObject().value(QLatin1String("kind")) == kind) {
                    found = v.toObject();
                }
            }
        });
        return found;
    }

    static QJsonObject daily(const char *key, const QJsonArray &values)
    {
        return {{QStringLiteral("daily"), QJsonObject{{QLatin1String(key), values}}}};
    }

    // A month at one value, then a month at another.
    static QJsonArray months(double before, double now)
    {
        QJsonArray out;
        for (int day = 0; day < 60; ++day) {
            out << (day < 30 ? before : now);
        }
        return out;
    }

private Q_SLOTS:
    // The history asks for every day of the mood; the last one is the tile's.
    void theMoodsDaysEndToday()
    {
        DemoBackend demo({{QStringLiteral("health"), daily("mood", {3, 4, 5})}});
        QJsonArray entries;
        demo.answer("GET", QStringLiteral("/api/mood/analytics"), {}, [&](const kladde::ApiReply &reply) {
            entries = reply.data().toObject().value(QLatin1String("entries")).toArray();
        });
        QCOMPARE(entries.size(), 365);
        const QJsonObject last = entries.last().toObject();
        QCOMPARE(last.value(QLatin1String("date")).toString(), DemoBackend::now().date().toString(Qt::ISODate));
        QCOMPARE(last.value(QLatin1String("score")).toDouble(), 5.0);
    }

    // Changed, deleted and brought back, as the app does it.
    void entriesCanBeChanged()
    {
        const QJsonObject reading{{QStringLiteral("day"), -1}, {QStringLiteral("time"), QStringLiteral("07:10")},
                                  {QStringLiteral("systolic"), 128}, {QStringLiteral("diastolic"), 82}};
        DemoBackend demo({{QStringLiteral("health"), QJsonObject{{QStringLiteral("readings"),
            QJsonObject{{QStringLiteral("blood_pressure"), QJsonArray{reading}}}}}}});
        const auto ask = [&demo](const QByteArray &verb, const QString &path, const QJsonObject &body = {}) {
            QJsonArray rows;
            demo.answer(verb, path, QJsonDocument(body).toJson(), [&](const kladde::ApiReply &r) {
                rows = r.data().toObject().value(QLatin1String("measurements")).toArray();
            });
            return rows;
        };
        const auto base = QStringLiteral("/api/measurements");
        const auto list = [&](const char *type) { return ask("GET", base + QStringLiteral("?limit=50&type=") + QLatin1String(type)); };

        const qsizetype all = list("BLOOD_PRESSURE_DIA").size();
        const QJsonObject row = list("BLOOD_PRESSURE_DIA").at(0).toObject();
        QCOMPARE(row.value(QLatin1String("value")).toInt(), 82);
        const QString id = row.value(QLatin1String("id")).toString();
        ask("PUT", base + QLatin1Char('/') + id, {{QStringLiteral("value"), 80}});
        QCOMPARE(list("BLOOD_PRESSURE_DIA").at(0).toObject().value(QLatin1String("value")).toInt(), 80);
        QCOMPARE(list("BLOOD_PRESSURE_SYS").at(0).toObject().value(QLatin1String("value")).toInt(), 128);

        const QString whole = list("BLOOD_PRESSURE_SYS").at(0).toObject().value(QLatin1String("id")).toString();
        ask("DELETE", base + QLatin1Char('/') + whole);
        QCOMPARE(list("BLOOD_PRESSURE_SYS").size(), all - 1);
        ask("POST", base + QStringLiteral("/restore"), {{QStringLiteral("ids"), QJsonArray{whole}}});
        QCOMPARE(list("BLOOD_PRESSURE_SYS").size(), all);
    }

    // A dose recorded in the demo is taken, and the medication's last one.
    void aDoseCanBeRecorded()
    {
        const QJsonObject dose{{QStringLiteral("at"), QStringLiteral("@date+0 12:00")}, {QStringLiteral("state"), QStringLiteral("due")}};
        const QJsonObject medication{{QStringLiteral("id"), QStringLiteral("m")}, {QStringLiteral("name"), QStringLiteral("M")},
                                     {QStringLiteral("today"), QJsonArray{dose}}, {QStringLiteral("last"), QStringLiteral("@date-1 12:20")}};
        DemoBackend demo({{QStringLiteral("health"), QJsonObject{{QStringLiteral("medication"), QJsonObject{{QStringLiteral("list"), QJsonArray{medication}}}}}}});
        const auto ask = [&demo](const QByteArray &verb, const char *path, const QJsonObject &body = {}) {
            QJsonValue data;
            demo.answer(verb, QStringLiteral("/api/medications") + QLatin1String(path), QJsonDocument(body).toJson(), [&](const kladde::ApiReply &r) { data = r.data(); });
            return data;
        };
        const auto slot = [&ask] { return ask("GET", "/resolved-slots")[QLatin1String("medications")][0][QLatin1String("slots")][0]; };
        QCOMPARE(slot()[QLatin1String("state")].toString(), QStringLiteral("due"));
        const QString at = slot()[QLatin1String("slotInstant")].toString();
        // Due at any hour the demo runs.
        const QString dueAt = slot()[QLatin1String("dueAt")].toString();
        QVERIFY(!dueAt.isEmpty() && dueAt < at);
        QCOMPARE(ask("GET", "")[0][QLatin1String("nextDueAt")].toString(), at);
        ask("POST", "/m/intake", {{QStringLiteral("scheduledFor"), at}, {QStringLiteral("takenAt"), at}});
        QCOMPARE(slot()[QLatin1String("state")].toString(), QStringLiteral("taken"));
        QCOMPARE(ask("GET", "")[0][QLatin1String("lastTakenAt")].toString(), at);
        QVERIFY(ask("GET", "")[0][QLatin1String("nextDueAt")].isNull());
        QCOMPARE(ask("GET", "/m/intake?limit=50")[QLatin1String("events")][0][QLatin1String("takenAt")].toString(), at);

        QCOMPARE(ask("GET", "/m/dose-history?from=x&to=y")[QLatin1String("rows")][0][QLatin1String("state")].toString(), QStringLiteral("taken"));

        // Corrected and removed, as in HealthLog.
        const QByteArray event = "/m/intake/" + ask("GET", "/m/intake?limit=50")[QLatin1String("events")][0][QLatin1String("id")].toString().toLatin1();
        ask("PUT", event.constData(), {{QStringLiteral("takenAt"), dueAt}, {QStringLiteral("skipped"), false}});
        QCOMPARE(slot()[QLatin1String("takenAt")].toString(), dueAt);
        ask("DELETE", event.constData());
        QCOMPARE(slot()[QLatin1String("state")].toString(), QStringLiteral("due"));
        QVERIFY(ask("GET", "/m/intake?limit=50")[QLatin1String("events")].toArray().isEmpty());

        // Side effects: the latest first, until deleted.
        const auto noted = [&ask] { return ask("GET", "/m/side-effects?limit=200")[QLatin1String("items")].toArray(); };
        QVERIFY(noted().isEmpty());
        ask("POST", "/m/side-effects", {{QStringLiteral("entry"), QStringLiteral("NAUSEA")}, {QStringLiteral("occurredAt"), at}});
        ask("POST", "/m/side-effects", {{QStringLiteral("entry"), QStringLiteral("HEADACHE")}, {QStringLiteral("occurredAt"), dueAt}});
        QCOMPARE(noted().size(), 2);
        QCOMPARE(noted()[0][QLatin1String("entry")].toString(), QStringLiteral("NAUSEA"));
        ask("DELETE", ("/m/side-effects/" + noted()[0][QLatin1String("id")].toString().toLatin1()).constData());
        QCOMPARE(noted().size(), 1);

        // A changed medication stays changed.
        ask("PUT", "/m", {{QStringLiteral("active"), false}});
        QVERIFY(!ask("GET", "")[0][QLatin1String("active")].toBool(true));

        // As needed, the earlier one said last: the later one stays the last.
        const QString later = QDateTime::fromString(at, Qt::ISODateWithMs).addSecs(3600).toString(Qt::ISODateWithMs);
        ask("POST", "/m/intake", {{QStringLiteral("takenAt"), later}});
        ask("POST", "/m/intake", {{QStringLiteral("takenAt"), at}});
        QCOMPARE(ask("GET", "")[0][QLatin1String("lastTakenAt")].toString(), later);
    }

    void trendsAreHealthLogs_data()
    {
        QTest::addColumn<QJsonObject>("health");
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QString>("trend");
        QTest::addColumn<QJsonValue>("days");

        const QString mood = QStringLiteral("mood");
        const QString pulse = QStringLiteral("pulse");
        const QString sleep = QStringLiteral("sleep");
        const QJsonValue month(30);
        const QJsonValue none(QJsonValue::Null);

        // Without months: the first against the last of the week, from one point on.
        QTest::newRow("mood back where it was") << daily("mood", {4, 3, 4, 5, 4, 3, 4}) << mood << QStringLiteral("flat") << none;
        QTest::newRow("mood a point up") << daily("mood", {3, 3, 4, 5, 4, 5, 4}) << mood << QStringLiteral("up") << none;

        // Month with month, from 0.05 on; HealthLog counts sleep in minutes.
        QTest::newRow("pulse up") << daily("pulse", months(60, 61)) << pulse << QStringLiteral("up") << month;
        QTest::newRow("pulse down") << daily("pulse", months(61, 60)) << pulse << QStringLiteral("down") << month;
        QTest::newRow("pulse too close") << daily("pulse", months(60, 60.04)) << pulse << QStringLiteral("flat") << month;
        QTest::newRow("sleep one step up") << daily("sleep_minutes", months(420, 426)) << sleep << QStringLiteral("up") << month;
        // 3 of 30 nights 6 minutes longer: 0.6 minutes, 0.01 hours.
        QJsonArray nights = months(420, 420);
        for (int day = 57; day < 60; ++day) {
            nights.replace(day, 426);
        }
        QTest::newRow("sleep a little up") << daily("sleep_minutes", nights) << sleep << QStringLiteral("up") << month;

        // Steps: whole days only, today is still counting.
        QJsonArray steps = months(8000, 8000);
        steps << 2000;
        QTest::newRow("steps so far today") << daily("steps", steps) << QStringLiteral("steps") << QStringLiteral("flat") << month;
    }

    void trendsAreHealthLogs()
    {
        QFETCH(QJsonObject, health);
        QFETCH(QString, kind);

        const QJsonObject metric = card(health, kind);
        QTEST(metric.value(QLatin1String("trend")).toString(), "trend");
        QTEST(metric.value(QLatin1String("trendWindowDays")), "days");
    }
};

QTEST_GUILESS_MAIN(TestDemo)
#include "test_demo.moc"
