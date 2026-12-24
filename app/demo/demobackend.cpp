#include "demobackend.h"

#include <QJsonArray>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

using kladde::ApiReply;

namespace {

// The world's daily series and their cycle: values repeat backwards for longer ranges.
const QHash<QString, QString> DailyKey{
    {QStringLiteral("steps"), QStringLiteral("steps")},
    {QStringLiteral("sleep"), QStringLiteral("sleep_minutes")},
    {QStringLiteral("restingHeartRate"), QStringLiteral("resting_heart_rate")},
    {QStringLiteral("pulse"), QStringLiteral("pulse")},
    {QStringLiteral("mood"), QStringLiteral("mood")},
};
const QHash<QString, QString> ReadingKey{
    {QStringLiteral("weight"), QStringLiteral("weight")},
    {QStringLiteral("bloodPressure"), QStringLiteral("blood_pressure")},
    {QStringLiteral("bodyFat"), QStringLiteral("body_fat")},
};
// HealthLog's units for these kinds (API constants, not demo data).
const QHash<QString, QString> Units{
    {QStringLiteral("steps"), QStringLiteral("steps")},
    {QStringLiteral("sleep"), QStringLiteral("h")},
    {QStringLiteral("restingHeartRate"), QStringLiteral("bpm")},
    {QStringLiteral("pulse"), QStringLiteral("bpm")},
    {QStringLiteral("weight"), QStringLiteral("kg")},
    {QStringLiteral("bloodPressure"), QStringLiteral("mmHg")},
    {QStringLiteral("bodyFat"), QStringLiteral("%")},
    {QStringLiteral("glucose"), QStringLiteral("mg/dL")},
    {QStringLiteral("ketones"), QStringLiteral("mmol/L")},
    {QStringLiteral("oxygenSaturation"), QStringLiteral("%")},
    {QStringLiteral("totalBodyWater"), QStringLiteral("kg")},
    {QStringLiteral("boneMass"), QStringLiteral("kg")},
    {QStringLiteral("mood"), QString()},
};
const QHash<QString, QString> TypeKind{
    {QStringLiteral("WEIGHT"), QStringLiteral("weight")},
    {QStringLiteral("PULSE"), QStringLiteral("pulse")},
    {QStringLiteral("BODY_FAT"), QStringLiteral("bodyFat")},
    {QStringLiteral("BLOOD_GLUCOSE"), QStringLiteral("glucose")},
    {QStringLiteral("BLOOD_KETONES"), QStringLiteral("ketones")},
    {QStringLiteral("OXYGEN_SATURATION"), QStringLiteral("oxygenSaturation")},
    {QStringLiteral("TOTAL_BODY_WATER"), QStringLiteral("totalBodyWater")},
    {QStringLiteral("BONE_MASS"), QStringLiteral("boneMass")},
    {QStringLiteral("ACTIVITY_STEPS"), QStringLiteral("steps")},
    {QStringLiteral("RESTING_HEART_RATE"), QStringLiteral("restingHeartRate")},
    {QStringLiteral("SLEEP_DURATION"), QStringLiteral("sleep")},
};
const QStringList MoodScale{QStringLiteral("LAUSIG"), QStringLiteral("SCHLECHT"), QStringLiteral("OKAY"),
                            QStringLiteral("GUT"), QStringLiteral("SUPER_GUT")};

// What the history asks: the series of a metric, and the mood on a path of its own.
const QString MoodRoute = QStringLiteral("/api/mood/analytics");
const QStringList HistoryRoutes{QStringLiteral("/api/measurements/series"), MoodRoute};
const auto DiastolicMark = QStringLiteral("-dia");

QString iso(const QDateTime &t)
{
    return t.toUTC().toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'"));
}

ApiReply ok(const QJsonValue &data)
{
    ApiReply r;
    r.status = 200;
    r.root = QJsonObject{{QStringLiteral("data"), data}, {QStringLiteral("error"), QJsonValue()}};
    return r;
}

} // namespace

