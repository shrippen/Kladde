#include "units.h"

#include <QTest>

using namespace kladde;

class TestUnits : public QObject
{
    Q_OBJECT

    const Units m_imperial{UnitSystem::Imperial, GlucoseUnit::MmolPerL};
    const QString m_value = QStringLiteral("value");

private Q_SLOTS:
    void theAccountNamesItsUnits()
    {
        QCOMPARE(parseUnits({}), Units());
        QCOMPARE(parseUnits({{QStringLiteral("unitPreference"), QStringLiteral("metric")}, {QStringLiteral("glucoseUnit"), QJsonValue::Null}}), Units());
        QCOMPARE(parseUnits({{QStringLiteral("unitPreference"), QStringLiteral("imperial")}, {QStringLiteral("glucoseUnit"), QStringLiteral("mmol/L")}}),
                 m_imperial);
    }

    // The figures of HealthLog's own pages.
    void valuesAreShownInThem_data()
    {
        QTest::addColumn<QString>("stored");
        QTest::addColumn<double>("value");
        QTest::addColumn<QString>("unit");
        QTest::addColumn<double>("shown");
        QTest::addColumn<double>("back");
        QTest::newRow("weight") << "kg" << 95.25 << "lb" << 210.0 << 95.25;
        QTest::newRow("waist") << "cm" << 90.0 << "in" << 35.4 << 89.92;
        QTest::newRow("temperature") << "°C" << 37.0 << "°F" << 98.6 << 37.0;
        QTest::newRow("glucose") << "mg/dL" << 100.0 << "mmol/L" << 5.5 << 99.0;
        QTest::newRow("ketones") << "mmol/L" << 0.55 << "mmol/L" << 0.55 << 0.55;
        QTest::newRow("bmi") << "kg/m²" << 23.45 << "kg/m²" << 23.45 << 23.45;
    }
    void valuesAreShownInThem()
    {
        QFETCH(QString, stored);
        QFETCH(double, value);
        const Scale scale = scaleOf(stored, m_imperial);
        QTEST(scale.unit, "unit");
        QTEST(scale.shown(value), "shown");
        QTEST(scale.stored(scale.shown(value)), "back");

        const Scale metric = scaleOf(stored, {});
        QCOMPARE(metric.unit, stored);
        QCOMPARE(metric.shown(value), value);
        QCOMPARE(metric.stored(value), value);
    }

    // Each choice stands for itself.
    void glucoseGoesItsOwnWay()
    {
        QCOMPARE(scaleOf(QStringLiteral("mg/dL"), {UnitSystem::Imperial, GlucoseUnit::MgPerDl}).unit, QStringLiteral("mg/dL"));
        QCOMPARE(scaleOf(QStringLiteral("kg"), {UnitSystem::Metric, GlucoseUnit::MmolPerL}).unit, QStringLiteral("kg"));
    }

    // Both ends of every range pass once typed.
    void theLimitsShownAreAllowed()
    {
        for (EntryKind kind : entryKinds()) {
            const EntryField field = entryFields(kind).constFirst();
            const EntryField shown = shownLimits(kind, field, m_imperial);
            for (double end : {shown.min, shown.max}) {
                const double stored = storedValues(kind, {{field.name, end}}, m_imperial).value(field.name);
                QVERIFY2(stored >= field.min && stored <= field.max, qPrintable(QStringLiteral("%1: %2").arg(metricOf(kind)).arg(end)));
            }
        }
        QCOMPARE(shownLimits(EntryKind::Weight, entryFields(EntryKind::Weight).constFirst(), m_imperial).min, 44.1);
    }

    void onlyTheValueIsConverted()
    {
        const QHash<QString, double> glucose{{m_value, 100}, {QStringLiteral("context"), 2}};
        QCOMPARE(shownValues(EntryKind::Glucose, glucose, m_imperial), (QHash<QString, double>{{m_value, 5.5}, {QStringLiteral("context"), 2}}));
        const QHash<QString, double> pressure{{QStringLiteral("systolic"), 128}, {QStringLiteral("diastolic"), 82}};
        QCOMPARE(shownValues(EntryKind::BloodPressure, pressure, m_imperial), pressure);
    }

    void aSeriesIsConvertedOnce()
    {
        Series weight;
        weight.kind = QStringLiteral("weight");
        weight.unit = QStringLiteral("kg");
        weight.points = {{QDateTime::currentDateTime(), 80, {}, 79.0, 81.0}};
        weight.mean = 80;
        weight.change = -1;
        const Series shown = shownSeries(weight, m_imperial);
        QCOMPARE(shown.unit, QStringLiteral("lb"));
        QCOMPARE(shown.points.constFirst().value, 176.4);
        QCOMPARE(shown.points.constFirst().max, 178.6);
        QCOMPARE(shown.mean, 176.4);
        QCOMPARE(shown.change, -2.2);

        // A step has no offset: one °C more is 1.8 °F more.
        Series fever;
        fever.unit = QStringLiteral("°C");
        fever.change = 1;
        QCOMPARE(shownSeries(fever, m_imperial).change, 1.8);

        // HealthLog gives this one in the account's unit.
        Series glucose;
        glucose.kind = QStringLiteral("glucose");
        glucose.unit = QStringLiteral("mmol/L");
        glucose.mean = 5.5;
        QCOMPARE(shownSeries(glucose, m_imperial).mean, 5.5);
    }
};

QTEST_GUILESS_MAIN(TestUnits)
#include "test_units.moc"
