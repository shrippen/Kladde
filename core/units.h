#pragma once

#include "api.h"

namespace kladde {

// The units the account reads its values in (Lastenheft LF-33). HealthLog keeps every value in
// kg, cm, °C and mg/dL whatever they are, and so does Kladde's queue: only what is shown and
// typed is converted.
//
//   HealthLog, queue: 82.55 kg ──shown()──► 182 lb on the page
//                              ◄─stored()──
enum class UnitSystem { Metric, Imperial };
enum class GlucoseUnit { MgPerDl, MmolPerL };

struct Units {
    UnitSystem system = UnitSystem::Metric;
    GlucoseUnit glucose = GlucoseUnit::MgPerDl;

    bool operator==(const Units &) const = default;
};

// From GET /api/auth/me/unit-preference and …/glucose-unit, together; what is missing or unknown stays metric and mg/dL.
Units parseUnits(const QJsonObject &data);

// How values of one stored unit are shown. One without another branch ("mmHg") stays as it is.
struct Scale {
    QString unit;
    double factor = 1;
    double offset = 0;
    int storedDecimals = 2; // what HealthLog's own form keeps of a converted value

    bool converts() const { return factor != 1; }
    double shown(double stored) const;
    // A step between two values: without the offset of °F.
    double shownStep(double stored) const;
    double stored(double shown) const;
};

Scale scaleOf(const QString &storedUnit, const Units &units);

// The fields of an entry as shown and typed, and as HealthLog has them.
QHash<QString, double> shownValues(EntryKind kind, QHash<QString, double> stored, const Units &units);
QHash<QString, double> storedValues(EntryKind kind, QHash<QString, double> shown, const Units &units);
// The limits as shown, rounded inwards: what the page allows is allowed.
EntryField shownLimits(EntryKind kind, EntryField field, const Units &units);

Series shownSeries(Series series, const Units &units);

} // namespace kladde