DemoBackend::DemoBackend(const QJsonObject &world)
    : m_health(world.value(QLatin1String("health")).toObject())
    , m_today(now().date())
    , m_medication(m_health.value(QLatin1String("medication")).toObject().value(QLatin1String("list")).toArray(), [this](const QString &text) { return when(text); })
{
}

QDateTime DemoBackend::now()
{
    const QByteArray fixed = qgetenv("DEMO_TODAY");
    if (fixed.isEmpty()) {
        return QDateTime::currentDateTime();
    }
    return {QDate::fromString(QString::fromLatin1(fixed), Qt::ISODate), QTime::currentTime()};
}

QString DemoBackend::server() const
{
    return m_health.value(QLatin1String("account")).toObject().value(QLatin1String("server")).toString();
}

QDateTime DemoBackend::when(const QString &text) const
{
    static const QRegularExpression day(QStringLiteral(R"(^@date([+-]\d+) (\d\d):(\d\d)$)"));
    static const QRegularExpression ago(QStringLiteral(R"(^@([+-])(?:(\d+)d)?(?:(\d+)h)?(?:(\d+)m)?$)"));
    if (const auto m = day.match(text); m.hasMatch())
        return QDateTime(m_today.addDays(m.captured(1).toInt()), QTime(m.captured(2).toInt(), m.captured(3).toInt()));
    if (const auto m = ago.match(text); m.hasMatch()) {
        const qint64 secs = m.captured(2).toLongLong() * 86400 + m.captured(3).toLongLong() * 3600
            + m.captured(4).toLongLong() * 60;
        const QDateTime now(m_today, QTime::currentTime());
        return now.addSecs(m.captured(1) == QLatin1String("-") ? -secs : secs);
    }
    return {};
}

QJsonObject DemoBackend::syncStatus() const
{
    const QJsonObject s = m_health.value(QLatin1String("sync")).toObject();
    return QJsonObject{{QStringLiteral("lastRun"), iso(when(s.value(QLatin1String("last_run")).toString()))},
                       {QStringLiteral("lastSuccess"), iso(when(s.value(QLatin1String("last_success")).toString()))},
                       {QStringLiteral("uploaded"), s.value(QLatin1String("uploaded"))},
                       {QStringLiteral("pending"), s.value(QLatin1String("pending"))},
                       {QStringLiteral("apps"), s.value(QLatin1String("app_order"))}};
}

QList<DemoBackend::Point> DemoBackend::points(const QString &kind, int days) const
{
    QList<Point> out;
    const QDate first = m_today.addDays(1 - days);
    if (DailyKey.contains(kind)) {
        const QJsonArray values = m_health.value(QLatin1String("daily")).toObject().value(DailyKey.value(kind)).toArray();
        const qsizetype n = values.size();
        for (int back = days - 1; back >= 0 && n > 0; --back) {
            double v = values.at(n - 1 - back % n).toDouble();
            if (kind == QLatin1String("sleep"))
                v = std::round(v / 6.0) / 10.0; // minutes to hours, one decimal
            if (kind == QLatin1String("mood") && back == 0 && m_moodToday)
                v = *m_moodToday;
            out << Point{QDateTime(m_today.addDays(-back), QTime(12, 0)), v, {}};
        }
    } else if (ReadingKey.contains(kind)) {
        const QJsonArray readings = m_health.value(QLatin1String("readings")).toObject().value(ReadingKey.value(kind)).toArray();
        // The readings cover four weeks; earlier ranges repeat them.
        constexpr int Cycle = 28;
        for (int shift = 0; -shift * Cycle + Cycle > -days; ++shift) {
            for (const QJsonValue &v : readings) {
                const QJsonObject r = v.toObject();
                const QDate d = m_today.addDays(r.value(QLatin1String("day")).toInt() - shift * Cycle);
                if (d < first)
                    continue;
                const QTime t = QTime::fromString(r.value(QLatin1String("time")).toString(), QStringLiteral("HH:mm"));
                Point p{QDateTime(d, t), r.value(QLatin1String(kind == QLatin1String("bloodPressure") ? "systolic" : "value")).toDouble(), {}};
                if (kind == QLatin1String("bloodPressure"))
                    p.secondary = r.value(QLatin1String("diastolic")).toDouble();
                out << p;
            }
        }
    }
    for (const Point &p : m_logged.value(kind)) {
        if (p.at.date() >= first)
            out << p;
    }
    applyEdits(out, kind);
    std::sort(out.begin(), out.end(), [](const Point &a, const Point &b) { return a.at < b.at; });
    return out;
}

