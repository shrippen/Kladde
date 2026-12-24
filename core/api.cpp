#include "api.h"

#include "units.h"

#include <QHash>
#include <QJsonArray>
#include <QVersionNumber>

#include <algorithm>
#include <cmath>

namespace kladde {

namespace {

std::optional<double> number(const QJsonValue &v)
{
    if (v.isDouble())
        return v.toDouble();
    return std::nullopt;
}

QDateTime timestamp(const QJsonValue &v)
{
    return QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
}

} // namespace

ServerInfo parseVersion(const QJsonObject &data)
{
    ServerInfo info;
    info.version = data.value(QLatin1String("version")).toString();

    // "v1.51.0-beta" counts as 1.51.0.
    QStringView number(info.version);
    if (number.startsWith(QLatin1Char('v')))
        number = number.mid(1);
    const QVersionNumber version = QVersionNumber::fromString(number);
    info.tooOld = !version.isNull() && version < QVersionNumber::fromString(OldestServer);
    return info;
}

QList<Module> allModules()
{
    return {Module::Sleep, Module::Recovery, Module::Glucose, Module::Mood, Module::Medications, Module::Workouts};
}

QString moduleKey(Module module)
{
    switch (module) {
    case Module::Sleep:
        return QStringLiteral("sleep");
    case Module::Recovery:
        return QStringLiteral("recovery");
    case Module::Glucose:
        return QStringLiteral("glucose");
    case Module::Mood:
        return QStringLiteral("mood");
    case Module::Medications:
        return QStringLiteral("medications");
    case Module::Workouts:
        return QStringLiteral("workouts");
    }
    Q_UNREACHABLE_RETURN({});
}

QSet<Module> parseModulesOff(const QJsonObject &data)
{
    const QJsonObject modules = data.value(QLatin1String("modules")).toObject();
    QSet<Module> off;
    for (Module m : allModules()) {
        if (!modules.value(moduleKey(m)).toBool(true))
            off << m;
    }
    return off;
}

QJsonObject moduleBody(Module module, ModuleState state)
{
    return {{moduleKey(module), state == ModuleState::On}};
}

std::optional<Module> moduleOf(const QString &metricKind)
{
    static const QHash<QString, Module> owners{
        {QStringLiteral("sleep"), Module::Sleep},
        {QStringLiteral("restingHeartRate"), Module::Recovery},
        {QStringLiteral("heartRateVariability"), Module::Recovery},
        {QStringLiteral("glucose"), Module::Glucose},
        {QStringLiteral("ketones"), Module::Glucose},
        {QStringLiteral("mood"), Module::Mood},
    };
    const auto it = owners.constFind(metricKind);
    if (it == owners.constEnd())
        return std::nullopt;
    return *it;
}

// The unit of each card: HealthLog fills `unit` for sleep only, `unitKey` names a text of its web app.
static const QHash<QString, QString> DashboardUnits{
    {QStringLiteral("weight"), QStringLiteral("kg")},
    {QStringLiteral("sleep"), QStringLiteral("h")},
    {QStringLiteral("steps"), QString()},
    {QStringLiteral("bloodPressure"), QStringLiteral("mmHg")},
    {QStringLiteral("pulse"), QStringLiteral("bpm")},
    {QStringLiteral("bodyFat"), QStringLiteral("%")},
    {QStringLiteral("glucose"), QStringLiteral("mg/dL")},
    {QStringLiteral("totalBodyWater"), QStringLiteral("kg")},
    {QStringLiteral("boneMass"), QStringLiteral("kg")},
    {QStringLiteral("oxygenSaturation"), QStringLiteral("%")},
    {QStringLiteral("mood"), QStringLiteral("/5")},
    {QStringLiteral("bmi"), QStringLiteral("kg/m²")},
};

// HealthLog's `trendWindowDays` where it compared month with month.
static constexpr int MonthDays = 30;

QString unitOf(const QString &metricKind)
{
    return DashboardUnits.value(metricKind);
}

double inUnit(const QString &metricKind, double value, const QString &unit)
{
    if (metricKind != QLatin1String("glucose")) {
        return value;
    }
    const Scale scale = scaleOf(unitOf(metricKind), {UnitSystem::Metric, GlucoseUnit::MmolPerL});
    return unit == scale.unit ? scale.shown(value) : std::round(value);
}

bool isOnHome(const QString &metricKind)
{
    return DashboardUnits.contains(metricKind);
}

QList<Metric> parseDashboard(const QJsonObject &data)
{
    QList<Metric> out;
    for (const QJsonValue &v : data.value(QLatin1String("metrics")).toArray()) {
        const QJsonObject o = v.toObject();
        Metric m;
        m.kind = o.value(QLatin1String("kind")).toString();
        if (m.kind.isEmpty())
            continue;
        m.latest = number(o.value(QLatin1String("latestValue")));
        m.secondary = number(o.value(QLatin1String("secondaryValue")));
        m.unit = o.value(QLatin1String("unit")).toString(unitOf(m.kind));
        m.trend = o.value(QLatin1String("trend")).toString();
        m.trendOfMonth = o.value(QLatin1String("trendWindowDays")).toInt() == MonthDays;
        for (const QJsonValue &p : o.value(QLatin1String("sparkline")).toArray()) {
            // Points are numbers or {value}; gaps (null) are left out.
            if (p.isDouble())
                m.sparkline << p.toDouble();
            else if (p.isObject() && p.toObject().value(QLatin1String("value")).isDouble())
                m.sparkline << p.toObject().value(QLatin1String("value")).toDouble();
        }
        m.updatedAt = timestamp(o.value(QLatin1String("updatedAt")));
        m.allTimeCount = o.value(QLatin1String("allTimeCount")).toInt();
        out << m;
    }
    return out;
}

Series parseSeries(const QJsonObject &data)
{
    Series s;
    s.kind = data.value(QLatin1String("kind")).toString();
    s.unit = data.value(QLatin1String("unit")).toString();
    for (const QJsonValue &v : data.value(QLatin1String("points")).toArray()) {
        const QJsonObject o = v.toObject();
        SeriesPoint p;
        p.at = timestamp(o.value(QLatin1String("at")));
        if (!p.at.isValid() || !o.value(QLatin1String("value")).isDouble())
            continue;
        p.value = o.value(QLatin1String("value")).toDouble();
        p.secondary = number(o.value(QLatin1String("secondary")));
        p.min = number(o.value(QLatin1String("valueMin")));
        p.max = number(o.value(QLatin1String("valueMax")));
        s.points << p;
    }
    std::sort(s.points.begin(), s.points.end(),
              [](const SeriesPoint &a, const SeriesPoint &b) { return a.at < b.at; });

    const QJsonObject stats = data.value(QLatin1String("stats")).toObject();
    s.mean = stats.value(QLatin1String("mean")).toDouble();
    s.min = stats.value(QLatin1String("min")).toDouble();
    s.max = stats.value(QLatin1String("max")).toDouble();
    s.count = stats.value(QLatin1String("count")).toInt();

    const QJsonObject change = data.value(QLatin1String("change")).toObject();
    s.change = number(change.value(QLatin1String("delta")));
    s.changeSentiment = change.value(QLatin1String("sentiment")).toString();

    for (const QJsonValue &v : data.value(QLatin1String("referenceLines")).toArray()) {
        const QJsonObject o = v.toObject();
        if (!o.value(QLatin1String("value")).isDouble())
            continue;
        ReferenceLine r;
        r.value = o.value(QLatin1String("value")).toDouble();
        r.upper = o.value(QLatin1String("kind")).toString() == QLatin1String("upper");
        r.appliesToSecondary = o.value(QLatin1String("appliesTo")).toString() == QLatin1String("secondary");
        r.label = o.value(QLatin1String("label")).toString();
        s.referenceLines << r;
    }
    return s;
}

Series parseMoodDays(const QJsonObject &data, const QDate &from)
{
    Series s;
    s.kind = QStringLiteral("mood");
    s.unit = unitOf(s.kind);
    double sum = 0;
    for (const QJsonValue &v : data.value(QLatin1String("entries")).toArray()) {
        const QJsonObject o = v.toObject();
        const QDate day = QDate::fromString(o.value(QLatin1String("date")).toString(), Qt::ISODate);
        const std::optional<double> score = number(o.value(QLatin1String("score")));
        if (!day.isValid() || day < from || !score) {
            continue;
        }

        // A day's value stands at its local start, as HealthLog stamps its day totals.
        SeriesPoint p;
        p.at = day.startOfDay();
        p.value = *score;
        s.min = s.points.isEmpty() ? p.value : std::min(s.min, p.value);
        s.max = std::max(s.max, p.value);
        sum += p.value;
        s.points << p;
    }
    s.count = int(s.points.size());
    s.mean = s.count ? sum / s.count : 0;
    return s;
}

QString formatValue(const QString &kind, double value, std::optional<double> secondary, const QLocale &locale)
{
    if (kind == QLatin1String("steps"))
        return locale.toString(qRound64(value));
    if (kind == QLatin1String("bloodPressure") && secondary)
        return QStringLiteral("%1/%2").arg(qRound(value)).arg(qRound(*secondary));
    QString text = locale.toString(value, 'f', 1);
    // 72,0 reads as 72.
    const QString zero = locale.decimalPoint() + QLatin1Char('0');
    if (text.endsWith(zero))
        text.chop(zero.size());
    return text;
}

namespace {

// Totals start at zero; levels (weight, pulse, blood pressure) show their own band.
bool isTotal(const QString &kind)
{
    return kind == QLatin1String("steps") || kind == QLatin1String("sleep");
}

} // namespace

double scaleMin(const QString &kind, const QList<double> &values)
{
    if (isTotal(kind) || values.isEmpty()) {
        return 0;
    }
    return std::floor(*std::min_element(values.begin(), values.end()) * 0.9);
}

QList<SeriesPoint> monthMeans(const QList<SeriesPoint> &points)
{
    QList<SeriesPoint> out;
    int n = 0; // points in the last month so far
    int pairs = 0; // of them with a second value
    for (const SeriesPoint &p : points) {
        const QDate day = p.at.toLocalTime().date();
        const QDateTime first = QDate(day.year(), day.month(), 1).startOfDay();
        if (out.isEmpty() || out.constLast().at != first) {
            SeriesPoint month;
            month.at = first;
            out << month;
            n = 0;
            pairs = 0;
        }
        SeriesPoint &month = out.last();
        month.value += (p.value - month.value) / ++n;
        if (p.secondary) {
            const double before = month.secondary.value_or(0);
            month.secondary = before + (*p.secondary - before) / ++pairs;
        }
    }
    return out;
}

bool isDayValue(const QString &kind)
{
    return kind == QLatin1String("steps") || kind == QLatin1String("mood");
}

qint64 daysAgo(const QDateTime &at, const QDateTime &now)
{
    return at.toLocalTime().date().daysTo(now.toLocalTime().date());
}

int goodDirection(const QString &kind, int trend, const QString &sentiment)
{
    if (sentiment == QLatin1String("positive") && trend != 0) {
        return trend;
    }
    if (sentiment == QLatin1String("negative") && trend != 0) {
        return -trend;
    }

    if (kind == QLatin1String("steps") || kind == QLatin1String("sleep") || kind == QLatin1String("mood")) {
        return 1;
    }
    if (kind == QLatin1String("pulse") || kind == QLatin1String("restingHeartRate")
        || kind == QLatin1String("bloodPressure")) {
        return -1;
    }
    return 0;
}

// Of all that is drawn: a target below every value stands on the scale too.
static double lineBottom(const QString &kind, const QList<SeriesPoint> &points, const QList<ReferenceLine> &lines)
{
    if (points.isEmpty()) {
        return 0;
    }
    QList<double> values;
    for (const SeriesPoint &p : points) {
        values << p.value << p.secondary.value_or(p.value);
    }
    for (const ReferenceLine &line : lines) {
        values << line.value;
    }
    return scaleMin(kind, values);
}

SeriesSummary summarize(const QString &kind, const Series &series)
{
    const bool pairs = kind == QLatin1String("bloodPressure");
    SeriesSummary out;
    for (const SeriesPoint &p : series.points) {
        if (!pairs || p.secondary) {
            out.points << p;
        }
    }

    const SeriesPoint *lowest = nullptr;
    const SeriesPoint *highest = nullptr;
    double sumFirst = 0;
    double sumSecond = 0;
    for (const SeriesPoint &p : out.points) {
        sumFirst += p.value;
        sumSecond += p.secondary.value_or(0);
        if (!lowest || p.value < lowest->value) {
            lowest = &p;
        }
        if (!highest || p.value > highest->value) {
            highest = &p;
        }
    }

    out.scaleMin = lineBottom(kind, out.points, series.referenceLines);

    out.count = pairs ? int(out.points.size()) : series.count;
    if (pairs && lowest) {
        const int n = int(out.points.size());
        out.mean = formatValue(kind, sumFirst / n, sumSecond / n);
        out.low = formatValue(kind, lowest->value, lowest->secondary);
        out.high = formatValue(kind, highest->value, highest->secondary);
        return out;
    }
    if (series.count) {
        out.mean = formatValue(kind, series.mean);
        out.low = formatValue(kind, series.min);
        out.high = formatValue(kind, series.max);
    }
    return out;
}

QStringList seriesKinds()
{
    // What the Pebble brings first, then what is typed in.
    return {QStringLiteral("steps"), QStringLiteral("sleep"), QStringLiteral("pulse"),
            QStringLiteral("restingHeartRate"), QStringLiteral("weight"),
            QStringLiteral("bloodPressure"), QStringLiteral("bodyFat"),
            QStringLiteral("glucose"), QStringLiteral("ketones"), QStringLiteral("oxygenSaturation"),
            QStringLiteral("totalBodyWater"), QStringLiteral("boneMass"), QStringLiteral("mood")};
}

namespace {

// A kind with one value and how HealthLog takes it.
struct SingleValue {
    EntryKind kind;
    QString metric;
    QString type;
    QString unit;
    double min;
    double max;
    double factor = 1; // from the unit typed to HealthLog's
};

constexpr double MinutesPerHour = 60;

// The kinds of HealthLog's own form. The limits are wide enough for every adult and narrow
// enough to catch a slip (72 typed as 720), never wider than HealthLog's.
const QList<SingleValue> &singleValues()
{
    using K = EntryKind;
    static const QList<SingleValue> all{
        {K::Weight, QStringLiteral("weight"), QStringLiteral("WEIGHT"), QStringLiteral("kg"), 20, 350},
        {K::Pulse, QStringLiteral("pulse"), QStringLiteral("PULSE"), QStringLiteral("bpm"), 25, 250},
        {K::BodyFat, QStringLiteral("bodyFat"), QStringLiteral("BODY_FAT"), QStringLiteral("%"), 2, 70},
        {K::RestingHeartRate, QStringLiteral("restingHeartRate"), QStringLiteral("RESTING_HEART_RATE"), QStringLiteral("bpm"), 25, 150},
        {K::Sleep, QStringLiteral("sleep"), QStringLiteral("SLEEP_DURATION"), QStringLiteral("h"), 0.25, 24, MinutesPerHour},
        {K::Steps, QStringLiteral("steps"), QStringLiteral("ACTIVITY_STEPS"), QStringLiteral("steps"), 1, 200000},
        {K::Glucose, QStringLiteral("glucose"), QStringLiteral("BLOOD_GLUCOSE"), QStringLiteral("mg/dL"), 20, 800},
        {K::Ketones, QStringLiteral("ketones"), QStringLiteral("BLOOD_KETONES"), QStringLiteral("mmol/L"), 0, 10},
        {K::OxygenSaturation, QStringLiteral("oxygenSaturation"), QStringLiteral("OXYGEN_SATURATION"), QStringLiteral("%"), 50, 100},
        {K::BodyTemperature, QStringLiteral("bodyTemperature"), QStringLiteral("BODY_TEMPERATURE"), QStringLiteral("°C"), 30, 44},
        {K::BodyWater, QStringLiteral("totalBodyWater"), QStringLiteral("TOTAL_BODY_WATER"), QStringLiteral("kg"), 5, 100},
        {K::BoneMass, QStringLiteral("boneMass"), QStringLiteral("BONE_MASS"), QStringLiteral("kg"), 0.5, 8},
        {K::FatMass, QStringLiteral("fatMass"), QStringLiteral("FAT_MASS"), QStringLiteral("kg"), 1, 250},
        {K::FatFreeMass, QStringLiteral("fatFreeMass"), QStringLiteral("FAT_FREE_MASS"), QStringLiteral("kg"), 10, 250},
        {K::LeanMass, QStringLiteral("leanBodyMass"), QStringLiteral("LEAN_BODY_MASS"), QStringLiteral("kg"), 10, 250},
        {K::MuscleMass, QStringLiteral("muscleMass"), QStringLiteral("MUSCLE_MASS"), QStringLiteral("kg"), 5, 200},
        {K::VisceralFat, QStringLiteral("visceralFat"), QStringLiteral("VISCERAL_FAT"), QString(), 0, 30},
        {K::Waist, QStringLiteral("waistCircumference"), QStringLiteral("WAIST_CIRCUMFERENCE"), QStringLiteral("cm"), 40, 250},
        {K::WaistToHeight, QStringLiteral("waistToHeight"), QStringLiteral("WAIST_TO_HEIGHT"), QString(), 0.2, 1.5},
        {K::GripStrength, QStringLiteral("gripStrength"), QStringLiteral("GRIP_STRENGTH"), QStringLiteral("kg"), 0, 120},
        {K::Pain, QStringLiteral("pain"), QStringLiteral("PAIN_NRS"), QStringLiteral("/10"), 0, 10},
    };
    return all;
}

const SingleValue *singleValue(EntryKind kind)
{
    const QList<SingleValue> &all = singleValues();
    const auto it = std::find_if(all.begin(), all.end(), [kind](const SingleValue &v) { return v.kind == kind; });
    return it == all.end() ? nullptr : &*it;
}

} // namespace

QList<EntryKind> entryKinds()
{
    // What most people type first; the rest as HealthLog's form lists it.
    QList<EntryKind> out{EntryKind::Weight, EntryKind::BloodPressure, EntryKind::Pulse, EntryKind::BodyFat, EntryKind::Mood};
    for (const SingleValue &v : singleValues()) {
        if (!out.contains(v.kind)) {
            out << v.kind;
        }
    }
    return out;
}

QString metricOf(EntryKind kind)
{
    if (kind == EntryKind::BloodPressure) {
        return QStringLiteral("bloodPressure");
    }
    const SingleValue *single = singleValue(kind);
    return single ? single->metric : QStringLiteral("mood");
}

QString unitOf(EntryKind kind)
{
    const SingleValue *single = singleValue(kind);
    return single ? single->unit : unitOf(metricOf(kind));
}

std::optional<Module> moduleOf(EntryKind kind)
{
    return moduleOf(metricOf(kind));
}

QList<MetricValue> metricValues(EntryKind kind, const QHash<QString, double> &values)
{
    if (kind != EntryKind::BloodPressure) {
        return {{metricOf(kind), values.value(QStringLiteral("value")), {}}};
    }
    QList<MetricValue> out{{metricOf(kind), values.value(QStringLiteral("systolic")), values.value(QStringLiteral("diastolic"))}};
    if (values.contains(QStringLiteral("pulse"))) {
        out << MetricValue{metricOf(EntryKind::Pulse), values.value(QStringLiteral("pulse")), {}};
    }
    return out;
}

QList<EntryField> entryFields(EntryKind kind)
{
    if (kind == EntryKind::BloodPressure) {
        return {{QStringLiteral("systolic"), 60, 260},
                {QStringLiteral("diastolic"), 30, 160},
                {QStringLiteral("pulse"), 25, 250, true}};
    }
    const SingleValue *single = singleValue(kind);
    if (!single) {
        return {{QStringLiteral("value"), 1, 5, false, true}}; // the mood
    }
    QList<EntryField> out{{QStringLiteral("value"), single->min, single->max}};
    if (kind == EntryKind::Glucose) {
        out << EntryField{QStringLiteral("context"), double(GlucoseContext::Fasting), double(GlucoseContext::Bedtime), false, true};
    }
    return out;
}

QStringList validateEntry(EntryKind kind, const QHash<QString, double> &values)
{
    QStringList bad;
    for (const EntryField &f : entryFields(kind)) {
        if (!values.contains(f.name)) {
            if (!f.optional)
                bad << f.name;
            continue;
        }
        const double v = values.value(f.name);
        if (!(v >= f.min && v <= f.max))
            bad << f.name;
    }
    if (kind == EntryKind::BloodPressure && !bad.contains(QLatin1String("diastolic"))
        && values.contains(QStringLiteral("systolic")) && values.contains(QStringLiteral("diastolic"))
        && values.value(QStringLiteral("diastolic")) >= values.value(QStringLiteral("systolic")))
        bad << QStringLiteral("diastolic");
    return bad;
}

QString entryText(EntryKind kind, const QHash<QString, double> &values, const QLocale &locale)
{
    const auto text = [&](const char *field) {
        return locale.toString(values.value(QLatin1String(field)), 'f', QLocale::FloatingPointShortest);
    };
    if (kind == EntryKind::BloodPressure) {
        return text("systolic") + QLatin1Char('/') + text("diastolic");
    }
    return text("value");
}

QString utc(const QDateTime &at)
{
    return at.toUTC().toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'"));
}

QList<StoredField> storedFields(EntryKind kind)
{
    if (kind == EntryKind::BloodPressure) {
        return {{QStringLiteral("systolic"), QStringLiteral("BLOOD_PRESSURE_SYS")},
                {QStringLiteral("diastolic"), QStringLiteral("BLOOD_PRESSURE_DIA")},
                {QStringLiteral("pulse"), QStringLiteral("PULSE")}};
    }
    const SingleValue *single = singleValue(kind);
    return single ? QList<StoredField>{{QStringLiteral("value"), single->type, single->factor}} : QList<StoredField>{};
}

QString contextName(GlucoseContext context)
{
    switch (context) {
    case GlucoseContext::Fasting:
        return QStringLiteral("FASTING");
    case GlucoseContext::AfterMeal:
        return QStringLiteral("POSTPRANDIAL");
    case GlucoseContext::Random:
        return QStringLiteral("RANDOM");
    case GlucoseContext::Bedtime:
        return QStringLiteral("BEDTIME");
    }
    Q_UNREACHABLE_RETURN({});
}

std::optional<GlucoseContext> contextOf(const QString &name)
{
    for (int i = int(GlucoseContext::Fasting); i <= int(GlucoseContext::Bedtime); ++i) {
        if (contextName(GlucoseContext(i)) == name) {
            return GlucoseContext(i);
        }
    }
    return std::nullopt;
}

QList<QJsonObject> measurementBodies(EntryKind kind, const QHash<QString, double> &values,
                                     const QDateTime &at, const QString &note)
{
    QList<QJsonObject> out;
    const QList<StoredField> fields = storedFields(kind);
    for (const StoredField &f : fields) {
        if (!values.contains(f.field)) {
            continue;
        }
        QJsonObject body{{QStringLiteral("type"), f.type},
                         {QStringLiteral("value"), values.value(f.field) * f.factor},
                         {QStringLiteral("measuredAt"), utc(at)}};
        if (!note.isEmpty()) {
            body.insert(QStringLiteral("notes"), note);
        }
        if (kind == EntryKind::Glucose) {
            body.insert(QStringLiteral("glucoseContext"), contextName(GlucoseContext(int(values.value(QStringLiteral("context"))))));
        }
        out << body;
    }
    return out;
}

static const QStringList MoodScale{QStringLiteral("LAUSIG"), QStringLiteral("SCHLECHT"), QStringLiteral("OKAY"), QStringLiteral("GUT"),
                                   QStringLiteral("SUPER_GUT")};

QString moodName(int mood)
{
    return MoodScale.value(std::clamp(mood, 1, int(MoodScale.size())) - 1);
}

int moodOf(const QString &name)
{
    return int(MoodScale.indexOf(name)) + 1;
}

QJsonObject moodBody(int mood, const QDateTime &at, const QString &note)
{
    QJsonObject o{{QStringLiteral("mood"), moodName(mood)},
                  {QStringLiteral("moodLoggedAt"), utc(at)}};
    if (!note.isEmpty())
        o.insert(QStringLiteral("note"), note);
    return o;
}

} // namespace kladde
