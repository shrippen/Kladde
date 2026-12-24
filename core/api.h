#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QLocale>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

#include <optional>

namespace kladde {
Q_NAMESPACE

// GET /api/version: what the server is.
struct ServerInfo {
    QString version; // "1.50.2"; empty: no HealthLog answered
    bool tooOld = false; // before OldestServer; an unreadable version is not called old
};

// The oldest HealthLog Kladde works with (Lastenheft 3); the sync holds it as MIN_VERSION (Uploader.kt).
inline constexpr QLatin1StringView OldestServer("1.50");

ServerInfo parseVersion(const QJsonObject &data);

// HealthLog's modules Kladde shows something of. A module switched off is off for the whole
// account; its values stay on the server.
// Not for QML by name (no Q_ENUM_NS): its Mood would take the place of EntryKind.Mood there.
enum class Module { Sleep, Recovery, Glucose, Mood, Medications, Workouts };

QList<Module> allModules();

// HealthLog's name of a module: "sleep", "recovery" …
QString moduleKey(Module module);

// GET and PATCH /api/auth/me/modules: the modules that are off. One the server does not name is on.
QSet<Module> parseModulesOff(const QJsonObject &data);

enum class ModuleState { Off, On };

// The body of PATCH /api/auth/me/modules for one module; the server keeps the others.
QJsonObject moduleBody(Module module, ModuleState state);

// The module a metric belongs to; none for weight, blood pressure, pulse, steps …
std::optional<Module> moduleOf(const QString &metricKind);

// One tile of GET /api/dashboard/summary.
struct Metric {
    QString kind; // weight, bloodPressure, pulse, sleep, steps, mood …
    std::optional<double> latest;
    std::optional<double> secondary; // diastolic for blood pressure
    QString unit; // empty where the name says it (steps)
    QString trend; // up, down, flat, unknown
    // The trend compares this month with the last one; false: the first with the last sparkline value.
    bool trendOfMonth = false;
    QList<double> sparkline;
    QDateTime updatedAt;
    int allTimeCount = 0;
};

// The unit of a metric's values on the dashboard ("kg"); the server names only that of sleep.
QString unitOf(const QString &metricKind);
// A value in unitOf() as HealthLog's series gives it in the account's unit (blood glucose).
double inUnit(const QString &metricKind, double value, const QString &unit);
// HealthLog has a card for it; "gripStrength" has none.
bool isOnHome(const QString &metricKind);

QList<Metric> parseDashboard(const QJsonObject &data);

// GET /api/measurements/series?kind=…&days=…
struct SeriesPoint {
    QDateTime at;
    double value = 0;
    std::optional<double> secondary;
    std::optional<double> min;
    std::optional<double> max;
};

struct ReferenceLine {
    double value = 0;
    bool upper = false;
    bool appliesToSecondary = false;
    QString label;
};

struct Series {
    QString kind;
    QString unit;
    QList<SeriesPoint> points; // oldest first
    double mean = 0;
    double min = 0;
    double max = 0;
    int count = 0;
    std::optional<double> change; // delta over the range
    QString changeSentiment;
    QList<ReferenceLine> referenceLines;
};

Series parseSeries(const QJsonObject &data);

// GET /api/mood/analytics: the mood's mean of every day of five years, 1 … 5, as a series of the days
// from `from` on. The server's figures are over all days, so mean, min, max and count are
// those of the points kept; there is no change.
Series parseMoodDays(const QJsonObject &data, const QDate &from);

// A metric's value as the app shows it, without the unit: steps whole and grouped
// ("8.412"), blood pressure "128/82", everything else with at most one decimal.
QString formatValue(const QString &kind, double value, std::optional<double> secondary = {},
                    const QLocale &locale = QLocale());

// One point a month, stamped with its first day: the mean of its points. Ten years of days are
// no line on a phone. `points` by time.
QList<SeriesPoint> monthMeans(const QList<SeriesPoint> &points);

// Whether a value stands for a whole day, stamped with its start: the hour says nothing.
bool isDayValue(const QString &kind);

// How many calendar days `at` lies back, in the local time zone: 0 today, 1 yesterday.
qint64 daysAgo(const QDateTime &at, const QDateTime &now = QDateTime::currentDateTime());

// Which way is good for a metric: 1 up, -1 down, 0 neither. The server's verdict on the
// move (`trend` 1 up, -1 down; `sentiment` positive, negative) wins; without one the
// kind decides (steps: more is good, pulse: less is good).
int goodDirection(const QString &kind, int trend, const QString &sentiment);

// The lowest mark of a line's scale: totals start at zero, levels at 90 % of their lowest value.
double scaleMin(const QString &kind, const QList<double> &values);

// What the history shows of a series: the points drawn, their count, mean, lowest and
// highest value as text, and the lowest mark of the scale. Blood pressure is a pair: a
// point without its diastolic value is left out, and mean, lowest and highest are
// pairs ("128/82"); lowest and highest are the readings with the lowest and highest
// systolic value.
struct SeriesSummary {
    QList<SeriesPoint> points;
    int count = 0;
    QString mean;
    QString low;
    QString high;
    double scaleMin = 0; // kladde::scaleMin of all values and reference lines drawn
};

SeriesSummary summarize(const QString &kind, const Series &series);

// The kinds the history shows: what the Pebble brings first, then what is typed in.
QStringList seriesKinds();

// A manual entry (Lastenheft LF-33). One form kind can mean several measurements:
// blood pressure is systolic and diastolic, sent as one list, with the pulse if given.
// The queue keeps the names: one is never renamed.
enum class EntryKind {
    Weight, BloodPressure, Pulse, BodyFat, Mood,
    RestingHeartRate, Sleep, Steps, Glucose, Ketones, OxygenSaturation, BodyTemperature,
    BodyWater, BoneMass, FatMass, FatFreeMass, LeanMass, MuscleMass, VisceralFat,
    Waist, WaistToHeight, GripStrength, Pain,
};
Q_ENUM_NS(EntryKind)

// How a planned dose stands (core/medication). Here, with the other enums QML gets. Unsure: a
// correction waits, and only HealthLog knows which dose it is then.
enum class DoseState { Upcoming, Due, Overdue, Taken, Skipped, Missed, Unsure };
Q_ENUM_NS(DoseState)

// How often a new medication is taken (core/newmedication). Spaced: some days after the last
// take; Cyclic: some weeks with doses, then some without.
enum class Rhythm { Daily, Weekly, Spaced, Cyclic, AsNeeded };
Q_ENUM_NS(Rhythm)

// What a medication comes in, and how a pack of it stands.
enum class PackKind { Blister, Bottle, Pen, Ampoule, Inhaler, OtherPack };
Q_ENUM_NS(PackKind)
enum class PackState { Opened, Unopened, Expired, UsedUp };
Q_ENUM_NS(PackState)

// Side effects, as HealthLog lists them.
enum class Symptom {
    Nausea,
    Vomiting,
    Diarrhea,
    Constipation,
    AbdominalPain,
    LowSugar,
    Dehydration,
    NoAppetite,
    ElectrolyteFatigue,
    InjectionRedness,
    InjectionSwelling,
    InjectionBruise,
    InjectionHardening,
    BrainFog,
    Dizziness,
    Headache,
    LowMood,
    LowEnergy,
    EarlyFullness,
    SlowStomach,
    ChangedTaste,
    GallbladderPain,
    OtherSymptom, // none of these
};
Q_ENUM_NS(Symptom)

QList<EntryKind> entryKinds();

// The metric an entry is a value of ("weight"), and the unit its value is kept in ("kg").
QString metricOf(EntryKind kind);
QString unitOf(EntryKind kind);

// When the blood glucose was measured; HealthLog wants it with every value typed. As the field
// "context" its number.
enum class GlucoseContext { Fasting, AfterMeal, Random, Bedtime };
Q_ENUM_NS(GlucoseContext)

// The module an entry belongs to; none for the values HealthLog always takes.
std::optional<Module> moduleOf(EntryKind kind);

// What an entry says about the metrics: a blood pressure typed with its pulse about two.
struct MetricValue {
    QString kind; // as Metric::kind
    double value = 0;
    std::optional<double> secondary;
};

QList<MetricValue> metricValues(EntryKind kind, const QHash<QString, double> &values);

struct EntryField {
    QString name; // value, systolic, diastolic, pulse, context
    double min = 0;
    double max = 0;
    bool optional = false;
    bool chosen = false; // one of a few, not typed
};

QList<EntryField> entryFields(EntryKind kind);

// Values keyed by field name. Empty when everything is in range, else the field names out
// of range or missing (diastolic above systolic counts as out of range).
QStringList validateEntry(EntryKind kind, const QHash<QString, double> &values);

// What was typed, as a list shows it: "72,45", blood pressure "128/82"; a mood its number.
QString entryText(EntryKind kind, const QHash<QString, double> &values, const QLocale &locale = QLocale());

// A field of the form and the row HealthLog keeps of it; none for the mood.
struct StoredField {
    QString field; // value, systolic, diastolic, pulse
    QString type; // "WEIGHT"
    double factor = 1; // from the unit typed to HealthLog's
};
QList<StoredField> storedFields(EntryKind kind);

// HealthLog's words for GlucoseContext and for a mood from 1 to 5; moodOf is 0 for another word.
QString contextName(GlucoseContext context);
std::optional<GlucoseContext> contextOf(const QString &name);
QString moodName(int mood);
int moodOf(const QString &name);

// HealthLog's spelling of a moment: UTC with milliseconds.
QString utc(const QDateTime &at);

// The bodies for POST /api/measurements, one per measurement, measuredAt in UTC.
QList<QJsonObject> measurementBodies(EntryKind kind, const QHash<QString, double> &values,
                                     const QDateTime &at, const QString &note = {});

// mood 1 (lausig) … 5 (super gut), as HealthLog's scale.
QJsonObject moodBody(int mood, const QDateTime &at, const QString &note = {});

} // namespace kladde