void DemoBackend::applyEdits(QList<Point> &points, const QString &kind) const
{
    for (Point &p : points) {
        p.id = kind + QLatin1Char('@') + iso(p.at);
        const Edit e = m_edits.value(p.id);
        p.value = e.value.value_or(p.value);
        p.secondary = e.secondary ? e.secondary : p.secondary;
        p.at = e.at.isValid() ? e.at : p.at;
        p.note = e.note.value_or(p.note);
    }
    points.removeIf([this](const Point &p) { return m_edits.value(p.id).deleted; });
}

// One entry as HealthLog lists it; a blood pressure is a row for each of its values.
QJsonObject DemoBackend::row(const Point &point, const QString &kind, const QString &type) const
{
    if (kind == QLatin1String("mood")) {
        return {{QStringLiteral("id"), point.id}, {QStringLiteral("mood"), MoodScale.value(int(point.value) - 1)},
                {QStringLiteral("moodLoggedAt"), iso(point.at)}, {QStringLiteral("note"), point.note},
                {QStringLiteral("source"), QStringLiteral("MANUAL")}};
    }
    const bool diastolic = type == QLatin1String("BLOOD_PRESSURE_DIA");
    return {{QStringLiteral("id"), diastolic ? point.id + DiastolicMark : point.id},
            {QStringLiteral("value"), diastolic ? point.secondary.value_or(0) : point.value},
            {QStringLiteral("measuredAt"), iso(point.at)}, {QStringLiteral("notes"), point.note},
            {QStringLiteral("source"), DailyKey.contains(kind) ? QStringLiteral("APPLE_HEALTH") : QStringLiteral("MANUAL")}};
}

QJsonObject DemoBackend::list(const QString &kind, const QUrlQuery &query, const QString &type) const
{
    constexpr int Year = 365;
    QList<Point> all = points(kind, Year);
    std::reverse(all.begin(), all.end());
    QJsonArray rows;
    for (const Point &p : all.mid(query.queryItemValue(QStringLiteral("offset")).toInt(), query.queryItemValue(QStringLiteral("limit")).toInt())) {
        rows << row(p, kind, type);
    }
    return {{kind == QLatin1String("mood") ? QStringLiteral("entries") : QStringLiteral("measurements"), rows},
            {QStringLiteral("meta"), QJsonObject{{QStringLiteral("total"), int(all.size())}}}};
}

// PUT and DELETE name the entry at the end of the path, a restore its ids in the body.
QJsonObject DemoBackend::edit(const QByteArray &verb, const QString &route, const QJsonObject &request)
{
    QString id = route.section(QLatin1Char('/'), -1);
    if (verb == "POST") {
        for (const QJsonValue &v : request.value(QLatin1String("ids")).toArray()) {
            m_edits[v.toString()].deleted = false;
        }
        return {};
    }
    const bool diastolic = id.endsWith(DiastolicMark);
    id.remove(DiastolicMark);
    Edit &e = m_edits[id];
    if (verb == "DELETE") {
        e.deleted = true;
        return {};
    }
    if (request.contains(QLatin1String("value"))) {
        (diastolic ? e.secondary : e.value) = request.value(QLatin1String("value")).toDouble();
    }
    if (request.contains(QLatin1String("mood"))) {
        e.value = double(MoodScale.indexOf(request.value(QLatin1String("mood")).toString()) + 1);
    }
    for (const auto key : {QLatin1String("measuredAt"), QLatin1String("moodLoggedAt")}) {
        if (request.contains(key)) {
            e.at = QDateTime::fromString(request.value(key).toString(), Qt::ISODateWithMs).toLocalTime();
        }
    }
    for (const auto key : {QLatin1String("notes"), QLatin1String("note")}) {
        if (request.contains(key)) {
            e.note = request.value(key).toString();
        }
    }
    return {};
}

