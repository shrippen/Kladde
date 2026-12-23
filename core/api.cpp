#include "api.h"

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

QString utc(const QDateTime &t)
{
    return t.toUTC().toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'"));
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
    return {Module::Sleep, Module::Recovery, Module::Glucose, Module::Mood};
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

    QList<double> values;
    for (const SeriesPoint &p : out.points) {
        values << p.value << p.secondary.value_or(p.value);
    }
    out.scaleMin = scaleMin(kind, values);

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
            QStringLiteral("bloodPressure"), QStringLiteral("bodyFat")};
}

QList<EntryKind> entryKinds()
{
    return {EntryKind::Weight, EntryKind::BloodPressure, EntryKind::Pulse, EntryKind::BodyFat, EntryKind::Mood};
}

std::optional<Module> moduleOf(EntryKind kind)
{
    if (kind == EntryKind::Mood)
        return Module::Mood;
    return std::nullopt;
}

QList<MetricValue> metricValues(EntryKind kind, const QHash<QString, double> &values)
{
    const double value = values.value(QStringLiteral("value"));
    switch (kind) {
    case EntryKind::Weight:
        return {{QStringLiteral("weight"), value, {}}};
    case EntryKind::BloodPressure: {
        QList<MetricValue> out{{QStringLiteral("bloodPressure"), values.value(QStringLiteral("systolic")),
                                values.value(QStringLiteral("diastolic"))}};
        if (values.contains(QStringLiteral("pulse"))) {
            out << MetricValue{QStringLiteral("pulse"), values.value(QStringLiteral("pulse")), {}};
        }
        return out;
    }
    case EntryKind::Pulse:
        return {{QStringLiteral("pulse"), value, {}}};
    case EntryKind::BodyFat:
        return {{QStringLiteral("bodyFat"), value, {}}};
    case EntryKind::Mood:
        return {{QStringLiteral("mood"), value, {}}};
    }
    return {};
}

QList<EntryField> entryFields(EntryKind kind)
{
    // Wide enough for every adult, narrow enough to catch a slip (72 typed as 720).
    switch (kind) {
    case EntryKind::Weight:
        return {{QStringLiteral("value"), 20, 350}};
    case EntryKind::BloodPressure:
        return {{QStringLiteral("systolic"), 60, 260},
                {QStringLiteral("diastolic"), 30, 160},
                {QStringLiteral("pulse"), 25, 250, true}};
    case EntryKind::Pulse:
        return {{QStringLiteral("value"), 25, 250}};
    case EntryKind::BodyFat:
        return {{QStringLiteral("value"), 2, 70}};
    case EntryKind::Mood:
        return {{QStringLiteral("value"), 1, 5}};
    }
    return {};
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

QList<QJsonObject> measurementBodies(EntryKind kind, const QHash<QString, double> &values,
                                     const QDateTime &at, const QString &note)
{
    auto body = [&](const QString &type, double value) {
        QJsonObject o{{QStringLiteral("type"), type},
                      {QStringLiteral("value"), value},
                      {QStringLiteral("measuredAt"), utc(at)}};
        if (!note.isEmpty())
            o.insert(QStringLiteral("notes"), note);
        return o;
    };
    switch (kind) {
    case EntryKind::Weight:
        return {body(QStringLiteral("WEIGHT"), values.value(QStringLiteral("value")))};
    case EntryKind::BloodPressure: {
        QList<QJsonObject> out{body(QStringLiteral("BLOOD_PRESSURE_SYS"), values.value(QStringLiteral("systolic"))),
                               body(QStringLiteral("BLOOD_PRESSURE_DIA"), values.value(QStringLiteral("diastolic")))};
        if (values.contains(QStringLiteral("pulse")))
            out << body(QStringLiteral("PULSE"), values.value(QStringLiteral("pulse")));
        return out;
    }
    case EntryKind::Pulse:
        return {body(QStringLiteral("PULSE"), values.value(QStringLiteral("value")))};
    case EntryKind::BodyFat:
        return {body(QStringLiteral("BODY_FAT"), values.value(QStringLiteral("value")))};
    case EntryKind::Mood:
        return {};
    }
    return {};
}

QJsonObject moodBody(int mood, const QDateTime &at, const QString &note)
{
    static const QStringList scale{QStringLiteral("LAUSIG"), QStringLiteral("SCHLECHT"),
                                   QStringLiteral("OKAY"), QStringLiteral("GUT"),
                                   QStringLiteral("SUPER_GUT")};
    QJsonObject o{{QStringLiteral("mood"), scale.value(std::clamp(mood, 1, 5) - 1)},
                  {QStringLiteral("moodLoggedAt"), utc(at)}};
    if (!note.isEmpty())
        o.insert(QStringLiteral("note"), note);
    return o;
}

} // namespace kladde
