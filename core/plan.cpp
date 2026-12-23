#include "plan.h"

#include <QJsonArray>
#include <QStringList>

#include <algorithm>

namespace kladde {

namespace {

// HealthLog keeps "every n weeks" a second time, for its older readers, and only up to this.
constexpr int OldMostWeeks = 4;
constexpr int MostWeeks = 52; // the form's; HealthLog's rules go further

const auto AsNeededKey = QStringLiteral("asNeeded");
const auto SchedulesKey = QStringLiteral("schedules");
const auto TimesKey = QStringLiteral("timesOfDay");
const auto StartKey = QStringLiteral("windowStart");
const auto EndKey = QStringLiteral("windowEnd");
const auto RuleKey = QStringLiteral("rrule");
const auto DaysKey = QStringLiteral("daysOfWeek");
const auto SpacingKey = QStringLiteral("rollingIntervalDays");
const auto TypeKey = QStringLiteral("scheduleType");
const auto OnKey = QStringLiteral("cyclicOnWeeks");
const auto OffKey = QStringLiteral("cyclicOffWeeks");
const auto GraceKey = QStringLiteral("reminderGraceMinutes");
const auto WindowsKey = QStringLiteral("doseWindows");
const auto Cyclic = QStringLiteral("CYCLIC");
const auto EveryDay = QStringLiteral("FREQ=DAILY");

QString clock(QTime t)
{
    return t.toString(QStringLiteral("HH:mm"));
}

// Those its rhythm uses, by time of day.
QList<QTime> timesOf(const Plan &p)
{
    if (p.rhythm == Rhythm::AsNeeded) {
        return {};
    }
    QList<QTime> times = p.rhythm == Rhythm::Spaced ? p.times.mid(0, 1) : p.times;
    std::sort(times.begin(), times.end());
    return times;
}

const QStringList &dayNames()
{
    static const QStringList names{QStringLiteral("MO"), QStringLiteral("TU"), QStringLiteral("WE"), QStringLiteral("TH"),
                                   QStringLiteral("FR"), QStringLiteral("SA"), QStringLiteral("SU")};
    return names;
}

// "FREQ=WEEKLY;INTERVAL=2;BYDAY=MO,TH"
QString weeklyRule(const QList<int> &days, int everyWeeks)
{
    QStringList by;
    for (const int day : days) {
        by << dayNames().value(day - 1);
    }
    const QString every = everyWeeks > 1 ? QStringLiteral(";INTERVAL=%1").arg(everyWeeks) : QString();
    return QStringLiteral("FREQ=WEEKLY%1;BYDAY=%2").arg(every, by.join(QLatin1Char(',')));
}

// False: a rule the form cannot hold.
bool readRule(const QString &rule, Plan &plan)
{
    QHash<QString, QString> parts;
    const QStringList all = rule.split(QLatin1Char(';'));
    for (const QString &part : all) {
        parts.insert(part.section(QLatin1Char('='), 0, 0), part.section(QLatin1Char('='), 1));
    }
    const QString often = parts.take(QStringLiteral("FREQ"));
    const int every = parts.contains(QStringLiteral("INTERVAL")) ? parts.take(QStringLiteral("INTERVAL")).toInt() : 1;
    if (often == QLatin1String("DAILY")) {
        return every == 1 && parts.isEmpty();
    }
    const QStringList by = parts.take(QStringLiteral("BYDAY")).split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (often != QLatin1String("WEEKLY") || every < 1 || every > MostWeeks || by.isEmpty() || !parts.isEmpty()) {
        return false;
    }
    plan.rhythm = Rhythm::Weekly;
    plan.everyWeeks = every;
    for (const QString &name : by) {
        plan.days << int(dayNames().indexOf(name)) + 1;
    }
    return true;
}

// The older form of the weekdays, "1,3,5" with Sunday as 0, or none for every day.
bool readOldDays(const QString &days, Plan &plan)
{
    const QStringList all = days.split(QLatin1Char(','), Qt::SkipEmptyParts);
    plan.rhythm = all.isEmpty() ? Rhythm::Daily : Rhythm::Weekly;
    for (const QString &day : all) {
        bool ok = false;
        const int number = day.toInt(&ok);
        if (!ok) {
            return false; // "i2;1": every other week, counted another way
        }
        plan.days << (number == 0 ? 7 : number);
    }
    return true;
}

bool readRhythm(const QJsonObject &schedule, Plan &plan)
{
    const QString type = schedule.value(TypeKey).toString(QStringLiteral("SCHEDULED"));
    const QString rule = schedule.value(RuleKey).toString();
    if (schedule.value(SpacingKey).isDouble()) {
        plan.rhythm = Rhythm::Spaced;
        plan.spacing = schedule.value(SpacingKey).toInt();
        return rule.isEmpty() && type != Cyclic;
    }
    if (!(rule.isEmpty() ? readOldDays(schedule.value(DaysKey).toString(), plan) : readRule(rule, plan))) {
        return false;
    }
    if (type != Cyclic) {
        return type == QLatin1String("SCHEDULED");
    }
    const bool everyDay = plan.rhythm == Rhythm::Daily;
    plan.rhythm = Rhythm::Cyclic;
    plan.weeksOn = schedule.value(OnKey).toInt();
    plan.weeksOff = schedule.value(OffKey).toInt();
    return everyDay && plan.weeksOn > 0 && plan.weeksOff > 0;
}

// What HealthLog has besides, as far as it still fits these times.
void putKept(const QJsonObject &kept, const QJsonArray &times, QJsonObject &out)
{
    for (const QString &key : {QStringLiteral("label"), QStringLiteral("dose"), QStringLiteral("unitsPerDose"), GraceKey}) {
        if (!kept.value(key).isNull() && !kept.value(key).isUndefined()) {
            out.insert(key, kept.value(key));
        }
    }
    QJsonArray windows;
    const QJsonArray had = kept.value(WindowsKey).toArray();
    for (const QJsonValue &window : had) {
        if (times.contains(window[QLatin1String("timeOfDay")])) {
            windows << window;
        }
    }
    if (!windows.isEmpty()) {
        out.insert(WindowsKey, windows);
    }
    if (kept.value(TimesKey) == times) {
        out.insert(StartKey, kept.value(StartKey));
        out.insert(EndKey, kept.value(EndKey));
    }
}

// The daily, weekly and spaced one as HealthLog's own form sends it, the cyclic one by its schema.
QJsonObject scheduleOf(const Plan &p)
{
    const QList<QTime> times = timesOf(p);
    QJsonArray clocks;
    for (const QTime &t : times) {
        clocks << clock(t);
    }
    // The older form of the times, still asked for: the first to the last, or an hour.
    const QTime end = times.size() > 1 ? times.constLast() : times.constFirst().addSecs(3600);
    QJsonObject out{{StartKey, clocks.first()}, {EndKey, clock(end)}, {TimesKey, clocks}};
    putKept(p.kept, clocks, out);

    switch (p.rhythm) {
    case Rhythm::Spaced:
        out.insert(SpacingKey, p.spacing);
        break;
    case Rhythm::Weekly: {
        QList<int> days = p.days;
        std::sort(days.begin(), days.end());
        out.insert(RuleKey, weeklyRule(days, p.everyWeeks));
        QJsonArray old;
        for (const int day : std::as_const(days)) {
            old << day % 7; // Sunday is 0 there
        }
        out.insert(DaysKey, old);
        out.insert(QStringLiteral("intervalWeeks"), std::min(p.everyWeeks, OldMostWeeks));
        break;
    }
    case Rhythm::Cyclic:
        out.insert(RuleKey, EveryDay);
        out.insert(TypeKey, Cyclic);
        out.insert(OnKey, p.weeksOn);
        out.insert(OffKey, p.weeksOff);
        break;
    case Rhythm::Daily:
    case Rhythm::AsNeeded: // has none
        out.insert(RuleKey, EveryDay);
        break;
    }
    return out;
}

} // namespace

std::optional<Plan> Plan::of(const QJsonObject &medication)
{
    const QJsonArray schedules = medication.value(SchedulesKey).toArray();
    Plan out;
    if (schedules.isEmpty() && medication.value(AsNeededKey).toBool()) {
        out.rhythm = Rhythm::AsNeeded;
        return out;
    }
    const QJsonObject schedule = schedules.at(0).toObject();
    // HealthLog can keep no reminder time at all (0), but does not take it back.
    const bool returnable = schedule.value(GraceKey).toInt(1) > 0;
    if (schedules.size() != 1 || !returnable || !readRhythm(schedule, out)) {
        return std::nullopt;
    }
    QJsonArray times = schedule.value(TimesKey).toArray();
    if (times.isEmpty()) {
        times << schedule.value(StartKey);
    }
    for (const QJsonValue &time : std::as_const(times)) {
        out.times << QTime::fromString(time.toString(), QStringLiteral("HH:mm"));
    }
    out.kept = schedule;
    out.kept.insert(TimesKey, times);
    return out.fault() == Fault::None ? std::optional(out) : std::nullopt;
}

Plan::Fault Plan::fault() const
{
    if (rhythm == Rhythm::AsNeeded) {
        return Fault::None;
    }
    if (rhythm == Rhythm::Weekly && days.isEmpty()) {
        return Fault::NoDay;
    }
    const QList<QTime> used = timesOf(*this);
    if (used.isEmpty() || !std::all_of(used.begin(), used.end(), [](const QTime &t) { return t.isValid(); })) {
        return Fault::NoTime;
    }
    return std::adjacent_find(used.begin(), used.end()) == used.end() ? Fault::None : Fault::TimeTwice;
}

QJsonObject Plan::body() const
{
    const bool planned = rhythm != Rhythm::AsNeeded;
    return {{AsNeededKey, !planned}, {SchedulesKey, planned ? QJsonArray{scheduleOf(*this)} : QJsonArray()}};
}

bool operator==(const Plan &a, const Plan &b)
{
    return a.body() == b.body();
}

} // namespace kladde