QJsonObject DemoBackend::series(const QString &kind, int days) const
{
    const QList<Point> pts = points(kind, days);
    QJsonArray array;
    double sum = 0;
    double low = pts.isEmpty() ? 0 : pts.first().value;
    double high = low;
    for (const Point &p : pts) {
        array << QJsonObject{{QStringLiteral("id"), iso(p.at)},
                             {QStringLiteral("at"), iso(p.at)},
                             {QStringLiteral("value"), p.value},
                             {QStringLiteral("secondary"), p.secondary ? QJsonValue(*p.secondary) : QJsonValue()}};
        sum += p.value;
        low = std::min(low, p.value);
        high = std::max(high, p.value);
    }
    const qsizetype n = pts.size();
    QJsonObject data{{QStringLiteral("kind"), kind},
                     {QStringLiteral("unit"), Units.value(kind)},
                     {QStringLiteral("points"), array},
                     {QStringLiteral("stats"), QJsonObject{{QStringLiteral("mean"), n ? std::round(sum / n * 10) / 10 : 0},
                                                           {QStringLiteral("min"), low},
                                                           {QStringLiteral("max"), high},
                                                           {QStringLiteral("stdDev"), 0},
                                                           {QStringLiteral("count"), int(n)}}}};
    if (n > 1) {
        const double delta = std::round((pts.last().value - pts.first().value) * 10) / 10;
        data.insert(QStringLiteral("change"), QJsonObject{{QStringLiteral("from"), pts.first().value},
                                                          {QStringLiteral("to"), pts.last().value},
                                                          {QStringLiteral("delta"), delta},
                                                          {QStringLiteral("sentiment"), QStringLiteral("neutral")}});
    }
    return data;
}

// As GET /api/mood/analytics: a mean per day; the world's cycle back over the longest range.
QJsonObject DemoBackend::moodDays() const
{
    constexpr int LongestRange = 365;
    QJsonArray entries;
    for (const Point &p : points(QStringLiteral("mood"), LongestRange)) {
        entries << QJsonObject{{QStringLiteral("date"), p.at.date().toString(Qt::ISODate)},
                               {QStringLiteral("score"), p.value},
                               {QStringLiteral("samples"), 1}};
    }
    return {{QStringLiteral("entries"), entries}};
}

QJsonObject DemoBackend::history(const QUrl &url) const
{
    if (url.path() == MoodRoute) {
        return moodDays();
    }
    const QUrlQuery q(url);
    return series(q.queryItemValue(QStringLiteral("kind")), q.queryItemValue(QStringLiteral("days")).toInt());
}

// The values, or how their tiles stand: PUT brings the new arrangement, GET nothing. At first
// they stand as the values come.
QJsonObject DemoBackend::home(const QString &route, const QJsonObject &request)
{
    if (route.endsWith(QLatin1String("/summary"))) {
        return dashboard();
    }
    m_widgets = request.value(QLatin1String("widgets")).toArray(m_widgets);
    return {{QStringLiteral("widgets"), m_widgets}, {QStringLiteral("tilesCustomized"), true}};
}

