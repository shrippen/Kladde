#include "api.h"
#include "homelayout.h"

#include <QJsonDocument>
#include <QTest>

using namespace kladde;

namespace {

QJsonObject json(const char *text)
{
    return QJsonDocument::fromJson(text).object();
}

} // namespace

class TestApi : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    // HealthLog sends the unit of sleep only; for the others it names a text of its own.
    void aKindHasAUnitWithoutTheServers()
    {
        const auto metrics = parseDashboard(json(R"({"metrics": [
            {"kind": "weight", "latestValue": 72.5, "unit": null, "unitKey": "dashboard.metric.unit.weight"},
            {"kind": "bloodPressure", "latestValue": 128, "unit": null}, {"kind": "steps", "latestValue": 1, "unit": null},
            {"kind": "sleep", "latestValue": 7, "unit": "h"}, {"kind": "new", "latestValue": 7, "unit": null}]})"));
        QStringList units;
        for (const auto &m : metrics) {
            units << m.unit;
        }
        QCOMPARE(units, QStringList({QStringLiteral("kg"), QStringLiteral("mmHg"), QString(), QStringLiteral("h"), QString()}));
    }

    void homeLayoutKeepsWhatIsNotOurs()
    {
        // As the server sends it: any order, tiles of the web alone, fields the app does not know.
        auto layout = kladde::HomeLayout::parse(json(R"({"version": 1, "updatedAt": "2001-03-01T10:00:00.000Z", "hero": "score", "widgets": [
            {"id": "pulse", "visible": true, "tileVisible": true, "order": 7},
            {"id": "weight", "visible": true, "tileVisible": false, "order": 0, "pinned": true},
            {"id": "medications", "visible": true, "order": 3},
            {"id": "bp", "visible": false, "tileVisible": true, "order": 1}]})"));
        QVERIFY(layout.isRead());
        QCOMPARE(layout.kinds(), QStringList({QStringLiteral("weight"), QStringLiteral("bloodPressure"),
                                              QStringLiteral("medications"), QStringLiteral("pulse"),
                                              // The web page has no such tile, so it is not named.
                                              QStringLiteral("bmi")}));
        QCOMPARE(layout.hidden(), QStringList{QStringLiteral("weight")});

        layout.setOrder({QStringLiteral("pulse"), QStringLiteral("weight"), QStringLiteral("bloodPressure")});
        layout.setTile(QStringLiteral("bmi"), kladde::HomeLayout::Tile::Hidden);
        QCOMPARE(layout.body(), json(R"({"version": 1, "tilesCustomized": true, "baseUpdatedAt": "2001-03-01T10:00:00.000Z", "widgets": [
            {"id": "pulse", "visible": true, "tileVisible": true, "order": 0},
            {"id": "weight", "visible": true, "tileVisible": false, "order": 1, "pinned": true},
            {"id": "medications", "visible": true, "order": 2},
            {"id": "bp", "visible": false, "tileVisible": true, "order": 3},
            {"id": "bmi", "visible": false, "tileVisible": false, "order": 4}]})"));

        QVERIFY(!kladde::HomeLayout::parse({}).isRead());
    }

    // Nothing chosen yet: HealthLog switches every tile on here, but shows six at most.
    void homeLayoutShowsTheDefaultSet()
    {
        const QJsonObject untouched = json(R"({"widgets": [
            {"id": "weight", "tileVisible": true, "order": 0}, {"id": "bp", "tileVisible": true, "order": 1},
            {"id": "boneMass", "tileVisible": true, "order": 2}]})");
        auto layout = kladde::HomeLayout::parse(untouched);
        QVERIFY(layout.mayBeDefault());
        layout.setDefault(json(R"({"tiles": {"defaultTiles": ["bp", "weight"]}})"));
        QCOMPARE(layout.hidden(), QStringList({QStringLiteral("boneMass"), QStringLiteral("bmi")}));

        // null: chosen after all, as the tiles differ from the server's default.
        auto chosen = kladde::HomeLayout::parse(untouched);
        chosen.setDefault(json(R"({"tiles": {"defaultTiles": null}})"));
        QVERIFY(chosen.hidden().isEmpty());

        QJsonObject marked = untouched;
        marked.insert(QStringLiteral("tilesCustomized"), true);
        QVERIFY(!kladde::HomeLayout::parse(marked).mayBeDefault());
    }

    void daysAgoCountsCalendarDays()
    {
        const QDateTime now(QDate(2001, 3, 26), QTime(0, 10));
        QCOMPARE(kladde::daysAgo(QDateTime(QDate(2001, 3, 26), QTime(0, 5)), now), 0);
        // 15 minutes back, but the day before.
        QCOMPARE(kladde::daysAgo(QDateTime(QDate(2001, 3, 25), QTime(23, 55)), now), 1);
        // UTC stamps count by the local day.
        QCOMPARE(kladde::daysAgo(QDateTime(QDate(2001, 3, 24), QTime(12, 0)).toUTC(), now), 2);
    }

    void anEntryAsTyped()
    {
        const QLocale german(QStringLiteral("de"));
        const QString value = QStringLiteral("value");
        QCOMPARE(entryText(EntryKind::Weight, {{value, 72.45}}, german), QStringLiteral("72,45"));
        QCOMPARE(entryText(EntryKind::Pulse, {{value, 62}}, german), QStringLiteral("62"));
        QCOMPARE(entryText(EntryKind::BloodPressure,
                           {{QStringLiteral("systolic"), 128}, {QStringLiteral("diastolic"), 82}, {QStringLiteral("pulse"), 62}}, german),
                 QStringLiteral("128/82"));
    }

    void versionTellsWhetherTheServerIsTooOld()
    {
        const auto info = [](const char *version) {
            return parseVersion({{QStringLiteral("version"), QLatin1String(version)}});
        };
        QVERIFY(info("1.49.9").tooOld);
        QVERIFY(info("v1.9.0").tooOld);
        QVERIFY(!info("1.50.0").tooOld);
        QVERIFY(!info("v1.51.0-beta").tooOld);
        QVERIFY(!info("2.0").tooOld);
        // No number to compare: nothing to complain about.
        QVERIFY(!info("development").tooOld);
        QCOMPARE(info("1.50.2").version, QStringLiteral("1.50.2"));
    }

    void dashboardTiles()
    {
        const auto metrics = parseDashboard(json(R"({"metrics": [
            {"id": "m1", "kind": "bloodPressure", "titleKey": "x", "latestValue": 128, "secondaryValue": 82,
             "unitKey": "u", "unit": "mmHg", "trend": "down", "trendWindowDays": 30,
             "sparkline": [131, 129, 128], "updatedAt": "2026-10-31T07:12:00.000Z", "allTimeCount": 40},
            {"id": "m2", "kind": "steps", "titleKey": "x", "latestValue": null, "secondaryValue": null,
             "unitKey": "u", "unit": null, "trend": "unknown", "sparkline": [], "updatedAt": null, "allTimeCount": 0},
            {"id": "m3"}]})"));
        QCOMPARE(metrics.size(), 2);
        QCOMPARE(metrics[0].kind, QStringLiteral("bloodPressure"));
        QCOMPARE(*metrics[0].latest, 128.0);
        QCOMPARE(*metrics[0].secondary, 82.0);
        QCOMPARE(metrics[0].sparkline, (QList<double>{131, 129, 128}));
        QVERIFY(metrics[0].trendOfMonth);
        QVERIFY(!metrics[1].trendOfMonth);
        QCOMPARE(metrics[0].updatedAt, QDateTime(QDate(2026, 10, 31), QTime(7, 12), QTimeZone::UTC));
        QVERIFY(!metrics[1].latest);
        QVERIFY(!metrics[1].updatedAt.isValid());
    }

    void seriesIsSortedAndKeepsRanges()
    {
        const Series s = parseSeries(json(R"({"kind": "pulse", "unit": "bpm",
            "points": [
              {"id": "b", "at": "2026-10-31T10:00:00.000Z", "value": 70, "secondary": null, "valueMin": 60, "valueMax": 90},
              {"id": "a", "at": "2026-10-30T10:00:00.000Z", "value": 65, "secondary": null},
              {"id": "c", "at": "bad", "value": 1}],
            "stats": {"mean": 67.5, "min": 65, "max": 70, "stdDev": 2.5, "count": 2},
            "change": {"from": 65, "to": 70, "delta": 5, "sentiment": "neutral"},
            "referenceLines": [{"value": 100, "kind": "upper", "source": "clinical", "appliesTo": "value",
                                "labelKey": "k", "label": "Tachykardie"}]})"));
        QCOMPARE(s.unit, QStringLiteral("bpm"));
        QCOMPARE(s.points.size(), 2);
        QCOMPARE(s.points[0].value, 65.0);
        QCOMPARE(*s.points[1].min, 60.0);
        QCOMPARE(*s.points[1].max, 90.0);
        QCOMPARE(s.count, 2);
        QCOMPARE(*s.change, 5.0);
        QCOMPARE(s.referenceLines.size(), 1);
        QVERIFY(s.referenceLines[0].upper);
    }

    // GET /api/mood/analytics: every day of five years; the range and its figures are Kladde's.
    void moodDaysOfARange()
    {
        const auto data = json(R"({"entries": [
              {"date": "2001-03-01", "score": 1, "samples": 1},
              {"date": "2001-03-05", "score": 3.5, "samples": 2},
              {"date": "bad", "score": 2, "samples": 1},
              {"date": "2001-03-06", "score": 5, "samples": 1}],
            "summary": {"count": 4, "min": 1, "max": 5}})");
        const Series s = parseMoodDays(data, QDate(2001, 3, 5));
        QCOMPARE(s.kind, QStringLiteral("mood"));
        QCOMPARE(s.unit, unitOf(QStringLiteral("mood")));
        QCOMPARE(s.points.size(), 2);
        QCOMPARE(s.points[0].at, QDate(2001, 3, 5).startOfDay());
        QCOMPARE(s.points[0].value, 3.5);
        QCOMPARE(s.count, 2);
        QCOMPARE(s.mean, 4.25);
        QCOMPARE(s.min, 3.5);
        QCOMPARE(s.max, 5.0);
        QVERIFY(!s.change);

        const Series none = parseMoodDays(json(R"({"entries": []})"), QDate(2001, 3, 5));
        QVERIFY(none.points.isEmpty());
        QCOMPARE(none.count, 0);
        QCOMPARE(none.mean, 0.0);
    }

    void entryRanges()
    {
        QVERIFY(validateEntry(EntryKind::Weight, {{QStringLiteral("value"), 72.4}}).isEmpty());
        QCOMPARE(validateEntry(EntryKind::Weight, {{QStringLiteral("value"), 724}}), QStringList{QStringLiteral("value")});
        QCOMPARE(validateEntry(EntryKind::Weight, {}), QStringList{QStringLiteral("value")});
        QVERIFY(validateEntry(EntryKind::BloodPressure,
                              {{QStringLiteral("systolic"), 128}, {QStringLiteral("diastolic"), 82}}).isEmpty());
        QCOMPARE(validateEntry(EntryKind::BloodPressure,
                               {{QStringLiteral("systolic"), 82}, {QStringLiteral("diastolic"), 128}}),
                 QStringList{QStringLiteral("diastolic")});
        QCOMPARE(validateEntry(EntryKind::BloodPressure, {{QStringLiteral("systolic"), 128},
                                                          {QStringLiteral("diastolic"), 82},
                                                          {QStringLiteral("pulse"), 400}}),
                 QStringList{QStringLiteral("pulse")});
        QCOMPARE(validateEntry(EntryKind::Mood, {{QStringLiteral("value"), 0}}), QStringList{QStringLiteral("value")});
        QCOMPARE(validateEntry(EntryKind::Glucose, {{QStringLiteral("value"), 95}}), QStringList{QStringLiteral("context")});
    }

    // Every kind has a metric of its own, fields to type and, but the mood, a body.
    void everyKindGoesOut()
    {
        QHash<QString, QString> sent; // type -> value
        for (EntryKind kind : entryKinds()) {
            QHash<QString, double> values;
            for (const EntryField &f : entryFields(kind)) {
                values.insert(f.name, f.max);
            }
            if (kind == EntryKind::BloodPressure) {
                values.insert(QStringLiteral("diastolic"), 80);
            }
            QVERIFY2(validateEntry(kind, values).isEmpty(), qPrintable(metricOf(kind)));
            QVERIFY(!metricOf(kind).isEmpty());
            for (const QJsonObject &body : measurementBodies(kind, values, QDateTime::currentDateTime())) {
                sent.insert(body.value(QStringLiteral("type")).toString(), QString::number(body.value(QStringLiteral("value")).toDouble()));
            }
        }
        QCOMPARE(entryKinds().size(), 23);
        QCOMPARE(sent.size(), 23); // the mood goes elsewhere, a blood pressure is two
        // Typed in hours, HealthLog counts minutes.
        QCOMPARE(sent.value(QStringLiteral("SLEEP_DURATION")), QStringLiteral("1440"));

        // Off with the blood glucose, as in HealthLog's own form.
        QCOMPARE(moduleOf(EntryKind::Ketones), std::optional(Module::Glucose));

        const auto glucose = measurementBodies(EntryKind::Glucose, {{QStringLiteral("value"), 95}, {QStringLiteral("context"), double(GlucoseContext::AfterMeal)}},
                                               QDateTime::currentDateTime());
        QCOMPARE(glucose.constFirst().value(QStringLiteral("glucoseContext")).toString(), QStringLiteral("POSTPRANDIAL"));
    }

    void bloodPressureIsTwoMeasurements()
    {
        const QDateTime at(QDate(2026, 11, 1), QTime(8, 30), QTimeZone("Europe/Berlin"));
        const auto bodies = measurementBodies(EntryKind::BloodPressure,
                                              {{QStringLiteral("systolic"), 128}, {QStringLiteral("diastolic"), 82},
                                               {QStringLiteral("pulse"), 64}}, at, QStringLiteral("nach dem Laufen"));
        QCOMPARE(bodies.size(), 3);
        QCOMPARE(bodies[0].value(QLatin1String("type")).toString(), QStringLiteral("BLOOD_PRESSURE_SYS"));
        QCOMPARE(bodies[1].value(QLatin1String("type")).toString(), QStringLiteral("BLOOD_PRESSURE_DIA"));
        QCOMPARE(bodies[2].value(QLatin1String("type")).toString(), QStringLiteral("PULSE"));
        QCOMPARE(bodies[0].value(QLatin1String("measuredAt")).toString(), QStringLiteral("2026-11-01T07:30:00.000Z"));
        QCOMPARE(bodies[1].value(QLatin1String("notes")).toString(), QStringLiteral("nach dem Laufen"));
        QVERIFY(!bodies[0].contains(QLatin1String("source")));
    }

    void valuesAsShown()
    {
        const QLocale de(QLocale::German);
        QCOMPARE(formatValue(QStringLiteral("steps"), 8412.4, {}, de), QStringLiteral("8.412"));
        QCOMPARE(formatValue(QStringLiteral("bloodPressure"), 128, 82.0, de), QStringLiteral("128/82"));
        QCOMPARE(formatValue(QStringLiteral("weight"), 72.44, {}, de), QStringLiteral("72,4"));
        QCOMPARE(formatValue(QStringLiteral("weight"), 72.0, {}, de), QStringLiteral("72"));
        QCOMPARE(formatValue(QStringLiteral("pulse"), 64, {}, QLocale(QLocale::English)), QStringLiteral("64"));
    }

    void goodFollowsServerVerdict()
    {
        const QString steps = QStringLiteral("steps");
        QCOMPARE(goodDirection(steps, 1, QStringLiteral("positive")), 1);
        QCOMPARE(goodDirection(steps, -1, QStringLiteral("positive")), -1);
        QCOMPARE(goodDirection(QStringLiteral("weight"), -1, QStringLiteral("positive")), -1);
        QCOMPARE(goodDirection(QStringLiteral("weight"), 1, QStringLiteral("negative")), -1);
        QCOMPARE(goodDirection(QStringLiteral("weight"), -1, QStringLiteral("negative")), 1);
        // The server beats the kind: pulse rising is called good here.
        QCOMPARE(goodDirection(QStringLiteral("pulse"), 1, QStringLiteral("positive")), 1);
    }

    void goodFallsBackToKind()
    {
        for (const char *kind : {"steps", "sleep", "mood"}) {
            QCOMPARE(goodDirection(QString::fromLatin1(kind), 0, {}), 1);
            QCOMPARE(goodDirection(QString::fromLatin1(kind), -1, QStringLiteral("neutral")), 1);
        }
        for (const char *kind : {"pulse", "restingHeartRate", "bloodPressure"}) {
            QCOMPARE(goodDirection(QString::fromLatin1(kind), 1, {}), -1);
            QCOMPARE(goodDirection(QString::fromLatin1(kind), 0, QStringLiteral("positive")), -1);
        }
        QCOMPARE(goodDirection(QStringLiteral("weight"), 1, {}), 0);
        QCOMPARE(goodDirection(QStringLiteral("bodyFat"), 0, QStringLiteral("positive")), 0);
    }

    void bloodPressureSummary()
    {
        const Series s = parseSeries(json(R"({"kind": "bloodPressure", "unit": "mmHg",
            "points": [
              {"at": "2026-10-28T08:00:00.000Z", "value": 140, "secondary": 90},
              {"at": "2026-10-29T08:00:00.000Z", "value": 120, "secondary": 70},
              {"at": "2026-10-30T08:00:00.000Z", "value": 150, "secondary": null},
              {"at": "2026-10-31T08:00:00.000Z", "value": 130, "secondary": 80}],
            "stats": {"mean": 135, "min": 120, "max": 150, "count": 4}})"));
        const SeriesSummary sum = summarize(QStringLiteral("bloodPressure"), s);
        QCOMPARE(sum.points.size(), 3);
        QCOMPARE(sum.count, 3);
        QCOMPARE(sum.mean, QStringLiteral("130/80"));
        QCOMPARE(sum.low, QStringLiteral("120/70"));
        QCOMPARE(sum.high, QStringLiteral("140/90"));
        QCOMPARE(sum.scaleMin, 63.0); // floor(70 * 0.9)
    }

    void singleValueSummary()
    {
        // The scale holds the target too: a line below it would not be drawn.
        Series below;
        below.points = {{QDateTime::currentDateTime(), 80, {}, {}, {}}};
        below.referenceLines = {{60, false, false, {}}};
        QCOMPARE(summarize(QStringLiteral("weight"), below).scaleMin, 54.0);

        const Series s = parseSeries(json(R"({"kind": "weight", "unit": "kg",
            "points": [
              {"at": "2026-10-30T08:00:00.000Z", "value": 72.0},
              {"at": "2026-10-31T08:00:00.000Z", "value": 73.5}],
            "stats": {"mean": 72.75, "min": 72, "max": 73.5, "count": 2}})"));
        const SeriesSummary sum = summarize(QStringLiteral("weight"), s);
        QCOMPARE(sum.points.size(), 2);
        QCOMPARE(sum.count, 2);
        QCOMPARE(sum.mean, formatValue(QStringLiteral("weight"), 72.75));
        QCOMPARE(sum.low, QStringLiteral("72"));
        QCOMPARE(sum.high, formatValue(QStringLiteral("weight"), 73.5));
        QCOMPARE(sum.scaleMin, 64.0); // floor(72 * 0.9)

        // Totals start at zero; no readings leave the texts empty.
        QCOMPARE(summarize(QStringLiteral("steps"), s).scaleMin, 0.0);
        const SeriesSummary none = summarize(QStringLiteral("weight"), Series());
        QVERIFY(none.mean.isEmpty() && none.low.isEmpty() && none.high.isEmpty());
        QCOMPARE(none.scaleMin, 0.0);
    }

    void moodScale()
    {
        const QDateTime at(QDate(2026, 11, 1), QTime(20, 0), QTimeZone::UTC);
        QCOMPARE(moodBody(5, at).value(QLatin1String("mood")).toString(), QStringLiteral("SUPER_GUT"));
        QCOMPARE(moodBody(1, at).value(QLatin1String("mood")).toString(), QStringLiteral("LAUSIG"));
        QCOMPARE(moodBody(3, at).value(QLatin1String("moodLoggedAt")).toString(), QStringLiteral("2026-11-01T20:00:00.000Z"));
    }
};

QTEST_GUILESS_MAIN(TestApi)
#include "test_api.moc"
