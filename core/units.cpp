#include "units.h"

#include <cmath>

namespace kladde {

namespace {

const auto ValueField = QStringLiteral("value");
const auto MgPerDl = QStringLiteral("mg/dL");

// Every converted value is shown with one decimal, as HealthLog's pages do.
constexpr double Tenths = 10;

constexpr double PoundsPerKg = 2.20462262185;
constexpr double MilesPerKm = 1 / 1.609344;
constexpr double FeetPerMetre = 1 / 0.3048;
constexpr double InchesPerCm = 0.393700787402;
constexpr double FahrenheitPerCelsius = 1.8;
constexpr double FahrenheitAtZero = 32;
constexpr double MgdlPerMmol = 18.0182;

} // namespace

Units parseUnits(const QJsonObject &data)
{
    Units out;
    if (data.value(QLatin1String("unitPreference")).toString() == QLatin1String("imperial")) {
        out.system = UnitSystem::Imperial;
    }
    if (data.value(QLatin1String("glucoseUnit")).toString() == QLatin1String("mmol/L")) {
        out.glucose = GlucoseUnit::MmolPerL;
    }
    return out;
}

double Scale::shown(double stored) const
{
    return converts() ? std::round((stored * factor + offset) * Tenths) / Tenths : stored;
}

double Scale::shownStep(double stored) const
{
    return converts() ? std::round(stored * factor * Tenths) / Tenths : stored;
}

double Scale::stored(double shown) const
{
    if (!converts()) {
        return shown;
    }
    const double places = std::pow(10, storedDecimals);
    return std::round((shown - offset) / factor * places) / places;
}

Scale scaleOf(const QString &storedUnit, const Units &units)
{
    static const QHash<QString, Scale> imperial{
        {QStringLiteral("kg"), {QStringLiteral("lb"), PoundsPerKg}},
        {QStringLiteral("cm"), {QStringLiteral("in"), InchesPerCm}},
        {QStringLiteral("km"), {QStringLiteral("mi"), MilesPerKm}},
        {QStringLiteral("m"), {QStringLiteral("ft"), FeetPerMetre}},
        {QStringLiteral("°C"), {QStringLiteral("°F"), FahrenheitPerCelsius, FahrenheitAtZero}},
    };
    const Scale same{storedUnit};
    if (storedUnit == MgPerDl) {
        return units.glucose == GlucoseUnit::MmolPerL ? Scale{QStringLiteral("mmol/L"), 1 / MgdlPerMmol, 0, 0} : same;
    }
    return units.system == UnitSystem::Imperial ? imperial.value(storedUnit, same) : same;
}

QHash<QString, double> shownValues(EntryKind kind, QHash<QString, double> stored, const Units &units)
{
    if (const auto it = stored.find(ValueField); it != stored.end()) {
        *it = scaleOf(unitOf(kind), units).shown(*it);
    }
    return stored;
}

QHash<QString, double> storedValues(EntryKind kind, QHash<QString, double> shown, const Units &units)
{
    if (const auto it = shown.find(ValueField); it != shown.end()) {
        *it = scaleOf(unitOf(kind), units).stored(*it);
    }
    return shown;
}

EntryField shownLimits(EntryKind kind, EntryField field, const Units &units)
{
    const Scale scale = scaleOf(unitOf(kind), units);
    if (field.name != ValueField || !scale.converts()) {
        return field;
    }
    field.min = std::ceil((field.min * scale.factor + scale.offset) * Tenths) / Tenths;
    field.max = std::floor((field.max * scale.factor + scale.offset) * Tenths) / Tenths;
    return field;
}

Series shownSeries(Series series, const Units &units)
{
    // HealthLog gives glucose in the account's unit already: then nothing is left to convert.
    const Scale scale = scaleOf(series.unit.isEmpty() ? unitOf(series.kind) : series.unit, units);
    series.unit = scale.unit;
    if (!scale.converts()) {
        return series;
    }

    const auto convert = [&scale](std::optional<double> &value) {
        if (value) {
            value = scale.shown(*value);
        }
    };
    for (SeriesPoint &p : series.points) {
        p.value = scale.shown(p.value);
        convert(p.secondary);
        convert(p.min);
        convert(p.max);
    }
    for (ReferenceLine &line : series.referenceLines) {
        line.value = scale.shown(line.value);
    }
    series.mean = scale.shown(series.mean);
    series.min = scale.shown(series.min);
    series.max = scale.shown(series.max);
    if (series.change) {
        series.change = scale.shownStep(*series.change);
    }
    return series;
}

} // namespace kladde