// As HealthLog: measured kinds compare the means of two months, the rest the first value shown with the last.
DemoBackend::Trend DemoBackend::trendOf(const QString &kind, const QList<Point> &shown) const
{
    // A change smaller than the step reads as none.
    const auto word = [](double change, double step) {
        return std::abs(change) < step ? QStringLiteral("flat") : change > 0 ? QStringLiteral("up") : QStringLiteral("down");
    };
    constexpr int Month = 30;
    // Steps count up during the day: only whole days compare.
    const int open = kind == QLatin1String("steps") ? 1 : 0;
    const QDate last = m_today.addDays(-open);
    const QDate from = last.addDays(1 - Month);
    double sums[2] = {0, 0};
    int counts[2] = {0, 0};
    for (const Point &p : points(kind, 2 * Month + open)) {
        if (p.at.date() > last) {
            continue;
        }
        const int month = p.at.date() >= from ? 1 : 0;
        sums[month] += p.value;
        ++counts[month];
    }
    if (kind != QLatin1String("mood") && counts[0] > 0 && counts[1] > 0) {
        // In the unit HealthLog stores: sleep in minutes, here in hours.
        const double step = kind == QLatin1String("sleep") ? 0.05 / 60 : 0.05;
        return {word(sums[1] / counts[1] - sums[0] / counts[0], step), Month};
    }
    if (shown.size() < 2) {
        return {QStringLiteral("unknown"), {}};
    }
    const double first = shown.first().value;
    return {word(shown.last().value - first, std::max(1.0, std::abs(first) / 100)), {}};
}

QJsonObject DemoBackend::dashboard() const
{
    QJsonArray metrics;
    const QStringList kinds{QStringLiteral("steps"), QStringLiteral("sleep"), QStringLiteral("pulse"),
                            QStringLiteral("weight"), QStringLiteral("bloodPressure"), QStringLiteral("bodyFat"),
                            QStringLiteral("mood"), QStringLiteral("glucose"), QStringLiteral("oxygenSaturation"),
                            QStringLiteral("totalBodyWater"), QStringLiteral("boneMass")};
    for (const QString &kind : kinds) {
        // The last seven values (days for daily kinds, readings otherwise).
        QList<Point> pts = points(kind, DailyKey.contains(kind) ? 7 : 60);
        if (pts.isEmpty())
            continue;
        if (pts.size() > 7)
            pts = pts.mid(pts.size() - 7);
        QJsonArray spark;
        for (const Point &p : pts)
            spark << p.value;
        const Point &last = pts.last();
        const Trend trend = trendOf(kind, pts);
        metrics << QJsonObject{{QStringLiteral("id"), kind},
                               {QStringLiteral("kind"), kind},
                               {QStringLiteral("titleKey"), QStringLiteral("dashboard.metric.title.") + kind},
                               {QStringLiteral("latestValue"), last.value},
                               {QStringLiteral("secondaryValue"), last.secondary ? QJsonValue(*last.secondary) : QJsonValue()},
                               // As HealthLog: null for all but sleep.
                               {QStringLiteral("unit"), kind == QLatin1String("sleep") ? QJsonValue(Units.value(kind)) : QJsonValue()},
                               {QStringLiteral("trend"), trend.direction},
                               {QStringLiteral("trendWindowDays"), trend.days},
                               {QStringLiteral("sparkline"), spark},
                               {QStringLiteral("updatedAt"), iso(last.at)},
                               {QStringLiteral("allTimeCount"), int(pts.size())}};
    }
    return QJsonObject{{QStringLiteral("metrics"), metrics}};
}

QJsonObject DemoBackend::tokens() const
{
    const QJsonObject account = m_health.value(QLatin1String("account")).toObject();
    return QJsonObject{{QStringLiteral("user"), QJsonObject{{QStringLiteral("id"), QStringLiteral("demo")},
                                                           {QStringLiteral("username"), account.value(QLatin1String("username"))}}},
                       {QStringLiteral("token"), QStringLiteral("demo-access")},
                       {QStringLiteral("tokenExpiresAt"), iso(QDateTime::currentDateTimeUtc().addDays(1))},
                       {QStringLiteral("refreshToken"), QStringLiteral("demo-refresh")},
                       {QStringLiteral("refreshTokenExpiresAt"), iso(QDateTime::currentDateTimeUtc().addDays(30))}};
}

void DemoBackend::store(const QJsonObject &m)
{
    const QString type = m.value(QLatin1String("type")).toString();
    const QDateTime at = QDateTime::fromString(m.value(QLatin1String("measuredAt")).toString(), Qt::ISODateWithMs).toLocalTime();
    const double value = m.value(QLatin1String("value")).toDouble();
    const QString stamp = iso(at);
    if (type == QLatin1String("BLOOD_PRESSURE_SYS")) {
        m_pendingPressure.insert(stamp, Point{at, value, {}});
    } else if (type == QLatin1String("BLOOD_PRESSURE_DIA")) {
        Point p = m_pendingPressure.take(stamp);
        p.at = at;
        p.secondary = value;
        m_logged[QStringLiteral("bloodPressure")] << p;
    } else if (TypeKind.contains(type)) {
        constexpr int MinutesPerHour = 60;
        const QString kind = TypeKind.value(type);
        m_logged[kind] << Point{at, kind == QLatin1String("sleep") ? value / MinutesPerHour : value, {}};
    }
}

// A manual entry: one measurement, or several as a list.
void DemoBackend::storeAll(const QJsonDocument &document)
{
    if (!document.isArray()) {
        store(document.object());
        return;
    }
    for (const QJsonValue &v : document.array())
        store(v.toObject());
}

// The list, one entry, or a new one.
QJsonValue DemoBackend::entries(const QByteArray &verb, const QUrl &url, const QJsonDocument &document)
{
    const QJsonObject request = document.object();
    const bool mood = url.path().startsWith(QLatin1String("/api/mood-entries"));
    if (url.path().count(QLatin1Char('/')) > 2) {
        return edit(verb, url.path(), request);
    }
    if (verb == "GET") {
        const QUrlQuery q(url);
        const QString type = q.queryItemValue(QStringLiteral("type"));
        const QString measured = type.startsWith(QLatin1String("BLOOD_PRESSURE")) ? QStringLiteral("bloodPressure") : TypeKind.value(type);
        return list(mood ? QStringLiteral("mood") : measured, q, type);
    }
    if (mood) {
        m_moodToday = MoodScale.indexOf(request.value(QLatin1String("mood")).toString()) + 1;
        return request;
    }
    storeAll(document);
    return document.isArray() ? QJsonValue(document.array()) : QJsonValue(request);
}

void DemoBackend::answer(const QByteArray &verb, const QString &path, const QByteArray &body,
                         const kladde::Session::Callback &done)
{
    const QUrl url(path);
    const QString route = url.path();
    const QJsonDocument document = QJsonDocument::fromJson(body);
    const QJsonObject request = document.object();

    if (route.startsWith(QLatin1String("/api/medications"))) {
        done(ok(m_medication.answer(verb, route, request)));
        return;
    }
    if (route == QLatin1String("/api/measurement-reminders")) {
        done(ok(QJsonArray())); // the world has none
        return;
    }
    if (route == QLatin1String("/api/workouts")) {
        done(ok(QJsonObject{{QStringLiteral("workouts"), QJsonArray()}})); // the world has none
        return;
    }
    if (route == QLatin1String("/api/version")) {
        done(ok(QJsonObject{{QStringLiteral("version"),
                             m_health.value(QLatin1String("account")).toObject().value(QLatin1String("version"))}}));
    } else if (route == QLatin1String("/api/auth/login") || route == QLatin1String("/api/auth/refresh")) {
        done(ok(request.value(QLatin1String("revoke")).toBool() ? QJsonObject{{QStringLiteral("revoked"), true}} : tokens()));
    } else if (route == QLatin1String("/api/auth/logout")) {
        done(ok(QJsonObject{{QStringLiteral("loggedOut"), true}}));
    } else if (route == QLatin1String("/api/auth/me/modules")) {
        // GET names all, PATCH the ones it changes; the answer is the whole map.
        for (auto it = request.begin(); it != request.end(); ++it)
            m_modules.insert(it.key(), it.value());
        done(ok(QJsonObject{{QStringLiteral("modules"), m_modules}}));
    } else if (route.startsWith(QLatin1String("/api/dashboard/"))) {
        done(ok(home(route, request)));
    } else if (HistoryRoutes.contains(route)) {
        done(ok(history(url)));
    } else if (route.startsWith(QLatin1String("/api/measurements")) || route.startsWith(QLatin1String("/api/mood-entries"))) {
        done(ok(entries(verb, url, document)));
    } else {
        ApiReply r;
        r.status = 404;
        done(r);
    }
}
